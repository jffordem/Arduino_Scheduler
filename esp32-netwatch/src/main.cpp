// netwatch: a home network monitor for the ESP32-S3.
//
// A monitor task checks the connection every 30 seconds (router, DNS,
// internet) and logs outages with the link that failed, and scans the local
// network every 5 minutes for devices, flagging new ones. Outages, new
// devices and restarts are pushed to the phone through ntfy. The web server runs
// in loop() and shows both at http://netwatch.local/.

#include <Arduino.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <LittleFS.h>
#include <ArduinoOTA.h>
#include "secrets.h"
#include "Config.h"
#include "Shared.h"
#include "Uptime.h"
#include "Devices.h"
#include "Alerts.h"
#include "Web.h"

SemaphoreHandle_t gLock;

static void monitorTask(void*) {
    uint32_t nextCheck = millis() + 3000;  // give Wi-Fi a moment first
    uint32_t nextScan  = millis() + FIRST_SCAN_AFTER_MS;
    for (;;) {
        uint32_t now = millis();
        if ((int32_t)(now - nextCheck) >= 0) {
            uptime_check();
            nextCheck = millis() + CHECK_INTERVAL_MS;
        }
        uptime_tick();
        if ((int32_t)(now - nextScan) >= 0 || devices_scanRequested()) {
            devices_scan();
            nextScan = millis() + SCAN_INTERVAL_MS;
        }
        alerts_send();
        vTaskDelay(pdMS_TO_TICKS(200));
    }
}

void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.println("\nnetwatch starting...");

    gLock = xSemaphoreCreateMutex();
    if (!LittleFS.begin(true)) Serial.println("LittleFS mount failed; history won't be saved.");

    WiFi.mode(WIFI_STA);
    WiFi.setHostname(NETWATCH_HOSTNAME);
    WiFi.setAutoReconnect(true);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    Serial.printf("Connecting to %s", WIFI_SSID);
    for (int i = 0; i < 60 && WiFi.status() != WL_CONNECTED; i++) {
        delay(250);
        Serial.print(".");
    }
    Serial.println();
    if (WiFi.status() == WL_CONNECTED)
        Serial.printf("Connected: http://%s.local/ or http://%s/\n", NETWATCH_HOSTNAME,
                      WiFi.localIP().toString().c_str());
    else
        Serial.println("Wi-Fi not connected yet; it keeps trying, and the outage is logged.");

    configTime(0, 0, NTP_SERVER);  // times are kept in UTC; the page shows local time
#ifdef OTA_PASSWORD
    // Wireless updates: `pio run -e ota -t upload`. ArduinoOTA also starts mDNS
    // under this hostname and advertises the update service.
    ArduinoOTA.setHostname(NETWATCH_HOSTNAME);
    ArduinoOTA.setPassword(OTA_PASSWORD);
    ArduinoOTA.onStart([] { Serial.println("[OTA] update starting"); });
    ArduinoOTA.onEnd([] { Serial.println("[OTA] update done; restarting"); });
    ArduinoOTA.onError([](ota_error_t e) { Serial.printf("[OTA] error %u\n", e); });
    ArduinoOTA.begin();
#else
    MDNS.begin(NETWATCH_HOSTNAME);
#endif
    MDNS.addService("http", "tcp", 80);

    uptime_begin();
    devices_begin();
    web_begin();

    xTaskCreatePinnedToCore(monitorTask, "monitor", 16384, nullptr, 1, nullptr, 1);
}

void loop() {
    web_poll();
#ifdef OTA_PASSWORD
    ArduinoOTA.handle();
#endif

    static uint32_t lastPrint = 0;
    if (millis() - lastPrint >= 60000) {
        lastPrint = millis();
        Serial.printf("http://%s.local/ (http://%s/)\n", NETWATCH_HOSTNAME, WiFi.localIP().toString().c_str());
    }
    delay(2);
}
