#pragma once
#include <Arduino.h>

// Network name: the page is served at http://netwatch.local/
#define NETWATCH_HOSTNAME "netwatch"

// ── Uptime checks ───────────────────────────────────────────────────────────

constexpr uint32_t CHECK_INTERVAL_MS = 30 * 1000;  // one round of checks
constexpr int      FAILS_TO_OPEN     = 2;          // failed rounds in a row before an outage is logged
constexpr size_t   MAX_EVENTS        = 200;        // outages and restarts kept in history

constexpr uint32_t DNS_TIMEOUT_MS  = 2000;
constexpr uint32_t HTTP_TIMEOUT_MS = 5000;
constexpr const char* DNS_TEST_NAME = "example.com";

// "Am I online?" pages. Online if either answers with a 2xx status.
constexpr const char* HTTP_TARGETS[] = {
    "http://connectivitycheck.gstatic.com/generate_204",
    "http://www.msftconnecttest.com/connecttest.txt",
};

constexpr const char* NTP_SERVER = "pool.ntp.org";

// ── Device watcher ──────────────────────────────────────────────────────────

constexpr uint32_t SCAN_INTERVAL_MS   = 5 * 60 * 1000;
constexpr uint32_t FIRST_SCAN_AFTER_MS = 20 * 1000;
constexpr size_t   MAX_DEVICES        = 160;
constexpr int      ARP_BATCH          = 8;    // addresses asked per batch (ARP table holds 10)
constexpr int      ARP_ROUNDS         = 2;    // times each address is asked per scan
constexpr uint32_t ARP_SPACING_MS     = 10;   // gap between requests; bursts get dropped
constexpr uint32_t ARP_WAIT_MS        = 250;  // wait for replies after each round

// ── Alerts (ntfy) ───────────────────────────────────────────────────────────
// Turned on by defining NTFY_TOPIC in secrets.h. Anyone who knows the topic
// can read it on the public server, so use a long random name.

constexpr const char* NTFY_SERVER       = "https://ntfy.sh";
constexpr uint32_t    ALERT_TIMEOUT_MS  = 8000;
constexpr uint32_t    ALERT_RETRY_MS    = 30 * 1000;
constexpr size_t      MAX_QUEUED_ALERTS = 20;
