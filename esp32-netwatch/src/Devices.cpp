#include "Devices.h"
#include "Config.h"
#include "Shared.h"
#include "Alerts.h"
#include <WiFi.h>
#include <LittleFS.h>
#include <vector>
#include "lwip/etharp.h"
#include "lwip/netif.h"
#include "lwip/tcpip.h"
#include "lwip/priv/tcpip_priv.h"   // tcpip_api_call(), also used by the Arduino core itself

struct Device {
    uint8_t  mac[6];
    String   name;
    uint32_t ip = 0;            // last address, as lwIP stores it
    uint32_t first = 0, last = 0;
    bool     ack = false;       // named, marked OK, or seen in the very first scan
    bool     online = false;    // answered in the latest scan
};

static const char* DEVICES_PATH = "/devices.json";

static std::vector<Device> devices;
static bool     haveBaseline = false;   // false until the first scan has been saved
static uint32_t lastScanAt = 0;
static uint32_t lastScanMs = 0;
static bool     scanning = false;
static volatile bool scanRequested = false;

// ── Helpers ─────────────────────────────────────────────────────────────────

static String macToString(const uint8_t* m) {
    char s[18];
    snprintf(s, sizeof(s), "%02x:%02x:%02x:%02x:%02x:%02x", m[0], m[1], m[2], m[3], m[4], m[5]);
    return s;
}

static bool parseMac(const String& s, uint8_t* out) {
    unsigned v[6];
    if (sscanf(s.c_str(), "%x:%x:%x:%x:%x:%x", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) != 6) return false;
    for (int i = 0; i < 6; i++) {
        if (v[i] > 255) return false;
        out[i] = (uint8_t)v[i];
    }
    return true;
}

static Device* findDevice(const uint8_t* mac) {
    for (Device& d : devices)
        if (memcmp(d.mac, mac, 6) == 0) return &d;
    return nullptr;
}

// Phones and laptops often use a random "private" MAC address per network,
// marked by this bit. Such a device may reappear under a new address.
static bool isPrivateMac(const uint8_t* mac) { return mac[0] & 0x02; }

// ── Saving ──────────────────────────────────────────────────────────────────

static void saveDevices() {
    JsonDocument doc;
    JsonArray arr = doc.to<JsonArray>();
    for (const Device& d : devices) {
        JsonObject o = arr.add<JsonObject>();
        o["m"] = macToString(d.mac);
        if (d.name.length()) o["n"] = d.name;
        o["i"] = d.ip;
        o["f"] = d.first;
        o["l"] = d.last;
        o["a"] = d.ack;
    }
    File f = LittleFS.open("/devices.tmp", "w");
    if (!f) return;
    serializeJson(doc, f);
    f.close();
    LittleFS.remove(DEVICES_PATH);
    LittleFS.rename("/devices.tmp", DEVICES_PATH);
}

void devices_begin() {
    Guard g;
    File f = LittleFS.open(DEVICES_PATH, "r");
    if (!f) {
        Serial.println("[DEV] no saved devices; the first scan becomes the baseline");
        return;
    }
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, f);
    f.close();
    if (err) {
        Serial.printf("[DEV] devices.json unreadable (%s); starting over\n", err.c_str());
        return;
    }
    for (JsonObject o : doc.as<JsonArray>()) {
        Device d;
        if (!parseMac(o["m"] | "", d.mac)) continue;
        d.name  = o["n"] | "";
        // as<uint32_t>(): "| 0" reads an int, and these exceed INT_MAX
        // (an IP ending .128 or higher), which turned them into 0.
        d.ip    = o["i"].as<uint32_t>();
        d.first = o["f"].as<uint32_t>();
        d.last  = o["l"].as<uint32_t>();
        d.ack   = o["a"] | false;
        devices.push_back(d);
    }
    haveBaseline = true;
    Serial.printf("[DEV] %u devices loaded from flash\n", (unsigned)devices.size());
}

// ── ARP scan ────────────────────────────────────────────────────────────────

struct Hit { uint8_t mac[6]; uint32_t ip; };

// lwIP's ARP functions must run on its own thread; tcpip_api_call does that
// and waits for the result.
struct ArpCall {
    tcpip_api_call_data call;   // must come first
    uint8_t net[3];
    int     host;               // address to ask (request only)
    Hit*    hits;               // table entries (read only)
    int     maxHits, nHits;
};

static err_t arpRequest(tcpip_api_call_data* data) {
    auto* c = reinterpret_cast<ArpCall*>(data);
    if (!netif_default) return ERR_IF;
    ip4_addr_t a;
    IP4_ADDR(&a, c->net[0], c->net[1], c->net[2], c->host);
    etharp_request(netif_default, &a);
    return ERR_OK;
}

// Sends one request per address, spaced out. Sent as a burst, the ESP32's
// Wi-Fi drops everything after about the fifth broadcast, so devices at the
// end of each batch were never found.
static void requestBatch(const IPAddress& me, int from, int to) {
    for (int host = from; host <= to; host++) {
        ArpCall req{};
        req.net[0] = me[0]; req.net[1] = me[1]; req.net[2] = me[2];
        req.host = host;
        tcpip_api_call(arpRequest, &req.call);
        vTaskDelay(pdMS_TO_TICKS(ARP_SPACING_MS));
    }
}

