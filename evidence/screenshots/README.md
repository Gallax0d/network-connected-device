# MQTT subscriber screenshots

These five screenshots were supplied from the laptop terminal running `mosquitto_sub` against:

```text
broker.hivemq.com:1883
lab/esp32-mpu6050-wokwi/mpu6050
```

They show JSON telemetry arriving at the laptop subscriber. The final screenshot also shows a changed accelerometer/gyroscope sample after the simulated sensor was moved.

The captures overlap and span more than one simulator run. The reading ID and `uptime_ms` values restart at 1 and a lower uptime after the ESP32 simulation is restarted. This is expected because the sequence counter and uptime are held in RAM; they are not persistent across a restart. The second screenshot contains a desktop screenshot notification and is retained because it was one of the five supplied captures.

**Evidence distinction:** These images are MQTT subscriber screenshots. The separate [`wokwi-serial-outage-recovery.txt`](../wokwi-serial-outage-recovery.txt) transcript records the Serial Monitor output for the simulated outage, queue growth, reconnection, and oldest-first publish attempts. The supplied screenshots do not show the Serial Monitor itself.
