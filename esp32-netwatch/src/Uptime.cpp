#include "Uptime.h"
#include "Checks.h"
#include "Config.h"
#include "Shared.h"
#include "Alerts.h"
#include <WiFi.h>
#include <LittleFS.h>
#include <esp_system.h>
#include <deque>

// What is wrong, in the order the checks run. The first link that fails is
// the one to blame.
enum Cause : uint8_t { C_OK, C_WIFI, C_ROUTER, C_DNS, C_INTERNET };
static const char* const CAUSE_NAMES[] = { "ok", "wifi", "router", "dns", "internet" };

static const char* const CAUSE_TITLES[] = {
    "", "netwatch lost Wi-Fi", "Router stopped responding", "DNS stopped answering", "Internet was down"
};
static const char* const CAUSE_DETAIL[] = {
    "", "netwatch lost its Wi-Fi connection.",
    "The router stopped answering ping.",
    "The router answered, but the DNS server didn't.",
    "The router and DNS answered, but the internet was unreachable."
};

enum EventType : uint8_t { EV_OUTAGE, EV_BOOT };

struct Event {
    uint8_t  type;
    uint8_t  detail;          // outage: Cause; boot: esp_reset_reason_t
    uint32_t startMs, endMs;  // millis() readings, for events from this boot
    uint32_t start, end;      // epoch seconds; 0 until the clock is set
    bool     open;            // an outage still in progress
    bool     saved;           // written to flash
};

static const char* resetReasonName(uint8_t r);

static const char* EVENTS_PATH = "/events.jsonl";

static std::deque<Event> events;
static size_t savedLines = 0;
static bool   bootDated  = false;

static CheckResult last;
static bool     haveResult = false;
static uint32_t lastAtMs = 0;

static Cause    current = C_OK;
static bool     currentKnown = false;
static uint32_t currentSinceMs = 0;

static int      failStreak = 0;
static uint32_t firstFailMs = 0;
static Cause    firstCause = C_OK;
static bool     routerAnswersPing = false;  // some routers ignore ping; don't blame them for it

static uint32_t checksTotal = 0, checksOk = 0;

// ── 24 hours of availability, in 5-minute slots ─────────────────────────────

constexpr uint32_t SLOT_SECONDS = 300;
constexpr size_t   SLOT_COUNT   = 288;

struct Slot { uint32_t slot; uint16_t total, ok; };
static Slot slots[SLOT_COUNT];

static void addSample(bool ok) {
    uint32_t now = nowEpoch();
    if (!now) return;
    uint32_t s = now / SLOT_SECONDS;
    Slot& b = slots[s % SLOT_COUNT];
    if (b.slot != s) b = { s, 0, 0 };
    b.total++;
    if (ok) b.ok++;
}

// ── Event history ───────────────────────────────────────────────────────────

static void addEvent(const Event& e) {
    events.push_back(e);
    while (events.size() > MAX_EVENTS) events.pop_front();
}

static void writeEventLine(File& f, const Event& e) {
    f.printf("{\"t\":%u,\"d\":%u,\"s\":%lu,\"e\":%lu}\n",
             e.type, e.detail, (unsigned long)e.start, (unsigned long)e.end);
}

// Rewrites the file with only the events still in memory, so it can't grow forever.
static void rewriteEvents() {
    File f = LittleFS.open(EVENTS_PATH, "w");
    if (!f) return;
    savedLines = 0;
    for (const Event& e : events) {
        if (!e.saved) continue;
        writeEventLine(f, e);
        savedLines++;
    }
    f.close();
}

static void saveEvent(Event& e) {
    File f = LittleFS.open(EVENTS_PATH, "a");
    if (!f) return;
    writeEventLine(f, e);
    f.close();
    e.saved = true;
    if (++savedLines > MAX_EVENTS * 2) rewriteEvents();
}

