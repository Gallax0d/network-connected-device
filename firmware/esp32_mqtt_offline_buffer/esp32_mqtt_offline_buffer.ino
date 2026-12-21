#include <WiFi.h>
#include <PubSubClient.h>
#include <Wire.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <stdio.h>
#include <stdint.h>
#include <stddef.h>

#include "secrets.h"

/*
  ESP32 + MPU6050 complete IoT firmware

  Features:
    - MPU6050 sampling every 2 seconds.
    - JSON telemetry over MQTT.
    - 60-reading RAM FIFO while Wi-Fi/MQTT is unavailable.
    - Automatic Wi-Fi reconnect, with a single connection attempt at a time.
    - MQTT reconnect and FIFO publishing after network recovery.
    - GPIO 18 button simulates a 15-second Wi-Fi outage in Wokwi.

  secrets.h must define WIFI_SSID, WIFI_PASSWORD, and DEVICE_ID.
  MQTT topic: lab/<DEVICE_ID>/mpu6050

  Wokwi Wi-Fi: Wokwi-GUEST, empty password, channel 6.
*/

static const char MQTT_HOST[] = "broker.hivemq.com";
static const uint16_t MQTT_PORT = 1883;
static const int32_t WIFI_CHANNEL = 6;

static const uint32_t SAMPLE_INTERVAL_MS = 2000;
static const uint32_t WIFI_RETRY_INTERVAL_MS = 5000;
static const uint32_t WIFI_CONNECT_TIMEOUT_MS = 25000;
static const uint32_t INITIAL_WIFI_WAIT_MS = 30000;
static const uint32_t MQTT_RETRY_INTERVAL_MS = 5000;
static const uint32_t PUBLISH_INTERVAL_MS = 150;
static const uint32_t SENSOR_RETRY_INTERVAL_MS = 5000;

static const int OUTAGE_BUTTON_PIN = 18;
static const uint32_t SIMULATED_OUTAGE_MS = 15000;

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
bool wifiWasConnected = false;
bool wifiAttemptActive = false;

char mqttClientId[40];
char mqttTopic[128];

uint32_t lastSampleAt = 0;
uint32_t lastWifiAttemptAt = 0;
uint32_t wifiAttemptStartedAt = 0;
uint32_t lastMqttAttemptAt = 0;
uint32_t lastPublishAt = 0;
uint32_t lastSensorAttemptAt = 0;
uint32_t outageStartedAt = 0;

static bool intervalElapsed(uint32_t now, uint32_t then, uint32_t interval) {
  return static_cast<uint32_t>(now - then) >= interval;
}

void startWifiConnection(const char *reason, uint32_t now) {
  Serial.println();
  Serial.println(reason);
  Serial.print("SSID: ");
  Serial.println(WIFI_SSID);
  Serial.println("Starting Wokwi Wi-Fi association on channel 6...");

  // This is the same connection call verified by the standalone Wi-Fi test.
  // Do not issue another begin() while this attempt is still active.
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD, WIFI_CHANNEL);
  wifiAttemptActive = true;
  wifiAttemptStartedAt = now;
  lastWifiAttemptAt = now;
}

void enqueueReading(const Reading &reading) {
  if (queueCount >= QUEUE_CAPACITY) {
    // Keep the newest data by discarding the oldest queued reading.
    queueHead = (queueHead + 1) % QUEUE_CAPACITY;
    --queueCount;
    ++droppedReadings;
    Serial.printf("Queue full; discarded oldest reading. Total drops: %lu\n",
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
  Wire.begin(21, 22);

  if (mpu.begin()) {
    mpu.setAccelerometerRange(MPU6050_RANGE_8_G);
    mpu.setGyroRange(MPU6050_RANGE_500_DEG);
    mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);
    sensorReady = true;
    Serial.println("MPU6050 detected and initialised.");
  } else {
    sensorReady = false;
    Serial.println("MPU6050 not detected; will retry in the background.");
  }
}

void handleOutageButton(uint32_t now) {
  const bool buttonPressed = (digitalRead(OUTAGE_BUTTON_PIN) == LOW);

  // Begin the test only after Wi-Fi has connected at least once.
  if (buttonPressed && !buttonWasPressed && !outageActive) {
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("Outage test not started: Wi-Fi is not connected.");
    } else {
      outageActive = true;
      outageStartedAt = now;
      Serial.println();
      Serial.println("*** SIMULATING 15-SECOND WI-FI OUTAGE ***");
      Serial.println("Sensor sampling continues; readings will enter the FIFO.");

      if (mqtt.connected()) {
        mqtt.disconnect();
      }

      // Disable auto-reconnect only during the deliberate test outage.
      WiFi.setAutoReconnect(false);
      wifiWasConnected = false;
      wifiAttemptActive = false;
      WiFi.disconnect(false, false);
    }
  }

  buttonWasPressed = buttonPressed;

  if (outageActive && intervalElapsed(now, outageStartedAt, SIMULATED_OUTAGE_MS)) {
    Serial.println();
    Serial.println("*** SIMULATED OUTAGE ENDED: RESTORING WI-FI ***");
    outageActive = false;

    // Restore the normal automatic reconnect behaviour and start one attempt.
    WiFi.setAutoReconnect(true);
    startWifiConnection("Restoring Wi-Fi after simulated outage.", now);
  }
}

