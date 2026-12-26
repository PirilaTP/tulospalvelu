#!/bin/bash
# Starts the broker, Caddy and the control application; the container stops
# when any of them stops (docker's restart policy then starts it again).
set -eu

random() { head -c 18 /dev/urandom | base64 | tr -d '/+='; }

export DEMO_USER="${DEMO_USER:-demo}"
if [ -z "${DEMO_PASSWORD:-}" ]; then
    DEMO_PASSWORD="$(random)"
    echo "DEMO_PASSWORD is not set; this start uses: user $DEMO_USER, password $DEMO_PASSWORD"
fi
DEMO_PASSWORD_HASH="$(caddy hash-password --plaintext "$DEMO_PASSWORD")"
export DEMO_PASSWORD_HASH

# Key for the MQTT WebSocket path (see Caddyfile), new at every start.
MQTT_WS_TOKEN="$(random)"
export MQTT_WS_TOKEN

mkdir -p /data/mosquitto
MQTT_PASSWORD="$(random)"
rm -f /data/mosquitto/passwords
mosquitto_passwd -c -b /data/mosquitto/passwords tulospalvelu "$MQTT_PASSWORD" 2>/dev/null

mosquitto -c /opt/demo/mosquitto.conf &
caddy run --config /opt/demo/Caddyfile --adapter caddyfile &
java -Xmx256m --enable-native-access=ALL-UNNAMED -jar /opt/demo/ohjaamo.jar \
    --demo.home=/opt/tulospalvelu --demo.data-dir=/data/kisa \
    --demo.mqtt-password="$MQTT_PASSWORD" --demo.mqtt-ws-token="$MQTT_WS_TOKEN" &

wait -n
echo "A service stopped; stopping the container."
kill $(jobs -p) 2>/dev/null || true
wait
exit 1
