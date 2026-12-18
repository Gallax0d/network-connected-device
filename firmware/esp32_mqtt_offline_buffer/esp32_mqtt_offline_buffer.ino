#include <WiFi.h>
#include <PubSubClient.h>
#include <Wire.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <stdio.h>
#include <stdint.h>

#include "secrets.h"

// Public broker for demonstration only. Do not publish sensitive data here.
static const char MQTT_HOST[] = "broker.hivemq.com";
static const uint16_t MQTT_PORT = 1883;

// Sampling and retry intervals are deliberately independent.
static const uint32_t SAMPLE_INTERVAL_MS = 2000;
static const uint32_t WIFI_RETRY_INTERVAL_MS = 10000;
static const uint32_t MQTT_RETRY_INTERVAL_MS = 5000;
static const uint32_t PUBLISH_INTERVAL_MS = 150;
static const uint32_t SENSOR_RETRY_INTERVAL_MS = 5000;

// Wokwi test control: press the button to simulate a 15-second Wi-Fi outage.
// Wire one side of the pushbutton to GPIO 18 and the opposite side to GND.
static const int OUTAGE_BUTTON_PIN = 18;
static const uint32_t SIMULATED_OUTAGE_MS = 15000;

// 60 readings x 2 seconds = about 2 minutes of offline history.
static const size_t QUEUE_CAPACITY = 60;
static const size_t MQTT_PAYLOAD_CAPACITY = 256;

struct Reading {
  uint32_t id;
  uint32_t uptimeMs;
  float ax;
  float ay;
  float az;
  float gx;
  float gy;
  float gz;
  float temperatureC;
};

Adafruit_MPU6050 mpu;
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);

Reading readingQueue[QUEUE_CAPACITY];
size_t queueHead = 0;
size_t queueCount = 0;
uint32_t nextReadingId = 1;
uint32_t droppedReadings = 0;

bool sensorReady = false;
bool outageActive = false;
bool buttonWasPressed = false;
char mqttClientId[40];
char mqttTopic[128];

uint32_t lastSampleAt = 0;
uint32_t lastWifiAttemptAt = 0;
uint32_t lastMqttAttemptAt = 0;
uint32_t lastPublishAt = 0;
uint32_t lastSensorAttemptAt = 0;
uint32_t outageStartedAt = 0;

static bool intervalElapsed(uint32_t now, uint32_t then, uint32_t interval) {
  // Unsigned subtraction remains valid across millis() rollover.
  return static_cast<uint32_t>(now - then) >= interval;
}

void enqueueReading(const Reading &reading) {
  if (queueCount == QUEUE_CAPACITY) {
    // Keep the newest data by discarding the oldest queued item.
    queueHead = (queueHead + 1) % QUEUE_CAPACITY;
    --queueCount;
    ++droppedReadings;
    Serial.printf("Queue full; dropped oldest reading (total drops: %lu).\n",
                  static_cast<unsigned long>(droppedReadings));
  }

  const size_t tail = (queueHead + queueCount) % QUEUE_CAPACITY;
  readingQueue[tail] = reading;
  ++queueCount;

  Serial.printf("Buffered reading #%lu; pending=%u\n",
                static_cast<unsigned long>(reading.id),
                static_cast<unsigned int>(queueCount));
}

void collectReading(uint32_t now) {
  sensors_event_t accel;
  sensors_event_t gyro;
  sensors_event_t temperature;
  mpu.getEvent(&accel, &gyro, &temperature);

  Reading reading;
  reading.id = nextReadingId++;
  reading.uptimeMs = now;
  reading.ax = accel.acceleration.x;
  reading.ay = accel.acceleration.y;
  reading.az = accel.acceleration.z;
  reading.gx = gyro.gyro.x;
  reading.gy = gyro.gyro.y;
  reading.gz = gyro.gyro.z;
  reading.temperatureC = temperature.temperature;

  enqueueReading(reading);
}

void initialiseSensor() {
  Wire.begin(21, 22); // ESP32 default I2C pins: SDA=21, SCL=22.

  if (mpu.begin()) {
    mpu.setAccelerometerRange(MPU6050_RANGE_8_G);
    mpu.setGyroRange(MPU6050_RANGE_500_DEG);
    mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);
    sensorReady = true;
    Serial.println("MPU6050 ready.");
  } else {
    sensorReady = false;
    Serial.println("MPU6050 not detected; will retry without blocking the loop.");
  }
}

void handleOutageButton(uint32_t now) {
  // INPUT_PULLUP means the button reads LOW while pressed.
  const bool buttonPressed = (digitalRead(OUTAGE_BUTTON_PIN) == LOW);

  // Detect only a new press, not every loop while the button is held down.
  if (buttonPressed && !buttonWasPressed && !outageActive) {
    outageActive = true;
    outageStartedAt = now;

    Serial.println();
    Serial.println("*** SIMULATING 15-SECOND WI-FI OUTAGE ***");
    Serial.println("Sensor sampling continues; readings will be buffered.");

    if (mqtt.connected()) {
      mqtt.disconnect();
    }
    WiFi.disconnect();
  }

  buttonWasPressed = buttonPressed;

  // Restore the configured Wokwi Wi-Fi after the simulated outage.
  if (outageActive && intervalElapsed(now, outageStartedAt, SIMULATED_OUTAGE_MS)) {
    Serial.println();
    Serial.println("*** SIMULATED OUTAGE ENDED: RESTORING WI-FI ***");
    outageActive = false;
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    lastWifiAttemptAt = now;
  }
}

