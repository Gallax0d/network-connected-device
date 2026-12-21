# System architecture

```mermaid
flowchart LR
    subgraph Device["Device layer"]
        MPU["MPU6050 sensor"]
        ESP["ESP32 microcontroller"]
        FIFO["60-reading RAM FIFO"]
        MPU <-->|"I2C"| ESP
        ESP <--> FIFO
        POWER["USB 5 V input / on-board regulation"] --> ESP
        ESP -->|"3.3 V and GND"| MPU
    end

    subgraph Transport["Transport layer"]
        WIFI["2.4 GHz Wi-Fi"]
        MQTT["MQTT broker
broker.hivemq.com:1883"]
    end

    subgraph Application["Application / presentation layer"]
        NR["Node-RED MQTT subscriber
JSON validation and freshness check"]
        DASH["FlowFuse Dashboard 2.0"]
        USER["User's web browser"]
    end

    ESP -->|"Wi-Fi / MQTT publish"| WIFI
    WIFI --> MQTT
    MQTT -->|"MQTT subscribe"| NR
    NR --> DASH
    DASH --> USER
```

## Data flow

1. The MPU6050 measures acceleration, angular velocity and temperature.
2. The ESP32 samples the sensor on its configured interval and serializes readings as JSON.
3. The ESP32 publishes telemetry to the configured MQTT topic over Wi-Fi.
4. When the broker is unavailable, the firmware stores readings in its bounded in-memory FIFO and attempts reconnection; queued readings are sent after connectivity returns.
5. Node-RED subscribes to the topic, validates the JSON fields and forwards the latest values to the dashboard.
6. The dashboard shows the latest sensor values and changes its freshness status to OFFLINE if no valid telemetry arrives for 10 seconds.

## Power and reliability decisions

- The demo is USB-powered; the ESP32's regulated 3.3 V rail powers the MPU6050. Connect grounds together.
- This is a continuously sampling demo, so Wi-Fi remains enabled rather than using deep sleep.
- The firmware's 60-entry FIFO is volatile RAM: it protects readings during a network outage but does not survive ESP32 power loss or reset.
- A full buffer follows the firmware's configured overflow policy (document the exact policy implemented in the sketch).
- The demo uses an unauthenticated public MQTT broker and is not suitable for sensitive data or production deployment.

> Validation note: describe Wokwi/simulation and physical-board tests separately. Do not claim physical hardware validation unless it was actually performed.
