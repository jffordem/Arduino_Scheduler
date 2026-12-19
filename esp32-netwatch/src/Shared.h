#pragma once
#include <Arduino.h>
#include <time.h>

// One lock guards all state shared between the monitor task (checks, scans)
// and the web server (loop task). Network calls are made outside it.
extern SemaphoreHandle_t gLock;

struct Guard {
    Guard()  { xSemaphoreTake(gLock, portMAX_DELAY); }
    ~Guard() { xSemaphoreGive(gLock); }
};

constexpr time_t VALID_EPOCH = 1700000000;  // the clock is set once NTP has synced

// Seconds since 1970 (UTC), or 0 if the clock isn't set yet.
inline uint32_t nowEpoch() {
    time_t t = time(nullptr);
    return t > VALID_EPOCH ? (uint32_t)t : 0;
}

// The epoch time of an earlier millis() reading, or 0 if the clock isn't set.
inline uint32_t epochAt(uint32_t ms) {
    uint32_t now = nowEpoch();
    return now ? now - (millis() - ms) / 1000 : 0;
}
