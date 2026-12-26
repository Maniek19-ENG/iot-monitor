# Design notes

## Why one cycle per wake-up?

The firmware is intentionally structured as *wake → measure → publish →
sleep*, with everything in `setup()` and an empty `loop()`. Deep sleep on
the ESP32 is effectively a reboot (only RTC memory survives), so a classic
superloop would be dead code. This shape also makes the happy path and
every failure path explicit: each stage either succeeds or the node goes
back to sleep and tries again next cycle.

## Failure handling

| Failure            | Strategy                                          |
|--------------------|---------------------------------------------------|
| DHT22 read NaN     | up to 5 retries, 2.2 s apart (sensor sample rate) |
| Wi-Fi association  | hard 15 s timeout, then sleep                     |
| MQTT connect       | 5 attempts, exponential back-off 0.5 s → 8 s      |
| Publish            | failure counted in RTC memory, visible in telemetry |

The diagnostic counters (`boot_count`, `failed_reads`) ride along in every
telemetry message, so long-term reliability can be monitored from the
dashboard without serial access.

## Power budget

All figures here are estimates from datasheets, not measurements.

Deep-sleep current on a bare ESP32 module is ~10 µA; on a dev board the
USB-UART bridge and LDO dominate (~1–10 mA). For real battery life use a
bare module or cut the diode/LED paths. The 2 s DHT22 warm-up delay is the
main contributor to awake time; a sensor with an I2C interface (BME280)
would cut the cycle roughly in half.

## Security considerations

- Credentials live in `include/config.h`, which is git-ignored.
- The public demo broker is unauthenticated and unencrypted by design;
  for production swap in TLS (`WiFiClientSecure`, port 8883) and per-device
  credentials. The code paths are isolated in `connectMqtt()`.
