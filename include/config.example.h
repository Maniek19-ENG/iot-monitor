/**
 * config.example.h - configuration template
 *
 * Copy this file to include/config.h and fill in your own values.
 * include/config.h is listed in .gitignore so your Wi-Fi credentials
 * never end up in the repository.
 */
#ifndef CONFIG_H
#define CONFIG_H

/* ---------- Wi-Fi ---------- */
#define WIFI_SSID           "your-wifi-name"
#define WIFI_PASSWORD       "your-wifi-password"
#define WIFI_TIMEOUT_MS     15000          /* give up after 15 s          */

/* ---------- MQTT ---------- */
#define MQTT_HOST           "broker.hivemq.com"   /* public test broker   */
#define MQTT_PORT           1883
#define MQTT_USER           ""             /* empty = anonymous           */
#define MQTT_PASS           ""
#define MQTT_BASE_TOPIC     "iot-monitor/demo-01" /* pick something unique */
#define MQTT_MAX_RETRIES    5

/* ---------- Sensor ---------- */
#define DHT_PIN             4              /* GPIO with the DHT22 data pin */
#define SENSOR_READ_RETRIES 5

/* ---------- Power management ---------- */
#define ENABLE_DEEP_SLEEP   true           /* false = stay awake (debug)   */
#define SLEEP_SECONDS       60             /* measurement interval         */

#endif /* CONFIG_H */
