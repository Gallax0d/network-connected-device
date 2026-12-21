# Test plan and evidence

Record actual outcomes before submitting. Do not mark a test PASS until you have run it.

| ID | Test | Procedure | Expected result | Result |
|---|---|---|---|---|
| T1 | MQTT telemetry | Run the firmware/simulation and open the Node-RED dashboard | Temperature, accelerometer and gyroscope fields update | PENDING |
| T2 | Dashboard freshness | Stop the publisher for more than 10 seconds | Dashboard status changes to OFFLINE while retaining last values | PENDING |
| T3 | Network outage | Interrupt Wi-Fi/broker access while firmware is sampling | Firmware buffers readings and reports the queue state in serial output | PENDING |
| T4 | Recovery | Restore connectivity | Firmware reconnects and publishes queued data according to its implementation | PENDING |
| T5 | Secret hygiene | Run `git status --ignored` and inspect staged files | Real credentials are not tracked or committed; only an example config is public | PENDING |
| T6 | Reproducibility | Follow README setup on a clean Node-RED user directory | Flow imports and dashboard opens | PENDING |

## Quick dashboard smoke test (without the ESP32)

This publishes one synthetic sample to the demo topic. It verifies the dashboard path only; it is **not** evidence of sensor or firmware operation.

Install Mosquitto client tools if needed, then run:

```bash
mosquitto_pub -h broker.hivemq.com -p 1883 \
  -t 'lab/esp32-mpu6050-wokwi/mpu6050' \
  -m '{"id":999,"uptime_ms":123000,"temperature_c":28.5,"ax_m_s2":0.12,"ay_m_s2":0.24,"az_m_s2":9.72,"gx_rad_s":0.01,"gy_rad_s":0.02,"gz_rad_s":0.03}'
```

Expected: the dashboard shows the sample values and ONLINE. After 10 seconds with no further valid samples, it shows OFFLINE.

## Evidence to capture

Add real screenshots to `evidence/screenshots/`:

- `dashboard-online.png`: dashboard showing received telemetry.
- `dashboard-offline.png`: dashboard after the 10-second freshness timeout.
- `serial-recovery.png`: serial output showing the firmware's reconnect and buffer-flush behaviour.

Caption each image with whether the result came from Wokwi or physical hardware.