void maintainWifi(uint32_t now) {
  if (outageActive) {
    return;
  }

  const wl_status_t status = WiFi.status();

  if (status == WL_CONNECTED) {
    wifiAttemptActive = false;

    if (!wifiWasConnected) {
      wifiWasConnected = true;
      Serial.println();
      Serial.println("Wi-Fi connected successfully.");
      Serial.print("IP address: ");
      Serial.println(WiFi.localIP());
      Serial.print("RSSI: ");
      Serial.print(WiFi.RSSI());
      Serial.println(" dBm");
    }
    return;
  }

  if (wifiWasConnected) {
    wifiWasConnected = false;
    Serial.printf("Wi-Fi connection lost (status=%d). Waiting for auto-reconnect.\n",
                  static_cast<int>(status));
    wifiAttemptActive = true;
    wifiAttemptStartedAt = now;
  }

  if (mqtt.connected()) {
    mqtt.disconnect();
  }

  // The ESP32 Wi-Fi stack is already trying to associate. Let it finish.
  if (wifiAttemptActive) {
    if (!intervalElapsed(now, wifiAttemptStartedAt, WIFI_CONNECT_TIMEOUT_MS)) {
      return;
    }

    Serial.printf("Wi-Fi attempt timed out (status=%d). Will retry.\n",
                  static_cast<int>(status));
    wifiAttemptActive = false;
    WiFi.disconnect(false, false);
    lastWifiAttemptAt = now;
    return;
  }

  if (intervalElapsed(now, lastWifiAttemptAt, WIFI_RETRY_INTERVAL_MS)) {
    startWifiConnection("Retrying Wi-Fi connection.", now);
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
  Serial.printf("Connecting to MQTT broker %s:%u...", MQTT_HOST, MQTT_PORT);

  if (mqtt.connect(mqttClientId)) {
    Serial.println(" connected.");
    Serial.print("Publishing topic: ");
    Serial.println(mqttTopic);
    Serial.printf("Queued readings waiting to publish: %u\n",
                  static_cast<unsigned int>(queueCount));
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
    Serial.println("ERROR: JSON formatting failed; reading remains queued.");
    return;
  }

  // PubSubClient uses QoS 0: success means written to the client connection,
  // not a broker-level or end-to-end delivery acknowledgement.
  if (mqtt.publish(mqttTopic, payload)) {
    Serial.printf("Publish accepted for reading #%lu; pending after removal=%u\n",
                  static_cast<unsigned long>(reading.id),
                  static_cast<unsigned int>(queueCount - 1));
    queueHead = (queueHead + 1) % QUEUE_CAPACITY;
    --queueCount;
  } else {
    Serial.printf("Publish failed for reading #%lu; retaining it in FIFO.\n",
                  static_cast<unsigned long>(reading.id));
    mqtt.disconnect();
  }
}

void setup() {
  Serial.begin(115200);
  delay(100);

  Serial.println();
  Serial.println("========================================");
  Serial.println("ESP32 + MPU6050 MQTT IoT monitor");
  Serial.println("Offline FIFO buffering enabled");
  Serial.println("========================================");

  initialiseSensor();

  snprintf(mqttTopic, sizeof(mqttTopic), "lab/%s/mpu6050", DEVICE_ID);
  snprintf(mqttClientId, sizeof(mqttClientId), "esp32-%llx",
           static_cast<unsigned long long>(ESP.getEfuseMac()));

  Serial.print("MQTT topic: ");
  Serial.println(mqttTopic);

  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setKeepAlive(30);
  mqtt.setSocketTimeout(2);
  mqtt.setBufferSize(MQTT_PAYLOAD_CAPACITY);

  pinMode(OUTAGE_BUTTON_PIN, INPUT_PULLUP);

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);

  const uint32_t now = millis();
  lastSampleAt = now;
  lastSensorAttemptAt = now;
  lastPublishAt = now;
  lastMqttAttemptAt = now - MQTT_RETRY_INTERVAL_MS;

  // Match the Wokwi-documented, standalone Wi-Fi test that connected.
  startWifiConnection("Initial Wi-Fi connection.", now);
  Serial.print("Waiting for initial Wi-Fi connection");

  const uint32_t waitStartedAt = millis();
  while (WiFi.status() != WL_CONNECTED &&
         !intervalElapsed(millis(), waitStartedAt, INITIAL_WIFI_WAIT_MS)) {
    delay(100);  // Yield to the Wi-Fi stack and Wokwi simulator.
    Serial.print(".");
  }

  if (WiFi.status() == WL_CONNECTED) {
    wifiWasConnected = true;
    wifiAttemptActive = false;
    Serial.println(" connected!");
    Serial.print("IP address: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.printf("\nInitial Wi-Fi wait expired (status=%d). Loop will retry.\n",
                  static_cast<int>(WiFi.status()));
  }
}

void loop() {
  const uint32_t now = millis();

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

  // Cooperative yield: the minimal Wi-Fi test succeeds while yielding between
  // status checks. Keep the main loop from becoming a tight, zero-delay loop.
  delay(2);
}
