#!/usr/bin/env bash
set -euo pipefail

DEVICE_ID="${DEVICE_ID:-esp32-mpu6050-wokwi}"
MQTT_HOST="${MQTT_HOST:-broker.hivemq.com}"
MQTT_PORT="${MQTT_PORT:-1883}"
MQTT_TOPIC="${MQTT_TOPIC:-lab/${DEVICE_ID}/mpu6050}"

if ! command -v mosquitto_sub >/dev/null 2>&1; then
  echo "Error: mosquitto_sub is not installed." >&2
  echo "Arch Linux: sudo pacman -S mosquitto" >&2
  echo "Debian/Ubuntu: sudo apt install mosquitto-clients" >&2
  exit 127
fi

echo "Broker: ${MQTT_HOST}:${MQTT_PORT}"
echo "Topic:  ${MQTT_TOPIC}"
exec mosquitto_sub -h "$MQTT_HOST" -p "$MQTT_PORT" -t "$MQTT_TOPIC" -v
