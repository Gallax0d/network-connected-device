# Test Plan and Results

## Test environment

- Simulator: Wokwi ESP32 simulator
- Simulated board: ESP32
- Simulated sensor: MPU6050
- MQTT broker: `broker.hivemq.com:1883`
- MQTT topic: `lab/esp32-mpu6050-wokwi/mpu6050`
- Laptop receiver: `mosquitto_sub`
- Test date recorded: 18 December 2026

## Results summary

| Test | Result | Observation |
|---|---|---|
| Sensor initialisation | PASS (Wokwi) | Serial Monitor reported `MPU6050 ready.` |
| MQTT publishing | PASS (Wokwi) | JSON sensor payloads appeared in the laptop subscriber under the expected topic. |
| Offline buffering | PASS (Wokwi) | During the simulated 15-second outage, pending queue count increased from 1 through 7; reading #8 was added as Wi-Fi restoration began. |
| Reconnection | PASS (Wokwi) | Serial Monitor reported MQTT connection success after the simulated outage ended. |
| Backlog publishing | PASS (Wokwi) | Readings #1 through #9 were accepted for publishing in ascending ID order; new readings continued afterwards. |
| Physical ESP32 test | NOT RUN | The supplied evidence is from Wokwi, not a physical board. |

## Reproduce the Wokwi test

1. Open an ESP32 Wokwi project.
2. Add an MPU6050 and wire VCC→3V3, GND→GND, SDA→GPIO 21 and SCL→GPIO 22.
3. Add a Pushbutton with one side connected to GPIO 18 and the other to GND.
4. Add the libraries from `libraries.txt` and create `secrets.h` from `secrets.example.h`.
5. Start the simulation.
6. Start the laptop subscriber:

   ```bash
   DEVICE_ID=esp32-mpu6050-wokwi ./tools/subscribe.sh
   ```

7. Press the button once to start a 15-second simulated Wi-Fi outage.
8. Observe the Serial Monitor queue count increase while the laptop receives no new messages during the outage.
9. Wait for Wi-Fi/MQTT to reconnect and verify the queued IDs are published oldest-first.
10. Keep the laptop subscriber output and Wokwi Serial Monitor output separate when capturing evidence; label each screenshot by what it actually shows.

## Evidence files

- `evidence/wokwi-serial-outage-recovery.txt` — Serial Monitor transcript showing the queue growing, reconnecting and attempting oldest-first backlog publishing.
- `evidence/mqtt-subscriber-output.txt` — MQTT subscriber transcript showing JSON readings arriving at the laptop.
- `evidence/screenshots/` — five supplied screenshots of the laptop MQTT subscriber. The final screenshot also shows a changed sensor reading after movement.
- `evidence/screenshots/README.md` — explains what the screenshots show and why sequence IDs restart in later captures.

The screenshots show the subscriber terminal, not the Wokwi Serial Monitor. The outage and reconnection sequence is recorded in the separate Serial Monitor transcript. All evidence is from Wokwi simulation; it is not evidence of a physical ESP32 test.

## Notes

`PubSubClient.publish()` uses QoS 0 in this project. A successful return is not an end-to-end delivery acknowledgement. The project demonstrates the required offline queue and reconnect flow but does not claim exactly-once delivery.
