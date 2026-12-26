# Demokontti

Yksi Docker-kontti, jossa pyörii pieni kisaverkko tutustumista ja demoamista varten:

| Osa | Mitä se on |
|---|---|
| **Ohjaamo** (`ohjaamo/`) | Vaadin-sovellus, josta kaikki ohjataan: kahden HkMaalin ruudut selaimessa (xterm.js), uudelleenkäynnistys, kisan nollaus ja linkit muihin osiin |
| **HkMaali MA** | Linux-versio, tulospalvelun keskuskone (viestissä ViestiMaali) |
| **HkMaali M2** | Linux-versio, maalikone, yhteydessä MA:han (viestissä ViestiMaali) |
| **Simulaattori SI** | ohjaamon sisällä oleva työasema, yhteydessä MA:han; simuloidut juoksijat |
| **Webadmin J1** | `webadmin/`, yhteydessä MA:han |
| **live-mqtt MQ** | `live-mqtt/`, oma työasemansa, yhteydessä MA:han; julkaisee tulokset MQTT:hen |
| **Kuuluttajan näkymä** | `announcer/`, Caddyn tarjoilema polussa `/announcer/`; lukee MQTT:tä selaimessa |
| **Mosquitto** | MQTT-välittäjä (WebSocket polussa `/mqtt`) |
| **Caddy** | Kontin ainoa portti 8080, yksi yhteinen salasana kaikelle |

Asemat puhuvat keskenään UDP:llä kontin sisällä (127.0.0.1), kuten kisatoimiston koneet
lähiverkossa. Kilpailu valitaan nollauksessa:

- **Henkilökohtainen:** `TPsource/V52/Tests/data/hk/kevat2025`, kevään 2025
  suunnistuskilpailu ennen lähtöä, 1 493 kilpailijaa, nimet ja numerot vaihdettu.
- **Viesti:** `TPsource/V52/Tests/data/juk/smviesti2026`, SM-viesti 2026, 22 sarjaa,
  653 joukkuetta, 3 osuutta, nimet ja kortit vaihdettu. MA ja M2 ajavat ViestiMaalia;
  webadmin ja live-mqtt tunnistavat viestin aineistosta.

## Kokeile omalla koneella

Tarvitaan Docker (Docker Desktop tai Docker Engine, jossa BuildKit eli buildx).

```sh
git clone https://github.com/PirilaTP/tulospalvelu.git
cd tulospalvelu/demo
DEMO_PASSWORD=salasana docker compose up --build
```

Compose käynnistää kaksi demoa samasta imagesta: henkilökohtainen kisa
<http://localhost:8080> ja viesti <http://localhost:8081>, käyttäjä `demo`, salasana kuten
yllä. Ensimmäinen käännös kestää useita minuutteja (HkMaali, ViestiMaali, Java-osat ja
selainosat käännetään kontissa). Ctrl-C pysäyttää.

Ilman composea, repon juuresta:

```sh
docker build -f demo/Dockerfile -t tulospalvelu-demo .
docker run --rm -p 8080:8080 -e DEMO_PASSWORD=salasana tulospalvelu-demo
```

Jos `DEMO_PASSWORD` puuttuu, kontti arpoo salasanan ja kirjoittaa sen lokiin.

## Väliaikaisesti palvelimelle

Palvelimella tarvitaan Docker Engine ja compose-plugin (`docker compose version`), git ja
noin 4 Gt muistia (käännös; ajossa kaksi demoa vievät enintään 1,5 Gt kumpikin).

```sh
git clone https://github.com/PirilaTP/tulospalvelu.git
cd tulospalvelu
git checkout demo-viesti
screen
DEMO_PASSWORD=salasana demo/serve.sh
```

`serve.sh` kääntää imagen ja käynnistää molemmat demot etualalle; tulostaa osoitteet ja
salasanan (arpoo sen, jos `DEMO_PASSWORD` puuttuu). **Ctrl-C** pysäyttää ne.

| Muuttuja | Oletus | |
|---|---|---|
| `DEMO_PORT_HK` | `18080` | henkilökohtaisen kisan portti |
| `DEMO_PORT_RELAY` | `18081` | viestin portti |
| `DEMO_HOST` | ei | palvelimen nimi tai IP-osoite: HTTPS Caddyn omalla varmenteella (selain varoittaa kerran per osoite) |
| `DEMO_PASSWORD` | arvotaan | yhteinen salasana |

```sh
DEMO_HOST=demo.example.org DEMO_PORT_HK=9443 DEMO_PORT_RELAY=9444 demo/serve.sh
demo/serve.sh -d          # taustalle; pysäytys: demo/serve.sh down
demo/serve.sh down -v     # pysäytys ja tietojen poisto (seuraava käynnistys alusta)
git pull && demo/serve.sh # päivitys: käännetään uudelleen, tiedot säilyvät
```

Oikea varmenne (Let's Encrypt) onnistuu, jos palvelimella on jo käänteinen välityspalvelin
(nginx, Caddy, Traefik): ohjaa se demon porttiin (HTTP, WebSocketit mukaan lukien) ja jätä
`DEMO_HOST` pois. Palomuurissa riittää avata nämä kaksi porttia.

## Käyttö

- **Ruudut:** kaikki kävijät näkevät samat HkMaali-ruudut. Paina *Ota vuoro*, niin näppäimesi
  menevät ohjelmalle; vuoro siirtyy seuraavalle, joka sen ottaa, ja vapautuu itsestään
  kolmen minuutin hiljaisuuden jälkeen.
- Ruutu on harmaa, kun näppäimet eivät mene sille (ei vuoroa tai ei näppäimistön
  fokusta), joten näkee, kumpaan on kirjoittamassa.
- **Kokeiltavaa:** maaliaika M2:lla (*L)askenta*, kilpailijanumero, aika, `+`) näkyy MA:lla
  ja kuuluttajan näkymässä; emit-koodin vaihto webadminissa (*Card Change*) näkyy
  molemmilla HkMaaleilla (*K)orjaukset*). Viestissä webadminin *Joukkueet*-näkymässä
  vaihdetaan juoksijoita ja kortteja.
