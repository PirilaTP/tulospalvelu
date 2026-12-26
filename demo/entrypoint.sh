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

# HTTPS with Caddy's own certificate when asked for (see Caddyfile).
if [ "${DEMO_TLS:-off}" = internal ]; then
    if [ -z "${DEMO_HOST:-}" ]; then
        echo "DEMO_TLS=internal needs DEMO_HOST (the name or IP address browsers use)"
        exit 1
    fi
    export DEMO_SCHEME=https
else
    # Unset, not empty: the Caddyfile's {$DEMO_HOST:...} defaults apply only then.
    export DEMO_TLS=off DEMO_SCHEME=http
    unset DEMO_HOST
fi

# The cookie Caddy sets after the password (see Caddyfile), new at every start.
DEMO_COOKIE="$(random)"
export DEMO_COOKIE

mkdir -p /data/mosquitto
MQTT_PASSWORD="$(random)"
rm -f /data/mosquitto/passwords
mosquitto_passwd -c -b /data/mosquitto/passwords tulospalvelu "$MQTT_PASSWORD" 2>/dev/null

mosquitto -c /opt/demo/mosquitto.conf &
caddy run --config /opt/demo/Caddyfile --adapter caddyfile &
java -Xmx256m --enable-native-access=ALL-UNNAMED -jar /opt/demo/ohjaamo.jar \
    --demo.home=/opt/tulospalvelu --demo.data-dir=/data/kisa \
    --demo.mqtt-password="$MQTT_PASSWORD" &

wait -n
echo "A service stopped; stopping the container."
kill $(jobs -p) 2>/dev/null || true
wait
exit 1
