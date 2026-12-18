// Rock-paper-scissors-lizard-Spock on an ESP32-S3.
//
// The ESP32 joins the home Wi-Fi and serves a one-page game. You pick a move
// in the browser; the ESP32 picks its own with the hardware random number
// generator, works out the winner, keeps score, flashes the on-board RGB LED
// (green: you win, red: you lose, blue: a tie) and logs each round to Serial.

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include "secrets.h"
#include "page.h"

static WebServer server(80);

// ── The game ────────────────────────────────────────────────────────────────

enum Move { ROCK, PAPER, SCISSORS, LIZARD, SPOCK, MOVE_COUNT };

static const char* const MOVE_NAMES[MOVE_COUNT] = {
    "rock", "paper", "scissors", "lizard", "spock"
};

// Each move beats exactly two others; the verb says how.
struct Rule { Move winner; Move loser; const char* verb; };

static const Rule RULES[] = {
    { SCISSORS, PAPER,    "cuts"       },
    { PAPER,    ROCK,     "covers"     },
    { ROCK,     LIZARD,   "crushes"    },
    { LIZARD,   SPOCK,    "poisons"    },
    { SPOCK,    SCISSORS, "smashes"    },
    { SCISSORS, LIZARD,   "decapitates"},
    { LIZARD,   PAPER,    "eats"       },
    { PAPER,    SPOCK,    "disproves"  },
    { SPOCK,    ROCK,     "vaporizes"  },
    { ROCK,     SCISSORS, "crushes"    },
};

static const Rule* findRule(Move winner, Move loser) {
    for (const Rule& r : RULES)
        if (r.winner == winner && r.loser == loser) return &r;
    return nullptr;
}

static int parseMove(const String& name) {
    for (int i = 0; i < MOVE_COUNT; i++)
        if (name.equalsIgnoreCase(MOVE_NAMES[i])) return i;
    return -1;
}

static uint32_t wins = 0, losses = 0, ties = 0;

// ── The on-board RGB LED ────────────────────────────────────────────────────

static uint32_t ledOffAt = 0;

static void flashLed(uint8_t r, uint8_t g, uint8_t b) {
#ifdef RGB_BUILTIN
    neopixelWrite(RGB_BUILTIN, r, g, b);
    ledOffAt = millis() + 600;
#endif
}

static void serviceLed() {
#ifdef RGB_BUILTIN
    if (ledOffAt && (int32_t)(millis() - ledOffAt) >= 0) {
        neopixelWrite(RGB_BUILTIN, 0, 0, 0);
        ledOffAt = 0;
    }
#endif
}

// ── Web handlers ────────────────────────────────────────────────────────────

static String scoreJson() {
    return String("{\"wins\":") + wins + ",\"losses\":" + losses + ",\"ties\":" + ties + "}";
}

static void handlePlay() {
    int you = parseMove(server.arg("move"));
    if (you < 0) {
        server.send(400, "application/json", "{\"error\":\"unknown move\"}");
        return;
    }
    int me = esp_random() % MOVE_COUNT;

    const char* result;
    String detail;
    if (you == me) {
        result = "tie";
        ties++;
        detail = String("We both picked ") + MOVE_NAMES[you] + ".";
        flashLed(0, 0, 40);
    } else if (const Rule* r = findRule((Move)you, (Move)me)) {
        result = "win";
        wins++;
        detail = String(MOVE_NAMES[you]) + " " + r->verb + " " + MOVE_NAMES[me] + ".";
        flashLed(0, 40, 0);
    } else {
        r = findRule((Move)me, (Move)you);
        result = "lose";
        losses++;
        detail = String(MOVE_NAMES[me]) + " " + r->verb + " " + MOVE_NAMES[you] + ".";
        flashLed(40, 0, 0);
    }

    Serial.printf("[GAME] you=%s me=%s -> %s (W%lu L%lu T%lu)\n",
                  MOVE_NAMES[you], MOVE_NAMES[me], result,
                  (unsigned long)wins, (unsigned long)losses, (unsigned long)ties);

    String json = String("{\"you\":\"") + MOVE_NAMES[you] +
                  "\",\"me\":\"" + MOVE_NAMES[me] +
                  "\",\"result\":\"" + result +
                  "\",\"detail\":\"" + detail +
                  "\",\"score\":" + scoreJson() + "}";
    server.send(200, "application/json", json);
}

static void handleReset() {
    wins = losses = ties = 0;
    Serial.println("[GAME] score reset");
    server.send(200, "application/json", String("{\"score\":") + scoreJson() + "}");
}

// ── setup / loop ────────────────────────────────────────────────────────────

static uint32_t lastIpPrint = 0;

void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.println("\nRock-paper-scissors-lizard-Spock starting...");
    flashLed(20, 20, 20);

    Serial.printf("Connecting to %s", WIFI_SSID);
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    for (int i = 0; i < 40 && WiFi.status() != WL_CONNECTED; i++) {
        delay(250);
        Serial.print(".");
    }
    Serial.println();

    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("Wi-Fi failed. Check src/secrets.h. Restarting in 10 s.");
        flashLed(40, 0, 0);
        delay(10000);
        ESP.restart();
    }

    MDNS.begin("rpsls");
    MDNS.addService("http", "tcp", 80);

    server.on("/", HTTP_GET, [] { server.send_P(200, "text/html", PAGE_HTML); });
    server.on("/play", HTTP_GET, handlePlay);
    server.on("/score", HTTP_GET, [] { server.send(200, "application/json", String("{\"score\":") + scoreJson() + "}"); });
    server.on("/reset", HTTP_POST, handleReset);
    server.onNotFound([] { server.send(404, "text/plain", "Not found"); });
    server.begin();

    Serial.printf("Ready. Play at http://rpsls.local/ or http://%s/\n",
                  WiFi.localIP().toString().c_str());
}

void loop() {
    server.handleClient();
    serviceLed();

    // Re-print the address every 10 s so a late serial monitor still sees it.
    uint32_t now = millis();
    if (now - lastIpPrint >= 10000) {
        Serial.printf("http://rpsls.local/ (http://%s/)\n", WiFi.localIP().toString().c_str());
        lastIpPrint = now;
    }
}
