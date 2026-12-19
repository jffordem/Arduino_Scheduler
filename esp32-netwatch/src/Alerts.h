#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

// Push alerts through ntfy (https://ntfy.sh). Alerts are queued and sent by
// the monitor task, retrying until delivered, so an alert raised while the
// internet is down goes out once it's back.
//
// Enabled when NTFY_TOPIC is defined in secrets.h.

enum AlertPriority { ALERT_MIN = 1, ALERT_LOW = 2, ALERT_DEFAULT = 3, ALERT_HIGH = 4 };

bool alerts_enabled();
void alerts_queue(const String& title, const String& body, AlertPriority priority, const char* tags);
void alerts_send();                   // monitor task: sends the next queued alert if due
void alerts_json(JsonObject out);     // state for the Status tab

// "45 s", "4 min", "1 h 5 min": used in alert text.
String alerts_duration(uint32_t seconds);
