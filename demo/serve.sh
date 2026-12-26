#!/bin/sh
# Builds the demo image (everything is compiled in the build) and runs both
# demos, the individual competition and the relay, in the foreground: Ctrl-C
# stops them. Run it e.g. in screen on a server with a checkout of the repo.
#
#   demo/serve.sh                 ports 18080 (individual) and 18081 (relay)
#   DEMO_PORT_HK=9001 DEMO_PORT_RELAY=9002 demo/serve.sh
#   DEMO_HOST=demo.example.org demo/serve.sh     HTTPS, self-signed certificate
#   DEMO_PASSWORD=salasana demo/serve.sh         else one is drawn and printed
#   demo/serve.sh -d              in the background; stop: demo/serve.sh down
#
# Data is kept in docker volumes between runs; "demo/serve.sh down -v" removes it.
set -eu
cd "$(dirname "$0")"
PROJECT=tulospalvelu-demo

if [ "${1:-}" = down ]; then
    shift
    exec docker compose -p "$PROJECT" down "$@"
fi

if [ -z "${DEMO_PASSWORD:-}" ]; then
    DEMO_PASSWORD="$(head -c 12 /dev/urandom | base64 | tr -d '/+=')"
fi
export DEMO_PASSWORD
export DEMO_PORT_HK="${DEMO_PORT_HK:-18080}"
export DEMO_PORT_RELAY="${DEMO_PORT_RELAY:-18081}"
if [ -n "${DEMO_HOST:-}" ]; then
    export DEMO_TLS=internal
    scheme=https
    host="$DEMO_HOST"
else
    export DEMO_TLS=off
    scheme=http
    host="$(hostname -f 2>/dev/null || hostname)"
fi

cat <<INFO
Tulospalvelun demo
  henkilökohtainen kisa  $scheme://$host:$DEMO_PORT_HK
  viesti                 $scheme://$host:$DEMO_PORT_RELAY
  käyttäjä demo, salasana $DEMO_PASSWORD
The first build takes several minutes. Ctrl-C stops the demos.
INFO

exec docker compose -p "$PROJECT" up --build "$@"
