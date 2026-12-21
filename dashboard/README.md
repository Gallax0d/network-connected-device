# Node-RED dashboard

This folder contains an importable Node-RED flow for the ESP32 + MPU6050 telemetry project.

## Requirements

- Node-RED
- FlowFuse Dashboard 2.0 (`@flowfuse/node-red-dashboard`)
- Internet access from the Node-RED host to the MQTT broker

## Install and run

From your Node-RED user directory (normally `~/.node-red`):

```bash
npm install @flowfuse/node-red-dashboard
node-red
```

In the Node-RED editor (`http://localhost:1880`):

1. Select **Import** from the menu.
2. Choose `dashboard/flows.json` from this repository.
3. Deploy.
4. Open `http://localhost:1880/dashboard/`.

The imported MQTT input subscribes to:

`lab/esp32-mpu6050-wokwi/mpu6050`

Broker: `broker.hivemq.com`, port `1883`, MQTT 3.1.1, anonymous demo access.

If the firmware uses a different topic or broker, edit the MQTT input and broker configuration in Node-RED to match it. The flow expects these JSON numeric fields:

- `temperature_c`
- `ax_m_s2`, `ay_m_s2`, `az_m_s2`
- `gx_rad_s`, `gy_rad_s`, `gz_rad_s`

It also displays `id` and `uptime_ms` when present. Malformed payloads and payloads missing required sensor fields are ignored and reported in the Node-RED debug log. The dashboard marks telemetry OFFLINE after 10 seconds without a valid sample.

## Security note

The public HiveMQ broker is used only to keep this demonstration easy to reproduce. Public MQTT topics are not private: do not publish passwords, personal data, or sensitive telemetry. Use a private broker, authentication, topic ACLs and TLS for deployment.