void maintainWifi(uint32_t now) {
  // Do not let the normal reconnect logic cancel the simulated outage.
  if (outageActive) {
    return;
  }

  if (WiFi.status() == WL_CONNECTED) {
    return;
  }

  if (mqtt.connected()) {
    mqtt.disconnect();
  }

  if (intervalElapsed(now, lastWifiAttemptAt, WIFI_RETRY_INTERVAL_MS)) {
    Serial.println("Wi-Fi disconnected; attempting reconnect...");
    WiFi.reconnect();
    lastWifiAttemptAt = now;
  }
}

void maintainMqtt(uint32_t now) {
  if (outageActive || WiFi.status() != WL_CONNECTED) {
    return;
  }

  if (mqtt.connected()) {
    mqtt.loop();
    return;
  }

  if (!intervalElapsed(now, lastMqttAttemptAt, MQTT_RETRY_INTERVAL_MS)) {
    return;
  }

  lastMqttAttemptAt = now;
  Serial.print("Connecting to MQTT broker...");

  if (mqtt.connect(mqttClientId)) {
    Serial.println(" connected.");
    Serial.print("Publishing topic: ");
    Serial.println(mqttTopic);
  } else {
    Serial.printf(" failed (state=%d); will retry.\n", mqtt.state());
  }
}

void publishOldestReading(uint32_t now) {
  if (!mqtt.connected() || queueCount == 0) {
    return;
  }

  if (!intervalElapsed(now, lastPublishAt, PUBLISH_INTERVAL_MS)) {
    return;
  }
  lastPublishAt = now;

  const Reading &reading = readingQueue[queueHead];
  char payload[MQTT_PAYLOAD_CAPACITY];

  const int written = snprintf(
      payload, sizeof(payload),
      "{\"id\":%lu,\"uptime_ms\":%lu,"
      "\"ax_m_s2\":%.2f,\"ay_m_s2\":%.2f,\"az_m_s2\":%.2f,"
      "\"gx_rad_s\":%.3f,\"gy_rad_s\":%.3f,\"gz_rad_s\":%.3f,"
      "\"temperature_c\":%.2f}",
      static_cast<unsigned long>(reading.id),
      static_cast<unsigned long>(reading.uptimeMs),
      reading.ax, reading.ay, reading.az,
      reading.gx, reading.gy, reading.gz,
      reading.temperatureC);

  if (written <= 0 || static_cast<size_t>(written) >= sizeof(payload)) {
    Serial.println("Payload formatting failed; keeping reading queued.");
    return;
  }

  // PubSubClient uses QoS 0. A true return means the packet was written
  // to the client connection; it is not an end-to-end delivery receipt.
  if (mqtt.publish(mqttTopic, payload)) {
    Serial.printf("Publish accepted for reading #%lu; pending before removal=%u\n",
                  static_cast<unsigned long>(reading.id),
                  static_cast<unsigned int>(queueCount));
    queueHead = (queueHead + 1) % QUEUE_CAPACITY;
    --queueCount;
  } else {
    Serial.println("Publish failed; reading retained in queue.");
    mqtt.disconnect();
  }
}

void setup() {
  Serial.begin(115200);
  Serial.println();
  Serial.println("ESP32 MQTT sensor with offline buffering");

  initialiseSensor();

  snprintf(mqttTopic, sizeof(mqttTopic), "lab/%s/mpu6050", DEVICE_ID);
  snprintf(mqttClientId, sizeof(mqttClientId), "esp32-%llx",
           static_cast<unsigned long long>(ESP.getEfuseMac()));

  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setKeepAlive(30);
  mqtt.setSocketTimeout(2);
  mqtt.setBufferSize(MQTT_PAYLOAD_CAPACITY);

  pinMode(OUTAGE_BUTTON_PIN, INPUT_PULLUP);

  WiFi.mode(WIFI_STA);
  // Disable automatic reconnect so the Wokwi outage test is deterministic.
  // The normal maintainWifi() function handles reconnection instead.
  WiFi.setAutoReconnect(false);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.printf("Connecting to Wi-Fi network: %s\n", WIFI_SSID);

  const uint32_t now = millis();
  lastWifiAttemptAt = now;
  lastMqttAttemptAt = now - MQTT_RETRY_INTERVAL_MS; // First MQTT attempt can happen promptly.
  lastSampleAt = now;
  lastSensorAttemptAt = now;
}

void loop() {
  const uint32_t now = millis();

  // Button press simulates a temporary network failure in Wokwi.
  handleOutageButton(now);

  maintainWifi(now);
  maintainMqtt(now);

  if (!sensorReady && intervalElapsed(now, lastSensorAttemptAt, SENSOR_RETRY_INTERVAL_MS)) {
    lastSensorAttemptAt = now;
    initialiseSensor();
  }

  if (sensorReady && intervalElapsed(now, lastSampleAt, SAMPLE_INTERVAL_MS)) {
    lastSampleAt = now;
    collectReading(now);
  }

  publishOldestReading(now);
}
