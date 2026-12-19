#include "Alerts.h"
#include "Config.h"
#include "Shared.h"
#include "secrets.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <deque>

#ifdef NTFY_TOPIC
static constexpr bool ENABLED = true;
static const char* TOPIC = NTFY_TOPIC;
#else
static constexpr bool ENABLED = false;
static const char* TOPIC = "";
#endif

struct Alert {
    String title, body, tags;
    AlertPriority priority;
};

// Alerts have their own lock. Callers may already hold gLock; this module
// never takes gLock, so the two can't deadlock.
static SemaphoreHandle_t alertLock = xSemaphoreCreateMutex();
struct AlertGuard {
    AlertGuard()  { xSemaphoreTake(alertLock, portMAX_DELAY); }
    ~AlertGuard() { xSemaphoreGive(alertLock); }
};

static std::deque<Alert> queue;
static uint32_t sentCount = 0, droppedCount = 0;
static uint32_t lastSentMs = 0;
static uint32_t nextTryMs = 0;
static String   lastError;

bool alerts_enabled() { return ENABLED; }

void alerts_queue(const String& title, const String& body, AlertPriority priority, const char* tags) {
    if (!ENABLED) return;
    AlertGuard g;
    if (queue.size() >= MAX_QUEUED_ALERTS) {
        queue.pop_front();
        droppedCount++;
    }
    queue.push_back({ title, body, tags ? tags : "", priority });
    Serial.printf("[ALERT] queued: %s\n", title.c_str());
}

static int postAlert(const Alert& a, String& error) {
    String url = String(NTFY_SERVER) + "/" + TOPIC;
    bool https = url.startsWith("https://");

    WiFiClientSecure secure;
    WiFiClient plain;
    // The connection is encrypted but the server's certificate isn't checked.
    // The topic name is the only secret, and it stays on the home network.
    if (https) secure.setInsecure();

    HTTPClient http;
    http.setConnectTimeout(HTTP_TIMEOUT_MS);
    http.setTimeout(ALERT_TIMEOUT_MS);
    if (!http.begin(https ? (WiFiClient&)secure : plain, url)) {
        error = "bad server address";
        return -1;
    }
    http.addHeader("Title", a.title);
    http.addHeader("Priority", String((int)a.priority));
    if (a.tags.length()) http.addHeader("Tags", a.tags);
    http.addHeader("Click", "http://" + WiFi.localIP().toString() + "/");
    http.addHeader("Content-Type", "text/plain; charset=utf-8");
    int code = http.POST(a.body);
    if (code < 0)        error = HTTPClient::errorToString(code);
    else if (code != 200) error = "HTTP " + String(code);
    http.end();
    return code;
}

void alerts_send() {
    if (!ENABLED || (int32_t)(millis() - nextTryMs) < 0) return;
    if (WiFi.status() != WL_CONNECTED) return;

    Alert a;
    {
        AlertGuard g;
        if (queue.empty()) return;
        a = queue.front();
    }

    String error;
    int code = postAlert(a, error);

    AlertGuard g;
    if (code == 200) {
        if (!queue.empty()) queue.pop_front();
        sentCount++;
        lastSentMs = millis();
        lastError = "";
        nextTryMs = millis() + 1000;  // pace back-to-back alerts
        Serial.printf("[ALERT] sent: %s\n", a.title.c_str());
    } else {
        lastError = error;
        nextTryMs = millis() + ALERT_RETRY_MS;
        Serial.printf("[ALERT] send failed (%s); retrying in %lus\n", error.c_str(),
                      (unsigned long)(ALERT_RETRY_MS / 1000));
    }
}

void alerts_json(JsonObject out) {
    AlertGuard g;
    out["enabled"] = ENABLED;
    if (!ENABLED) return;
    out["server"]  = NTFY_SERVER;
    out["topic"]   = TOPIC;
    out["queued"]  = queue.size();
    out["sent"]    = sentCount;
    out["dropped"] = droppedCount;
    out["lastSentAgo"] = lastSentMs ? (int32_t)((millis() - lastSentMs) / 1000) : -1;
    if (lastError.length()) out["lastError"] = lastError;
}

String alerts_duration(uint32_t s) {
    if (s < 60) return String(s) + " s";
    if (s < 3600) return String((s + 30) / 60) + " min";
    uint32_t h = s / 3600, m = (s % 3600 + 30) / 60;
    if (m == 60) { h++; m = 0; }
    return String(h) + " h" + (m ? " " + String(m) + " min" : "");
}
