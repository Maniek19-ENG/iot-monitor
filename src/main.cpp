/**
 * IoT Environmental Monitor
 * -------------------------
 * ESP32 firmware that reads temperature and humidity from a DHT22 sensor
 * and publishes the readings as JSON over MQTT.
 *
 * Design goals:
 *   - Robust: retry logic for the sensor, Wi-Fi and the MQTT broker,
 *     with exponential back-off. A failed cycle never hangs the device.
 *   - Low power: the ESP32 spends most of its life in deep sleep and only
 *     wakes up to take a measurement (configurable interval).
 *   - Observable: a retained status topic + MQTT Last Will make it easy
 *     to see on the dashboard whether the node is alive.
 *
 * MQTT topics (BASE = MQTT_BASE_TOPIC from config.h):
 *   BASE/telemetry   JSON: {"temperature":..,"humidity":..,"rssi":..,...}
 *   BASE/status      "online" / "offline"  (retained, offline = Last Will)
 *
 * Author: Mariusz Swistak  |  License: MIT
 */

#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <DHT.h>

#include "config.h"

/* ------------------------------------------------------------------ */
/*  Globals                                                            */
/* ------------------------------------------------------------------ */

static WiFiClient   wifiClient;
static PubSubClient mqtt(wifiClient);
static DHT          dht(DHT_PIN, DHT22);

/* RTC memory survives deep sleep - handy for diagnostics. */
RTC_DATA_ATTR static uint32_t bootCount        = 0;
RTC_DATA_ATTR static uint32_t failedSensorReads = 0;
RTC_DATA_ATTR static uint32_t failedUploads     = 0;

struct Reading {
    float temperature;  /* degrees Celsius   */
    float humidity;     /* percent RH        */
    bool  valid;
};

/* ------------------------------------------------------------------ */
/*  Helpers                                                            */
/* ------------------------------------------------------------------ */

static String deviceId()
{
    uint64_t mac = ESP.getEfuseMac();
    char buf[18];
    snprintf(buf, sizeof(buf), "esp32-%04X%08X",
             (uint16_t)(mac >> 32), (uint32_t)mac);
    return String(buf);
}

/** Enter deep sleep for SLEEP_SECONDS (or idle-loop in debug mode). */
static void goToSleep()
{
    mqtt.disconnect();
    WiFi.disconnect(true);

    if (ENABLE_DEEP_SLEEP) {
        Serial.printf("[power] deep sleep for %d s\n", SLEEP_SECONDS);
        Serial.flush();
        esp_sleep_enable_timer_wakeup((uint64_t)SLEEP_SECONDS * 1000000ULL);
        esp_deep_sleep_start();
        /* never returns */
    } else {
        Serial.printf("[power] debug mode - waiting %d s\n", SLEEP_SECONDS);
        delay((uint32_t)SLEEP_SECONDS * 1000UL);
        ESP.restart();   /* keep the code path identical to a wake-up */
    }
}

/** Read the DHT22, retrying a few times (single reads fail now and then). */
static Reading readSensor()
{
    Reading r = { NAN, NAN, false };

    for (int attempt = 1; attempt <= SENSOR_READ_RETRIES; ++attempt) {
        r.temperature = dht.readTemperature();
        r.humidity    = dht.readHumidity();

        if (!isnan(r.temperature) && !isnan(r.humidity)) {
            r.valid = true;
            Serial.printf("[sensor] %.1f degC  %.1f %%RH (attempt %d)\n",
                          r.temperature, r.humidity, attempt);
            return r;
        }
        Serial.printf("[sensor] read failed (attempt %d/%d)\n",
                      attempt, SENSOR_READ_RETRIES);
        delay(2200);   /* DHT22 needs ~2 s between samples */
    }

    failedSensorReads++;
    return r;
}

/** Connect to Wi-Fi with a hard timeout. Returns true on success. */
static bool connectWiFi()
{
    Serial.printf("[wifi] connecting to \"%s\"", WIFI_SSID);
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED) {
        if (millis() - start > WIFI_TIMEOUT_MS) {
            Serial.println(" timeout!");
            return false;
        }
        delay(250);
        Serial.print('.');
    }
    Serial.printf(" ok (ip=%s rssi=%d dBm)\n",
                  WiFi.localIP().toString().c_str(), WiFi.RSSI());
    return true;
}

/** Connect to the broker with exponential back-off. */
static bool connectMqtt()
{
    mqtt.setServer(MQTT_HOST, MQTT_PORT);
    mqtt.setBufferSize(512);

    const String clientId    = deviceId();
    const String statusTopic = String(MQTT_BASE_TOPIC) + "/status";

    uint32_t backoff = 500;   /* ms, doubles on every failure */

    for (int attempt = 1; attempt <= MQTT_MAX_RETRIES; ++attempt) {
        Serial.printf("[mqtt] connect attempt %d/%d ... ",
                      attempt, MQTT_MAX_RETRIES);

        /* Last Will: broker publishes "offline" if we vanish ungracefully. */
        bool ok = mqtt.connect(clientId.c_str(),
                               MQTT_USER[0] ? MQTT_USER : nullptr,
                               MQTT_PASS[0] ? MQTT_PASS : nullptr,
                               statusTopic.c_str(),
                               1,      /* will QoS       */
                               true,   /* will retained  */
                               "offline");
        if (ok) {
            Serial.println("ok");
            mqtt.publish(statusTopic.c_str(), "online", true);
            return true;
        }

        Serial.printf("failed (rc=%d), retrying in %lu ms\n",
                      mqtt.state(), (unsigned long)backoff);
        delay(backoff);
        backoff = min(backoff * 2, (uint32_t)8000);
    }
    return false;
}

/** Serialise the reading + diagnostics to JSON and publish it. */
static bool publishTelemetry(const Reading &r)
{
    JsonDocument doc;
    doc["device"]       = deviceId();
    doc["temperature"]  = serialized(String(r.temperature, 1));
    doc["humidity"]     = serialized(String(r.humidity, 1));
    doc["rssi"]         = WiFi.RSSI();
    doc["boot_count"]   = bootCount;
    doc["failed_reads"] = failedSensorReads;
    doc["uptime_ms"]    = millis();

    char payload[512];
    size_t n = serializeJson(doc, payload, sizeof(payload));

    const String topic = String(MQTT_BASE_TOPIC) + "/telemetry";
    bool ok = mqtt.publish(topic.c_str(), (const uint8_t *)payload, n, false);

    Serial.printf("[mqtt] %s -> %s : %s\n",
                  ok ? "published" : "PUBLISH FAILED",
                  topic.c_str(), payload);

    /* Give the TCP stack a moment to flush before we cut the power. */
    mqtt.loop();
    delay(100);
    return ok;
}

/* ------------------------------------------------------------------ */
/*  One measurement cycle per wake-up                                  */
/* ------------------------------------------------------------------ */

void setup()
{
    Serial.begin(115200);
    delay(100);

    bootCount++;
    Serial.printf("\n=== IoT Environmental Monitor | boot #%lu ===\n",
                  (unsigned long)bootCount);

    dht.begin();
    delay(2000);            /* DHT22 warm-up after power-on            */

    Reading r = readSensor();
    if (!r.valid) {
        Serial.println("[sensor] giving up this cycle");
        goToSleep();
        return;
    }

    if (!connectWiFi()) {
        failedUploads++;
        goToSleep();
        return;
    }

    if (!connectMqtt() || !publishTelemetry(r)) {
        failedUploads++;
    }

    goToSleep();
}

void loop()
{
    /* Never reached: every cycle ends in deep sleep or restart. */
}
