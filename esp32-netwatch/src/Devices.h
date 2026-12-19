#pragma once
#include <ArduinoJson.h>

// Device watcher: finds every device on the local /24 network by asking each
// address for its hardware (MAC) address over ARP, and keeps a list of the
// devices it has seen. Devices that show up after the first scan are flagged
// as new until they are named or marked OK.

void devices_begin();                    // loads the saved list; call after LittleFS.begin()
void devices_scan();                     // one full scan (monitor task, ~20 s)
void devices_requestScan();              // ask the monitor task to scan soon
bool devices_scanRequested();            // and clear the request
bool devices_update(const String& mac, const String* name, bool acknowledge);
bool devices_forget(const String& mac);
void devices_json(JsonDocument& doc);
