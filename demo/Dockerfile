# The demo container: two HkMaali (or, for a relay, ViestiMaali) workstations, webadmin, the live results feed
# live-mqtt, an MQTT broker, the announcer view and the control application
# (ohjaamo) behind Caddy, all on one machine. See README.md.
#
#   docker build -f demo/Dockerfile -t tulospalvelu-demo .      (repository root)
#   docker run -p 8080:8080 -e DEMO_PASSWORD=salasana tulospalvelu-demo

# --- HkMaali, Linux build (TPsource/V52/Makefile) ---------------------------
FROM eclipse-temurin:21-jdk-noble AS hkmaali
RUN apt-get update \
    && apt-get install -y --no-install-recommends g++ make python3 \
    && rm -rf /var/lib/apt/lists/*
COPY TPsource/V52 /src/TPsource/V52
WORKDIR /src/TPsource/V52
RUN make -j"$(nproc)" && cp build/Linux/HkMaali build/Linux/JukMaali /

# --- Java: pirila-comm, pirila-station, webadmin, live-mqtt, ohjaamo; announcer
FROM eclipse-temurin:21-jdk-noble AS java
COPY --from=maven:3.9-eclipse-temurin-21-noble /usr/share/maven /usr/share/maven
COPY --from=node:24-bookworm-slim /usr/local/bin/node /usr/local/bin/node
COPY --from=node:24-bookworm-slim /usr/local/lib/node_modules /usr/local/lib/node_modules
# libatomic1: the node that the Vaadin build downloads for itself needs it.
RUN apt-get update && apt-get install -y --no-install-recommends libatomic1 \
    && rm -rf /var/lib/apt/lists/*
RUN ln -s /usr/share/maven/bin/mvn /usr/local/bin/mvn \
    && ln -s ../lib/node_modules/npm/bin/npm-cli.js /usr/local/bin/npm \
    && ln -s ../lib/node_modules/npm/bin/npx-cli.js /usr/local/bin/npx
WORKDIR /src
COPY pirila-comm pirila-comm
RUN --mount=type=cache,target=/root/.m2 cd pirila-comm && mvn -B -q install -DskipTests
COPY pirila-station pirila-station
RUN --mount=type=cache,target=/root/.m2 cd pirila-station && mvn -B -q install -DskipTests
COPY webadmin webadmin
RUN --mount=type=cache,target=/root/.m2 cd webadmin \
    && mvn -B -q package -DskipTests \
    && cp target/webadmin-*.jar /webadmin.jar
COPY live-mqtt live-mqtt
RUN --mount=type=cache,target=/root/.m2 cd live-mqtt \
    && mvn -B -q package -DskipTests \
    && cp target/live-mqtt.jar /live-mqtt.jar
COPY announcer announcer
RUN cd announcer && npm ci --no-audit --no-fund && npm run build && cp -r dist /announcer
COPY demo/ohjaamo demo/ohjaamo
RUN --mount=type=cache,target=/root/.m2 cd demo/ohjaamo \
    && mvn -B -q package -DskipTests \
    && cp target/ohjaamo.jar /ohjaamo.jar

# --- Runtime ------------------------------------------------------------------
FROM eclipse-temurin:21-jre-noble
RUN apt-get update \
    && apt-get install -y --no-install-recommends mosquitto tini procps \
    && rm -rf /var/lib/apt/lists/*
COPY --from=caddy:2 /usr/bin/caddy /usr/bin/caddy
RUN useradd --create-home --shell /usr/sbin/nologin demo \
    && mkdir -p /data && chown demo:demo /data
COPY --from=hkmaali /HkMaali /JukMaali /opt/tulospalvelu/
COPY TPsource/V52/Tests/data/hk/kevat2025 /opt/tulospalvelu/data/kevat2025
COPY TPsource/V52/Tests/data/juk/smviesti2026 /opt/tulospalvelu/data/smviesti2026
COPY --from=java /webadmin.jar /opt/tulospalvelu/webadmin.jar
COPY --from=java /live-mqtt.jar /opt/tulospalvelu/live-mqtt.jar
COPY --from=java /announcer /opt/demo/announcer
COPY --from=java /ohjaamo.jar /opt/demo/ohjaamo.jar
COPY mqtt/acl /opt/demo/acl
COPY demo/Caddyfile demo/mosquitto.conf demo/entrypoint.sh /opt/demo/
USER demo
# HkMaali keeps clock times in local time; the announcer shows them in the
# browser's. Finnish time unless the run sets TZ.
ENV HOME=/home/demo XDG_DATA_HOME=/data XDG_CONFIG_HOME=/data TZ=Europe/Helsinki
VOLUME /data
EXPOSE 8080
ENTRYPOINT ["/usr/bin/tini", "--", "/opt/demo/entrypoint.sh"]
