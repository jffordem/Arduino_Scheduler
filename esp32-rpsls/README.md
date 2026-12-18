# ESP32 Rock-Paper-Scissors-Lizard-Spock

A small web game for the ESP32-S3-DevKitC-1, used to check that the dev environment works end to end: build, upload, serial monitor, Wi-Fi and web server.

The ESP32 joins your Wi-Fi and serves the game at **http://rpsls.local/**. Pick a move; the ESP32 picks one with its hardware random number generator and keeps score. The on-board RGB LED flashes green when you win, red when you lose and blue on a tie, and each round is logged to the serial monitor.

## Setup

1. Create `src/secrets.h` (git ignores it):

   ```cpp
   #pragma once
   #define WIFI_SSID     "your-network"
   #define WIFI_PASSWORD "your-password"
   ```

2. Connect the board's **UART** USB-C port (the CH343 serial bridge).
3. Flash and watch the log:

   ```
   pio run -t upload
   pio device monitor
   ```

4. Open the address the log prints.

PlatformIO picks the serial port automatically. If it chooses the wrong one, add `upload_port = COMx` and `monitor_port = COMx` to `platformio.ini`.

## Endpoints

| Path | Method | What it does |
|---|---|---|
| `/` | GET | The game page |
| `/play?move=rock` | GET | Play a round: `rock`, `paper`, `scissors`, `lizard` or `spock` |
| `/score` | GET | The current score |
| `/reset` | POST | Reset the score |