static void loadEvents() {
    File f = LittleFS.open(EVENTS_PATH, "r");
    if (!f) return;
    size_t lines = 0;
    while (f.available()) {
        String line = f.readStringUntil('\n');
        JsonDocument d;
        if (deserializeJson(d, line)) continue;
        Event e{};
        e.type   = d["t"] | 0;
        e.detail = d["d"] | 0;
        e.start  = d["s"].as<uint32_t>();
        e.end    = d["e"].as<uint32_t>();
        e.saved  = true;
        addEvent(e);
        lines++;
    }
    f.close();
    savedLines = lines;
    if (lines > MAX_EVENTS) rewriteEvents();
}

// ── Public ──────────────────────────────────────────────────────────────────

void uptime_begin() {
    Guard g;
    loadEvents();
    Event boot{};
    boot.type   = EV_BOOT;
    boot.detail = (uint8_t)esp_reset_reason();
    addEvent(boot);  // dated by uptime_tick() once the clock is set
    alerts_queue("netwatch restarted",
                 String("Reason: ") + resetReasonName(boot.detail) +
                     ". A power-on restart usually means the power went out.",
                 ALERT_LOW, "electric_plug");
    Serial.printf("[NET] %u events loaded from flash\n", (unsigned)events.size() - 1);
}

static Cause classify(const CheckResult& r) {
    if (!r.wifi)                           return C_WIFI;
    if (r.internet)                        return C_OK;
    if (routerAnswersPing && !r.router)    return C_ROUTER;
    if (!r.dns)                            return C_DNS;
    return C_INTERNET;
}

void uptime_check() {
    CheckResult r = runChecks();  // slow: network calls, outside the lock
    uint32_t nowMs = millis();

    Guard g;
    if (r.router) routerAnswersPing = true;
    Cause c = classify(r);

    last = r;
    lastAtMs = nowMs;
    haveResult = true;
    checksTotal++;
    if (c == C_OK) checksOk++;
    addSample(c == C_OK);

    if (!currentKnown || c != current) {
        Serial.printf("[NET] %s -> %s (router %s %lums, dns %s %lums, internet %s %lums)\n",
                      currentKnown ? CAUSE_NAMES[current] : "start", CAUSE_NAMES[c],
                      r.router ? "ok" : "FAIL", (unsigned long)r.routerMs,
                      r.dns ? "ok" : "FAIL", (unsigned long)r.dnsMs,
                      r.internet ? "ok" : "FAIL", (unsigned long)r.internetMs);
        current = c;
        currentKnown = true;
        currentSinceMs = nowMs;
    }

    if (c == C_OK) {
        failStreak = 0;
        for (Event& e : events) {
            if (!e.open) continue;
            e.open  = false;
            e.endMs = nowMs;
            e.end   = epochAt(nowMs);
            uint32_t secs = (nowMs - e.startMs) / 1000;
            Serial.printf("[NET] outage over after %lus\n", (unsigned long)secs);
            // Sent now that the connection is back.
            uint8_t c = e.detail < 5 ? e.detail : (uint8_t)C_INTERNET;
            alerts_queue(String(CAUSE_TITLES[c]) + " for " + alerts_duration(secs),
                         String(CAUSE_DETAIL[c]) + " Back online now.",
                         c == C_WIFI ? ALERT_DEFAULT : ALERT_HIGH, "warning");
        }
    } else {
        if (failStreak == 0) {
            firstFailMs = nowMs;
            firstCause  = c;
        }
        if (++failStreak == FAILS_TO_OPEN) {
            Event e{};
            e.type    = EV_OUTAGE;
            e.detail  = firstCause;
            e.startMs = firstFailMs;
            e.start   = epochAt(firstFailMs);
            e.open    = true;
            addEvent(e);
            Serial.printf("[NET] outage started: %s\n", CAUSE_NAMES[firstCause]);
        }
    }
}

