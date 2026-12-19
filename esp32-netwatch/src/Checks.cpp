#include "Checks.h"
#include "Config.h"
#include <WiFi.h>
#include <WiFiUdp.h>
#include <HTTPClient.h>
#include "lwip/ip_addr.h"
#include "ping/ping_sock.h"

// ── Ping (router) ───────────────────────────────────────────────────────────

struct PingCtx {
    SemaphoreHandle_t done;
    uint32_t received;
    uint32_t firstRttMs;
};

static void onPingSuccess(esp_ping_handle_t h, void* arg) {
    auto* c = static_cast<PingCtx*>(arg);
    uint32_t rtt = 0;
    esp_ping_get_profile(h, ESP_PING_PROF_TIMEGAP, &rtt, sizeof(rtt));
    if (c->received == 0) c->firstRttMs = rtt;
    c->received++;
}

static void onPingEnd(esp_ping_handle_t, void* arg) {
    xSemaphoreGive(static_cast<PingCtx*>(arg)->done);
}

// Sends three pings; true if any came back.
static bool pingHost(IPAddress ip, uint32_t& rttMs) {
    esp_ping_config_t cfg = ESP_PING_DEFAULT_CONFIG();
    IP_ADDR4(&cfg.target_addr, ip[0], ip[1], ip[2], ip[3]);
    cfg.count       = 3;
    cfg.interval_ms = 200;
    cfg.timeout_ms  = 1000;

    PingCtx ctx{ xSemaphoreCreateBinary(), 0, 0 };
    esp_ping_callbacks_t cbs = {};
    cbs.cb_args         = &ctx;
    cbs.on_ping_success = onPingSuccess;
    cbs.on_ping_end     = onPingEnd;

    esp_ping_handle_t session;
    if (esp_ping_new_session(&cfg, &cbs, &session) != ESP_OK) {
        vSemaphoreDelete(ctx.done);
        return false;
    }
    esp_ping_start(session);
    xSemaphoreTake(ctx.done, pdMS_TO_TICKS(6000));
    esp_ping_stop(session);
    esp_ping_delete_session(session);
    vSemaphoreDelete(ctx.done);

    rttMs = ctx.firstRttMs;
    return ctx.received > 0;
}

// ── DNS ─────────────────────────────────────────────────────────────────────

// Asks the DNS server directly for an A record. This bypasses the ESP32's own
// DNS cache, so it tests the server now rather than an old answer.
static bool dnsQuery(IPAddress server, const char* host, uint32_t& ms) {
    uint8_t pkt[96];
    size_t n = 0;
    uint16_t id = (uint16_t)esp_random();

    pkt[n++] = id >> 8;  pkt[n++] = id & 0xff;
    pkt[n++] = 0x01;     pkt[n++] = 0x00;          // standard query, recursion desired
    pkt[n++] = 0;        pkt[n++] = 1;             // one question
    for (int i = 0; i < 6; i++) pkt[n++] = 0;      // no answer/authority/additional records

    for (const char* p = host; *p;) {              // name as length-prefixed labels
        const char* dot = strchr(p, '.');
        size_t len = dot ? (size_t)(dot - p) : strlen(p);
        if (len == 0 || len > 63 || n + len + 6 > sizeof(pkt)) return false;
        pkt[n++] = (uint8_t)len;
        memcpy(pkt + n, p, len);
        n += len;
        p += len;
        if (*p == '.') p++;
    }
    pkt[n++] = 0;                                  // end of name
    pkt[n++] = 0; pkt[n++] = 1;                    // type A
    pkt[n++] = 0; pkt[n++] = 1;                    // class IN

    WiFiUDP udp;
    if (!udp.begin(0)) return false;
    uint32_t t0 = millis();
    udp.beginPacket(server, 53);
    udp.write(pkt, n);
    if (!udp.endPacket()) { udp.stop(); return false; }

    while (millis() - t0 < DNS_TIMEOUT_MS) {
        if (udp.parsePacket() >= 12) {
            uint8_t h[12];
            udp.read(h, sizeof(h));
            bool isReply = ((h[0] << 8) | h[1]) == id && (h[2] & 0x80);
            if (isReply) {
                ms = millis() - t0;
                uint8_t  rcode   = h[3] & 0x0f;
                uint16_t answers = (h[6] << 8) | h[7];
                udp.stop();
                return rcode == 0 && answers > 0;
            }
        }
        delay(10);
    }
    udp.stop();
    return false;
}

// ── Internet ────────────────────────────────────────────────────────────────

static bool httpGet(const char* url, uint32_t& ms) {
    HTTPClient http;
    http.setConnectTimeout(HTTP_TIMEOUT_MS);
    http.setTimeout(HTTP_TIMEOUT_MS);
    http.setReuse(false);
    uint32_t t0 = millis();
    if (!http.begin(url)) return false;
    int code = http.GET();
    http.end();
    ms = millis() - t0;
    return code >= 200 && code < 300;
}

// ── One round ───────────────────────────────────────────────────────────────

CheckResult runChecks() {
    CheckResult r;
    r.wifi = WiFi.status() == WL_CONNECTED;
    if (!r.wifi) return r;
    r.rssi = WiFi.RSSI();

    r.router = pingHost(WiFi.gatewayIP(), r.routerMs);
    r.dns    = dnsQuery(WiFi.dnsIP(0), DNS_TEST_NAME, r.dnsMs);
    for (const char* url : HTTP_TARGETS) {
        if (httpGet(url, r.internetMs)) { r.internet = true; break; }
    }
    return r;
}
