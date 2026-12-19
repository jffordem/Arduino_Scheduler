#pragma once
#include <ArduinoJson.h>

// Internet uptime logger: runs the checks, works out which link failed,
// keeps a 24-hour availability record and a history of outages and restarts.

void uptime_begin();                  // loads history; call after LittleFS.begin()
void uptime_check();                  // one round of checks (monitor task)
void uptime_tick();                   // dates and saves events once the clock is set
void uptime_json(JsonDocument& doc);  // everything the Status tab shows
