# ESP32 Network-Connected Sensor with MQTT Offline Buffering

An IoT sensor demonstration built with an ESP32 and MPU6050. The ESP32 samples accelerometer, gyroscope and temperature data, publishes JSON messages over Wi-Fi using MQTT, buffers samples during a network outage, and publishes the queued readings after reconnecting.

**Test status:** The end-to-end workflow has been exercised in the Wokwi simulator. The supplied transcripts record normal MQTT delivery, a 15-second simulated Wi-Fi outage, offline queue growth, reconnection, and oldest-first backlog publishing. Physical ESP32 hardware testing has not been claimed.

## Features

- MPU6050 readings over I²C.
- Wi-Fi connectivity and MQTT publishing.
- Periodic Wi-Fi and MQTT reconnection attempts.
- Fixed-size 60-reading FIFO ring buffer in RAM.
- Continues sampling while Wi-Fi is unavailable.
- Publishes buffered readings oldest-first after reconnecting.
- Queue overflow policy: discard the oldest reading and count the drop.
- Wokwi pushbutton to trigger a 15-second simulated Wi-Fi outage.
- Elapsed-time scheduling using `millis()` rather than `delay()` in `loop()`.

## Hardware

- ESP32 DevKit (ESP32-WROOM-32 class board)
- MPU6050 / GY-521 breakout
- Jumper wires and USB data cable
- Wi-Fi access point with internet access

### Wiring: MPU6050 to ESP32

| MPU6050 | ESP32 | Purpose |
|---|---|---|
| VCC | 3V3 | Power |
| GND | GND | Ground |
| SDA | GPIO 21 | I²C data |
| SCL | GPIO 22 | I²C clock |
| INT, AD0, XCL, XDA | Not connected | Not used by this project |

Use 3.3 V for the sensor supply and signal levels.

### Wokwi outage-test button

Add a Wokwi Pushbutton and connect one electrical side to GPIO 18 and the opposite side to GND. The firmware configures GPIO 18 as `INPUT_PULLUP`. Pressing the button starts a 15-second simulated Wi-Fi outage; the ESP32 continues sampling during this period.

## Software and libraries

- Arduino IDE or Wokwi ESP32 simulator
- ESP32 Arduino board support
- Adafruit MPU6050
- Adafruit Unified Sensor
- PubSubClient by Nick O'Leary
- Mosquitto command-line client (`mosquitto_sub`) for receiving MQTT messages

The library names are also listed in [`libraries.txt`](libraries.txt) for Wokwi.

## Configure the device

The firmware includes `secrets.h`, which is intentionally excluded from Git. Create it from the template:

```bash
cp firmware/esp32_mqtt_offline_buffer/secrets.example.h \
   firmware/esp32_mqtt_offline_buffer/secrets.h
```

For Wokwi, use:

```cpp
#define WIFI_SSID "Wokwi-GUEST"
#define WIFI_PASSWORD ""
#define DEVICE_ID "esp32-mpu6050-wokwi"
```

For physical hardware, replace the Wi-Fi name and password with your own network credentials and choose a unique device ID. Do not commit `secrets.h` or real Wi-Fi credentials.

Open `firmware/esp32_mqtt_offline_buffer/esp32_mqtt_offline_buffer.ino` in Arduino IDE. Install the libraries listed above, select the appropriate ESP32 board (often `ESP32 Dev Module`), upload, and open Serial Monitor at 115200 baud.

## Receive MQTT messages on your laptop

Install Mosquitto clients.

Arch Linux:

```bash
sudo pacman -S mosquitto
```

Debian/Ubuntu:

```bash
sudo apt install mosquitto-clients
```

Start the subscriber using the same device ID configured in `secrets.h`:

```bash
DEVICE_ID=esp32-mpu6050-wokwi ./tools/subscribe.sh
```

Or subscribe directly:

```bash
mosquitto_sub -h broker.hivemq.com -p 1883 \
  -t 'lab/esp32-mpu6050-wokwi/mpu6050' -v
```

The message topic is `lab/<DEVICE_ID>/mpu6050`. Each payload is a JSON object containing a sequence ID, ESP32 uptime, three acceleration values, three angular-velocity values, and temperature.

## How the offline queue works

