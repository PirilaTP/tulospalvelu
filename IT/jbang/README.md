# JBang IT tests

Java/JBang-pohjaiset integraatiotestit: HkMaali-asemat (Linux- tai macOS-käännös)
paikallisilla UDP-porteilla, webadmin ja MQTT-rajapinta. HkMaalin keskinäiset
käyttäjätarinat Dockerissa ovat erikseen: `TPsource/V52/Tests/integration/`.
Erot/edut:

- KILP.DAT-luku ja -kirjoitus tehdään suoraan **`fi.pirila:pirila-comm-common`**-jarrin
  kautta (`KilpReader`, `TulospalveluProtocol`). Offsetit ja layout-detektointi
  pysyvät synkassa tuotantokoodin kanssa automaattisesti.
- Webadminin UI-ohjaus on **Playwright Java** — sama API kuin webadminin omissa
  Browserless-testeissä. Ei toista runtimea pidettäväksi.
- HkMaali käynnistetään **pty4j**:llä (Linux/macOS PTY).

## Vaatimukset

- `jbang` (>= 0.130, testattu 0.138)
- HkMaali käännetty: `cd TPsource/V52 && make` (tulos `build/Linux/HkMaali` tai `build/Darwin/HkMaali`)
- Testiaineisto on repon `TPsource/V52/Tests/data/hk/`: oletuksena `demo/` (Pekka Pirilän
  demokisa, 20 kilpailijaa, kaksi osaa, tulokset), suurissa testeissä `kevat2025/`
  (1 493 kilpailijaa, ennen lähtöä). Nimet ja numerot on pseudonymisoitu
  (`Tests/data/hk/README.md`).
- Webadmin-jar paketoitu: `cd webadmin && mvn package -DskipTests`
- MQTT-testiin live-mqtt paketoitu: `cd pirila-station && mvn install && cd ../live-mqtt && mvn package -DskipTests`
- pirila-comm ja pirila-station asennettu paikallisrepoon: `cd pirila-comm && mvn install -DskipTests`,
  `cd pirila-station && mvn install`
- Playwrightin chromium: jbang lataa driverin automaattisesti, mutta
  järjestelmäkirjastot (libnss3, libnspr4, libasound2, libcups2 jne.)
  tarvitaan. JBang varoittaa puuttuvista mutta selain ajetaan silti.

## Testit