void uptime_tick() {
    if (!nowEpoch()) return;
    Guard g;
    for (Event& e : events) {
        if (e.saved) continue;
        if (!e.start) e.start = epochAt(e.startMs);
        if (e.type == EV_BOOT) e.end = e.start;
        else if (!e.open && !e.end) e.end = epochAt(e.endMs);
        if (!e.open) saveEvent(e);
    }
    if (!bootDated) {
        bootDated = true;
        Serial.println("[NET] clock set");
    }
}

static const char* resetReasonName(uint8_t r) {
    switch ((esp_reset_reason_t)r) {
        case ESP_RST_POWERON:   return "power on or reset";  // the S3 reports the EN/reset pin this way too
        case ESP_RST_SW:        return "restarted by software";
        case ESP_RST_PANIC:     return "crash";
        case ESP_RST_INT_WDT:
        case ESP_RST_TASK_WDT:
        case ESP_RST_WDT:       return "watchdog";
        case ESP_RST_BROWNOUT:  return "power dip (brownout)";
        case ESP_RST_EXT:       return "reset pin";
        case ESP_RST_DEEPSLEEP: return "woke from sleep";
        default:                return "unknown";
    }
}

void uptime_json(JsonDocument& doc) {
    Guard g;
    uint32_t now = nowEpoch();
    doc["now"] = now;

    JsonObject st = doc["status"].to<JsonObject>();
    st["state"] = currentKnown ? CAUSE_NAMES[current] : "unknown";
    st["since"] = currentKnown ? epochAt(currentSinceMs) : 0;
    st["sinceAgo"] = currentKnown ? (millis() - currentSinceMs) / 1000 : 0;
    st["routerAnswersPing"] = routerAnswersPing;

    if (haveResult) {
        JsonObject l = doc["last"].to<JsonObject>();
        l["ago"]        = (millis() - lastAtMs) / 1000;
        l["wifi"]       = last.wifi;
        l["router"]     = last.router;
        l["dns"]        = last.dns;
        l["internet"]   = last.internet;
        l["routerMs"]   = last.routerMs;
        l["dnsMs"]      = last.dnsMs;
        l["internetMs"] = last.internetMs;
    }

    JsonObject net = doc["network"].to<JsonObject>();
    net["ssid"]    = WiFi.SSID();
    net["rssi"]    = WiFi.RSSI();
    net["ip"]      = WiFi.localIP().toString();
    net["gateway"] = WiFi.gatewayIP().toString();
    net["dns"]     = WiFi.dnsIP(0).toString();

    JsonObject board = doc["board"].to<JsonObject>();
    board["uptime"]   = millis() / 1000;
    board["freeHeap"] = ESP.getFreeHeap();
    board["checks"]   = checksTotal;
    board["checksOk"] = checksOk;

    alerts_json(doc["alerts"].to<JsonObject>());

    // Oldest slot first; -1 means no data for that slot.
    JsonArray day = doc["day"].to<JsonArray>();
    uint32_t total = 0, ok = 0;
    uint32_t nowSlot = now / SLOT_SECONDS;
    for (int i = SLOT_COUNT - 1; i >= 0; i--) {
        const Slot& b = slots[(nowSlot - i) % SLOT_COUNT];
        if (now && b.slot == nowSlot - i && b.total) {
            day.add(100 * b.ok / b.total);
            total += b.total;
            ok    += b.ok;
        } else {
            day.add(-1);
        }
    }
    if (total) doc["dayPercent"] = 100.0f * ok / total;

    JsonArray evs = doc["events"].to<JsonArray>();
    for (auto it = events.rbegin(); it != events.rend(); ++it) {
        JsonObject o = evs.add<JsonObject>();
        if (it->type == EV_BOOT) {
            o["type"]   = "boot";
            o["reason"] = resetReasonName(it->detail);
        } else {
            o["type"]  = "outage";
            o["cause"] = it->detail < 5 ? CAUSE_NAMES[it->detail] : "unknown";
        }
        o["start"] = it->start;
        o["end"]   = it->end;
        o["open"]  = it->open;
        if (it->open) o["duration"] = (millis() - it->startMs) / 1000;
    }
}
