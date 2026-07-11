# IoT Environmental Monitor — ESP32 + MQTT + Cloud Dashboard

Battery-friendly environmental sensor node built on the **ESP32**. It reads
temperature and humidity from a **DHT22**, publishes the data as JSON over
**MQTT**, and streams it live to a self-contained **web dashboard**. Between
measurements the ESP32 enters **deep sleep**, drawing only microamps.


```
 DHT22 ──▶ ESP32 ──Wi-Fi──▶ MQTT broker ──WebSocket──▶ Web dashboard
              │
              └── deep sleep between measurements (~10 µA)
```

## Features

- **Robust connectivity** — retry logic with exponential back-off for the
  sensor, Wi-Fi and the MQTT broker. A failed cycle never hangs the node;
  it logs the failure and goes back to sleep.
- **Low power** — timer-based deep sleep between measurements. Diagnostic
  counters (boot count, failed reads/uploads) survive sleep in RTC memory.
- **Observable** — retained `status` topic plus an MQTT *Last Will*, so the
  dashboard always knows whether the node is alive.
- **Live dashboard** — single HTML file, no build step. Connects to the
  broker over WebSockets and plots rolling charts with Chart.js.

## Hardware

| Part            | Notes                                   |
|-----------------|-----------------------------------------|
| ESP32 DevKit v1 | any ESP32 dev board works               |
| DHT22 (AM2302)  | data pin → GPIO 4, plus 10 kΩ pull-up to 3V3 |
| optional        | LiFePO4/Li-Ion cell for battery operation |

Wiring: `DHT22 VCC → 3V3`, `GND → GND`, `DATA → GPIO 4` (10 kΩ pull-up
between DATA and 3V3).

## Getting started

1. Install [PlatformIO](https://platformio.org/install) (VS Code extension
   or CLI).
2. Create your config:
   ```bash
   cp include/config.example.h include/config.h
   ```
   Edit `include/config.h`: Wi-Fi credentials and a **unique**
   `MQTT_BASE_TOPIC` (the default public broker is shared by everyone).
3. Build & flash:
   ```bash
   pio run -t upload && pio device monitor
   ```
4. Open `dashboard/index.html` in a browser, enter the same base topic,
   and watch live data arrive.

> The default broker (`broker.hivemq.com`) is a free public test broker —
> great for demos, not for production. Any Mosquitto/EMQX/cloud broker
> works; just change `MQTT_HOST` in `config.h`.

## MQTT interface

| Topic                  | Payload                                        |
|------------------------|------------------------------------------------|
| `BASE/telemetry`       | `{"device":"esp32-...","temperature":22.4,"humidity":48.1,"rssi":-61,"boot_count":42,...}` |
| `BASE/status`          | `online` / `offline` (retained, Last Will)     |

## Power consumption

| State              | Typical current    |
|--------------------|--------------------|
| Deep sleep         | ~10 µA             |
| Measurement + Tx   | 80–160 mA for ~5 s |

At a 60 s interval this averages out to a few mA — months on a single
18650 cell. Set `ENABLE_DEEP_SLEEP false` in `config.h` for a debug
session with continuous logging.

## Project layout

```
├── platformio.ini          build configuration + dependencies
├── src/main.cpp            firmware (one measurement cycle per wake-up)
├── include/config.example.h  configuration template
├── dashboard/index.html    live web dashboard (MQTT over WebSockets)
└── docs/ARCHITECTURE.md    design notes & decisions
```

## License

MIT — see [LICENSE](LICENSE).