static err_t arpRead(tcpip_api_call_data* data) {
    auto* c = reinterpret_cast<ArpCall*>(data);
    for (size_t i = 0; i < ARP_TABLE_SIZE && c->nHits < c->maxHits; i++) {
        ip4_addr_t* ip;
        struct netif* nif;
        struct eth_addr* eth;
        if (etharp_get_entry(i, &ip, &nif, &eth)) {
            Hit& h = c->hits[c->nHits++];
            memcpy(h.mac, eth->addr, 6);
            h.ip = ip4_addr_get_u32(ip);
        }
    }
    return ERR_OK;
}

void devices_scan() {
    if (WiFi.status() != WL_CONNECTED) return;
    IPAddress me = WiFi.localIP();
    {
        Guard g;
        scanning = true;
    }

    std::vector<Hit> found;
    for (int from = 1; from <= 254; from += ARP_BATCH) {
        int to = min(from + ARP_BATCH - 1, 254);
        // Ask every address twice: a single request or reply is sometimes lost.
        for (int round = 0; round < ARP_ROUNDS; round++) {
            requestBatch(me, from, to);
            vTaskDelay(pdMS_TO_TICKS(ARP_WAIT_MS));
        }

        Hit buf[ARP_TABLE_SIZE];
        ArpCall rd{};
        rd.hits = buf;
        rd.maxHits = ARP_TABLE_SIZE;
        tcpip_api_call(arpRead, &rd.call);
        for (int i = 0; i < rd.nHits; i++) {
            bool dup = false;
            for (const Hit& h : found)
                if (memcmp(h.mac, buf[i].mac, 6) == 0) { dup = true; break; }
            if (!dup) found.push_back(buf[i]);
        }
    }

    uint32_t now = nowEpoch();
    Guard g;
    for (Device& d : devices) d.online = false;
    int added = 0;
    for (const Hit& h : found) {
        Device* d = findDevice(h.mac);
        if (!d) {
            if (devices.size() >= MAX_DEVICES) continue;
            Device nd;
            memcpy(nd.mac, h.mac, 6);
            nd.first = now;
            nd.ack   = !haveBaseline;
            devices.push_back(nd);
            d = &devices.back();
            added++;
            if (haveBaseline) {
                String mac = macToString(h.mac), ip = IPAddress(h.ip).toString();
                Serial.printf("[DEV] NEW device %s at %s\n", mac.c_str(), ip.c_str());
                alerts_queue("New device on your network",
                             "IP " + ip + ", MAC " + mac +
                                 (isPrivateMac(h.mac) ? " (a private address, often a phone)." : ".") +
                                 " Name it or mark it OK in netwatch.",
                             ALERT_DEFAULT, "new");
            }
        }
        d->ip     = h.ip;
        d->online = true;
        if (now) d->last = now;
        if (!d->first) d->first = now;
    }
    lastScanAt = now;
    lastScanMs = millis();
    scanning = false;
    Serial.printf("[DEV] scan: %u online, %d new, %u known\n",
                  (unsigned)found.size(), added, (unsigned)devices.size());
    haveBaseline = true;
    saveDevices();
}

void devices_requestScan() { scanRequested = true; }

bool devices_scanRequested() {
    bool r = scanRequested;
    scanRequested = false;
    return r;
}

// ── Editing ─────────────────────────────────────────────────────────────────

bool devices_update(const String& mac, const String* name, bool acknowledge) {
    uint8_t m[6];
    if (!parseMac(mac, m)) return false;
    Guard g;
    Device* d = findDevice(m);
    if (!d) return false;
    if (name) {
        d->name = name->substring(0, 40);
        d->name.trim();
        if (d->name.length()) d->ack = true;
    }
    if (acknowledge) d->ack = true;
    saveDevices();
    return true;
}

bool devices_forget(const String& mac) {
    uint8_t m[6];
    if (!parseMac(mac, m)) return false;
    Guard g;
    for (auto it = devices.begin(); it != devices.end(); ++it) {
        if (memcmp(it->mac, m, 6) == 0) {
            devices.erase(it);
            saveDevices();
            return true;
        }
    }
    return false;
}

void devices_json(JsonDocument& doc) {
    Guard g;
    doc["now"]      = nowEpoch();
    doc["scanAt"]   = lastScanAt;
    doc["scanAgo"]  = lastScanMs ? (millis() - lastScanMs) / 1000 : -1;
    doc["scanning"] = scanning;
    doc["self"]     = WiFi.macAddress();
    JsonArray arr = doc["devices"].to<JsonArray>();
    for (const Device& d : devices) {
        JsonObject o = arr.add<JsonObject>();
        o["mac"]     = macToString(d.mac);
        o["name"]    = d.name;
        o["ip"]      = IPAddress(d.ip).toString();
        o["first"]   = d.first;
        o["last"]    = d.last;
        o["online"]  = d.online;
        o["new"]     = !d.ack;
        o["private"] = isPrivateMac(d.mac);
    }
}
