# A workstation for the integration tests: HkMaali and JukMaali built from this
# source tree (TPsource/V52 is the build context), run with the stdio console back
# end, which writes the screen to /data/screen.txt.  See README.md.
FROM debian:trixie-slim AS build
RUN apt-get update \
 && apt-get install -y --no-install-recommends g++ make python3 \
 && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY . .
RUN make -j"$(nproc)" HkMaali JukMaali BUILD=/out

FROM debian:trixie-slim
# iptables: tests block single directions of traffic between workstations.
RUN apt-get update \
 && apt-get install -y --no-install-recommends iptables \
 && rm -rf /var/lib/apt/lists/*
COPY --from=build /out/HkMaali /out/JukMaali /usr/local/bin/
ENV TP_CONSOLE=stdio TP_CONSOLE_DUMP=/data/screen.txt
WORKDIR /data
CMD ["HkMaali"]