1. The ESP32 samples the MPU6050 every 2 seconds.
2. Each sample is placed into a 60-entry circular FIFO queue, whether the network is online or offline.
3. When MQTT is connected, the firmware attempts to publish the oldest queued item.
4. The item is removed from the queue when `PubSubClient.publish()` returns true. If publishing fails, the item remains queued and MQTT is disconnected so the reconnect logic can run.
5. After MQTT reconnects, the backlog is published oldest-first, with a 150 ms interval between publish attempts.

At a 2-second sampling interval, 60 entries represent approximately 120 seconds of offline history. If the queue fills, the oldest reading is discarded to make room for the newest reading, and a dropped-reading counter is incremented. The queue is in RAM, so it is cleared by reset or power loss.

## Reconnection behaviour

- Wi-Fi reconnection is attempted periodically when disconnected.
- MQTT reconnection is attempted only when Wi-Fi is available.
- Sampling continues while either connection is unavailable.
- The Wokwi button deliberately disables normal automatic reconnect during the 15-second test window, then calls `WiFi.begin()` to restore the simulated connection.

## Test results

| Requirement | Wokwi result | Evidence |
|---|---|---|
| Sensor initialisation and sampling | Passed; MPU6050 initialised and produced acceleration, gyroscope and temperature readings | [`wokwi-serial-outage-recovery.txt`](evidence/wokwi-serial-outage-recovery.txt), [subscriber screenshots](evidence/screenshots/) |
| Data published over Wi-Fi/MQTT | Passed; JSON messages arrived at the laptop subscriber on the expected topic | [`mqtt-subscriber-output.txt`](evidence/mqtt-subscriber-output.txt), [screenshots](evidence/screenshots/) |
| Sensor values change | Demonstrated; the final subscriber screenshot includes a non-zero movement sample | [05-mqtt-subscriber-sensor-movement.png](evidence/screenshots/05-mqtt-subscriber-sensor-movement.png) |
| Readings buffered while offline | Passed; pending count increased from 1 through 7, then 8 as Wi-Fi restoration began | [`wokwi-serial-outage-recovery.txt`](evidence/wokwi-serial-outage-recovery.txt) |
| Reconnect and publish backlog | Passed in the simulation log; MQTT reconnected and publish attempts for readings #1–#9 occurred in ascending order | [`wokwi-serial-outage-recovery.txt`](evidence/wokwi-serial-outage-recovery.txt) |
| Physical-board validation | Not yet performed | The supplied evidence is from Wokwi, not a physical board |

The evidence folder contains the supplied terminal screenshots and text transcripts. The screenshots show the laptop MQTT subscriber receiving JSON messages; they are not screenshots of the Wokwi Serial Monitor. The Serial Monitor transcript is kept separately and records the simulated outage, queue growth, reconnection, and oldest-first publish attempts. All results are from Wokwi simulation, not physical ESP32 testing.

## Screenshot evidence

The five supplied laptop-terminal captures are stored in [`evidence/screenshots/`](evidence/screenshots/). They show messages received by `mosquitto_sub` on `lab/esp32-mpu6050-wokwi/mpu6050`. Some captures overlap. The subscriber was left open across a simulator restart, so the ESP32 reading ID and `uptime_ms` values start again from a lower value in later captures; these counters are RAM-based and reset on restart.

The final capture also shows the simulated sensor being moved: acceleration and gyroscope values change from their stationary values. The exact outage and reconnect sequence is documented in the Serial Monitor transcript, not in these subscriber screenshots.

### MQTT subscriber receiving telemetry

![MQTT subscriber receiving MPU6050 JSON messages](evidence/screenshots/01-mqtt-subscriber-ids-22-to-25.png)

### Changed sensor readings after movement

![MQTT subscriber showing changed MPU6050 readings](evidence/screenshots/05-mqtt-subscriber-sensor-movement.png)

Other supplied captures: [screenshot 02](evidence/screenshots/02-mqtt-subscriber-capture-notification.png) · [screenshot 03](evidence/screenshots/03-mqtt-subscriber-ids-22-to-26.png) · [screenshot 04](evidence/screenshots/04-mqtt-subscriber-after-simulator-restart.png).

## Limitations and design decisions