| Tiedosto | Mitä testaa |
|----------|-------------|
| `EmitChange.java` | Yksi HkMaali, kortin vaihto UI:sta → uudelleenkäynnistys → tarkistus että muutos säilyi. |
| `UdpSync.java` | 2× HkMaali UDP-yhteydellä, kummasta tahansa tehty muutos näkyy toisessa. |
| `ThreeNodeSync.java` | 2× HkMaali + webadmin (tähti, MA = hubi). 6 synkronointi­suuntaa. |
| `FourNodeLahemitO.java` | 4× HkMaali, BE on `lähemit=O`-leimantarkastuskone. Varmistus että lähemit=O ei estä KILPPVT:n vastaanottoa. |
| `FourNodeWithWebadmin.java` | 3× HkMaali (MA, WI, BE-lähemit=O) + webadmin. **12 synkronointi­suuntaa**. |
| `WebadminForward.java` | webadmin → MA → {WI, M2-lähemit=O}. Tuotantoasettelua jäljittelevä forward-bugin regressio. |
| `TwoDayBothOpen.java` | Kaksipäiväinen kisa, kortinvaihto webadminista kun molemmat osat avoinna → muutos kahteen osaan. |
| `TwoDayAfterQualifier.java` | Karsinta jo tuloksellinen → vain finaaliin. |
| `TwoDayAllDone.java` | Kaikki osat valmiina → vaihto viimeiseen osaan. |
| `FourNodeNikondata.java` | Sama topologia kuin FourNodeWithWebadmin, mutta `Tests/data/hk/kevat2025` (1493 kilpailijaa). Tuotantovolyymin sync-testi. |
| `DnsApiE2E.java` | Webadminin DNS-REST-API (`/api/v1/...`) päästä päähän oikeaa HkMaalia vasten: ping→connected, 401/404-vahdit, `/dns`→'E' ja `/open`→'-' etenevät serverin KILP.DAT:iin. Käytä Linuxissa (macOS:n C++ UDP-comm ei toimi). |
| `MqttApiE2E.java` | **Read-only MQTT-rajapinta** (`live-mqtt/MQTT-API.md`) päästä päähän. Synteettinen Netty-peer syöttää oikeita `VAIN_TULOST`-kehyksiä live-mqtt:lle → mosquitto → testi. Kattaa: retained-tilannekuva tilatessa, väliaika (`vali=1`) → `passing/{sarja}/1`, maali (`vali=0`) → `passing/{sarja}/finish` + `FINISHED`, tilamuutos (`vali=valuku+1`) → `DNF`, ja että `valuku=0`-KILPPVT **ei** nollaa väliaikoja. Ei HkMaalia ⇒ toimii myös macOS:llä. Vaatii brokerin: `cd mqtt && docker compose up -d` (muualla: `-Dmqtt.host=...`). Skippaa siististi jos brokeria ei ole. |
| `RelayMqttE2E.java` | **Viestin MQTT-syöte** päästä päähän: Java-peer P1 → ViestiMaali MA → live-mqtt MQ → broker → testi (`Tests/data/juk/smviesti2026`). Kattaa: retained-tilannekuva (`meta/event` `type: relay`, 22 sarjaa, 653 joukkuetta, osuuksien väliaikapisteet), väliaika ja vaihto → `passing/{sarja}/{osuus}/{piste}` joukkueen sijalla ja erolla, joukkueen tila (`RUNNING`, sija 2) ja osuuden keskeytys (`TARKT K`) → `DNF`. Vaatii ViestiMaalin (`make`), live-mqtt:n (`mvn package`) ja brokerin. |
| `RelayForward.java` | **Viesti.** Linux-ViestiMaali (MA) viestin testiaineistolla (`Tests/data/juk/smviesti2026`) ja kaksi pirila-commin viestiyhteyttä (P1, P2). P1 lähettää vajaalle osuudelle juoksijan ja kortin (OSUUST), väliajan ja vaihtoajan (VAIN_TULOST) sekä tilan (TARKT); tarkistetaan, että MA tallentaa ne KILP.DAT:iin ja välittää ne omasta tietueestaan P2:lle. Vaatii `make`:n tuottaman `build/<järjestelmä>/JukMaali`:n. |
| `RelayWebadmin.java` | **Viesti webadminissa.** ViestiMaali (MA), webadmin (J1) viestin testiaineistolla ja Java-asema P2. Playwrightilla: juoksija ja kortti vajaalle osuudelle joukkuenäkymästä → MA tallentaa ja välittää P2:lle; toisen joukkueen kortti torjutaan; P2:n juoksijamuutos näkyy webadminissa. |
| `DnsPirilaE2E.java` | **Koko pino:** HkMaali (server) + webadmin (J1) + [DNS-sovellus](https://github.com/mstahv/dns) (branch `pirila-sync`, ajetaan `mvn spring-boot:test-run`, Testcontainers-Postgres DinD:ssä). Skripti generoi IOF-XML-lähtölistan (bib=kilpno, ~puolella lähtöaika jo ohi), tarjoilee sen DNS:n staattisena tiedostona, ja Playwrightilla luo kilpailun + konfiguroi pirilä-yhteyden. DNS:n ajastettu reconcile merkitsee ohitetut ei lähteneiksi → webadmin → serverin KILP.DAT:iin 'E'; tulevat jäävät avoimiksi. Lisäksi rekisteröi yhden myöhässä lähteneen DNS-näkymästä korttia klikkaamalla ja varmistaa että tila palautuu avoimeksi ('-') serverille asti. **Vaatii Dockerin** (DinD) ja Linuxin. |

## Testidatan generointi (manuaalinen testaus)

`GenerateTwoMachineRace.java` ei ole pass/fail-testi vaan **luo kahden koneen
kisan** käsin testattavaksi (mm. webadminin DNS-REST-API:lle):

- kaksi datahakemistoa localhost-UDP:llä yhteen kytkettynä:
  `test_data_server` (Kone=SE, C++ HkMaali) ja `test_data_J1` (Kone=J1, webadmin).
- lähtölista: yksi satunnainen lähtijä per minuutti, kuluvasta minuutista
  seuraavaan tasatuntiin (tai anna slottien määrä argumenttina). Lähde on
  all-open pre-race -data, joten lähtijät ovat "Avoin" + lähtöaika.
- molempiin `laskenta.cfg`:hin kirjoitetaan `PÄIVÄ=1` (= `VAIHE=1`). Demo-data
  on 2-vaiheinen; tämä kiinnittää HkMaalin 1. vaiheeseen (`k_pv=0`) ja ohittaa
  "Vahvista kilpailupäivä" -kehotteen. Ilman sitä server voi jäädä eri
  vaiheeseen kuin webadminin `vaihe=1`-kättely → C++ hylkää (NAK-silmukka).

```bash
jbang run GenerateTwoMachineRace.java        # nyt → seuraava tasatunti
jbang run GenerateTwoMachineRace.java 60      # 60 minuuttislottia
```

Skripti tulostaa lopuksi käynnistysohjeet (HkMaali server-hakemistoon, webadmin
J1-hakemistoon api-avaimella) ja valmiit curl-esimerkit DNS-API:n kokeiluun.
Generoidut hakemistot ovat `.gitignore`ssa.

## Ajaminen

```bash
cd IT/jbang
jbang run TwoDayBothOpen.java
```

Kukin testi yksittäin (~20–60 s). Ensimmäinen ajo lataa JDK 21:n ja
deps:t (~1 min); seuraavat käyttävät välimuistia.

Kaikki kerralla:
```bash
for t in EmitChange UdpSync ThreeNodeSync FourNodeLahemitO FourNodeWithWebadmin WebadminForward TwoDayBothOpen TwoDayAfterQualifier TwoDayAllDone; do
    jbang run $t.java || echo "FAIL: $t"
done
```

Lokit epäonnistuessa: `/tmp/jb-*.log` ja `/tmp/webadmin-<port>.log`.

## Yhteinen koodi

`Harness.java` jaetaan testien välillä `//SOURCES Harness.java`-direktiivillä.
Tärkeimmät:

- `HkMaali` — pty4j-käärin, daemon-pumpurisäie kerää PTY:n stdout:n
  synkronoituun StringBuilderiin. `acceptAndWait(timeoutSec)` ohittaa
  käynnistyspromptit (J/L/H/Enter/Vahvista). `navigateToKorjaa`,
  `changeEmit`, `escapeToMain`, `readCompetitorEmit`.
- `Webadmin` — Spring Boot -prosessi + Playwright-helperit (`changeEmit`, `checkEmit`).
- `Connection` — record (`localPort`, `peerHost`, `peerPort`, `lahemitSuffix`).
- `setupDataDir(...)` — `Connection...`-vararg-versio. `setupDataDirRaw(...)` täysin custom cfg:lle.
- **`preRaceSourceData()`** — laazyna luotu derivaatti `test_data_prerace/` (demo-aineistosta), jossa
  jokaisen kilpailijan kaikki osat on nollattu (keskhyl/finishTime/ysija = 0).
  Kortinvaihto-testeissä realistinen lähtötilanne (juoksija huomaa väärän kortin
  ennen lähtöä). Default-data säilyy ennallaan tulosvalmistuneille testeille
  (esim. `TwoDayAfterQualifier` joka odottaa pv[0]='T').
- KILP.DAT-apurit (`findRecordByKilpno`, `readPvBadge`, `readPvStatus`,
  `clearPvStatus`, `setPvResult`) käyttävät pirila-comm-common -jarrin
  `KilpReader`ia ja `TulospalveluProtocol`a — offsetit ja layout-detektointi
  pysyvät synkassa tuotantokoodin kanssa automaattisesti.
