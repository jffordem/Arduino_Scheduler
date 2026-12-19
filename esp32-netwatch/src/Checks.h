#pragma once
#include <Arduino.h>

// The result of one round of connectivity checks, in the order they run:
// Wi-Fi, then the router (ping), then DNS (a lookup), then the internet
// (an "am I online?" web page).
struct CheckResult {
    bool     wifi = false, router = false, dns = false, internet = false;
    uint32_t routerMs = 0, dnsMs = 0, internetMs = 0;
    int      rssi = 0;
};

CheckResult runChecks();
