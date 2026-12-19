# netwatch: home network monitor

An ESP32-S3-DevKitC-1 that sits on the home Wi-Fi and does two jobs, shown at **http://netwatch.local/**:

- **Uptime logger.** Every 30 seconds it checks, in order: its own Wi-Fi, the router (ping), the DNS server (a direct lookup of `example.com`), and the internet (Google's and Microsoft's "am I online?" pages). When the internet is unreachable for two checks in a row it logs an outage, blamed on the first link that failed. The Status tab shows the current state, a 24-hour availability bar in 5-minute slots, and the history of outages and restarts.
- **Device watcher.** Every 5 minutes it asks every address on the local /24 network for its hardware (MAC) address over ARP. The first scan becomes the baseline. Any device seen after that is flagged **new** on the Devices tab until you name it or press OK.

Outages, restarts and the device list are saved to flash (LittleFS), so they survive a power cut. The 24-hour bar is kept in memory and starts over after a restart.

## Setup

1. Create `src/secrets.h` (git ignores it):

   ```cpp
   #pragma once
   #define WIFI_SSID     "your-network"
   #define WIFI_PASSWORD "your-password"
   ```

2. Connect the board's **UART** USB-C port and flash:

   ```
   pio run -t upload
   pio device monitor
   ```

3. Open http://netwatch.local/, or the IP address the serial log prints.

The web page is built into the firmware, so there's no separate filesystem upload. Settings such as intervals and test addresses are in `src/Config.h`.

## Reading the results

| Status | Meaning |
|---|---|
| Online | The "am I online?" page loaded. |
| Wi-Fi down | netwatch itself lost Wi-Fi. That can mean the access point is down, or just this board. |
| Router not responding | The router stopped answering ping. Only used if the router has answered ping before; some routers never do. |
| DNS not answering | The router answers, but the DNS server didn't return an address for `example.com`. |
| Internet down | The router and DNS answered, but neither test page loaded: usually the ISP. |

Devices tagged **private** use a random MAC address, which phones and laptops often do. Such a device can reappear as a new device after it changes address. The watcher only sees devices that are awake and answer ARP, so sleeping phones show as not seen until they wake.

## Serial log

```
[NET] start -> ok (router ok 8ms, dns ok 30ms, internet ok 111ms)
[NET] outage started: internet
[NET] outage over after 95s
[DEV] scan: 18 online, 0 new, 18 known
[DEV] NEW device 3c:22:fb:12:34:56 at 192.168.1.142
```

## API

| Path | Method | What it does |
|---|---|---|
| `/api/status` | GET | Current state, last check, 24-hour slots, events |
| `/api/devices` | GET | All known devices |
| `/api/devices/update` | POST | `mac`, plus `name` and/or `ack=1` |
| `/api/devices/forget` | POST | `mac`: remove a device from the list |
| `/api/scan` | POST | Scan now |