- **Nollaa kisa** palauttaa kaikkien asemien tiedot alkutilaan (valittuna henkilökohtainen
  kisa tai viesti) ja siirtää lähtöajat tähän päivään (viestissä sarjojen lähtöajat): ensimmäinen lähtö 5 minuutin päästä tai 20/60 minuuttia sitten, lähtövälit
  kuten kisassa tai 2–4 kertaa tiheämmin. *Kelaa nykyhetkeen* kirjoittaa valmiiksi sen,
  mitä simuloidut juoksijat olisivat jo tehneet, joten kisassa on heti maaliintulijoita.
  Kontin käynnistyessä kisa nollataan näin: alkoi tunti sitten, lähdöt 4 kertaa
  tiheämmin, kelattu, simulointi käynnissä. Yöllinen nollaus:
  `DEMO_RESET_CRON="0 0 4 * * *"` (Springin cron-muoto).
- **Kilpailun simulointi:** neljäs työasema SI (ohjaamon sisällä, yhteydessä MA:han)
  lähettää juoksijoiden väliajat, maaliajan ja leimantarkastuksen tuloksen
  aikajärjestyksessä, joko tapahtuman 2–10 sekunnin välein tai lähtöaikojen mukaan.
  Juoksuaika on radan pituus kertaa sarjan ja iän mukaan arvottu vauhti; noin 3 % ei
  lähde, 2 % keskeyttää ja 1,5 % hylätään. Kilpailijat, joille kävijä on jo kirjannut
  tuloksen tai tilan, ohitetaan. Viestissä joukkueet etenevät osuus kerrallaan
  (väliajat ja vaihto, viimeisellä osuudella maali); noin 1 % joukkueista ei lähde, juoksija
  keskeyttää 1,2 %:n todennäköisyydellä osuutta kohden ja 1,5 % hylätään maalissa.

## Asetukset (ympäristömuuttujat)

| Muuttuja | Oletus | Merkitys |
|---|---|---|
| `DEMO_PASSWORD` | arvotaan | yhteinen salasana (HTTP Basic) |
| `DEMO_USER` | `demo` | käyttäjätunnus |
| `DEMO_RESET_CRON` | ei käytössä | ajastettu nollaus (säilyttää valitun kilpailun) |
| `DEMO_TLS`, `DEMO_HOST` | ei | `DEMO_TLS=internal` ja `DEMO_HOST=<nimi tai IP>`: HTTPS Caddyn omalla varmenteella (`serve.sh` asettaa nämä) |
| `DEMO_MODE` | `INDIVIDUAL` | kilpailu ensimmäisellä käynnistyksellä: `INDIVIDUAL` tai `RELAY` |
| `DEMO_API_KEY` | ei käytössä | webadminin REST-rajapinnan avain (`webadmin/API.md`) |
| `TZ` | `Europe/Helsinki` | kellonajat HkMaalissa ja MQTT-rajapinnassa |

Tiedot ovat taltiossa `/data` (compose: `hk-data` ja `viesti-data`); `docker compose down -v` poistaa ne.

## Puolijulkinen palvelin

- Avaa vain portti 8080, mieluiten oman käänteisen välityspalvelimen (TLS) takaa. Kisaverkon
  UDP-portteja ei ole tarkoitus avata: protokollassa ei ole todennusta, ja auditoinnissa on
  verkosta saavutettavia avoimia vikoja (`doc/arkkitehtuuri/rekisteri/havainnot.md`).
- Kontissa ei ole salaisuuksia (MQTT-julkaisijan salasana arvotaan joka käynnistyksessä).
  Ohjelmat ajetaan tavallisena käyttäjänä, ja niiden tiedot ovat taltiossa `/data`. Kävijät
  eivät voi muokata asetustiedostoja
  (`laskenta.cfg`), joten HkMaalin automaattitiedoston komento (`system()`) ei ole heidän
  ulottuvillaan.
- Rajaa muisti (compose: `mem_limit`), ja harkitse ulospäin suuntautuvan liikenteen
  estämistä.

## Rakenne

- `Dockerfile` kääntää HkMaalin ja ViestiMaalin (`TPsource/V52/Makefile`), pirila-commin, pirila-stationin,
  webadminin, live-mqtt:n, kuuluttajan näkymän ja ohjaamon, ja kokoaa ajokontin (JRE,
  mosquitto, Caddy, tini).
- `entrypoint.sh` arpoo live-mqtt:n MQTT-salasanan, käynnistää mosquiton, Caddyn ja
  ohjaamon; jos jokin niistä pysähtyy, kontti pysähtyy (compose käynnistää sen uudelleen).
- Ohjaamo (`ohjaamo/`, Spring Boot ja Vaadin) käynnistää HkMaalit pseudopäätteillä (pty4j)
  sekä webadminin ja live-mqtt:n omina prosesseinaan, ja kirjoittaa asemille asetukset
  (`DemoNetwork.java`). HkMaalin ruutu
  piirretään kokonaan uudelleen, kun uusi katsoja avaa sivun (SIGWINCH,
  `TPsource/V52/posix/terminal.cpp`).