- **Public broker:** `broker.hivemq.com:1883` is used to avoid requiring a broker account. It is public and unauthenticated. Use a unique topic and never publish personal or sensitive data.
- **QoS 0:** PubSubClient publishes at QoS 0. A successful `publish()` return indicates that the packet was written to the client connection; it is not an end-to-end broker or subscriber acknowledgement. This implementation is a demonstration of buffering and reconnect behaviour, not a strict exactly-once delivery system.
- **Volatile queue:** the ring buffer is stored in RAM and does not survive resets or power loss.
- **Queue overflow:** the oldest reading is discarded when all 60 slots are occupied.
- **Connection attempts:** sampling and retry scheduling use `millis()` checks and there is no `delay()` in `loop()`. MQTT connection attempts can briefly block, with a configured socket timeout.
- **Simulation versus hardware:** Wokwi verifies the firmware flow in a simulated environment. A physical ESP32/router test is still needed to validate actual wiring, sensor behaviour, RF conditions, and real network recovery.

## Repository structure

```text
network-connected-device/
├── firmware/
│   └── esp32_mqtt_offline_buffer/
│       ├── esp32_mqtt_offline_buffer.ino
│       └── secrets.example.h
├── tools/
│   └── subscribe.sh
├── evidence/
│   ├── README.md
│   ├── mqtt-subscriber-output.txt
│   ├── wokwi-serial-outage-recovery.txt
│   └── screenshots/
│       ├── README.md
│       ├── 01-mqtt-subscriber-ids-22-to-25.png
│       ├── 02-mqtt-subscriber-capture-notification.png
│       ├── 03-mqtt-subscriber-ids-22-to-26.png
│       ├── 04-mqtt-subscriber-after-simulator-restart.png
│       └── 05-mqtt-subscriber-sensor-movement.png
├── .gitignore
├── libraries.txt
├── LICENSE
├── README.md
└── TEST_PLAN.md
```

## Submission checklist

- [x] MQTT sensor publishing demonstrated in Wokwi.
- [x] Offline readings buffered in Wokwi.
- [x] MQTT reconnect and oldest-first backlog publishing demonstrated in Wokwi.
- [x] Source code and setup instructions included.
- [x] MQTT subscriber output transcript included.
- [x] Five supplied MQTT subscriber screenshots included.
- [x] Serial Monitor outage/recovery transcript included.
- [ ] Capture a separate Serial Monitor screenshot if time permits (the supplied screenshots show the laptop subscriber).
- [ ] Test on physical ESP32 + MPU6050 if available.
- [ ] Push this folder to a public GitHub repository.

## License

MIT. See [`LICENSE`](LICENSE).

## Publish to GitHub

Create an empty **public** repository on GitHub named `network-connected-device` (do not initialise it with a README, licence or `.gitignore`). Then, from this project folder:

```bash
git init -b main
git add .
git status
git commit -m "Add ESP32 MQTT offline-buffering project"
git remote add origin https://github.com/YOUR_USERNAME/network-connected-device.git
git push -u origin main
```

Before committing, confirm that no real `secrets.h` file is listed by `git status`. The `.gitignore` excludes it.

## Complete IoT system (Capstone)

This project demonstrates an end-to-end ESP32 telemetry path: sensor acquisition, Wi-Fi transport using MQTT, and a Node-RED / FlowFuse Dashboard 2.0 interface.

### Architecture

See [`docs/system-diagram.md`](docs/system-diagram.md) for the device, transport and application architecture.

### Dashboard setup

1. Install Node-RED and `@flowfuse/node-red-dashboard` (instructions in [`dashboard/README.md`](dashboard/README.md)).
2. Import [`dashboard/flows.json`](dashboard/flows.json) into Node-RED and deploy it.
3. Open `http://localhost:1880/dashboard/`.
4. Confirm the MQTT broker and topic match the firmware configuration.

The dashboard validates telemetry JSON, displays temperature, acceleration and gyroscope readings, and marks the data OFFLINE if no valid sample is received for 10 seconds.

### Power, reliability and security

The prototype is USB-powered, with the ESP32's regulated 3.3 V output supplying the MPU6050. The firmware samples continuously and uses a bounded in-memory FIFO to retain readings during network interruptions before attempting to publish them after reconnection. Because this buffer is in RAM, it is lost on power loss or reset. See the firmware and [`TEST_PLAN.md`](TEST_PLAN.md) for the exact behaviour and validation steps.

Wi-Fi and broker credentials belong in the local secrets/configuration file and must not be committed. Only the example configuration template should be tracked. The public MQTT broker and unauthenticated demo topic are for demonstration only; do not publish sensitive information.

### Validation status

Test outcomes are recorded in [`TEST_PLAN.md`](TEST_PLAN.md). Clearly distinguish simulated/Wokwi results from physical-board results. Do not report a test as passed until it has been run.
