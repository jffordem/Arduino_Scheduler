#include "Web.h"
#include "Devices.h"
#include "Uptime.h"
#include "Alerts.h"
#include "page.h"
#include <WebServer.h>
#include <ArduinoJson.h>

static WebServer server(80);

static void sendJson(JsonDocument& doc) {
    String out;
    serializeJson(doc, out);
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", out);
}

static void sendOk(bool ok) {
    if (ok) server.send(200, "application/json", "{\"ok\":true}");
    else    server.send(404, "application/json", "{\"ok\":false,\"error\":\"unknown device\"}");
}

void web_begin() {
    server.on("/", HTTP_GET, [] { server.send_P(200, "text/html", PAGE_HTML); });

    server.on("/api/status", HTTP_GET, [] {
        JsonDocument doc;
        uptime_json(doc);
        sendJson(doc);
    });

    server.on("/api/devices", HTTP_GET, [] {
        JsonDocument doc;
        devices_json(doc);
        sendJson(doc);
    });

    // Form fields: mac, and name and/or ack=1.
    server.on("/api/devices/update", HTTP_POST, [] {
        String name = server.arg("name");
        bool hasName = server.hasArg("name");
        sendOk(devices_update(server.arg("mac"), hasName ? &name : nullptr, server.arg("ack") == "1"));
    });

    server.on("/api/devices/forget", HTTP_POST, [] {
        sendOk(devices_forget(server.arg("mac")));
    });

    server.on("/api/scan", HTTP_POST, [] {
        devices_requestScan();
        server.send(202, "application/json", "{\"ok\":true}");
    });

    server.on("/api/alerts/test", HTTP_POST, [] {
        if (!alerts_enabled()) {
            server.send(409, "application/json", "{\"ok\":false,\"error\":\"alerts are off\"}");
            return;
        }
        alerts_queue("Test from netwatch", "Alerts are working.", ALERT_DEFAULT, "white_check_mark");
        server.send(202, "application/json", "{\"ok\":true}");
    });

    server.onNotFound([] { server.send(404, "text/plain", "Not found"); });
    server.begin();
}

void web_poll() { server.handleClient(); }
