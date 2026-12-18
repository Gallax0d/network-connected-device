# Evidence index

All evidence in this repository is from the Wokwi simulation run on 18 December 2026. No physical ESP32 hardware test is claimed.

## Text transcripts

- [`mqtt-subscriber-output.txt`](mqtt-subscriber-output.txt): JSON telemetry received by the laptop `mosquitto_sub` client.
- [`wokwi-serial-outage-recovery.txt`](wokwi-serial-outage-recovery.txt): Wokwi Serial Monitor output showing the 15-second simulated outage, queued readings, reconnection, and oldest-first publish attempts.

## Screenshots

[`screenshots/`](screenshots/) contains the five screenshots supplied for this submission. They are all captures of the laptop MQTT subscriber terminal, not the Serial Monitor. They show JSON messages on `lab/esp32-mpu6050-wokwi/mpu6050`; the final screenshot also shows a non-zero acceleration/gyroscope reading after the simulated sensor was moved. Some screenshots overlap. The ESP32 sequence ID and uptime restart after a simulator reset because these values are stored in RAM.

See [`screenshots/README.md`](screenshots/README.md) for the individual screenshot notes.
