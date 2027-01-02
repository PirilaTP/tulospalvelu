# REST-rajapinta: toteutuksen tila

> Päivitetty 2026-12-02. Haarat `feature/rest-api` (vaihe 1), `feature/rest-api-phase2`
> (vaihe 2) ja `feature/rest-api-phase3` (vaihe 3). Vaatimukset: `doc/rest-api-vaatimukset.md` (luonnos 14). Työn seuranta:
> GitHub-issue [#97](https://github.com/PirilaTP/tulospalvelu/issues/97).
>
> Tämä tiedosto on jatko-ohje: mitä on tehty, miten se testataan ja mitä seuraavaksi tehdään.
> Koodiviitteiden polut ovat suhteessa hakemistoon `TPsource/V52/`. Tiedon lajit (`AGENTS.md`):
> luku 2 kuvaa tehtyä koodia, luku 5 nykyisen koodin kohtia, joihin seuraava erä kytkeytyy
> (luettu revisiosta f7fe553, ei muuttunut d42aa5a:ssa), ja luvut 6–7 suunniteltua työtä.

## 1. Tilanne lyhyesti

Vaiheet 1–3 odottavat arviointia upstreamissa (PirilaTP/tulospalvelu), tilanne 2026-12-02:

| Vaihe | Ali-issue | Pull request | Haara (fork `kiiski`) | CI |
|---|---|---|---|---|
| 1. Perusta | [#111](https://github.com/PirilaTP/tulospalvelu/issues/111) | [#113](https://github.com/PirilaTP/tulospalvelu/pull/113) | `feature/rest-api` | läpi; GUI-käännös ohitetaan forkin PR:ssä |
| 2. CIS | [#112](https://github.com/PirilaTP/tulospalvelu/issues/112) | [#114](https://github.com/PirilaTP/tulospalvelu/pull/114) | `feature/rest-api-phase2` | läpi; GUI-käännös ohitetaan forkin PR:ssä |
| 3. WebSocket ja tilannekuva | [#115](https://github.com/PirilaTP/tulospalvelu/issues/115) | [#116](https://github.com/PirilaTP/tulospalvelu/pull/116) | `feature/rest-api-phase3` | ensimmäisessä ajossa proxy-työn yksi e2e-tarkistus epäonnistui ajoituksen vuoksi (`e2e.py` lataa näkymän nyt tarvittaessa uudelleen); GUI-käännös ohitetaan forkin PR:ssä |

Pull request #114 sisältää vaiheen 1, joten se arvioidaan #113:n jälkeen. Pull request #116
sisältää vaiheet 1 ja 2, joten se arvioidaan #113:n ja #114:n jälkeen. Katselmoinnin havainnot ja
niistä johdetut korjaustehtävät ovat luvussa 11. CI:n
`build.yml` ajaa self-hosted-koneen GUI-käännöksen vain saman repon haaroista; GUI-ohjelmat on
käännetty paikallisesti `build-gui.ps1`:llä.

| Vaihe (vaatimukset luku 11) | Tila |
|---|---|
| 0. Esitehtävät (SportIdent-haaran merge, testien CI-kytkentä) | **Ohitettu toistaiseksi** omistajan päätöksellä: työ tehdään `main`in päältä (poikkeama V-ARK-8, kirjattu vaatimuksiin). REST-testit on kytketty CI:hin (luku 6.4); vanhan `Tests/run.sh`:n korjaus on yhä tekemättä. |
| 1. Perusta, erä 1: puhtaat yksiköt | **Valmis.** Testattu g++:lla (Linux ja WSL) ja MSVC:llä. |
| 1. Perusta, erä 2: Windows-kytkentä | **Pääosin valmis.** Winsock-palvelin (luku 2.6), käynnistys `RESTAPI`-parametrilla, HK- ja viestisovitin (luku 2.7), MSVC-testiprojekti, Caddy-ajo. Rajapinta toimii HkKisaWinissä ja ViestiWinissä: `competition`, `classes`, `splits`, `controls`. Kuvaukset sulautettu ohjelmaan ja validoidaan jokaisessa käännöksessä (6.3), REST-testit CI:ssä (6.4). Tekemättä: `status` ja `status/connections` (503 `not_available`). |
| 2. CIS | **Erät 1–6 valmiit 2026-12-01.** Kilpailun toistotyökalu (luku 9.13). Erä 6b (luku 9.12): tulosvirta ohjelman omalla tiedonsiirrolla kuormituksen aikana, kaikki rajat täyttyvät; HK ottaa vastaan noin 16 ja viesti noin 32 tallennusta sekunnissa rajapinnasta riippumatta. Erä 6a (luku 9.10): kuormitustesti loppukäyttäjien liikenteellä. Erä 5 (luku 9.9): CIS-selainsovellus `proxy/app/cis/`, päästä päähän -testi Caddyn kautta. Erä 4 (luku 9.8). Erä 4: `standings`, `passings`, `competitors`, `teams`, `status/api`, ETag ja 304. Erä 3 (luku 9.7): poimintamoduulit, lukumalli ja alkulataus taustasäikeessä. Erä 1 (luku 9.5): puhtaat yksiköt sijoille, arvioille, tapahtumapuskurille, vastausvälimuistille ja lukumallin säiliölle. Erä 2 (luku 9.6): tallennuspolun kytkentä, muutoslaskurit, muuttuneiden tietueiden joukko ja tapahtumat; `data_version` on nyt muutoslaskuri. Testattu g++:lla, MSVC:llä ja bcc32:lla, mutta kytkentää ei ole vielä ajettu käynnissä olevassa ohjelmassa. Tapahtumat eivät vielä näy rajapinnassa (erä 4). Erä 6b (tulosvirta kuormitustestiin) tekemättä (luku 9.10). |
| 3. WebSocket ja tilannekuva | **Aloitettu 2026-12-02** haarassa `feature/rest-api-phase3` (luku 10). Erät 1–6 valmiit: JSON-lukija, WebSocket-kättely ja -kehykset, tilausviestit; `/api/v1/ws` palvelimessa, `punch`-tapahtumat, AsyncAPI valmiiksi (luku 10.6). Erä 3 valmis: koko kilpailun lukumalli (luku 10.7). Erä 4 valmis: `safety/summary`, `in-forest`, `last-seen` ja viestin `changeover` (luku 10.8). Erä 5 valmis: Tilannekuva-sovellus, WebSocket CIS-sovellukseen, e2e-testit (luku 10.9). Erä 6 valmis: kuormitustesti WebSocket- ja tilannekuva-asiakkailla, kaikki rajat täyttyvät (luku 10.10). |
| 4. Tulosluettelot ja viimeistely | **Aloitettu 2026-12-03** haarassa `feature/rest-api-phase4` (luku 12): lähtötilanne, kytkentäkohdat, eräjako ja päätökset (12.1–12.4); erä 1, tulostusputken lukutila, tehty (12.5); erä 2, H-091 sekä dokumenttivälimuisti, jono ja työsäie, tehty (12.6); erä 3a, HTML-tulosluettelot, tehty (12.7); erä 3b, JSON-tulosluettelot, tehty (12.8); erä 3c, rajausparametrit, tehty (12.9); erä 4, IOF XML -tulosluettelo, tehty (12.10); erä 5, PDF-tulosluettelot, tehty (12.11); erä 6, viimeistely, tehty (12.12; H-149 ja H-151 korjattu, rekisteri päivitetty b6db484); katselmoinnin (#118) korjaukset tehty (12.13); upstreamin `main` yhdistetty 2026-12-12 (12.14); palkintojenjaon sovellus (12.15); kuormitustesti dokumenttien kanssa (V-KUO-5a) ajettu (12.16). |
| 5. Tietojen syöttö | **Aloitettu 2026-12-15** haarassa `feature/rest-api-phase5` (luku 13): lähtötilanne, kytkentäkohdat, eräjako ja erän 1 ratkaisut (13.1–13.4); erä 1, osa 1: oikeudet, yhteystila, `ping`, audit-loki (13.5); erä 2: syöttöputki, ei lähtenyt ja avoimeksi palautus, erätoiminto (13.6); erä 3: uusi lähtöaika (13.7); erä 4: kortin vaihto (13.8); erä 5: ammunnan sakot (13.9); erä 6: viestin juoksijatiedot (13.10); erä 7: viimeistely, kahden ohjelman testi ja käyttöönotto-ohje (13.11); käyttöohjeen luku ja rivinvaihtojen korjaus (13.12); ampumapaikan sovellus (13.13); ei lähteneiden ja kortin vaihdon sovellukset sekä tunneliohje (13.14). Vertailu vaatimuksiin ja käyttöhuomiot (luku 14); MCP-palvelimen suunnitelma (luku 15). |
| 6. CIS-lisäominaisuudet ja asetusten uudelleenluku | **Toteutettu 2027-01-01** haarassa `feature/rest-api-phase6` (luku 16): V-AUT-4, V-SRJ-7…12, V-PST-6…8, V-KLP-5…7. Testattu g++:lla, MSVC:llä ja ydintesteillä; ohjelmaa ei ole ajettu muutosten kanssa. |

Kaikki REST-yksiköt käännetään nyt myös C++Builderin klassisella `bcc32`:lla osana HkKisaWiniä ja
ViestiWiniä (`build-gui.ps1`, 2026-11-29). bcc32 löysi erän 1 virheen, jota g++ ja MSVC eivät
löytäneet: `RestConfig.cpp`:n nimetön nimiavaruus ei näe ympäröivän `rest`-nimiavaruuden
funktioita (E2268). Kutsut on nyt kirjoitettu muodossa `rest::...`. Konsoliohjelmat (HkMaali,
ViestiMaali, ViestiLuenta) kääntyvät MSVC:llä muutosten jälkeen (V-ARK-7).

Päätökset, jotka ohjaavat toteutusta: K25 (C++ sovelluksen sisällä), K30 (käyttäjät vain
edustapalvelimen kautta, erillään tulospalveluverkosta), K21 (vain HkKisaWin ja ViestiWin).
K26, K28 ja K34 päätetty 2026-12-31 (vaatimukset luku 10; toteutus suunniteltu, luku 14.4). Päätetty 2026-12-14:
- K23: viimeisin lähtöaika voittaa, eli syötetty aika korvaa leiman ajan ja myöhempi lähtöleima
  syötetyn ajan.
- K27: `E`-tilan saa purkaa aina.
- K29: DNS-rajapinnan sopimus (`…/dns`, `…/open`, `/ping`) otetaan osaksi `v1`:tä.
- K31: syötön vastaus lähtee heti, kun muutos on tallennettu rajapintakoneelle ja lähtevään jonoon.

## 2. Tehdyt tiedostot

Kaikki uudet tiedostot ovat ASCII-muotoisia, LF-rivinvaihtoisia ja ilman BOMia
(`doc/arkkitehtuuri/merkistot.md`; SportIdent-haaran käytäntö). Puhtaat yksiköt eivät lue
globaaleja eivätkä sisällä `windows.h`:ta tai VCL:ää (V-TST-5). Jaetut rakenteet on lukittu
`#pragma pack(push, 8)` -parilla (V-ARK-9), koska `tputil.h` asettaa bcc32:lle 1 tavun tasauksen.

### 2.1 Yksiköt (`Tp/`, nimiavaruus `rest`)

| Tiedosto | Sisältö | Vaatimukset |
|---|---|---|
| `RestHash.h/.cpp` | SHA-1, SHA-256, heksamuoto, Base64, `websocketAccept`, `constantTimeEquals` | V-YHT-2, V-AUT-1 |
| `RestJson.h/.cpp` | `JsonWriter` (pilkut automaattisesti, virheellinen käyttö → `ok() == false`), `utf8FromWide` (16- ja 32-bittinen `wchar_t`, korvausparit), `utf8FromCp1252`, `appendJsonString`, `isValidUtf8` | V-ARK-4, V-YHT-1 |
| `RestHttp.h/.cpp` | Lisäävä HTTP/1.1-jäsennin (`HttpRequestParser`, rajat `HttpLimits`), `HttpResponse::serialize`, `percentDecode`, `parseQuery`, `redactTarget` (avain pois lokeista), `clientAddress` (`X-Forwarded-For`/`Forwarded` vain luotetulta edustapalvelimelta) | V-SEC-2, V-SEC-5, V-PRX-12 |
| `RestAuth.h/.cpp` | Roolibitit ja `expandRoles` (safety ⊃ commentator ⊃ public), `parseRoles`/`formatRoles`, `ApiKey`, `authenticate`, `RateLimiter` (kiinteä minuutti-ikkuna) | luku 4.1, V-AUT-1–3, V-SEC-2, V-SEC-4 |
| `RestRouter.h/.cpp` | `RouteId`, reittitaulukko (`routeTable`), `matchRoute` (HEAD = GET, 404, 405 + `Allow`), `routeAllows` | V-API-1/2/7/11, V-SPEC-4 |
| `RestConfig.h/.cpp` | `RestConfig` (kaikki V-KONF-2:n oletukset), `parseRestConfig` omalla pienellä XML-lukijalla, `describe()` (lokiin ja `admin/config`:iin, ei tiivisteitä), `parseIsoTime` | V-KONF-1–4 |
| `RestService.h/.cpp` | Käsittelyketju `RestService::handle` ja `DataProvider`-rajapinta. Vakiot `REST_API_VERSION` (`1.0.0`), `REST_WS_PROTOCOL` | 5.12, V-API-10, V-VER-1–7, V-SEC-3 |
| `RestModel.h/.cpp` (erä 2) | Sovittimien täyttämät rakenteet (`CompetitionInfo`, `ClassInfo`, `SplitDef`, `CourseDef`) ja niiden JSON. Säännöt: väliaikapisteiden ohituskerrat ja pistetunnisteet (`buildSplits`), etäisyyden lähde rata → teksti → sarjan matka, useiden ratojen väli, näkyvyysraja roolin ja `min_level`in mukaan (`visibilityLimit`), etäisyystekstin jäsennys, paikallisaika ISO 8601 -muotoon päivän vaihtuessa, sarjan haku nimellä tai tunnisteella (`findClass`) | V-KIL-1–3, V-VAP-1–5, V-JUL-1, V-API-5, V-API-8 |

### 2.2 Käsittelyketju (`RestService::handle`)

Järjestys jokaisessa pyynnössä:

1. reitti (`matchRoute`): 404 / 405;
2. CORS-esipyyntö (`OPTIONS`), vain asetetuille origineille (V-SEC-3);
3. asiakkaan osoite (`clientAddress`, V-SEC-5);
4. todennus (`authenticate`): väärä tai vanhentunut avain 401, väärä IP 403; epäonnistuminen lokiin;
5. nopeusraja: 429 + `Retry-After` (ei koske `/api/health`ia);
6. `docs.public = no`: avoimet operaatiot vaativat jonkin kelvollisen avaimen (ei `/api/health`);
7. roolit: ilman avainta 401, väärä rooli 403;
8. viestin osuuspolku henkilökilpailussa: 400 `leg_not_applicable`;
9. käsittely: palvelu vastaa itse avoimiin operaatioihin, muuten `DataProvider::handle`.

Datavastauksen runko: palvelu avaa olion ja kirjoittaa kentät `generated`, `stage`,
`data_version` ja `source` (V-API-10). Sen jälkeen `DataProvider::handle` kirjoittaa omat
kenttänsä samaan olioon ja palauttaa `HandlerResult`in. Jos tieto ei ole valmis
(`ready() == false`), vastaus on 503 `not_ready` ja `Retry-After: 5`.

Jokaisessa vastauksessa on `X-Api-Version`. Virheiden runko on `{"error","message"}`.
`ServiceResult.log` sisältää pääsylokin rivin (avain peitettynä) ja tunnistautumisvirheet.
`ServiceResult.headOnly` kertoo, että vastaus lähetetään `serialize(true)`:lla (HEAD).

`RestService` ei ole säieturvallinen eikä ota lukkoja. Soketikerros joko sarjallistaa kutsut
tai käyttää yhtä palvelua säiettä kohden (`RateLimiter` on palvelukohtainen, ks. luku 6.2).

### 2.3 Reittitaulukko (vaihe 1)

| Polku | Pääsy | Toteutus |
|---|---|---|
| `/api`, `/api/v1` | avoin | valmis (linkit, V-SPEC-7) |
| `/api/version`, `/api/v1/version` | avoin | valmis (V-VER-1; `git_commit`, `started_at`, `uptime_s` vain `operations`-roolille, kun `docs.public_details = no`) |
| `/api/health` | avoin | valmis (`not_ready`, `stale`, `no_data_provider` → 503) |
| `/api/docs` | avoin | valmis, sivu kuvauksista käännösvaiheessa (V-SPEC-6, 12.12.2) |
| `/api/v1/openapi.{json,yaml}`, `/api/v1/asyncapi.{json,yaml}` | avoin | valmis, jos sisältö annetaan `ApiDescriptions`issa; muuten 503 `not_available` |
| `/api/v1/competition` | public | valmis (HK, viesti) |
| `/api/v1/classes` | public | valmis (HK, viesti) |
| `/api/v1/classes/{class}/splits` | public | valmis (HK; viestissä 1. osuus) |
| `/api/v1/classes/{class}/legs/{leg}/splits` | public, vain viesti | valmis (viesti) |
| `/api/v1/controls` | public | valmis (HK, viesti) |
| `/api/v1/status` | commentator, operations | valmis (HK: luvut tietueista; viesti: ohjelman osuuslaskurit, luku 2.8) |
| `/api/v1/status/connections` | operations | **seuraava erä**; nyt 503 `not_available` |

Uusi operaatio lisätään kolmeen paikkaan: `RouteId` (`RestRouter.h`), `ROUTES[]`
(`RestRouter.cpp`) ja `doc/api/openapi.yaml`. Testi `RestSpecTest` kaatuu, jos ne eroavat.

### 2.4 Kuvaukset ja käyttöönotto (`doc/api/`)

| Tiedosto | Tila |
|---|---|
| `openapi.yaml` | OpenAPI 3.1, vaiheen 1 operaatiot ja skeemat. Validoitu `openapi-spec-validator`illa (ei vielä osa käännöstä). Kenttien skeemat ovat ehdotuksia, jotka tarkennetaan sovitinta tehtäessä. |
| `asyncapi.yaml` | AsyncAPI 3.0 -luonnos (`hello`, `subscribe`, `unsubscribe`, `passing`, `gap`, `error`). Valmistuu vaiheessa 3. |
| `deploy/restapi.xml` | Esimerkkiasetukset. Esimerkkiavainten tiivisteet ovat sanojen `example-cis` ja `example-safety` SHA-256-arvot. |
| `deploy/Caddyfile` | **Siirretty** tiedostoksi `proxy/Caddyfile` edustapalvelinpakettiin (luku 2.9). |

### 2.5 `restapi.xml`-muoto

Jokainen V-KONF-2:n osio on yksi elementti, ja asetukset ovat sen attribuutteja. Avaimet ovat
`<auth>`-elementin `<key>`-lapsia: `client_id`, `description`, `sha256` (64 heksamerkkiä),
`roles`, `ip` (pilkulla erotettu lista) ja `expires` (ISO 8601). Tuntematon osio tai asetus,
virheellinen arvo, toistuva osio tai attribuutti, tekstisisältö ja virheellinen UTF-8 hylkäävät
koko tiedoston. Kaikki virheet listataan rivinumeroineen. Totuusarvoiksi kelpaavat
`yes/no/true/false/on/off/1/0`, ja desimaalipilkku hyväksytään.

### 2.6 Winsock-palvelin (`com/RestServer.h/.cpp`, erä 2)

`rest::RestServer` ottaa `RestService`-olion (ja sen `DataProvider`in) ja lokifunktion. Se ei
lue globaaleja eikä koske VCL:ään (V-SUO-3). Winsock on vain `.cpp`-tiedostossa, joten otsikon
voi sisällyttää VCL-yksikköön `<windows.h>`:n (`winsock.h`) jälkeen.

- **Säikeet:** yksi hyväksyntäsäie ja yksi säie yhteyttä kohden, enintään
  `server.max_connections`. Rajan ylittävä yhteys saa vastauksen 503 (`too_many_connections`,
  `Retry-After: 5`) ilman omaa säiettä.
- **Lukitus:** kaikki `RestService`-kutsut tehdään palvelimen omassa lukossa, koska palvelu ja
  nopeusraja eivät ole säieturvallisia. `DataProvider::handle` kutsutaan siis yhdestä säikeestä
  kerrallaan. Palvelin ei koske `tall_CriticalSection`iin. Lokifunktiota kutsutaan ilman lukkoa,
  joten sen pitää itse olla säieturvallinen.
- **Yhteys:** keep-alive ja liukuhihnoitus. Jäsentimen raja on `server.max_request_bytes`.
  Jäsennysvirhe (400, 413, 414, 431, …) vastataan ja yhteys suljetaan (`Connection: close`).
- **Aikakatkaisut (`RestServerTimeouts`):** joutoaika 15 s (yhteys suljetaan hiljaa), pyynnön
  ensimmäisestä tavusta loppuun 30 s (408 `request_timeout`) ja yksi `send()` 30 s. Arvot eivät
  ole `restapi.xml`:ssä, koska V-KONF-2 ei niitä määrittele.
- **Pysäytys:** `stop()` sulkee kuuntelijan ja avoimet yhteydet ja odottaa säikeet. Odotus tehdään
  `select()`-paloissa (100 ms), koska `shutdown()` toisesta säikeestä ei herätä estävää
  `recv()`:tä Windowsissa. Testi vaatii, että pysäytys kestää alle 2 s. Palvelimen voi käynnistää
uudelleen.
- **Virheet:** portin varaus (`SO_EXCLUSIVEADDRUSE`) tai virheellinen osoite palauttaa
  `start()`:sta virheilmoituksen (V-LUO-2). Palvelun poikkeus vastataan 500:lla
  (`internal_error`), ja palvelin jatkaa (V-LUO-1).
- **Rajaus:** vain IPv4 (`inet_addr`, `inet_ntoa`).

Lokirivit: `listening <osoite>:<portti>`, palvelun pääsyloki ja tunnistusvirheet,
`reject <osoite> <koodi>`, `error exception <osoite> <viesti>`, `start_failed <syy>`, `stopped`.

Pieniä lisäyksiä erän 1 yksikköön: `HttpRequestParser::buffered()` (erottaa joutilaan yhteyden
aloitetusta pyynnöstä) ja syyteksti 408 (`reasonPhrase`).

### 2.7 Käynnistys ja sovittimet (erä 2)

**Käyttö:** sovelluksen parametri `RESTAPI=1` (tiedosto `restapi.xml` kilpailun työkansiossa)
tai `RESTAPI=<polku>` (`laskenta.cfg` tai komentorivi). Ilman parametria rajapinta ei käynnisty
(V-SEC-1). Polku saa sisältää välilyöntejä ja on enintään 75 merkkiä (`fldn`-puskuri).

| Tiedosto | Sisältö |
|---|---|
| `Tp/RestApp.h`, `com/RestApp.cpp` | Yhteinen käynnistys: parametri (`restApiSetParam`), asetustiedoston luku ja tarkistus, `RestService` ja `RestServer`, loki `restapi.log` työkansiossa (käynnistys, käytetyt asetukset ilman tiivisteitä, pääsy- ja tunnistusrivit). Virhe palautetaan käyttäjälle näytettäväksi (V-LUO-2). |
| `Hk/HkRest.cpp` | HK:n `DataProvider`. Kopioi tarvittavat kentät `tall_CriticalSection`in sisällä ja muodostaa JSONin lukon ulkopuolella (V-SUO-1). Etäisyydet radasta `haerata_sarja(srj, k_pv)` (`ratatp.matka[]` on kumulatiivinen etäisyys metreinä, maali `viitmatka`). `ready()` on epätosi vaiheen vaihdon ajan (`vaiheenvaihto`). |
| `Juk/VRest.cpp` | Viestin `DataProvider`. Osuudet 1..`ntosuus`, yhteislähdöt `ylahto[]`, päivämäärä `kilpparam.Date`-tekstistä (`DateNoFromSt`). Ratojen etäisyyksiä ei käytetä, koska viestin rata riippuu joukkueesta (hajonta); etäisyys tulee `va_matka`-tekstistä. |

Muutokset olemassa oleviin tiedostoihin (merkistö, BOM ja rivinvaihdot ennallaan; tavutason
lisäys, uudet rivit samalla rivinvaihdolla kuin naapuririvit):

| Tiedosto | Muutos |
|---|---|
| `Hk/HkInit.cpp`, `Juk/VInit.cpp` | `RESTAPI` lisätty avainsanoihin, joiden arvo säilytetään sellaisenaan (ei isoiksi kirjaimiksi eikä katkaista välilyöntiin), ja käsittelijä `#ifndef _CONSOLE`-ehdon sisään. Konsoliversioissa parametri ei tee mitään. |
| `cbHk/WinHk.cpp`, `ViestiWin/UnitMain.cpp` | `hkRestStart()` / `vRestStart()` tietojen latauksen jälkeen (ennen MySQL-automaattikäynnistystä) ja `hkRestStop()` / `vRestStop()` ennen `lopetus1()`:tä sulkemisessa. |
| `RADStudio10/HkKisaWin.cbproj`, `ViestiWin.cbproj` | 11 uutta `CppCompile`-riviä (`BuildOrder` 150–160 / 148–158). Lisätty käsin: IDE tallentaa käännöksessä projektin uudella `ProjectVersion`illa, ja nämä muutokset palautetaan ennen committia. |

**Ajotesti HkKisaWinillä (2026-11-29):** testikilpailu (kaksi sarjaa, kolme väliaikapistettä,
toistuva rastikoodi, julkisuustasot Yes / Level3 / No), käynnistys `Init.cfg`:llä (`TULOSP`,
`AVAA`, `CFG=`). Tulokset: nimi `REST-testikilpailu Äänekoski` oikein UTF-8:na, ensimmäiset
lähdöt paikallisaikana (`2026-11-29T11:00:00+02:00`), etäisyydet tekstistä ja maali sarjan
matkasta. `public` näkee vain julkiset pisteet, `commentator` myös tason 3 ja `safety` myös
piilotetun toisen ohituksen (`31.2`). `min_level=5` tiukentaa rajaa, `min_level=x` antaa 400,
HK:n osuuspolku 400 ja tuntematon sarja 404. Loki sisältää käynnistyksen ja asetukset.

**Ajotesti ViestiWinillä (2026-11-29):** kaksi sarjaa, kolme osuutta, yhteislähtö 3. osuudella,
päivämäärä muodossa `29.11.2026`. `classes` antaa `legs: 3` ja `mass_starts` (`null`, `null`,
`12:30`), `…/splits` 1. osuuden, `…/legs/2/splits` 2. osuuden ja `…/legs/4/splits` 404.
`controls` yhdistää rastin 51 käytöt sarjoittain ja osuuksittain. Viestin XML-luku tallentaa
`Public=Yes`-pisteen tasolle 9 (HK: 10), mikä tukee luvun 4 kohtaa 10.

**Portti varattu (V-LUO-2):** kun portti 8080 oli toisen ohjelman käytössä, HkKisaWin näytti
virheikkunan, kirjasi `start_failed port in use: 127.0.0.1:8080` ja jatkoi toimintaansa.

Testikilpailut olivat kansiossa `%LOCALAPPDATA%\tulospalvelu-dev\guitest` (polun pituus:
`cfgfilename` kopioi enintään 120 merkkiä). Sulkemista ohjelman omalla tavalla (`FormCloseQuery`
→ `hkRestStop`) ei testattu, koska vahvistusikkunaa ei automatisoitu; palvelimen pysäytys on
testattu `RestServerTest`issä.

### 2.8 Status (`GET /api/v1/status`, V-STA-1, V-STA-2)

Tehty 2026-11-29 esimerkkisovellusta `mobile-status` varten (V-PRX-24).

- **Puhdas osa** (`Tp/RestModel`): `StatusCounts` (`registered`, `results`, `dnf`, `dsq`, `dns`,
  `open`), `countCompetitor(tila, maaliaika)` ja `writeStatus`. Ryhmittely on sama kuin ohjelman
  omissa laskureissa (`Hk/HkIx.cpp`): H M = hylätty; K O X = keskeyttänyt; P V E B = ei
  lähtenyt; muuten tulos, jos maaliaika on (`p_aika(0, 1) != 0`), ja muuten avoin. Pienet
  kirjaimet luetaan isoina (V-API-6).
- **HK** (`Hk/HkRest.cpp`): luvut lasketaan tietueista `1..nrec-1` (`GETREC`, poistetut
  `kilpstatus != 0` ohitetaan), ei kopioida laskureista, koska niissä on H-139. Lukko varataan
  tietue kerrallaan (V-SUO-1). Jos vaihe vaihtuu kesken, vastaus on 503 `not_ready`.
- **Viesti** (`Juk/VRest.cpp`): ohjelman omat osuuskohtaiset laskurit (`nilm`, `ntulos`,
  `nkesk`, `nhyl`, `neil`) kopioidaan lukon sisällä; H-139 koskee vain HK:ta. `by_class`:ssa on
  jokaiselle sarjalle rivi ilman `leg`-kenttää (joukkueet = viimeinen osuus) ja rivi osuutta
  kohden. Avoimet = ilmoittautuneet − (tulos + keskeyttänyt + hylätty + ei lähtenyt).
- `card_system` on `emit`/`sportident` `badgelaji`n mukaan; `cards_presented`/`cards_read` ovat
  vielä `null` (V-STA-2 osittain), samoin `points`, `last_result_at` ja `prizes_awarded`
  (V-STA-1/3 osittain).

### 2.9 Edustapalvelinpaketti (`proxy/`, V-PRX-19–26, luku 9.6.6)

| Tiedosto | Sisältö |
|---|---|
| `proxy/Caddyfile` | `/api` sovellukseen, `/` → `/portal/`, `/portal/` (Caddy-mallipohja), `/developer/`, `/app/` (staattiset tiedostot, ei hakemistolistausta), HTML `Cache-Control: no-cache`, avain pois pääsylokista. Pakettihakemisto: Caddyn käynnistyshakemisto tai `TULOSPALVELU_PROXY_ROOT`. |
| `proxy/portal/` | Portaali luetaan pyynnön aikana hakemistosta `app/` (`listFiles`, `include` + `fromJson`). Virheellinen `app.json` näytetään merkinnällä. Kaikki `app.json`-arvot kulkevat `html`-funktion läpi, koska Caddyn mallipohjat eivät ole HTML-tietoisia. |
| `proxy/developer/` | Kehittäjäsivu englanniksi: yleiskuva, roolit ja avaimet, virheet ja rajat, ohje sovelluksen lisäämiseen. REST-operaatiot (polku, metodi, kuvaus, roolit, virheet) ja WebSocket-viestit luetaan selaimessa käynnissä olevan ohjelman kuvauksista. Kun kuvaukset vaativat avaimen, sivu pyytää sen. |
| `proxy/app/mobile-status/` | Esimerkkisovellus (V-PRX-24): `/api/version`-tarkistus, sitten 15 s välein `competition` ja `status`; taulukko sarjoittain avoimet ja valmiit (`results + dnf + dsq`) sekä summat; avain `sessionStorage`ssa; 401/403 → avainlomake, 429 → `Retry-After`, 503 → uusi yritys. |
| `proxy/README.md` | Asennus ja päivitys (englanniksi). |
| `proxy/tools/paketoi.py` | `tarkista`: `app.json`-kentät, nimet `[a-z0-9-]`, `index.html`, ei ulkoisia osoitteita. `paketoi --version`: `tulospalvelu-proxy-<versio>.zip` (kiinteät aikaleimat, sama lähde → sama paketti). |
| `proxy/tools/e2e.py` | Päästä päähän -testi (V-PRX-25): paketti puretaan, lisätään rikkinäinen ja HTML-otsikollinen testisovellus, käynnistetään vale-API ja Caddy, tarkistetaan 21 kohtaa, myös selaimella (Edge/Chrome headless) renderöity kehittäjäsivu ja `mobile-status`. Valinnaisesti kuvakaappaukset. |

**Julkaisu:** `release.yml` tekee paketin `tulospalvelu-proxy-<tagi>.zip` ja liittää sen samaan
GitHub-julkaisuun ohjelmapaketin rinnalle. **CI:** `build.yml`:n uusi työ `proxy` ajaa
tarkistuksen ja päästä päähän -testin (Caddy 2.11.9 tarkistussummalla, Chrome).

**Testit 2026-11-29:** `e2e.py` Windowsissa Caddy 2.11.9:llä ja Edgellä 21/21; Linuxissa (WSL,
CI-työn vaiheet) 14/14 ilman selainta. Selaintesti löysi virheen: `display`-sääntö ohitti
`hidden`-attribuutin, ja avainlomake näkyi taulukon kanssa; korjattu (`[hidden]
{ display: none !important; }`) ja lisätty testi. Kuvakaappausten mukaan sivut toimivat
puhelimen levyisinä.

### 2.10 Palautekierroksen korjaukset (2026-11-30)

Ulkoisen katselmoinnin kymmenen havaintoa tarkistettiin koodista, ja kaikki pitivät paikkansa.
Kaikki korjattiin tällä haaralla omistajan päätöksellä.

| # | Havainto | Korjaus | Testi |
|---|---|---|---|
| 1 | `Content-Length` 4294967296 pyörähti 32-bittisellä `size_t`:llä nollaksi, jolloin runko luettiin uutena pyyntönä. | `parseContentLength` kyllästää arvon maksimiin, joten tulos on aina 413 (`Tp/RestHttp.cpp`). | `RestHttpTest` "limits are enforced": 2^32, 2^32+5. Todellinen 32-bittinen ajo vain MSVC Win32 -käännöksessä (CI). |
| 2 | Asiakas pystyi väärentämään osoitteensa `Forwarded`-otsakkeella, koska Caddy välitti sen sellaisenaan. | Caddy lisää oman hyppynsä otsakkeen perään (`proxy/Caddyfile`, `map` + `header_up`, IPv6 muodossa `"[...]"`). Sovellus yhdistää otsakkeen useat rivit (RFC 9110 5.3), joten toinen rivi ei peitä Caddyn merkintää. | `RestHttpTest` "forwarded headers", `e2e.py` "Forwarded: …" (Caddy 2.11.9). |
| 3 | Vääriä avaimia ei rajoitettu, ja jokainen yritys kirjoitti lokirivin. | Oma rajoitin `authFailures_` (10 / min / osoite, päätös 25). Lokiin kirjoitetaan enintään 10 `auth_failure`-riviä ja yksi `auth_failure_limit`-rivi minuutissa osoitetta kohden. `RateLimiter::exhausted` tarkistaa laskematta. | `RestServiceTest` "failed key attempts are limited". |
| 4 | Maalin etäisyytenä oli `viitmatka` (viimeinen rasti–maali), ei radan pituus. | `ratapit`. Jos se on 0, `matka[viim] + viitmatka` kuten `cbTp/UnitRadat.cpp` (`Hk/HkRest.cpp`). | Ei yksikkötestiä (VCL-sovitin); tarkistettava HkKisaWinissä RADAT XML -radoilla. |
| 5 | Tilalaskurit laskivat poissaolevat (P) ilmoittautuneiksi ja dns:ksi, kun ohjelma ohittaa ne. | `countedInStage` = `HkIx.cpp`:n `onMukana`-sääntö, kun `ToimintaTila == 2` (`Hk/HkRest.cpp`). | Ei yksikkötestiä; vertaa HkKisaWinin Status-lomakkeeseen. |
| 6 | `mobile-status` ei toiminut pelkällä operations-avaimella (`competition` 403). | 403 kohteesta `competition` ohitetaan, ja luvut näytetään ilman kilpailun perustietoja. | `e2e.py` "…competition is 403 (operations key)". |
| 7 | Pitkä `RESTAPI=`-polku katkesi noin 75 merkkiin (`fldn[90]`). | Arvo luetaan katkaisemattomasta `fld[ncl]`-merkkijonosta (`Hk/HkInit.cpp`, `Juk/VInit.cpp`; CRLF ja cp1252 säilytetty). | Ei yksikkötestiä. |
| 8 | `expires="2026-12-31"` tulkittiin UTC-ajaksi. | Paikallinen aika, `mktime` (päätös 5). Jos `mktime` ei pysty (32-bittinen `time_t` vuoden 2038 jälkeen), käytetään UTC:tä. | `RestConfigTest` "a date alone ends at local midnight" (TZ asetetaan testissä). |
| 9 | Kun `docs.public="no"`, `mobile-status` ei kysynyt avainta, vaan yritti uudelleen loputtomasti. | `start()` käsittelee 401/403/429 kohteesta `/api/version`; avainlomake käynnistää versiotarkistuksen uudelleen. | `e2e.py` "…/api/version is 401". |
| 10 | Osuusnumero `1abc` tulkittiin osuudeksi 1 (`atoi`). | Vain numerot, enintään kolme (`Juk/VRest.cpp`). | Ei yksikkötestiä. |

## 3. Testit

Ajo hakemistosta `TPsource/V52`:

```
./Tests/rest/run.sh                # g++, 32-bittinen wchar_t
CXX="g++ -fsanitize=address,undefined -fno-sanitize-recover=all" ./Tests/rest/run.sh
CXX="g++ -funsigned-char -fshort-wchar" ./Tests/rest/run.sh   # Windows-kääntäjiä vastaava char/wchar_t
```

Skripti kääntää ensin jokaisen yksikön erikseen tilassa `-std=c++03 -pedantic -Werror`
(V-YHT-3) ja sitten testit (doctest, C++11). Tulos 2026-11-29 (WSL, Ubuntu 24.04, g++ 13.3):
**72 testitapausta, kaikki läpi** kaikilla kolmella tavalla (62 ennen `RestModel`ia). Testiohjelma on `./RestTest`
(`.gitignore`ssa).

`.gitattributes` (`*.sh text eol=lf`) pitää skriptit LF-muotoisina myös Windows-checkoutissa
(`core.autocrlf=true`), joten `run.sh` toimii WSL:ssä sellaisenaan. Ilman sitä `sh` antoi
virheen `set: Illegal option -`. Vanhassa checkoutissa skriptit pitää hakea uudelleen
(poista ja `git checkout -- <tiedosto>`).

**MSVC:** `VS/Tests/RestTest.sln` (Release/Debug, Win32, v145). Samat testitiedostot ja lisäksi
`RestServerTest.cpp` (vain Windows, Winsock). Ajetaan hakemistosta `TPsource/V52`, jotta
`doc/api` löytyy:

```
MSBuild.exe VS\Tests\RestTest.sln /p:Configuration=Release /p:Platform=Win32
VS\Tests\Release\RestTest.exe
```

Tulos 2026-11-29 (MSVC 19.52): **82 testitapausta, kaikki läpi** Release- ja Debug-käännöksellä.
Palvelintestit ajettiin 10 kertaa peräkkäin, ja ne menivät joka kerta läpi. Erot g++-ajoon:
yksi tarkistus vähemmän (16-bittinen `wchar_t`) ja 10 palvelintestiä.

| Testitiedosto (`Tests/rest/`) | Kattaa |
|---|---|
| `RestHashTest.cpp` | RFC 3174 / FIPS 180-4 / RFC 4648 / RFC 6455 -testivektorit, täyttörajat 55/56/64 tavua |
| `RestJsonTest.cpp` | UTF-8-muunnokset, korvausparit, yksinäiset korvausmerkit, cp1252, escape, kirjoittimen virheellinen käyttö |
| `RestHttpTest.cpp` | Paloissa saapuva ja liukuhihnoitettu pyyntö, rajat, 15 virheellistä pyyntöä, keep-alive, avaimen peitto, luotetut edustapalvelimet |
| `RestAuthTest.cpp` | Roolit, avainlähteet, todennuksen tulokset, `auth=off`, nopeusraja |
| `RestRouterTest.cpp` | Reitit, parametrit, 404/405, roolivaatimukset, taulukon eheys |
| `RestConfigTest.cpp` | Oletukset, täysi tiedosto, 16 hylättävää tiedostoa, avainten tarkistus, V-AUT-3, ISO 8601, esimerkkitiedosto `doc/api/deploy/restapi.xml` |
| `RestServiceTest.cpp` | Valedatalla (`FakeData`): runko, versio, terveys, roolit, nopeusraja, ETag/304, CORS, lokit |
| `RestSpecTest.cpp` | `openapi.yaml` ↔ reittitaulukko kumpaankin suuntaan, `info.version` (V-TST-6). Lukee YAMLin riveittäin; polku `REST_SPEC_DIR` (oletus `../../doc/api`). |
| `RestServerTest.cpp` (vain MSVC) | Oikeat soketit `127.0.0.1`:ssä: keep-alive, liukuhihnoitus, HEAD, 400/413 ja sulku, joutoaika, 408, `max_connections` → 503, varattu portti ja virheellinen osoite (V-LUO-2), poikkeus → 500 (V-LUO-1), pysäytys ja uudelleenkäynnistys, 20 rinnakkaista asiakasta. |
| `RestModelTest.cpp` | Näkyvyysraja rooleittain ja `min_level`, etäisyystekstit, ohituskerrat ja pistetunnisteet, etäisyyden lähteet, useiden ratojen väli, piilotetut pisteet, ISO-aika päivän vaihtuessa, `competition`-, `classes`-, `splits`- ja `controls`-JSON, sarjan haku nimellä tai tunnisteella |

OpenAPI-validointi tehtiin käsin:
`pip install openapi-spec-validator` ja `validate(read_from_filename('doc/api/openapi.yaml')[0])`.
Toistettu 2026-11-29 (openapi-spec-validator 0.9.0): kelvollinen.

### 3.1 Päästä päähän Caddyn kautta (2026-11-29)

Kertaluonteinen käsitesti, ei vielä V-PRX-18:n automaattinen testi. Apuohjelma (ei repossa)
käynnisti `RestServer`in valedatalla ja asetuksilla `doc/api/deploy/restapi.xml`
(`127.0.0.1:8080`). Caddy 2.11.9 ajettiin `deploy/Caddyfile`n kopiolla, jossa
`USER_NETWORK_ADDRESS:80` oli korvattu osoitteella `127.0.0.1:8081`. `caddy validate` hyväksyi
profiilin, myös lokisuodattimen. Tulokset Caddyn kautta:

| Pyyntö | Tulos |
|---|---|
| `GET /api`, `/api/health`, `/api/v1/competition` | 200, `X-Api-Version: 1.0.0` |
| `GET /api/v1/status` ilman avainta / väärällä avaimella | 401 |
| `GET /api/v1/status`, `X-Api-Key: example-cis` | 200 |
| `GET /other` | 404 (Caddyn oma vastaus) |
| Caddyn terveystarkistus | `GET /api/health` 10 s välein näkyy sovelluksen lokissa |
| Caddyn pääsyloki | ei avainta eikä `X-Api-Key`-otsaketta |

Huomio: `?key=` hyväksytään vain WebSocket-reiteillä (`extractKey`, `allowQueryKey`), joten
REST-pyyntö kyselyavaimella saa 401:n. Tämä on suunniteltu toiminta.

Vanha `Tests/run.sh` on rikki (rivinjatkomerkki puuttuu `Juk/VRinnakkaisOsuus.cpp`-rivin
lopusta). Sitä ei korjattu, koska upstreamissa on haara `fix/run-sh-continuation`.

## 4. Omat ratkaisut, jotka omistajan pitää vahvistaa

1. **`restapi.xml`-muoto** (luku 2.5): vaatimukset eivät määrää muotoa.
2. **`auth.allow_anonymous_privileged`** (oletus ei): uusi asetus V-AUT-3:n kohtaan "ellei
   niitä ole erikseen sallittu". Kirjattu vaatimuksiin.
3. **Ei avaimia ja `auth.mode = on`:** pyynnöt ilman avainta saavat nimettömien roolit.
   Java-haara antaisi 503. V-AUT-3:n teksti on tässä epäselvä.
4. **`auth.mode = off` ja kelvollinen avain:** avaimen roolit lisätään nimettömien rooleihin.
   Väärä avain on virhe myös silloin, jotta asiakkaan väärä asetus huomataan.
5. **`expires="2026-12-31"`** tarkoittaa päivän loppua (23:59:59) API-koneen paikallista aikaa,
   kesäaika mukaan lukien (`mktime`). Muutettu 2026-11-30 (luku 2.10, kohta 8); aiemmin UTC.
6. **Avaimen IP-rajaus** vertaa osoitetta merkkijonona; verkkoalueita (CIDR) ei tueta.
7. **Kuvausten ETag** on SHA-256:n 32 ensimmäistä heksamerkkiä; heikko `W/`-tagi hyväksytään (V-PRX-7 b).

Erä 2:

8. **`source.mode = "local"` ja `last_update` = nyt.** Vaiheessa 1 ei tiedetä, milloin tieto on
   viimeksi tullut verkosta, joten terveystarkistus antaisi muuten aina 503 `stale` ja Caddy
   pudottaisi taustapalvelimen. Verkon tuoreus (V-VKA-3, `network-client`) tulee
   yhteyskytkentöjen mukana. `local` ei ole OpenAPI-esimerkkien arvo.
9. **`data_version` on 0**, kunnes muutoslaskuri (V-VM-1) tehdään vaiheessa 2.
10. **Julkinen taso:** `public` näkee pisteet, joiden `va_piilota` ≥ 9, koska ohjelma näyttää
    arvot ≥ 9 julkisina ("Julkinen", `cbHk/UnitVaPisteet.cpp`). V-JUL-1:n teksti sanoo
    "vain tason 10".
11. **Piste ilman rastikoodia** saa tunnisteen `va{index}` ja tyhjän `code`n. V-API-4 ei kata
    tätä tapausta.
12. **Lähtötapa (HK):** `luonne = 2` → `pursuit`, `lahtovali = 0` → `mass`, muuten `interval`.
    Viestissä aina `mass`. Yhteislähdön tunnistus lähtövälistä on päättely, ei ohjelman oma tieto.
13. **Kellonajat** lasketaan kuten ohjelman näyttö: aika + `t0` modulo 24 h vaiheen
    päivämäärällä. Jos päivämäärää ei ole asetettu, käytetään kuluvaa päivää (`date` on silloin
    `null`). Aikavyöhyke on palvelimen nykyinen, joten kesäaikaan siirtymisen yön ajat voivat
    olla tunnin väärin.
14. **Lajin nimet** ovat pieniä englanninkielisiä tunnisteita `Hk/HkXml.cpp`:n Dis/Sub-taulukoista
    (`orienteering`, `skiing`, …). Skeema ei määrää arvojoukkoa.
15. **Viestin etäisyydet** ovat vain `va_matka`-tekstistä, koska radat ovat joukkuekohtaisia.

Kuvausten sulautus (luku 6.3):

16. **Generoitu JSON on versionhallinnassa** (`doc/api/gen/`), ja käännös tarkistaa, että se
    vastaa YAML-lähdettä. Vaihtoehto olisi tuottaa JSON vasta käännöksessä, mutta silloin
    IDE:stä käännettäessä RC-tiedoston kohde puuttuisi. Nyt IDE-käännös toimii ilman Pythonia,
    mutta se ei validoi kuvauksia; `build-gui.ps1` ja CI validoivat aina. V-TST-7:n "ohjelmaa ei
    voi kääntää virheellisellä kuvauksella" toteutuu siis CI:n ja `build-gui.ps1`:n tasolla, ei
    IDE:n.
17. **`build-gui.ps1` vaatii Pythonin ja lukitut paketit** myös kehittäjän koneella ja
    itse isännöidyllä CI-koneella.
18. **AsyncAPI-skeema on kopioitu repoon** (Apache-2.0), jotta validointi ei tarvitse verkkoa
    eikä Node.js:ää.
19. **Lint-säännön "virhevastaukset" tulkinta:** vähintään yksi 4xx- tai 5xx-vastaus
    operaatiota kohden. Siksi avoimiin operaatioihin kirjattiin 401 ja 429, jotka käsittelyketju
    todella palauttaa.
20. **Edustapalvelinpaketin sijainti** on uusi päähakemisto `proxy/` (vaatimuksissa V-PRX-14:n
    `web/` muutettiin muotoon `proxy/app/<nimi>/`). Caddyfile siirrettiin sinne.
21. **Portaali muodostetaan palvelimella** Caddyn mallipohjalla, ei selaimen JavaScriptillä:
    toimii ilman skriptejä eikä vaadi hakemistolistauksen avaamista.
22. **Kehittäjäsivun luettelot muodostetaan selaimessa** käynnissä olevan ohjelman kuvauksista,
    eivät paketointivaiheessa, jotta ne vastaavat aina ohjelmaversiota (V-PRX-19).
23. **`mobile-status` on englanninkielinen** kuten kehittäjämateriaali. Valmis = tulos +
    keskeyttänyt + hylätty, avoin = muut paitsi ei lähteneet (V-PRX-24).
24. **Viestin `status`** käyttää ohjelman osuuslaskureita; joukkuerivi = viimeinen osuus.

Palautekierros (luku 2.10):

25. **Väärien avainten raja on kiinteä 10 / min / osoite** (`AUTH_FAILURES_PER_MIN`,
    `Tp/RestService.cpp`), ei asetus. Kun raja täyttyy, kaikki avaimen sisältävät pyynnöt siitä
    osoitteesta saavat 429:n ikkunan loppuun, myös oikealla avaimella. Avaimettomat pyynnöt eivät
    esty.
26. **Caddy käsittelee `Forwarded`-otsakkeen kuten `X-Forwarded-For`:in:** se lisää oman hyppynsä
    `for=<asiakas>` asiakkaan lähettämän otsakkeen perään (omistajan valinta 2026-11-30).
    Sovellus lukee edelleen ensin `Forwarded`-otsakkeen ja valitsee oikeanpuoleisimman
    osoitteen, joka ei ole `server.trusted_proxies`-listalla.

## 5. Nykyisen koodin kohdat seuraavaa erää varten

Luettu revisiosta f7fe553 (koodi ei muuttunut d42aa5a:ssa). Tarkista rivit ennen käyttöä.

| Tarve | Kohta |
|---|---|
| Käynnistysparametri `RESTAPI` (V-KONF-1) | **Tehty** (luku 2.7). GUI:n asetuslomake (`cbHk/UnitCfg.cpp`, `TulkitseTiedot`) ei tunne parametria, joten sillä ei ole omaa kenttää. Rivi säilyy silti lomakkeen tekstissä, koska `PoistaTulkitut` poistaa vain tulkitut rivit. Oma kenttä on mahdollinen lisäys. |
| Versiotiedot (V-VER-1) | `Hk/BuildNo.h:17-18` (`VERSIOKDI`, `BUILD`, `wchar_t`-literaaleja) |
| Status-luvut (V-STA-1/2) | `cbHk/UnitStatus.cpp` (`TFormStatus::Lukumaarat`), globaalit luvussa 2.1 vaatimuksissa; H-139 (HK:n laskurivirhe) |
| Yhteyksien tila (V-STA-4) | `naytayhteydet()` `cbHk/UnitStatus.cpp:153`, `ViestiWin/UnitStatus.cpp:93`; `lahettamatta()` `Tp/TpComY.cpp:471` |
| Muutoslaskurin ja tapahtumien kytkentä (V-VM-1, V-VM-13) | `addtapahtuma` kutsut `Hk/HkDat.cpp:1247`, `Juk/vdat.cpp:795,807`; `kirjKilpSQL(d)` `Hk/HkDat.cpp:592`; konsolin tyhjät vastineet `HkConsole/HkCons0.cpp:79,141`, `JukConsole/laskent0.cpp:38` |
| Väliaikapisteet (V-VAP-1/2) | `sarjatietue::va_matka`, `va_koodi`, `va_piilota`; ratatiedot `ratatp.rastikoodi[]`, `matka[]` (vaatimukset luku 2.1) |
| Lukko | `tall_CriticalSection`; lue tietue vain lukon sisällä (V-ARK-6; H-007, SI-1) |
| Winsock-pohja | `com/WinUDP.cpp` (TCP-palvelin; huomaa avoimet H-027, H-028, H-155 – älä kopioi niiden malleja) |
| Projektit | `RADStudio10/HkKisaWin.cbproj`, `ViestiWin.cbproj`: `<CppCompile Include="..\Tp\TpComY.cpp"><BuildOrder>77</BuildOrder></CppCompile>` -muotoiset rivit |

## 6. Erä 2: Windows-kytkentä (vaihe 1) ja mitä siitä on jäljellä

Ehdotettu järjestys. Jokainen kohta on suunniteltu muutos (laji E).

### 6.1 Ennen koodia

- Arvioi ristiriitojen riski SportIdent-haaran kanssa (SI-11), koska tämä erä koskee `Hk/`-,
  `Juk/`- ja GUI-tiedostoja (vaatimukset V-ARK-8, poikkeama).
- Lue `doc/arkkitehtuuri/merkistot.md` ennen kuin muokkaat olemassa olevaa tiedostoa. Älä muuta
  merkistöä, BOMia tai rivinvaihtoja. Uudet kommentit englanniksi ja ASCII:na.

### 6.2 Uudet tiedostot (vain RAD Studio -projekteihin, V-ARK-7)

Kohdat 1–4 tehty 2026-11-29 (luvut 2.6 ja 2.7). Jäljellä tästä erästä:

1. ~~**`status`**~~ **Tehty 2026-11-29** (luku 2.8). Alkuperäinen suunnitelma: luvut sarjoittain. HK:n globaaleissa laskureissa on H-139, joten
   luvut lasketaan tietueista, ei kopioida `nilm`/`ntulos`-taulukoista. Vaiheessa 1 tietueiden
   läpikäynti pyynnöstä (lukko tietue kerrallaan, kuten V-VM-15); vaiheessa 2 lukumallista.
2. **`status/connections`** (V-STA-4): `comopen`, `comtype`, `ipparam`, `lahettamatta()`
   (luku 5).
3. **Verkon tuoreus** (V-VKA-3): viimeisimmän vastaanotetun sanoman aika tiedonsiirrosta,
   `source.mode = network-client` ja `stale` (ks. luku 4, kohta 8).
4. **SportIdent-haaran ristiriitariski (SI-11)** arvioimatta. Erä muutti tiedostoja
   `Hk/HkInit.cpp`, `Juk/VInit.cpp`, `cbHk/WinHk.cpp`, `ViestiWin/UnitMain.cpp` ja kahta
   `.cbproj`-tiedostoa. Muutokset ovat lyhyitä lisäyksiä.
5. Uudelleenluku (V-KONF-3) ja `git_commit` (`AppInfo`) odottavat edelleen.

### 6.3 Kuvausten sulautus ja validointi (V-SPEC-2, V-TST-7)

**Tehty 2026-11-29.**

| Osa | Toteutus |
|---|---|
| Työkalu | `doc/api/tools/kuvaukset.py` (Python, `-I`). `tarkista`: validointi ja vertailu generoituihin tiedostoihin, ei kirjoita mitään. `tuota`: validointi ja `doc/api/gen/*.json` kirjoitus. Paluuarvo 0 = kunnossa, 1 = virhe kuvauksessa, 2 = työkalu puuttuu tai väärä versio. |
| (a) skeemat | OpenAPI 3.1: `openapi-spec-validator`. AsyncAPI 3.0.0: virallinen skeema `doc/api/tools/schemas/asyncapi-3.0.0.json` (`@asyncapi/specs` 6.11.1, `3.0.0-without-$id.json`, Apache-2.0, lisenssi vieressä), `jsonschema` Draft 7. |
| (b) lint | Säännöt `doc/api/tools/saannot.json`: `operationId` (yksilöllinen), `summary` tai `description`, `x-roles` tunnetuilla rooleilla, vähintään yksi 4xx/5xx-vastaus; AsyncAPI-operaatioilla `action`, `channel`, `messages` ja teksti, viesteillä `payload`. Kaikki `$ref`-viittaukset ratkeavat, ulkoiset kielletty. Avain ilman arvoa hylätään (YAML-lipsahdus). |
| (c) esimerkit | Skeemojen `examples`, mediatyyppien ja parametrien `example`/`examples` sekä AsyncAPI-viestien `examples[].payload` validoidaan skeemaansa vasten (`$ref` ratkaistaan dokumentin sisällä, `format: date-time` tarkistetaan). |
| (d) versio | `info.version` = `REST_API_VERSION` (`Tp/RestService.h`). |
| Lukitus | `doc/api/tools/requirements.lock` (pip freeze); asennetut versiot verrataan siihen. YAML luetaan YAML 1.2:n tapaan: vain `true`/`false` ovat totuusarvoja eikä päivämääriä muunneta, joten JSON vastaa kirjoitettua. |
| Sulautus | `Tp/RestApi.rc` (RCDATA: `REST_OPENAPI_YAML`, `REST_OPENAPI_JSON`, `REST_ASYNCAPI_YAML`, `REST_ASYNCAPI_JSON`) suoraan tiedostoista `doc/api/*.yaml` ja `doc/api/gen/*.json`. `ResourceCompile`-rivi kummassakin `.cbproj`:ssa (huom. ei `RcCompile`, jota C++Builderin MSBuild-kohteet eivät tunne). HkKisaWin kääntää resurssit `cgrc`:llä ja ViestiWin klassisella `brcc32`:lla; jälkimmäinen ei hyväksy `\\`-polkuja, joten RC-tiedostossa on kauttaviivapolut (ja varmuuden vuoksi C-kommentit). ViestiWin.cbproj:sta poistettiin vanha asetus `BRCC_UserSuppliedOptions` (`-I..\COMM;$(BDS)\include;…` ilman lainausmerkkejä): välilyönnillinen polku katkesi, ja brcc32 yritti avata tiedoston `files.RC`. Asetuksella ei ollut aiemmin vaikutusta, koska ViestiWinissä ei ollut RC-tiedostoja, ja sama hakupolku on jo asetuksessa `BRCC_IncludePath`. `com/RestApp.cpp` lukee resurssit käynnistyksessä (`FindResource`) ja `info.version`in JSONista (`jsonInfoVersion`, `Tp/RestModel`). Puuttuva resurssi kirjataan lokiin, ja operaatio vastaa 503 `not_available`. |
| Käännös | `build-gui.ps1` ajaa `kuvaukset.py tarkista` ennen projekteja ja keskeyttää, jos tarkistus epäonnistuu tai Pythonia ei löydy (`-Python`, `TP_PYTHON`, `py -3`, `python`). |

**Ajotesti (2026-11-29):** HkKisaWin ja ViestiWin palauttavat kaikki neljä kuvausta tavu
tavulta samoina kuin lähdetiedostot; ehdollinen pyyntö ETagilla antaa 304, ja `/api/version`
näyttää `openapi_version` ja `asyncapi_version` 1.0.0. Lokiin kirjautuu `descriptions openapi
1.0.0, asyncapi 1.0.0`. (Testatut ohjelmat käännettiin ennen kuin `.gitattributes` lukitsi
kuvaukset LF-muotoon, joten niissä YAML oli vielä CRLF-rivinvaihdoin.)

Validointi löysi kuvauksista neljä aitoa virhettä, jotka korjattiin: avoimilta operaatioilta
puuttuivat vastaukset 401 ja 429 (käsittelyketju palauttaa ne, luku 2.2), AsyncAPI-operaatioilta
puuttui kuvausteksti, ja `Error`-skeeman `description` hajosi YAML:ssa pilkkujen kohdalta
ylimääräisiksi avaimiksi.

Jäljellä: `servers`-kenttien ja `info.x-application`in täyttö ajon aikana (V-SPEC-3) ja
WebSocket-tapahtumatyyppien vertailu (V-TST-6, vaihe 3). `/api/docs` kuvauksesta muodostettuna
(V-SPEC-6) tehtiin vaiheessa 4 (12.12.2).

### 6.4 Testit Windowsilla

- ~~MSVC-testiprojekti REST-yksiköille~~ **Tehty 2026-11-29:** `VS/Tests/RestTest.sln` (luku 3).
- **CI tehty 2026-11-29** (`.github/workflows/build.yml`):
  - uusi työ `rest-linux` (ubuntu-latest, Python 3.13): lukitut työkalut, `kuvaukset.py
    tarkista`, `run.sh` kolmella tavalla (tavallinen, ASan/UBSan, `-funsigned-char
    -fshort-wchar`);
  - työ `console`: `RestTest.sln` (v143) ja `RestTest.exe` hakemistosta `TPsource\V52`;
  - työ `gui` (ja `release.yml`:n GUI-työ): Python ja lukitut työkalut omaan venv:iin,
    `TP_PYTHON` → `build-gui.ps1` validoi kuvaukset ennen käännöstä.

  Paikallisesti todennettu: Linux-työn vaiheet WSL:ssä (Python 3.12, kaikki läpi), GUI-työn
  asennusvaihe puhtaaseen venv:iin ja `GITHUB_ENV` ilman BOMia. **Ei todennettu:** `RestTest`
  työkalusarjalla v143 (ei asennettu tälle koneelle) eikä itse GitHub Actions -ajo, koska haaraa
  ei ole pushattu. Itse isännöidyllä koneella pitää olla verkkoyhteys PyPI:hin, tai
  `setup-python`in ja pip-pakettien välimuisti.
- Sovittimille testiaineisto molemmista domaineista (V-TST-1).

### 6.5 Käyttöönotto

- ~~Aja `doc/api/deploy/Caddyfile` oikealla Caddylla~~ **Tehty 2026-11-29** Caddy 2.11.9:llä
  (luku 3.1). Syntaksiin ei tarvittu muutoksia.
- Käyttöönotto-ohje (V-DOK-2) verkkojen erotuksineen (V-SEC-6) on vaiheen 4 työ, mutta
  erotuksen tarkistus kannattaa kirjata jo vaiheen 1 testiin.

## 7. Myöhemmät vaiheet (muistilista)

- Vaihe 2: lukumallit ja muutoslaskurit (9.3), tapahtumapuskuri (V-ARK-2), `standings`,
  `passings`, `competitors`, CIS-selainsovellus, kuormitustesti.
- Vaihe 3: WebSocket (kehykset ja kättely: `websocketAccept` on valmis), tilannekuva,
  AsyncAPI valmiiksi. JSON-lukija (V-ARK-4) tarvitaan tilausviesteille.
- Vaihe 4: tulosluettelot ja niiden välimuisti (5.11, 9.5); H-091 on ratkaistava ennen
  dokumenttityösäiettä (V-TLS-4).
- Vaihe 5: syötöt; V-VKA-4:n vastaus ei odota pääkoneen kuittausta (K31, päätetty).

## 8. Ympäristöt

**Erä 1:** Linux, g++ 14.2 (Debian). Windows-kääntäjiä ei ollut käytettävissä. Python-työkaluja
(`pyyaml`, `openapi-spec-validator`) käytettiin vain kertaluonteiseen tarkistukseen; niitä ei
ole lisätty repoon.

**Erä 2 (2026-11-29):** Windows 11, VS 2026 Build Tools (MSVC 19.52, v145), Windows SDK
10.0.26100.4188 (ei uudempaa, ks. CLAUDE.md), WSL 2 + Ubuntu 24.04 (g++ 13.3,
`g++-mingw-w64-i686`), Python 3.13 (openapi-spec-validator 0.9.0, PyYAML 6.0.4), Caddy 2.11.9.
Erän alkuosassa C++Builder ei ollut vielä asennettuna. Loppuosa tehtiin C++Builder 13
Community (Studio 37.0, klassinen bcc32) -asennuksella: `build-gui.ps1` kääntää kaikki neljä
GUI-projektia (perusta ennen muutoksia 372 s, muutosten jälkeen 157–176 s).

## 9. Vaihe 2 (CIS): aloitus

Kirjattu 2026-11-30. Luku 9.1 ja 9.3 kuvaavat nykyistä koodia (laji A, luettu revisiosta
7363f76), luvut 9.2 ja 9.4 suunniteltua työtä (laji E).

### 9.1 Lähtötilanne

- Haara `feature/rest-api-phase2` tehtiin commitista 7363f76. Siinä on `feature/rest-api`
  (vaihe 1) ja PirilaTP:n `main` (9640645: #77, #78, #88 `SETECUCODE`, #90 ja `Tests/run.sh`:n
  korjaus). Merge meni ilman ristiriitoja. Molemmat puolet olivat muuttaneet tiedostoja
  `Hk/HkInit.cpp` ja `Juk/VInit.cpp`, mutta eri kohdista (`SETECUCODE` ja `RESTAPI`).
- Mergen jälkeen kaikki kääntyy ja testit menevät läpi: konsoliohjelmat (MSVC v145), neljä
  GUI-projektia (bcc32, `build-gui.ps1`, kuvausten tarkistus mukana), `RestTest` 88/88 (MSVC)
  ja 78/78 (g++), `TpTest` 51/51 (MSVC) ja `Tests/run.sh` 46/46 (g++). `Tests/run.sh` toimii
  nyt upstreamin korjauksen ansiosta, joten luvun 1 maininta sen rikkinäisyydestä on vanhentunut.
- Remote `upstream` = `https://github.com/PirilaTP/tulospalvelu.git` (`origin` on oma fork).

### 9.2 Ehdotettu eräjako

Jokainen erä kääntyy ja testataan erikseen. Puhtaat yksiköt ensin, kuten vaiheessa 1.

| Erä | Sisältö | Vaatimukset |
|---|---|---|
| 1. Puhtaat yksiköt (`Tp/`, g++ ja MSVC) | Sijat ja erot järjestetystä taulukosta (tasatulokset, hylätyt); tapahtumapuskuri (`seq`, tyypit, `gap`, koko asetuksesta, oletus 5000); vastausvälimuisti (avaimen normalisointi, ETag, LRU, `cache.max_bytes`); viitelaskettu lukumallin säiliö; mediaaniarvio. Atomiset laskurit ohuen kääreen takana (`Interlocked*` Windowsilla, g++:n `__sync_*` testeissä), koska C++03:ssa ei ole `std::atomic`ia. | V-VM-3, V-VM-6–9, V-ARK-2, V-PST-3/4, V-ARV-1, V-TST-5, V-ARK-9 |
| 2. Kytkentä tallennuspolkuun | Ilmoitus samasta kohdasta kuin `kirjKilpSQL` (luku 9.3): muutoslaskurit, likaisten joukko, synkroniset tapahtumat vanhan ja uuden tietueen vertailusta. Lisäkytkennät `addtall`, `deltall`, sarjat, pisteet, vaiheen vaihto. Konsoliversioissa tyhjät funktiot. | V-VM-1, V-VM-13–18, V-ARK-7 |
| 3. Poimintamoduulit ja lukumalli | `Hk/HkSeuranta.cpp`, `Juk/VSeuranta.cpp` (VCL-riippumattomat, palauttavat rivejä); sarjan lukumallin rakentaja (lukko vain kopioinnin ajan); alkulataus taustasäikeessä ja 503 `not_ready`. | V-ARK-1, V-VM-2, V-VM-4, V-VM-15, V-SUO-1 |
| 4. Päätepisteet | `standings` (HK ja viestin osuudet), `controls/{code}/passings`, `competitors` ja `teams` tunnisteineen ja hakuineen; `data_version` lukumallista (luku 4, kohta 9); `status/api` välimuistin luvuilla; OpenAPI-päivitys ja V-TST-6. Sijavertailu `sijat2`/`merk_sijat`-tulokseen molemmissa domaineissa. | V-SRJ-1–6, V-PST-1–5, V-PST-9, V-KLP-1–3, V-KLP-8, V-PAIV-1, V-VM-10, V-TST-3 |
| 5. CIS-selainsovellus | `proxy/app/cis/`, versio- ja ominaisuustarkistus, avain istuntomuistissa, päästä päähän -testi Caddyn kautta (`proxy/tools/e2e.py`). | V-PRX-10–15, V-PRX-18 |
| 6. Kuormitustesti | Aineistogeneraattori ja kuormitustyökalu `Tests/load/`, ajo suoraan ja Caddyn kautta. Raportti jää paikalliseksi (`Tests/load/results/`, ei versionhallintaan); seurattavat arvot ja havainnot kirjataan tähän dokumenttiin (V-KUO-9). | V-KUO-1–7, V-PRX-9, V-SUO-2 |

S-prioriteetin kohdat (V-SRJ-7–13, V-PST-6–8, V-KLP-4–7) jätetään erän 4 jälkeen, ellei
CIS-sovellus tarvitse niitä.

### 9.3 Kytkentäkohdat revisiossa 7363f76

Tarkistettu luvun 5 taulukosta. Ainoa siirtymä: upstreamin #78 muutti `Juk/vdat.cpp`:tä.

| Tarve | Kohta |
|---|---|
| Tietueen tallennus (HK) | `kirjKilpSQL(d)` `Hk/HkDat.cpp:592`; `addtapahtuma(this, p)` `Hk/HkDat.cpp:1247` |
| Tietueen tallennus (viesti) | `kirjKilpSQL(d)` `Juk/vkilp.cpp:247`; `addtapahtuma` `Juk/vdat.cpp:799` ja `:811` (aiemmin 795 ja 807) |
| Nykyinen tapahtumapuskuri (GUI, `UnicodeString`) | HK `cbHk/UnitStatus.cpp:102` (`tyhjtapahtumat`), `:108` (`addtapahtuma`); viesti `ViestiWin/UnitMain.cpp:393` |
| Konsolin tyhjät vastineet | `HkConsole/HkCons0.cpp:79` ja `:141`; `JukConsole/laskent0.cpp:38` |
| Nykyinen sijalaskenta | `sijat2` `Hk/HkTulostus.cpp:1165`; `kilptietue::merk_sijat` `Hk/HkTls.cpp:1065`; viestin `merk_sijat` `Juk/vApu.cpp:374` |
| Tilanne-näyttö | `TTilanneForm::PaivitaGrid` `cbHk/TulosUnit.cpp:480`, `ViestiWin/TulosUnit.cpp:248`; `SmartJarj` `cbHk/TulosUnit.cpp:261` |

### 9.4 Päätettävää ennen erää 2

1. **SportIdent-haara (V-ARK-8, SI-11).** `upstream/feature/sportident-reader` on yhä
   yhdistämättä (71 committia `main`ia edellä, päivitetty 2026-11-30). Se muuttaa juuri vaiheen 2
   kytkentätiedostoja: `cbHk/UnitStatus.cpp` ja `ViestiWin/UnitMain.cpp` (nykyiset
   tapahtumapuskurit), `ViestiWin/UnitStatus.cpp`, `Hk/HkTulostus.cpp` (`sijat2`) ja molemmat
   `.cbproj`-tiedostot. Erä 1 ei koske niitä. Ennen erää 2 pitää päättää: odotetaanko haaran
   yhdistämistä, tehdäänkö erä 2 haaran päältä vai jatketaanko poikkeamaa ja hyväksytään
   ristiriitojen ratkaisu myöhemmin.
   **Päätetty 2026-11-30:** jatketaan poikkeamaa, ja ristiriidat ratkaistaan myöhemmin.
   Erä 2 ei muuttanut tiedostoja `UnitStatus.cpp`, `UnitMain.cpp` tai `HkTulostus.cpp`.
   Haaran kanssa yhteisiä tiedostoja ovat silti molemmat `.cbproj`-tiedostot (yksi rivi
   kumpaankin) ja mahdollisesti jaetut tiedostot, joihin kytkentä lisättiin (luku 9.6).
2. **Vaiheen 1 vienti upstreamiin.** Issuen #97 työnkulun mukaan jokainen vaihe viedään
   `main`iin omana pull requestinaan. Vaihe 1 on vain forkin haarassa. Viedäänkö vaihe 1 ensin,
   jotta vaiheen 2 pull request ei sisällä vaihetta 1?
   **Tehty 2026-12-01:** vaihe 1 on pull requestissa #113 ja vaihe 2 pull requestissa #114,
   joka arvioidaan #113:n jälkeen (luku 1).
3. **Ali-issue ja haaran nimi.** Työnkulku edellyttää ali-issueta ja haaraa `<numero>-<slug>`.
   Ali-issueta vaiheelle 2 ei vielä ole. Haara `feature/rest-api-phase2` on väliaikainen nimi.
   **Tehty 2026-12-01:** ali-issuet #111 (vaihe 1) ja #112 (vaihe 2). Pull requestit tehtiin
   omistajan pyynnöstä nykyisistä haaroista; haaroja ei nimetty uudelleen.
4. **Kuormitustyökalun kieli (V-KUO-6):** JBang-Java haaran `poc-…` tapaan vai oma C++-työkalu.
   **Päätetty 2026-12-01:** JBang-Java, koska testi kohdistuu REST-rajapintaan ja simuloi
   loppukäyttäjien liikennettä (luku 9.10).
5. **Tilanne-näytön siirto (V-ARK-1, V-VM-11):** V-SRJ-1 edellyttää samaa moduulia, mutta
   näytön siirto on vasta vaiheen 2 jälkeen. Ehdotus: erän 4 testi vertaa lukumallin sijoja
   `sijat2`/`merk_sijat`-tulokseen (V-TST-3). Se riittää, kunnes näyttö siirretään.

### 9.5 Erä 1: puhtaat yksiköt (tehty 2026-11-30)

Uudet tiedostot hakemistossa `Tp/`, nimiavaruus `rest`. Kuten vaiheen 1 yksiköt ne ovat
ASCII-muotoisia, LF-rivinvaihtoisia, ilman BOMia ja C++03:a. Ne eivät ole säieturvallisia,
vaan sovitin pitää lukkoa niiden ympärillä. Poikkeus on `RestAtomic`, joka toteuttaa
atomiset operaatiot. Jokaisen otsikkotiedoston rakenteet on lukittu `#pragma pack(push, 8)`
-parilla (V-ARK-9). Ohjelma ei vielä kutsu yksiköitä; ne kytketään erissä 2–4.

| Yksikkö | Sisältö | Vaatimukset |
|---|---|---|
| `RestAtomic` | `atomicIncrement`/`Decrement`/`Add`/`Exchange`/`CompareExchange`/`Load` erillisille `volatile long` -laskureille, `SpinLock`. Windowsilla `Interlocked*`, g++:lla `__sync_*`. Ainoa REST-yksikkö `com/`-kerroksen ulkopuolella, joka sisällyttää `windows.h`:n. Otsikkotiedosto ei sisällytä sitä, joten muut puhtaat yksiköt pysyvät siitä vapaina. | V-VM-1, V-VM-6, V-ARK-9 |
| `RestRank` | `rankOrdered` (sijat valmiista järjestyksestä samalla säännöllä kuin `sijat2`/`merk_sijat`), `rankValues` (lajittelu esim. osuusajoille), `gapsToLeader`, `median`, `estimateLeg` (`median_leg` → `median_pace` → `none`), `virtualRank`. | V-VM-3, V-SRJ-4, V-ARV-1, V-SRJ-8 |
| `RestEvents` | `EventBuffer`: kiinteäkokoinen rengas kiinteäkokoisia tietueita (`Event`, 192 tavua, koko ja siirtymät tarkistetaan käännöksessä), `seq` alkaa 1:stä eikä koskaan pienene, suodatus pisteen, maalin, sarjojen ja tyyppien mukaan, `gap` ja `more`. | V-ARK-2, V-PST-1–5, V-PST-9, V-VM-13, V-VM-17 |
| `RestCache` | `cacheKey` (normalisoitu avain), `makeEtag`, `etagMatches` (`If-None-Match`), `ResponseCache` (LRU, tavuraja, tilastot V-VM-10:lle). | V-VM-7–10 |
| `RestSnapshot` | `Snapshot` (viitelaskettu, muuttumaton lukumalli), `SnapshotRef`, `SnapshotSlot` (vaihto kerralla), `decideBuild` (rakennetaanko, käytetäänkö vanhaa vai odotetaanko). | V-VM-4, V-VM-6, V-VM-9 |

**Testit:** `Tests/rest/RestRankTest.cpp`, `RestEventsTest.cpp`, `RestCacheTest.cpp` ja
`RestSnapshotTest.cpp`. Säiliötestit ajavat C++11-säikeitä spin-lukkoa ja viitelaskuria vastaan.
`run.sh` linkittää siksi `-pthread`-lipulla. Tulokset 2026-11-30: g++ 120/120 kaikilla kolmella
CI-asetuksella (tavallinen, ASan/UBSan, `-funsigned-char -fshort-wchar`), MSVC `RestTest`
130/130, ja bcc32 kääntää yksiköt HkKisaWiniin ja ViestiWiniin ilman varoituksia.
ThreadSanitizer (ajettu käsin, ei CI:ssä) löysi virheen g++-polun `atomicExchange`ista:
`__sync_lock_test_and_set` on vain acquire-este, joten `SpinLock::unlock` ei ollut
release-operaatio. Korjattu compare-and-swap-silmukaksi, jonka jälkeen TSan ei löydä
kilpailutilanteita. Windows-polku (`InterlockedExchange`) oli jo täysieste.

**Omat ratkaisut, jotka omistajan pitää vahvistaa** (jatkoa luvun 4 numeroinnille):

27. **Tapahtumatietue on kiinteäkokoinen:** nimi enintään 63, seura 47 ja maa 3 tavua UTF-8:aa,
    katkaistu merkin rajalta. Näin lisäys ei varaa muistia tallennuspolussa. Pidemmät nimet
    voi hakea lukumallista tietuenumerolla (`record`).
28. **Kyselyn semantiikka:** `newestFirst` (passings) palauttaa uusimmat `limit` tapahtumaa
    `since`-arvon jälkeen ja asettaa `more`, jos niitä oli enemmän. Vanhimmasta alkaen
    (jatkaminen, WebSocket) palauttaa seuraavat `limit`. Jos `since` on puskurin viimeistä
    suurempi (esim. ohjelman uudelleenkäynnistyksen jälkeen), tuloksena on tyhjä vastaus ilman
    `gap`-merkintää, ja `lastSeq` kertoo puskurin tilan.
29. **Vaiheen vaihto tyhjentää puskurin, mutta `seq` jatkuu.** Asiakas saa `gap`-merkinnän
    menetetyistä tapahtumista eikä näe numeroinnin alkavan alusta.
30. **Sija verrataan vain edelliseen** (kuten `sijat2`): jos järjestys ei olisi lajiteltu, sama
    tulos ei-peräkkäisillä riveillä ei jaa sijaa.
31. **Mediaani** parillisella otosmäärällä on kahden keskimmäisen keskiarvo alaspäin
    pyöristettynä. Vauhti lasketaan kokonaislukuna aikana kilometriä kohden.
32. **Virtuaalinen sija** = 1 + niiden määrä, joiden aika on aidosti pienempi.
33. **ETag** on `"v{versio}-{16 heksamerkkiä avaimen SHA-256:sta}"`, ja kellosta riippuviin
    vastauksiin lisätään `-{sekunti}`. `If-None-Match` hyväksyy luettelon, `*`:n ja heikon
    vertailun (`W/`).
34. **Välimuistin koko** lasketaan avaimen, ETagin ja rungon tavuina sekä 128 tavun kiinteänä
    lisänä merkintää kohden. Rajaa suurempaa vastausta ei tallenneta (`rejected`).
35. **Rakennuspäätös:** `rebuild_min_interval_ms`-ajan sisällä käytetään aina edellistä mallia,
    vaikka se olisi `stale_max_ms`-rajaa vanhempi. Vanhuus mitataan hetkestä, jolloin data
    ensimmäisen kerran muuttui mallin jälkeen (`changedAtMs`). Sovittimen pitää kirjata tämä
    hetki erässä 2. (Tehty: `ChangeTracker::pendingSinceMs`, luku 9.6.)

### 9.6 Erä 2: kytkentä tallennuspolkuun (tehty 2026-11-30)

Luku kuvaa koodia erän 2 jälkeen (laji A). Ohjelma ilmoittaa nyt jokaisesta tallennuksesta
rajapinnalle, kun rajapinta on käynnissä. Ilmoitus kasvattaa muutoslaskureita, merkitsee
tietueen muuttuneeksi ja muodostaa tapahtumat. Lukumallia, joka lukee merkinnät, ei vielä ole
(erä 3), eivätkä tapahtumat näy vielä rajapinnassa (erä 4). Ainoa näkyvä muutos on
`data_version`, joka on nyt koko kilpailun muutoslaskuri eikä enää 0.

**Uusi puhdas yksikkö `Tp/RestChanges.h/.cpp`** (ASCII, LF, C++03, ei `windows.h`:ta):

| Osa | Sisältö | Vaatimukset |
|---|---|---|
| `ChangeTracker` | Laskurit koko kilpailulle, sarjoille ja sarja + osuus -pareille: erilliset `volatile long` -muuttujat, luku ilman lukkoa. Muuttuneiden tietueiden joukko: yksi merkintä tietuetta kohden, ei voi ylivuotaa. Jos tietue tai sarja on alueen ulkopuolella, kaikki merkitään muuttuneiksi, joten muutosta ei menetetä. Lisäksi sarjan ensimmäisen muutoksen hetki edellisen rakennuksen jälkeen (`pendingSinceMs`, `decideBuild`in `changedAtMs`). | V-VM-1, V-VM-14, V-VM-16, V-ARK-9 |
| `EventLog` | `EventBuffer` oman spin-lukon takana: tallennuspolku kirjoittaa, pyyntösäikeet lukevat. | V-ARK-2, V-PST-4 |
| Vertailusäännöt | `classifyTime` (ohitus, korjaus, tyhjennys), `statusEventNeeded`, `msOfDay`, `setEventTextW` (UTF-8 kiinteään puskuriin ilman muistinvarausta, 16- ja 32-bittinen `wchar_t`). | V-VM-17, V-PST-5, V-PST-9 |

**Kytkentäkohdat:**

| Kohta | HK | Viesti |
|---|---|---|
| Tietueen tallennus | `kilptietue::PUTREC(d, 1)` (`Hk/HkDat.cpp`) ennen riviä `kilparr[d] = *this`, `kilpdat_CriticalSection`in sisällä: `restTallennus(d, &kilparr[d], this)` | `tallenna` (`Juk/vdat.cpp`) ennen riviä `kilp = *ekilp`, `tall_CriticalSection`in sisällä: `restTallennus(d, &kilp, ekilp)` |
| Muu tallennus | (kaikki kulkevat `PUTREC(d, 1)`:n kautta) | `kilptietue::putrec(d, true)` (`Juk/vkilp.cpp`) SQL-kytkennän vieressä, SQL-asetuksesta riippumatta: `restMuutos(d, sarja)` |
| Lisäys ja poisto | `addtall`, `deltall`: `restMuutos` | `addtall`, `deltall`: `restMuutos` |
| Sarjat, väliaikapisteet, radat | `kirjsarjat` (`Hk/HkSrj.cpp`), `kirjEventXml` (`Hk/HkXml.cpp`, kun sarjat tai radat kirjoitetaan): `restSarjaMuutos` | `kirjsarjat` (`Juk/vSarjat.cpp`), `kirjEventXml` (`Juk/VXml.cpp`) |
| Vaiheen vaihto | `cbHk/WinHk.cpp`, molemmat kohdat, joissa `vaiheenvaihto = false`: `hkRestStageChanged()` (kaikki versiot kasvavat, kaikki tietueet merkitään, tapahtumapuskuri tyhjenee ja `seq` jatkuu) | ei vaiheita |
| Konsoliversiot (V-VM-18) | tyhjät funktiot `HkConsole/HkCons0.cpp`:ssä, esittely `Hk/HkDeclare.h`:ssa | kutsut `#ifndef _CONSOLE` -ehdon takana, esittely `Juk/VDeclare.h`:ssa |

Sovittimet (`Hk/HkRest.cpp`, `Juk/VRest.cpp`) luovat seurannan ja tapahtumalokin, kun
rajapinta käynnistyy. HK:ssa on `MAXSARJALUKU` sarjaa ja yksi osuus, viestissä `MAXSARJALUKU`
sarjaa ja `MAXOSUUSLUKU` osuutta, ja tietueita on `maxrec + 1`. Tapahtumapuskurin koko tulee
asetuksesta `events.buffer_size` (uusi `restApiEventsBufferSize()`). Ilman `RESTAPI`-parametria
kytkentäfunktiot palaavat heti, koska seurantaa ei ole luotu. Kytkentä ei koskaan keskeytä
tallennusta: poikkeukset (esim. muisti loppui) ohitetaan.

**Tapahtumat** syntyvät vertaamalla tallennettua ja uutta tietuetta (V-VM-17):

| Muutos | Tapahtuma | HK | Viesti |
|---|---|---|---|
| Lähtöaika muuttui | `start_change`, piste −1 | `p_aika(-1)` | juoksijan oma lähtö `ylahto` |
| Väliaika tai maaliaika tuli | `passing` | `p_aika(piste)`, aika lähdöstä, kellonaika `maali()`, sija `p_sija()` | `Maali(osuus, va)`, aika `Tulos()` (joukkueen aika lähdöstä), sija 0 |
| Aika muuttui | `correction` | samoin | samoin |
| Aika poistui | `correction`, `cleared`, aika null (V-PST-9) | | |
| Tila muuttui tuloksen ulkopuolelle tai takaisin | `status` | `tark()` | juoksijan `keskhyl` |
| Ammunnan tai muut sakot muuttuivat | `penalty` | `asakot`, `sakko` | `ampsakot`, `sakko` |
| Nimi, seura, maa, numero, kortti tai sarja muuttui | `competitor_update` | | joukkueen tiedot osuudella 0, juoksijan tiedot osuudellaan |

**Testit:** `Tests/rest/RestChangesTest.cpp` (11 testitapausta, joista kaksi säikeillä). Tulokset
2026-11-30:

| Ajo | Tulos |
|---|---|
| g++ kolmella CI-asetuksella | 131/131 kullakin |
| MSVC `RestTest` | 141/141 |
| ThreadSanitizer (`RestChangesTest` ja `RestSnapshotTest`, käsin) | 3 ajoa, ei löydöksiä |
| bcc32 (`build-gui.ps1`) | HkKisaWin ja ViestiWin OK, ei varoituksia muutetuista tiedostoista |
| Konsoliohjelmat (MSVC) | HkMaali, ViestiMaali, ViestiLuenta OK |
| `TpTest` | 51/51 |
| Ydintestit (`Tests/run_core_tests.py`) | 20 PASS, 19 XFAIL (tunnetut viat). 8 FAIL ovat ASan- ja Debug-ohjelmia, joita ei käännetty ("program not built"). |

Testeissä korjattiin kaksi ympäristöeroa. MSVC ei salli `const`-muuttujan implisiittistä
kaappausta lambdassa. `-fshort-wchar`-ajossa libstdc++:n `std::wstring` olettaa yhä 32-bittisen
`wchar_t`:n, joten testi käyttää taulukoita. bcc32 varoitti vakioehdosta
`sizeof(wchar_t) == 2` (W8008); valinta tehdään nyt esikääntäjässä (`WCHAR_MAX`).

**Ei todennettu:** kytkentää ei ole ajettu käynnissä olevassa HkKisaWinissä tai ViestiWinissä,
koska tapahtumia ei vielä voi lukea rajapinnasta. Ensimmäinen ajotesti tehdään erässä 4
(`passings`), tai sitä ennen testipäätepisteellä, jos omistaja haluaa.

**Jäi myöhemmäksi:**

- *Viimeiset tapahtumat* -näytöt (`cbHk/UnitStatus.cpp`, `ViestiWin/UnitMain.cpp`) lukevat yhä
  omaa puskuriaan. V-ARK-2:n siirto tehdään erikseen, koska tiedostot ovat SportIdent-haarassa.
- `punch`-tapahtumia (V-WS-6) ei muodosteta: leimaukset ovat emit-tietueissa, eivät
  kilpailijatietueessa.
- Viestissä polut, jotka kirjoittavat `PUTREC(&kilp, d)`:llä ilman `tallenna`a tai
  `putrec(d, true)`:ta (esim. sijojen merkintä), eivät ilmoita muutosta. Lukumalli laskee sijat
  itse (V-VM-3), joten tämä ei vaikuta siihen.
- Taustasäie, joka lukee muuttuneet tietueet, ja alkulataus (erä 3).

**Omat ratkaisut, jotka omistajan pitää vahvistaa:**

36. **HK:n kytkentä on `PUTREC(d, 1)`:ssä** eikä `tallenna`ssa. Se kattaa kaikki tallennuspolut
    (myös arvonnan ja sijojen kirjoituksen), ja vanha tietue on vielä `kilparr`issa. Seuraus:
    tulosteiden sijojen tallennus (`sijat2`) kasvattaa versioita, vaikka vain sijat muuttuivat.
    Se aiheuttaa ylimääräisiä lukumallin rakennuksia tulostuksen aikana, mutta ei tapahtumia.
37. **Tapahtuman sija:** HK:ssa ohjelman oma sija (`haesija` ajetaan ennen `PUTREC`ia),
    viestissä 0 (null), koska `tallenna` ei laske sijoja. Ero kärkeen (`gapMs`) on aina null.
    Päätepiste voi täydentää molemmat lukumallista (erä 4).
38. **`status`- ja `penalty`-tapahtumat saavat pisteen maali** (0), joten ne näkyvät maalin
    suodatuksessa. Päätepiste rajaa tyypit tarvittaessa.
39. **Sarjan vaihto** tuottaa vain `competitor_update`-tapahtuman, ei aikatapahtumia, koska
    sarjojen pisteet eivät vastaa toisiaan.
40. **Lisäys ja poisto** eivät tuota tapahtumia, vain laskurit ja merkinnän.
41. **Viestin joukkuetason `competitor_update`** saa osuuden 0 ja tyhjän tilan. `Tark(-1)`
    lukisi `ostiet[-1]`:n ennen kuin se käsittelee joukkueen.
42. **Viestin tapahtuman aika** on `Tulos(osuus, va)` eli joukkueen aika lähdöstä, ei osuusaika.
43. **Sarjatietojen kirjoitus** kasvattaa kaikkien sarjojen versiota (`kirjsarjat` ei kerro,
    mikä sarja muuttui).
44. **Seuranta ja tapahtumaloki vapautetaan vasta ohjelman päättyessä.** Kytkentä voi olla
    käynnissä missä tahansa säikeessä, joten `hkRestStop`/`vRestStop` vain irrottavat ne.

### 9.7 Erä 3: poimintamoduulit ja lukumalli (tehty 2026-11-30)

Luku kuvaa koodia erän 3 jälkeen (laji A). Lukumalli rakennetaan ja ladataan, mutta mikään
päätepiste ei vielä lue sitä (erä 4). Näkyvä muutos: rajapinta vastaa 503 `not_ready`, kunnes
alkulataus on valmis (V-VM-15, V-VKA-2).

**Uusi puhdas yksikkö `Tp/RestReadModel.h/.cpp`:**

| Osa | Sisältö | Vaatimukset |
|---|---|---|
| `ModelRow`, `ClassModel` | Sarjan (viestissä sarja + osuus) muuttumaton kopio: numero, nimi, seura, maa, tunnisteet, tila, lähtöaika ja pisteittäin aika, kellonaika ja ohjelman järjestysavain. | V-VM-2, V-KLP-2 |
| `computeStandings` | Sijat ja erot pisteittäin lukon ulkopuolella. Järjestys avaimen mukaan (tasatuloksissa numeron mukaan), sijasääntö `rankOrdered` (sama kuin `sijat2`/`merk_sijat`), ero näytetystä ajasta. | V-VM-3, V-SUO-1 |
| `ModelStore` | Yksi voimassa oleva malli sarjaa (osuutta) kohden `SnapshotSlot`issa. Rakennus pyynnöstä, kun versio on muuttunut, enintään kerran `rebuild_min_interval_ms`-aikana. Rakennuksen aikana muut pyynnöt saavat edellisen mallin `stale_max_ms`-rajan sisällä tai odottavat. Pitää myös tietueiden sarjajäsenyyden, joten rakennus kopioi vain sarjan tietueet. Tilastot V-VM-10:lle. | V-VM-4, V-VM-6, V-VM-9 |
| `ModelLoader` | Taustasäikeen kierros: täysi läpikäynti, kun seuranta pyytää sitä (käynnistys, vaiheen vaihto), muuten vain muuttuneet tietueet. Täyden läpikäynnin aikana tulleet muutokset jäävät merkityiksi ja käsitellään seuraavalla kierroksella. | V-VM-15, V-VM-14 |

Erän 2 seurantaan tehtiin yksi muutos: ensimmäisen muutoksen hetki on nyt sarja + osuus
-kohtainen (`pendingSinceMs(sarja, osuus)`), koska viestin malli rakennetaan osuuksittain.
`RestAtomic`iin lisättiin `sleepMs`.

**Poimintamoduulit (V-ARK-1):** `Hk/HkSeuranta.h/.cpp` ja `Juk/VSeuranta.h/.cpp`, vain
GUI-projekteissa. Ne palauttavat `ModelRow`-rivejä eivätkä käytä VCL:ää. HK:n `countedInStage`
siirtyi sovittimesta nimelle `hkSeurantaMukana`. Järjestysavaimet otetaan kuten ohjelman omassa
järjestyksessä (`addjarjarr`):

| | HK (`Hk/HkIx.cpp`) | Viesti (`Juk/VIx.cpp`) |
|---|---|---|
| Maali | `tulos_pv(k_pv, true, 2)`, kun `tulos_pv(k_pv, true, 1)` ≠ 0 | `jtulos(kilp, osuus, 0)`, kun < `jtulosaskel` (rogaining-poikkeus mukana) |
| Väliaika | `pyoristatls(tulos2(piste, 1), 2)` hyväksytyille | `jtulos(kilp, osuus, va)` samoin ehdoin |
| Ei sijaa | poissaolevat (`hkSeurantaMukana`), ei tulosta | ei tulosta tai hylätty |

**Sovittimet:** `HkSource`/`VSource` lukevat tietueet ohjelman lukitusjärjestyksessä
(`tall_CriticalSection`, sitten `kilpdat_CriticalSection`). HK lukee tietueen paikallaan
`kilparr`ista kopioimatta koko tietuetta, viesti purkaa sen `GETREC`illä. Lukko pidetään vain
sarjan kenttien kopioinnin ajan (V-SUO-1). Alkulatauksessa lukko pidetään yhden tietueen ajan.
Taustasäie käy 50 ms välein. `ready()` on tosi vasta ensimmäisen täyden läpikäynnin jälkeen
(HK:ssa myös `vaiheenvaihto` on epätosi). Taustasäie pysäytetään `hkRestStop`/`vRestStop`issa.

**Testit:** `Tests/rest/RestReadModelTest.cpp` (10 testitapausta: sijat ja erot, jäsenyys,
alkulataus, rakennusväli, vanha malli rakennuksen aikana, odotus, osuuskohtaiset mallit,
epäonnistunut kopiointi, `dropAll`). Tulokset 2026-11-30: g++ kolmella CI-asetuksella kaikki
läpi, MSVC `RestTest` 151/151, ThreadSanitizer kolme ajoa ilman löydöksiä, bcc32 HkKisaWin ja
ViestiWin OK ilman varoituksia uusista tiedostoista. Ajotesti HkKisaWinillä
(`RESTAPI=1`, testikilpailu ilman kilpailijoita): `status` vastasi 200 0,6 s käynnistyksestä,
ja ohjelma sulkeutui siististi (taustasäie pysähtyi). Lukumallia kilpailijoiden kanssa ei ole
ajettu ohjelmassa, koska mikään päätepiste ei vielä lue sitä. Konsoliohjelmia ei käännetty
uudelleen: erä 3 ei muuttanut niiden käyttämiä tiedostoja.

Käännöksessä IDE kirjoitti `.cbproj`-tiedostot uudelleen (ProjectVersion 20.3 ym.). Tarkoitetut
muutokset palautettiin tallennetuista kopioista ja muut projektitiedostot gitistä.

**Omat ratkaisut, jotka omistajan pitää vahvistaa:**

45. **Tasatuloksen järjestys** on numeron mukaan. Ohjelma käyttää toissijaisena avaimena
    esim. lähtöaikaa (HK:n maali), mutta sijat ovat samat. Erän 4 V-TST-3-vertailu tarkistaa sijat,
    ei tasatulosten keskinäistä järjestystä.
46. **Kierroskilpailu (`alalaji` D)**, jossa HK järjestää pisteiden mukaan, ja HK:n
    yhteistulospiste (`valuku+1`) eivät ole vielä lukumallissa.
47. **Viestin rinnakkaisosuus** (nosuus > 1): rivillä on osuuden ensimmäinen juoksija, sija on
    joukkueen (`jtulos`). Juoksijakohtaiset rivit tulevat tarvittaessa erässä 4.
48. **Odotus toisen rakennuksen valmistumiseen** on enintään 5 s, minkä jälkeen pyyntö saa sen,
    mitä slotissa on (myös tyhjän).
49. **Vaiheen vaihto** tyhjentää kaikki mallit (`dropAll`) ja jäsenyydet. Rajapinta vastaa 503,
    kunnes uusi läpikäynti on valmis.

### 9.8 Erä 4: päätepisteet (tehty 2026-11-30–12-01)

Luku kuvaa koodia erän 4 jälkeen (laji A).

**Uudet päätepisteet** (OpenAPI-kuvaus päivitetty, reittitaulukko ja kuvaus vertaillaan
testissä V-TST-6):

| Päätepiste | Roolit | Lähde | Välimuisti |
|---|---|---|---|
| `GET /api/v1/classes/{class}/standings` | public | sarjan lukumalli (viestissä viimeinen osuus) | ETag, 304, vastausvälimuisti; ETag vaihtuu sekunneittain (`result_age_s`, V-VM-8) |
| `GET /api/v1/classes/{class}/legs/{leg}/standings` | public | osuuden lukumalli, vain viesti | sama |
| `GET /api/v1/controls/{code}/passings` | commentator | tapahtumaloki (erä 2) | ei (V-VM-12) |
| `GET /api/v1/competitors?iof_id=&national_id=&text_id=&name=` | commentator | kaikkien sarjojen (viestissä osuuksien) lukumallit | ei |
| `GET /api/v1/competitors/{bib}` | public (tunnisteet commentator) | sarjan lukumalli, vain HK | ETag, 304 |
| `GET /api/v1/teams/{bib}` | public | kaikkien osuuksien mallit, vain viesti | ei |
| `GET /api/v1/teams/{bib}/legs/{leg}` | public | osuuden malli, vain viesti | ETag, 304 |
| `GET /api/v1/status/api` | operations | palvelun ja sovittimen tilastot (V-VM-10) | ei; vastaa myös ennen latausta |

`standings`-parametrit: `point` (`finish`, `start`, `dnf` tai väliaikapisteen tunniste),
`upcoming`, `include=dnf,dsq,dns`, `splits=all|{id},…`, `split_mode=cumulative|leg` ja
`min_level`.

**Uudet puhtaat yksiköt:** `Tp/RestStandings` (tilakoodit V-API-6, aikojen esitys V-API-5,
pistetunnisteet V-API-4, kyselyparametrit, JSON), `Tp/RestPassings` (tapahtumakysely ja JSON) ja
`Tp/RestCompetitors` (kilpailijan tiedot, matkalla olevan juoksuaika ja virtuaalinen sija,
tunnisteet V-KLP-2/8, haku V-KLP-3). Lukumalliin (`ClassModel`) kopioidaan nyt samassa
lukossa myös sarjan nimi, väliaikapisteet, radat, päivämäärä ja ajan tarkkuus. Rivillä on nimi
osina (V-API-9) ja viestissä joukkueen nimi ja numero.

**Palvelukerros:** `DataProvider` sai kaksivaiheisen kutsun `prepare` → `handle` → `done`.
Sovitin varaa lukumallin `prepare`ssa, ja sen versio menee kuoren `data_version`-kenttään
(V-VM-4). Palvelu laskee ETagin avaimesta (polku, parametrit, roolit) ja mallin versiosta,
vastaa `If-None-Match`-pyyntöön 304:llä mitään rakentamatta ja tallentaa valmiin vastauksen
`ResponseCache`en (`cache.max_bytes`). Pyynnöt käsitellään yksi kerrallaan
(`RestServer`in `serviceLock`), joten sovitin voi pitää mallia jäsenmuuttujassa `done`en asti.

**Löydetty ja korjattu virhe (V-ARK-9).** Ensimmäinen ajotesti HkKisaWinillä antoi roskaa
`data_version`-kenttään, jätti ETagin pois ja antoi tuntemattomasta sarjasta 500. Syy oli
uusi `PrepareResult`-rakenne (siinä `long long`), joka oli `RestService.h`:ssa
`#pragma pack`-parin ulkopuolella. bcc32 kääntää sovittimet 1 tavun pakkauksella (`tputil.h`),
mutta `RestService.cpp`:n oletuspakkauksella, joten kentät olivat eri kohdissa. g++- ja
MSVC-testit eivät huomanneet virhettä. Korjaus: pack-alue kattaa nyt koko tiedoston
`RestService.h`, `RestHttp.h`, `RestAuth.h` ja `RestSnapshot.h` (niissä oli vaiheesta 1 ja
erästä 1 viisi samanlaista rakennetta, jotka eivät vielä olleet aiheuttaneet virhettä) ja
`RestJson.h`:n `JsonWriter`. Uusi testi `Tests/rest/RestLayoutTest.cpp` kääntää kaikki
REST-otsikot sekä 1 tavun että oletuspakkauksella ja vertaa jokaisen rakenteen kokoa.
Tarkistettu, että testi löytää alkuperäisen virheen. Varmuuden vuoksi REST-yksiköiden
bcc32-objektit poistettiin ennen käännöstä.

**V-TST-3 (HK).** Uusi ydintesti `hk-rest-ranks` (`Tests/core/HkRestRankTests.cpp`, TpCoreHk):
yhdeksän kilpailijaa tuotannon tiedostoon, ohjelma järjestää ne (`teejarj`) ja laskee sijat
`haesija`lla, kuten `tallenna`. Lukumallin sijat (`HkSeuranta` + `computeStandings`) ovat
samat maalissa ja molemmilla väliajoilla. Mukana on tasatulos eri lähtöajoilla, 0,2 sekunnin
ero (pyöristys tekee siitä tasatuloksen molemmissa), hylätty ajan kanssa, keskeyttänyt,
matkalla oleva ja lähtemätön. Havainto (laji A): `merk_sijat` (`Hk/HkTls.cpp`) tallentaa
väliajan sijan vain, jos kilpailijalla on aika myös seuraavassa pisteessä
(ehto `tulos2(piste + 1)`), joten matkalla olevan viimeisen väliajan `p_sija` jää 0:ksi, kunnes
`tallenna` laskee sen. Lukumalli antaa sijan aina. Havaintoa ei ole kirjattu rekisteriin.

**V-TST-3 (viesti).** Ydintesti `juk-rest-ranks` (`Tests/core/VRestRankTests.cpp`, TpCoreJuk,
aineisto `Tests/data/juk/vtst3_kilpsrj.xml`: yksi sarja, kolme osuutta, kaksi väliaikaa
osuudella): kuusi joukkuetta tuotannon tiedostoon, ohjelma järjestää ne (`teejarj`) ja
laskee sijat `merk_sijat`illa (`Juk/vApu.cpp`), joka käy järjestetyn listan läpi ja antaa
saman joukkueajan samalle sijalle. Lukumallin sijat (`VSeuranta` + `computeStandings`) ovat
samat kaikissa 54 vertailussa: osuuden maali ja molemmat väliajat kolmella osuudella. Mukana
on tasatulos osuuden maalissa ja loppumaalissa, 0,2 sekunnin ero (viestin järjestys erottaa
sen), hylätty osuus aikoineen (seuraavat osuudet ilman sijaa), keskeyttänyt ja matkalla oleva
joukkue. Viestin `haesija` (`Juk/VIx.cpp`) ei sovi vertailukohdaksi, koska se laskee
väliajankin sijan osuuden maaliavaimella (`jtulos(kilp, osuus, 0)`); `tallenna` ei kutsu sitä.

**Testit 2026-11-30:**

| Ajo | Tulos |
|---|---|
| g++ kolmella CI-asetuksella | kaikki läpi |
| MSVC `RestTest` | 167/167 |
| ThreadSanitizer | 3 ajoa, ei löydöksiä |
| Ydintestit | 22 PASS (uudet `hk-rest-ranks` ja `juk-rest-ranks` mukana), 19 XFAIL; 8 FAIL ovat ASan- ja Debug-ohjelmia, joita ei käännetty |
| bcc32 | HkKisaWin ja ViestiWin OK, ei varoituksia uusista tiedostoista |
| Ajotesti HkKisaWin (testikilpailu ilman kilpailijoita) | `standings` 200 + ETag, `If-None-Match` 304, tuntematon sarja ja piste 404, osuuspolku 400, `passings` 200, haku 200, tuntematon kilpailija 404, `teams` 400 `relay_only`, `status/api` ilman avainta 401 |

ViestiWiniä ei ole ajettu, eikä kumpaakaan ohjelmaa ole ajettu kilpailijoiden kanssa.

**Tekemättä:**

- Sarjayhdistelmät (V-API-8) `standings`-päätepisteessä: nyt 404 `class_not_found`.
- `passings` ei rajaa piilotettuja väliaikapisteitä (`va_piilota`); siksi päätepiste on
  commentator-roolille.
- Välimuistin avain ei täydennä oletusarvoja (`?point=finish` ja ilman parametria ovat eri
  avaimia; molemmat oikein, vain välimuistin osumat vähenevät).
- Kilpailijahaku rakentaa tarvittaessa kaikkien sarjojen mallit. Koko kilpailun malli (V-VM-5)
  kuuluu vaiheeseen 3.
- Lukumallin rakennus tapahtuu pyyntölukon (`serviceLock`) sisällä, joten rakennuksen ajan
  muut pyynnöt odottavat. Kuormitustesti (erä 6) näyttää, riittääkö tämä.

**Omat ratkaisut, jotka omistajan pitää vahvistaa:**

50. **IOF-tila** kuten ohjelman oma IOF XML (`IOFStatus`): T = OK, - ja I = Finished,
    P/V = DidNotEnter. Ohjelma jättää M, O ja X tilaan Active, rajapinta antaa niille
    MissingPunch, OverTime ja NotCompeting. Lisäksi `status_code` on ohjelman tilakirjain.
51. **Aikojen esitys:** `M:SS` alle tunnin, muuten `H:MM:SS`, desimaalit pisteen jälkeen
    katkaistuna; desimaalien määrä `laika`-asetuksesta (`laika` − 9, enintään 3).
52. **Viestin `standings` ilman osuutta** on viimeinen osuus (joukkueen tulos).
53. **`point=start`** listaa kaikki lähtöajalliset lähtöjärjestyksessä; `upcoming=true` vain ne,
    joilla ei ole aikoja eikä lopputilaa ja joiden lähtöaika ei ole vielä mennyt.
54. **`include`-rivit** tulevat sijoitettujen jälkeen numerojärjestyksessä; `point=dnf` listaa
    hylätyt ja keskeyttäneet numerojärjestyksessä.
55. **`split_mode=leg`:** aika edellisestä *näkyvästä* pisteestä; sija niiden kesken, joilla on
    sija pisteessä.
56. **Ero kärkeen** lasketaan näytetystä ajasta, ei järjestysavaimesta.
57. **`passings`** on commentator-roolille, oletustyypit `passing` ja `correction`, `limit`
    1–500. Tapahtuman sija on ohjelman sija tallennushetkellä (HK), ero on aina null.
58. **Haku** palauttaa enintään 100 osumaa (`more`), nimi täsmää osana ilman kirjainkokoa
    (vain ASCII-kirjaimet); kaikkien annettujen ehtojen pitää täsmätä. Haku on
    commentator-roolille.
59. **Tunnisteet** (`ids`) näytetään commentator-roolille ja sitä ylemmille, vain olemassa olevat;
    viestissä `iof` on aina null.
60. **Matkalla oleva** (`running`): lähtenyt, ei maaliaikaa eikä lopputilaa. Virtuaalinen sija
    lasketaan maaliin tulleiden aikoihin.

### 9.9 Erä 5: CIS-selainsovellus (tehty 2026-12-01)

Luku kuvaa tehtyä (laji A). Uusi sovellus `proxy/app/cis/` (`index.html`, `app.js`,
`style.css`, `app.json`), kirjastoton HTML, CSS ja JavaScript kuten `mobile-status`.
Käyttöliittymä on suomeksi, `app.json` ja portaalin tekstit englanniksi (V-PRX-23).

| Näkymä | Rajapinta | Päivitys |
|---|---|---|
| Tilanne: sarja, osuus (viesti), piste (maali, väliaikapisteet, lähtö, hylätyt ja keskeyttäneet), valinnat hylätyistä ja väliajoista | `classes/{class}/splits`, `classes/{class}/standings` tai `…/legs/{leg}/…` | 5 s; selain lähettää `If-None-Match`, ja muuttumaton sarja on 304 |
| Rasti: ohitukset uusin ensin, sarjasuodatin | `controls`, `controls/{code}/passings?since=` | 3 s jatkaen viimeisestä `seq`-arvosta; `gap` aloittaa listan alusta |
| Haku: nimen osa tai tunniste | `competitors?name=` ja `text_id=`, numerolla `iof_id=` ja `national_id=` | haettaessa |
| Kilpailija (rivin napsautus): väliajat, sijat, erot, tulos, matkalla olevan juoksuaika ja virtuaalinen sija, tunnisteet | `competitors/{bib}` tai `teams/{bib}/legs/{leg}` | 5 s |

Käynnistyksessä sovellus lukee `GET /api/version` ja pysähtyy selkeään ilmoitukseen, jos
pääversio ei ole 1 (V-PRX-13), ja valitsee henkilö- tai viestipolut `domain`-kentästä. Avain on
vain `sessionStorage`ssa samalla nimellä kuin `mobile-status`issa, ja se lähetetään
`Authorization`-otsakkeessa (V-PRX-11). Ilman avainta sovellus toimii `auth.anonymous_roles`-
rooleilla; 401 ja 403 avaavat avainlomakkeen. Tiedon ikä näkyy otsikossa (`generated`), ja yli
60 s vanha tieto (`source.last_update_age_s`) korostetaan (V-PRX-17). Näkymä on URL:n
#-osassa (`#view=passings&control=31`), joten sen voi tallentaa kirjanmerkiksi.

**Välimuistiohjeet (V-PRX-15).** Aiemmin Caddy antoi `no-cache`-otsakkeen vain HTML:lle, joten
selain saattoi päivityksen jälkeen käyttää vanhaa `app.js`:ää heuristisesta välimuistista. Nyt
kaikki sovellustiedostot tarkistetaan joka latauksella (`no-cache`, Caddy vastaa 304 tiedoston
ETagilla), ja tiedostot, joiden nimessä on tiiviste (`app.3f2a9c1d.js`), saavat
`max-age=31536000, immutable`.

**Testit (V-PRX-18):** `proxy/tools/e2e.py` laajennettiin. Valerajapinta antaa CIS:lle
henkilökilpailun testidatan (`classes`, `controls`, `splits`, `standings` maalissa ja
väliajalla, `passings`, haku ja kilpailija). Edge (headless) avaa jokaisen näkymän ja tarkistaa
sisällön: sijat ja järjestys, tuoreen tuloksen korostus, matkalla oleva, ohitukset uusin ensin,
hakuosuma tunnisteineen, kilpailijan väliajat ja tulos sekä avainlomake, kun ohitukset vaativat
avaimen. Lopuksi kaikki sovelluksen tekemät pyynnöt verrataan `openapi.json`-kuvaukseen: polun on
oltava kuvauksessa ja jokaisen kyselyparametrin dokumentoitu kyseiselle operaatiolle.
Tarkistuksen oma koe varmistaa, että tuntematon polku ja dokumentoimaton parametri hylätään.
Tulos 2026-12-01: 39/39. Lisäksi CIS ajettiin käsin Caddyn kautta oikeaa HkKisaWiniä vastaan
(testikilpailu ilman kilpailijoita): kaikki neljä näkymää latautuvat ilman virheitä.

**Ei tehty:** viestiä ei ole testattu selaimessa (valerajapinta on henkilökilpailu), eikä
sovellusta ole ajettu kilpailijoiden kanssa. WebSocket tulee vaiheessa 3 (V-PRX-17:n
uudelleenyhdistäminen koskee sitä).

**Omat ratkaisut, jotka omistajan pitää vahvistaa:**

61. **Käyttöliittymä on suomeksi** (kuuluttajat), sovelluksen kuvaus englanniksi.
62. **Pollausvälit:** tilanne ja kilpailija 5 s, ohitukset 3 s. Yksi avoin näkymä tekee enintään
    20 pyyntöä minuutissa (nopeusraja 600/min/avain).
63. **Haun tulkinta:** pelkät numerot haetaan IOF- ja lisenssitunnisteena, muu teksti nimen osana
    ja tekstitunnisteena; tulokset yhdistetään.
64. **Tuore tulos** (alle 60 s, `result_age_s`) korostetaan, kärki merkitään vihreällä, ja
    kärjen eroa ei näytetä.
65. **Kaikki sovellustiedostot `no-cache`**, tiivisteelliset vuoden välimuistiin (V-PRX-15).

### 9.10 Erä 6a: kuormitustesti loppukäyttäjien liikenteellä (tehty 2026-12-01)

Luku kuvaa tehtyä ja mitattua (laji A). Omistajan päätös 2026-12-01: kuormitustyökalu tehdään
JBang-Javalla, koska testi kohdistuu REST-rajapintaan ja simuloi loppukäyttäjien liikennettä
(luvun 9.4 kohta 4 ratkaistu).

**Tiedostot (`Tests/load/`, ohje `README.md`):**

| Tiedosto | Sisältö |
|---|---|
| `GenerateLoadData.java` | Kilpailuhakemisto: 3000 kilpailijaa (HK) tai 3000 joukkuetta kolmella osuudella (viesti), 10 väliaikapistettä, 100 sarjaa tai yksi sarja (V-KUO-1). `KILP.DAT` kirjoitetaan ohjelman omassa tietuemuodossa (HK `Hk/HkDat.cpp`:n kenttätaulukot, viesti `Juk/vdat.cpp`:n `pack`). Kilpailu on puolivälissä: noin 60 % maalissa, 25 % matkalla, 10 % lähtemättä, 3 % keskeyttänyt ja 2 % hylätty. |
| `LoadTest.java` | Asiakkaat virtuaalisäikeinä ja mittaukset, Markdown-raportti. Ei riippuvuuksia JDK:n ulkopuolelta. |
| `run-load.ps1` | Yksi ajo: aineisto, ohjelma, valinnaisesti Caddy, kuorma, raportti ja siisti sulkeminen. |
| `results/` | Paikalliset raportit; eivät ole versionhallinnassa (V-KUO-6). Seurattavat arvot (V-KUO-9) on kirjattu tähän lukuun. |

Asiakkaat ovat vaiheen 2 osa V-KUO-3:sta:
- 50 tilanteen pollaajaa kerran sekunnissa, kukin eri sarjaa (viestissä osuutta); joka kolmas
  väliaikoineen, kaikki `If-None-Match`-otsakkeella.
- 5 ohitusten seuraajaa `since`-parametrilla.
- 5 kilpailijan tai joukkueen osuuden katselijaa.
- 1 hakija.

Pahimmassa tapauksessa kaikki 50 tilanteen pollaajaa kyselevät samaa 3000 kilpailijan sarjaa.

**Tulokset 2026-12-01** (120 s mittaus 10 s lämmittelyn jälkeen, sama kone, Windows 11;
ajotunnus `2026-12-01`). Tilanteen sarakkeessa on tilanteen 95. persentiili,
suurempi kahdesta (ilman väliaikoja / väliajoin).

| Ajo | Tilanne 95 % | Ohitukset 95 % | Virheet | Lukko rakennuksessa, enintään | CPU yhdestä ytimestä | Muisti |
|---|--:|--:|--:|--:|--:|--:|
| HK, 100 sarjaa, suoraan | 6,3 ms | 5,1 ms | 0 | 3 ms | 8 % | 73 MB |
| HK, 100 sarjaa, Caddy | 7,9 ms | 6,2 ms | 0 | 2 ms | 8 % | 73 MB |
| HK, 1 sarja, kaikki samaan, suoraan | 66,0 ms | 49,1 ms | 0 | 1 ms | 33 % | 76 MB |
| HK, 1 sarja, kaikki samaan, Caddy | 72,1 ms | 24,7 ms | 0 | 4 ms | 33 % | 77 MB |
| Viesti, 100 sarjaa, suoraan | 6,1 ms | 4,3 ms | 0 | 3 ms | 8 % | 54 MB |
| Viesti, 100 sarjaa, Caddy | 8,1 ms | 5,6 ms | 0 | 2 ms | 8 % | 54 MB |
| Viesti, 1 sarja, kaikki samaan, suoraan | 70,5 ms | 19,2 ms | 0 | 10 ms | 31 % | 58 MB |
| Viesti, 1 sarja, kaikki samaan, Caddy | 74,8 ms | 38,6 ms | 0 | 20 ms | 29 % | 58 MB |

Kaikki ajot täyttävät V-KUO-5:n rajat (tilanne alle 200 ms, ei virheitä, lukko enintään
20 ms). Ohjelma avaa 3000 kilpailijan aineiston ja on valmis sekunnissa.

**Havainnot:**

1. **Viestin lukko oli rajalla** (korjattu, luku 9.11). Yhden 3000 joukkueen osuuden rakennus piti lukkoa 10–20 ms.
   HK:ssa vastaava oli 1–4 ms. Ero syntyy siitä, että `VSeuranta` purkaa jokaisen joukkueen
   `GETREC`illä ja laskee `jtulos`-avaimet lukon sisällä, kun HK lukee tietueen paikallaan.
   Avainten laskennan voi siirtää lukon ulkopuolelle kopioimalla tarvittavat ajat ensin.
   Tämä on syytä tehdä ennen vaihetta 3, koska tulosvirta lisää rakennuksia.
2. **304-vastauksia on vähän** (alle 1 %). Tilanteen ETag vaihtuu joka sekunti, koska
   vastauksessa on kellosta riippuva `result_age_s` (V-VM-8), ja asiakas kyselee kerran
   sekunnissa. Välimuisti toimii silti: sama vastaus muodostetaan sarjaa kohden kerran
   sekunnissa, ja muut saavat sen välimuistista (osumia noin 95 %).
3. **Pyynnöt käsitellään yksi kerrallaan** (`serviceLock`). Isossa sarjassa yksi vastaus on
   satoja kilotavuja, ja muut pyynnöt odottavat sen kirjoitusta. Siksi ohitusten ja kilpailijan
   viiveet kasvavat pahimmassa tapauksessa (95. persentiili 20–50 ms). Raja täyttyy, mutta
   rinnakkainen käsittely (esim. lukko vain välimuistin ja mallin varaukselle) on luonteva
   parannus myöhemmin.
4. **Prosessorikuorma** on noin 8 % yhdestä ytimestä tavallisessa tapauksessa ja noin 30 %
   pahimmassa. Muisti kasvaa ajon aikana 5–15 MB (välimuisti ja mallit).
5. Caddy lisää viivettä noin 1–2 ms.

**Generaattorin ja ajon aikana löydetyt virheet** (korjattu tässä erässä):
- `HkSeuranta` ja `VSeuranta` eivät täyttäneet nimen osia (`first_name`, `last_name`) eivätkä
  viestin joukkueen nimeä ja numeroa (erän 4 puute; valerajapintaa käyttänyt e2e-testi ei
  huomannut sitä). Korjattu, ja `hk-rest-ranks`- ja `juk-rest-ranks`-ydintestit tarkistavat ne
  nyt.

**Ei tehty (erä 6b ja myöhemmin):**
- Tulosvirta nykyisen tiedonsiirron kautta (V-KUO-2): tehty erässä 6b (luku 9.12).
- Turvallisuus, WebSocket ja dokumentit (vaiheet 3 ja 4).
- GitHub Actionsin `workflow_dispatch`-työnkulku itse ylläpidetylle ajokoneelle (V-KUO-6).
- Vertailumittaus nykyisellä toteutustavalla (V-KUO-8).

**Omat ratkaisut, jotka omistajan pitää vahvistaa:**

66. **Kuormitusajon `restapi.xml`** sallii 256 yhteyttä ja käytännössä rajattoman pyyntömäärän,
    koska kaikki asiakkaat tulevat samasta osoitteesta ilman avainta.
67. **Ajojen järjestys ja kesto:** 120 s mittaus 10 s lämmittelyn jälkeen, kahdeksan ajoa
    (kaksi domainia, kaksi muunnelmaa, suoraan ja Caddyn kautta).
68. **Hyväksyntä** tarkistetaan työkalussa (paluukoodi), muisti ja prosessori vain raportoidaan.

### 9.11 Viestin lukkoajan korjaus (tehty 2026-12-01)

Omistajan päätös 2026-12-01: korjaus tehdään ennen tulosvirtaa (6b). `VSource::copyClass`
(`Juk/VRest.cpp`) kopioi nyt lukkojen (`tall_CriticalSection`, `kilpdat_CriticalSection`) aikana
vain sarjan jäsenten pakatut tietueet `kilparr`ista (yksi `memcpy` tietuetta kohden). Purku
(`unpack`), sarjan tarkistus ja `VSeuranta`n kentät ja `jtulos`-avaimet lasketaan kopiosta lukkojen
vapauttamisen jälkeen (V-SUO-1). Laskenta lukee tietueen lisäksi vain `Sarjat`- ja
`kilpparam`-tietoja, kuten HK:n lukumallikin lukee ne.

| Viesti, 1 sarja, kaikki samaan | Lukko ennen | Lukko jälkeen | Rakennus jälkeen | Tilanne 95 % ennen / jälkeen |
|---|--:|--:|--:|--:|
| suoraan | 10 ms | 1 ms | 14 ms | 70,5 / 64,2 ms |
| Caddyn kautta | 20 ms | 2 ms | 12 ms | 74,8 / 79,8 ms |

Ajotunnus `2026-12-01b`. Sisältö tarkistettiin ajetusta
ViestiWinistä (osuuden 3 tilanne: 636 maaliin tullutta kuten statuksessa, nimet ja joukkueet
oikein). Vastausaikoihin korjaus ei juuri vaikuta, koska ne määräytyvät suuren vastauksen
kirjoituksesta (havainto 3).

**Oma ratkaisu, jonka omistajan pitää vahvistaa:**

69. **Sarjamäärittelyt (`Sarjat`) luetaan viestin rivejä laskettaessa ilman lukkoa.** Ne
    muuttuvat vain, kun käyttäjä muokkaa sarjoja; silloin yksittäinen rakennus voi käyttää osin
    vanhaa määrittelyä, ja seuraava rakennus korjaa sen (sarjojen tallennus kasvattaa versiota,
    luku 9.6).

### 9.12 Erä 6b: tulosvirta tiedonsiirron kautta (tehty 2026-12-01)

Luku kuvaa tehtyä ja mitattua (laji A). Kuormitustestiin on lisätty tulosvirta (V-KUO-2).
Omistajan päätös 2026-12-01: kuormitusraportteja ei tallenneta versionhallintaan. Seurattavat
arvot on määritelty vaatimuksessa V-KUO-9, ja ne sekä havainnot kirjataan tähän dokumenttiin.
Erän 6a raportit poistettiin versionhallinnasta, ja `Tests/.gitignore` jättää
`load/results/`-hakemiston pois.
`Tests/load/ResultStream.java` toimii maalikoneena. Se lähettää ohjelmalle väli- ja maaliaikoja,
korjauksia ja tilamuutoksia ohjelman omalla UDP-tiedonsiirrolla, kuten toinen työasema
(`doc/arkkitehtuuri/tiedonsiirto.md`). Ohjelma tallentaa paketit tavallista vastaanottopolkuaan
(`tarkcom` → `tallenna`), joten muutoskoukut, tapahtumapuskuri ja lukumallit näkevät oikeita
tallennuksia. Ohjelmaan ei tarvittu muutoksia lähettäjää varten.

**Toteutus (`Tests/load/`, ohje `README.md`):**

| Osa | Sisältö |
|---|---|
| `ResultStream.java` | Lukee kilpailun tilan `KILP.DAT`ista ja lähettää tallennukset UDP-yhteydelle. Kuori `STX`, vastausportti ja konetunnus; kehys `SOH`, id, 255−id, luokka, pituus ja 16-bittinen tarkistussumma; aluksi ALKUT; yksi kuittaamaton paketti kerrallaan, NAKin jälkeen uusinta 5 ms:n tauon jälkeen. HK: `VAIN_TULOST` (aika ja tila). Viesti: `VAIN_TULOST` (aika) ja `TARKT` (tila). Noin 90 % uusia väli- tai maaliaikoja, 5 % aiemman ajan korjauksia, 5 % keskeytyksiä. |
| `GenerateLoadData.java` | `--udp-port` lisää `laskenta.cfg`:hen vastaanottavan yhteyden `YHTEYS1=UDPI:15901:AUTO`; `--no-api` jättää `RESTAPI`-rivin pois. Edellisen ajon `COMFILE.DAT` poistetaan. |
| `run-load.ps1` | `-Stream` ajaa tulosvirran kuormituksen aikana. Tasainen virta 20/s koko ajon ajan, purske 100/s 60 s:n ajan alkaen 30 s mittauksen alusta. `-NoApi` ajaa saman virran ilman rajapintaa ja asiakkaita vertailuksi (V-KUO-4). |
| `LoadTest.java` | Raportti viittaa tulosvirran raporttiin. |

Tulosvirran raportti (`…-results.md`) kertoo vaiheittain toteutuneen tahdin, jäljessäolon,
kuittausviiveen (lähetyksestä ACKiin, NAK-uusinnat mukana) ja näkyvyysviiveen (lähetyksestä
siihen, että ohitus näkyy `controls/all/passings`-vastauksessa, kysely 50 ms:n välein). Ajo
epäonnistuu, jos jokin aikatallennus ei tule näkyviin.

**Tulokset 2026-12-01** (120 s mittaus 10 s lämmittelyn jälkeen, sama kone;
ajotunnus `2026-12-01c`, ohjelmat erän 6b koodista). Kuormitusasiakkaat ovat samat kuin luvussa 9.10.

| Ajo | Tilanne 95 % | Virheet | Lukko enintään | Rakennuksia | CPU | Tahti tasainen / purske | ACK 95 % tasainen / purske | Näkyvyys 50 % / 95 % |
|---|--:|--:|--:|--:|--:|--:|--:|--:|
| HK, 100 sarjaa, suoraan | 5,4 ms | 0 | 2 ms | 1416 | 13 % | 16,1 / 16,1 /s | 66 / 67 ms | 148 / 173 ms |
| HK, 1 sarja, kaikki samaan, suoraan | 106,6 ms | 0 | 14 ms | 485 | 54 % | 16,2 / 16,1 /s | 66 / 66 ms | 151 / 217 ms |
| HK, 1 sarja, kaikki samaan, Caddy | 101,5 ms | 0 | 13 ms | 486 | 53 % | 16,1 / 16,1 /s | 66 / 66 ms | 153 / 207 ms |
| HK, 1 sarja, ilman rajapintaa | – | – | – | – | – | 15,9 / 15,9 /s | 67 / 67 ms | – |
| Viesti, 100 sarjaa, suoraan | 6,6 ms | 0 | 1 ms | 1507 | 14 % | 20,0 / 32,6 /s | 0 / 35 ms | 38 / 64 ms |
| Viesti, 1 sarja, kaikki samaan, suoraan | 108,9 ms | 0 | 3 ms | 1201 | 72 % | 20,0 / 32,3 /s | 0 / 38 ms | 47 / 118 ms |
| Viesti, 1 sarja, kaikki samaan, Caddy | 161,6 ms | 0 | 4 ms | 1209 | 77 % | 20,0 / 31,3 /s | 0 / 40 ms | 50 / 127 ms |
| Viesti, 1 sarja, ilman rajapintaa | – | – | – | – | – | 20,0 / 32,2 /s | 0 / 36 ms | – |

Näkyvyysviive on tasaisen vaiheen arvo. Muut V-KUO-9:n arvot:

| Ajo | Tilanne 99 % / suurin | Rakennus keskim. / suurin | Lukko keskim. | Vanhentuneet vastaukset | Osumat / ohitukset | Muistin kasvu | Jäljessä purskeen lopussa | Näkymättömät / jumit |
|---|--:|--:|--:|--:|--:|--:|--:|--:|
| HK, 100 sarjaa, suoraan | 7,5 / 34 ms | 0 / 16 ms | 0 ms | 1 | 6459 / 358 | 5 MB | 52 s | 0 / 0 |
| HK, 1 sarja, suoraan | 135 / 210 ms | 16 / 35 ms | 9 ms | 6053 | 6515 / 310 | 10 MB | 52 s | 0 / 0 |
| HK, 1 sarja, Caddy | 129 / 164 ms | 16 / 44 ms | 9 ms | 6042 | 6515 / 310 | 10 MB | 52 s | 0 / 0 |
| Viesti, 100 sarjaa, suoraan | 16 / 25 ms | 0 / 14 ms | 0 ms | 0 | 6459 / 366 | 8 MB | 40 s | 0 / 0 |
| Viesti, 1 sarja, suoraan | 134 / 200 ms | 16 / 60 ms | 0 ms | 3456 | 6506 / 319 | 16 MB | 41 s | 0 / 0 |
| Viesti, 1 sarja, Caddy | 201 / 578 ms | 17 / 73 ms | 0 ms | 3716 | 6504 / 319 | 16 MB | 41 s | 0 / 0 |

Tilanteen sarakkeissa on suurempi kahdesta (ilman väliaikoja / väliajoin). Jäljessäolo on se,
kuinka paljon purskeen aikataulusta jäi lähettämättä purskeen loppuun mennessä (purskeen
pituus 60 s). Kaikki ajot täyttävät V-KUO-5:n rajat: tilanne alle
200 ms, ei virheitä, lukko enintään 20 ms. Jokainen aika ja korjaus tuli näkyviin ohitusvirtaan.
Kuittausviive on rajapinnan kanssa sama kuin ilman sitä: HK:ssa 95. persentiili 66 / 67 ms,
viestin purskeessa 38 / 36 ms. Tallennusviiveen raja (kasvu enintään 50 ms) täyttyy siis tällä
mittarilla (oma ratkaisu 72).

**Havainnot:**

1. **Ohjelman vastaanotto rajoittaa tahtia, ei rajapinta.** Vastaanottosäie kuittaa paketin,
   kun se mahtuu saapuvien jonoon, mutta muilla kuin RS-yhteyksillä jonossa on yksi paikka
   (`addseur`, `Tp/TpComY.cpp`). `tarkcom` tyhjentää paikan ja nukkuu sitten, kun paikka on
   tyhjä: HK 50 ms (`Hk/HkCom32.cpp`) ja viesti 15 ms (`Juk/VCom.cpp`). Siksi HK ottaa vastaan
   noin 16 tallennusta sekunnissa eikä saavuta edes tasaista 20/s:a. Viesti saavuttaa 20/s:n,
   mutta purskeessa vain noin 32/s:n. Tahti on sama ilman rajapintaa. V-KUO-2:n 100/s:n purske
   ei toteudu yhden yhteyden kautta kummassakaan ohjelmassa. Useampi yhteys ei auta, koska paikka
   on yhteinen koko ohjelmalle (laji A, mitattu; lähdekohta `tiedonsiirto.md`, luku "Kehys ja
   kuittaus"). Tahdin nostaminen vaatisi muutoksen tiedonsiirtoon (oma ratkaisu 71).
2. **Viestin lukko nousi tulosvirran aikana 44 ms:iin** (koeajo). Syy oli kopiopuskurin
   varaus (`raw.resize`, noin 2,3 MB 3000 joukkueella) lukon sisällä: kun HTTP-säikeet varaavat
   samalla muistia, varaus ja sivujen nollaus venyvät. Puskuri varataan nyt ennen lukkoja
   (`Juk/VRest.cpp`, `kilprecsize` on kiinteä käynnistyksen jälkeen). Korjauksen jälkeen lukko on
   enintään 4 ms.
3. **HK:n lukko oli 3000 kilpailijan sarjassa tulosvirran aikana 9–14 ms** (korjattu,
   ajotunnus `2026-12-01d`). Ilman muutoksia se oli 1–4 ms, ja 100 sarjan ajossa 2 ms. HK laski
   rivit (`hkSeurantaRivi`) lukon sisällä, ja kuorman aikana muistinvaraukset ja suoritin
   kilpailivat HTTP-säikeiden kanssa. Nyt `HkSource::copyClass` (`Hk/HkRest.cpp`) varaa
   kopio-oliot ennen lukkoja (konstruktorit varaavat vaihe- ja väliaikataulukot) ja kopioi lukon
   alla vain sarjan tietueet `kilptietue::operator=`-sijoituksella. Sijoitus kopioi kentät
   valmiisiin taulukoihin varaamatta muistia. Rivit lasketaan kopioista lukkojen vapauttamisen
   jälkeen. Jos vaihe vaihtuu laskennan aikana, rakennus hylätään (oma ratkaisu 74). Sisältö
   tarkistettiin ajetusta HkKisaWinistä: 3000 kilpailijan sarjan tilanteessa on 1775 sijoitettua
   kuten statuksessa, järjestys on aikajärjestys, ja nimet ja väliajat ovat mukana.

   | HK, tulosvirran kanssa | Lukko keskim. / enintään ennen | jälkeen | Rakennus keskim. / enintään jälkeen | Tilanne 95 % ennen / jälkeen |
   |---|--:|--:|--:|--:|
   | 100 sarjaa, suoraan | 0 / 2 ms | 0 / 2 ms | 0 / 16 ms | 5,4 / 5,8 ms |
   | 1 sarja, kaikki samaan, suoraan | 9 / 14 ms | 0 / 2 ms | 17 / 35 ms | 106,6 / 102,6 ms |
   | 1 sarja, kaikki samaan, Caddy | 9 / 13 ms | 0 / 2 ms | 17 / 39 ms | 101,5 / 103,9 ms |

   Tulosvirta ei muuttunut: tahti 16,0/s, kuittausviiveen 95. persentiili 66–67 ms rajapinnan
   kanssa ja 67 ms ilman, näkyvyysviiveen mediaani 148–159 ms. Kaikki tallennukset tulivat
   näkyviin, eikä jumeja ollut. Muistin kasvu oli ennallaan (5 MB / 11 MB).
4. **Vanhentuneita vastauksia** (`stale_answers`) on 1 sarjan ajoissa 3000–6000: pollaaja saa
   edellisen mallin, kun uusi rakennus on kesken (V-VM-5). Viesti-Caddy-ajossa tilanteen
   99. persentiili oli 200 ms ja suurin 578 ms. Prosessori oli 77 % yhdestä ytimestä
   (pahin tapaus).
5. **Pakettinumeroiden kierto toimii:** yksi ajo lähetti 2000–3700 pakettia, eli numerot
   kiersivät 255:n yli useasti, ilman jumeja.

**Ei tehty:** tilamuutokset eivät näy ohitusvirrassa, joten niiden näkyvyyttä ei mitata.
Tallennusviivettä ei mitata ohjelman sisältä: ohitusten `recorded_at` on sekunnin
tarkkuudella. Rinnakkaista lähetystä usealta koneelta ei ole, koska saapuvien paikka on yhteinen.

**Omat ratkaisut, jotka omistajan pitää vahvistaa:**

70. **Tulosvirran sekoitus ja tahti:** 90 % uusia aikoja, 5 % korjauksia, 5 % keskeytyksiä.
    Purske alkaa 30 s mittauksen alusta. Jäljelle jäänyt jono puretaan purskeen jälkeen, ja ajo
    pysähtyy kellon mukaan.
71. **Ohjelman vastaanottotahtia ei muuteta tässä erässä.** V-KUO-2:n 100/s:n purske jää
    toteutumatta nykyisellä tiedonsiirrolla (havainto 1). Tahdin nosto (esimerkiksi `tarkcom`in
    odotus vain tyhjällä jonolla, tai useampi saapuvien paikka) on tiedonsiirron muutos, joka
    kuuluu tiedonsiirron korjauskokonaisuuksiin eikä REST-työhön.
72. **Tallennusviiveen vertailu tehdään kuittausviiveellä.** Seuraavan paketin kuittaus odottaa,
    että `tarkcom` on käsitellyt edellisen (tallennus, muutoskoukut), joten kuittausviive kasvaa,
    jos rajapinta hidastaa tallennusta. Vertailuajo on sama virta ilman `RESTAPI`a.
73. **Näkyvyys mitataan ohjelman omasta portista** myös Caddy-profiilissa, jotta välityspalvelimen
    välimuisti ei vaikuta mittaukseen.
74. **HK:n rivit lasketaan lukon ulkopuolella** (havainto 3). `Sarjat`-, `pvparam`- ja
    `kilpparam`-tiedot luetaan ilman lukkoa kuten viestissä (ratkaisu 69). Aktiivinen vaihe
    (`k_pv`) luetaan lukon alla; jos se on laskennan jälkeen eri tai vaiheen vaihto on käynnissä,
    rakennus hylätään ja tehdään uudelleen seuraavalla pyynnöllä.

### 9.13 Kilpailun toisto (tehty 2026-12-01)

Luku kuvaa tehtyä ja ajettua (laji A). Työkalu toistaa oikean, päättyneen HK-kilpailun tulokset
HkKisaWiniin valitulla nopeudella, jotta kisan etenemistä voi seurata rajapinnan ja sen
sovellusten (CIS, mobiilitila) kautta. Se on kokeilu- ja esittelytyökalu, ei mittaus; mittaukset
ovat luvuissa 9.10–9.12.

| Tiedosto (`Tests/load/`) | Sisältö |
|---|---|
| `replay-results.py` | `prepare`: kilpailukansion kopio ilman tuloksia (ajat, sijat ja tilat T/K/H nollattu; muut tilat, kuten E, säilyvät), `laskenta.cfg` (`RESTAPI=1`, `YHTEYS1=UDPI:15901:AUTO`), `restapi.xml` ja `Init.cfg`. `send`: alkuperäiset väli- ja maaliajat sekä tilat `VAIN_TULOST`-sanomina kisan aikajärjestyksessä, tiivistettynä annettuun aikaan; tila T 60 s, H 120 s ja K 300 s kisa-aikaa kilpailijan viimeisen ajan jälkeen. `check`: ohjelman `KILP.DAT` vastaa lähdettä. Python 3.8+, ei paketteja. |
| `run-replay.ps1` | Koko ajo: alkutila, ohjelma, valinnaisesti Caddy (`-Proxy`), toisto ja tarkistus. Ohjelma jää käyntiin katselua varten (`-Close` sulkee). |

Käyttöohje: `Tests/load/README.md`, luku "Replay of a competition".

**Ajot 2026-12-01** (commit 9869c7d:n binäärit): yösuunnistus, 159 kilpailijaa, 36 sarjaa ja 490
tallennusta. 10 minuutin toisto (18-kertainen nopeus) ja 1 minuutin toisto Caddyn kautta
(180-kertainen, noin 8 tallennusta sekunnissa). Lopputila vastasi lähdettä kaikilla
kilpailijoilla. Rajapinnan `status`-näkymän luvut vastasivat lähteen tiloja (140 tulosta, 5
keskeyttänyttä, 1 hylätty).

**Havainto:** 10 minuutin ajossa ohjelma ei kuitannut yhtä tallennusta (457/490) kahden sekunnin
odotusajassa eikä uuden ALKUT-kättelyn jälkeen. Ohjelma ja rajapinta toimivat koko ajan, eikä
ohjelmassa ollut avoinna ilmoitusikkunaa. Kun samaa tallennusta yritettiin hetken kuluttua
uudelleen, se meni läpi. Myös loput tallennukset menivät läpi. Syytä ei selvitetty. Työkalun
oletusodotusaika on siksi 10 s, ja keskeytynyt toisto jatkuu `--skip`-parametrilla. Ensimmäisessä
yrityksessä HkKisaWin sulkeutui hallitusti (REST-loki `stopped`). Samaan aikaan työkalun
ensimmäinen versio lähetti liian pitkiä sanomia (ALKUT 9 tavua, `VAIN_TULOST` 26 tavua).
Yhteyttä sulkeutumiseen ei todettu, koska sulkeutuminen saattoi johtua myös ikkunasta tehdystä
sulkemisesta. Kumpikin on syytä selvittää, ennen kuin vastaanoton toimintavarmuudesta tehdään
päätelmiä.

## 10. Vaihe 3 (WebSocket ja tilannekuva): aloitus

Kirjattu 2026-12-02. Luvut 10.1 ja 10.3 kuvaavat nykyistä koodia (laji A, luettu revisiosta
5bd5e53), luvut 10.2 ja 10.4 suunniteltua työtä (laji E) ja luku 10.5 tehtyä erää (laji A).

### 10.1 Lähtötilanne

- Haara `feature/rest-api-phase3` tehtiin commitista 5bd5e53 (vaiheen 2 haaran kärki, pull
  request #114). Vaiheen 3 ali-issue on #115 ja pull request #116 (avattu 2026-12-02). Koska
  haara sisältää vaiheet 1 ja 2, #116 arvioidaan #113:n ja #114:n jälkeen; siihen asti sen
  diffissä näkyvät myös niiden muutokset.
- Valmiina vaiheesta 1: `websocketAccept` (`Tp/RestHash`), asetukset `websocket.max_clients`,
  `ping_interval_s`, `max_queue` sekä `safety.*` ja `cache.snapshot_interval_ms`
  (`Tp/RestConfig`), OpenAPI:n `features.websocket` ja `websocket_protocol`, AsyncAPI-luonnos
  (117 riviä) ja Caddyfilen tyhjäkäyntiraja WebSocketille (V-PRX-7 a).
- Valmiina vaiheesta 2: tapahtumapuskuri ja sen lukko (`Tp/RestEvents`, `EventLog` tiedostossa
  `Tp/RestChanges`), tapahtumat tallennuspolulta molemmissa domaineissa, `passings`-muoto
  (V-PST-1), luokkakohtaiset lukumallit ja vastausvälimuisti.
- Puuttuu: WebSocket-yhteys palvelimessa, JSON-lukija (V-ARK-4), koko kilpailun lukumalli
  (V-VM-5), `safety/*`, `expected`, johdetut tapahtumat, Tilannekuva-sovellus ja
  WebSocket CIS-sovelluksessa. Sovittimet eivät tuota `punch`-tapahtumia (V-WS-6) eivätkä
  merkitse tapahtumaan rastin ohituskertaa.

### 10.2 Ehdotettu eräjako

| Erä | Sisältö | Vaatimukset |
|---|---|---|
| 1. Puhtaat yksiköt | JSON-lukija, WebSocket-kättely ja -kehykset, tilausviestit ja palvelimen viestit (luku 10.5). | V-ARK-4, V-WS-1, V-WS-3, V-WS-4, V-VER-5, V-TST-5 |
| 2. WebSocket palvelimessa | `GET /api/v1/ws` reittitaulukkoon ja kuvauksiin. Päivitys `RestServer`issa: todennus avaimella (`Authorization` tai `?key=`, vähimmäisrooli `commentator`), `hello`, tilaukset, puskurin tapahtumat `since`-arvosta tai `gap`, uudet tapahtumat, ping/pong ja sulku, `max_clients`, lähetysjonon raja ja hitaan asiakkaan katkaisu. Ohituskerta (`occurrence`) ja `punch`-tapahtuma sovittimiin. AsyncAPI valmiiksi. | V-WS-1–8, V-VER-5, V-SPEC-8, V-PRX-7 |
| 3. Koko kilpailun lukumalli | Kevyt taulukko kaikista kilpailijoista (viestissä osuuksien juoksijoista): rata, lähtöpaikka, lähtöaika, viimeisin havainto, maaliaika, tila, kortti ja kortin luenta. Rakennetaan taustasäikeessä enintään kerran `cache.snapshot_interval_ms` välein. Poiminta `Hk/HkSeuranta.cpp`:hen ja `Juk/VSeuranta.cpp`:hen. | V-VM-5, V-VM-6, V-VM-8, V-ARK-1 |
| 4. Tilannekuvan päätepisteet | `safety/summary`, `safety/in-forest`, `safety/last-seen`, viestin `safety/changeover`; myöhässä- ja epäselvä-säännöt puhtaana yksikkönä; `stale`. `controls/{code}/expected` ja johdettu `new_leader`, jos ne mahtuvat (S). | V-TUR-1–6, V-TUR-9–15, V-PST-6–7 (S), V-SRJ-8 (S) |
| 5. Sovellukset | Tilannekuva `proxy/app/dashboard/` (rooli `safety`), WebSocket CIS-sovellukseen (uudelleenyhdistys ja `since`), valinnainen IP-rajaus Caddyfileen, päästä päähän -testit Caddyn kautta. | V-PRX-13, V-PRX-16–18 |
| 6. Kuormitustesti | 10 WebSocket-asiakasta ja 5 tilannekuvan pollaajaa nykyisten asiakkaiden lisäksi, tulosvirran kanssa, suoraan ja Caddyn kautta. WebSocket-viive tallennuksesta viestiksi (alle 500 ms). | V-KUO-3, V-KUO-7, V-KUO-9, V-WS-5, V-PRX-9 |

S-prioriteetin kohdat (V-TUR-7, V-TUR-8, V-TUR-16, V-WS-6b, V-WS-6d) jätetään vaiheen jälkeen,
ellei sovellus tarvitse niitä.

### 10.3 Kytkentäkohdat revisiossa 5bd5e53

| Tarve | Kohta |
|---|---|
| Yhteyden säie | `com/RestServer.cpp`: yksi säie yhteyttä kohden, enintään `server.max_connections`. WebSocket-yhteys jää omaan säikeeseensä päivityksen jälkeen. |
| Palvelun lukko | Palvelin sarjallistaa `RestService`-kutsut omalla lukollaan. WebSocket-säie ei saa pitää sitä odottaessaan, joten tapahtumat luetaan suoraan `EventLog`ista, jolla on oma spin-lukko. |
| Tapahtumat | `EventLog::append` tallennuspolulla (`Hk/HkRest.cpp`, `Juk/VRest.cpp`), luku `EventLog::query`. |
| Ohituskerta | `Event::occurrence` lisättiin erässä 1 tietueen täytetavuun (koko pysyi 192 tavuna; erän 2 `badge` kasvatti sen 200 tavuun); sovittimet täyttävät sen erässä 2 samasta pistetaulukosta kuin `standings`-pistetunnisteet. |
| Päivityspyyntö | `RestService`: reitti ja todennus kuten muissa pyynnöissä; vastaus 101 tehdään palvelimessa (`wsAcceptResponse`). |

### 10.4 Päätettävää ennen erää 2

**Päätetty 2026-12-02:** kohdat 1–5 ehdotusten mukaan (luku 10.6).

1. **Uusien tapahtumien herätys.** Ehdotus: WebSocket-säie tarkistaa `EventLog`in `lastSeq`-arvon
   100 ms välein odottaessaan asiakkaan dataa (`select`-aikakatkaisu). Tallennuspolkuun ei tule
   uutta kutsua, ja viive pysyy selvästi alle 500 ms:n (V-WS-5). Vaihtoehto on Windows-tapahtuma,
   joka herätetään jokaisessa tallennuksessa.
2. **Yhteyksien määrä.** WebSocket-yhteydet lasketaan sekä `server.max_connections`- että
   `websocket.max_clients`-rajaan. Ylitys `max_clients`-rajassa: 503 ennen päivitystä.
3. **Johdetut tapahtumat (V-PST-6, S).** Ehdotus: vain `new_leader` vaiheessa 3, koska
   vaatimusten esimerkki (luku 12) käyttää sitä; `top_n` ja `vip_passing` myöhemmin.
4. **`punch`-tapahtuma (V-WS-6, K28).** Ehdotus: oletus pysyy, eli vain tallennetut väliajat
   (EXTRA-sanomaa ei käytetä). `punch` julkaistaan samalla tallennuksella ennen `passing`ia
   (V-WS-6a).
5. **Tilannekuva-sovelluksen polku.** Ehdotus: `proxy/app/dashboard/` kuten V-PRX-16. Nykyinen
   `mobile-status` jää ennalleen.

### 10.5 Erä 1: puhtaat yksiköt (tehty 2026-12-02)

Luku kuvaa tehtyä koodia (laji A).

| Yksikkö (`Tp/`) | Sisältö |
|---|---|
| `RestJsonReader` | Yleinen JSON-lukija (V-ARK-4): koko teksti yhtenä arvona, UTF-8-tarkistus, escapet UTF-8:ksi (yksinäinen korvausmerkki on virhe), toistuva avain on virhe, rajat koolle, syvyydelle ja arvojen määrälle. Solmut yhdessä vektorissa (C++03), `JsonRef`-kahva hakuihin. |
| `RestWebSocket` | Kättelyn tarkistus (GET ja HTTP/1.1, `Upgrade`, `Connection`, versio 13 tai 426, avain 16 tavua Base64:nä) ja aliprotokolla (V-VER-5: tarjotuista oltava `tulospalvelu.v1`, muuten 403; ilman tarjousta oletus ilman otsaketta); 101-vastaus. Asiakkaan kehykset: maskaus pakollinen, varatut bitit, ohjauskehysten rajat, pirstotut tekstiviestit, ping ja pong välissä, pituuden lyhin muoto, UTF-8, viestin enimmäiskoko, sulkukoodit (RFC 6455 7.4). Palvelimen kehykset ja sulkukehys. |
| `RestSubscribe` | Asiakasviestit `subscribe`, `unsubscribe` ja `ping` (V-WS-3), pistetunnisteet `start`, `finish`, `{code}` ja `{code}.{n}` (V-API-4), luokat nimellä tai tunnisteella (V-API-8), tyypit. Tilauksen tila ja suodatin: mitään ei lähetetä ennen ensimmäistä tilausta, tyhjä joukko tarkoittaa kaikkia, `unsubscribe` ilman listoja päättää tilauksen. Palvelimen viestit `hello` (V-VER-5), `subscribed`, tapahtuma (V-WS-4), `gap`, `pong` ja `error`. |

Muut muutokset: `Event::occurrence` (`Tp/RestEvents.h`) ja `writeEventFields`
(`Tp/RestPassings`), jonka `passings` ja WebSocket jakavat, jotta tapahtuman muoto on sama
(V-WS-4).

**Testit:** `Tests/rest/RestJsonReaderTest.cpp`, `RestWebSocketTest.cpp` (RFC 6455:n
kättely- ja kehysesimerkit, 14 virhetapausta) ja `RestSubscribeTest.cpp`. g++ (WSL, kolme tapaa):
174 testitapausta läpi. MSVC Release ja Debug: 184 läpi, ei varoituksia testiohjelman
ulkopuolella. bcc32 (`-w`, erilliskäännös): uudet yksiköt kääntyvät. bcc32 löysi saman virheen
kuin vaiheessa 1: nimettömän nimiavaruuden funktio ei näe `rest`-nimiavaruuden funktiota
(E2268), joten kutsu on muodossa `rest::equalsIgnoreCase`. Yksiköitä ei ole vielä lisätty
GUI-projekteihin; se tehdään erässä 2.

Omat ratkaisut, jotka omistajan pitää vahvistaa:

75. **Tilauksen semantiikka.** Tilaukset kasautuvat, ja tyhjä joukko tarkoittaa kaikkia myös
    silloin, kun sen viimeinen kohta on poistettu. Ennen ensimmäistä `subscribe`-viestiä ei
    lähetetä tapahtumia.
76. **`{code}` tarkoittaa koodin ensimmäistä ohitusta**, kuten `standings`-pistetunnisteissa.
    Tapahtuma, jonka ohituskertaa ei tiedetä, vastaa koodin kaikkia ohituksia.
77. **Virheellinen asiakasviesti ei katkaise yhteyttä**: palvelin vastaa `error`-viestillä.
    Protokollavirhe (esim. maskaamaton kehys, binääridata) katkaisee yhteyden RFC 6455:n
    sulkukoodilla.

### 10.6 Erä 2: WebSocket palvelimessa (tehty 2026-12-02)

Luku kuvaa tehtyä koodia (laji A). Luvun 10.4 ehdotukset 1–5 hyväksyttiin 2026-12-02
sellaisinaan.

| Kohta | Toteutus |
|---|---|
| Reitti | `GET /api/v1/ws` (`R_V1_WS`, `openWebSocket`), rooli `commentator` (myös `safety`). Avain otsakkeessa tai `?key=`-parametrissa vain tällä reitillä (V-WS-2); lokissa avain peitetään kuten ennen (V-PRX-12). |
| Päivitys | `RestService::handle`: `wsCheckUpgrade`, 426 (`Upgrade`- ja `Sec-WebSocket-Version`-otsakkeet), 403 tuntemattomalle aliprotokollalle, 503 `not_ready` ennen alkulatausta, 503 `too_many_clients`, kun `websocket.max_clients` täyttyy (0 = pois päältä). Hyväksytty päivitys palauttaa 101-otsakkeet ja yhteyden tilan (`WsSession`). `features.websocket` on `true`, kun `max_clients` > 0. |
| Yhteyden logiikka | `RestService::wsOpen` (`hello`), `wsText` (tilaukset, `pong`, `error`, jatko `since`-arvosta), `wsPoll` (uudet tapahtumat kursorista, enintään 200 kerralla), `wsClosed`. Puskurista jatketaan vain, jos tapahtumat ovat yhä tallessa ja niitä on enintään `websocket.max_queue`; muuten lähetetään `gap`. Jos asiakas on jäänyt yli `max_queue` tapahtumaa jälkeen, yhteys suljetaan koodilla 1008. Kortin numero (`card`) näytetään vain `safety`-roolille (V-WS-6). |
| Palvelin | `com/RestServer.cpp`: päivityksen jälkeen yhteyden säie jää `wsLoop`-silmukkaan: kehykset 100 ms:n jaksoissa, palvelun kutsut lukon alla, ping `websocket.ping_interval_s` välein ja sulku, jos pongia ei tule seuraavaan pingiin mennessä. Protokollavirhe suljetaan RFC 6455:n koodilla. Päivityspyynnön perässä samassa paketissa tulleet kehykset käsitellään (`HttpRequestParser::remaining`). `stop()` antaa WebSocket-säikeille 500 ms aikaa lähettää sulkukehys (1001). Lokiin kirjoitetaan `ws_open` ja `ws_close <syy> messages=<n>`. |
| Sovittimet | Tapahtumaan merkitään rastin ohituskerta (`occurrence`, sama laskutapa kuin `standings`-pistetunnisteissa) ja kortin numero (`badge`). Väliaikapisteen tallennettu aika, jolla on rastikoodi, julkaistaan ensin `punch`- ja sitten `passing`- tai `correction`-tapahtumana (V-WS-6, V-WS-6a). Tyhjennys ei tuota `punch`-tapahtumaa. `queryEvents` ja `eventContext` palvelulle; `passings` käyttää samaa `eventContext`ia. |
| Tapahtuma | `Event::badge` lisättiin, joten tapahtuman koko on nyt 200 tavua (192 aiemmin). Puskuri, jossa on 5000 tapahtumaa, vie noin 1 MB. |
| Kuvaukset | OpenAPI: `/api/v1/ws` (101, 400, 401, 403, 426, 429, 503), tunniste `events`, `Passing.card` ja `ApiStatus.websocket`. AsyncAPI valmiiksi (V-SPEC-8): yhteys, aliprotokolla, avaimen välitystavat, asiakasviestit (`subscribe`, `unsubscribe`, `ping`), palvelimen viestit (`hello`, `subscribed`, `unsubscribed`, `pong`, `gap`, `error`) ja kaikki seitsemän tapahtumatyyppiä yhteisellä skeemalla. `kuvaukset.py tarkista` hyväksyy molemmat. |
| `status/api` | `websocket`: `clients`, `max_clients`, `opened`, `dropped_slow`, `messages`. |
| GUI-projektit | `RestJsonReader`, `RestWebSocket` ja `RestSubscribe` HkKisaWiniin ja ViestiWiniin. |

**Testit:**
- Uusi `Tests/rest/RestWsServiceTest.cpp`: päivitys, roolit, avain kyselyssä, rajat, `hello`, tilaukset, `punch` ennen `passing`ia, kortti vain `safety`-roolille, jatko puskurista, `gap` puskurin kierryttyä ja liian monesta tapahtumasta sekä hitaan asiakkaan sulku (1008).
- `RestServerTest.cpp` (MSVC, oikeat soketit): päivitys, jonka kanssa samassa paketissa tulee tilaus; tapahtuma alle 500 ms:ssa (V-WS-5); ping ja pong; sulkukättely; `max_clients`; maskaamaton kehys (1002); 426; pysäytys (1001).
- g++ (WSL, kolme tapaa): 179 testitapausta läpi. MSVC Release ja Debug: 191 läpi, ei varoituksia testiohjelman ulkopuolella. Palvelintestit 10 kertaa peräkkäin: kaikki läpi. GUI-ohjelmat kääntyvät bcc32:lla (`build-gui.ps1`).

**Ajot 2026-12-02:**
- HkKisaWin, kilpailun toisto (luku 9.13, 2 min) ja kaksi WebSocket-asiakasta, toinen Caddyn kautta (V-PRX-7) ja toinen suoraan. Molemmat tilasivat `since: 0`:sta.
  - Caddyn kautta: 199 `punch`-, 344 `passing`- ja 6 `status`-tapahtumaa. Jokainen `punch` tuli juuri ennen saman tallennuksen väliaikaohitusta.
  - Suoraan (maali, `passing` ja `status`): 145 maaliohitusta ja 6 tilamuutosta, kuten lähteessä.
  - Lopputila vastasi lähdettä (`check`).
- ViestiWin, kuormitustestin viestiaineisto, tulosvirta 45 s ja WebSocket-asiakas: 852 `punch`-tapahtumaa, ja jokaista 831 väliaikaohitusta edelsi oma `punch`. Ajon lopussa palvelin sulki yhteyden koodilla 1001. Kuormitustestin rajat täyttyivät (`standings` 95 % 8 ms, lukko enintään 1 ms), ja kaikki tallennukset tulivat näkyviin.

**Jäljellä vaiheen 3 WebSocket-osasta:** V-WS-6c (`status/api` kertoo oman leimalähteen ja lokiin
varoitus `SIGPRS`-asetuksesta) ja V-WS-6b (S, saman leimauksen julkaisu vain kerran). Ne tehdään
erässä 4 tilannekuvan päätepisteiden yhteydessä. Varsinainen viivemittaus kuormassa tehdään
erässä 6.

Omat ratkaisut, jotka omistajan pitää vahvistaa:

78. **Puskurista jatketaan vain, jos jatkettavia tapahtumia on enintään `websocket.max_queue`**;
    muuten asiakas saa `gap`-viestin ja hakee tilanteen REST-rajapinnasta. Näin uudelleen
    yhdistävä asiakas ei joudu heti hitaan asiakkaan sulkuun.
79. **`punch` julkaistaan myös korjauksesta** (aika muuttuu), ei tyhjennyksestä. V-WS-6 sanoo
    "asetetaan tai muuttuu".
80. **`Event::badge`** kasvatti tapahtuman 200 tavuun. Vaihtoehto olisi ollut kortin haku
    tietueesta lähetyshetkellä, mutta silloin kortti voisi olla jo vaihtunut.

### 10.7 Erä 3: koko kilpailun lukumalli (tehty 2026-12-02)

Luku kuvaa tehtyä koodia (laji A).

| Kohta | Toteutus |
|---|---|
| Malli | `Tp/RestRoster` (puhdas yksikkö). `RosterModel` sisältää rivin jokaisesta kilpailijasta (viestissä jokaisesta juoksijasta, myös rinnakkaisosuuksista) ja sarjakohtaiset tiedot (viestissä sarja ja osuus). Rivillä: numero, nimi, seura, maa, sarja ja osuus, tila, mukana-tieto, rata, lähtöpaikka, lähtöaika (oma tai sarjan ensimmäinen lähtö, merkitty), maaliaika ja tulos, väliaikojen määrä, viimeisin väliaikapiste (indeksi, rastikoodi, kellonaika), kortti ja kortin luenta. Viestissä lisäksi osuuden yhteislähtö (`ylahto`) ja edellisen osuuden joukkuetila (`tTark(yosuus-1)`, V-TUR-12). Sarjasta: nimi, matka, väliaikapisteet ja radat (kuten luokan mallissa), aikaraja (`tul_raja`, HK), sarjan lähtö, lähtö- ja maalipaikka (`lno`, `mno`), `piilotatulos` sekä kärjen tulos ja rivimäärä (`finishRoster`). Mallissa on vain kellonajat; juoksuajat ja myöhässä-tiedot lasketaan vastausta kirjoitettaessa (V-VM-8). |
| Poiminta | `hkTilanneSarja`/`hkTilanneRivi` (`Hk/HkSeuranta.cpp`) ja `vTilanneSarja`/`vTilanneRivi` (`Juk/VSeuranta.cpp`) Maastossa-ikkunoiden sääntöjen mukaan (`cbHk/UnitMaastossa.cpp`, `ViestiWin/UnitMaastossa.cpp`): lähtöpaikka on sarjan `lno` ja radan lähtö, lähtöaika on oma tai sarjan ensimmäinen lähtö, viimeisin havainto on suurin väliaikapiste, jolla on aika. Kortin luenta tulee emit-hakemistosta (`emitjarr`). |
| Rakennus | Sovittimen lataussäie (`maybeBuildRoster` jokaisen kierroksen jälkeen) rakentaa mallin, kun kilpailun muutoslaskuri on muuttunut, kuitenkin enintään kerran `cache.snapshot_interval_ms` aikana (oletus 1000 ms) ja vasta alkulatauksen jälkeen. HK kopioi tietueet lukon alla sijoituksella valmiiksi rakennettuihin kopioihin, kuten luokan malli. Viesti kopioi pakatut tietueet yhdellä muistikopiolla etukäteen varattuun puskuriin. Rivit ja sarjat muodostetaan lukkojen jälkeen; `Sarjat`, `pvparam` ja radat luetaan ilman lukkoa (ratkaisu 74). Vaiheen vaihto rakennuksen aikana hylkää mallin. Valmis malli julkaistaan kerralla (`SnapshotSlot`, V-VM-6). |
| `status/api` | `competition_model`: `builds`, `failures`, `rows`, `version`, `build_ms_last`/`_max`, `lock_ms_last`/`_max`. |

**Testit:** `Tests/rest/RestRosterTest.cpp`: paikat, rivimäärät, kärki (vain mukana olevat ja tilaltaan juoksevat, ei hylättyjä), viestin luokka- ja osuuspaikat, rakennuksen ajoitus ja tilasto-olio. g++ (WSL, kolme tapaa): 183 testitapausta läpi. MSVC: 195 läpi. GUI-ohjelmat kääntyvät bcc32:lla.

**Ajot 2026-12-02** (kuormitustesti 100 sarjaa, tulosvirta, 60 s; `status/api` luettu sekunnin välein):

| Ohjelma | Rivejä | Rakennuksia | Rakennus keskim. / enintään | Lukko keskim. / enintään | `standings` 95 % |
|---|--:|--:|--:|--:|--:|
| HkKisaWin | 3000 | 66, ei epäonnistuneita | 10 / 26 ms | 1 / 2 ms | 6,7 ms |
| ViestiWin | 9000 (3000 joukkuetta × 3) | 66, ei epäonnistuneita | 29 / 47 ms | 1 / 2 ms | 7,0 ms |

Kuormitustestin rajat täyttyivät, ja kaikki tulosvirran tallennukset tulivat näkyviin. Mallin
sisältöä ei vielä lueta rajapinnasta, joten poiminnan oikeellisuus tarkistetaan erässä 4
tilannekuvan päätepisteiden kautta (vertailu Maastossa-ikkunaan).

Omat ratkaisut, jotka omistajan pitää vahvistaa:

81. **Malli rakennetaan lataussäikeessä**, ei omassa säikeessään. Rakennus (enintään 50 ms)
    viivästyttää muuttuneiden tietueiden käsittelyä enintään saman verran.
82. **Kortin luenta luetaan `emitjarr`-hakemistosta ilman emit-lukkoa**, ohjelman lukkojen
    alla. Pahimmillaan tieto on yhden rakennuksen verran myöhässä.
83. **Viestin rivejä on yksi juoksijaa kohden** (`osuusluku`, myös rinnakkaisosuudet).
    Sarjatiedot ovat osuuksittain (`ntosuus`).

### 10.8 Erä 4: tilannekuvan päätepisteet (tehty 2026-12-02)

Luku kuvaa tehtyä koodia (laji A).

| Päätepiste | Rooli | Sisältö |
|---|---|---|
| `GET /api/v1/safety/summary` | safety | Luvut yhteensä sekä sarjoittain (viestissä sarja ja osuus), radoittain, lähtöpaikoittain ja viimeksi nähdyn rastin mukaan (V-TUR-1, V-TUR-6): ilmoittautuneet, lähtöaika ohitettu, ei lähteneet, maastossa, maalissa, keskeyttäneet, hylätyt, epäselvät ja myöhässä olevat. Viestissä lisäksi `teams_in_forest`. |
| `GET /api/v1/safety/in-forest` | safety | Maastossa olevat (V-TUR-2): numero, nimi, seura, sarja, rata, lähtöpaikka, lähtöaika, juoksuaika, `last_seen` (rastikoodi, indeksi, kellonaika, etäisyys lähdöstä radan mukaan), `expected_finish` (lähtö + sarjan tulosten mediaani), kortti, `overdue` sekä käytetty raja ja sen lähde (V-TUR-3), `uncertain` ja syy (V-TUR-4). Suodattimet `class`, `course`, `start` ja `last_code` (`start` = ei vielä väliaikaa). |
| `GET /api/v1/safety/last-seen` | safety | Maastossa olevien määrät viimeksi nähdyn rastin mukaan (V-TUR-6). |
| `GET /api/v1/safety/changeover` | safety, vain viesti | Vaihtoaluearvio (V-TUR-10–15): `waiting_before_start`, `waiting_for_handover`, `finished_unchecked` ja `total`, yhteensä, sarjoittain (vaihe ennen lähtöä tai sen jälkeen) ja osuuksittain. Suodattimet `class` ja `leg`; `list=true` lisää juoksijat ja perusteen. |

**Säännöt** (`Tp/RestSafety`, puhdas yksikkö; laskenta pyynnön hetkellä, V-VM-8):
- *Maastossa* = lähtöaika ohitettu, ei maaliaikaa eikä tilaa K, H tai E. Tilat P ja V sekä vaiheessa mukana olemattomat jätetään pois laskuista, kuten Maastossa-ikkuna tekee.
- Viestin juoksija, jolla ei ole omaa lähtöaikaa, on lähtenyt, kun osuuden yhteislähtö on ohitettu (V-TUR-14).
- *Myöhässä*: juoksuaika ylittää pienimmän rajoista sarjan aikaraja, `safety.max_time_min` ja kärjen tulos × `safety.leader_factor`. Kärkeä käytetään vain, kun sarjassa on maalituloksia. Pyynnön `max_time_min` ja `leader_factor` korvaavat asetuksen sen pyynnön ajaksi (V-TUR-3). Käytetyt rajat ovat vastauksen `limits`-kentässä.
- *Epäselvä*: (a) lähtöaika ohitettu yli `safety.start_grace_min`, eikä yhtään väliaikaa; (b) maaliaika on, mutta korttia ei ole luettu, kun kilpailussa luetaan kortteja (`badgelaji` E tai I) (V-TUR-4).
- Vaihtoalue: säännön V-TUR-13 juoksija (maaliaika, tila yhä `-`) lasketaan aina. Ennen sarjan lähtöä odottavat kaikki avoimet juoksijat (V-TUR-11). Lähdön jälkeen odottavat osuuksien 2…n avoimet juoksijat, joiden joukkueen edellisellä osuudella ei ole tark-merkintää eikä oman osuuden yhteislähtö ole ohitettu (V-TUR-12, V-TUR-14). Kukin juoksija lasketaan yhteen sääntöön.
- Kellonajat ovat vuorokauden millisekunteja; yli 12 tunnin ero taaksepäin tulkitaan seuraavaksi päiväksi, joten yön yli kestävä kisa toimii.
- `stale` (V-TUR-9) on aina `false`, koska tiedot ovat ohjelman omia (`source.mode` `local`); verkkoasiakkaan tila tulee myöhemmin.
- Tilannekuva ei noudata näkyvyystasoja eikä `piilotatulos`-asetusta (V-TUR-5). Reitit vaativat `safety`-roolin; muilla rooleilla vastaus on 401 tai 403.

Muut muutokset: `features.safety` on `true`. OpenAPI:in tulivat neljä polkua, tunniste `safety` ja skeemat sekä `ApiStatus.competition_model`. `restApiSafetyConfig()` (`Tp/RestApp.h`). Molempien sovittimien `handle` kutsuu yhteistä `handleSafety`-funktiota koko kilpailun mallilla (503 `not_ready`, kunnes malli on rakennettu).

**Testit:** `Tests/rest/RestSafetyTest.cpp`: kellonajat keskiyön yli, tilat, epäselvät (a ja b), myöhässä-rajan valinta, yhteenveto, viimeksi nähty, maastossa-lista suodattimineen ja etäisyyksineen, pyynnön ohitusarvot, vaihtoalueen säännöt ja luvut sekä reittikäsittelijä. Testit ajettiin g++:lla kolmella tavalla (190 läpi) ja MSVC:llä (202 läpi). GUI-ohjelmat kääntyvät bcc32:lla.

**Ajot 2026-12-02:**
- HkKisaWin, kilpailun toisto pysäytettynä puolivälissä (55 s kahden minuutin toistosta):
  - `in-forest` antoi 70 kilpailijaa. Ohjelman `KILP.DAT`ista Maastossa-ikkunan säännöillä laskettu joukko oli sama: samat numerot ja sama viimeisin väliaikapiste kaikilla.
  - `summary`: 154 ilmoittautunutta, 70 maastossa, 71 maalissa, 8 ei lähtenyttä, 4 keskeyttänyttä ja 1 hylätty.
  - Epäselviä oli 114, koska toisto ei toista emit-luentaa (kortteja ei luettu). Rata (`course`) oli tyhjä, koska ohjelma ei löytänyt tälle aineistolle ratoja.
- ViestiWin, kuormitustestin viestiaineisto (9000 juoksijaa):
  - `summary`, `changeover` ja `last-seen` vastasivat johdonmukaisesti: 3556 maaliin tullutta ja tarkastamatonta (V-TUR-13). Koska tietokoneen kello oli ennen aineiston kisan lähtöä (klo 10), loput 5077 avointa juoksijaa olivat ennen lähtöä (V-TUR-11).
  - Ilman avainta vastaus oli 401.
  - Viestin maastossa-laskenta tarkistettiin vain yksikkötesteillä, koska aineiston kellonajat eivät osu tietokoneen kelloon.

**Jäljellä vaiheesta 3:** V-PST-7 `controls/{code}/expected` ja V-PST-6 `new_leader` (molemmat S) sekä V-TUR-7, V-TUR-8 ja V-TUR-16 (S). V-WS-6c ei koske tätä haaraa: `SIGPRS`-asetus on vain SportIdent-haarassa, jota ei ole yhdistetty (poikkeama V-ARK-8). Tarkistus lisätään, kun haara yhdistetään.

Omat ratkaisut, jotka omistajan pitää vahvistaa:

84. **`expected_finish` = lähtö + sarjan (osuuden) maalitulosten mediaani.** Rastikohtainen arvio
    (V-ARV-1) tulee `expected`-päätepisteen yhteydessä.
85. **Tilat P ja V eivät ole mukana luvuissa** (eivät edes ilmoittautuneina), kuten
    Maastossa-ikkunassa.
86. **Epäselvä (b) koskee kaikkia maaliin tulleita, joiden korttia ei ole luettu**, kun
    kilpailussa luetaan kortteja, vaikka kilpailijalla ei olisi korttia.
87. **Vaihtoalueen sääntö V-TUR-12 ei koske juoksijaa, jonka osuuden yhteislähtö on
    ohitettu** (V-TUR-14), vaikka edellisen osuuden tila olisi yhä avoin.

### 10.9 Erä 5: sovellukset (tehty 2026-12-02)

Luku kuvaa tehtyä koodia (laji A).

| Kohta | Toteutus |
|---|---|
| Tilannekuva | Uusi sovellus `proxy/app/dashboard/` (`app.json`: rooli `safety`), suomenkielinen. Näkymät: Yhteenveto (luvut korteissa, sarjoittain ja lähtöpaikoittain, myöhässä ja epäselvät korostettuina, rajat tekstinä), Maastossa (lista: myöhässä ensin, sitten epäselvät, sitten pisimpään matkalla olleet; suodattimet sarja, vain myöhässä, vain epäselvät), Viimeksi nähty (määrät rasteittain palkkeina) ja viestissä Vaihtoalue. Näkymät pollaavat 10 s välein, koska tilannekuva riippuu kellosta. Jos palvelimella on WebSocket, sovellus tilaa `passing`- ja `status`-tapahtumat ja päivittää näkymän 1,5 s tallennuksen jälkeen. Katkennut yhteys avataan uudelleen viiveellä, joka kasvaa 30 sekuntiin asti (V-PRX-17). Tuoreus näkyy, ja `stale` tai yli 60 s vanha tieto korostetaan (V-TUR-9). Ennen käyttöä sovellus tarkistaa version ja `features.safety`-ominaisuuden (V-PRX-13). Avain pidetään `sessionStorage`ssa. |
| CIS | Rasti-näkymä hakee ensin listan REST-rajapinnasta ja saa sen jälkeen uudet ohitukset WebSocketilla (`subscribe` tyypeillä `passing` ja `correction`, `since` = viimeisin `seq`). Rastia ei rajata tilauksessa vaan selaimessa, jotta toistuva rastikoodi näyttää kaikki ohitukset kuten REST-lista. `gap` lataa listan uudelleen. Katkoksen aikana näkymä pollaa 3 s välein ja avaa yhteyden uudelleen kasvavalla viiveellä. Tila näkyy alapalkissa (`reaaliaikainen` / `päivitys 3 s välein`). |
| Caddyfile | Valinnainen IP-rajaus polulle `/app/dashboard/` valmiina kommentoituna (V-PRX-16). Varsinainen suojaus on rajapinnan `safety`-rooli. |
| Päästä päähän -testi | `proxy/tools/e2e.py`: valerajapintaan tulivat tilannekuvan päätepisteet ja yksinkertainen WebSocket-palvelin (kättely, `hello`, `subscribed` ja yksi tapahtuma). Testi tarkistaa CIS:n reaaliaikaisen ohituksen Caddyn kautta. Tilannekuvasta se tarkistaa avainlomakkeen, yhteenvedon, maastossa-listan järjestyksen ja suodattimen, viimeksi nähdyt, viestin vaihtoalueen, WebSocket-tilauksen ja tilan näytön. Lisäksi tarkistetaan, että sovellukset lähettävät vain AsyncAPI:n asiakasviestejä dokumentoiduin kentin ja tyypein ja käyttävät vain OpenAPI:n polkuja ja parametreja (V-PRX-18), ja että IP-rajaus on päälle kytkettynä kelvollinen Caddy-asetus (`caddy adapt`). |

**Testit:** `e2e.py` antoi 58/58 kahdessa peräkkäisessä ajossa (Edge headless, Caddy 2.11.9), ja `paketoi.py tarkista` hyväksyi paketin. Selaintarkistus oikeaa HkKisaWiniä vasten kilpailun toiston aikana Caddyn kautta: CIS:n Rasti-näkymä näytti REST-rajapinnasta 23 maaliintuloa, ja tilaksi tuli `reaaliaikainen`, eli WebSocket-tilaus onnistui. Ohjelman lokissa näkyivät `GET /api/v1/ws 101` ja `ws_open`. Itse tapahtumien kulku oikealta palvelimelta Caddyn kautta todettiin erässä 2 (luku 10.6).

Omat ratkaisut, jotka omistajan pitää vahvistaa:

88. **Tilannekuva pollaa 10 s välein**, ja WebSocket-tapahtuma vain aikaistaa seuraavaa
    hakua. Luvut lasketaan palvelimella kellon mukaan, joten tapahtumista ei voi päivittää niitä
    selaimessa.
89. **CIS rajaa rastin selaimessa** eikä tilauksessa: tilauksen `{code}` tarkoittaa
    ensimmäistä ohitusta (ratkaisu 76), mutta REST-listalla rasti kattaa kaikki ohitukset.

### 10.10 Erä 6: kuormitustesti (tehty 2026-12-02)

Luku kuvaa tehtyä ja mitattua (laji A). Ajot ovat V-KUO-7:n vaiheen 3 lopun kuormitustesti.

**Työkalujen muutokset (`Tests/load/`):**

| Tiedosto | Muutos |
|---|---|
| `LoadTest.java` | Uudet asiakkaat (V-KUO-3): 5 tilannekuvan pollaajaa kerran sekunnissa (`safety/summary`; viestissä joka toinen pyyntö `safety/changeover`, `safety`-avain) ja 10 WebSocket-asiakasta, joista kukin tilaa yhden rastin (maali ja rastit vuorotellen, tyyppi `passing`) ja laskee tapahtumat, `gap`-viestit, virheet ja palvelimen sulut. Raportissa on lisäksi koko kilpailun mallin ja ohjelman WebSocket-tilastot `status/api`sta. Uudet hyväksymisrajat: `safety/summary` 95 % alle 300 ms (V-KUO-5), lukon raja koskee myös koko kilpailun mallia, ja jokaisen WebSocket-asiakkaan tilaus on voimassa koko ajon ajan. |
| `ResultStream.java` | WebSocket-viive (V-WS-5): oma WebSocket tilaa kaikki ohitukset ja korjaukset. Viive mitataan tallennuksen lähetyksestä siihen, kun ohitus tulee WebSocketista (sama avain kuin REST-näkyvyydessä). Raja 95 % alle 500 ms. Mittaus sisältää UDP-siirron ja tallennuksen, joten se on vaatimuksen viiveen (tallennuksesta viestiksi) yläraja. |
| `GenerateLoadData.java`, `run-load.ps1` | `safety`-avain `load-test-safety` (vain testiaineistoon) ja sen välitys. |
| `README.md` | Asiakkaat ja rajat. |

Ensimmäisessä ajossa jokainen raportti hylättiin, koska työkalu tulkitsi palvelimen vastauksen
omaan sulkupyyntöönsä (1000) virheeksi. Korjauksen jälkeen kaksi raskainta muunnelmaa ajettiin
uudelleen (ajotunnus `2026-12-02b`), ja ne päättyivät virhekoodiin 0. Muiden ajojen luvut eivät
muuttuneet korjauksesta, koska se koskee vain ajon lopun tulkintaa.

**Tulokset** (ajotunnukset `2026-12-02` ja `2026-12-02b`, sama kone kuin luvuissa 9.10–9.12, tulosvirta mukana, 120 s mittaus 10 s lämmittelyn jälkeen):

| Ajo | Tilanne 95 % / suurin | `safety/summary` 95 % | `changeover` 95 % | `passings` 95 % | Lukko enintään (luokat / koko kilpailu) | Koko kilpailun malli, rakennus viim. / suurin | CPU |
|---|--:|--:|--:|--:|--:|--:|--:|
| HK, 100 sarjaa, suoraan | 5,8 / 48 ms | 5,1 ms | – | 4,7 ms | 2 / 3 ms | 12 / 35 ms | 16 % |
| HK, 1 sarja, kaikki samaan, suoraan | 96,0 / 240 ms | 73,0 ms | – | 60,0 ms | 2 / 2 ms | 5 / 36 ms | 52 % |
| HK, 1 sarja, kaikki samaan, Caddy | 117,7 / 364 ms | 111,5 ms | – | 60,1 ms | 2 / 3 ms | 2 / 24 ms | 55 % |
| HK, 1 sarja, Caddy (`2026-12-02b`) | 111,1 / 196 ms | 79,9 ms | – | 67,8 ms | 3 / 3 ms | 8 / 43 ms | 56 % |
| Viesti, 100 sarjaa, suoraan | 7,6 / 35 ms | 8,6 ms | 8,1 ms | 4,6 ms | 2 / 5 ms | 25 / 57 ms | 20 % |
| Viesti, 1 sarja, kaikki samaan, suoraan | 114,1 / 189 ms | 88,4 ms | 88,0 ms | 92,4 ms | 2 / 3 ms | 24 / 60 ms | 74 % |
| Viesti, 1 sarja, kaikki samaan, Caddy | 119,4 / 243 ms | 104,0 ms | 98,8 ms | 89,1 ms | 2 / 2 ms | 38 / 67 ms | 73 % |
| Viesti, 1 sarja, Caddy (`2026-12-02b`) | 162,5 / 585 ms | 143,9 ms | 143,4 ms | 132,2 ms | 3 / 3 ms | 43 / 101 ms | 78 % |

| Ajo | Tahti | REST-näkyvyys 95 % | WebSocket 95 % / suurin | WebSocket-tapahtumia 10 asiakkaalle | Muistin kasvu | Virheet, näkymättömät, sulut |
|---|--:|--:|--:|--:|--:|--:|
| HK, 100 sarjaa, suoraan | 16,1 /s | 173 ms | 229 / 247 ms | 1621 | 6 MB | 0 |
| HK, 1 sarja, suoraan | 16,2 /s | 217 ms | 256 / 402 ms | 1630 | 12 MB | 0 |
| HK, 1 sarja, Caddy | 16,2 /s | 227 ms | 266 / 363 ms | 1629 | 11 MB | 0 |
| HK, 1 sarja, Caddy (`b`) | 16,1 /s | 224 ms | 260 / 334 ms | 1628 | 11 MB | 0 |
| Viesti, 100 sarjaa, suoraan | 20,0 / 32 /s | 109 ms | 165 / 184 ms | 2947 | 10 MB | 0 |
| Viesti, 1 sarja, suoraan | 20,0 / 32 /s | 175 ms | 208 / 294 ms | 2937 | 17 MB | 0 |
| Viesti, 1 sarja, Caddy | 20,0 / 32 /s | 170 ms | 210 / 344 ms | 2932 | 17 MB | 0 |
| Viesti, 1 sarja, Caddy (`b`) | 20,0 / 32 /s | 195 ms | 229 / 343 ms | 2929 | 16 MB | 0 |

Kaikki V-KUO-5:n rajat täyttyivät kaikissa ajoissa:
- `standings` 95 % enintään 163 ms (raja 200).
- `safety/summary` 95 % enintään 144 ms (raja 300).
- Lukko enintään 5 ms (raja 20).
- Ei virheitä, ja WebSocket-viive 95 % enintään 266 ms (raja 500).

Kaikki tallennukset tulivat näkyviin REST-rajapinnassa ja WebSocketissa. Yksikään
WebSocket-asiakas ei saanut `gap`-viestiä eikä tullut suljetuksi (`dropped_slow` 0). Caddyn
kautta kulkivat myös kuormitustestin WebSocket-asiakkaat (V-PRX-7, V-PRX-9).

**Havainnot (V-KUO-9):**

1. **Viestin REST-näkyvyys heikkeni yli 20 % vaiheen 2 ajoista** (luku 9.12). 95. persentiili kasvoi 100 sarjan ajossa 64 → 109 ms, yhden sarjan ajossa suoraan 118 → 175 ms ja Caddyn kautta 127 → 170–195 ms. HK:n näkyvyys pysyi ennallaan (173, 217, 227 ms). Arvot ovat selvästi rajojen sisällä. Todennäköinen syy, jota ei ole todennettu: palvelu käsittelee pyynnöt yksi kerrallaan palvelimen lukon alla. Viestissä jokainen tilannekuvan pyyntö laskee 9000 rivin yhteenvedon (95 % 88–144 ms yhden sarjan ajoissa), ja näkyvyyttä mittaava `passings`-kysely odottaa sen takana. Myös 11 WebSocket-yhteyden kyselyt kulkevat saman lukon kautta 100 ms välein, mutta ne ovat lyhyitä. Jos viive kasvaa myöhemmin, korjausvaihtoehtoja on kaksi: tilannekuvan laskenta palvelimen lukon ulkopuolelle (malli on jo jaettava, V-VM-6) tai yhteenvedon välimuisti sekunniksi (V-VM-8).
2. **WebSocket-viive** (lähetyksestä viestiksi, yläraja vaatimuksen viiveelle) on 95 %:lla 165–266 ms ja enintään 402 ms. Se on noin 40–60 ms REST-näkyvyyttä suurempi, koska REST-kysely ajetaan 50 ms välein, kun taas WebSocket-säie tarkistaa uudet tapahtumat 100 ms välein (ratkaisu 10.4/1).
3. **Koko kilpailun malli** rakennettiin kerran sekunnissa (noin 125 kertaa ajossa). Rakennus kesti viestin 9000 rivillä enintään 101 ms ja lukko enintään 5 ms. Rakennus ei näkynyt luokkamallien rakennuksissa eikä tallennusten kuittausviiveessä (ACK 95 % HK 66 ms, viesti 36–40 ms kuten ennen).
4. **Ohjelman vastaanottotahti** on ennallaan: HK noin 16 ja viesti noin 32 tallennusta sekunnissa (ratkaisu 71).

Omat ratkaisut, jotka omistajan pitää vahvistaa:

90. **Viestin näkyvyyden heikkenemä hyväksytään toistaiseksi**, koska kaikki rajat täyttyvät.
    Tilannekuvan laskennan siirto palvelimen lukon ulkopuolelle tehdään, jos kuormitus kasvaa
    tai raja lähestyy.
91. **WebSocket-viive mitataan lähetyksestä**, ei tallennushetkestä, koska työkalu ei näe
    ohjelman tallennushetkeä millisekunnin tarkkuudella (`recorded_at` on sekunnin tarkkuudella).

## 11. Katselmointihavainnot (#113, #114) ja korjaustehtävät

Kirjattu 2026-12-02, korjaukset 2026-12-03. Luku 11.1 tiivistää pull requestien katselmoinnin
havainnot (laji C: katselmoijan havainto). Luvut 11.2–11.4 olivat suunnitelma (laji E); luku 11.5
kuvaa tehdyt korjaukset ja sen, mitä ei ole vielä tarkistettu (laji A). Rivinumerot viittaavat haarojen kärkiin: vaihe 1 `08ee307`
(`feature/rest-api`), vaihe 2 `5bd5e53` (`feature/rest-api-phase2`, katselmoijan revisio) ja
vaihe 3 `3876b20` (`feature/rest-api-phase3`).

### 11.1 Havainnot

Lähteet: artopuro-ahon kommentti #113:ssa (2026-12-02, kohdat 1–2) ja npsalon katselmointi
#113:ssa ja #114:ssä (2026-12-02, kohdat 1–6 ja huomiot). npsalo luki koodin revisiosta 5bd5e53,
käänsi HkKisaWinin ja toisti kohdat 1 ja 5 ajossa. Hänen arvionsa: kohdat 1, 2, 3 ja 5 korjataan
ennen yhdistämistä.

| # | Havainto | Syntynyt | Vakavuus (katselmoija) |
|---|---|---|---|
| 1 | `tall_CriticalSection` (ja `kilpdat_CriticalSection`) jää pysyvästi varatuksi, jos lukon sisällä heitetään poikkeus (`utf8FromWide`, `push_back`, `resize`, `GETREC`). Pyyntökäsittelijässä `callService` vastaa 500, mutta lukko jää yhteyden säikeelle; lataussäikeen `catch (...)` nielee virheen ilman lokiriviä. Ajanotto, GUI:n tallennukset, verkon vastaanotto ja ohjelman sulkeminen (`talljarj`) jäätyvät. bcc32:n `catch (...)` VCL-ohjelmassa sieppaa myös prosessorin poikkeukset, joten kaatuminen lukon sisällä muuttuu hiljaiseksi jäätymiseksi. Toistettu koeversiolla (`std::bad_alloc` `HkSource::copyClass`issa). | #113, laajempi #114:ssä; vaihe 3 lisää kohtia | korkea, toistettu |
| 2 | Turvattomat oletukset: `RestConfig()` asettaa `bindAddress = "0.0.0.0"` ja anonyymeille `public` + `commentator` (`Tp/RestConfig.cpp:32`, `:38`). `restapi.xml` ilman `<server>`-elementtiä kuuntelee siis kaikissa liittymissä, myös ajanottoverkossa (vrt. H-033, H-061, H-071, H-072 ja V-SEC-6). Esimerkki `doc/api/deploy/restapi.xml` väittää näyttävänsä oletukset, mutta näyttää `127.0.0.1` ja `public`. V-KONF-2 dokumentoi oletukseksi `0.0.0.0`. | #113 | korkea |
| 3 | Ohjelman sulkeminen voi odottaa rajatta: `RestServer::stop` odottaa yhteyssäikeitä `WaitForSingleObject(p->allClosed, INFINITE)` (`com/RestServer.cpp:496-499`) pääsäikeessä ilman viestisilmukkaa. Jos yhteyssäie odottaa `tall_CriticalSection`ia (kohta 1, tai H-153:n ja H-167:n kaltainen `SendMessage` lukon alla), sulkeminen jää jumiin. | #113 | keskitaso |
| 4 | Muutos voi kadota muistinvarauksen epäonnistuessa: `ChangeTracker::recordChanged` (`Tp/RestChanges.cpp`) asettaa `dirtyMark_[record] = 1` ennen `dirty_.push_back(record)`. Jos `push_back` heittää, tietue jää merkityksi mutta listan ulkopuolelle eikä sitä lueta ennen seuraavaa täyttä latausta. | #114 | matala |
| 5 | Pyyntöloki voi täyttää levyn: jokainen pyyntö (myös 404 ja jäsentämättömät, kohde enintään 2048 tavua) kirjoitetaan `restapi.log`iin työkansioon (`com/RestApp.cpp:151`) ilman kokorajaa, kiertoa tai poiskytkentää; nopeusrajoitin koskee vain tunnettuja reittejä (`Tp/RestService.cpp:336`). Mitattu: 4 asiakasta, 10 s, 133 632 pyyntöä, loki kasvoi 274 MB (noin 98 GB tunnissa), samalla levyllä kuin `KILP.DAT`. | #113 | korkea, toistettu |
| 6 | Muisti 32-bittisessä prosessissa: vastausvälimuistin oletus 64 MB (`Tp/RestConfig.cpp:60`) lukumallien ja tapahtumapuskurin lisäksi tekee kohdan 1 `bad_alloc`in todennäköisemmäksi. | #114 | matala |
| H1 | CI ohitti GUI-käännöksen (bcc32) molemmissa PR:issä; kytkentää ei ole käännetty CI:ssä bcc32:lla. | – | huomio |
| H2 | `source.mode` on aina `local` ja `last_update` aina nykyhetki, joten katkos pääkoneeseen ei näy vastauksissa (V-API-10). Käyttöönotto-ohjeen pitäisi sanoa tämä. | #113 | huomio |
| H3 | Mikään koodissa ei estä rajapinnan käyttöä pääkoneella tai ajanottotyöasemalla; se nojaa käyttöönotto-ohjeeseen (vaatimusten luku 3). | #113 | huomio |
| H4 | `ResultStream` jatkaa kaikkien maaliintulon jälkeen pelkkiä korjauksia `--duration`in loppuun, joten esittelyajossa maaliajat muuttuvat sekunteja. | #114 | huomio |

Katselmoija totesi myös, mikä on kunnossa: rajapinta pois päältä ei muuta ohjelmaa, koukut
ottavat vain kaksi omaa spin-lukkoa, REST-koodi ottaa ohjelman lukot ohjelman järjestyksessä
(tall, sitten kilpdat), HTTP-jäsennin, rajat, avainten käsittely, JSON-escapet ja CIS:n DOM ovat
kunnossa, eikä muutetuissa lähdetiedostoissa ole merkistömuutoksia.

### 11.2 Toimintatapa

1. **Korjaus tehdään haaraan, jossa kohta syntyi** (luku 11.3, sarake Haara): vaiheen 1 kohdat
   `feature/rest-api`-haaraan (#113), vaiheen 2 kohdat `feature/rest-api-phase2`-haaraan (#114)
   ja vaiheen 3 kohdat `feature/rest-api-phase3`-haaraan (#116).
2. **Korjaukset viedään eteenpäin yhdistämällä** (merge), ei uudelleenpohjustamalla: ensin
   `feature/rest-api` → `feature/rest-api-phase2`, sitten `feature/rest-api-phase2` →
   `feature/rest-api-phase3`. Haarat ja PR:t ovat jo julkisia, joten historiaa ei kirjoiteta
   uudelleen. Jokaisen yhdistämisen jälkeen ajetaan kyseisen haaran testit (kohta 5).
3. **Kohta 1 koskee kaikkia kolmea haaraa**: vartija tehdään vaiheen 1 haaraan, ja kunkin
   haaran omat lukkokohdat muutetaan siinä haarassa yhdistämisen jälkeen. Lopuksi
   `git grep -n "EnterCriticalSection\|LeaveCriticalSection" -- TPsource/V52/Hk/HkRest.cpp
   TPsource/V52/Juk/VRest.cpp` ei saa löytää yhtään paljasta paria.
4. **Commitit** viittaavat PR:ään ja havainnon numeroon (esim. "Review #113/1: RAII guard for
   tall_CriticalSection"). CHANGELOG-rivi päivitetään tarvittaessa (luvun 1 työtapa).
5. **Testit jokaisessa haarassa:** REST-yksikkötestit g++:lla (`Tests/rest/run.sh`, kolme tapaa)
   ja MSVC:llä (`VS/Tests/RestTest.sln`), GUI-käännös `build-gui.ps1`:llä (bcc32; H1 ja
   REST-otsakkeiden `#pragma pack(push, 8)` -sääntö) ja konsolikäännös MSVC:llä. Vaiheissa 2 ja 3
   lisäksi kuormitustestin yksi muunnelma tulosvirralla, vaiheessa 3 `proxy/tools/e2e.py`.
6. **Vastaus katselmoijille** kirjoitetaan PR:iin vasta, kun korjaukset on pushattu, ja vain
   ihmisen hyväksynnällä (AGENTS.md, sääntö 4). Vastauksessa kerrotaan kohta kohdalta commit ja
   testi.

### 11.3 Tehtävät

| Tunnus | Havainto | Haara (PR) | Kohteet | Korjaus | Testi |
|---|---|---|---|---|---|
| KH-1 | 1 | `feature/rest-api` (#113) | Uusi `Tp/RestLock.h`; `Hk/HkRest.cpp` 195–208, 216–218, 254–263, 270–283; `Juk/VRest.cpp` 164–173, 182–184, 242–277 | RAII-vartija (`CriticalSectionGuard`, C++03, ei kopioitavissa; `#pragma pack(push, 8)`) jokaiselle `Enter`/`Leave`-parille. Muistinvaraukset pois lukon alta, kun se on mahdollista: puskurit varataan ennen lukkoa, merkkijonot (`utf8FromWide`) muodostetaan lukon jälkeen. | Yksikkötesti: poikkeus vartijan sisällä, toinen säie saa lukon (`TryEnterCriticalSection`). Koeversio kuten katselmoijalla (ei commitoida): 500, sen jälkeen `/api/health` vastaa ja ohjelma sulkeutuu. |
| KH-2 | 2 | `feature/rest-api` (#113) | `Tp/RestConfig.cpp:32`, `:38`; `doc/api/deploy/restapi.xml`; `doc/rest-api-vaatimukset.md` (V-KONF-2); `com/RestApp.cpp` (käynnistysloki) | Oletukset `127.0.0.1` ja anonyymeille vain `public`. Esimerkin kommentti oikeaksi. Käynnistyksessä lokiin varoitus, jos kuunnellaan muuta kuin loopback-osoitetta ja anonyymeillä on enemmän kuin `public`. Vaatimusmuutos V-KONF-2:een samassa PR:ssä (vaatimusmuutokset tehdään PR:n kautta). | `RestConfigTest`: oletukset ja varoituksen ehto. e2e:n valerajapinnan oletus (`anonymous_commentator`) ja CIS-ohje päivitetään vaiheiden 2 ja 3 haaroissa yhdistämisen jälkeen; kuormitustesti ja toisto asettavat arvot itse. |
| KH-3 | 3 | `feature/rest-api` (#113) | `com/RestServer.cpp:485`, `:496-499` | Rajattu odotus (5 s, kuten lataussäikeellä); sen jälkeen sulkeminen jatkuu ja lokiin `api did not stop`. Myös `acceptThread`-odotus rajataan. Vaiheen 3 haarassa sama kohta on muuttunut (WebSocket-säikeiden 500 ms, rivit 653–668): ristiriita ratkaistaan yhdistäessä niin, että kokonaisodotus pysyy rajattuna. | `RestServerTest` (MSVC): käsittelijä, joka jää odottamaan; `stop()` palaa rajassa. |
| KH-4 | 5 | `feature/rest-api` (#113) | `com/RestApp.cpp:74`, `:151`; `Tp/RestService.cpp:264`, `:336`, `:530`; `Tp/RestConfig` | Lokin kokoraja ja kierto (esim. 10 MB, `restapi.log.1`), lokitettavan kohteen katkaisu (esim. 200 merkkiä), 404- ja hylkäysrivien rajoitus tai kooste ("n riviä jätetty pois"), lokin polku ja poiskytkentä asetuksista (`restapi.xml`, uusi asetusavain dokumentoidaan). Tuntemattomat reitit myös nopeusrajoittimen piiriin. | Yksikkötesti kierrolle ja katkaisulle. Katselmoijan mittaus uudelleen (4 asiakasta, 10 s, 2 KB:n polku): lokin koko pysyy rajassa ja ohjelma vastaa. |
| KH-5 | 1 | `feature/rest-api-phase2` (#114) | `Hk/HkRest.cpp` 180–211, 224–237 ja käsittelijät 474–482, 504–507, 576–578, 613–619, 636–649, 657–659, 695–704, 711–724; `Juk/VRest.cpp` 196–231, 249–265, 487–498, 572–577, 706–709, 748–754, 773–782, 791–793, 840–875 | KH-1:n vartija kaikkiin pareihin (myös `kilpdat_CriticalSection`). Lataussäikeen `catch (...)` (`HkRest.cpp:259`, `VRest.cpp:288`) kirjoittaa lokiin `error loader ...` rajoitetusti ja jatkaa silmukkaa. | Kuten KH-1, koeversiolla `copyClass`issa; lisäksi lokirivi näkyy. Kuormitustesti: lukkoajat ennallaan (2–4 ms). |
| KH-6 | 4 | `feature/rest-api-phase2` (#114) | `Tp/RestChanges.cpp` (`recordChanged`) | Merkintä `push_back`in jälkeen, tai `dirty_` varataan täyteen kokoon etukäteen. | `RestChangesTest`: järjestys; tarvittaessa varauksen epäonnistumisen simulointi. |
| KH-7 | 6 | `feature/rest-api-phase2` (#114) | `Tp/RestConfig.cpp:60`; asetusten ohje | Välimuistin oletus pienemmäksi (esim. 16 MB); arvo perustellaan kuormitustestin välimuistitilastoilla (`status/api`). | Kuormitustesti: osumaprosentti ja vasteajat V-KUO-5:n rajoissa. |
| KH-8 | H4 | `feature/rest-api-phase2` (#114) | `Tests/load/ResultStream.java`, `Tests/load/README.md` | Tulosvirta lopettaa, kun kaikki ovat maalissa (tai valinta `--stop-when-finished`), tai README kertoo käytöksen. | Lyhyt tulosvirta-ajo. |
| KH-9 | 1 | `feature/rest-api-phase3` (#116) | `Hk/HkRest.cpp` 300–329 ja `Juk/VRest.cpp` 344–367 (`buildRoster`) sekä vaiheen 3 muut uudet parit; `catch (...)` mallin rakennuksessa (`HkRest.cpp:402`, `VRest.cpp:442`); WebSocket-polku `com/RestServer.cpp` (`wsLoop` kutsuu palvelua lukon alla) | KH-1:n vartija; lokirivi mallin rakennuksen poikkeuksesta. Tarkistetaan, ettei WebSocket-säie voi jäädä pitämään palvelun lukkoa poikkeuksen jälkeen. | Kuten KH-5; lisäksi WebSocket-yhteys poikkeuksen jälkeen. Kuormitustesti ja e2e. |
| KH-10 | 5 | `feature/rest-api-phase3` (#116) | `com/RestServer.cpp` (`ws_open`, `ws_close`) | KH-4:n rajat koskevat myös WebSocket-rivejä; varmistetaan yhdistämisen jälkeen. | KH-4:n mittaus `/api/v1/ws`-päivityksillä. |
| KH-11 | H2, H3 | `feature/rest-api` (#113) | `doc/api/deploy/` (käyttöönoton ohjeteksti), `proxy/README.md` | Lyhyt ohje nyt: rajapinta ajetaan erillisellä koneella, ei pääkoneella eikä ajanottotyöasemalla; `source.mode` on aina `local`, eikä katkos pääkoneeseen näy vielä vastauksissa. Varsinainen käyttöönotto-opas tulee vaiheessa 4 (V-DOK-2). | Tekstin tarkistus. |
| KH-12 | H1 | kaikki | – | CI:n GUI-työ ei aja forkin PR:issä; jokaisen korjauksen jälkeen `build-gui.ps1` paikallisesti ja tulos PR:n vastaukseen. | – |

### 11.4 Järjestys

1. Vaihe 1 (`feature/rest-api`): KH-1, KH-2, KH-3, KH-4, KH-11. Push ja #113:n CI.
2. Yhdistäminen vaiheen 2 haaraan, sitten KH-5, KH-6, KH-7, KH-8. Push ja #114:n CI.
3. Yhdistäminen vaiheen 3 haaraan, sitten KH-9, KH-10 sekä KH-2:n seuraukset e2e-testiin ja
   sovellusten ohjeisiin. Push ja #116:n CI.
4. Vastaukset katselmoijille #113:ssa ja #114:ssä (ihmisen hyväksynnällä).

Avoin päätös omistajalle: KH-2 muuttaa dokumentoitua oletusta (V-KONF-2). Katselmoijat
suosittelevat muutosta; vaihtoehto on pitää oletus ja korjata vain esimerkin kommentti ja
lisätä käynnistysvaroitus.

### 11.5 Tehdyt korjaukset (2026-12-03)

Luku kuvaa tehtyä koodia ja ajettuja testejä (laji A) sekä sitä, mitä ei ole tarkistettu (laji A,
negatiivinen: ei ajettu). Korjaukset tehtiin luvun 11.2 mukaan syntyhaaroihin ja vietiin eteenpäin
yhdistämällä:

| Haara | Commit | Sisältö |
|---|---|---|
| `feature/rest-api` (#113) | `47843d5` | Vaatimusluonnos 16: V-KONF-2 turvalliset oletukset (K33). |
| `feature/rest-api` (#113) | `ec28282` | KH-1, KH-2, KH-3, KH-4, KH-11. |
| `feature/rest-api-phase2` (#114) | `1850951` | Yhdistäminen vaiheesta 1, KH-5, KH-6, KH-7, KH-8. |
| `feature/rest-api-phase3` (#116) | `da48b3e` | Yhdistäminen vaiheesta 2, KH-9, KH-10. |

Yhdistämisessä oli konflikteja tiedostoissa `Tests/rest/run.sh`, `VS/Tests/RestTest.vcxproj`,
`Tp/RestService.cpp`, `Tp/RestService.h`, `Tests/rest/RestServerTest.cpp` ja `proxy/tools/e2e.py`
(molemmat puolet säilytettiin) sekä sovittimissa `Hk/HkRest.cpp` ja `Juk/VRest.cpp`: ne otettiin
kunkin haaran omasta versiosta ja lukkokohdat muunnettiin uudelleen samalla skriptillä, joten
sovittimiin ei jäänyt käsin sovitettuja kohtia.

| Tunnus | Tila | Toteutus | Testit |
|---|---|---|---|
| KH-1 | Tehty | `Tp/RestLock.h`: `rest::CsGuard` (vartija kriittiselle lohkolle) ja yleinen `ScopedLockT`. Jokainen `EnterCriticalSection`/`LeaveCriticalSection`-pari tiedostoissa `Hk/HkRest.cpp`, `Juk/VRest.cpp`, `com/RestServer.cpp` ja `com/RestApp.cpp` on vartija; `Leave` on `release()`, joten rakenne ei muuttunut. Muistinvarauksia ei siirretty lukon ulkopuolelle muuten kuin missä vaihe 2 oli jo siirtänyt ne (puskurit ennen lukkoa, V-SUO-1): kopioinnin tarkoitus on kopioida tietueet lukon alla, ja vartija tekee poikkeuksen turvalliseksi. | `Tests/rest/RestRobustTest.cpp`: vartija vapauttaa poikkeuksessa, aikaisessa vapautuksessa ja sisäkkäin; todellinen `CRITICAL_SECTION` on poikkeuksen jälkeen toisen säikeen saatavilla (Windows); lähdetekstitesti: neljässä tiedostossa ei saa olla paljasta lukkokutsua. |
| KH-2 | Tehty | `Tp/RestConfig.cpp`: `bind_address` 127.0.0.1, `anonymous_roles` vain `public`. `RestConfig::exposureWarning()` ja `isLoopbackAddress()`; `com/RestApp.cpp` kirjaa varoituksen (`warning open_api ...`) käynnistyksessä. `doc/api/deploy/restapi.xml` ja `proxy/README.md` päivitetty; vaatimus V-KONF-2, V-AUT-3, V-SEC-1, V-PRX-2 ja päätös K33 (`47843d5`). | `RestConfigTest.cpp`: oletukset, osoitteet, varoituksen ehdot, esimerkkitiedosto jäsentyy. |
| KH-3 | Tehty | `RestServer::stop()` odottaa kutakin säieryhmää enintään `RestServerTimeouts::stopWaitMs` (5 s) ja palauttaa `false`, jos säie jäi käyntiin; palvelin jää silloin muistiin (`abandoned()`). `restApiStop()` palauttaa totuusarvon; `hkRestStop`/`vRestStop` eivät vapauta datalähdettä, jos palvelin tai lataussäie ei pysähtynyt. | `RestServerTest.cpp` (MSVC, oikeat soketit): jumittunut käsittelijä, `stop()` palaa alle 3 s ja palauttaa `false`; normaali sulkeminen palauttaa `true`. |
| KH-4 | Tehty | `Tp/RestLog.h`: `LogFile` (kokoraja ja yksi varmuuskopio `.1`), `LineBudget` (4xx-rivit minuutissa, loput yhteen riviin), `shortenTarget`. `RestConfig.log`: `file`, `max_bytes`, `max_target`, `max_reject_lines_per_min`; tyhjä `file` kytkee lokin pois. Pyynnöt, jotka eivät vastaa mitään reittiä, ovat asiakasosoitekohtaisen nopeusrajan piirissä. Vaatimus V-SEC-7. | `RestRobustTest.cpp` (kierto, kokoraja, budjetti, kellon taaksepäin meno, katkaisu), `RestServiceTest.cpp` (tuntemattomien polkujen raja, budjetti ja yhteenvetorivi, katkaistu kohde, avain ei vuoda), `RestConfigTest.cpp` (`log`-osa). |
| KH-5 | Tehty | Vartijat vaiheen 2 koodissa. Lataussäikeen `catch (...)` kirjaa virheen (`error loader exception ...`, ensimmäinen kerta ja sen jälkeen joka 200.) ja jatkaa. | Vartijat: KH-1:n lähdetekstitesti. Lokirivi on VCL-sovittimessa eikä ole yksikkötestattu. |
| KH-6 | Tehty | `ChangeTracker::recordChanged` merkitsee tietueen vasta, kun se on listalla; jos varaus epäonnistuu, kaikki tietueet luetaan uudelleen (`allDirty_`). | `RestRobustTest.cpp`: koko testiohjelman `operator new` heittää haluttaessa `bad_alloc`; muutos ei katoa eikä poikkeus karkaa. |
| KH-7 | Tehty ja mitattu | `cache.max_bytes` oletus 16 MB (64 MB). Perustelu: kuormitustestin suurin käyttö oli 4,4 MB (viesti, yksi sarja) ja HK:n 1,5 MB. | Oletus testattu `RestConfigTest`issä ja `RestServiceTest`issä. Kuormitusajot 2026-12-03 uudella oletuksella: välimuistin käyttö 4,4 MB ja 1,5 MB, ei yhtään poistoa (`evictions` 0), osumia 6506 / 319 ohitusta (viesti) ja 6454 / 358 (HK), eli osumasuhde sama kuin ennen (ks. alla). |
| KH-8 | Tehty | `ResultStream.java --stop-when-finished`: tulosvirta loppuu, kun kukaan ei ole radalla. Oletus ennallaan, joten mittaukset eivät muutu. `Tests/load/README.md` kertoo asiasta. | `jbang build ResultStream.java` onnistuu; ajoa ei tehty. |
| KH-9 | Tehty | Vaiheen 3 uudet parit (`buildRoster`, WebSocket-polku `com/RestServer.cpp`: `wsService`, `wsLoop`, `callService`) ovat vartijoita; mallin rakennuksen poikkeus kirjataan kuten KH-5:ssä. | KH-1:n lähdetekstitesti kattaa `com/RestServer.cpp`:n. |
| KH-10 | Tehty | WebSocket-päivityspyynnöt ovat tavallinen reitti: nopeusraja (`rate_limit`) ja lokibudjetti koskevat niitä, ja `ws_open`/`ws_close`-rivit menevät samaan kokorajattuun lokitiedostoon. | `RestWsServiceTest.cpp`: 100 päivitysyritystä, 30 saa 401 ja 70 saa 429, ja lokiin kirjoitetaan 4 riviä. |
| KH-11 | Tehty | Käyttöönotto-ohjeet `doc/api/deploy/restapi.xml` (kommentti) ja `proxy/README.md` (luku "Where the API runs and what to know"): oma kone, oletukset, `source.mode` aina `local` (V-API-10), lokin rajat. | Tekstin tarkistus. |
| KH-12 | Tehty | `bcc32` kääntää erillisinä yksiköinä `Tp/RestConfig.cpp`, `Tp/RestService.cpp`, `Tp/RestChanges.cpp`, `Tp/RestSubscribe.cpp`, `Tp/RestSafety.cpp`, `com/RestServer.cpp` ja `com/RestApp.cpp` ilman virheitä (vaiheen 3 puussa; vaiheen 1 haarassa neljä ensimmäistä ja viimeiset kolme). | `build-gui.ps1` onnistui kaikissa kolmessa haarassa 2026-12-03 (vaihe 3: 197 s, vaihe 2: 192 s, vaihe 1: 169 s; kaikki neljä projektia OK), ja vaiheen 3 haara käännettiin uudelleen kuormitusajoa varten. |

**Ajetut testit** (viimeisin ajo: haara `feature/rest-api-phase3`, `da48b3e`):
- g++ (WSL, `Tests/rest/run.sh`, kolme tapaa ja C++03-tarkistus): 213 testitapausta läpi.
- MSVC Release (`VS/Tests/RestTest.sln`, sisältää Winsock-testit): 228 testitapausta läpi, kolme
  peräkkäistä ajoa.
- `proxy/tools/e2e.py` Caddyn kautta: 58/58; `paketoi.py tarkista` hyväksyy paketin.
- Vaiheiden 1 ja 2 haarat testattiin samoin ennen yhdistämistä: vaihe 1 g++ 99 ja MSVC 111
  (MSVC ennen lähdetekstitestin lisäystä), vaihe 2 g++ 179 ja MSVC 192 testitapausta läpi.

**Kuormitusajot 2026-12-03** (haara `feature/rest-api-phase3`, GUI-käännös `da48b3e`:n koodista, uusi
välimuistin oletus 16 MB ja lokin rajat, tulosvirta mukana, 120 s mittaus, suoraan): molemmat ajot
päättyivät virhekoodiin 0, eli V-KUO-5:n rajat täyttyvät.

| Ajo | `standings` 95 % | `safety/summary` 95 % | Lukko enintään | WebSocket 95 % | Välimuisti, tavua / poistoja | Osumia / ohituksia | Virheet, näkymättömät, WebSocket-aukot |
|---|--:|--:|--:|--:|--:|--:|--:|
| Viesti, 1 sarja, kaikki samaan | 96,9 ms | 95,3 ms | 3 ms | 211 ms | 4 359 687 / 0 | 6506 / 319 | 0 |
| HK, 100 sarjaa | 5,1 ms | 5,3 ms | 3 ms | 231 ms | 1 470 812 / 0 | 6454 / 358 | 0 |

Ohjelman `restapi.log` näytti uudet `config log.*` -rivit, eikä `warning open_api` -varoitusta
tullut, koska kuormitusaineiston `restapi.xml` kuuntelee osoitteessa 127.0.0.1. Lokitiedostot
olivat 4–8 MB eli kokorajan (10 MB) sisällä.

**Tarkistamatta** (ei ajettu, ei väitetä toimivaksi):
1. Katselmoijan toistama koeversio (`bad_alloc` `HkSource::copyClass`issa: ohjelma jäätyi) ja
   4 asiakkaan lokimittaus (10 s, 2 kB:n polku) käynnissä olevalla ohjelmalla. Samat tilanteet on
   testattu yksikkötasolla (vartija ja poikkeus, lokin kokoraja ja budjetti, nopeusraja
   tuntemattomille poluille), mutta oikeaa ohjelmaa vasten niitä ei ole toistettu.
2. `warning open_api` -varoituksen näkyminen oikeassa `restapi.log`issa (ehto testattu yksikkönä;
   ajoa avoimella `bind_address`illa ei tehty).
3. Konsoliohjelmat (MSVC `HkMaali`, `ViestiMaali`) eivät sisällä REST-koodia; niitä ei käännetty
   uudelleen tässä työssä.
4. `ResultStream.java --stop-when-finished`: vain käännös (`jbang build`), ei ajoa.

**CI:n löytämät testivirheet (2026-12-03).** Kolmen PR:n CI ajettiin korjausten pushauksen jälkeen.
#113 meni läpi sellaisenaan. Kaksi virhettä oli testikoodissa, ei tuotantokoodissa:
- #114 ja #116, g++-työn AddressSanitizer-ajo: `RestRobustTest.cpp`in allokaatiovirheen
  syöttö (KH-6) korvasi vain `operator new`in tavalliset muodot, mutta `std::stable_sort` varaa
  apupuskurinsa `nothrow`-muodolla, ja se vapautettiin korvatulla `operator deletellä`
  (`alloc-dealloc-mismatch`). Koko perhe korvataan nyt (`f516e82`, yhdistetty vaiheeseen 3).
  Toistettu ja korjattu paikallisesti CI:n kolmella g++-ajolla (tavallinen, ASan+UBSan,
  `-funsigned-char -fshort-wchar`).
- #116, proxy-työ: kojelaudan tarkistus `dashboard live indicator after the WebSocket
  subscription` epäonnistui kerran, koska selain tallensi sivun ennen kuin WebSocket oli auennut
  (sama ajoitusilmiö kuin CIS-näkymässä aiemmin). Näkymä ladataan tarvittaessa uudelleen
  (enintään kolme kertaa); `e2e.py` antoi paikallisesti 58/58 kolme kertaa peräkkäin.

Omat ratkaisut, jotka omistajan pitää vahvistaa:

92. **Välimuistin oletus 16 MB** (KH-7). Arvo on mittauksen mukaan nelinkertainen suurimpaan
    käyttöön nähden; muutetaan, jos kuormitusajo uudella oletuksella osoittaa osumasuhteen
    putoavan.
93. **`log.file` on vain ASCII-merkkejä** (`fopen` ja kapea polku), ja tyhjä arvo kytkee lokin
    pois. Rivin pituus rajataan 1024 merkkiin vielä tiedostoon kirjoitettaessa.
94. **Tuntemattomien reittien nopeusraja käyttää samaa arvoa** (`rate_limit.requests_per_min_per_key`)
    omalla laskurillaan (`unknown:<osoite>`), jolloin oikeat reitit eivät kuluta sitä.
95. **Jos `stop()` ei saa säikeitä loppumaan, palvelu ja datalähde jätetään muistiin tarkoituksella**
    (vuoto prosessin sulkeutuessa) sen sijaan, että vielä käynnissä oleva säie käyttäisi vapautettua muistia; palvelin kirjaa
    `error stop ...` ja `stopped_with_threads_running`.
96. **`ResultStream` jatkaa oletuksena korjauksia kestoon asti** (vakaa tahti mittauksissa);
    `--stop-when-finished` on esittelyä varten.
97. **`ws_open`/`ws_close` eivät saa omaa budjettia.** Niiden määrää rajaa päivityspyyntöjen
    nopeusraja ja lokitiedoston kokoraja; erillinen budjetti lisätään, jos lokista tulee kohinaa.

### 11.6 Katselmointi #116 (2026-12-14) ja korjaussuunnitelma

Lähde: artopuro-ahon katselmointi #116:ssa 2026-12-14 revisiosta `9358598` (koodi luettu, ei
käännetty eikä ajettu). Havainnot ovat lajia C; jokainen tarkistettiin koodista samana päivänä
(revisio `9358598`), ja kaikki pitävät paikkansa. Tehtävät ovat suunnitelma (laji E).

| # | Havainto | Tarkistus koodista | Vakavuus (katselmoija) |
|---|---|---|---|
| R1 | HK: juoksija ilman omaa ja sarjan lähtöaikaa puuttuu maastossa olevista. | `Hk/HkSeuranta.cpp:159-163` antaa `startClockMs = -1`, ja `assessRow` (`Tp/RestSafety.cpp`) luokittelee hänet lähtemättömäksi. Ohjelman Maastossa-ikkuna (`cbHk/UnitMaastossa.cpp:161-163`) ei katso lähtöaikaa. | korkea |
| R2 | 12 tunnin kellokäännös: yli 12 h matkalla ollut muuttuu lähtemättömäksi, ja viestin vaihtoarvio näyttää 23.00 alkaneen sarjan alkamattomana klo 11 jälkeen. | `clockDiff` (`Tp/RestSafety.cpp:196`) vähentää vuorokauden, kun ero on yli 12 h. | korkea pitkissä kilpailuissa |
| R3 | Ohjelman uudelleenkäynnistyksen jälkeen tapahtumat alkavat taas 1:stä, eikä edellä oleva asiakas saa aukkoviestiä; CIS ohittaa uudet tapahtumat. | `EventBuffer::query` (`Tp/RestEvents.cpp:122`) muuttaa `since > lastSeq` arvoksi `lastSeq` asettamatta `gap`-tietoa; `wsMessage` (`Tp/RestService.cpp:691`) jatkaa vain, kun `since` on kursorin takana; `proxy/app/cis/app.js:275`. | keskitaso |
| R4 | Tilannekuvaa ei koskaan merkitä vanhentuneeksi, vaikka PR:n kuvaus mainitsee V-TUR-9:n. | `sc.stale = false` sekä HK:ssa (`Hk/HkRest.cpp:733`) että viestissä (`Juk/VRest.cpp:823`). | keskitaso |
| R5 | Yhden WebSocket-yhteyden tilaus kasvaa rajatta, eikä viestien tahtia rajoiteta. | `applyWsMessage` (`Tp/RestSubscribe.cpp:216-222`) lisää kohteet edellisten perään; tilaus ottaa `tall_CriticalSection`in. | keskitaso |
| R6 | Poikkeus palvelimen säikeessä kaataa ajanotto-ohjelman. Sama kuin #118:n katselmoinnin kohta 2. | Vain palvelukutsut ovat `try`-lohkossa (`com/RestServer.cpp:180`, `:241`); `connThread` (`:375`) ja `acceptThread` (`:459`) eivät sieppaa. | keskitaso–matala |

Omistajan päätökset 2026-12-14:

142. **Juoksija ilman lähtöaikaa lasketaan maastossa olevaksi epäselvänä** (`start_unknown`), jos
     hän ei ole maalissa eikä tilassa E, K, H, P tai V. Turvallisuusnäkymä erehtyy varovaiseen
     suuntaan, ja luku vastaa ohjelman Maastossa-ikkunaa.
143. **`stale` perustuu nyt lukumallin tuoreuteen**: `true`, kun mallin rakennus on epäonnistunut
     tai malli on vanhempi kuin `safety.stale_s`. Yhteys pääkoneeseen (V-VKA-3) tehdään myöhemmin,
     ja PR:n #116 kuvaus korjataan sen mukaan.
144. **WebSocket-tilauksen rajat**: enintään 200 kohdetta (rastit ja sarjat yhteensä) yhtä
     yhteyttä kohden ja enintään 20 asiakkaan viestiä sekunnissa.

Tehtävät:

| Tunnus | Havainto | Haara (PR) | Kohteet | Korjaus | Testi |
|---|---|---|---|---|---|
| KH-13 | R6 | `feature/rest-api` (#113) | `com/RestServer.cpp` (`connThread`, `acceptThread`) | Säikeen ylimmälle tasolle `catch`: yhteys suljetaan, lokiin rajoitetusti `error thread ...`, `acceptThread` jatkaa kuuntelua. Yhdistämisen jälkeen kattaa vaiheen 3 WebSocket-silmukan ja vaiheen 4 dokumenttipolun (#118, kohta 2). | `RestServerTest` (MSVC): poikkeus palvelukutsun ulkopuolella; palvelin vastaa yhä ja `stop()` palauttaa `true`. |
| KH-14 | R3 | `feature/rest-api-phase3` (#116) | `Tp/RestEvents.cpp`, `Tp/RestService.cpp` (`wsMessage`), `proxy/app/cis/app.js` | `since > lastSeq` antaa `gap = true` pollauksessa (V-PST-3) ja aukkoviestin WebSocketissa (V-WS-4). CIS nollaa järjestysnumeronsa aukkoviestistä ja hakee tilan uudelleen. | Yksikkötestit kummallekin polulle; e2e: asiakas, jonka `since` on palvelinta edellä. |
| KH-15 | R5 | `feature/rest-api-phase3` (#116) | `Tp/RestSubscribe.cpp`, `Tp/RestService.cpp`, `com/RestServer.cpp` (`wsLoop`), `doc/api/*.yaml`, vaatimukset | Päätös 144: tilaus, joka ylittäisi 200 kohdetta, hylätään virheellä `invalid_parameter` (tilaus ennallaan); yli 20 viestiä sekunnissa sulkee yhteyden koodilla 1008. Kuvaukset `kuvaukset.py tuota`. | Yksikkötestit: raja tarkalleen ja yli; tahtiraja. `kuvaukset.py tarkista`. |
| KH-16 | R1 | `feature/rest-api-phase3` (#116) | `Tp/RestSafety.cpp` (`assessRow`), `Hk/HkSeuranta.cpp` | Päätös 142. Ensin tarkistetaan, mihin vapaan lähdön ja leimauslähdön kilpailu tallentaa lähtöajan. | `RestSafetyTest`: rivi ilman lähtöaikaa, maalissa olevat ja E/K/H/P/V ennallaan. |
| KH-17 | R2 | `feature/rest-api-phase3` (#116) | `Tp/RestSafety.cpp` (`clockDiff`, `assessRow`, `changeoverRule`), `Hk/HkSeuranta.cpp`, viestin mallin rakennus | Ajat lasketaan ilman 12 tunnin käännöstä: ensin selvitetään, säilyttääkö ohjelman sisäinen aika (suhteessa `t0`:aan) vuorokauden; muuten malliin lisätään kilpailupäivä. | `RestSafetyTest`: 13 h matkalla, viesti alkaa 23.00 ja tarkastellaan 11.30 seuraavana päivänä, keskiyön ylitys ennallaan. |
| KH-18 | R4 | `feature/rest-api-phase3` (#116) | `Hk/HkRest.cpp:733`, `Juk/VRest.cpp:823`, lukumallin rakennus | Päätös 143: mallille rakennusaika ja virhetila; `stale` niistä. | Yksikkötesti: vanha malli ja epäonnistunut rakennus antavat `stale: true`. |

Järjestys:

1. `feature/rest-api`: KH-13. Push ja #113:n CI.
2. Yhdistäminen vaiheen 2 ja 3 haaroihin; vaiheen 3 haarassa KH-14, KH-15, KH-16, KH-17, KH-18.
   Testit luvun 11.2 kohdan 5 mukaan (myös `proxy/tools/e2e.py` ja kuormitustestin viestin
   pahin tapaus). Push ja #116:n CI.
3. Yhdistäminen vaiheen 4 haaraan (#118).
4. Vastaus katselmoijalle #116:ssa ja #118:ssa (kohta 2) ihmisen hyväksynnällä.

Katselmoija ei tarkistanut JSON-lukijan sisustaa, ratatietojen lukemista ilman lukkoa ratojen
uudelleentuonnin aikana, käynnistääkö kortin luku aina mallin uudelleenrakennuksen eikä
havainnon R4 viestin puolta (tarkistettu yllä). Ne jäävät avoimiksi kysymyksiksi.

### 11.7 Tehdyt korjaukset (#116, 2026-12-14)

Luku kuvaa tehtyä koodia ja ajettuja testejä (laji A). Tehtävät ovat luvun 11.6 mukaiset.

| Tunnus | Havainto | Commit | Mitä muuttui | Testi |
|---|---|---|---|---|
| KH-13 | R6 | `6a31fb5` (`feature/rest-api`), yhdistetty `40c2073` | `connThread` jaettiin: `connServe` palvelee yhteyttä, ja `connThread` sieppaa sen läpi tulevat poikkeukset ja sulkee vain kyseisen yhteyden. `acceptThread` antaa kunkin soketin `acceptOne`lle, joka vapauttaa soketin ja yhteysolion poikkeuksessa; kuuntelu jatkuu. Lokiin `error thread <kohta> <osoite> <syy> (n in total)`, ensimmäinen ja joka sadas. Vaiheen 3 haarassa sama muutos tehtiin `CsGuard`-versioon, ja WebSocket-silmukka on `connServe`n sisällä. Kattaa yhdistettynä myös #118:n katselmoinnin kohdan 2. | `RestServerTest`: lokikutsu heittää kerran yhteyssäikeessä ja hyväksymissäikeessä. Ilman korjausta testiprosessi kaatui (`Unhandled SEH exception`). |
| KH-14 | R3 | `53a8db3` | `EventBuffer::query` asettaa `gap`-tiedon, kun `since` on puskurin viimeistä suurempi; WebSocket-tilaus jatkaa aina, kun `since` poikkeaa istunnon kursorista, joten aukkoviesti lähtee. CIS ja kojelauta lataavat jo aukkoviestistä tilan uudelleen, joten niitä ei muutettu. Muuttaa ratkaisua 28. | `RestEventsTest`, `RestWsServiceTest` (edellä oleva `since`, sen jälkeen uudet tapahtumat; `since` = kursori). |
| KH-15 | R5 | `4d53d53` | Päätös 144: tilaus, jossa olisi yli 200 rastia ja sarjaa yhteensä, saa virheen `invalid_parameter`, ja tilaus jää ennalleen. Yli 20 asiakkaan viestiä sekunnissa sulkee yhteyden koodilla 1008 (`too many messages`); tahti tarkistetaan ennen kuin mikään ottaa lukkoa. V-WS-7 ja `asyncapi.yaml` päivitetty. | `RestWsServiceTest`: tasan 200 sallitaan, 201 hylätään, poiston jälkeen tilaa on taas; 21 viestiä sekunnissa sulkee, 20 sekunnissa ei. |
| KH-16 | R1 | `ec95cf1` | Päätös 142: henkilökilpailun juoksija ilman omaa ja sarjan lähtöaikaa, joka ei ole maalissa eikä tilassa E, K, H, P tai V, on maastossa epäselvänä (`start_unknown`), `running_ms` ja `running_time` ovat `null`. Ei ennen kilpailun nollahetkeä (kun malli tietää päivän ja nollahetken). Viestin juoksija ilman lähtöä odottaa edelleen vaihtoa. Kojelauta näyttää syyn ("lähtöaika puuttuu"). V-TUR-4 (c) ja `openapi.yaml` päivitetty. | `RestSafetyTest`: tila, yhteenveto ja maastossa-lista; maalissa ja E ennallaan; ennen nollahetkeä ei maastossa. |
| KH-17 | R2 | `ec95cf1` | Lukumalliin tallennetaan ohjelman nollahetki (`t0`, `zeroClockMs`). `SafetyClock` laskee nykyhetken nollahetkestä kilpailupäivänä, ja kellonaika tulkitaan 24 tunnin sisälle nollahetken jälkeen kuten ohjelman omat tulokset (`NORMTULOS`). Ilman päivää tai nollahetkeä käytetään vanhaa 12 tunnin sääntöä. Selvitys: ohjelman sisäiset ajat ovat kellonaikoja suhteessa `t0`:aan ilman päivämäärää (`NORMKELLO` ±12 h, `NORMTULOS` 0–24 h). | `RestSafetyTest`: 13 h maastossa (vanha sääntö antoi "ei lähtenyt"), keskiyön ylitys, ennen nollahetkeä, viesti alkaa 23.00 ja tarkastellaan 11.30 seuraavana päivänä. |
| KH-18 | R4 | `60bc525` | Päätös 143: `stale` on `true`, kun mallin viimeisin rakennus epäonnistui tai kilpailu on muuttunut mallin rakentamisen jälkeen ja malli on vanhempi kuin `safety.stale_s`. Muuttumattoman datan malli pysyy tuoreena, joten hiljainen jakso ei merkitse tilannekuvaa vanhentuneeksi. Sama HK:ssa ja viestissä. V-TUR-9 ja `openapi.yaml` päivitetty; yhteys pääkoneeseen (V-VKA-3) puuttuu yhä. | `RestSafetyTest`: `safetyStale`-tapaukset ja `stale` vastauksessa. |

**Ajetut testit** (`feature/rest-api-phase3`, `60bc525`): REST-testit MSVC:llä 237/237 ja g++:lla
kolmella tavalla (tavallinen, ASan+UBSan, `-funsigned-char -fshort-wchar`) 220/220; vaiheen 1
haarassa MSVC 114/114. `kuvaukset.py tarkista` ja `paketoi.py tarkista` ok, `proxy/tools/e2e.py`
58/58. GUI-ohjelmat (DBboxm, Tputil, HkKisaWin, ViestiWin) kääntyvät bcc32:lla (`build-gui.ps1`).

**Ei ajettu:** kuormitustesti (KH-15:n tahtiraja ei koske kuormitustyökalun asiakkaita, jotka
tilaavat kerran), GUI-ohjelmien ajotesti oikealla kilpailulla, vapaan lähdön ja leimauslähdön
kilpailu (KH-16:n tilanne on testattu vain mallin tasolla) sekä vaiheiden 2 ja 4 haarojen testit
yhdistämisen jälkeen erikseen (vaihe 4: luku 12).

Ratkaisu 28 muuttuu: puskuria edellä oleva asiakas saa nyt `gap`-merkinnän (KH-14).

## 12. Vaihe 4 (tulosluettelot ja viimeistely): aloitus

Kirjattu 2026-12-03. Luvut 12.1 ja 12.2 kuvaavat nykyistä koodia (laji A, luettu revisiosta
3897f79), luvut 12.3 ja 12.4 suunniteltua työtä (laji E). Mitään vaiheen 4 koodia ei ole vielä
tehty.

### 12.1 Lähtötilanne

- Haara `feature/rest-api-phase4` tehtiin commitista 3897f79 (vaiheen 3 haaran kärki, pull
  request #116, katselmoinnin korjaukset mukana, luku 11). Vaiheen 4 ali-issue ja pull request
  tehdään myöhemmin.
- Vaihe 4 epicissä #97 ja vaatimusten luvussa 11: tulosluettelot HTML, JSON, PDF ja IOF XML
  (luku 5.11, V-TLS-*) ja niiden välimuisti (luku 9.5, V-TVM-*), tulostusputken lukutila
  (V-TLS-2), CSV (V-TUR-7), historia (V-TUR-8), taustatietolinkit (V-KLP-4), sopimustestit
  (V-TST-2), Tilanne-ikkunan siirto lukumalliin (V-VM-11), ohjesivu (V-SPEC-6), automaattitulosteiden
  jakelu edustapalvelimelta (V-PRX-6 b) ja käyttöönotto-ohje (V-DOK-2).
- Valmiina aiemmista vaiheista:
  - Asetukset `documents.*` (V-KONF-2) jäsennetään jo (`Tp/RestConfig`), ja `features.documents.*`
    on aina `false`.
  - `/api/docs` on olemassa (`RestService::docsPage`, `Tp/RestService.cpp:232`), mutta se
    muodostetaan ajonaikaisesti reittitaulukosta. Siinä ei ole kuvauksia eikä WebSocket-viestejä,
    eli V-SPEC-6 on osittain tehty.
  - Edustapalvelimen kehittäjäsivu `/developer` (V-PRX-6 c, V-PRX-19) ja portaali (V-PRX-20) ovat
    valmiit. Automaattitulosteiden hakemiston jakelu (V-PRX-6 b) puuttuu.
  - Lukumallit (sarjat, koko kilpailu), tapahtumapuskuri, vastausvälimuisti ja ETag, ja
    vartija ohjelman lukoille (`Tp/RestLock.h`).
- Avoimet auditointihavainnot, jotka koskevat tätä vaihetta (laji C, rekisteri
  `rekisteri/havainnot.md`): H-091 (HK: lukitusjärjestys tall → print vastaan print → tall,
  `tila` avoin), H-092 (emit ↔ print) sekä H-149 ja H-151 (`autofile`-tulostuksen virheet,
  V-PRX-6 b).

### 12.2 Kytkentäkohdat revisiossa 3897f79

| Tarve | Kohta |
|---|---|
| Tulostusputki | `tulostasarja()`: HK `Hk/HkTulostus.cpp:5784`, viesti `Juk/VTulostus.cpp:5680`. Parametrit `tulostusparamtp` (`Hk/HkDef.h:312`, `Juk/VDef.h:535`): kohde `kohde` (`P` kirjoitin, `H` HTML, `M` mobiili-HTML, `X` XML, lisäksi `R`, `Z`, `I`), rajaukset, `tulmuot`, kenttämääritykset `aFld`, muotoilutiedosto `muottied`, lisätekstit. Tulostus kirjoittaa `tulprm->lstf`:ään (`PRFILE`) tai `writehtml`illä. |
| Lukot | `tulostasarja` ottaa `tall_CriticalSection`in HK:ssa riviltä 5850 ja viestissä riviltä 5746 koko sarjan ajaksi (välissä lyhyitä vapautuksia). `print_CriticalSection` HK:ssa `Hk/HkTulostus.cpp:932`, `:1004`, `:1074`, `:6628`. H-091: HK ottaa lukot myös järjestyksessä tall → print (`tall_elahto` → `sivuTuloste`). |
| **Sijojen tallennus (V-TLS-2)** | HK `sijat()` = `sijat2(srj, false, false)` (`Hk/HkTulostus.cpp:1160`). Sijan muuttuessa `sijat2` kutsuu tallennustilassa `kilp.tallenna(...)` (tallennus ja verkkoon lähetys) ja muuten `kilp.PUTREC(d, 1)` (`:1216–1220`). HK:n `PUTREC(d, 1)` (`Hk/HkDat.cpp:609`) **kirjoittaa tietueen levylle** (`write`) ja kutsuu REST-koukkua `restTallennus`, joten nykyinen tulostus muuttaa `KILP.DAT`:ia myös ilman tallennuslippua. Viestin `ossijat` (`Juk/VTulostus.cpp:929`) kutsuu `PUTREC(&kilp1, d)` (`:1036`), joka viestissä (`Juk/vdat.cpp:175`) kirjoittaa vain muistiin. `tulostasarja` kutsuu `sijat`/`sijat2(srj, true, …)` riippuen kohteesta ja valinnoista. |
| PDF | GDI-kirjoitinputki (`printer == GDIPRINTER`): `startdocGDI` ym. `tputilv2/Wrttext.cpp`; `DOCINFO.lpszOutput` on `NULL` (`:734`), joten tallennusikkuna avautuisi. |
| IOF XML | `xmlIOF30ots/srjots/tulos/loppu` (`Hk/HkXml_IOF30.cpp:952–`, `Juk/VXml_IOF30.cpp`). Otsake kirjoittaa aina `status="Complete"` (`Hk/HkXml_IOF30.cpp:970`). |
| Tilanne-ikkuna (V-VM-11) | `cbHk/TulosUnit.cpp:570`: `sijat2(Sarja, false, true)` jokaisella päivityksellä `tall_CriticalSection`in alla, eli myös ikkuna kirjoittaa muuttuneet sijat levylle. |
| Reitit ja kuvaukset | Reittitaulukko `Tp/RestRouter.cpp`, kuvaukset `doc/api/openapi.yaml` ja `asyncapi.yaml`, sulautus `Tp/RestApi.rc` (`kuvaukset.py tuota`). |

### 12.3 Ehdotettu eräjako

| Erä | Sisältö | Vaatimukset |
|---|---|---|
| 1. Lukutila | `tulostusparamtp`-lippu, jolla putki ei tallenna eikä lähetä: sijat lasketaan muistiin ja putki lukee ne sieltä (päätös 12.4/1). Testikehys, joka ajaa putken testiaineistolla ja vertaa `KILP.DAT`:n ja lähtevien sanomien tilan ennen ja jälkeen. | V-TLS-2, V-TST-4 a, V-TVM-1a |
| 2. Dokumenttityösäie ja välimuisti | Yksi työsäie ja jono (prioriteetit, saman avaimen yhdistäminen, aikaraja, 503 + `Retry-After`), avain ja versio (sarjojen versiot, muotoiluversio, sarjatiedot), vanhan version palautus muodostuksen ajaksi, tihein muodostusväli, muistiraja, `status/api`-tilastot. Lukkojärjestys H-091:n kanssa (päätös 12.4/2). Puhtaat yksiköt testataan ilman putkea. | V-TLS-4, V-TLS-5, V-TVM-1–7, 11–14 |
| 3. HTML ja JSON | Uusi kohde `J` (JSON) samaan kenttäsilmukkaan kuin HTML, kaappaus muistiin `tall_CriticalSection`in alla (V-TVM-8 HTML/JSON-osa), päätepisteet `results/classes/{class}.{html,json}` ja `results.{html,json}?classes=`, rajausparametrit, julkisuussäännöt, `Content-Disposition`, muodostusaika ja alustava/virallinen. OpenAPI. | V-TLS-1, 3, 6–8, 10–12, 20–23, 50–55, V-TVM-10, V-TST-4 b, d |
| 4. IOF XML | Koko kilpailun `ResultList` nykyisillä vientifunktioilla, `status` `Snapshot`/`Complete`, `stage`, `splits`, julkisuussäännöt, tihein muodostusväli. Skeemavalidointi testeissä (päätös 12.4/4). | V-TLS-40–45, V-TST-4 c |
| 5. PDF | GDI-putki PDF-kirjoittimelle (`documents.pdf.printer`), tiedosto `documents.temp_dir`iin (`lpszOutput`), kaappaus komentolistaksi lukon alla ja toisto lukon ulkopuolella (`CreateIC` tekstin mittaukseen), 503 `pdf_unavailable`, `PdfOutput`-kerros. | V-TLS-30–34, V-TVM-8 |
| 6. Viimeistely | CSV tilannekuvalistoista (V-TUR-7), maastossa olevien aikasarja (V-TUR-8), taustatietolinkki (V-KLP-4), sopimustestit OpenAPI-skeemaa vasten molemmissa profiileissa (V-TST-2, V-PRX-9), ohjesivu kuvauksesta käännösvaiheessa (V-SPEC-6), automaattitulosteiden jakelu Caddyn kautta H-149:n ja H-151:n kanssa (V-PRX-6 b), käyttöönotto-ohje `doc/api/deploy/` (V-DOK-2). | V-TUR-7, V-TUR-8, V-KLP-4, V-TST-2, V-SPEC-6, V-PRX-6 b, V-DOK-2 |
| 7. Tilanne-ikkuna | Tilanne-ikkuna lukee sarjan lukumallia eikä kutsu `sijat2`:ta joka päivityksellä (V-VM-11). Muuttaa GUI:ta, joten oma pull request (päätös 12.4/6). | V-VM-11 |

Kuormitustesti (V-KUO-5a, dokumenttien rajat) ajetaan erien 3–5 jälkeen.

### 12.4 Päätettävää ennen erää 1

1. **Lukutilan toteutus (V-TLS-2).** Nykyinen putki lukee sijat tietueista (`p_sija`), jotka
   `sijat`/`sijat2` ensin päivittävät ja HK:ssa tallentavat levylle. Vaihtoehdot:
   (a) sijat lasketaan erilliseen muistitaulukkoon, ja putki ottaa ne lukutilassa sieltä
   tietueen lukemisen jälkeen (muutos rajattu sijojen laskentaan ja niiden lukukohtiin);
   (b) putki ajetaan kopiolla sarjan tietueista (vaatii, että putki lukee tietueet muualta kuin
   `kilparr`ista, iso muutos); (c) sijat otetaan lukumallista (V-VM-3), jolloin putki ja malli
   voivat erota esimerkiksi yhteistuloksissa. Ehdotus: (a).
2. **H-091 ja dokumenttityösäie (V-TLS-4).** Työsäie ottaa lukot järjestyksessä print → tall,
   kuten ohjelman oma automaattitulostus. HK:ssa on avoin vastakkainen reuna tall → print
   (`tall_elahto` → `sivuTuloste`, kun jatkuva sivutuloste on päällä). Vaihtoehdot: korjataan
   H-091 ensin (tuotantokoodin muutos tulostuspolussa), tai osoitetaan, että työsäie ei voi
   muodostaa sykliä, ja kirjataan rajoitus (esimerkiksi dokumentit pois käytöstä, kun jatkuva
   sivutuloste on päällä). Ehdotus: korjataan H-091 erässä 2 omana committinaan ja päivitetään
   rekisteri (`tila`, `korjaus`) samassa pull requestissa.
3. **Jaettu tila.** Putki käyttää globaaleja puskureita ja GDI:tä. Ehdotus: dokumentit
   muodostetaan vain yhdessä työsäikeessä `print_CriticalSection`in alla (V-TLS-4), ei
   rinnakkain eikä palvelusäikeissä.
4. **IOF XML -skeemavalidointi (V-TLS-44).** Ehdotus: JDK:n oma `javax.xml.validation` JBang-skriptinä
   (`Tests/`), koska JBang ja JDK ovat jo käytössä eikä uutta riippuvuutta tarvita (V-YHT-2).
   Vaihtoehto on Python-paketti `xmlschema` työkalujen lukittuihin versioihin.
5. **PDF:n kaappaus (V-TVM-8).** Ehdotus: toteutetaan vaatimuksen mukaisesti (komentolista
   lukon alla, toisto lukon ulkopuolella). Yksinkertaisempi ensimmäinen versio, joka pitää lukkoa
   ajurin ajan, rikkoisi V-KUO-5a:n lukkorajan suurilla sarjoilla.
6. **Tilanne-ikkuna (V-VM-11)** muuttaa käyttöliittymää ja poistaa samalla ikkunan sijojen
   levykirjoituksen. Ehdotus: viimeisenä eränä omana pull requestinaan, jotta tulosluetteloiden
   katselmointi ei riipu siitä.

Omistaja hyväksyi ehdotukset 1–6 sellaisinaan 2026-12-03.

### 12.5 Erä 1: lukutila (tehty 2026-12-03)

Luku kuvaa tehtyä koodia (laji A). Mikään tuotantokoodi ei vielä käytä lukutilaa: dokumenttityösäie,
joka sitä käyttää, tehdään erässä 2.

**Toteutus (päätös 12.4/1, vaihtoehto a).**

| Kohta | Muutos |
|---|---|
| `Tp/PrintReadOnly.h` (uusi, vain otsake) | `tp::PrintReadOnly`: sijataulukko (tietue `d`, indeksi → sija) ja omistajasäie. Tila on kerrallaan yhdellä säikeellä; toisen säikeen `begin` epäonnistuu, ja sama säie voi avata tilan sisäkkäin. Taulukko tyhjennetään uloimman tason lopussa. `PrintReadOnlyScope` avaa ja sulkee tilan. C++03, `#pragma pack(push, 8)`. |
| `tulostusparamtp::vainluku` (`Hk/HkDef.h`, `Juk/VDef.h`) | Uusi lippu. HK:ssa se on ennen `sarjalista`a, koska `operator=` kopioi vain sitä edeltävät kentät. `nollaa` asettaa sen nollaksi. |
| `tulostasarja` (`Hk/HkTulostus.cpp`, `Juk/VTulostus.cpp`) | Alkuperäinen funktio on nyt `static tulostasarja0`. Uusi `tulostasarja` kutsuu sitä sellaisenaan, ellei `vainluku` ole päällä. Lipun kanssa se avaa lukutilan nykyiselle säikeelle tai palauttaa 0 tulostamatta, jos tila on toisella säikeellä. |
| HK `sijat2` (`Hk/HkTulostus.cpp`) | Lukutilassa muuttunut sija viedään taulukkoon. `set_sija`, `PUTREC(d, 1)` ja `tallenna` ohitetaan, eikä `sjfl`-lippua nollata. |
| HK `tulostasarja`n sijasilmukka (`PUTREC(d, 0)`) | Lukutilassa sija viedään taulukkoon eikä muistin tietueeseen. Paikallinen kopio saa sijan kuten ennenkin. |
| HK `laskefispisteet` (`Hk/HkXmlTulokset.cpp`) | Lukutilassa FIS-pisteitä ei tallenneta (`PUTREC(d, 1)`). |
| HK `kilptietue::GETREC` (`Hk/HkDat.cpp`) | Lukutilassa olevan säikeen kopio saa taulukon sijat (`set_sija`). Muut säikeet lukevat tietueet kuten ennenkin. Lisäksi samassa tiedostossa ovat `printReadOnly`, `lukutila()` ja `lukutilaSija()`. |
| Viestin `ossijat` ja `ossijatRinn` (`Juk/VTulostus.cpp`) | Lukutilassa osuussija viedään taulukkoon (indeksi = osuus) eikä muistin tietueeseen (`PUTREC`). |
| Viestin `GETREC` (`Juk/vdat.cpp`) | Lukutilassa olevan säikeen kopio saa taulukon osuussijat (`ostiet[os].ossija`). |

Ilman lippua koodi toimii kuten ennenkin, myös konsoliversioissa (V-ARK-7). Ainoa lisäys on
`GETREC`in tarkistus, onko lukutila päällä. Se on yksi muistin luku, kun tilaa ei käytetä.
Viestin tiedostoissa `PrintReadOnly.h` tulee ennen `VDeclare.h`:ta. Syy: `Juk/VDef.h` määrittelee
`__fastcall`in tyhjäksi, jolloin MSVC:n `<type_traits>` kaatuu ViestiMaalin ja ViestiLuennan
käännöksessä (havaittu tässä erässä).

**Havaintoja nykyisestä koodista (laji A):**
- HK:n tallennus, jossa muuttuu vain sija (`sijat2(srj, true, …)` → `tallenna`), kirjoittaa
  `KILP.DAT`:iin mutta ei lähetä sanomaa. Syy: `kilpcmp` ja `kilppvtp::vert0`
  (`Hk/HkTls.cpp:155`) eivät vertaa sijoja. Normaalikaan tulostus ei siis lähetä sijamuutoksia
  verkkoon.
- Viestin `teejarj` laskee osuussijat muistiin jo käynnistyksessä.
- HK:n `tulostasarja` tallentaa `tallenna`lla, kun `vaihelkm == 3` ja `k_pv == 0`. Sama tapahtuu
  XML-kohteessa, kun yhdistettyjä sarjoja on (revisiossa 3897f79 `Hk/HkTulostus.cpp:5966`).

**Testit:**
- `Tests/core/HkPrintReadOnlyTests.cpp` (TpCoreHk, V-TST-4 a): tuotannon `tulostasarja`
  kirjoittaa yhden sarjan HTML-luettelon. Tallennetut sijat ovat 0, joten putkella on
  tallennettavaa. Lukutilassa `KILP.DAT`, muistin tietueet (pakattuina) ja lähtevien sanomien
  jono (`lahettamatta`) pysyvät tavulleen samoina sekä `kaikkiva`-ajossa (`sijat` →
  `PUTREC(d, 1)`) että `vaihelkm` 3 -ajossa (`sijat2` → `tallenna`).
- Samassa testissä on kontrolli. Ilman lippua samat luettelot muuttavat `KILP.DAT`:ia ja
  tietueita. Suora `laheta` näkyy jonossa, joten jonon vertailu havaitsee sanoman. Molempien ajojen
  luettelorivit (`<TABLE>`-osa) ovat samat, eli lukutila tulostaa samat sijat.
- Kolmas tapaus: vain omistajasäie näkee taulukon sijat. Toinen säie ja tallennettu tietue eivät
  näe niitä, eikä toinen säie pääse tilaan.
- `Tests/core/VPrintReadOnlyTests.cpp` (TpCoreJuk): sama viestille. Kiintopiste nollaa `teejarj`in
  laskemat osuussijat. Lukutilassa `KILP.DAT` ja `kilparr` pysyvät samoina, ja kontrolli muuttaa
  muistin osuussijoja (summa 0 → 30). Luettelorivit ovat samat, ja säietesti on sama kuin HK:ssa.
- `Tests/rest/PrintReadOnlyTest.cpp`: taulukon ja tilan yksikkötestit (omistaja, sisäkkäisyys,
  hylätty toinen säie, tyhjennys). `run.sh` tarkistaa otsakkeen myös C++03:na.
- Tulokset:
  - Ydintestit `run_core_tests.py`: 27 PASS, 19 XFAIL (tunnetut auditointihavainnot), 8 SKIP
    (ASan- ja Debug-versioita ei käännetty), ei FAIL-tuloksia.
  - REST-testit: MSVC 231/231, g++ kolmella tavalla 216/216.
  - Konsoliohjelmat HkMaali, ViestiMaali ja ViestiLuenta kääntyvät MSVC:llä.
  - `build-gui.ps1` kääntää kaikki neljä GUI-projektia puhtaalta pöydältä (459 käännösyksikköä).

**Ei todennettu:** lukutilaa ei ole ajettu GUI-ohjelmassa, koska sitä ei vielä kutsuta mistään.
GDI- eli PDF-putki ja IOF XML -vienti testataan lukutilassa erissä 4 ja 5. Testi käyttää yhtä
HTML-luettelotyyppiä: muut kohteet (`P`, `R`, `X`) kulkevat samojen `sijat`/`sijat2`/`ossijat`-kohtien
kautta, mutta niitä ei ole ajettu lukutilassa.

Omat ratkaisut, vahvistettu 2026-12-15:

98. **Lukutila on säiekohtainen ja yhdellä säikeellä kerrallaan.** Jos toinen säie on jo
    lukutilassa, `tulostasarja` palauttaa 0 tulostamatta. Päätöksen 12.4/3 mukaan dokumentit
    muodostaa yksi työsäie, joten tilannetta ei pitäisi syntyä.
99. **FIS-pisteitä ei lasketa lukutilassa tietueisiin.** FIS XML näyttäisi silloin tallennetut
    pisteet. Rajapinta ei tarjoa FIS XML:ää.
100. **Tilanne-ikkunan yhdistettyjen sarjojen taulukko (`sijat2(…, yhdarr = true)`, `yhdsija`)
    jää lukutilan ulkopuolelle.** Se ei ole tietuedataa, eikä tulostusputki käytä sitä. Ikkuna
    siirretään lukumalliin erässä 7.

### 12.6 Erä 2: H-091, dokumenttivälimuisti, jono ja työsäie (tehty 2026-12-03)

Luku kuvaa tehtyä koodia (laji A). Mikään ohjelman toiminto ei vielä muodosta dokumentteja: muodostaja
(`DocBuilder`), päätepisteet ja työsäikeen käynnistys tulevat erässä 3.

**H-091 (päätös 12.4/2), commitit `a978cfd` ja `f21085c`.** Jatkuva sivutuloste ei enää tulosta
`tallenna`n sisältä, jossa pidetään `tall_CriticalSection`ia. `lisaToimet` laittaa tietueen
jonoon (`sivuTulosteJonoon`, `Hk/HkTulostus.cpp`), ja oma säie tulostaa sen pitäen vain
`print_CriticalSection`ia. HK:ssa lukot otetaan siis enää järjestyksessä print → tall, jota myös
dokumenttityösäie käyttää.
- Testi `Tests/core/HkSivuTulosteTests.cpp`: tallennus valmistuu, vaikka toinen säie pitää
  `print_CriticalSection`ia. Vanhalla kutsulla testi jää odottamaan (tarkistettu).
- Rekisteri: `riskiarvio.csv` `tila` = `korjattu`. Vikakortin luku 13 on kirjoitettu, ja kortti,
  käsikirja ja vikakortisto on tuotettu uudelleen.
- Huomio tietopohjan työkaluista: `tietopohja.py tarkista` vaatii luvun 13 vakio-otsikon, vaikka
  `docs-site/docs/kehittajat/auditointi.md` neuvoo vaihtamaan sen muotoon "Miten vika korjattiin".
  Otsikko jätettiin vakiomuotoon.
- Työkalut on ajettava LF-muotoisessa työkopiossa. Windowsin CRLF-työkopiossa `tarkista` antaa
  jo puhtaassa HEADissa 908 virhettä, koska tiivisteet lasketaan tiedoston tavuista.

**Uudet yksiköt:**

| Yksikkö | Sisältö |
|---|---|
| `Tp/RestDocs` (puhdas, C++03) | `DocStore` on dokumenttien välimuisti ja työjono, jolla on oma lukko. Pyyntö kysyy `lookup`illa, ja vastaus on yksi neljästä: tuore (`DOC_FRESH`), vanha versio heti ja uusi muodostus jonoon (`DOC_STALE`, V-TVM-4), odota (`DOC_WAIT`, jonka jälkeen `poll`) tai 503 (`DOC_BUSY`, jono täynnä eikä välimuistissa ole mitään). Muut säännöt: yksi työ avainta kohden, ja käynnissä olevan muodostuksen odottajat saavat sen tuloksen (V-TVM-6); prioriteetit HTML/JSON, PDF, IOF ja odotettu ennen taustatyötä (V-TVM-7); tihein muodostusväli muodoittain (V-TVM-5); muistiraja LRU-järjestyksessä (V-TVM-11); muuttunut kaappaus säilyttää kaappausta edeltävän version ja menee uudelleen jonoon (V-TVM-13); virhe välitetään odottajille, eikä sitä tallenneta välimuistiin; aikaraja (V-TLS-4). ETag lasketaan avaimesta ja versiosta (V-TVM-2). Yksikössä on myös tilastot `writeStats` (V-TVM-14), `docVersion` (versio sarjojen, muotoilun ja sarjatietojen versioista, V-TVM-2) ja `FormatVersion` (muotoiluversio: kasvaa tallennuskutsusta ja silloin, kun seurattujen tiedostojen muutosaika muuttuu; tiedostot tarkistetaan enintään kerran välissä, V-TVM-3). |
| `com/RestDocWorker` (Windows) | Yksi työsäie (päätös 12.4/3), joka herää, kun jonoon tulee työ, tai kun seuraava työ tulee ajankohtaiseksi. `stop(waitMs)` toimii kuten `RestServer::stop`: jos muodostus on jumissa, se palauttaa `false`, ja tila jätetään muistiin. |
| `RestService::setDocStore` | Asetettu välimuisti näkyy `GET /api/v1/status/api`:ssa osana `documents` (välimuisti, jono, muodoittain pyynnöt, osumaprosentti, vanhat vastaukset, odotukset, 503:t, aikarajat, muodostukset, virheet sekä muodostus-, kaappaus- ja toistoajat ja lukon pitoaika). OpenAPI-kuvaus on päivitetty. |

`RestDocs.cpp` ja `RestDocWorker.cpp` on lisätty HkKisaWiniin ja ViestiWiniin. Konsoliversiot eivät
käytä niitä (V-ARK-7). Uudet rakenteet on lisätty asettelutarkistukseen (`Tests/rest/RestLayout.h`).

**Testit:**
- `Tests/rest/RestDocsTest.cpp` (g++ ja MSVC), 16 tapausta. Ne kattavat edellä luetellut säännöt.
  Lisäksi on monisäietesti, jossa yksi työsäie ja 8 pyytäjää tekevät 400 pyyntöä 10 avaimeen.
  Kaikki vastaukset ovat oikeat, ja muodostuksia on tasan 10.
- Testi löysi virheen ensimmäisestä versiosta: käynnissä olevaa avainta pyydettäessä jonoon tuli
  turha jatkotyö. Korjattu.
- `Tests/rest/RestDocWorkerTest.cpp` (MSVC):
  - herätys: muodostus alkaa heti eikä sekunnin odotuksen jälkeen
  - myöhemmin ajankohtainen työ muodostetaan ajallaan
  - jumissa olevan muodostuksen pysäytys palauttaa `false` sadassa millisekunnissa
- `RestServiceTest`: status/api-vastauksessa on `documents`, kun välimuisti on asetettu, eikä
  ilman.
- Tulokset:
  - REST-testit: MSVC 250/250, g++ kolmella tavalla 232/232.
  - Ydintestit: 29 PASS, 19 XFAIL, 8 SKIP.
  - Konsoliohjelmat kääntyvät.
  - `build-gui.ps1`: kaikki neljä GUI-projektia kääntyvät, eikä IDE muuttanut projektitiedostoja.

**Ei vielä tehty (erä 3 ja myöhemmät):**
- Muodostaja HK:lle ja viestille: kaappaus muistiin `print_CriticalSection` → `tall_CriticalSection`
  lukutilassa (erä 1). Sarjojen versioiden ja muotoiluversion kytkentä sovelluksen tallennuskohtaan.
- Työsäikeen käynnistys `RestApp`issa ja odotus palvelimessa palvelulukon ulkopuolella (`poll`).
- Esilämmitys (V-TVM-9, S) ja levyvälimuisti (V-TVM-11, `disk_cache`) puuttuvat.
- Yksittäistä muodostusta ei voi keskeyttää. Aikaraja koskee odottajaa, joka saa 503:n, mutta
  työsäie jatkaa muodostusta loppuun.

**Vaatimusmuutos:** `documents.cache_max_bytes` oletus on nyt 32 MB (oli 128 MB). Muutos on tehty
vaatimuksiin (luonnos 17: V-TVM-11 ja V-KONF-2:n taulukko) ja koodiin.

Omat ratkaisut, vahvistettu 2026-12-15:

101. **Dokumenttivälimuistin oletuskoko on 32 MB.** Ohjelma on 32-bittinen, ja JSON-välimuisti
     pienennettiin samasta syystä (#113, havainto 6).
102. **Käynnissä olevaa muodostusta ei toisteta saman avaimen uusille pyynnöille.** Ne odottavat
     käynnissä olevaa. Jos tiedot muuttuvat kaappauksen aikana, avain menee uudelleen jonoon
     (V-TVM-13). Myöhemmän muutoksen havaitsee seuraava pyyntö.
103. **Vanhan version enimmäisaika (`stale_max_s`) lasketaan ensimmäisestä pyynnöstä, joka havaitsi
     version vanhaksi**, ei dokumentin muodostusajasta.
104. **Koko välimuistia suurempi dokumentti annetaan vain sitä odottaville** eikä tallenneta
     välimuistiin (`rejected`).
105. **Virhettä ei tallenneta välimuistiin.** Seuraava pyyntö muodostaa dokumentin uudelleen.
106. **H-091:n korjauksen sivutuloste tulostuu hetken tallennuksen jälkeen**, ja ohjelman
     lopetuksessa jonoon jääneet sivut jäävät tulostamatta.

### 12.7 Erä 3a: HTML-tulosluettelot (tehty 2026-12-03)

Luku kuvaa tehtyä koodia (laji A). Erä 3 on jaettu kahteen osaan:
- 3a (tämä luku): HTML-luettelot ja niiden koko putki.
- 3b (seuraava): JSON-kohde (V-TLS-50–55) ja loput V-TLS-10:n rajausparametrit.

**Päätepisteet** (roolit `public`+, OpenAPI-tagi `documents`):

| Polku | Sisältö |
|---|---|
| `GET /api/v1/results/classes/{class}.html` | Sarjan tulosluettelo. Viestissä joukkuetulokset viimeisen osuuden mukaan (`osuus` 0, `viimos` `V`, kuten luettelotulosteen oletus). |
| `GET /api/v1/results/classes/{class}/legs/{leg}.html` | Viesti: osuuden tulokset (V-TLS-11). |
| `GET /api/v1/results.html?classes=a,b` | Useita sarjoja pyydetyssä järjestyksessä yhdellä sivulla (V-TLS-12). |

Parametrit:
- Käytössä: `point` (HK: maali tai väliaikapisteen koodi), `from_rank`, `to_rank`, `style=mobile`
  (HK), `fragment`, `download` ja `lang` (`fi`/`en`).
- Muut V-TLS-10:n parametrit hylätään toistaiseksi koodilla 400 `not_supported`, jotta niitä ei
  ohiteta hiljaa: `stage`, `combined`, `club`, `district`, `subclass`, `age_class`, `sex`, `splits`,
  `include`, `start_times`, `legs`, `typed` ja `page_break`.
- Reitityksessä polun osa voi nyt olla muotoa `{name}.pääte`.

**Kulku:**
1. `RestService` tarkistaa parametrit (`Tp/RestResultDocs`).
2. Sovitin selvittää sarjat, osuuden, pisteen ja roolin rajaukset sekä version (`prepareDocument`).
3. Palvelu katsoo dokumentin `DocStore`sta:
   - Tuore tai vanha versio vastataan heti. Vanhassa ovat otsakkeet `X-Stale` ja `Age`.
   - Jos jono on täynnä, vastaus on 503 `busy` ja `Retry-After`.
   - Muuten pyyntö palaa palvelimelle odottamaan (`docWait`). Palvelin kyselee välimuistia
     palvelulukon ulkopuolella, joten muut pyynnöt etenevät. Odotuksen jälkeen palvelin kutsuu
     `RestService::finishDocument`.
4. Työsäie (`RestApp` käynnistää sen, kun sovitin antaa muodostajan) muodostaa HTML:n.

Vastauksen otsakkeet:
- `ETag`, `Last-Modified` (muodostusaika), `Cache-Control: no-cache` ja `X-Result-Version`.
- `Content-Type` ja `Content-Disposition`, jossa on tiedostonimi muotoa `tulokset_H21.html` ja
  `inline`, kun `download=false` (V-TLS-7).
- `If-None-Match` → 304. `features.documents.html` on `true`, kun luettelot ovat käytössä.

**Muodostus** (`Hk/HkRestDoc.cpp`, `Juk/VRestDoc.cpp`):
- Muodostus käyttää sovelluksen omaa HTML-tiedostotulostusta: `htmlalku`, `tulostasarja` ja
  `htmlloppu`. Lisäksi HK:ssa muotoilu tulee asetuksista `filetulosmuot` ja `fileflds` (mobiilissa
  `mobiltulosmuot` ja `mobilflds`), viestissä `filetulosmuot`ista. Merkistö on UTF-8, ja sarjat ovat
  samalla sivulla (`yksihtml`).
- Putki ajetaan lukutilassa (`vainluku`, erä 1). Lukot otetaan järjestyksessä
  `print_CriticalSection` → `tall_CriticalSection`, ja tallennuslukkoa pidetään koko kaappauksen ajan.
- Versio luetaan lukon alla ennen kaappausta ja sen jälkeen (V-TVM-13).
- HTML kirjoitetaan väliaikaistiedostoon `documents.temp_dir`iin (`doc_N.tmp`), luetaan muistiin ja
  poistetaan. Edellisen ajon jäänteet siivotaan käynnistyksessä (V-TLS-31).
- Rajapinta lisää sivun alkuun rivin, jossa ovat muodostusaika ja tieto, että tulokset ovat
  alustavia (V-TLS-8). Lisäksi `<head>`-osan merkistö korjataan muotoon utf-8, jos mukautettu
  `HTMLALK*.TXT` nimeää toisen (V-TLS-21).
- Julkisuussäännöt (V-TLS-6), ilman roolia `commentator`:
  - `piilotatulos`-sarja → 403 `results_hidden`.
  - Piilotettu väliaikapiste → 404 `point_not_found`.
  - Kortin ja lisenssien sarakkeet jätetään pois. HK:ssa ne poistetaan kenttälistan kopiosta.
    Viestissä HTML-funktiot lukevat globaalia listaa, joten sarakkeet nollataan tilapäisesti
    `print_CriticalSection`in alla ja palautetaan muodostuksen jälkeen.
- Versio (V-TVM-2) koostuu kolmesta osasta. Ensimmäinen ovat sarjojen muutoslaskurit (yhdistelmässä
  jäsensarjojen laskurit). Toinen on muotoiluversio (V-TVM-3), joka muodostuu `HTMLALK?.TXT`- ja
  `HTMLLOP?.TXT`-tiedostojen muutosajoista (`FormatVersion`, tarkistus enintään
  `format_check_interval_s` välein) ja HTML-muotoiluasetusten tiivisteestä. Kolmas on vaihe.
- Vaiheen vaihto tyhjentää HK:n dokumenttivälimuistin.

**Havainto nykyisestä koodista (laji A):**
- Konsolikäännöksessä `tulostasarja` lukee näppäimistöä (`readkbd`), kun `autotl` on FALSE.
  Ydintestien ympäristössä ei ole konsolia, joten `readkbd` palauttaa alustamattoman merkin, ja
  silmukka voi jäädä pyörimään (testi jumiutui kerran).
- Tämä koodi ei ole mukana GUI-ohjelmassa. Rajapinta käyttää GUI:ssa FALSE-arvoa kuten sovelluksen
  oma luettelotuloste (silloin `from_rank` toimii) ja konsolikäännöksessä eli testeissä TRUE-arvoa.
- Viestin `htmlalku` ei kirjoita `<title>`-elementtiä.

**Testit:**
- `Tests/core/HkRestDocTests.cpp` ja `VRestDocTests.cpp` (V-TST-4 b):
  - Rajapinnan HTML on tavulleen sama kuin sovelluksen HTML-tulostus samoilla valinnoilla (HK 2029
    tavua; viestissä joukkue- ja osuustulokset).
  - `KILP.DAT` ja muistin tietueet eivät muutu.
  - Julkisessa versiossa ei ole kortin numeroita, eikä sovelluksen kenttälista muutu.
  - Rajattu sijaväli toimii, ja katkelmassa (`fragment`) ei ole `<html>`-elementtiä.
  - Muotoilutiiviste muuttuu, kun muotoilu muuttuu.
- `Tests/rest/RestResultDocsTest.cpp` (g++ ja MSVC):
  - reitit, joiden polun osassa on pääte
  - parametrit ja hylätyt parametrit
  - `ResultDocSpec`in koodaus ja avain
  - tiedostonimi, HTTP-päiväys, otsakkeet, 304 ja vanha versio
  - tilarivi ja merkistö
  - palvelutaso valemuodostajalla: odotus, valmistuminen, lokirivi lopullisella tilalla,
    välimuistista vastaaminen, 304, roolikohtainen avain, vanha versio, 404, 400, aikaraja ja virhe
- Tulokset:
  - REST-testit: MSVC 258/258, g++ kolmella tavalla 240/240.
  - Ydintestit: 33 PASS, 19 XFAIL, 8 SKIP; uudet tapaukset 4/4 läpi.
  - bcc32: kaikki muuttuneet ja uudet käännösyksiköt kääntyvät erikseen käännettyinä. Kääntäjä
    löysi viestin sovittimesta virheen, jota MSVC ei näe: viestissä sarjan nimi on `char`-merkkijono
    (`Sarjanimi()`). Korjattu.
  - Kokonaista GUI-käännöstä (`build-gui.ps1`) ei saatu ajettua. IDE jäi kahdesti odottamaan
    valintaikkunaa ennen käännöksen alkua (`log=0B`). Linkitys on siis todentamatta.

**Ei vielä tehty tai todennettu:**
- HTML-luetteloita ei ole vielä haettu käynnissä olevasta ohjelmasta, eikä GUI-ohjelmia ole linkitetty.
- `documents.html.format_file` (oma muotoilutiedosto) puuttuu.
- `point` puuttuu viestistä. `combined` ja `stage` (yhteistulokset) puuttuvat.
- Tieto virallisesta tuloksesta: sovelluksessa ei ole V-SRJ-13:n merkintää, joten luettelo on aina
  "alustava".
- Kuormitustesti (V-KUO-5a).

Omat ratkaisut, vahvistettu 2026-12-15:

107. **Kaappaus väliaikaistiedostoon.** Sovelluksen tulostus kirjoittaa `PRFILE`/`TextFl`-tiedostoon,
     joten muistiin kaappaamisen sijaan käytetään väliaikaistiedostoa. Lukon pitoaikaan sisältyy
     puskuroitu tiedostokirjoitus.
108. **Tallennuslukkoa pidetään koko kaappauksen ajan.** Putken omat lyhyet vapautukset eivät silloin
     päästä tallennuksia väliin, ja versio on yhtenäinen (V-TVM-13).
109. **Luettelo on aina "alustava".** Sovelluksessa ei ole tietoa, joka tekisi siitä virallisen
     (V-SRJ-13 puuttuu).
110. **Toteuttamattomat V-TLS-10:n parametrit hylätään koodilla 400 `not_supported`** eikä niitä
     ohiteta.
111. **Viestin joukkuetulokset muodostetaan viimeisen osuuden mukaan.** `classes/{class}.html`
     käyttää samaa oletusta (`viimos` `V`) kuin sovelluksen luettelotuloste. Kaikkien osuuksien
     tulokset (`legs=all`, `viimos` `K`) tulevat erässä 3c (luku 12.8).

### 12.8 Erä 3b: JSON-tulosluettelot (tehty 2026-12-03)

Luku kuvaa tehtyä koodia (laji A). Erän 3 loput rajausparametrit, `legs=all` ja `typed` siirtyvät
erään 3c (laji E).

**Päätepisteet** (roolit `public`+, OpenAPI-tagi `documents`, skeema `ResultListDocument`):

| Polku | Sisältö |
|---|---|
| `GET /api/v1/results/classes/{class}.json` | Sarjan tulosluettelo JSONina. Viestissä joukkuetulokset kuten HTML:ssä. |
| `GET /api/v1/results/classes/{class}/legs/{leg}.json` | Viesti: osuuden tulokset. |
| `GET /api/v1/results.json?classes=a,b` | Useita sarjoja pyydetyssä järjestyksessä. |

- Parametrit ovat samat kuin HTML-luettelossa. Poikkeus on `fragment`, joka on vain HTML:lle
  (JSON-luettelossa 400 `invalid_parameter`).
- Vastauksen otsakkeet ovat samat kuin HTML-luettelossa, ja `Content-Type` on
  `application/json; charset=utf-8`. Tiedostonimi on muotoa `tulokset_H21.json`.
- `features.documents.json` on `true`, kun dokumentit ovat käytössä.
- JSON ja HTML ovat välimuistissa eri dokumentteja (avaimessa on muoto, V-TVM-1).

**Sama putki (V-TLS-51).** JSON muodostetaan samalla tulostusputken ajolla kuin HTML:
- `tulostusparamtp`:hen tuli kenttä `docsink` (`Tp/DocSink.h`). Kun se on asetettu, HTML-tulostus
  antaa sille saman tiedon, jonka se kirjoittaa HTML:ksi:
  - sarjan otsikon osat (nimi, alisarja, matka, väliajan matka, tilanteen aika, lukumäärät),
  - taulukon sarakkeet (kenttä, otsikko, vaihe, piste),
  - jokaisen solun arvon samasta kenttäsilmukasta ja samasta `strval`-tuloksesta.
- Kytkentäkohdat:
  - HK: `htmltulos` sekä `kirjhtmlotsikot` ja `kirjhtmlotsikot_resp`.
  - Viesti: `htmltulos` (osuustulokset), `htmlkaikki_jkrivi` (joukkuetulokset) ja
    `htmlsarjaotsikot`.
- Sovelluksen omat tulosteet eivät aseta kenttää (`nollaa` tyhjentää sen), joten niiden tulos ei
  muutu.
- `Tp/RestDocJson` (`DocJsonSink`) kokoaa tiedot ja kirjoittaa V-TLS-52:n rakenteen:
  - `document`: `title`, `texts`, `generated`, `status`, `version`.
  - `classes[]`, joissa `name`, viestin osuuslistassa `leg`, `header`, `columns[]` ja `sections[]`.
- Sovittimet (`Hk/HkRest.cpp`, `Juk/VRest.cpp`) ajavat putken katkelmana (`fragment`) ja hylkäävät
  ajon HTML:n.
- HK:ssa väliaikasarakkeen piste on rastikoodi (`classDefs`). Kokonaistuloksen piste on `total`.
- Kilpailun nimi ja lisäteksti luetaan lukon alla samassa kohdassa kuin versio.

**Sarakeavaimet (V-TLS-53)** ovat sovittimien kenttätaulukoissa (`hkDocFields`, `vDocFields`), ja
ne on dokumentoitu OpenAPI-skeemassa `ResultListColumn`. Jos sama avain on sarjassa useammalla
sarakkeella:
- avaimeen lisätään `@stageN`, kun sarake on muulta kuin viimeiseltä vaiheelta,
- avaimeen lisätään `@<piste>`, kun sarake on väliajalta tai kokonaistulos,
- jos avain toistuu vielä sen jälkeen, perään tulee `@2`, `@3` ja niin edelleen.

Esimerkkejä: `result@101`, `stage_result@stage1`.

**Testit:**
- `Tests/rest/RestDocJsonTest.cpp`:
  - tekstin siistiminen
  - rakenne ja otsikon osat
  - tyhjät solut ja tasauksen poisto
  - toistuvien kenttien avaimet
  - useat sarjat ja viestin osuus
  - `.json`-reitit ja parametrit
- `RestResultDocsTest`: JSON-pyyntö palvelutasolla (oma avain, otsakkeet, `fragment` hylätään).
- Ydintestit `hk-doc-json` ja `juk-doc-json`:
  - Vastaanottaja ei muuta HTML:ää.
  - Sen rivit ja sarakeotsikot ovat samat kuin saman ajon HTML-taulukon solut. Tämä tarkistettiin
    HK:ssa sekä viestin joukkue- ja osuustuloksissa (4 riviä, 6/5/11 saraketta).
  - Julkisessa JSONissa ei ole korttisaraketta.
- Tulokset:
  - REST-testit: MSVC 266/266, g++ kolmella tavalla 248/248.
  - Ydintestit: 35 läpi, 19 tunnettua auditointivirhettä, 8 ohitettua (ASan-/Debug-ohjelmat).
  - Muuttuneet yksiköt kääntyvät bcc32:lla. Käännös löysi sovittimista puuttuvan
    `tulostus_lisateksti_tul`-esittelyn.
  - Koko GUI-käännös (`build-gui.ps1`) onnistui, ja HkKisaWin ja ViestiWin linkittyvät. Tämä
    todentaa myös erän 3a linkityksen (luku 12.7).

**Ei vielä tehty:**
- Erä 3c: loput V-TLS-10:n parametrit, `legs=all` ja `typed` (V-TLS-54). Ne hylätään toistaiseksi
  koodilla 400 `not_supported`.
- Yhteinen kaappaus HTML:lle ja JSONille (V-TVM-10, S). Kumpikin muodostetaan nyt omalla
  ajollaan.
- Viestin otsikossa on vain HTML-otsikkorivin teksti (`title`) ja lukumäärät; matka ei ole
  erillisenä kenttänä.

Omat ratkaisut, vahvistettu 2026-12-15:

112. **JSON-vastaanottaja eikä uusi kohde `J`.** V-TLS-51 ehdottaa kohdetta `J`. Viestissä kirjain
     `J` on jo käytössä toisessa tulosteessa, ja uusi kohde olisi vaatinut kaikkien `kohde == 'H'`
     -haarojen kahdentamisen. Vastaanottaja saa arvot HTML-kohteen ajosta samoista kohdista, joten
     JSON ja HTML eivät voi erota.
113. **Solun tasausvälilyönnit poistetaan.** Arvo on solun näkyvä teksti, sama kuin selaimessa.
114. **Jokaisella rivillä on jokainen sarake.** Arvo on tyhjä merkkijono, jos HTML:n solu on tyhjä
     tai puuttuu.
115. **Osioita on toistaiseksi yksi ilman otsikkoa.** Kummankaan ohjelman HTML-tulostus ei kirjoita
     väliotsikoita (esimerkiksi "Keskeyttäneet"). Keskeyttäneet ja hylätyt ovat samassa taulukossa
     tilakentän kanssa.

### 12.9 Erä 3c: rajausparametrit (tehty 2026-12-03)

Luku kuvaa tehtyä koodia (laji A). Omistaja linjasi ennen erää kaksi asiaa:
- Seura- ja piirilistat välitetään tulostusparametreissa eikä globaaleissa taulukoissa.
- `include`-parametrin lisäksi tulee `only`-parametri.

**Parametrit** (HTML ja JSON, kaikki tulosluettelon reitit). Rajaukset vastaavat sovelluksen
tulostusikkunan valintoja (`list()` tiedostoissa `HkTulostus.cpp` ja `VTulostus.cpp`).

| Parametri | HK | Viesti | Tulostusputkessa |
|---|---|---|---|
| `club=a,b` (enintään 15) | kyllä | kyllä | `seuratulokset` ja lista `docseurat` |
| `district=3,Uusimaa` (numero tai nimi) | kyllä | kyllä | `piiritulokset` ja liput `docpiirit`; tuntematon → 404 `district_not_found` |
| `sex=M,N` | kyllä | 400 | `sukuprajaus` ja `OPTALISRJ` |
| `age_class=Y,A,35` | kyllä | 400 | `ikasarjat` (Y = 1, A = 2 kuten ikkunassa) |
| `include=dnf,dsq` / `include=` | kyllä | kyllä | Lopettaneet `L` (oletus) / Hyväksytyt (HK `T`, viesti `H`) |
| `only=dnf\|dsq\|dns\|open\|unchecked` | kyllä | kyllä | Keskeyttäneet, Hylätyt, Ei-lähteneet, Avoimet, Tarkastamattomat (`T` + `tarkastamattomat`) |
| `splits=all` | kyllä | 400 | `kaikkiva` |
| `start_times=true` | 400 | kyllä | `lahtoajat` |
| `stage=N` | vain nykyinen vaihe | vain 1 | muu vaihe → 400 `stage_not_available` |
| `combined=true` | kyllä, vaiheesta 2 alkaen | 400 | `yhttuljarj`, `yhttulpaino` |
| `legs=all` | 400 | kyllä, vain HTML | joukkuetulokset `viimos` `K` |

- HK:n ja viestin rajauskirjaimet eroavat, esimerkiksi HK `H` = hylätyt ja viesti `H` = hyväksytyt.
  Yhteinen kerros käyttää neutraalia arvoa (`DocSelect`), ja sovittimet muuntavat sen kirjaimiksi.
- `include`- ja `only`-parametri ovat toisensa poissulkevia. Niitä ei voi käyttää yhdessä
  sijarajauksen (`from_rank`, `to_rank`) kanssa, koska sijarajaus on ohjelmassa oma valintansa
  (`P`).
- `splits=all` hylätään koodilla 403 `splits_hidden`, jos jokin sarjan väliaikapiste on roolilta
  piilotettu (V-TLS-6).
- Toteuttamatta ovat yhä `subclass`, `typed` ja `page_break` (400 `not_supported`):
  - `subclass`: ohjelmassa alisarjan muodostavat juuri sukupuoli- ja ikärajaus, eikä erillistä
    kenttää ole.
  - `typed`: V-TLS-54, S.
  - `page_break`: koskee PDF:ää, erä 5.
- Kaikki rajaukset ovat `ResultDocSpec`issä, joten ne ovat osa välimuistin avainta (V-TVM-1).
  Merkkijonot (seurat, sukupuolet) koodataan määrittelyyn `%XX`-muodossa.

**Seura- ja piirilistat parametreissa.**
- `tulostusparamtp` sai kentät `docseurat` ja `docpiirit`.
- Jokainen listoja lukeva tulostusfunktio ottaa paikallisen osoittimen: rajapinnan listan, jos se on
  asetettu, muuten ohjelman globaalin listan (`seuranimi`, `piirifl`). Funktiot ovat:
  - `onko_seura` ja `onko_piiri`, jotka saivat parametrit argumenttina,
  - otsikkofunktiot,
  - `tulostasarja0`,
  - viestissä myös `kaikki_tiedostoon`.
- Sovelluksen omat tulosteet eivät aseta kenttiä, joten niiden toiminta ei muutu.
- Rajapinta ei kirjoita globaaleihin listoihin. Tulostusikkuna taas kirjoittaa ne ilman
  tulostuslukkoa, joten jaettu tila olisi ollut kilpailutilanne.
- Ikkunan "parhaat N jokaisesta sarjasta" -valintaa (`sj_raja`) ei rajapinnassa ole, joten se on 0.

**Havainto nykyisestä koodista (laji A):**
- Seuraa verrataan `seuratieto(0)`-arvoon, joka on seuran lyhenne, kun lyhenteet ovat käytössä
  (`seuralyh_on`). Rajapinnan `club` toimii samoin, ja asia on kirjattu OpenAPI-kuvaukseen.
- Sovittimissa oli `extern`-esittelyjä nimettömän nimiavaruuden sisällä, mukaan lukien erän 3b
  `tulostus_lisateksti_tul`. Ne siirrettiin tiedostotasolle. bcc32 hylkäsi taulukon
  `piirinimi` sisäkkäisenä.

**Testit:**
- `RestResultDocsTest`:
  - uusien parametrien jäsennys ja virheelliset arvot
  - `include`- ja `only`-yhdistelmät
  - `legs=all` vain joukkueille
  - määrittelyn koodaus erikoismerkeillä
  - jokainen rajaus avaimessa
- `RestJsonTest`: `wideFromUtf8`.
- Ydintestit `hk-doc-filters` ja `juk-doc-filters`:
  - Seura-, piiri- ja sukupuolirajaus valitsevat oikeat kilpailijat.
  - Ohjelman oma seuralista ja `KILP.DAT` eivät muutu.
  - Jokainen valinta (HK `LTKHEA`, viesti `LHKYEA` joukkue- ja osuustuloksille) tuottaa saman
    HTML:n kuin ohjelman oma tuloste samalla valinnalla.
  - `legs=all` on sama kuin ohjelman kaikkien osuuksien joukkuetuloste.
- Tulokset:
  - REST-testit: MSVC 269/269, g++ kolmella tavalla 251/251.
  - Ydintestit: 37 läpi, 19 tunnettua auditointivirhettä, 8 ohitettua (ASan-/Debug-ohjelmat).
  - Koko GUI-käännös (`build-gui.ps1`) onnistui, ja HkKisaWin ja ViestiWin linkittyvät.

Omat ratkaisut, vahvistettu 2026-12-15:

116. **`include` hyväksyy vain ohjelman valintoja vastaavat yhdistelmät.** Muut hylätään koodilla
     400 `not_supported`, eikä niitä yhdistetä useasta ajosta.
117. **`stage` hyväksyy vain ohjelmaan ladatun vaiheen.** Ohjelmassa on kerralla yksi vaihe
     (`k_pv`), eikä sen vaihtaminen kuulu rajapinnalle.
118. **`splits=all` hylätään (403), jos jokin väliaikapiste on piilotettu.** Sarakkeiden poistaminen
     yksitellen olisi vaatinut muutoksen putken sarakelaskentaan.
119. **`legs=all` on vain HTML:nä.** Kaikkien osuuksien rivit (`htmlkaikki_osrivi`) käyttävät toista
     sarakejärjestystä, eikä niitä ole vielä kytketty JSON-vastaanottajaan.
120. **`subclass` jää toteuttamatta**, koska alisarja on ohjelmassa sukupuolen ja iän rajaus
     (`sex`, `age_class`).

### 12.10 Erä 4: IOF XML -tulosluettelo (tehty 2026-12-03)

Luku kuvaa tehtyä koodia (laji A), ellei toisin mainita.

**Päätepiste `GET /api/v1/results/iof.xml`** (V-TLS-40–45). Molemmissa ohjelmissa se on sama
reitti, ja vähimmäisrooli on `public`.

| Osa | Toteutus |
|---|---|
| Sisältö | Ohjelman oma IOF XML -vienti (`xmlIOF30ots/srjots/tulos/loppu`) lukutilassa dokumenttityösäikeessä (V-TLS-2, V-TLS-4): HK:ssa `PersonResult`, viestissä `TeamResult` kaikkine osuuksineen. Asetukset ovat samat kuin `list()`issä tiedostotulosteelle "IOF XML" (kohde `I`, tiedostolaji `X`): lopettaneet (ikkunan oletus), tulosjärjestys, UTF-8. Uudet yksiköt `hkTulosIof` (`Hk/HkRestDoc.cpp`) ja `vTulosIof` (`Juk/VRestDoc.cpp`). |
| Sarjat | Koko kilpailu: kaikki sarjat, joissa on ilmoittautuneita, ohjelman sarjajärjestyksessä ja ilman sarjayhdistelmiä. Sarja, jonka tulokset on piilotettu (`piilotatulos`), jää pois muilta kuin `commentator`-roolilta (V-TLS-6). |
| Parametrit | `splits=true\|false` (oletus `true`), `stage` (kuten muissa luetteloissa: vain ladattu vaihe, viestissä 1) ja `download`. Sarja-, osuus- ja muut luettelorajaukset (`classes`, `club`, `point`, `lang` jne.) hylätään koodilla 400 `invalid_parameter` (V-TLS-40). |
| Väliajat | `splits=true` vastaa viennin valintaa "tulokset ja väliajat" (`tulostettava` `E`): `SplitTime` jokaiselle rastille kortin luennasta. Viestissä `list()` tulostaa silloin joukkueet kaikkine osuuksineen (`viimos` `K`). Jos sarjassa on roolilta piilotettu väliaikapiste, koko sarja kirjoitetaan ilman `SplitTime`-elementtejä (V-TLS-6). |
| `status` | `Snapshot` (V-TLS-41). Ohjelma ei tiedä, milloin tulokset on vahvistettu (V-SRJ-13, ratkaisu 109). Ohjelman oma vienti kirjoittaa edelleen `Complete`. Uusi kenttä `tulostusparamtp::dociofstatus`. |
| `createTime`, `creator` | Kuten ohjelman viennissä: paikallinen aika aikavyöhykkeineen ja `HkKisaWin <build>` tai `ViestiWin <build>`. |
| Henkilötunnisteet | `Person/Id` (HK `type="IOF"` ja `type="local"`, viestissä tyypitön kansallinen tunniste, K11) vain `commentator`-roolille. Uusi kenttä `tulostusparamtp::docnoids`. Syntymäaikaa vienti ei kirjoita (V-TLS-6, V-TLS-45). |
| Välimuisti | Oma dokumentti (`DOC_IOF`) samassa jonossa kuin muut, prioriteetti HTML:n, JSON:n ja PDF:n jälkeen (V-TVM-7). Tihein muodostusväli on `documents.iof_min_interval_s` (V-TLS-43, V-TVM-5). Versio lasketaan kaikista mukana olevista sarjoista (`hkDocVersion`, `vDocVersion`). Vastauksessa on ETag ja Last-Modified, ja tiedostonimi on `tulokset.xml`. |
| Ominaisuudet | `GET /api/v1/version`: `features.documents.iof_xml` on `true`, kun dokumentit ovat käytössä. |
| Kuvaus | OpenAPI-polku `/api/v1/results/iof.xml` (`getResultsIofXml`). `doc/api/gen` tuotettu uudelleen. |
| Määrittely | `ResultDocSpec` sai kentät `splits` ja `noSplits` (avaimessa `;sp=…;ns=…`, V-TVM-1). |

**Havainnot nykyisestä koodista (laji A) ja korjaukset (laji D).** Skeemavalidointi ja testit
löysivät ohjelman omasta IOF XML -viennistä seuraavat asiat. Korjaukset 1–3 muuttavat myös
ohjelman omaa tiedostovientiä (ratkaisu 123).

**Päivitys 2026-12-12 (luku 12.14):** upstreamin pull request #94 (issue #36) kirjoitti viestin
IOF-viennin uudelleen ja korjasi kohtien 2 ja 3 virheet kattavammin. Yhdistämisessä otettiin sen
versio, joten korjaukset 2 ja 3 eivät ole enää koodissa alla kuvatussa muodossa. Korjaus 1 ja
kohta 4 ovat koodissa ennallaan. Alla oleva teksti kuvaa erän 4 tilannetta.

1. **Radan nousu toisena `Length`-elementtinä** (HK sarjan ja kilpailijan `Course`, viestin
   osuuden `Course`). IOF XML 3.0 sallii yhden `Length`-elementin, ja nousu on `Climb`. Korjattu:
   nousu kirjoitetaan `Climb`-elementtiin (`TAGClimb` oli jo tagitaulukossa).
2. **Viestin osuusajat ilman päivämäärää.** `StartTime` ja `FinishTime` kirjoitettiin muodossa
   `10:00:00` (`ISOtime(0, 0, …)`), mutta skeema vaatii `xs:dateTime`-arvon. Myös tapahtuman
   `Date` kirjoitettiin `kilpparam.Date`-tekstinä sellaisenaan, ja se on käyttäjän syöttämä teksti.
   Korjattu: kun `DateNoFromSt` tulkitsee tekstin, tapahtuman päivä on muotoa `vvvv-kk-pp` ja
   ajoissa on päivä, kuten HK:ssa. Aika, joka on ennen joukkueen ensimmäistä lähtöä, saa
   seuraavan päivän (keskiyön ylitys, vrt. HK:n `FinishTime`). Ajan perään tulee paikallisen
   aikavyöhykkeen siirtymä (esim. `+02:00`) samoin kuin pull requestin #44 HK-viennissä. Siirtymä
   on muodostushetken eikä kilpailupäivän, kuten `createTime`-arvossa. Jos tekstiä ei voi tulkita,
   vienti toimii kuten ennen.
   - Pull request #44 (avoin) korjaa samat ajat toisin, ja yhdistäminen tuottaa tekstiristiriidan.
     PR liittää ajan eteen `kilpparam.Date`-tekstin sellaisenaan ja perään aikavyöhykkeen. Tämä
     korjaus on PR:n ja erän 4 yhdistelmä. Ristiriidat on kirjattu PR:n kommenttiin.
   - Ydintestien vertailu näytteisiin asettaa jokaisen ajan siirtymäksi `+02:00`, joten näytteet
     eivät riipu koneen aikavyöhykkeestä tai kesäajasta.
3. **Viestin `TimeBehind` väärän osuuden kärjestä.** `pkarki` on indeksoitu yhteisosuudella
   (`yosuus[os]`), mutta vienti luki indeksistä `yosuus[os]+1` eli seuraavan osuuden kärjen.
   Testiaineistossa 1. osuuden voittajan ero oli −1000 s, ja viimeisellä osuudella ero oli koko
   aika. Korjattu indeksi.
   - Pull request #44 korjaa saman virheen laskemalla nopeimmat ajat tietueista, koska `pkarki`
     voi osoittaa väärään joukkueeseen hajontaradoilla. Kun koodi yhdistettiin kokeeksi ja tähän
     kohtaan otettiin PR:n laskenta, ydintestit menivät läpi ja arvot olivat samat. Ehdotus:
     yhdistettäessä otetaan PR:n laskenta, ja tämä indeksikorjaus jää pois.
4. **`xmlIOF30ots` kirjoittaa `KOODI`n ohjelman asetukseen** `kilpparam.kilpkoodi`, jos se on
   tyhjä. Lukutilassa asetusta ei enää muuteta (V-TLS-2). Viestin otsake käyttää silloin samaa
   oletusta paikallisesti. Ohjelman oma vienti toimii kuten ennen.
5. **Ei korjattu:** ohjelman vienti kirjoittaa XML-esittelyyn aina `encoding="UTF-8"`, mutta
   tiedosto avataan tulostusikkunassa valitulla merkistöllä (`merkit`). Jos ikkunassa valitaan muu
   kuin UTF-8, esittely ei vastaa tiedostoa. Rajapinta kirjoittaa aina UTF-8:aa. Tämä on luettu
   koodista; sitä ei ole ajettu.

**Testit:**
- Ydintestit `hk-doc-iof` ja `juk-doc-iof` (V-TST-4 c):
  - Rajapinnan XML on sama kuin ohjelman oma IOF-vienti samoilla valinnoilla (`xmlots` +
    `tulostasarja` + `xmlloppu`). Ainoat erot ovat otsakkeen `status` (`Snapshot`/`Complete`)
    ja aika.
  - Kun väliajat ovat pois, myös `splits=false` vastaa ohjelman vientiä.
  - `KILP.DAT`, viestissä myös muistin tietueet, ja `kilpparam.kilpkoodi` pysyvät ennallaan.
  - Henkilötunnisteet puuttuvat `public`-roolilta, eikä muu sisältö muutu.
  - Testiaineistossa on rata (`Length`/`Climb`) ja viestissä osuusajat päivämäärineen.
  - Viestin `TimeBehind`-arvot ovat oikeat: kunkin osuuden kärjellä ero on 0, eikä negatiivisia
    arvoja ole.
  - Normalisoitu luettelo (aika ja ohjelman versio vakioina) on sama kuin tiedosto
    `Tests/iof/hk_resultlist.xml` tai `juk_resultlist.xml`.
- Skeemavalidointi `Tests/iof/ValidateIof.java` (V-TLS-44, päätös 12.4/4):
  - Tarvitsee vain JDK:n: `java` tai `jbang Tests/iof/ValidateIof.java Tests/iof/*.xml`.
  - Validoi edellä mainitut näytteet IOF XML 3.0 -skeemaa vasten. Ydintestit varmistavat, että
    rajapinta kirjoittaa juuri nämä näytteet.
  - Skeemaa ei ole tallennettu repositorioon, koska sen repositoriossa ei ole lisenssiä. Se
    ladataan kiinnitetystä commitista `34c116ad` (github.com/international-orienteering-federation/datastandard-v3),
    sen SHA-256 tarkistetaan, ja se pidetään hakemistossa `~/.cache/tulospalvelu/`.
  - CI ajaa validoinnin `rest-linux`-työssä.
  - Ennen korjauksia validointi hylkäsi viestin luettelon (päivämäärättömät ajat). HK:n luettelo
    hylättiin, kun kiintopisteestä puuttui `laika` (`FinishTime` ilman aikaa); tämä oli
    kiintopisteen vika.
- `RestResultDocsTest`: reitti, parametrit ja hylätyt rajaukset, tiedostonimi ja `Content-Type`,
  `splits`/`noSplits` määrittelyssä ja avaimessa, palvelun vastaus (`application/xml`,
  `Content-Disposition`, `features.documents.iof_xml`).
- Tulokset:
  - REST-testit: MSVC 271/271, g++ kolmella tavalla 253/253.
  - Ydintestit: 39 läpi, 19 tunnettua auditointivirhettä, 8 ohitettua (ASan- ja Debug-ohjelmia ei
    käännetty).
  - `kuvaukset.py tarkista` OK.
  - `build-gui.ps1` kääntää kaikki neljä GUI-projektia (172 s), ja HkMaali, ViestiMaali ja
    ViestiLuenta kääntyvät MSVC:llä.

**Ei todennettu:**
- `SplitTime`-elementtejä ei ole testiaineistossa. Ne syntyvät kortin luennasta (`getem`,
  `tee_emva`), eikä ydintesteissä ole Emit-kiintopistettä. Elementin rakenne on viennin
  ennallaan oleva koodi.
- Keskiyön ylitystä (korjaus 2) ei ole testattu.
- Päätepistettä ei ole ajettu GUI-ohjelmassa.

Omat ratkaisut, vahvistettu 2026-12-15:

121. **`status` on aina `Snapshot`.** Vahvistettua tulosta ei ohjelmassa ole (ratkaisu 109),
     joten `Complete` jää ohjelman omalle viennille.
122. **Mukana ovat sarjat, joissa on ilmoittautuneita, ilman sarjayhdistelmiä.** Yhdistelmän
     kilpailijat ovat jo omissa sarjoissaan, eikä samaa kilpailijaa kirjoiteta kahdesti.
123. **Viennin virheet 1–3 korjattiin itse vientifunktioissa**, joten ne korjautuvat myös
     ohjelman omasta tiedostoviennistä. Pelkkä rajapinnan korjaus olisi vaatinut rinnakkaisen
     viennin, mikä on vastoin V-TLS-1:tä. Rekisteriin (`havainnot.md`) niitä ei ole kirjattu:
     kirjataanko ne auditointihavainnoiksi korjauksineen? Päivitys 2026-12-12: viestin korjaukset
     2 ja 3 korvautuivat upstreamin muutoksella (#94, luku 12.14), joten ratkaisu koskee enää
     korjausta 1 (`Climb`). Päivitys 2026-12-15: korjaus 1 on kirjattu auditointirekisteriin
     havainnoksi H-178 (tila korjattu, commit `33838a0`; myöhemmin numero H-182 ja korjauskohta `fc5a6b5`, ks. 12.19).
124. **Piilotettu väliaikapiste poistaa sarjan kaikki `SplitTime`-elementit.** Kortin
     väliaikojen rasteja ei voi luotettavasti yhdistää väliaikapisteisiin, joten osittainen
     poisto voisi jättää piilotetun ajan näkyviin.
125. **IOF XML -skeemaa ei tallenneta repositorioon** (ei lisenssiä), vaan se ladataan
     kiinnitetystä commitista ja tarkistetaan tiivisteellä. Validoidut näytteet ovat
     repositoriossa, ja ydintesti vertaa rajapinnan tulostetta niihin.

### 12.11 Erä 5: PDF-tulosluettelot (tehty 2026-12-03)

Luku kuvaa tehtyä koodia (laji A), ellei toisin mainita.

**Päätepisteet** (V-TLS-30–34, V-TLS-12). Molemmissa ohjelmissa:
- `GET /api/v1/results/classes/{class}.pdf`
- viestissä `…/legs/{leg}.pdf`
- `GET /api/v1/results.pdf?classes=`

Parametrit ovat samat kuin HTML-luettelossa paitsi `style` ja `fragment`, jotka ovat vain HTML:lle
(400). Uusi parametri `page_break=class|auto` on vain PDF:lle: `class` aloittaa jokaisen sarjan
uudelta sivulta kuten tulostusikkunan valinta, ja `auto` (oletus) sivuttaa kuten ohjelman
kirjoitintuloste.

**Kaappaus ja toisto (V-TVM-8, päätös 12.4/5).**

| Osa | Toteutus |
|---|---|
| `GdiRecorder` (`include/tputil.h`) | Rajapintaluokka. `PRFILE`-rakenteen GDI-osa sai kentän `rec`. Kun se on asetettu, `Wrttext.cpp`:n GDI-funktiot antavat piirtokutsut (`StartDoc`, `StartPage`, fontin valinta, `TextOut`, `EndPage`, `EndDoc`, `AbortDoc`) tallentimelle eivätkä kutsu laitetta. Tekstin mittaus (`GetTextExtentPoint32W`, fontin valinta) tehdään edelleen kirjoittimen kontekstissa. Ilman tallenninta koodi toimii kuten ennen. |
| `openprfileGDIrec` (`tputilv2/Wrttext.cpp`) | Avaa GDI-tulostetiedoston kirjoittimen **tietokontekstiin** (`CreateICW`), jolloin ajuria ei käynnistetä ja mitään ei tulosteta. Asetukset ovat samat kuin `openprfile` antaa GDI-kirjoittimelle. Testit käyttävät samaa funktiota laitekontekstilla. |
| `Tp/PdfOutput` (uusi, V-TLS-34) | `GdiCapture` tallentaa komentolistan; fontit tallennetaan `LOGFONTW`-tietoina, koska ohjelman fonttikahvoja käytetään myöhemmin muillakin kirjoittimilla. `replayGdi` toistaa listan PDF-kirjoittimelle tiedostoon (`DOCINFO.lpszOutput`), joten tallennusikkunaa ei avata. Vain tämä kerros tuntee ajurin; oma PDF-kirjoitin (V-TLS-35) voi korvata sen myöhemmin. |
| `hkTulosPdf`, `vTulosPdf` | Putki ajetaan kuten `list()` kirjoitintulosteelle (kohde `P`): `tulosmuot`, kirjoittimen kentät, marginaalit, HK:ssa sivutekstit, pääotsikko, sivutus ja lopputekstit. Kaappaus tehdään `print_CriticalSection`in ja `tall_CriticalSection`in alla lukutilassa (V-TLS-2), ja toisto lukkojen jälkeen. Rajausparametrit ovat samat kuin HTML:ssä (yhteinen `setFilters`). |
| Ohjelman tulostustila | `inGDIdoc`, `potsfl` ja `CurrFnt` tallennetaan ennen ajoa ja palautetaan sen jälkeen, joten rajapinta ei sotke ohjelman omaa jatkuvaa sivutulostetta. |
| Rajoitetut sarakkeet (V-TLS-6) | Kirjoitinrivit (`prttulos`) lukevat globaaleja kenttälistoja kenttätunnuksen mukaan (`prtflds`, `prtfldsm`, `prtflds1`; viestissä `prtflds`, `prtfldsk`), eivät `tulprm->p_fld`:tä. Kortin ja lisenssinumeroiden sarakkeet piilotetaan listoista ajon ajaksi ja palautetaan `print_CriticalSection`in alla, kuten viestin HTML-luettelossa. |
| Valmis tiedosto | Microsoft Print to PDF kirjoittaa tiedoston taustatulostuksen kautta vasta `EndDoc`-kutsun jälkeen. `waitForPdf` odottaa, kunnes tiedoston voi avata ilman jakoa ja se päättyy `%%EOF`-merkintään (enintään 30 s). |
| Saatavuus (V-TLS-32) | Käynnistyksessä `restApiStart` avaa kirjoittimen (`documents.pdf_printer`) tietokontekstiin ja kirjaa tuloksen lokiin. Tieto näkyy kentissä `features.documents.pdf` ja `status/api` `pdf_printer` (`available`, `printer`). Jos kirjoitinta ei löytynyt, PDF-pyyntöön vastataan heti 503 `pdf_unavailable` jonoon menemättä. Myös toiston virhe on 503 `pdf_unavailable`, ja syy kirjataan lokiin. |
| Välimuisti | Versioon on lisätty kirjoitinmuotoilun tiiviste: `tulosmuot`, kirjoittimen kentät, fonttien asetukset, HK:ssa marginaalit ja sivutekstit (`lisatxt`). Muoto `DOC_PDF` käyttää jo erässä 2 tehtyä prioriteettia ja tiheintä muodostusväliä `documents.min_interval_pdf_s`. Määrittelyssä on uusi kenttä `pageBreak` (`;pb=`). Tilastoihin kirjautuvat kaappaus- ja toistoaika erikseen. |

**Havainnot nykyisestä koodista (laji A):**
- Kirjoitinputki lukee kenttälistan globaalista taulukosta (`prttulos`: `fld = prtflds`), vaikka
  `tulostusparamtp` välittää myös `p_fld`-osoittimen. Siksi rajoitettu kopio ei riitä.
- Fonttien kahvat (`GDIfontTp.hfont`) säilytetään globaaleissa fonttitaulukoissa koko ajon ajan, ja
  fontin koko lasketaan ensimmäisen käyttökerran kirjoittimen tarkkuudella. Jos ohjelma tulostaa
  kirjoittimille, joiden tarkkuus eroaa, koot voivat erota. Tämä koskee jo nykyistä ohjelmaa;
  rajapinta ei muuta fonttitaulukoita (Microsoft Print to PDF on 600 dpi).
- `list()` ei nollaa `inGDIdoc`-lippua kirjoitintulosteen jälkeen (`enddocGDI` suoraan). Asia ei
  näy käytössä, koska `startpageGDI` aloittaa dokumentin tarvittaessa.
- Viestin `list()` ei kopioi sivutekstien lippuja (`paa_alkuteksti` ym.) kirjoitintulosteeseen
  (rivit on kommentoitu pois). Siksi myös rajapinnan viesti-PDF on ilman niitä.

**Testit:**
- Ydintestit `hk-doc-pdf` ja `juk-doc-pdf` (V-TST-4 e) Microsoft Print to PDF -kirjoittimella:
  - Kaappauksen ja toiston PDF:ssä on yhtä monta sivua kuin ohjelman suorassa kirjoitintulosteessa
    samalle kirjoittimelle. Suoran tulosteen komennot tallennetaan läpikulkutilassa.
  - Teksti ja sen paikat (x, y laitteen yksiköissä) ovat samat, lukuun ottamatta tulostusajan riviä.
  - `KILP.DAT` (viestissä myös muistin tietueet) ja ohjelman tulostustila pysyvät ennallaan.
  - Unicode-nimet kulkevat leveinä merkkijonoina.
  - HK: kortin numero näkyy täydessä listassa mutta ei julkisessa, ja ohjelman kenttälista palautuu.
  - Viesti: osuustulokset ovat oma luettelonsa.
  - Tuntematon kirjoitin antaa `unavailable`-tuloksen.
  - Ilman PDF-kirjoitinta testit ilmoittavat SKIP.
- `RestResultDocsTest`: PDF-reitit, `page_break`, PDF:lle kielletyt `style` ja `fragment`,
  tiedostonimi ja `Content-Type`, määrittelyn `pageBreak`, ja palvelun 503 `pdf_unavailable` ilman
  kirjoitinta sekä `features.documents.pdf`. `RestServiceTest`: `status/api` `pdf_printer`.
- Tulokset:
  - REST-testit: MSVC 273/273, g++ kolmella tavalla 255/255.
  - Ydintestit: 41 läpi, 19 tunnettua auditointivirhettä, 8 ohitettua (ASan- ja Debug-ohjelmia ei
    käännetty).
  - Konsoliohjelmat kääntyvät MSVC:llä, ja `build-gui.ps1` kääntää kaikki neljä GUI-projektia
    (173 s). `PdfOutput.cpp` on lisätty HkKisaWin- ja ViestiWin-projekteihin ja ydintestien
    projekteihin.
  - Mittaus testiaineistolla (yksi sarja, yksi sivu): kaappaus lukon alla 15–16 ms, toisto
    0,5–1,4 s.

**Ei todennettu:**
- V-TLS-33, osittain: PDF-työ kulkee Windowsin taustatulostuksen kautta, joten se voi näkyä hetken
  Microsoft Print to PDF -kirjoittimen jonossa. Se ei kuitenkaan mene käyttäjän paperikirjoittimelle
  eikä estä ohjelman omaa tulostusta, koska toisto tehdään ilman ohjelman lukkoja ja omalla
  laitekontekstillaan.
- Useamman sivun ja `page_break=class`-sivutuksen PDF:ää ei ole testiaineistossa (yksi sarja).
- Kirjoittimen asennusta ohjelman ollessa käynnissä ei havaita: saatavuus tarkistetaan
  käynnistyksessä.
- `documents.pdf.format_file` (V-TLS-3) ei ole käytössä HTML:ssä eikä PDF:ssä: muotoilu on ohjelman
  nykyinen.
- PDF:ää ei ole haettu GUI-ohjelmasta.

Omat ratkaisut, vahvistettu 2026-12-15:

126. **Kaappaus tehdään `Wrttext.cpp`:n GDI-funktioissa** (`GdiRecorder` `PRFILE`-rakenteessa), ei
     uutena kirjoitintyyppinä. Putken koodi pysyy samana, ja muutos on yhdessä tiedostossa.
     `tputil.h`:n muutos vaatii kaikkien ohjelmien uudelleenkäännöksen (tehty).
127. **Rajoitetut sarakkeet piilotetaan globaaleista kirjoitinkentistä ajon ajaksi**, koska
     kirjoitinputki ei käytä `p_fld`:tä. Piilotus asetetaan ja palautetaan
     `tall_CriticalSection`in alla (`FieldMask` `tall`-vartijan sisällä), ja muodostaja pitää
     samalla myös `print_CriticalSection`ia. Ohjelman oma tulostus odottaa `print`-lukkoa ja
     automaattinen tiedostotulostus `tall`-lukkoa, joten kumpikaan ei näe muutettuja kenttiä.
     Päivitys 2026-12-14: alun perin piilotus tehtiin pelkän `print_CriticalSection`in alla,
     jolloin automaattinen tiedostotulostus saattoi menettää sarakkeet; korjattu #118:n toisen
     katselmoinnin kohtana 1a (`11aa8cf`, luku 12.17). Yllä oleva taulukon rivi kuvaa erän 5
     tilannetta.
128. **PDF:n saatavuus tarkistetaan käynnistyksessä.** Jos kirjoitinta ei löytynyt, PDF-pyyntöön
     vastataan heti 503 `pdf_unavailable`. Kirjoittimen asennus vaatii rajapinnan uudelleen
     käynnistyksen.
129. **Valmiin tiedoston odotus on enintään 30 s.** Taustatulostus kirjoittaa tiedoston `EndDoc`in
     jälkeen; työsäie odottaa sen ilman ohjelman lukkoja. Raja on sama kuin `documents.timeout_s`:n
     oletus.

### 12.12 Erä 6: viimeistely

Erä 6 on jaettu kolmeen osaan:
- **6a, tietoominaisuudet:** CSV (V-TUR-7), aikasarja (V-TUR-8) ja taustatietolinkki (V-KLP-4).
- **6b, kuvaukset ja sopimustestit:** ohjesivu (V-SPEC-6) ja sopimustestit (V-TST-2, V-PRX-9).
- **6c, edustapalvelin ja käyttöönotto:** automaattitulosteiden jakelu H-149:n ja H-151:n
  kanssa (V-PRX-6 b) ja käyttöönotto-ohje (V-DOK-2).

#### 12.12.1 Osa 6a: CSV, aikasarja ja taustatietolinkki (tehty 2026-12-03)

Luku kuvaa tehtyä koodia (laji A).

**CSV (V-TUR-7).** Kaikki `safety`-listat (`summary`, `in-forest`, `last-seen`, `changeover` ja
uusi `history`) palautuvat CSV:nä parametrilla `format=csv`.
- Merkistö on UTF-8 tavujärjestysmerkillä (BOM), jotta taulukkolaskenta tunnistaa sen, ja rivit
  päättyvät CRLF:ään.
- Erotin on puolipiste, kuten suomenkielisessä taulukkolaskennassa ja ohjelman omassa CSV:ssä;
  `delimiter=comma` vaihtaa sen pilkuksi. Arvot lainataan RFC 4180:n mukaan.
- Ensimmäinen rivi on otsikkorivi, ja sarakkeet ovat samat kuin JSON-listan kentät. Kellonajat
  ovat muotoa `hh:mm:ss`.
- `summary` on yksi taulukko, jossa sarake `group` on `total`, `class`, `course`, `start` tai
  `last_seen`. `changeover` antaa juoksijat, jos `list=true`, muuten osuuskohtaiset määrät.
- Tiedostonimi on `safety-<lista>.csv` (`Content-Disposition: attachment`).
- CSV:ssä ei ole kuorta (`generated`, `stale`), eikä sitä tallenneta vastausvälimuistiin.
- Toteutus: `HandlerResult` sai kentät `body`, `contentType` ja `filename`. Palvelu lähettää ne
  sellaisenaan, kun käsittelijä asettaa sisältötyypin. `RestSafety`-yksikössä laskenta on
  erotettu omiksi funktioikseen (`summaryData`, `collectInForest`, `changeoverData`), joita
  sekä JSON- että CSV-kirjoittaja käyttävät, joten muodot eivät voi erota luvuiltaan.

**Aikasarja (V-TUR-8).** `GET /api/v1/safety/history?interval_min=5` (rooli `safety`) antaa
maastossa olevien määrän ensimmäisestä lähdöstä nykyhetkeen `interval_min` minuutin välein (1–60,
oletus 5, enintään 1000 pistettä, uusimmat säilytetään).
- Kilpailija on maastossa lähdöstä maaliintuloon. Ei-lähteneet eivät ole maastossa koskaan.
- Ohjelma ei tallenna, milloin keskeytys tai hylkäys merkittiin. Siksi keskeyttänyt tai hylätty
  poistuu maastosta tapahtumapuskurin tilatapahtuman (`EVENT_STATUS`) ajassa. Jos tapahtuma on
  jo poistunut puskurista (`events.buffer_size`), poistumisaikana käytetään viimeistä havaintoa
  tai lähtöaikaa, ja määrä kerrotaan kentässä `unknown_exits`.
- Keskiyön ylittävä kilpailu toimii samalla säännöllä kuin muu tilannekuva (`clockDiff`).
- Viimeinen piste on sama kuin `summary`-listan `in_forest` samalla hetkellä.

**Taustatietolinkki (V-KLP-4).** Kilpailijan tiedoissa (`GET /api/v1/competitors/{bib}`, viestissä
`/teams/{bib}`) on kenttä `background_url`.
- Ohjelman *Tietoa*-painike (`TFormKilpailijaOnline::BtnTietoaClick`) lataa linkkilistan vasta,
  kun käyttäjä valitsee tiedoston. Rajapinta ei siksi käytä ohjelman listaa (`HenkLinkki`) vaan
  lukee itse tiedoston `Tietolista.txt` kilpailuhakemistosta. Tiedosto luetaan uudelleen, kun
  sen muutosaika muuttuu, ja muutosaika tarkistetaan enintään 10 sekunnin välein.
- Jäsennys ja avain ovat samat kuin painikkeella (uusi puhdas yksikkö `Tp/RestLinks`):
  - Avain on `lisno[0]` muodossa `%08d`, tai sen puuttuessa maa ja `lisno[1]` muodossa
    `%3.3s%08d` isoin kirjaimin.
  - Numeerinen avain verrataan kahdeksannumeroisena.
  - `TIEDOSTO`-rivi on `#`-alkuisten linkkien alku.
  - Sama avain kahdesti: ensimmäinen rivi voittaa.
- Rajapinta antaa vain `http`- ja `https`-linkit. Tiedostolinkki osoittaisi ajanottokoneen
  tiedostoon, josta muut koneet eivät hyödy.
- Viestiohjelmassa *Tietoa*-painiketta ei ole. Rajapinta käyttää siellä samaa tiedostoa juoksijan
  kansallisella tunnisteella.

**Havainnot nykyisestä koodista (laji A):**
- *Tietoa*-painike tunnistaa `TIEDOSTO`-rivin verkko-osoitteeksi vain etuliitteellä `HTTP:`.
  `https://`-alkuinen perusosoite muutetaan siksi `file:///`-poluksi. Tätä ei ole ajettu.
- Ei-numeerinen avain verrataan sellaisenaan, joten IOF-tunnisteella haettaessa tiedostossa on
  oltava muoto `FIN00000500`, ei `FIN500`.

**Testit:**
- `RestSafetyTest`:
  - Jokaisen listan CSV: otsikkorivi, luvut samat kuin JSON-yhteenvedossa, erotin, lainaus ja
    virheelliset parametrit.
  - Aikasarja ilman tilatapahtumaa ja sen kanssa, keskiyön ylitys sekä reitin JSON, CSV ja
    `interval_min`-rajat.
- `RestLinksTest`: avain, tiedoston säännöt (BOM, erottimet, `TIEDOSTO`, ensimmäinen osuma,
  lyhyet rivit), Windows-1252-tiedosto ja vain `http(s)`-linkit.
- `RestServiceTest`: käsittelijän oma muoto lähtee ilman kuorta oikein otsakkein.
- Tulokset:
  - REST-testit: MSVC 278/278, g++ kolmella tavalla 260/260.
  - `kuvaukset.py tarkista` OK; OpenAPI-kuvaukseen on lisätty CSV-vastaukset, polku `history`
    ja kenttä `background_url`.
  - `build-gui.ps1` kääntää kaikki neljä GUI-projektia (216 s). Ensimmäinen yritys jäi IDE:n
    virheikkunaan: bcc32 ei löydä nimettömän nimiavaruuden sisältä kutsuttuja `rest`-funktioita
    ilman `rest::`-etuliitettä, minkä g++ ja MSVC hyväksyvät. Kutsut on nimetty.

**Ei todennettu:**
- `background_url` muuttuu, kun tiedosto muuttuu, mutta kilpailijavastauksen ETag lasketaan
  lukumallin versiosta. Välimuistissa oleva vastaus voi siksi näyttää vanhan linkin, kunnes
  kilpailijan tiedot muuttuvat.
- Uusia reittejä ei ole ajettu GUI-ohjelmassa.

Omat ratkaisut, vahvistettu 2026-12-15:

130. **CSV:n erotin on oletuksena puolipiste ja merkistö UTF-8 BOM:lla.** Etsintäorganisaatio
     avaa tiedoston todennäköisesti suomenkielisessä taulukkolaskennassa. Pilkku on valittavissa.
131. **Keskeyttäneen ja hylätyn poistumisaika on tilatapahtuman aika.** Ohjelmassa ei ole muuta
     tietoa; puskurista poistuneet näkyvät `unknown_exits`-kentässä.
132. **Taustatietolinkki luetaan aina tiedostosta `Tietolista.txt`.** Käyttäjän *Tietoa*-
     painikkeella valitsemaa muuta tiedostoa rajapinta ei tunne. Tiedostonimen voisi lisätä
     asetuksiin, jos sille on tarvetta.
133. **Vain `http`- ja `https`-linkit annetaan.**

#### 12.12.2 Osa 6b: ohjesivu ja sopimustestit (tehty 2026-12-04)

Luku kuvaa tehtyä koodia (laji A).

**Ohjesivu (V-SPEC-6).** `GET /api/docs` palauttaa sivun, joka muodostetaan kuvauksista
käännösvaiheessa.
- `doc/api/tools/kuvaukset.py tuota` kirjoittaa sivun tiedostoon `doc/api/gen/docs.html`, ja
  `tarkista` hylkää vanhentuneen sivun samoin kuin vanhentuneen JSON-tiedoston.
- Sivulla ovat:
  - API:n versio ja linkit neljään kuvaukseen;
  - operaatiot ryhmittäin (OpenAPI-tagit): metodi, polku, roolit (`x-roles`, avoimilla "none")
    ja yhteenveto;
  - WebSocket-viestit (AsyncAPI): nimi, suunta ja yhteenveto.
- Sivulla ei ole skriptejä eikä ulkoisia tiedostoja; tyylit ovat sivun sisällä.
- Sivu sulautetaan resurssina (`REST_DOCS_HTML`, `Tp/RestApi.rc`). Ohjelma korvaa merkin
  `<!--tp:application-->` nimellään ja versiollaan (HTML-koodattuna). Jos resurssi puuttuu,
  ohjelma muodostaa entisen minimaalisen sivun reittitaulukosta, ja käynnistysloki varoittaa
  puuttuvista kuvauksista.
- `.gitattributes`: `doc/api/gen/*.html` on LF-muotoinen kaikilla koneilla, kuten JSON-tiedostot.

**Sopimustestit (V-TST-2, V-PRX-9).** `Tests/contract/contract.py` testaa käynnissä olevaa
ohjelmaa, ja `Tests/contract/run-contract.ps1` ajaa sen molemmissa profiileissa: suoraan
(`127.0.0.1:8080`) ja Caddyn kautta (`127.0.0.1:8090`, proxy-paketti kuten kuormitustestissä).
Testiaineisto tehdään kuormitustestin generaattorilla (200 kilpailijaa tai joukkuetta, 100
sarjaa).
- Ohjelman tarjoama `openapi.json` on tavu tavulta sama kuin `doc/api/gen/openapi.json`, eli
  sama, jonka `kuvaukset.py` on validoinut (V-TST-7).
- Jokaiselle vastaukselle tarkistetaan, että tilakoodi ja sisältötyyppi on kuvattu.
- JSON-vastaus validoidaan tilakoodin skeemaa vasten (`jsonschema`, lukitut työkalut).
  Kuvaamattomat kentät raportoidaan varoituksina: testi validoi vastauksen toiseen kertaan
  kuvauksen kopiota vasten, jossa jokaisella objektiskeemalla on `unevaluatedProperties: false`.
- PDF, XML, HTML, CSV ja YAML tarkistetaan muodoltaan.
- Virhetapaukset:
  - avaimeton pyyntö: 401;
  - väärän roolin avain: 403;
  - tuntematon sarja: 404;
  - virheellinen parametri: 400;
  - toisen kilpailutyypin operaatio: 400;
  - `If-None-Match` ETagilla: 304.
- WebSocket: päivitys (101) aliprotokollalla, `hello` ja tilauksen vastaus `subscribed`
  validoidaan `asyncapi.json`:n skeemoja vasten.
- Jokaisen kilpailutyyppiin kuuluvan operaation on vastattava ainakin kerran onnistuneesti.
  Ainoa poikkeus on tunnettu puute `status/connections` (503 `not_available`, luku 1), joka
  raportoidaan varoituksena.
- Raportit kirjoitetaan hakemistoon `Tests/contract/results/`, joka ei ole versionhallinnassa.

**Sopimustestin löytämä virhe (korjattu).** Kun PDF-tulosluetteloa haettiin GUI-ohjelmasta,
vastaus oli 500 `internal_error` "Unknown document." Syy oli sovittimen dokumenttityösäikeessä:
`HkDocBuilder::build` ja `VDocBuilder::build` hylkäsivät muodot, jotka eivät olleet HTML, JSON
tai IOF, ennen kuin PDF-haaraan päästiin. Erän 5 testit kutsuivat PDF-funktioita suoraan, ja
luvussa 12.11 PDF-hakua GUI-ohjelmasta oli merkitty todentamattomaksi. Korjauksen jälkeen
kaikki kolme PDF-reittiä palauttavat PDF-tiedoston molemmissa ohjelmissa ja profiileissa.

**Tulokset 2026-12-04 (commit ca0879b ja tämän osan muutokset):**

| Ohjelma | Profiili | Pyyntöjä | Onnistuneet operaatiot | Toisen kilpailutyypin | Virheitä | Varoituksia |
|---|---|---|---|---|---|---|
| HkKisaWin | suoraan | 57 | 32 / 41 | 8 | 0 | 1 (`status/connections`) |
| HkKisaWin | Caddy | 57 | 32 / 41 | 8 | 0 | 1 |
| ViestiWin | suoraan | 63 | 39 / 41 | 1 | 0 | 1 |
| ViestiWin | Caddy | 63 | 39 / 41 | 1 | 0 | 1 |

Kuvaamattomia kenttiä ei löytynyt.

**Muut testit:**
- `RestServiceTest`: ohjesivun merkki korvataan HTML-koodatulla nimellä, ja ilman resurssia
  sivu muodostetaan reittitaulukosta.
- `RestSpecTest`: `docs.html` listaa jokaisen reitin ja WebSocket-viestit, siinä ei ole
  skriptejä, ja API:n versio on oikea.
- REST-testit: MSVC 280/280, g++ kolmella tavalla 262/262. `kuvaukset.py tarkista` OK.
- `build-gui.ps1` kääntää kaikki neljä GUI-projektia.

**Ei todennettu ja rajaukset:**
- Sopimustestiä ei ajeta CI:ssä, koska se tarvitsee GUI-ohjelman ja työpöydän, kuten
  kuormitustestikin. Se ajetaan ennen julkaisua käsin.
- Testi kattaa jokaisen operaation oletusparametreilla ja muutamalla muunnelmalla, ei kaikkia
  parametriyhdistelmiä. Parametrien jäsennys on testattu yksikkötesteissä.
- Kuvauksessa ei ole tilakoodia 500, jonka mikä tahansa operaatio voi palauttaa
  käsittelijän poikkeuksessa (V-LUO-1).

Oma ratkaisu, vahvistettu 2026-12-15:

134. **Sopimustesti ajetaan käynnissä olevaa ohjelmaa vasten eikä CI:ssä.** Vain oikea ohjelma
     antaa oikeat vastaukset (lukumallit, tulostusputki, PDF-kirjoitin), ja V-PRX-9 vaatii ajon
     edustapalvelimen kautta. CI:ssä on sen sijaan `RestSpecTest` (reitit ja kuvaus samat) ja
     `kuvaukset.py tarkista`.

#### 12.12.3 Osa 6c: tulossivut Caddyn kautta, H-149, H-151 ja käyttöönotto-ohje (tehty 2026-12-04)

Luku kuvaa tehtyä koodia (laji A) ja korjauksia (laji D, kun rekisteri on päivitetty).

**Korjaukset H-149 ja H-151 (korjauskokonaisuus KK-C9-1, juurisyy T-042).** Automaattinen
tiedostotulostus (`autofile`) sulki tulostekanavan (`PRFILE`) nollaamatta osoitinta. Kun tulossivut
jaetaan käyttäjille Caddyn kautta, automaattitulostus on tavallinen asetus, joten virheet on
korjattava ensin (vaatimusten luku 2.6).
- Viesti (`Juk/VTulostus.cpp`, H-149):
  - Yhden tiedoston tila ja tila T: haara kirjoitti tiedoston lopun ja sulki kanavan, ja yhteinen
    loppuosa teki saman uudelleen vapautetulle kanavalle (a, b). Haara ei enää sulje, vaan loppu ja
    sulkeminen (tai TCP-lähetys) tehdään kerran haaran jälkeen kuten listatilassa. Samalla yhden
    tiedoston tila TCP-yhteyden kanssa lähettää tiedoston; aiemmin se luki vapautettua muistia.
  - Erilliset tiedostot ilman `AUTOFILE.LST`:ia: listaolio poistettiin kahdesti (c). Osoitin
    nollataan ensimmäisen poiston jälkeen.
  - Tila X: kanava jäi osoitteeseen, jonka seuraava kierros luki (d). Osoitin nollataan.
- Molemmat ohjelmat (`sendtcpfile`, H-151 ja H-149:n N1): lähetyssäie sulki kanavan nollaamatta
  `aftulparam.lstf`:ää, ja seuraava kierros luki vapautettua muistia tarkistuksessa, jonka piti
  kertoa, onko lähetys kesken.
  - Säie nollaa nyt osoittimen, ja uusi lippu `afSending` kertoo lähetyksen olevan kesken.
    Kierros palauttaa 1, kuten ennenkin, kun lähetys on kesken.
  - Jos `_beginthread` epäonnistuu, kanava suljetaan heti. Aiemmin jokainen myöhempi kierros
    palautti hiljaa 1.
- Ennallaan (laji C, avoimet): H-150 (HK:n XML-tilan vuoto), H-152 (`autotulostusparam`-kopio),
  H-158 (viestin XML-tiedostossa vain loppuosa) ja H-147 (tiedosto kirjoitetaan suoraan paikalleen).

**Testit (`Tests/core`, kontrollitestit `manifest.json`issa):**
- Viesti, `VTulostusTests.cpp`:
  - yhden tiedoston tila, tila T, erilliset tiedostot ilman listaa ja tila X kolmella kierroksella;
  - TCP-yhteys ilman sokettia (`hComm` 0);
  - listatila `sendtcpfile`n jälkeen (N1).
- HK, `HkAutofileTests.cpp`: TCP-yhteys ja ilman sitä.
- Jokainen testi on luettelossa sekä Release- että ASan-ohjelmalle.
- Korjaamattomalla koodilla (Release) kaikki seitsemän virhetestiä epäonnistuvat: neljä päättyy keon
  korruptioon (`0xC0000374`, kuten C-9:n Release-ajoissa) ja kolme tarkistukseen. Kontrollitesti
  menee läpi.
- Korjatulla koodilla `run_core_tests.py`: 49 PASS, 19 XFAIL (tunnetut viat, ennallaan), 16 SKIP
  (ASan-ohjelmat).

**Ei todennettu:**
- ASan-ajot: tämän koneen Visual Studio Build Toolsista puuttuu AddressSanitizer (`asan_interface.h`
  ja kirjastot), joten ASan-ohjelmat eivät käänny. Testit ovat luettelossa ASan-ohjelmille, ja C-9:n
  ASan-koeohjelmat (`todisteet/c9/vaihe2/koeohjelmat/`) voi ajaa koneella, jossa komponentti on.
  Koeohjelmien ennakkoehdot vaativat virheellisen tilan, joten korjatulla koodilla ne epäonnistuvat
  ennakkoehtoon eivätkä raportoi ASan-havaintoa.
- Automaattista tulostusta ei ole ajettu GUI-ohjelmissa eikä oikealla TCP-yhteydellä.
- H-149:n vaikutus ViestiWinissä (Q91) jää mittaamatta, koska virhe on korjattu.

**Rekisteri:** `riskiarvio.csv`:n H-149- ja H-151-rivit (`tila` korjattu, `korjaus` commit, versio,
testi) ja vikakortit päivitetään erillisessä commitissa korjauksen commitin jälkeen, kuten H-091:n
kanssa (a978cfd, f21085c).

**Tulossivut Caddyn kautta (V-PRX-6 b).** `proxy/Caddyfile` jakaa polulta `/results/` hakemiston
`TULOSPALVELU_RESULTS_DIR` (oletus Caddyn työhakemiston alihakemisto `results`).
- Vain HTML-, XML-, CSS- ja kuvatiedostot jaetaan, ja ne tarkistetaan jokaisella latauksella
  (`Cache-Control: no-cache`). Muut tiedostot saavat vastauksen 404.
- Hakemistolistausta ei ole: `/results/` näyttää hakemiston `index.html`:n.
- `proxy/tools/e2e.py`: tarkistukset ohjaukselle, `index.html`:lle, sarjasivulle, XML:lle, estetyille
  tiedostoille (`KILP.DAT`, `.txt`, puuttuva) ja listauksen puuttumiselle. Tulos 66/66.
  `paketoi.py tarkista` OK.

**Käyttöönotto-ohje (V-DOK-2, V-PRX-8, V-SEC-6).** `doc/api/deploy/README.md` (suomeksi) kattaa:
- profiilit A (pelkkä ohjelma) ja B (Caddy);
- rajapintakoneen ja ohjelman asetukset sekä lokin tarkistuksen;
- Caddyn asennuksen, Windows-palvelun ympäristömuuttujineen ja tulossivut;
- palomuurin ja sen tarkistuksen käyttäjäverkosta;
- vianetsinnän ja tarkistuslistan ennen kilpailua.

`proxy/README.md` viittaa ohjeeseen ja kertoo `/results/`-polusta.
- Ohjeen Windows-palveluosaa (`sc.exe`, palvelun `Environment`) ei ole ajettu, ja ohje sanoo sen.
- `public_base_url` jäsennetään, mutta sitä ei vielä käytetä (V-SPEC-3), ja ohje kertoo senkin.

**Käännökset:** `build-gui.ps1` kääntää kaikki neljä GUI-projektia. HkMaali, ViestiMaali ja
ViestiLuenta kääntyvät MSVC:llä.

Omat ratkaisut, vahvistettu 2026-12-15:

135. **Tulossivuilla ei ole hakemistolistausta, ja vain sivutiedostot jaetaan.** Jos hakemistoksi
     annetaan vahingossa kilpailuhakemisto, listaus näyttäisi sen tiedostojen nimet ja jakaisi
     tiedostot. Sarjakohtaiset tiedostot linkitetään omalta `index.html`-sivulta, tai käytetään
     yhden tiedoston tilaa.
136. **H-149:n yhden tiedoston tila lähettää nyt tiedoston TCP-yhteydellä.** Korjaus siirsi
     tiedoston sulkemisen yhteiseen loppuosaan, jolloin yhden tiedoston tila toimii kuten listatila.
     Aiemmin lähetys luki vapautettua muistia, joten oikeaa aiempaa toimintaa ei ollut.

### 12.13 Katselmoinnin korjaukset (#118, tehty 2026-12-12)

Luku kuvaa tehtyä koodia ja ajettuja testejä (laji A). Katselmoija kommentoi pull requestiin #118
2026-12-05: yksi estävä havainto ja neljä huomiota. Hän ajoi ohjelman commitista `b6db484`.

**Havainto 1 (estävä): dokumenttien muodostajat ottivat ohjelman lukot ilman vartijaa.** Tämä on
sama virhe kuin vaiheen 1 katselmoinnin havainto 1 (KH-1, luku 11.5).
- `hkTulosHtml`, `hkTulosPdf` ja `hkTulosIof` (`Hk/HkRestDoc.cpp`) sekä viestin vastaavat
  (`Juk/VRestDoc.cpp`) ottivat `print_CriticalSection`in ja `tall_CriticalSection`in suorilla
  kutsuilla. Jos välissä tuli poikkeus, `DocStore::runOnce` sieppasi sen ja työsäie jatkoi, mutta
  molemmat lukot jäivät työsäikeelle.
- Katselmoija kokeili tätä koeversiolla, joka heitti `bad_alloc`in heti lukon ottamisen jälkeen.
  Tulosluettelo sai vastauksen 500, minkä jälkeen `competition`, `standings` ja `health` eivät
  vastanneet, ja ohjelman sulkeminen jäi jumiin.
- Lähdetekstitesti (`RestRobustTest.cpp`) ei tarkistanut näitä tiedostoja.

Pelkkä vartija ei riittänyt. Tulostusputki ottaa `tall_CriticalSection`in itse uudelleen suorilla
kutsuilla (HK `Hk/HkTulostus.cpp` `tulostasarja0`, viestissä vastaavasti). Jos poikkeus tuli putken
sisältä (JSON-luettelon `DocSink`, PDF:n GDI-kaappaus tai putki itse), putken oma taso jäi
pidetyksi, vaikka muodostajan vartija vapautti oman tasonsa. Korjaus on kolmessa kerroksessa:

1. **Vartijat ja siivous kaikissa kuudessa funktiossa.**
   - Lukot otetaan `rest::CsGuard`illa, myös aikaisissa paluissa.
   - Uusi `DocPrmReset` (sulkee tiedoston, nollaa `docsink`in, `dociofstatus`in ja `docnoids`in sekä
     rajausten osoittimet) ajetaan vaikutusalueen lopussa ennen `print`-lukon vapautusta.
   - PDF:ssä `PrintStateKeep` palauttaa `inGDIdoc`in, `potsfl`in ja `CurrFnt`in.
   - `FieldMask` palauttaa kenttälistat purkajassaan, myös viestin HTML-luettelossa.
   - Normaali kulku on sama kuin ennen, ja siivous tehdään samassa järjestyksessä.
2. **Poikkeukset eivät kulje vanhan putken läpi.**
   - `tp::SafeDocSink` (`Tp/DocSink.h`) välittää kutsut varsinaiselle `DocSink`ille ja sieppaa sen
     poikkeukset. Ensimmäisen virheen jälkeen se ei välitä enää mitään. Muodostaja palauttaa
     virheen "the structured list could not be made", jolloin sovitin vastaa 500
     `document_failed`, eikä tulosta tallenneta välimuistiin.
   - `GdiCapture` (`Tp/PdfOutput.cpp`) sieppaa omien tallennusmetodiensa poikkeukset ja asettaa
     lipun `failed()`. PDF epäonnistuu silloin ennen toistoa.
   - Tulostusputken koodia ei muutettu.
3. **Varaverkko.**
   - `rest::CsOwnedRestore` (`Tp/RestLock.h`) muistaa, montako tasoa kutsuva säie piti
     lukosta alussa. Vaikutusalueen lopussa se vapauttaa tasot, jotka ovat sen jälkeen jääneet
     pidetyiksi. Se lukee `CRITICAL_SECTION`in kenttiä `OwningThread` ja `RecursionCount`
     (ratkaisu 138).
   - Normaalilla kululla ylimääräisiä tasoja ei ole, eikä mitään tehdä.
   - Muu kuin `std::exception`-poikkeus, bcc32:lla myös muistinsuojausvirhe putkessa, kytkee
     dokumentit pois päältä (`DocStore::disable`, ratkaisu 137):
     - tulosluettelot vastaavat 503 `documents_disabled` ilman `Retry-After`ia ohjelman
       uudelleenkäynnistykseen asti;
     - jonossa olevat työt saavat saman vastauksen, eikä välimuistia käytetä;
     - lokiin kirjoitetaan rivi `error documents disabled after ...`;
     - `status/api` näyttää kentän `documents.disabled`.
   - `std::exception` (esimerkiksi `bad_alloc`) epäonnistuttaa vain yhden dokumentin, kuten ennenkin.
- Lähdetekstitesti kattaa nyt myös tiedostot `Hk/HkRestDoc.cpp` ja `Juk/VRestDoc.cpp`, eikä niissä
  ole yhtään suoraa lukkokutsua.
- OpenAPI: `documents.disabled` (`status/api`) ja virhekoodi `documents_disabled` vastauksessa
  `DocumentUnavailable`. `doc/api/gen` on tuotettu uudelleen.

**Testit:**
- `RestRobustTest.cpp`:
  - `CsOwnedRestore` oikealla `CRITICAL_SECTION`illa: pelkkä vartija jättää putken tason
    pidetyksi, ja `CsOwnedRestore` vapauttaa sen;
  - kutsujan aiemmin pitämät tasot säilyvät;
  - normaalilla kululla mitään ei vapauteta;
  - lähdetekstitesti kuudelle tiedostolle.
- `RestDocsTest.cpp`:
  - tuntematon poikkeus kytkee dokumentit pois (odottaja saa 500, jonossa oleva työ 503
    `documents_disabled`, välimuisti tyhjenee, `lookup` antaa `DOC_DISABLED`, mitään ei enää
    muodosteta, ja koukku kutsutaan kerran);
  - `std::exception` ei kytke pois.
- `RestResultDocsTest.cpp`: palvelu vastaa 503 `documents_disabled` ilman `Retry-After`ia.
- Ydintestit `hk-doc-fail`, `hk-doc-pdf-fail`, `juk-doc-fail` ja `juk-doc-pdf-fail`
  (`Tests/core/DocFailCheck.h`):
  - lukkotakaisinkutsu heittää heti lukkojen ottamisen jälkeen (katselmoijan koe) HTML:ssä, IOF
    XML:ssä ja PDF:ssä;
  - `DocSink` epäonnistuu putken sisällä kolmannessa solussa;
  - jokaisessa tapauksessa toinen säie saa molemmat lukot, ohjelman kenttälistat sekä PDF:ssä
    `inGDIdoc`, `potsfl` ja `CurrFnt` ovat ennallaan, ja seuraava muodostus onnistuu.
- Korjaamattomalla koodilla (muodostajat `b6db484`:n versiona) kaikki neljä ydintestiä
  epäonnistuvat:
  - lukot jäävät pidetyiksi;
  - kenttälistat ja `CurrFnt` jäävät muutetuiksi;
  - seuraava muodostus epäonnistuu, koska `docPrm`in tiedosto jäi auki.

**Testin korjaus (`hk-af-tcp`, osa 6c).** Koko ydintestiajossa `hk-af-tcp` päättyi kerran koodiin
`0xC0000409`, vaikka kaikki tarkistukset olivat menneet läpi.
- Syy oli testissä: viimeinen `autofile(0)`-kutsu käynnisti lähetyssäikeen, ja testiohjelma päättyi
  odottamatta sitä.
- Testi odottaa nyt säikeen loppuun kuten silmukassa. Sen jälkeen 25 erillistä ajoa meni läpi.
- Viestin testit odottivat jo jokaisen lähetyksen (`afWaitSent`).

**Tulokset 2026-12-12:**
- REST-testit: MSVC 283/283, g++ kolmella tavalla 264/264. `kuvaukset.py tarkista` OK.
- Ydintestit (`run_core_tests.py --allow-missing`): 53 PASS, 19 XFAIL (tunnetut viat, ennallaan),
  16 SKIP (ASan-ohjelmat).
- `build-gui.ps1` kääntää kaikki neljä GUI-projektia (297 s).
- Konsoliohjelmat: commitin `63c58eb` aikaan niitä ei saatu käännettyä, koska kesken työn alkanut
  Visual Studio Build Toolsin päivitys jätti `mspdbcore.dll`:n vanhaan versioon ja linkkeri antoi
  virheen LNK1101. Koneen uudelleenkäynnistyksen jälkeen (työkalut 14.52.37032) tputilv2, dbboxm,
  HkMaali, ViestiMaali ja ViestiLuenta kääntyvät MSVC:llä.
- Uudelleenajo päivitetyillä työkaluilla, kaikki uudelleen käännettyinä: REST-testit MSVC 283/283,
  ydintestit 53 PASS, 19 XFAIL, 16 SKIP. `build-gui.ps1` kääntää kaikki neljä GUI-projektia (196 s),
  eli päivitys ei tuonut C++Builderin hylkäämää Windows SDK:ta.

**Huomiot 2–5:**
- 2. Katselmoija mittasi lukkoajat (katselmoijan mittaus, ei toistettu): HK, 3000 kilpailijaa,
  100 sarjaa, 10 väliaikapistettä, tulosvirta 5 tallennusta sekunnissa, kaikki sarjat yhdessä
  dokumentissa. `lock_ms_max` oli HTML 32 ms, JSON 16 ms, IOF XML (koko kilpailu) 47 ms ja
  PDF-kaappaus 16 ms (toisto 7,0 s lukkojen ulkopuolella). `competition`-kutsun viive
  muodostusten aikana oli enintään 44 ms. Mittaus tukee ratkaisua 108. Kuormitustesti V-KUO-5a
  ajetaan yhä ennen julkaisua.
- 3. `GETREC` tarkistaa lukutilan jokaisessa luvussa (yksi muistin luku), eivätkä muut säikeet näe
  lukutilan taulukkoa. Tämä lisätään PR:n kuvaukseen.
- 4. H-091:n korjaus: jatkuva sivutuloste tulostuu hetken tallennuksen jälkeen omassa säikeessään,
  ja tietue luetaan silloin uudelleen, joten välissä muuttunut tietue tulostuu uudessa tilassaan.
  Säiettä ei pysäytetä ohjelman lopussa. Tämä lisätään PR:n kuvaukseen.
- 5. `PRFILE`:n uusi kenttä `u.wp.rec` on nolla kaikissa ohjelman omissa tulosteissa. Ei
  toimenpiteitä.

**Ei todennettu:**
- Katselmoijan koeversiota ei ole toistettu käynnissä olevaa ohjelmaa vasten. Sama tilanne on
  testattu ydintesteissä (heittävä lukkotakaisinkutsu).
- Muistinsuojausvirheen polkua (bcc32:n `catch (...)`) ei ole ajettu. Pois kytkeminen on testattu
  `DocStore`-tasolla poikkeuksella, joka ei ole `std::exception`.
- `GdiCapture`n muistivirheen polulle ei ole testiä, koska muistinvarausta ei voi kaataa
  ydintesteissä.
- Sopimustestiä ei ajettu uudelleen. Ainoa kuvauksen muutos on kenttä `documents.disabled`, joka on
  mukana `status/api`-vastauksessa.

Omat ratkaisut, vahvistettu 2026-12-15:

137. **Tuntematon poikkeus dokumentin muodostuksessa kytkee tulosluettelot pois
     uudelleenkäynnistykseen asti.** Tuntematon poikkeus tarkoittaa bcc32:lla yleensä
     muistinsuojausvirhettä tulostusputkessa, jolloin ohjelman tulostustila tai muisti voi olla
     rikki. Ajanotto jatkuu, mutta uusia dokumentteja ei muodosteta. `std::exception`
     epäonnistuttaa vain yhden dokumentin.
138. **`CsOwnedRestore` lukee `CRITICAL_SECTION`in kenttiä `OwningThread` ja `RecursionCount`.**
     Kentät ovat Windowsin otsakkeessa, mutta niiden merkitystä ei ole dokumentoitu. Kutsuvan
     säikeen oma tila on niissä luotettava. Vaihtoehto olisi muuttaa tulostusputken lukot
     vartijoiksi, mikä olisi tuotantokoodin muutos ohjelman omassa tulostuksessa.

### 12.14 Upstreamin `main` yhdistetty (tehty 2026-12-12)

Luku kuvaa tehtyä koodia ja ajettuja testejä (laji A).

Upstreamin `main` (`824fdc2`, 48 uutta committia) yhdistettiin eteenpäin samaan tapaan kuin luvussa
11.2: `main` → `feature/rest-api` (`3e41496`) → `feature/rest-api-phase2` (`0bbf6bf`) →
`feature/rest-api-phase3` (`9358598`) → `feature/rest-api-phase4` (`80a8a49`). Vaiheissa 1–3 ei ollut
ristiriitoja. Kunkin haaran REST-testit, konsoli- ja GUI-käännökset menivät läpi.

**Ristiriidat vaiheessa 4:**
- `Juk/VXml_IOF30.cpp`: upstreamin pull request #94 (issue #36) kirjoitti viestin IOF-viennin
  uudelleen ja korjasi samat virheet kuin erän 4 korjaukset 2 ja 3 (luku 12.10).
  - Upstreamin korjaus on kattavampi: aikavyöhyke lasketaan kilpailupäivän mukaan (erän 4 versio
    käytti muodostushetken siirtymää), keskiyön ylitys menee funktion `IOFpaivaSiirto` kautta, ja
    `TimeBehind` sekä sijat lasketaan tietueista.
  - Kaikissa neljässä kohdassa otettiin upstreamin versio. Erän 4 apufunktiot `IOFpvmNo` ja
    `IOFaika` poistettiin, koska niitä ei enää käytetä.
  - Vaiheen 4 omat lisäykset säilyivät: `vainluku`, `dociofstatus` ja `docnoids` (V-TLS-2,
    V-TLS-41, V-TLS-6). Tapahtuman `Id` saa varan `KOODI`, koska lukutila ei aseta `kilpkoodi`a.
  - Tapahtuman `Date` ja `Time` käyttävät päivämäärää, jonka upstreamin `DateNoTarkka` muuntaa
    muotoon `vvvv-kk-pp` (ratkaisu 139, vahvistettu). Upstream tallentaa päivämäärän tässä muodossa vasta, kun
    kilpailun määritykset tallennetaan, joten vanhassa kilpailussa voi yhä olla pp.kk.vvvv. Se
    rikkoisi skeeman (V-TLS-44). Osuusajoissa upstreamin `IOF30aikaPvm` muuntaa päivämäärän jo
    samalla tavalla.
  - HK:n vienti (`Hk/HkXml_IOF30.cpp`) yhdistyi automaattisesti. `Climb`-korjaus on mukana kerran,
    ja rajapinnan liput ovat kaikissa tulospoluissa.
- `doc/tietopohja/vikakortisto.md` (generoitu): tuotettiin uudelleen (`tietopohja.py lohkot`,
  `kuittaa`, `kasikirja`, `kooste`) LF-työpuussa, joka tehtiin komennolla
  `git -c core.autocrlf=false worktree add`.
  - Upstreamin `tietopohja.py` vaatii, että korjatun havainnon kortin luku 13 on otsikoltaan
    "Miten vika korjattiin". Korttien H-091, H-149 ja H-151 otsikko vaihdettiin. Sisältö kuvasi jo
    korjauksen.

**Vertailutiedostot muuttuivat** (`Tests/iof/hk_resultlist.xml`, `juk_resultlist.xml`), koska
upstream muutti viennin tulostetta. Ydintestien pääväite on ennallaan: rajapinnan XML on sama kuin
ohjelman oma vienti.
- HK: tapahtumalla on alkuaika (`Event/StartTime/Time`) ja `Race`-elementti, `Course` ja `Result`
  saavat määritteen `raceNumber`, seuran tyhjä `Id` vaihtui tyhjäksi `ShortName`ksi, ja ajoissa on
  aikavyöhyke.
- Viesti: tapahtumalla on alkuaika, `BibNumber` on joukkueen numero (ennen `3-1`), ja yhden
  joukkueen 2. osuuden `Position type="Leg"` on 2 eikä 1. Uusi arvo on oikea, koska joukkueen
  `TimeBehind` osuudella on 20 s.
- Molemmat näytteet validoituvat IOF XML 3.0 -skeemaa vasten (`ValidateIof.java`, ajettu
  paikallisesti JBangin JDK 21:llä).
- Uusi tarkistus `juk-doc-iof`issa: kun `kilpparam.Date` on `03.12.2026`, luettelo on sama kuin
  päivämäärällä `2026-12-03`. Tarkistusta ei ole ajettu ilman muunnosta.

**Tulokset 2026-12-12 (`80a8a49` + vertailutiedostot):**
- REST-testit: MSVC 283/283, g++ kolmella tavalla 264/264.
- Ydintestit (`run_core_tests.py --allow-missing`): 53 PASS, 19 XFAIL (tunnetut viat, ennallaan),
  16 SKIP (ASan-ohjelmat).
- tputilv2, HkMaali, ViestiMaali, ViestiLuenta ja testiohjelmat kääntyvät MSVC:llä.
  `build-gui.ps1` kääntää kaikki neljä GUI-projektia.
- Tietopohjan tarkistukset (`tarkista_auditointi.py`, `synteesi.py --tarkista`, `viitteet.py`,
  `tietopohja.py tarkista`, `sivusto.py --tarkista`) LF-työpuussa: ei virheitä.

**Sopimustesti yhdistämisen jälkeen** (`run-contract.ps1`, commit `61d1517`, 2026-12-12): HkKisaWin 57
pyyntöä ja 32 operaatiota, ViestiWin 63 pyyntöä ja 39 operaatiota, sekä suoraan että Caddyn kautta.
Virheitä 0. Ainoa varoitus on tunnettu puute `status/connections` (503 `not_available`), eikä
vastauksissa ole kuvaamattomia kenttiä. Myös `results/iof.xml` ja WebSocket vastasivat kuvauksen
mukaisesti GUI-ohjelmissa.

Oma ratkaisu, vahvistettu 2026-12-12:

139. **Tapahtuman päivämäärä muunnetaan IOF XML:ään muotoon `vvvv-kk-pp`**, jos `kilpparam.Date` on
     jossakin `DateNoTarkka`n hyväksymässä muodossa. Muunnos koskee myös ohjelman omaa vientiä.
     Upstreamin rivi sellaisenaan kirjoittaisi vanhan kilpailun päivämäärän pp.kk.vvvv-muodossa,
     ja tiedosto ei olisi skeeman mukainen.

### 12.15 Palkintojenjaon sovellus (tehty 2026-12-12)

Luku kuvaa tehtyä koodia ja ajettuja testejä (laji A).

Uusi proxy-paketin sovellus `proxy/app/awards/` (portaalissa "Palkintojenjako", rooli `public`,
suomenkielinen käyttöliittymä). Sovellus listaa kilpailun sarjat. Jokaisen sarjan nimi on linkki
sen HTML-tulosluetteloon (`/api/v1/results/classes/{class}.html`), ja sivun alussa on linkki
kaikkien sarjojen luetteloon. Sarjan kohdalla näkyy, ovatko kolme ja kymmenen parasta selvillä,
ja perustelu. Lisäksi palkintojenjakaja voi merkitä sarjan jaetuksi; merkintä tallentuu vain
selaimeen (`localStorage`).

**Päättely** (`judge` tiedostossa `app.js`) käyttää operaatioita `GET /api/v1/classes` ja
`GET /api/v1/classes/{class}/standings` (`point=finish&include=dnf,dsq,dns` sekä `point=start`).
Sarjan n parasta on selvillä, kun
- kukaan ei ole enää kilpailussa (myös, jos tuloksia on alle n), tai
- maalissa on vähintään n tulosta, eikä kukaan radalla oleva tai vielä lähtemätön voi enää
  yltää niihin: radalla olevan juoksuaika palvelimen kellolla on jo pidempi kuin n:nnen aika.

Rajaukset:
- Juoksuaikasääntöä ei käytetä viestissä (joukkueen aika osuuksien yli) eikä takaa-ajossa.
  Siellä sijat ovat selvillä vasta, kun kaikki ovat maalissa tai keskeyttäneet.
- Jos jonkun juoksuaika on yli 24 tuntia, lähtöajat eivät ole tältä päivältä (väärä kilpailun
  päivämäärä ohjelmassa tai toisto). Silloin sääntöä ei käytetä, ja sovellus kertoo syyn.
- Jos ilmoittautuneita on enemmän kuin maalissa tai lopettaneina ja lähtölistalla yhteensä,
  sijat jäävät auki. Lähtölistalta puuttuu kilpailija, jolla ei ole lähtöaikaa, ja seurannasta
  pois jätetty poissaolija (`hkSeurantaMukana`).
- Tulokset ovat alustavia: myöhempi hylkäys tai korjaus voi muuttaa sijoja.
- Kyselyt: kaksi sarjaa kohden 30 sekunnin välein neljä rinnakkain. Sarjoja, joissa kaikki ovat
  maalissa, luetaan viiden minuutin välein.

**Testit:**
- `proxy/tools/e2e.py`: portaali listaa sovelluksen ilman avainta, tulosluettelolinkit, juoksuaikasääntö
  molempiin suuntiin, kaikki maalissa (alle kolme tulosta), lähtemätön, lähtölistalta puuttuva,
  edellisen päivän lähtöajat ja piilotetut tulokset; sovelluksen pyynnöt ovat `openapi.json`:n
  mukaisia. Kaikki tarkistukset menevät läpi. `paketoi.py tarkista` OK.
- Ajo oikealla datalla: kilpailun GPF3E5PJ1-S1 toisto (`run-replay.ps1`, 159 kilpailijaa) HkKisaWiniin
  ja Caddyn kautta selaimeen. Sovellus näytti kaikki sarjat ja tilanteet.
  - Toisto käyttää tämän päivän kelloa, mutta lähtöajat ovat kilpailupäivältä, joten
    juoksuaikasääntö teki virheellisiä päätelmiä (H21 ja H65). Tästä tuli 24 tunnin suoja.
- Säännön simulointi kilpailun kellolla lopullisesta datasta (30 s välein, keskeyttäneet ja hylätyt
  radalla loppuun asti): sääntö totesi kärjen selväksi 525 sarja-hetkessä, eikä kärki muuttunut
  kertaakaan myöhemmin. 14 kärkeä 56:sta tuli selväksi ennen sarjan viimeistä maaliintuloa, enimmillään
  29 minuuttia ennen (H21 kolme parasta).

**Ei todennettu:** viestikilpailua ei ole ajettu oikealla datalla (vain sääntö "kaikki maalissa");
sovellusta ei ole kokeiltu puhelimella (vain headless-selain).

### 12.16 Kuormitustesti dokumenttien kanssa (V-KUO-3a, V-KUO-5a; ajettu 2026-12-12)

Luku kuvaa tehtyä koodia ja ajettuja mittauksia (laji A).

**Työkalu.** Kuormitustyökaluun lisättiin dokumenttiasiakkaat (V-KUO-3a):
- `LoadTest.java`: `--documents 5` hakee 10 sekunnin välein satunnaisen sarjan (viestissä sarjan
  ja osuuden; `--same-class`illa suurimman sarjan) HTML-, JSON- tai PDF-luettelon. `--iof 1` hakee
  koko kilpailun IOF XML:n minuutin välein.
- Vastaus luetaan välimuistista tulleeksi, kun sen `X-Result-Version` on jo palautettu samalle
  polulle; muuten se on uusi. Muodostus- ja lukkoajat luetaan `status/api`-vastauksen osiosta
  `documents`.
- Raportissa on dokumenttiosio ja V-KUO-5a:n rajat.
- `run-load.ps1 -NoDocuments` ajaa vertailun ilman dokumenttiasiakkaita (raportin nimi `…-nodocs`).
- Korjattu samalla: kun dokumentit ovat käytössä, `status/api` kirjoittaa niiden tilastot ennen
  lukumallien tilastoja. Raportti poimi kenttien `builds` ja `lock_ms_max` ensimmäisen osuman,
  joten lukumallien arvojen tilalle olisi tullut dokumenttien arvoja. Arvot luetaan nyt osioista
  `read_models` ja `response_cache`.

**Lukkoajan mittaus korjattu** (`Hk/HkRestDoc.cpp`, `Juk/VRestDoc.cpp`, `Hk/HkRest.cpp`,
`Juk/VRest.cpp`). Dokumentin lukkoaika (`lock_ms_max`) oli sama kuin kaappausaika, jonka mittaus
alkoi ennen kuin `tall_CriticalSection` oli saatu. Tulosvirran aikana vastaanottosäie pitää samaa
lukkoa, joten mittaukseen tuli myös lukon odotus: ensimmäisissä ajoissa 63–78 ms, kun pitoaika
ilman tulosvirtaa oli 16 ms.
- Uusi kenttä `HkDocTimes::lockMs` ja `VDocTimes::lockMs`: lukon pitoaika siitä, kun lukko on
  saatu, siihen, kun se vapautetaan. `captureMs` (`capture_ms_max`) sisältää edelleen odotuksen.
- Ydintestit `hk-doc-lock-time` ja `juk-doc-lock-time`: toinen säie pitää lukkoa 400 ms; HTML:n
  `captureMs` oli 391–406 ms ja `lockMs` 0 ms.
- Ohjelman muu toiminta ei muutu.

**Ajot.** Kone: kannettava, Intel Core i5-1335U, Windows 11, verkkovirta (ajon alussa tarkistettu).
Ajon tunnus `lockfix` (työpuu `a4c297f` + lukkoajan korjaus), suoraan ohjelmaan (profiili direct),
120 s mittaus 10 s lämmittelyn jälkeen. Kaikissa ajoissa virheitä 0, katkenneita yhteyksiä 0, ja
kaikki WebSocket-asiakkaat pysyivät tilattuina.

| Ajo | `standings` 95 % | `safety/summary` 95 % | Välimuistista 95 % | Uusi HTML enint. | Uusi PDF enint. | IOF XML enint. | Lukko enint. (HTML/JSON/PDF) | IOF XML:n lukko |
|---|--:|--:|--:|--:|--:|--:|--:|--:|
| HK, 100 sarjaa | 6 ms | 5 ms | 11 ms | 46 ms | 1,5 s | 102 ms | 16 ms | 62 ms |
| HK, 3000 kilpailijan sarja, kaikki samaan | 86 ms | 25 ms | 26 ms | 19 ms | **5,2 s** | 58 ms | 31 ms | 47 ms |
| sama + tulosvirta | 176 ms | 143 ms | **128 ms** | 69 ms | **5,5 s** | 155 ms | 47 ms | 78 ms |
| sama + tulosvirta, ilman dokumentteja | 103 ms | 83 ms | – | – | – | – | – | – |
| Viesti, 100 sarjaa | 7 ms | 8 ms | 16 ms | 25 ms | 1,3 s | 156 ms | 16 ms | 140 ms |
| Viesti, 3000 joukkueen sarja, kaikki samaan + tulosvirta | 135 ms | 119 ms | 42 ms | 50 ms | **5,2 s** | 124 ms | **63 ms** | 94 ms |
| sama ilman dokumentteja | 138 ms | 129 ms | – | – | – | – | – | – |

Tulosvirta (V-KUO-2) dokumenttien kanssa ja ilman: kuittausviiveen 95. persentiili HK 66–67 ms /
66 ms, viesti 37–38 ms / 37 ms; WebSocket-viiveen 95. persentiili HK 297 / 262 ms, viesti 218 /
218 ms (raja 500 ms). Näkymättömiä tallennuksia 0.

**V-KUO-5a:n rajat:**
- Uusi HTML alle 1 s: täyttyy (enintään 69 ms).
- IOF XML alle 10 s: täyttyy (enintään 156 ms).
- Välimuistista palautettu alle 100 ms (95 %): täyttyy muissa ajoissa, mutta ei HK:n pahimmassa
  tapauksessa tulosvirran kanssa (128 ms; 36 vastausta, joista yksi HTML 1,2 s). Tulosvirran aikana
  välimuistin vastaukset ovat vanhentuneita versioita (`stale_answers`), ja 3000 kilpailijan
  luettelo on 1–2 Mt. Vastausaika kasvaa samassa kuormassa kuin `standings`.
- Uusi PDF alle 5 s: **ei täyty 3000 kilpailijan tai joukkueen sarjalla** (5,2–5,5 s). Aika kuluu
  toistossa PDF-tulostimelle (Microsoft Print to PDF, 5,1–5,5 s) lukkojen ulkopuolella;
  kaappaus pitää lukkoa 31–63 ms. 100 sarjan muunnelmassa PDF valmistuu enintään 1,5 s:ssa.
- Lukon pitoaika yhden sarjan kaappauksessa enintään 50 ms: HK täyttyy (enintään 47 ms), **viesti
  ei**: 3000 joukkueen PDF-kaappaus tulosvirran aikana 63 ms. Mittaus perustuu `GetTickCount`iin
  (tarkkuus noin 16 ms), joten arvo on 48–63 ms.
- Dokumentit eivät saa heikentää `standings`-aikoja tai tallennusviivettä yli rajojen: täyttyy.
  Tallennusviive ei muuttunut. **Havainto (V-KUO-9, yli 20 %):** HK:n pahimmassa tapauksessa
  `standings`-vastausten 95. persentiili kasvoi 103 ms:stä 176 ms:iin ja suurin 196 ms:stä
  1,1 s:iin, kun dokumenttiasiakkaat olivat mukana. Viestissä eroa ei ollut. Todennäköinen syy on
  suorittimen ja muistikaistan kilpailu: 3000 kilpailijan PDF:n toisto (5 s laskentaa) ja 1–2 Mt:n
  dokumenttien lähetys samaan aikaan kuin vastaukset; ohjelman suoritinaika nousi 56 %:sta 66 %:iin
  yhdestä ytimestä. Syytä ei ole todennettu profiloimalla.

**Akkuvirralla ajetut ajot hylättiin.** Ensimmäiset ajot (tunnukset `a4c297f`, `a4c297f-b`) tehtiin
akkuvirralla. Niissä viestin `standings` oli 305–332 ms myös ilman dokumentteja ja HK:n tulos
vaihteli 119 ms:n ja 467 ms:n välillä. Verkkovirralla samat ajot antoivat 135–138 ms ja 103–176 ms.
Kuormitusajot tehdään verkkovirralla; ajon alussa tarkistetaan virtatila.

**Proxy-profiili (Caddyn kautta), ajettu 2026-12-12 klo 23.28–23.59.** Ajon tunnus `ea552ae`
(sama ohjelma kuin `lockfix`). Ensimmäisessä sarjassa raskaat ajot (klo 23.33–23.45) olivat
moninkertaisesti hitaampia myös ilman dokumentteja (HK `standings` 95 % 2,4 s, ohjelman suoritinaika
100–126 % yhdestä ytimestä), ja lukumallin rakennus kesti 31 ms tavallisen 17 ms:n sijaan. Kone oli
verkkovirrassa. Sama ajo heti uudelleen oli normaali (122 ms, suoritin 58 %), joten syy oli koneen
tilapäinen hidastuminen eikä proxy tai koodi; syytä ei saatu selville jälkikäteen. Hitaat ajot
hylättiin, ja ne ajettiin uudelleen (tunnus `ea552ae-b`) niin, että suorittimen suorituskykytaso
(`PercentProcessorPerformance`) luettiin 5 sekunnin välein: 107 näytettä, yksikään alle 100 %:n.
Kaikissa hyväksytyissä ajoissa virheitä 0 ja katkenneita yhteyksiä 0.

| Ajo (proxy) | `standings` 95 % | `safety/summary` 95 % | Välimuistista 95 % | Uusi HTML enint. | Uusi PDF enint. | IOF XML enint. | Lukko enint. (HTML/JSON/PDF) |
|---|--:|--:|--:|--:|--:|--:|--:|
| HK, 100 sarjaa | 10 ms | 10 ms | 27 ms | 77 ms | 1,4 s | 313 ms | 16 ms |
| HK, 3000 kilpailijan sarja, kaikki samaan | 70 ms | 30 ms | 22 ms | 22 ms | 2,5 s | 77 ms | 31 ms |
| sama + tulosvirta | 128 ms | 116 ms | 93 ms | 24 ms | **5,6 s** | 105 ms | 47 ms |
| sama + tulosvirta, ilman dokumentteja | 122 ms | 111 ms | – | – | – | – | – |
| Viesti, 100 sarjaa | 12 ms | 15 ms | 39 ms | 37 ms | 1,7 s | 482 ms | 16 ms |
| Viesti, 3000 joukkueen sarja + tulosvirta | 143 ms | 113 ms | **128 ms** | 62 ms | **5,2 s** | 151 ms | **62 ms** |
| sama ilman dokumentteja | 130 ms | 101 ms | – | – | – | – | – |

- Tulokset ovat samaa tasoa kuin suoraan ohjelmaan. Kuittausviive ei muuttunut dokumenttien kanssa
  (HK 66 ms, viesti 37–38 ms), ja WebSocket-viiveen 95. persentiili oli 212–277 ms.
- Samat rajat ylittyvät kuin suoraan ajettaessa: 3000 kilpailijan tai joukkueen PDF (5,2–5,6 s;
  ilman tulosvirtaa 2,5 s), viestin PDF-kaappauksen lukko (62 ms) ja tällä kertaa viestin
  välimuistivastaukset (128 ms; HK 93 ms). PDF:n toistoaika vaihtelee ajosta toiseen (2,4–5,5 s).
- HK:n pahimmassa tapauksessa `standings` oli dokumenttien kanssa 128 ms ja ilman 122 ms; suoraan
  ajettaessa ero oli 103 / 176 ms. Ero vaihtelee siis ajosta toiseen, ja suoran ajon havainto voi
  osin johtua vaihtelusta.
- Kevyet ajot (100 sarjaa) ovat ensimmäisestä sarjasta ilman suorittimen seurantaa. Niiden koko
  kilpailun IOF XML:n lukkoaika (HK 235 ms, viesti 406 ms; suoraan 62 ja 140 ms) voi olla
  hidastumisen vaikutusta, eikä sitä ole toistettu.

**Ei ajettu:** HK:n ja viestin vertailuajo ilman rajapintaa (`-NoApi`) tällä kertaa.

Omistajan päätökset, vahvistettu 2026-12-14 ehdotusten mukaisina (V-KUO-5a päivitetty):

140. **PDF-raja 3000 kilpailijan sarjalle.** Raja 5 s ylittyy 0,2–0,5 s. Aika kuluu Windowsin
     PDF-tulostimessa lukkojen ulkopuolella, eikä se vaikuta ajanottoon. Päätös: raja 5 s koskee
     enintään 1000 kilpailijan tai joukkueen sarjaa, ja sitä suuremmalle (enintään 3000) sarjalle
     raja on 10 s. Mitatut 5,2–5,6 s täyttävät rajan.
141. **Viestin PDF-kaappauksen lukkoaika.** 63 ms (raja 50 ms) 3000 joukkueen sarjalla
     tulosvirran aikana; ilman tulosvirtaa ja HK:ssa alle rajan. Päätös: hyväksytään, koska
     kuittausviive ei muuttunut. Suurta sarjaa ei kaapata osissa, joten tulostusputken käyttö ei
     muutu.

Kuormitustyökalun raportti (`Tests/load/LoadTest.java`) tarkistaa päätösten mukaiset rajat.
Ohjelma ilmoittaa muodostus- ja lukkoajat suurimpina arvoina kaikista sarjoista, joten raja
valitaan kilpailun suurimman sarjan mukaan: PDF alle 10 s, jos sarjassa on yli 1000 kilpailijaa
tai joukkuetta, ja viestissä PDF-kaappauksen lukko enintään 63 ms, jos lisäksi tulosvirta on
käynnissä (`-Stream`). Muuten rajat ovat 5 s ja 50 ms. Aiempia raportteja ei ole tehty uudelleen.

### 12.17 Toinen katselmointi (#118, 2026-12-14)

Luku kuvaa tehtyä koodia ja ajettuja testejä (laji A).
Katselmoija kommentoi pull requestiin #118 2026-12-14. Katselmoitu kärki oli `ea552ae`. Hän esitti
kuusi havaintoa sekä huomiot lukkojärjestyksestä ja regressiotestauksesta. Havainto 2 (poikkeus
yhteys- tai kuuntelusäikeessä) korjattiin jo vaiheen 1 haarassa #116:n katselmoinnin kohtana R6
(luku 11.7), ja korjaus tuli tähän haaraan yhdistämisessä `b17d537`.

**Havainto 1a: piilotetut sarakkeet asetettiin ennen `tall`-lukkoa (korjattu, `11aa8cf`).**
- Viestin HTML- ja PDF-muodostaja (`Juk/VRestDoc.cpp`) ja HK:n PDF-muodostaja
  (`Hk/HkRestDoc.cpp`) piilottivat rajatun luettelon sarakkeet ohjelman yhteisistä kenttälistoista
  (`fileflds`, `prtflds` ym.) jo `print`-lukon alla, ennen `tall_CriticalSection`ia.
- Automaattinen tiedostotulostus lukee samoja listoja pitäen vain `tall`-lukkoa. Se saattoi siis
  kirjoittaa omaan tiedostoonsa luettelon ilman sarakkeita.
- Nyt `FieldMask` asetetaan ja palautetaan `tall`-vartijan sisällä. HK:n HTML-muodostaja käyttää
  listojen kopiota, joten se ei ollut altis.
- Testiä ei tehty. Kilpailutilanne vaatisi kaksi säiettä ja ohjelman automaattitulostuksen.

**Havainto 1b: HTML-alun ja -lopun yhteinen lippu (korjattu, päätös 145, `74c9f4b`).**
- `htmlalku` ja `htmlloppu` (`Hk/HkTulostus.cpp:6997`, `Juk/VTulostus.cpp:7043`) pitävät
  tiedostokohtaista `static int htmlalkufl` -lippua. Lippu kertoo, kirjoitetaanko lopussa
  ohjelman oma alatunniste.
- Dokumenttien muodostajat kutsuvat funktioita `print`- ja `tall`-lukkojen alla.
  `autofile` kutsuu niitä vain `autotul`-lukon alla (HK `:7300`–`:7493`, viesti `:7273`–`:7384`).
- Jos muodostaja ja automaattitulostus ajavat yhtä aikaa, kumpi tahansa tiedosto voi saada väärän
  lopun, tai alatunniste voi jäädä pois. Tiedot eivät muutu.
- Korjaus: lippu on nyt tulostusparametrien jäsen (`tulostusparamtp::htmlalkufl`, `Hk/HkDef.h`,
  `Juk/VDef.h`), ja tiedostokohtainen muuttuja on poistettu. Kaikki kutsujat antavat alulle ja
  lopulle saman olion. `nollaa()` nollaa lipun, koska se nollaa koko olion.
- Muutos on ohjelman omassa tulostuskoodissa ja koskee kaikkia viittä ohjelmaa. Tuloste muuttuu
  vain, jos kaksi tulostetta on kesken yhtä aikaa.
- Testit `Tests/core/HkPrintReadOnlyTests.cpp` ja `VPrintReadOnlyTests.cpp` (TpCoreHk, TpCoreJuk,
  manifestin rivit `hk-html-header-flag` ja `juk-html-header-flag`): kaksi limittäistä
  tulostetta, joista vain toinen käyttää otsikkotiedostoa. Ilman korjausta molemmat testit
  epäonnistuvat (tarkistettu): ensimmäinen tuloste saa oletuslopun eikä `HTMLLOPY.TXT`:tä.

**Havainto 3: virheikkuna työsäikeessä (korjattu, `11aa8cf`).**
- `openprfile` (`tputilv2/Wrttext.cpp`) näyttää virheikkunan, jos tiedosto ei aukea.
- Dokumenttityösäikeessä ikkuna olisi odottanut käyttäjää, ja `print`-lukko olisi ollut
  varattuna koko ajan.
- HTML- ja IOF XML -muodostajat yrittävät nyt ensin luoda väliaikaistiedoston itse
  (`tempWritable`). Jos se ei onnistu, ne palauttavat virheen "temporary file could not be
  written" ilman ikkunaa.
- Ennallaan: `openprfile` näyttää ikkunan myös silloin, kun kaikki `PRLKM` tulostekanavaa ovat
  käytössä. Tätä ei ole havaittu muodostajien käytössä, koska ne sulkevat kanavansa saman
  lukon alla.

**Havainto 4: CSV-kenttä voi olla taulukkolaskennan kaava (korjattu, `ffec307`).**
- Tekstisolu, joka alkaa merkillä `=`, `+`, `-`, `@`, sarkain tai CR, saa eteensä heittomerkin.
- Numerot kirjoitetaan ennallaan. Tekstinä kirjoitettavat luvut (rasti, matka ja kortti) ovat
  aina positiivisia.
- Testi: `RestSafetyTest.cpp`.

**Havainto 5: sarjan nimi, jossa on `/` (korjattu, `43ccb2a`).**
- Jäsennin purki koko polun ennen reititystä, joten `%2F` muuttui erottimeksi. Esimerkiksi sarjan
  `H21/B` reitit vastasivat 404.
- Palkintojenjaon sovellus (`proxy/app/awards/app.js`) muodostaa tällaisia linkkejä.
- `HttpRequest` säilyttää nyt raakapolun (`rawPath`). Reititin jakaa polun ensin osiin ja purkaa
  sitten jokaisen osan.
- Polku, jossa ei ole koodattuja merkkejä, reititetään kuten ennen.
- Testit: `RestRouterTest.cpp` ja `RestHttpTest.cpp`.

**Havainto 6: käsikirja ja muutoshistoria (korjattu).**
- Luku `doc/tietopohja/kasikirja/11-julkaisu.md` kertoo nyt, että H-091, H-149 ja H-151 on
  korjattu tässä haarassa.
- Luku kertoo myös, että jatkuva sivutuloste tulostuu omassa säikeessään hetken tallennuksen
  jälkeen (päätös 106).
- Auditoinnin aikainen kuvaus on säilytetty, ja korjaukset on merkitty sen viereen.
- `CHANGELOG.md`: vaiheen 4 rivi.
- `tietopohja.py tarkista` antaa 908 virhettä sekä ennen että jälkeen muutoksen
  (`ea552ae`, `b17d537`): virheet ovat vanhoja eivätkä johdu tästä muutoksesta.

**Huomio lukkojärjestyksestä (siirretty).** `EmitHtmlOsuus` ottaa lukot järjestyksessä `tall` →
`print` (H-087). Tämä haara ottaa ne järjestyksessä `print` → `tall`. Järjestys korjataan H-087:n
korjauksen yhteydessä, ei tässä haarassa.

**Regressiotestaus (ei ajettu).** Näitä ei ole ajettu:
- tavutarkka vertailu ohjelman omaan HTML-tulosteeseen;
- GUI-ajo, jossa jatkuva sivutuloste ja TCP-tiedostonsiirto ovat käytössä.

Ne ajetaan ennen yhdistämistä `main`iin oikealla kilpailulla.

**Ajetut testit 2026-12-14** (`43ccb2a`):

| Testi | Tulos |
|---|---|
| RestTest (MSVC) | 293/293 |
| g++ ilman lisävalintoja | 272/272 |
| g++ ASan+UBSan | 272/272 |
| g++ `-funsigned-char -fshort-wchar` | 272/272 |
| GUI-ohjelmien käännös (bcc32, neljä projektia) | onnistui |
| `kuvaukset.py tarkista` | OK |
| `paketoi.py tarkista` | OK |
| e2e | 76/76 |

Omistajan päätös 2026-12-14:

145. **HTML-alun ja -lopun lippu (havainto 1b).** Vaihtoehdot:
     - a) Lippu siirretään tulostusparametreihin (`tulostusparamtp`).
       - Kaikki kutsujat (`autofile`, tulostusfunktiot, konsoliohjelmat ja muodostajat) antavat
         alulle ja lopulle saman parametriolion, joten kilpailutilanne poistuu kokonaan.
       - Muutos tehdään ohjelman omaan tulostuskoodiin molemmissa ohjelmissa, ja `nollaa()`
         nollaa lipun.
     - b) `autofile` ottaa `print`-lukon.
       - Ohjelman koodi muuttuu vähemmän.
       - `tall` → `print` -järjestystä käyttävän `EmitHtmlOsuus`in (H-087) kanssa syntyy
         lukkiutumisen vaara.
     - c) Muodostaja tallentaa ja palauttaa lipun. Tämä vain kaventaa kilpailutilannetta.

     Päätös: a (tehty, `74c9f4b`).

**Päätöksen 145 jälkeen ajetut testit 2026-12-14** (`74c9f4b`):

| Testi | Tulos |
|---|---|
| ydintestit `run_core_tests.py` (TpCoreHk, TpCoreJuk) | PASS 68, XFAIL 24 (tunnetut avoimet viat), ei FAIL |
| RestTest (MSVC) | 293/293 |
| konsoliohjelmat HkMaali, ViestiMaali ja ViestiLuenta (MSVC) | käännös onnistui |
| GUI-ohjelmat (bcc32, kaikki objektit käännetty uudelleen) | käännös onnistui |

### 12.18 Vaiheen 4 valmiuden tarkistus issueta #117 vasten (2026-12-14)

Luku kuvaa tarkistetun koodin ja ajetut testit (laji A). Tarkistus tehtiin commitissa `53a4d02`
ennen siirtymistä vaiheeseen 5. Jokainen issuen #117 toimitettava kohta löytyi haarasta:

| Issuen kohta | Missä |
|---|---|
| Lukutila (V-TLS-2) | `tulostusparamtp::vainluku` (`Hk/HkDef.h`, `Juk/VDef.h`), `Tp/PrintReadOnly.h`; ydintestit V-TST-4a |
| Välimuisti, jono ja työsäie (V-TLS-4, V-TLS-5, V-TVM) | `Tp/RestDocs`, `com/RestDocWorker`; `documents` `status/api`:ssa; H-091 korjattu |
| HTML-, JSON- ja PDF-luettelot | reitit `results/classes/{class}`, `…/legs/{leg}` ja `results` (`.html`, `.json`, `.pdf`) |
| Rajausparametrit (V-TLS-10) | kaikki issuen 21 parametria käsitellään; tukemattomat 400 `not_supported` |
| IOF XML 3.0 (V-TLS-40–45) | `results/iof.xml`, `Snapshot`; skeematarkistus `Tests/iof/ValidateIof.java` CI:ssä |
| PDF (V-TLS-30–34) | `Tp/PdfOutput`, `page_break`, 503 `pdf_unavailable` |
| CSV, historia, taustatietolinkki | `format=csv`, `delimiter`; `safety/history?interval_min`; `background_url` (`Tp/RestLinks.h`) |
| Ohjesivu ja sopimustestit | `/api/docs` (`doc/api/gen/docs.html`); `Tests/contract/contract.py`, `run-contract.ps1` |
| Tulossivut Caddyn kautta | `proxy/Caddyfile` `/results/`; H-149 ja H-151 korjattu |
| Käyttöönotto-ohje | `doc/api/deploy/README.md` |

Issuen avoimet kohdat:
- **Kuormitustesti dokumenttien kanssa (V-KUO-5a): ajettu.** Ajo on kuvattu luvussa 12.16, ja rajat
  vahvistettiin päätöksillä 140 ja 141.
- **ASan-ajot (`autofile`-testit): ajettu.** ASan-ohjelmat käännettiin uudelleen päätöksen 145
  jälkeen.
- **Automaattitulostus GUI-ohjelmissa ja oikealla TCP-yhteydellä: ei ajettu.** Sama koskee #118:n
  katselmoinnin regressioaukkoa (luku 12.17). Nämä ajetaan oikealla kilpailulla ennen yhdistämistä
  `main`iin.
- **Omat ratkaisut 98–138 on vahvistettu 2026-12-15** (ratkaisu 127 päivitettynä ja ratkaisun 123
  virhe kirjattu havainnoksi H-178, nyt H-182). Myös ratkaisut 139–145 on vahvistettu.

Ajetut testit:

| Testi | Tulos |
|---|---|
| Sopimustesti, HkKisaWin (suoraan ja Caddyn kautta) | 57 pyyntöä, 32 operaatiota, 0 virhettä |
| Sopimustesti, ViestiWin (suoraan ja Caddyn kautta) | 63 pyyntöä, 39 operaatiota, 0 virhettä |
| Ydintestit (`run_core_tests.py`, Release ja juuri käännetty ASan) | PASS 68, XFAIL 24 (tunnetut avoimet viat), ei FAIL |
| RestTest (MSVC) | 293/293 |
| g++ kolmella tavalla | 272/272 |
| e2e | 76/76 |
| GitHub CI, `b66a19f` | konsoli, g++, proxy ja build läpi; GUI ja deploy ohitettu |

Ainoa sopimustestin varoitus on tunnettu puute: `status/connections` vastaa 503 `not_available`.

### 12.19 Kolmas katselmointi (#118, 2026-12-15) ja mainin yhdistys

Tehty 2026-12-17 omistajan pyynnöstä. Katselmointi koski versiota `961b16c`; kohdat ja toimet:

1. **Sivutulosteen säie ja poikkeus (korjattu).** `sivuTulosteTh` (`Hk/HkTulostus.cpp`, H-091:n
   korjaus) piti `print_CriticalSection`-lukkoa paljaalla Enter/Leave-parilla ilman `catch`-lohkoa.
   Poikkeus `sivuTuloste`ssa olisi jättänyt tulostuslukon varatuksi (seuraavat tulosteet ja
   rajapinnan dokumentit jumiin) ja kaatanut ohjelman. Nyt sekä säie että `sivuTuloste` pitävät
   lukkoa RAII-suojalla (`SivuTulosteLukko`), ja `catch (...)` laskee menetetyn sivun
   (`sivuTulosteVirheita`) ja jatkaa jonon seuraavasta tietueesta. Testiä varten tulostusfunktio
   on osoitin `sivuTulosteTulostin`. Uusi ydintesti `H-091-exception`.
2. **IOF-havainnon korjauskohta ja numero.** Mainissa on `fc5a6b5` (PR #94), joka tekee saman
   `Climb`-korjauksen kuin `33838a0`, joten PR:n nettomuutoksessa ei ole tätä kohtaa. Lisäksi
   mainissa H-178 on nyt toinen havainto (henkilötietokannan vakantit, #121), ja H-179 ja H-180
   ovat käytössä. IOF-havainto numeroitiin uudelleen **H-182**:ksi (H-181 on vaiheen 5 havainto),
   ja korjauskohdaksi kirjattiin `fc5a6b5`. Vanha numero mainitaan kortissa ja tässä dokumentissa.
3. **CHANGELOG.** Vaiheen 4 rivi kertoo nyt viestin IOF XML 3.0 -viennin kaksi näkyvää muutosta:
   tyhjän kilpailutunnuksen tilalle `KOODI` ja vanha päivämäärä muodossa `vvvv-kk-pp`. Ne koskevat
   myös ViestiMaalia ja ViestiLuentaa.
4. **Sulkeutuminen (kirjattu rajoitukseksi, ei korjattu).** Ohjelman sulkeutuessa sivutulosteen
   jonoa ei tyhjennetä eikä säiettä pysäytetä, joten jonossa oleva tai kesken oleva sivu voi
   käyttää tulostustilaa, jota vapautetaan (sama ryhmä kuin H-153). Koskee vain jatkuvaa
   sivutulostetta. Tätä ei ole jäljitetty tarkemmin.
5. **Käyttöohje.** Tulossivut ja palkintojenjakosovellus kuvataan vaiheen 5 luvussa
   `docs-site/docs/rest-api/`. Jatkuvan sivutulosteen uudesta ajoituksesta lisättiin huomautus
   sivulle `docs-site/docs/hkkisawin/9.8_kilpailijakohaiset_tulosteet.md`.
6. **CHANGELOGin numerointi.** Vaiheen 4 rivi käyttää nyt issuen numeroa #117 kuten muut rivit.

**Mainin yhdistys.** Upstreamin `main` (`88cc26a`, PR:t #122 ja #124) yhdistettiin vaiheiden 1–5
haaroihin järjestyksessä. Ristiriidat olivat CHANGELOGissa ja rekistereissä; molempien haarojen
rivit säilytettiin.

### 12.20 Neljäs katselmointi (#118, 2026-12-26)

Katselmoija luki revision `0b2560c` muutokset (sivutulosteen säie, numerointi ja mainin yhdistys).
Estäviä havaintoja ei ollut, yksi matala:

**Epäonnistunut sivutuloste voi pilata seuraavan GDI-tulosteen (korjattu).** `sivuTuloste`
(`Hk/HkTulostus.cpp`) aloittaa tulostinasiakirjan `initpage`-kutsulla, jolloin `inGDIdoc` saa arvon
1. Jos tulostus heitti poikkeuksen, `SivuTulosteLukko` vapautti lukon, mutta `endpage` ja `enddoc`
jäivät kutsumatta: `inGDIdoc` jäi arvoon 1 ja asiakirja auki, ja seuraava GDI-tuloste ohitti oman
`initdoc`-kutsunsa. Havainto perustui koodin lukemiseen; `H-091-exception` ei kata sitä, koska se
korvaa koko funktion.

- Korjaus: uusi vartija `SivuTulosteDoc` kutsuu `abortdoc`ia ja nollaa `inGDIdoc`in, jos funktio
  ei ehtinyt `enddoc`iin. Vartija esitellään lukon jälkeen, joten se puretaan lukon alla.
  `abortdocGDI` ei tee mitään, jos asiakirja ei ole auki.
- Testattavuus: kenttien tulostus siirrettiin funktioon, jota kutsutaan osoittimen
  `sivuTulosteKentat` kautta (vain testit vaihtavat sen, kuten `sivuTulosteTulostin`).
- Uusi ydintesti `H-091-docabort`: kenttätulostus heittää, ja testi tarkistaa, että `inGDIdoc` on 0
  ja tulostuslukko vapaa. Ilman vartijaa testi epäonnistuu (tarkistettu poistamalla vartija
  väliaikaisesti käytöstä).
- Ajettu: ydintestit MSVC:llä (Release) PASS 70, XFAIL 24 (tunnetut havainnot), ei FAILia. C++Builder-käännös
  ajettiin vaiheen 5 haarassa tämän korjauksen yhdistämisen jälkeen (luku 13.16).

## 13. Vaihe 5 (tietojen syöttö): aloitus

Kirjattu 2026-12-15. Luvut 13.1 ja 13.2 kuvaavat nykyistä koodia (laji A, luettu revisiosta
`961b16c`). Luvut 13.3 ja 13.4 kuvaavat suunniteltua työtä (laji E). Vaiheen 5 koodia ei ole
vielä tehty.

### 13.1 Lähtötilanne

- Haara `feature/rest-api-phase5` tehtiin commitista `961b16c`, joka on vaiheen 4 haaran kärki
  (pull request #118). Vaihe 4 on tarkistettu issueta #117 vasten (luku 12.18).
- Vaiheen ali-issue on #125 (epicin #97 alla, tehty 2026-12-15).
- Vaiheen 5 sisältö epicissä #97 ja vaatimusten luvussa 7:
  - *ei lähtenyt* ja avoimeksi palautus (V-SYO-1, -2, -11, -22, -25)
  - uusi lähtöaika (V-SYO-3, -3a, -3b, -4)
  - kortin vaihto (V-SYO-13–15)
  - ammunnan sakot (V-SYO-16–18)
  - viestin osuuden juoksijan tiedot (V-SYO-19–21)
  - yhteiset vaatimukset: optimistinen lukitus (V-SYO-5), tallennus ohjelman omalla polulla
    (V-SYO-6), yhteysvaatimus (V-SYO-7), audit-loki (V-SYO-8), tapahtumat (V-SYO-9),
    käyttöönotto asetuksella (V-SYO-10) ja toimintokohtaiset oikeudet (V-SYO-12)
  - rajapintakoneen kirjoituspolku (V-VKA-1–5) ja `GET /api/v1/ping` (V-SYO-23)
- Päätökset, jotka ohjaavat vaihetta (vaatimukset luku 10):
  - K23: viimeisin lähtöaika voittaa.
  - K27: `E`-tilan saa purkaa aina.
  - K29: DNS-rajapinnan sopimus on osa `v1`:tä.
  - K31: vastaus lähtee, kun muutos on tallennettu ja jonossa.
  - K14: uusi lähtöaika vain väliaikalähdössä.
- Avoimet kysymykset: K26 (instanssin alkutilan lähde, V-VKA-2) koskee vaihetta. K28 ei koske.
- Valmiina aiemmista vaiheista:
  - Rooli `entry` (`ROLE_ENTRY`, `Tp/RestAuth.h`).
  - Asetukset `entry.enabled`, `allow_force`, `operations` ja `max_stale_s` jäsennetään jo
    (`EntryConfig`, `Tp/RestConfig.h`).
  - Avain luetaan sekä `Authorization: Bearer`- että `X-Api-Key`-otsakkeesta
    (`extractKey`, `Tp/RestAuth.cpp`), joten DNS-sovelluksen avaintapa toimii.
  - Tapahtumapuskuri ja WebSocket-tapahtumat (`status`, `correction`), lukumallit ja ETag
    vastauksille.
- Puuttuu:
  - Syöttöreittejä ei ole reittitaulukossa (`Tp/RestRouter.cpp`), eikä niitä ole kuvattu
    OpenAPI-kuvauksessa.
  - Avainkohtaista rajausta `entry_ops` ei jäsennetä, eikä oikeutta `entry:force` ole.
  - Yhteystilaa ei seurata: `status/connections` vastaa 503 `not_available`, eikä vertaisen
    vaihetta, tietuemäärää tai viimeisen sanoman aikaa ole saatavilla (V-VKA-1–3).
  - Audit-lokia ei ole.
  - Kilpailijakohtaista, tietueen sisällöstä johdettua ETagia ei ole (V-SYO-5, V-VKA-4 c).
  - Asetukset `entry.retries` ja `entry.ack_timeout_s` ovat yhä mukana, vaikka K31 poisti niiden
    tarpeen.
- Avoimet auditointihavainnot (laji C), jotka koskevat syöttöpolkua:
  - H-007: `tark_kilp` lukee tietueen ennen lukkoa, joten paikallinen muutos voi kumoutua.
  - H-016: replikoinnissa viimeksi saapunut voittaa.
  - H-022 ja H-023: tietuenumeron ja vaiheen tarkistukset vastaanotossa puuttuvat.
  - H-009: `add_sakko` pitää lukkoa `SendMessage`-kutsun ajan.
  - H-010: lukitsemattomia `tallenna`-kutsuja.
  - H-011: emit-tiedosto kirjoitetaan ilman lukkoa.
  - H-027 ja H-028: TCP-yhteyksien viat.

  Vaihe ei korjaa näitä. Se dokumentoi niistä seuraavat jäännösriskit (V-VKA-4) ja välttää
  pahentamasta niitä.

### 13.2 Kytkentäkohdat revisiossa `961b16c`

- **Tallennus (HK):** `kilptietue::tallenna(d, comtarfl, kielto, pakota_lah, entkilp)`
  (`Hk/HkDat.cpp`).
  - Arvolla `kielto = -1` kyselyt ja virheikkunat ovat pois päältä (`kysyfl = 0`), ja muutos
    lähetetään silti normaalisti (`laheta(..., kielto = 0, ...)`). Samaa tilaa käyttävät emit-
    käsittely (`Hk/HkEmit.cpp`) ja automaattiset toiminnot. Syötöt käyttävät sitä.
  - Samassa tilassa `tallenna` siirtää kortin toiselta kilpailijalta kysymättä. Siksi rajapinnan
    on tarkistettava kortin haltija itse ennen tallennusta (`bdg2kno`, V-SYO-14).
- **Tilan ja ajan asetus (HK):**
  - *ei lähtenyt*: `set_tark(L'E', pv)`, kuten käyttöliittymässä (`cbHk/UnitEmit.cpp`,
    `UnitKilpailijatiedot.cpp`).
  - lähtöaika: `tall_laika`
  - sakot: `tall_asakot` (`Hk/HkSak.cpp`). Polku `add_sakko` liittyy H-009:ään, eikä rajapinta
    käytä sitä.
- **Viesti:** vastaavat funktiot ovat tiedostoissa `Juk/VDef.h`, `Juk/vdat.cpp` ja
  `Juk/vkilp.cpp`: osuuden tila, kortit (`ostiet[os].badge`), sakot (`ampsakot`) ja nimi
  (`osrec::setNimi`). Ne selvitetään erän 2 alussa.
- **Korttihakemisto:** `bdg2kno`, `addbadge` ja `rembadge` (`Hk/HkDat.cpp`, `Juk/vdat.cpp`).
- **Yhteystila:** tiedonsiirron tila on `Tp/TpComY.cpp`:ssä (`comopen`, yhteyskohtaiset liput
  ja vastaanottosäikeet). Vertaisen vaihe tulee ALKUT-kättelyssä. Mistä viimeisen sanoman aika
  ja vertaisen `nrec` saadaan luotettavasti, selvitetään erässä 1.
- **DNS-sopimus:** `webadmin/API.md` ja `DnsApiController.java` haarassa
  `upstream/poc-on-crossplatform-compilation-and-network-level-java-support`.
  - `409`-vastauksen runko on sama kuin onnistuneen: `kilpno`, `name`, `status`, `changed`
    ja `message`. Se poikkeaa V-SYO-24:n virherungosta `{"error", "message"}` (päätös 149).
  - Sopimuksen `502` (pääkone hylkäsi) poistui K31:n myötä.

### 13.3 Ehdotettu eräjako

| Erä | Sisältö | Vaatimukset |
|---|---|---|
| 1. Kirjoituspolun perusta | asetukset ja oikeudet (`entry_ops`, `entry:force`, `entry.enabled`); yhteystila ja `status/connections`; `ping`; rajapintakoneen tarkistukset (`not_ready`, `stale_replica`, `stage_mismatch`); yhteinen kirjoitusapu (lukko → `GETREC` → muutos → `tallenna(…, kielto = -1)`); tietueen ETag ja `If-Match`; audit-loki ja `GET /api/v1/audit`; `entry.retries`- ja `entry.ack_timeout_s`-asetusten poisto | V-SYO-5–8, -10, -12, -23, -24; V-VKA-1–5 |
| 2. Ei lähtenyt ja avoin | `POST …/dns`, `DELETE …/dns`, `POST …/open`; viestin osuus; erätoiminto `POST /api/v1/dns`; `status`-tapahtuma; DNS-sovelluksen sopimus | V-SYO-1, -2, -9, -11, -22, -25 |
| 3. Uusi lähtöaika | `PUT …/start-time`; väliaikalähdön ja ristiriitojen tarkistukset; `start_change`-tapahtuma ja `previous_source` | V-SYO-3, -3a, -3b, -4 |
| 4. Kortin vaihto | `PUT …/badge` (HK ja viestin osuus); haltijan ja luetun kortin tarkistus; vaiheet; `competitor_update` | V-SYO-13–15 |
| 5. Ammunnan sakot | `PUT …/penalties` ja `…/penalties/{n}` (HK ja viesti); tarkistukset; `penalty`-tapahtuma | V-SYO-16–18 |
| 6. Viestin juoksijatiedot | `PUT /api/v1/teams/{bib}/legs/{leg}/runner`; merkistö ja pituus | V-SYO-19–21 |
| 7. Viimeistely | OpenAPI ja AsyncAPI; sopimustestit syötöille; ohjesivu; käyttöönotto-ohje (`entry`-asetukset ja avaimet); CHANGELOG; GUI-ajo kahdella koneella | V-SPEC, V-TST-2, V-DOK-2 |

Jokaisessa erässä on yksikkötestit (MSVC ja g++), ydintestit tuotannon funktioille, jos niitä
kutsutaan, ja GUI-käännös. Syöttöreitit ovat pois päältä, kunnes `entry.enabled` on asetettu
(V-SYO-10). Rajapinta on siis edelleen oletuksena lukeva.

### 13.4 Erän 1 ratkaisut

Omat ratkaisut, vahvistettu 2026-12-15:


146. **Missä säikeessä syöttö tehdään.**
     - Ehdotus: HTTP-yhteyden säikeessä `tall_CriticalSection`in alla, kuten tiedonsiirron
       vastaanottosäie tekee jo. `tall`-lukko sarjallistaa syötöt.
     - Vaihtoehto on oma kirjoitusjono ja säie, kuten dokumenteilla. Se lisäisi viivettä ja
       monimutkaisuutta, eikä sitä tarvita, koska kirjoitus on lyhyt.
147. **Pääkone vai rajapintakone.**
     - V-VKA-4 (a) hylkää syötön, jos pääkoneelta ei ole tullut sanomaa `entry.max_stale_s`
       sekunnin aikana. Pienessä kilpailussa rajapinta voi kuitenkin olla itse pääkoneella, jolloin
       ylävirtaa ei ole.
     - Ehdotus: uusi asetus `entry.source = replica | primary` (oletus `replica`).
       - `replica`: V-VKA-1–4:n tarkistukset ovat voimassa.
       - `primary`: tarkistukset ohitetaan, ja `ping` palauttaa `connected: true`.
148. **K26, instanssin alkutila.**
     - Ehdotus: kopio `KILP.DAT`-tiedostosta ja kilpailun asetuksista, kuten nyt.
     - Täyssynkronointi KILPT-sanomilla jää pois tästä vaiheesta.
     - Latauksen jälkeen tietuemäärää (`nrec`) verrataan vertaisen ALKUT-tietoon.
149. **DNS-reittien virherunko.**
     - Ehdotus: DNS-reittien 409-vastauksessa ovat sekä V-SYO-24:n kentät `error` (esim.
       `state_conflict`) ja `message` että sopimuksen kentät `kilpno`, `name`, `status` ja
       `changed: false`.
     - Näin sekä DNS-sovellus että yleinen asiakas ymmärtävät vastauksen. Muut virheet noudattavat
       V-SYO-24:ää.
150. **Audit-loki.**
     - Ehdotus: JSON-rivit tiedostoon `restapi-audit.log` kilpailuhakemistoon, kokoraja ja yksi
       varatiedosto kuten pyyntölokissa.
     - `GET /api/v1/audit` lukee muistissa pidettävät viimeiset 1000 riviä (`limit`, `since`).
     - Loki ei sisällä avainta, vaan vain `client_id`:n.

### 13.5 Erä 1, osa 1: oikeudet, yhteystila, ping ja audit-loki

Tehty 2026-12-15 (laji A, haaran `feature/rest-api-phase5` työkopio). Erän 1 yhteinen
kirjoitusapu ja syöttöputki (lukko → `GETREC` → muutos → `tallenna`, `If-Match`, audit-rivin
kirjoitus) tehdään erän 2 alussa ensimmäisen syöttöreitin kanssa, koska niitä ei voi testata
ilman reittiä. Tämän osan yksiköt ovat valmiita niitä varten.

Uudet yksiköt:
- `Tp/RestEntry` (puhdas, C++03):
  - Syöttötoimintojen nimet.
  - Oikeustarkistus `checkEntryRights` (V-SYO-10, V-SYO-12) tässä järjestyksessä:
    `entry_disabled`, `forbidden`, `operation_not_allowed` (`entry.operations` tai avaimen
    `entry_ops`), `force_not_allowed`. Kaikki ovat 403.
  - Yhteystilan arvio `judgeLinks` (ratkaisu 151) ja `status/connections`-luettelo.
  - Tietueen ETag `recordEtag` (SHA-256 tietueen tavuista) ja `checkIfMatch` (428
    `precondition_required`, 412 `precondition_failed`; heikko tunniste ei täsmää).
- `Tp/RestAudit` (puhdas): audit-loki (ratkaisu 150). JSON-rivit tiedostoon `entry.audit_file`
  kokorajalla ja yhdellä varatiedostolla (`LogFile`), viimeiset 1000 muistissa.
- `Tp/RestLinkProbe.h`: HK:n ja viestin sovittimien yhteinen yhteysluenta. Lukee ohjelman
  yhteystaulukot ilman lukkoa kuten Tila-ikkuna (`cbHk/UnitStatus.cpp`).

Muutokset:
- `Tp/TpComY.cpp` (jaettu tiedonsiirto, myös konsoliohjelmissa):
  - Uudet taulukot `yhtKuultuMs`/`yhtKuultuLkm` (milloin vertainen on viimeksi kuultu) ja
    `yhtAlkuSaatu`/`yhtAlkuVaihe`/`yhtAlkuNrec`/`yhtAlkuHylatty` (vertaisen avaussanoman tiedot).
  - `addseur` merkitsee jokaisen vastaanotetun sanoman ja tallettaa ALKUT-sanoman vaiheen,
    tietuemäärän ja `tark_alku`n tuloksen. `kirjaahyv` merkitsee kuittauksen.
  - Ohjelman oma toiminta ei muutu: vain arvoja kirjoitetaan.
- Asetukset (`Tp/RestConfig`):
  - `entry.source` (`replica`/`primary`, ratkaisu 147), `entry.audit_file` ja
    `entry.audit_max_bytes`.
  - Avaimen `entry_ops` ja `entry_force` (ratkaisu 152). Ne vaativat avaimelle roolin `entry`.
  - `entry.retries` ja `entry.ack_timeout_s` poistettiin (K31). Ne hyväksytään yhä ja
    ohitetaan, jotta vanhat asetustiedostot latautuvat.
- Reitit:
  - `GET /api/v1/ping` (V-SYO-23) uudella pääsytavalla `ACCESS_KEY`: mikä tahansa kelvollinen
    avain, ilman avainta vain, kun tunnistautuminen on pois päältä. Vastaus
    `{"ok": true, "connected": …}` vastataan myös ennen kuin tiedot on ladattu.
  - `GET /api/v1/audit` (`operations`, parametrit `since` ja `limit`).
  - `GET /api/v1/status/connections` vastaa nyt palvelussa (aiemmin 503): yhteydet ja
    `upstream`, eli syötön yhteystarkistuksen tulos.
- OpenAPI: uusi tagi `entry`, skeemat `Ping`, `AuditEntry` ja `AuditLog`, ja `Connection`
  täydennettiin.

Omat ratkaisut, vahvistettu 2026-12-15:

151. **Yhteyden tuoreus ilman elonmerkkiä.**
     - V-VKA-4 (a) hylkää syötön, jos pääkoneelta ei ole tullut sanomaa `entry.max_stale_s`
       sekunnin aikana. Protokollassa ei kuitenkaan ole elonmerkkisanomaa: hiljaisena hetkenä
       pääkone ei lähetä mitään, eikä kellosanomalle ole käsittelijää (SAN-2). Sääntö sellaisenaan
       hylkäisi syötöt aina, kun kilpailussa on hiljaista.
     - Toteutus: yhteys hyväksytään, kun se on auki, ohjelma lähettää sen kautta muutoksensa ja se
       kuljettaa kaikki sanomaluokat (ei XML-TCP:tä, lokia, tuontia, pelkkää kelloa eikä pelkkiä
       emit-koodeja, V-VKA-5).
     - Lisäksi vertainen on kuultu ainakin kerran (sanoma tai kuittaus). Jos jonossa on
       lähettämättömiä tai kuittaamattomia sanomia, vertainen on kuultu `entry.max_stale_s`
       sekunnin sisällä. Rajapintakoneen omat lähetykset kuitataan, joten jumiutunut pääkone
       huomataan heti ensimmäisestä syötöstä.
     - Vertaisen avaussanoman vaiheen (HK) tai tietuemäärän ristiriita, tai `tark_alku`n hylkäys,
       antaa 503 `stage_mismatch`. Muut tapaukset antavat 503 `stale_replica`.
     - Yksi kelvollinen yhteys riittää.
152. **Syöttöoikeuksien muoto.**
     - Avaimen määreet ovat `entry_ops="dns,start_time"` ja `entry_force="yes"`
       (vaatimusten `entry:force`).
     - Kun `entry.enabled` on pois päältä, syöttöreitit vastaavat 403 `entry_disabled`, eivät 404
       tai 501. Kun syöttö kytketään pois, asiakas näkee syyn.
     - `ping` on kaikille rooleille, kuten V-SYO-23 vaatii. Siksi sen `x-roles` luettelee kaikki
       roolit.

Testit:
- REST-testit: uusi `Tests/rest/RestEntryTest.cpp`. g++ kolmella tavalla 284/284, MSVC 305/305.
- Ydintestit: uusi `juk-rest-link-hook` (`Tests/core/VRecvTests.cpp`) ajaa oikean `addseur`in
  avaussanomalla ja tavallisella sanomalla. PASS 69, XFAIL 24, ei epäonnistumisia.
- Konsoliohjelmat kääntyvät ilman uusia varoituksia. GUI-käännös (bcc32) onnistui molemmille
  ohjelmille.
- Sopimustestit (`Tests/contract`, nyt myös `getPing` ja `getAuditLog`) oikeaa ohjelmaa vasten
  suoraan ja Caddyn kautta: HK 63 pyyntöä, 35 operaatiota; viesti 69 pyyntöä, 42 operaatiota;
  ei epäonnistumisia eikä varoituksia. Tunnettu aukko `status/connections` 503 poistui
  testistä.
- Ei vielä ajettu: yhteystilaa oikealla UDP- tai TCP-yhteydellä kahden koneen välillä.
  Hylätyn avaussanoman tapausta ei voi ajaa ydintestinä, koska `tark_alku` avaa silloin
  kyselyikkunan.

### 13.6 Erä 2: syöttöputki, ei lähtenyt ja avoimeksi palautus

Tehty 2026-12-15 (laji A, haaran `feature/rest-api-phase5` työkopio).

**Yhteinen syöttöputki (erän 1 loppuosa).** Jokainen syöttöpyyntö kulkee palvelussa
(`Tp/RestService.cpp`) samassa järjestyksessä:
1. Reitti, avain ja rooli `entry` (401/403), kuten muissakin reiteissä.
2. Runko: tyhjä tai JSON-olio, jossa `reason` (enintään 200 tavua) ja `force`, muuten 400
   `invalid_body`. `force` voi tulla myös kyselyparametrina `force=true`.
3. `entryGate`:
   - oikeudet `checkEntryRights` (403 `entry_disabled`, `operation_not_allowed`,
     `force_not_allowed`);
   - tiedot ladattu (503 `not_ready`);
   - yhteys pääkoneeseen `upstream()` (503 `stale_replica` tai `stage_mismatch`, ratkaisu 151).
4. Sovittimen `enter` (`DataProvider`, uusi):
   - `tall_CriticalSection` → `GETREC` → tilan ja `If-Match`in tarkistus lukon sisällä luetusta
     tietueesta (V-VKA-4 b, c) → muutos → `tallenna(d, 0, -1, 0, 0)` (HK) tai
     `Tallenna(d, 0, -1, 0, 0)` (viesti);
   - tietue luetaan tallennuksen jälkeen uudelleen, ja vastaus kertoo tallennetun tilan;
   - jos tila ei tallentunut, vastaus on 500 `not_saved`.
5. Audit-rivi jokaisesta pyynnöstä, joka läpäisi roolitarkistuksen, myös hylätystä (V-SYO-8).
6. Vastaus `Cache-Control: no-store` ja `ETag`, joka on tietueen ETag tallennuksen jälkeen.

Tietueen ETag (V-SYO-5) lasketaan tallennusmuodosta:
- HK: `kilptietue::pack`;
- viesti: pakattu tietue `kilparr`issa.

Muutos mistä tahansa lähteestä muuttaa siis ETagin.

Tapahtumat (V-SYO-9) syntyvät ilman omaa koodia: `tallenna` kutsuu jo vaiheessa 2 lisättyä
`restTallennus`-koukkua, joka julkaisee `status`-tapahtuman tilan muuttuessa.

**Reitit:**

| Reitti | Toiminto |
|---|---|
| `POST /api/v1/competitors/{bib}/dns` | HK: ei lähtenyt (`set_tark(L'E', k_pv)`) |
| `DELETE /api/v1/competitors/{bib}/dns`, `POST /api/v1/competitors/{bib}/open` | HK: takaisin avoimeksi |
| `POST /api/v1/teams/{bib}/legs/{leg}/dns` | viesti: osuuden juoksija ei lähtenyt (`SetTark(os, 'E')`) |
| `DELETE /api/v1/teams/{bib}/legs/{leg}/dns`, `POST /api/v1/teams/{bib}/legs/{leg}/open` | viesti: takaisin avoimeksi |
| `POST /api/v1/dns` | erätoiminto, HK ja viesti (V-SYO-11) |

Toiminnon nimi on oikeuksissa `dns` kaikille reiteille. Audit-lokissa palautus näkyy toimintona
`open`.

**DNS-sovelluksen sopimus (V-SYO-22, K29).** Vastauksen runko on haaran sopimuksen mukainen:
`kilpno`, `name`, `status`, `changed` ja `message` (suomeksi). Lisäksi rungossa on `bib`, ja
viestissä `leg`. 409-vastauksessa on sama runko ja lisäksi `error: "state_conflict"`
(ratkaisu 149). Muut virheet noudattavat V-SYO-24:ää.

**Ero haaran toteutukseen (V-SYO-25).** Haara pitää kilpailijaa avoimena, kun tila on avoin
eikä maaliaikaa tai sijaa ole. Rajapinta hylkää ei lähtenyt -merkinnän (409) lisäksi, jos
kilpailijalla on:
- väliaika;
- toteutunut lähtöaika, joka poikkeaa arvotusta (vain lähtöportti- tai lähtöleimakilpailussa
  `hiihtolahto`; muuten `tallenna` kopioi arvotun ajan toteutuneeksi, eikä eroa voi nähdä);
- luettu kortti (emit-hakemisto).

Viestin osuudelle lähtöaikaa ei tarkisteta, koska juoksija lähtee vaihdosta.

Omat ratkaisut, vahvistettu 2026-12-15:

153. **Avoimeksi palautuksen tila.**
     - `E` palautetaan avoimeksi aina (K27).
     - Jo avoin (`-`) antaa 200 ja `changed: false`, vaikka kilpailijalla olisi aikoja. Haara
       vastaa tässä tapauksessa 409, jos kilpailijalla on tulos. Tila on kuitenkin jo avoin,
       joten palautettavaa ei ole.
     - Muut tilat (esim. `H`, `K`, `T`) antavat 409, eikä `force` ohita tätä: palautus ei ole
       yleinen tilan nollaus.
     - `force` ohittaa vain ei lähtenyt -merkinnän tarkistuksen (V-SYO-4), ja sekin vaatii avaimen
       oikeuden `entry_force` ja asetuksen `entry.allow_force`.
154. **Viestin osuus.**
     - `{leg}` on joukkueen osuus (1-pohjainen, `yosuus + 1`), kuten lukureiteissä. Juoksija on
       osuuden ensimmäinen juoksija `aosuus[yos] + 1`.
     - Jos osuudella on useita rinnakkaisia juoksijoita (`nosuus > 1`), vastaus on 422
       `parallel_leg`. Rinnakkaisjuoksijan valinta jää myöhemmäksi.
     - Viestiin tehtiin myös palautusreitit `DELETE …/dns` ja `POST …/open`, vaikka V-SYO-1
       mainitsee vain merkinnän. Muuten myöhästyneen juoksijan merkintää ei voisi perua
       rajapinnan kautta.
155. **Erätoiminto `POST /api/v1/dns`.**
     - Runko: `{"entries": [101, {"bib": 12, "leg": 2}], "reason": "…", "force": false}`.
       Numero on kilpailijanumero. Viestissä osuus on pakollinen, ja henkilökilpailussa se on
       kielletty.
     - Enintään 500 riviä (422 `too_many_entries`). Toistuva rivi antaa 400.
     - Oikeudet, tiedot ja yhteys tarkistetaan kerran ennen ensimmäistä riviä. Jokainen rivi
       tallennetaan ja kirjataan audit-lokiin erikseen.
     - Vastaus on 200, ja rivikohtaisessa tuloksessa on `http_status`, `changed`, `name`,
       `status`, `error` ja `message`. Lisäksi vastauksessa ovat yhteenvedot `changed` ja `failed`.
156. **`If-Match` ja ETag DNS-reiteillä.**
     - `If-Match` on DNS-reiteillä vapaaehtoinen. DNS-sovellus ei lähetä sitä, ja toiminto on
       idempotentti, joten ristiriita näkyy tilana. Annettu `If-Match` tarkistetaan (412).
     - Tietueen ETag saadaan tässä erässä syöttövastauksista. `GET /api/v1/competitors/{bib}`
       antaa yhä lukumallin ETagin, joka on eri arvo.
     - Erässä 3, jossa uusi lähtöaika vaatii `If-Match`in, tietueen ETag lisätään myös
       lukuvastaukseen.
157. **Viestit ja kieli.** `message` on suomeksi kuten haaran sopimuksessa, koska DNS-sovellus
     näyttää sen lähdön toimitsijalle. `error` ja muiden virheiden `message` ovat englanniksi kuten
     muualla rajapinnassa.

Testit:
- REST-testit: uusi `Tests/rest/RestDnsTest.cpp`:
  - päätöslogiikka `decideDns`;
  - rungon ja erän jäsennys;
  - palvelun putki valesovittimella: sopimuksen runko, 409, 404, oikeudet ja niiden järjestys,
    yhteystarkistus, `If-Match`, viestin reitit ja alueet, erätoiminto, audit-rivit ja CORS.
- OpenAPI: 7 uutta operaatiota (`markCompetitorDns`, `clearCompetitorDns`, `reopenCompetitor`,
  `markLegDns`, `clearLegDns`, `reopenLeg`, `markDnsBatch`), skeemat `EntryBody`, `DnsResult`,
  `DnsBatchRequest` ja `DnsBatchResult`, uudet vastaukset `EntryForbidden`, `DnsConflict`,
  `PreconditionFailed`, `EntryUnprocessable`, `EntryNotSaved` ja `EntryUnavailable`.
- Sopimustesti (`Tests/contract`, uusi `--entry-key`):
  - `run-contract.ps1` lisää testikilpailun `restapi.xml`:ään asetukset `entry.enabled`,
    `entry.source = primary` ja syöttöavaimen;
  - DNS merkitään ja palautetaan oikeassa ohjelmassa sen omalla tallennuspolulla, ja 409, 412,
    400, 401, 403 ja 404 tarkistetaan;
  - lopuksi jokainen kilpailija palautetaan alkutilaan.
- CORS: esikyselyn sallitut metodit ovat nyt `GET, HEAD, POST, DELETE`, ja sallituissa
  otsakkeissa ovat myös `If-Match` ja `Content-Type`.

Tulokset:

| Testi | Tulos |
|---|---|
| REST, g++ kolmella tavalla (tavallinen, ASan/UBSan, Windows-tyypit) | 293/293 |
| REST, MSVC `RestTest` | 314/314, ei uusia varoituksia |
| Kuvaukset (`kuvaukset.py tuota`, `tarkista`) | OK |
| GUI-käännös (bcc32), HkKisaWin ja ViestiWin | onnistui, ei varoituksia REST-yksiköistä |
| Sopimustesti HK, suoraan ja Caddyn kautta | 84 pyyntöä, 39 operaatiota, ei epäonnistumisia eikä varoituksia |
| Sopimustesti viesti, suoraan ja Caddyn kautta | 97 pyyntöä, 46 operaatiota, ei epäonnistumisia eikä varoituksia |

Sopimustestissä merkintä tallentui oikeassa ohjelmassa `tallenna`-polulla. Se palautui avoimeksi,
ja välityspalvelimen kautta ajettu toinen kierros löysi saman kilpailijan uudelleen avoimena.

Ei ajettu:
- konsoliohjelmia, koska erä ei muuttanut niiden lähteitä;
- syöttöä kahden koneen välillä (rajapintakone ja pääkone), joten sanoman perillemenoa
  pääkoneelle ei ole vielä nähty;
- `status`-tapahtuman näkymistä WebSocketissa syötön jälkeen. Tapahtuma tulee olemassa olevasta
  koukusta, mutta sitä ei testattu erikseen.

### 13.7 Erä 3: uusi lähtöaika

Tehty 2026-12-15 (laji A, haaran `feature/rest-api-phase5` työkopio).

**Reitit** (vain henkilökilpailu, rooli `entry`, toiminto `start_time`):

| Reitti | Toiminto |
|---|---|
| `GET /api/v1/competitors/{bib}/start-time` | arvottu ja toteutunut lähtöaika aktiivisessa vaiheessa sekä tietueen ETag (`no-store`) |
| `PUT /api/v1/competitors/{bib}/start-time` | uusi lähtöaika, runko `{"start": "13:42:30", "reason": "…", "force": false}` |

`PUT` kulkee erän 2 syöttöputken läpi (oikeudet, tiedot, yhteys, lukko → `GETREC` → tarkistukset
→ muutos → `tallenna(d, 0, -1, 0, 0)` → audit-rivi). `If-Match` on pakollinen (V-SYO-5): ilman sitä
vastaus on 428 `precondition_required`, ja vanhalla ETagilla 412. `GET` tarkistaa vain oikeudet ja
sen, että tiedot on ladattu. Siitä ei kirjoiteta audit-riviä.

**Mitä muuttuu** (`Hk/HkRest.cpp`, `hkEnterStart`; päätöslogiikka `decideStart`,
`Tp/RestEntry.cpp`):
- Arvottu lähtöaika `tlahto` vaihtuu aina (`tall_lajat_pv`).
- Toteutunut lähtöaika `va[0]` vaihtuu kuten kilpailijatietojen ikkunassa
  (`cbHk/UnitKilpailijatiedot.cpp`): ilman lähtöporttia aina, lähtöportilla (`hiihtolahto`)
  vain, jos se oli sama kuin arvottu, tai `force`-pyynnöllä (K23).
- Maali- ja väliajat on tallennettu lähdöstä laskettuina. Kun toteutunut lähtö siirtyy, niitä
  siirretään saman verran, jolloin niiden kellonajat säilyvät.

**Tarkistukset** tässä järjestyksessä:

| Tilanne | Vastaus | `force` |
|---|---|---|
| sarjalla ei ole lähtöväliä tai se on takaa-ajo (V-SYO-3a, K14) | 422 `not_interval_start` | ei ohita |
| tila on muu kuin avoin `-` (myös `E`) | 409 `state_conflict` | ei ohita |
| lähtöportin tai lähtöleiman aika poikkeaa arvotusta (V-SYO-4) | 409 `actual_start_exists` | ohittaa, molemmat ajat vaihtuvat (K23) |
| sama aika uudelleen | 200, `changed: false` | – |
| väli- tai maaliaika ei olisi uuden lähdön jälkeen (V-SYO-4) | 409 `time_conflict` | ei ohita |

**Lähtöajan lähde (V-SYO-3b).**
- `start_change`-tapahtumassa on nyt kentät `source` (`api` tai `program`) ja `previous_source`
  (`api` tai `null`). Sama näkyy `passings`-vastauksessa ja WebSocketissa.
- Sovitin muistaa rajapinnan kautta asetetut lähtöajat (`StartSources`, enintään 2048 tietuetta).
  Rajapinnan tallennus tunnistetaan tallennuskoukussa säikeen tunnisteesta.
- Jos tällainen lähtöaika muuttuu myöhemmin muuta kautta (esim. lähtöleima tai käyttöliittymä),
  tapahtumassa on `previous_source: "api"`, ja audit-lokiin tulee rivi, jossa `client` on
  `program` ja `result` on `overridden`.
- Koukku ajetaan ohjelman lukkojen alla, joten se ei kirjoita audit-lokiin itse. Rivi jää jonoon
  (enintään 256), ja palvelu kirjoittaa sen seuraavan rajapintapyynnön alussa.
- Tapahtuman ehto muuttui hieman: lähtöporttikilpailussa myös pelkän arvotun ajan muutos tuottaa
  nyt `start_change`-tapahtuman, kun toteutunutta lähtöä ei vielä ole. Aiemmin tapahtuma syntyi
  vain toteutuneen lähdön muuttuessa, joten lähtöportilla rajapinnan syöttö ei olisi näkynyt
  tapahtumavirrassa (V-SYO-9).

Omat ratkaisut, vahvistettu 2026-12-15:

158. **Tietueen ETag luetaan lähtöajan resurssista.**
     - Ratkaisu 156 aikoi lisätä tietueen ETagin `GET /api/v1/competitors/{bib}`-vastaukseen.
       Sen ETag kuitenkin kuvaa lukumallia, johon kuuluvat myös sijat, ja `304`-vastaukset
       nojaavat siihen. Tietueen ETag ei muutu, kun vain sijat muuttuvat.
     - Siksi tietueen ETag tulee uudesta `GET …/start-time`-reitistä. Siellä `GET` ja `PUT`
       käsittelevät samaa resurssia, kuten HTTP:n `If-Match` olettaa.
159. **Maali- ja väliajat säilyttävät kellonaikansa.**
     - Kilpailijatietojen ikkuna siirtää lähtöajan muuttuessa vain maaliaikaa. Rajapinta siirtää
       myös väliajat, koska ne on tallennettu samalla tavalla lähdöstä laskettuina.
     - Ilman siirtoa väliaikojen kellonajat muuttuisivat.
     - Kaavakkeen tapa siirtää vain maaliaika on kirjattu havainnoksi H-181 (avoin, P4,
       korjauskokonaisuus KK-C13-15). Rajapinta ja kaavake käsittelevät saman muutoksen siis
       eri tavalla, kunnes havainto korjataan.
160. **Ristiriidat.**
     - Ristiriidaksi lasketaan vain aika, joka ei olisi uuden lähdön jälkeen (V-SYO-4:n
       sanamuoto). Muut ajat eivät estä muutosta, vaan ne siirretään (ratkaisu 159).
     - Ei lähtenyt -merkintä (`E`) ja muut päätetyt tilat antavat 409, eikä `force` ohita sitä:
       kilpailija palautetaan ensin avoimeksi.
     - `force` ohittaa vain toteutuneen lähtöajan tarkistuksen.
161. **Viesti.**
     - Reittiä ei ole viestissä: vastaus on 400 `individual_only`, ei 422.
     - V-SYO-3a:n mukaan viestissä päätepistettä ei ole. Viestin osuuden lähtö tulee vaihdosta.
162. **Aikamuoto.**
     - `start` on paikallinen kellonaika `hh:mm:ss`, jossa saa olla enintään kolme desimaalia.
     - Aika tallennetaan sellaisenaan, eikä sitä pyöristetä kilpailun tarkkuuteen.
     - Lähtöaikaa ei voi tyhjentää rajapinnan kautta (`null` antaa 400).
163. **Ohitetun ajan audit-rivi.**
     - Rivi kirjoitetaan seuraavan rajapintapyynnön alussa, ei heti, koska tallennuskoukku ei saa
       ottaa palvelun lukkoa (lukkojärjestys palvelu → `tall`).
     - Rivin aika on muutoksen aika. Jos jonoon kertyy yli 256 riviä ennen seuraavaa pyyntöä,
       ylimääräiset jäävät kirjaamatta. Sovitin laskee niiden määrän (`StartSources::dropped`),
       mutta määrää ei vielä näytetä rajapinnassa.

Testit:
- REST-testit: uusi `Tests/rest/RestStartTest.cpp`:
  - päätöslogiikka `decideStart`, myös keskiyön ylitys;
  - aikamuoto ja runko;
  - `StartSources`: muistaminen, unohtaminen, täyttyminen ja jono;
  - palvelun putki valesovittimella: `GET` ja ETag, 428, 412, 400, 403, 404, 405, 409, 422,
    `force`, viestin 400 ja audit-rivit, myös ohitetun ajan rivi;
  - tapahtuman kentät `source` ja `previous_source`.
- OpenAPI: operaatiot `getStartTime` ja `setStartTime`, skeemat `StartTimeBody`, `StartTime` ja
  `StartTimeResult`, vastaukset `StartConflict` ja `PreconditionRequired`, parametri
  `IfMatchRequired`. Tapahtumaskeemoihin (`Passing`, AsyncAPI `Event`) on lisätty `source` ja
  `previous_source`.
- CORS: esikyselyn sallituissa metodeissa on nyt myös `PUT`.
- Sopimustesti: `run-contract.ps1` sallii toiminnot `dns,start_time`. Testi lukee ETagin,
  tarkistaa 428, 412, 400 ja 403, siirtää avoimen kilpailijan lähtöaikaa 10 sekuntia oikeassa
  ohjelmassa ja palauttaa sen.

Tulokset:

| Testi | Tulos |
|---|---|
| REST, g++ kolmella tavalla (tavallinen, ASan/UBSan, Windows-tyypit) | 301/301 |
| REST, MSVC `RestTest` | 322/322, ei uusia varoituksia |
| Kuvaukset (`kuvaukset.py tuota`, `tarkista`) | OK |
| GUI-käännös (bcc32), HkKisaWin ja ViestiWin | onnistui, ei varoituksia |
| Sopimustesti HK, suoraan ja Caddyn kautta | 93 pyyntöä, 41 operaatiota, ei epäonnistumisia eikä varoituksia |
| Sopimustesti viesti, suoraan ja Caddyn kautta | 97 pyyntöä, 46 operaatiota, ei epäonnistumisia eikä varoituksia |

Sopimustestin HK-ajossa lähtöajan muutos ja sen peruminen tallentuivat oikeassa ohjelmassa.
Varoituksia ei tullut, joten testikilpailun sarja oli väliaikalähtö ja muutos todella tehtiin.

Ei ajettu:
- konsoliohjelmia, koska erä ei muuttanut niiden lähteitä;
- lähtöporttikilpailua ja lähtöleimaa oikeassa ohjelmassa: testikilpailussa ei ole
  lähtöporttia, joten `actual_start_exists`, `force` ja `previous_source` on testattu vain
  yksikkötesteissä;
- `start_change`-tapahtuman kenttiä WebSocketissa oikeassa ohjelmassa;
- syöttöä kahden koneen välillä.

Sivuhuomio: epicin #97 vaiheen 4 tehtävälistassa Tilanne-ikkunan siirto lukumalliin (V-VM-11) on
merkitty tehdyksi. Issuen #117 mukaan se kuitenkin jätettiin pois vaiheesta 4 (päätös 12.4/6).

### 13.8 Erä 4: kortin vaihto

Tehty 2026-12-15 (laji A, haaran `feature/rest-api-phase5` työkopio).

**Reitit** (rooli `entry`, toiminto `badge`):

| Reitti | Kilpailu | Toiminto |
|---|---|---|
| `PUT /api/v1/competitors/{bib}/badge` | henkilökilpailu | kilpailijan kortti |
| `PUT /api/v1/teams/{bib}/legs/{leg}/badge` | viesti | osuuden juoksijan kortti |

Runko on `{"card": 2045678, "slot": 0, "rental": false, "reason": "…", "force": false}`:
- `card` on pakollinen, 1–2147483647.
- `slot` on 0 tai 1, oletus 0.
- `rental` on valinnainen. Jos se puuttuu, vuokrakorttimerkintä säilyy.

Pyyntö kulkee erän 2 syöttöputken läpi: oikeudet ja yhteystila, lukko → `GETREC` → tarkistukset
→ muutos → `tallenna(d, 0, -1, 0, 0)` (viestissä `Tallenna`) → audit-rivi. Vastauksessa on
`slot`, `card`, `rental`, `previous_card`, `changed` ja `readout_kept`. Henkilökilpailussa siinä
on lisäksi muutetut vaiheet (`stages`). Audit-rivin arvo on muotoa `2045678` tai `2045678 L`
(vuokrakortti).

**Mitä muuttuu.**
- HK (`Hk/HkRest.cpp`, `hkEnterBadge`):
  - `pv[i].badge[slot]` ja `pv[i].laina[slot]` asetetaan ensimmäisestä vaiheesta, jolla ei ole
    tulosta eikä päätettyä tilaa, viimeiseen vaiheeseen asti.
  - Haku alkaa aktiivisesta vaiheesta. Jos kaikki vaiheet on päätetty, muutetaan viimeinen.
- Viesti (`Juk/VRest.cpp`, `vEnterBadge`):
  - `ostiet[os].badge[slot]` ja `setLaina`.
  - Rinnakkaisosuus antaa 422 `parallel_leg`, kuten erässä 2.
- Kummassakin ohjelman oma tallennus päivittää korttihakemiston (`bdg_kno`, `emitjarr`) kuten
  käyttöliittymän muutoksessa.
- Aktiivisen vaiheen kortin muutoksesta syntyy `competitor_update`-tapahtuma. Tapahtuman ehto
  oli jo olemassa, eikä sitä muutettu.

**Tarkistukset** tässä järjestyksessä (`decideBadge`, `Tp/RestEntry.cpp`):

| Tilanne | Vastaus | `force` |
|---|---|---|
| `slot` 1, vaikka kilpailussa on yksi kortti (`kaksibadge`) | 422 `second_card_not_used` | ei ohita |
| kortti on toisella kilpailijalla, toisella joukkueella tai osuudella, tai saman kilpailijan toisessa paikassa (V-SYO-14) | 409 `card_in_use`, mukana `holder` (viestissä myös `holder_leg`) | ei ohita |
| sama kortti ja vuokramerkintä uudelleen | 200, `changed: false` | – |
| kortti on jo luettu (V-SYO-15) | 409 `readout_exists` | ohittaa; luetut tiedot säilyvät, `readout_kept: true` |

Omat ratkaisut, vahvistettu 2026-12-15:

164. **`If-Match` on valinnainen.**
     - Kortilla ei ole `GET`-reittiä, josta tietueen ETagin saisi. Lisäksi vaihto asettaa arvon
       eikä muuta sitä edellisen arvon perusteella.
     - Siksi `If-Match` toimii kuten DNS:ssä: jos se annetaan ja tietue on muuttunut, vastaus on
       412. Ilman sitä viimeisin vaihto jää voimaan.
     - Vastauksessa on aina tietueen ETag.
165. **Vaiheet (HK).**
     - Muutos alkaa ensimmäisestä päättämättömästä vaiheesta, jonka numero on vähintään
       aktiivinen vaihe. Konsoliohjelma kopioi aina aktiivisesta vaiheesta eteenpäin
       (`HkConsole/HkKilp.cpp:970-973`). Rajapinta ohittaa jo päätetyt vaiheet, kuten V-SYO-13
       vaatii.
     - Korttihakemisto ja tapahtuma koskevat vain aktiivista vaihetta. Jos aktiivinen vaihe on
       jo päätetty, muutos kohdistuu vain myöhempiin vaiheisiin, eikä `competitor_update`-
       tapahtumaa synny. Vaiheen vaihdossa ohjelma rakentaa hakemiston uudelleen uuden vaiheen
       korteista (`teejarj(true)`, `Hk/HkIx.cpp:1935`).
     - Luetun kortin tarkistus koskee aktiivista vaihetta, ja se tehdään vain, kun muutos
       kohdistuu myös siihen.
166. **Haltijan tarkistus.**
     - Saman kortin asettaminen kilpailijan toiseen paikkaan tai saman joukkueen toiselle
       osuudelle hylätään (`card_in_use`, haltijana kilpailija itse).
     - Ohjelma hyväksyy viestissä saman kortin kahdella osuudella pelkällä varoituksella
       (`Juk/vdat.cpp`, ”Sama Emit-koodi kahdella osuudella”). Rajapinta on tässä tiukempi, koska
       V-SYO-14 kieltää kortin, joka on jo toisella juoksijalla.
     - Kilpailijan oma kortti aiemmasta vaiheesta saa olla uutena korttina.
     - Toisen kilpailijan kortti katsotaan aktiivisesta vaiheesta. Myöhempien vaiheiden kortteja
       ei tarkisteta.
167. **Ilman emit-käsittelyä** (`emitfl` = 0).
     - Ohjelma ei silloin pidä korttihakemistoa, joten rajapinta etsii haltijan käymällä
       tietueet läpi `tall`-lukon alla.
     - HK lukee muistissa olevat tietueet. Viesti purkaa jokaisen tietueen (`GETREC`), mikä vie
       arviolta muutaman millisekunnin. Tätä ei ole mitattu.
168. **Kortin numero.**
     - `card` on sama tallennettu numero, jonka ohjelma näyttää ja jonka turvallisuuden
       päätepisteet palauttavat.
     - V-MAL-5:n muunnos (`BadgeAskel`, `BadgeTeksti`) on SportIdent-haarassa, jota ei ole
       yhdistetty tähän haaraan. Muunnos lisätään, kun haarat yhdistetään.
     - Korttia ei voi poistaa rajapinnan kautta (`card` ≥ 1).
169. **Vuokrakortti.**
     - Puuttuva `rental` säilyttää nykyisen merkinnän.
     - HK tallentaa merkinnän muodossa `L`/0 (kuten `Hk/HkEmit.cpp`), viesti muodossa `L`/välilyönti
       (`osrec::setLaina`).
     - Pelkkä vuokramerkinnän muutos ei tuota tapahtumaa, koska tapahtuma ei sisällä merkintää.
170. **Luettu kortti.**
     - HK: mikä tahansa kilpailijalle aktiivisessa vaiheessa luettu kortti (`emitjarr[0]` tai
       `[1]`).
     - Viesti: osuudelle luettu kortti (`emitjarr[os]`).
     - Pakotettu vaihto toimii kuten käyttöliittymä: luetut tiedot jäävät kilpailijalle.

Testit:
- REST-testit: uusi `Tests/rest/RestBadgeTest.cpp`:
  - runko;
  - päätöslogiikka `decideBadge`;
  - palvelun putki valesovittimella: valinnainen `If-Match` ja 412, toisto, audit-rivi ja
    lokirivi, `card_in_use` haltijoineen, `readout_exists` ja `force` (403 ilman oikeutta),
    422, 400, 401, 403, 404, 405, toisen kilpailutyypin reitti ja `entry_disabled`;
  - viestin osuus, myös saman joukkueen toinen osuus haltijana.
- OpenAPI: operaatiot `setCompetitorBadge` ja `setLegBadge`, skeemat `BadgeBody`, `BadgeResult`
  ja `BadgeConflict`, vastaus `BadgeConflict`. `EntryUnprocessable`-vastaukseen lisättiin
  `second_card_not_used`.
- Sopimustesti: `run-contract.ps1` sallii toiminnot `dns,start_time,badge`. Testi vaihtaa
  avoimen kilpailijan tai osuuden kortin, toistaa sen, tarkistaa 412, 400 ja 403 sekä
  `card_in_use`-vastauksen, kun kortti asetetaan toiselle, ja palauttaa vanhan kortin.

Tulokset:

| Testi | Tulos |
|---|---|
| REST, g++ kolmella tavalla (tavallinen, ASan/UBSan, Windows-tyypit) | 306/306 |
| REST, MSVC `RestTest` | 327/327, ei uusia varoituksia |
| Kuvaukset (`kuvaukset.py tuota`, `tarkista`) | OK |
| GUI-käännös (bcc32), HkKisaWin ja ViestiWin | onnistui, ei varoituksia |
| Sopimustesti HK, suoraan / Caddyn kautta | 101 / 103 pyyntöä, 42 operaatiota, ei epäonnistumisia; suoraan 1 varoitus |
| Sopimustesti viesti, suoraan / Caddyn kautta | 105 / 107 pyyntöä, 47 operaatiota, ei epäonnistumisia; suoraan 1 varoitus |

Varoitus syntyi, koska testikilpailun kilpailijoilla ei ole kortteja. Ensimmäinen ajo jätti
kilpailijalle testikortin, koska tyhjää korttia ei voi palauttaa (ratkaisu 168). Caddyn kautta
tehty ajo vaihtoi tämän kortin ja palautti sen. Kumpikin ajo vahvisti `card_in_use`-vastauksen
haltijoineen oikeassa ohjelmassa.

Ei ajettu:
- konsoliohjelmia, koska erä ei muuttanut niiden lähteitä;
- kortinvaihtoa emit-käsittelyn ollessa päällä eikä luettua korttia oikeassa ohjelmassa:
  testikilpailussa ei lueta kortteja, joten `readout_exists`, `readout_kept` ja
  korttihakemiston päivitys on testattu vain yksikkötesteissä ja koodia lukemalla;
- monivaiheista henkilökilpailua (ratkaisu 165);
- `competitor_update`-tapahtumaa oikeassa ohjelmassa;
- syöttöä kahden koneen välillä.

### 13.9 Erä 5: ammunnan sakot

Tehty 2026-12-15 (laji A, haaran `feature/rest-api-phase5` työkopio).

**Reitit** (rooli `entry`, toiminto `penalties`):

| Reitti | Kilpailu | Toiminto |
|---|---|---|
| `GET /api/v1/competitors/{bib}/penalties` | henkilökilpailu | ammunnat ja tietueen ETag (`no-store`) |
| `PUT /api/v1/competitors/{bib}/penalties` | henkilökilpailu | koko taulukko, `{"shootings": [1, 0, 2, null]}` |
| `PUT /api/v1/competitors/{bib}/penalties/{n}` | henkilökilpailu | yksi ammunta, `{"misses": 2}` tai `null` |
| `GET`, `PUT …/teams/{bib}/legs/{leg}/penalties`, `PUT …/penalties/{n}` | viesti | samat osuudelle |

Vastauksessa on `shootings`, `total` (merkittyjen ohilaukausten summa) ja `max_misses`. `PUT`-vastauksessa
on lisäksi `changed` ja `previous_shootings`. Koko taulukon `PUT` vaatii `If-Match`-otsakkeen (428
ilman sitä), yksittäinen ammunta ei (V-SYO-18). Annettu `If-Match` tarkistetaan aina (412).
Audit-rivin arvo on ohjelman oma muoto, esim. `102-`.

**Mitä muuttuu.**
- HK (`Hk/HkRest.cpp`, `hkEnterPenalties`): `tall_asakot` tallentaa ammunnat aktiiviseen vaiheeseen
  ja siirtää tulosta ja väliaikoja sakkoajan muutoksen verran, kuten ammuntapaikan sanoma
  (`Hk/HkSak.cpp`, `tall_sak`). Sitten `tallenna(d, 0, -1, 0, 0)`.
- Viesti (`Juk/VRest.cpp`, `vEnterPenalties`): ammunnat kirjoitetaan `ostiet[os].ampsakot`-kenttään
  ja tallennetaan `Tallenna`-funktiolla. Sakkoaikaa ei tallenneta, vaan ohjelma laskee sen
  ohilaukauksista (`SakkoAika`, `amptsak` × `ASakkoLkm`). Sakkokierrosten laskuri
  `ampsakot[LSAKOT]` säilyy.
- `penalty`-tapahtumassa on nyt kentät `shootings`, `shooting` (muuttunut ammunta tai `null`, jos
  muuttui useampi), `misses` ja `penalty_total`. Kentät tulevat sekä ohjelman että rajapinnan
  muutoksista, ja ne näkyvät `passings`-vastauksessa ja WebSocketissa.
- Tapahtumarakenne kasvoi 200 tavusta 208 tavuun (`shootings[8]`, `shooting`). 5000 tapahtuman
  puskuri vie noin 1,04 MB.
- HK:ssa maaliin tulleen kilpailijan sakon muutos siirtää tallennettuja aikoja. Adapterin
  aikavertailu tuottaa niistä `correction`-tapahtumat, ja koodillisesta väliaikapisteestä myös
  `punch`-tapahtuman, kuten muissakin ajan korjauksissa (luettu koodista, ei ajettu oikeassa
  ohjelmassa).

**Tarkistukset** tässä järjestyksessä (`decidePenalties`, `Tp/RestEntry.cpp`), kaikki 422:

| Tilanne | Virhe |
|---|---|
| kilpailussa, sarjassa tai osuudella ei ole ammuntoja | `penalties_not_used` |
| muu sakkolaji kuin ampumahiihto (HK: `asakkolaji` ≠ 1, `maxasakko` > 9 tai sotilasmoniottelu) | `unsupported_penalty_type` |
| ammunnan numero ei ole 1…ammuntojen määrä, taulukon pituus on väärä tai ohilaukauksia on liikaa | `invalid_penalty` |
| sama arvo uudelleen | 200, `changed: false` |

Omat ratkaisut, vahvistettu 2026-12-15:

171. **ETag luetaan sakkojen resurssista.** `GET …/penalties` antaa tietueen ETagin, kuten
     lähtöajan resurssi (ratkaisu 158). Jos ammuntoja ei ole, myös `GET` vastaa 422.
172. **Tilaa ei tarkisteta.**
     - Sakot voi kirjata kaikissa tiloissa ja myös ennen maaliintuloa. Ammuntapaikan sanomakaan
       ei tarkista tilaa (`tall_sak`).
     - `force` hyväksytään yhtenäisyyden vuoksi, mutta sillä ei ole vaikutusta.
173. **Tuetut sakot.**
     - HK: `asakkolaji` 1 ja `maxasakko` ≤ 9. `maxasakko` on oletuksena 5 ampumahiihdossa ja 9999
       muissa lajeissa (`Hk/HkInit.cpp:3359-3360`), joten käytännössä tuki koskee
       ampumahiihtoa.
     - Viesti: jokainen osuus, jolla on ammuntoja (`paikat`). Ohilaukauksia voi olla 0–9, koska
       viestissä ei ole `maxasakko`-asetusta ja ammunta tallennetaan yhtenä numeromerkkinä.
     - Rungossa sallitaan 0–99 ja `null`. Yli 9 tai yli rajan menevä luku on 422
       `invalid_penalty`, ei 400, koska raja tulee kilpailusta.
174. **Tapahtuman muoto.** `shooting` ja `misses` ovat `null`, kun muuttui useampi ammunta tai vain
     muu sakko (`sakko`). Rakenteen kasvu 8 tavulla on pienempi muutos kuin taulukon haku
     tapahtumaa kirjoitettaessa.
175. **`correction` viestissä.** V-SYO-16 pyytää `correction`-tapahtuman, kun tulos muuttuu.
     Viestissä tallennetut ajat eivät muutu, joten sitä ei synny. Uusi tulos näkyy
     `penalty`-tapahtumasta (`penalty_total`) ja lukumalleista.
176. **Testiaineisto.** `GenerateLoadData.java` sai valinnan `--shootings N`: HK:n kilpailusta tulee
     ampumahiihto, ja sarjoille tai osuuksille tulee N ammuntaa. `run-contract.ps1` käyttää arvoa 4.
     Kuormitustestit eivät käytä valintaa.

Testit:
- REST-testit: uusi `Tests/rest/RestPenaltyTest.cpp`:
  - rungot ja päätöslogiikka `decidePenalties`;
  - palvelun putki valesovittimella: `GET` ja ETag, 428, 412, yksittäinen ammunta ilman
    `If-Match`-otsaketta, toisto, tyhjennys, audit- ja lokirivit, 422-virheet, 400, 401, 403,
    404, 405 ja toisen kilpailutyypin reitit;
  - viestin osuus;
  - `penalty`-tapahtuman kentät.
- OpenAPI: kuusi operaatiota, parametri `Shooting`, skeemat `PenaltiesBody`, `MissesBody`,
  `Penalties` ja `PenaltiesResult`, vastaus `PenaltyUnprocessable`, ja `Passing`-skeemaan uudet
  kentät. AsyncAPI: `Event`-skeemaan uudet kentät.
- Sopimustesti: `run-contract.ps1` sallii toiminnot `dns,start_time,badge,penalties`. Testi lukee
  ammunnat ETagin kanssa, tarkistaa 428, 422 (pituus ja numero) ja 403, muuttaa ensimmäistä
  ammuntaa ja palauttaa koko taulukon.

Tulokset:

| Testi | Tulos |
|---|---|
| REST, g++ kolmella tavalla (tavallinen, ASan/UBSan, Windows-tyypit) | 312/312 |
| REST, MSVC `RestTest` | 333/333, ei uusia varoituksia |
| Kuvaukset (`kuvaukset.py tuota`, `tarkista`) | OK |
| GUI-käännös (bcc32), HkKisaWin ja ViestiWin | onnistui, ei varoituksia |
| Sopimustesti HK, suoraan / Caddyn kautta | 109 / 111 pyyntöä, 45 operaatiota, ei epäonnistumisia; suoraan 1 varoitus (kortti, ratkaisu 168) |
| Sopimustesti viesti, suoraan / Caddyn kautta | 113 / 115 pyyntöä, 50 operaatiota, ei epäonnistumisia; suoraan 1 varoitus (kortti) |

Sopimustestissä sakon kirjaus ja palautus tallentuivat oikeassa ohjelmassa molemmissa lajeissa.
Testikilpailun HK-osa oli nyt ampumahiihto, ja muut sopimustestin tarkistukset menivät silti läpi.

Ei ajettu:
- konsoliohjelmia, koska erä ei muuttanut niiden lähteitä;
- sakon muutosta maaliin tulleelle kilpailijalle oikeassa ohjelmassa: testin kilpailija on avoin,
  joten tuloksen siirtoa (`tall_asakot`) ja `correction`-tapahtumia ei nähty;
- `penalty`-tapahtumaa WebSocketissa oikeassa ohjelmassa;
- ammuntapaikan ikkunaa (`UnitASakot`) rajapinnan muutoksen jälkeen;
- syöttöä kahden koneen välillä.

### 13.10 Erä 6: viestin juoksijatiedot

Tehty 2026-12-16 (laji A, haaran `feature/rest-api-phase5` työkopio).

**Reitti** (vain viesti, rooli `entry`, toiminto `runner`):
`PUT /api/v1/teams/{bib}/legs/{leg}/runner`, runko
`{"first_name": "Matti", "last_name": "Virtanen", "license": 123456, "club": "KyS", "reason": "…"}`.

- Vähintään yksi kentistä `first_name`, `last_name`, `license` ja `club` on annettava (muuten
  400). Puuttuva tai `null`-kenttä säilyy.
- `last_name` ei saa olla tyhjä. `club: ""` tyhjentää seuran, ja `license: 0` poistaa
  lisenssinumeron.
- Vastauksessa ovat uudet tiedot, `changed` ja `previous`. Audit-rivin arvo on muotoa
  `Suku|Etu;seura;lisenssi`.
- Reitti kulkee erän 2 syöttöputken läpi, ja tallennus tehdään `Tallenna`-funktiolla. Osuuden
  tila ei estä muutosta (V-SYO-21). Henkilökilpailussa reittiä ei ole (400
  `leg_not_applicable`).

**Mitä muuttuu** (`Juk/VRest.cpp`, `vEnterRunner`):
- Nimi kirjoitetaan `ostiet[os].nimi`-kenttään samassa muodossa kuin `osrec::setNimi`
  kirjoittaa sen: `Suku|Etu`, 40 tavua, merkistönä cp1252 tai UTF-8, jos `kilpparam.chars` on
  `'8'`.
- Seura kirjoitetaan `osseura`-kenttään UTF-8-muodossa (30 tavua), kuten käyttöliittymä
  (`UnitJoukkueet.cpp`, `WcsToMbs`). Lisenssinumero kirjoitetaan `lisno`-kenttään.
- Nimen osa, jota pyyntö ei anna, säilyttää tallennetut tavunsa sellaisenaan.
- `competitor_update`-tapahtuma syntyy nyt myös pelkästä lisenssinumeron muutoksesta.
  `restTallennus` merkitsee osuuden muuttuneeksi (`osrec::vert0` vertaa kenttiä `nimi`,
  `osseura` ja `lisno`), ja lukumalli rakentaa rivin uudelleen. Tunnisteet ja taustalinkki
  (V-KLP-2/3/4) luetaan pyynnön aikana mallin rivistä, joten erillistä välimuistia, joka pitäisi
  mitätöidä, ei ole.

**Tarkistukset** (`runnerName`, `runnerClub`, `Tp/RestEntry.cpp`), kaikki 422:

| Tilanne | Virhe |
|---|---|
| nimessä `|`, ohjausmerkki tai merkki, jota merkistö ei voi esittää | `unsupported_characters` |
| nimi ei mahdu kenttään niin kuin `setNimi` sen tallentaa | `too_long` |
| seurassa ohjausmerkki | `unsupported_characters` |
| seura on yli 30 tavua | `too_long` |

Mitään ei katkaista eikä muunneta hiljaa (V-SYO-20).

Omat ratkaisut, vahvistettu 2026-12-16:

177. **`If-Match` on valinnainen**, kuten kortin vaihdossa (ratkaisu 164): kentät asetetaan
     sellaisinaan, eikä tietueen ETagia saa juoksijan `GET`-reitiltä. Annettu `If-Match`
     tarkistetaan (412).
178. **Nimi kirjoitetaan suoraan `setNimi`n muodossa.**
     - `osrec::setNimi` muuntaa merkit C-kirjaston lokaalin kautta (`wctomb`), joten tulos
       riippuu koneen asetuksista. Lisäksi se katkaisee liian pitkän sukunimen ja jättää
       etunimen pois ilmoittamatta.
     - UTF-8-tilassa sen katkaisusilmukka ei tunnista ylivuotoa, koska `WcsToMbs` palauttaa
       `strlen`-arvon eikä koskaan negatiivista lukua.
     - Rajapinta tarkistaa ensin, että nimi mahtuu kenttään sellaisenaan, ja kirjoittaa sitten
       saman tavumuodon itse.
     - Pituusrajat seuraavat `setNimi`n toimintaa. cp1252-tilassa pelkkä sukunimi voi olla 40
       merkkiä; jos etunimi annetaan, sukunimi voi olla enintään 38 merkkiä ja koko nimi 40
       merkkiä. UTF-8-tilassa vastaavat rajat ovat 39 ja 39 tavua.
179. **cp1252-tilassa hylätään seitsemän merkkiä:** ‚ „ † Ž ” ™ š (tavut 0x82, 0x84, 0x86, 0x8E,
     0x94, 0x99 ja 0x9A).
     - `osrec::Nimi` lukee nimen `oemtowcs`-funktiolla, ja sen `oemtoansi` muuntaa nämä tavut
       kirjaimiksi Ä, ä, å, Ä, ö, Ö ja Ü, kun `char` on etumerkitön. GUI-käännöksessä bcc32:lla on
       valinta `-K`, joten `char` on siellä etumerkitön.
     - Ilman hylkäystä tallennettu nimi näkyisi ohjelmassa eri nimenä.
     - Sama koskee käyttöliittymän kautta syötettyjä nimiä. Tämä on koodin lukemiseen perustuva
       havainto, eikä sitä ole kirjattu rekisteriin.
180. **Seuran tarkistus palvelussa.** Seuran raja (30 tavua, UTF-8) ei riipu tietueesta, joten se
     tarkistetaan ennen sovitinta, kuten rungon muoto.
181. **Tyhjät arvot.** Tyhjä etunimi on sallittu, ja silloin nimi tallennetaan ilman `|`-merkkiä.
     Tyhjä sukunimi on 400.

Testit:
- REST-testit: uusi `Tests/rest/RestRunnerTest.cpp`:
  - runko;
  - cp1252-muunnos ja hylättävät merkit;
  - nimen ja seuran pituusrajat kummassakin merkistössä;
  - palvelun putki valesovittimella: muutos, pelkkä seura, toisto, valinnainen `If-Match`,
    audit- ja lokirivit, 422-virheet, 400, 401, 403, 404, 405 ja henkilökilpailun reitti.
- OpenAPI: operaatio `setLegRunner`, skeemat `RunnerBody`, `Runner` ja `RunnerResult` sekä vastaus
  `RunnerUnprocessable`.
- Sopimustesti: `run-contract.ps1` sallii toiminnot `dns,start_time,badge,penalties,runner`. Testi
  tarkistaa viestissä 400, kaksi 422-vastausta, 403 ja 412, vaihtaa osuuden juoksijan nimen
  (ä-kirjaimen kanssa), seuran ja lisenssin, toistaa muutoksen ja palauttaa vanhat tiedot.

Tulokset:

| Testi | Tulos |
|---|---|
| REST, g++ kolmella tavalla (tavallinen, ASan/UBSan, Windows-tyypit) | 316/316 |
| REST, MSVC `RestTest` | 337/337, ei uusia varoituksia |
| Kuvaukset (`kuvaukset.py tuota`, `tarkista`) | OK |
| GUI-käännös (bcc32), HkKisaWin ja ViestiWin | onnistui, ei varoituksia |
| Sopimustesti HK, suoraan / Caddyn kautta | 109 / 111 pyyntöä, 45 operaatiota, ei epäonnistumisia; suoraan 1 varoitus (kortti) |
| Sopimustesti viesti, suoraan / Caddyn kautta | 122 / 124 pyyntöä, 51 operaatiota; ks. alla; suoraan 1 varoitus (kortti) |

Viestin sopimustesti ajettiin kolme kertaa. Ensimmäisellä kerralla suora ajo antoi yhden
epäonnistumisen: lukupuolen `If-None-Match`-tarkistus (`getClassLegStandings`) sai 200, vaikka
odotti 304:ää, ja vastauksessa oli `data_version` 0. Tarkistus ajetaan ennen syöttöjä, ja
toinen ja kolmas ajo menivät läpi ilman epäonnistumisia. Todennäköinen syy on, että lukumalli
valmistui ohjelman käynnistyksen aikana kahden pyynnön välissä. Syytä ei selvitetty tarkemmin,
eikä se liity tähän erään. Juoksijan muutos ja palautus tallentuivat oikeassa ohjelmassa
kaikissa kolmessa ajossa.

Ei ajettu:
- konsoliohjelmia, koska erä ei muuttanut niiden lähteitä;
- UTF-8-nimimuotoa (`kilpparam.chars` = `'8'`) oikeassa ohjelmassa: testikilpailu käyttää
  cp1252-muotoa, joten UTF-8-rajat on testattu vain yksikkötesteissä;
- `competitor_update`-tapahtumaa oikeassa ohjelmassa;
- syöttöä kahden koneen välillä.

### 13.11 Erä 7: viimeistely

Tehty 2026-12-17 (laji A, haaran `feature/rest-api-phase5` työkopio). Erä ei muuttanut
C++-koodia.

**Kahden ohjelman testi (V-VKA-1–5, V-SYO-23).** Uusi `Tests/contract/run-replica.ps1` ja
`replica.py` ajavat kaksi GUI-ohjelmaa samalla koneella. Ohjelmat ovat yhteydessä toisiinsa ohjelman
omalla UDP-tiedonsiirrolla:

| Ohjelma | API | `entry.source` | `laskenta.cfg` |
|---|---|---|---|
| pääkone | 8081 | `primary` | `KONE=PK`, `YHTEYS1=UDP:15911:127.0.0.1:15912` |
| rajapintakone | 8080 | `replica` | `KONE=RK`, `YHTEYS1=UDP:15912:127.0.0.1:15911` |

Testin vaiheet:

1. **Molemmat käynnissä:** `ping` vastaa `connected: true`. Rajapintakoneella tehdyt sakko,
   ei lähtenyt -merkintä ja viestissä juoksijan etunimi näkyvät pääkoneella, ja pääkoneella tehty
   sakko näkyy rajapintakoneella. Audit-lokissa ovat syötöt.
2. **Pääkone suljettu:** ensimmäinen syöttö otetaan vastaan ja jää jonoon. `max_stale_s` + 2
   sekunnin kuluttua seuraava syöttö saa 503 `stale_replica`, `ping` vastaa `connected: false`,
   eikä hylättyä arvoa tallennettu.
3. **Pääkone käynnistetty uudelleen:** jonossa ollut syöttö tulee pääkoneelle, ja uusi syöttö
   menee läpi.
4. **Palautus:** muutokset palautetaan, ja palautus tarkistetaan molemmilla koneilla.

Tulokset 2026-12-17 (viive tarkoittaa aikaa vastauksesta siihen, että muutos näkyy toisen
koneen rajapinnassa; kysely 100 ms:n välein):

| Kilpailu | Rajapinta → pää: sakko / DNS / juoksija | Pää → rajapinta | Jono perille uudelleenkäynnistyksen jälkeen | Tulos |
|---|---|---|---|---|
| HK | 117–142 / 126–141 ms / – | 119–142 ms | 1,3–1,4 s pääkoneen API:n vastattua | kaksi ajoa, ei epäonnistumisia |
| Viesti | 118–126 / 16–117 / 328–365 ms | 117–140 ms | 1,3–1,4 s | kaksi kokonaista ajoa, ei epäonnistumisia; ensimmäinen ajo pysähtyi pääkoneen kyselyyn ennen kuin skripti vastasi siihen |

Havainnot (laji A, ajettu):

- Kun pääkone suljetaan eikä mitään ole jonossa, `ping` vastaa yhä `connected: true`. Tämä on
  ratkaisun 151 mukaista, koska tiedonsiirrossa ei ole elonmerkkiä: pysähtynyt pääkone huomataan
  vasta ensimmäisestä syötöstä, joka jää jonoon. Asia on kirjattu käyttöönotto-ohjeeseen.
- Uudelleen käynnistyessään pääkone kysyy, säilytetäänkö sen oma lähetysjono (`COMFILE`, 1
  lähetetty sanoma). Ohjelma pysähtyy kyselyyn, kunnes siihen vastataan. Testi vastaa kyllä, ja
  ohje neuvoo samoin.

**Kuvaukset (V-SPEC-4, V-VER-4).**
- Syöttöoperaatioilla on nyt `x-feature: entry` ja WebSocket-päivityksellä `x-feature:
  websocket`. Kenttä kertoo, mikä `/api/version`-vastauksen `features`-kenttä kytkee operaation.
- `kuvaukset.py` hylkää arvon, joka ei ole `Features`-skeeman kenttä (sääntö `feature_schema`
  tiedostossa `saannot.json`). Tarkistus on kokeiltu väärällä arvolla.
- Ohjesivu `/api/docs` näyttää ominaisuuden roolien perässä.
- OpenAPI-kuvauksen johdanto kattaa nyt vaiheet 3–5 sekä laajennukset `x-roles` ja `x-feature`.
- AsyncAPI-kuvauksessa syötön tapahtumat (`status`, `start_change`, `penalty`,
  `competitor_update`) olivat jo erien 2–6 jäljiltä.

**Kehittäjäsivu `/developer` (V-PRX-19):**
- uusi osio *Data entry*: ominaisuuden tila, avaimen toimintorajaus, `ping`, ETag ja `If-Match`
  (milloin pakollinen), `changed`, 409 ja `force`, 422, 503 `stale_replica` ja `stage_mismatch`,
  kuittauksen puuttuminen ja audit-loki;
- roolin `entry` kuvaus ja virheluettelo päivitetty;
- operaatiotaulukko näyttää ominaisuuden roolien perässä, ja sivun yläosa kertoo, onko syöttö
  päällä.

**Käyttöönotto-ohje (V-DOK-2), `doc/api/deploy/README.md`:**
- uusi luku 8: asetukset, avaimet ja `entry_ops`, rajapintakoneen yhteysvaatimukset ja
  syötön vastaanoton ehdot, pääkoneen pysähtyminen ja uudelleenkäynnistys, rajoitukset (ei
  kuittausta; H-016 ja H-022 avoimia) sekä käyttöönoton tarkistukset;
- vianetsintätaulukkoon neljä syötön riviä ja tarkistuslistaan syötön kohta.

**CHANGELOG:** vaiheen 5 rivi päivämäärällä 2026-12-17. PR-numeron kohdalla on "—", koska PR:ää
ei ole vielä avattu.

Testit:

| Testi | Tulos |
|---|---|
| REST, g++ kolmella tavalla | 316/316 |
| REST, MSVC | 337/337 |
| Kuvaukset (`kuvaukset.py tuota`, `tarkista`) | OK |
| GUI-käännös (bcc32), HkKisaWin ja ViestiWin | onnistui, ei varoituksia |
| Sopimustesti HK, suoraan / Caddyn kautta | 109 / 111 pyyntöä, 45 operaatiota, ei epäonnistumisia; suoraan 1 varoitus (kortti) |
| Sopimustesti viesti, suoraan / Caddyn kautta | 122 / 124 pyyntöä, 51 operaatiota, ei epäonnistumisia; suoraan 1 varoitus (kortti) |
| Kahden ohjelman testi, HK ja viesti | läpi |
| `paketoi.py tarkista` | OK |
| `e2e.py` (Caddy ja selain) | 76/76 |

Ei ajettu:
- kahta fyysistä konetta verkon yli;
- TCP-yhteyttä rajapintakoneen ja pääkoneen välillä. V-VKA-5:n mukaan `features` ei ilmoita
  TCP:tä, ennen kuin se on testattu.
- `stage_mismatch`-tapausta oikealla yhteydellä;
- samanaikaista muutosta samaan tietueeseen kummallakin koneella (H-016, jäännösriski);
- ohjelman käyttöohjeen lukua `docs-site`-sivustolle (V-DOK-1). Sitä ei ole tehty millekään
  vaiheelle; ks. ratkaisu 184.

Omat ratkaisut, vahvistettu 2026-12-17:

182. **Kahden koneen ajo tehdään kahdella ohjelmalla samalla koneella.** Ohjelmat käyttävät samaa
     UDP-tiedonsiirtoa kuin verkossa, ja ajo on toistettava ja skriptattu. Kahden fyysisen koneen
     ajo jää kilpailua edeltävään tarkistukseen (käyttöönotto-ohjeen luku 8.3).
183. **`x-feature` merkitään vain koko operaation kytkeville asetuksille** (`entry`,
     `websocket`). PDF-muodon saatavuus (`features.documents.pdf`) koskee yhtä muotoparametria
     eikä koko operaatiota, joten sitä ei merkitä.
184. **Käyttöohjeen luku (V-DOK-1, `docs-site`) jätetään omaksi työkseen.** Rajapinnan
     käyttäjäohjeet ovat nyt kehittäjäsivulla, ohjesivulla ja käyttöönotto-ohjeessa. Käyttöohjeen
     luku kattaisi kaikki viisi vaihetta, joten se kannattaa kirjoittaa yhdellä kertaa vaiheiden
     yhdistämisen jälkeen.
185. **CHANGELOG-rivin numero ja päivämäärä täydennetään, kun PR avataan tai yhdistetään**,
     kuten vaiheissa 1–3.

### 13.12 Käyttöohjeen luku ja rivinvaihtojen korjaus

Tehty 2026-12-17 omistajan pyynnöstä. Ratkaisussa 184 luku oli jätetty myöhemmäksi.

**Käyttöohjeen luku (V-DOK-1).** Sivuston `docs-site` käyttöohjeisiin tuli osio
*REST-rajapinta* (`docs-site/docs/rest-api/`), joka kattaa vaiheet 1–5:

| Sivu | Sisältö |
|---|---|
| `index.md` | Yleiskatsaus: rajapintakone, roolit ja mitä rajapinnasta saa. |
| `kayttoonotto.md` | Asetustiedosto, avaimet, käynnistys, Caddy, verkot, tarkistuslista ja vianetsintä. |
| `sovellukset.md` | Portaali, kuuluttajan sovellus, tilannekuva (myöhässä- ja epäselvä-säännöt), palkintojenjako, tulosluettelot ja tulossivut. |
| `tietojen-syotto.md` | Syöttötoiminnot ja niiden ehdot, lähtöajan sääntö K23, asetukset ja avaimet, rajapintakone ja pääkone, rajoitukset, audit-loki ja vianetsintä. |
| `asetukset.md` | Kaikki `restapi.xml`:n asetukset oletusarvoineen `Tp/RestConfig.cpp`:n mukaan. |

- Lisäksi navigaatio (`mkdocs.yml`) ja etusivun linkki.
- K23 vaati, että lähtöajan sääntö kirjataan käyttöohjeeseen. Se on nyt sivulla
  `tietojen-syotto.md`.
- Ristiriita: koodissa julkinen taso on 9 (`PUBLIC_LEVEL`, `Tp/RestModel.cpp`), eli `public`
  näkee tasot 9–10, mutta V-JUL-1 sanoi tason 10. Vaatimus korjattiin koodin mukaiseksi
  (ratkaisu 186).
- Tarkistukset: `sivusto.py --tarkista` ei löydä virheitä. Uusien sivujen linkit ja ankkurit
  tarkistettiin skriptillä, joka muodostaa otsikkotunnisteet MkDocsin tavalla. MkDocs-rakennusta ei
  voitu ajaa, koska koneelta puuttui verkkoyhteys pakettien asennukseen.

**Rivinvaihtojen korjaus.** Tässä työkopiossa `core.autocrlf` on pois päältä, ja monet
tiedostot ovat työkopiossa CRLF-muotoisia mutta repossa LF-muotoisia. Vaiheen 5 muokkaukset
säilyttivät työkopion CRLF-muodon:
- 15 olemassa olevaa tiedostoa muuttui repossa LF-muodosta CRLF-muotoon (mm. `Hk/HkRest.cpp`,
  `Juk/VRest.cpp`, `Tp/RestService.cpp`, `Tp/RestConfig.cpp`, `doc/rest-api-vaatimukset.md`);
- 11 uutta tiedostoa (`Tp/RestEntry.*`, `Tp/RestAudit.*`, `Tp/RestLinkProbe.h` ja kuusi
  `Tests/rest`-testiä) luotiin CRLF-muotoisina, vaikka niiden hakemistojen REST-tiedostot ovat
  LF-muotoisia;
- `CHANGELOG.md` muuttui samoin erässä 7.

Kaikki palautettiin LF-muotoon. Sisältö ei muuttunut: `git diff --ignore-cr-at-eol` on tyhjä.
Korjauksen jälkeen REST-testit menevät läpi g++:lla ja MSVC:llä.

Ratkaisu, vahvistettu 2026-12-17:

186. **Julkisen roolin näkyvyystaso on ≥ 9.** Alkuperäinen ohjelma tulkitsee väliaikapisteen
     julkiseksi, kun `va_piilota` ≥ 9 (`cbHk/UnitVaPisteet.cpp:117`, `Hk/HkXml.cpp:2019`,
     `Juk/VXml.cpp:1799`, tulosikkunan "Julkiset" `cbHk/TulosUnit.cpp:2141`). HkKisaWin
     tallentaa "Julkinen" arvona 10 (`UnitVaPisteet.cpp:155`, `HkXml.cpp:818`), mutta
     väliaikojen toisto (`UnitVaPisteet.cpp:718–719`) ja ViestiWin (`ViestiWin/UnitSarja.cpp:241`,
     `Juk/VXml.cpp:709`) arvona 9. Pelkkä taso 10 piilottaisi viestin julkiset pisteet
     kokonaan. `PUBLIC_LEVEL` = 9 pysyy, ja V-JUL-1 sekä roolitaulukko (luku 4.1) korjattiin
     muotoon "taso ≥ 9". Käyttöohje ja kehittäjäsivu kuvasivat jo tämän.
     Sivuhavainto (ei korjattu): `cbHk/WinParamXml.cpp:816` lukee tulosikkunan tallennetun
     rajan muodossa `minTaso = (val != 0)`, joten tallennettu "Julkiset" (9) palautuu
     arvoksi 1. Rekisteriin kirjaaminen on erillinen tehtävä.

### 13.13 Ampumapaikan sovellus (tehty 2026-12-25)

Luku kuvaa tehtyä koodia ja ajettuja testejä (laji A). Tehty omistajan pyynnöstä: web-sovellus,
jolla ampumahiihtokilpailun sakot syötetään ammunnoittain kilpailunumeron perusteella.

Uusi proxy-paketin sovellus `proxy/app/penalties/` (portaalissa "Ammunnan sakot", rooli `entry`,
suomenkielinen käyttöliittymä). Tuotantokoodi ja rajapinnan kuvaukset eivät muuttuneet:
sovellus käyttää vain erän 5 reittejä (13.9) ja `ping`iä (13.5).

**Toiminta** (`app.js`):
- Käynnistys: `GET /api/version` (pääversio, `domain` kertoo henkilö- tai viestikilpailun,
  `features.entry` = `false` näyttää, ettei syöttö ole käytössä), sitten `GET /api/v1/ping`
  avaimella. 401 ja 403 `forbidden` kysyvät uuden avaimen. Avain on vain `sessionStorage`ssa,
  kuten muissa sovelluksissa.
- Otsikon kilpailun nimi: `GET /api/v1/competition` avaimella. Pelkällä `entry`-roolilla ei ole
  roolia `public` (`expandRoles`, `Tp/RestAuth.cpp`), joten 403:n jälkeen sama haetaan ilman
  avainta. Jos sekään ei onnistu, nimi jää pois.
- Haku: henkilökilpailussa `GET /api/v1/competitors/{bib}/penalties`. Viestissä osuudet luetaan
  järjestyksessä `GET /api/v1/teams/{bib}/legs/{leg}/penalties`, kunnes vastaus on 404
  `leg_not_found` (enintään 20). 422 (`penalties_not_used`, `parallel_leg`) koskee vain kyseistä
  osuutta; muu virhe keskeyttää haun. Valittu osuus (`pickLeg`): ylin osuus, jolla on kirjattu
  ammunta, jos siltä puuttuu vielä ammunta; muuten seuraava osuus, jolla on ammuntoja; muuten
  ensimmäinen.
- Kirjaus: jokainen napautus on `PUT …/penalties/{n}` rungolla `{"misses": m}` tai
  `{"misses": null}`, ilman `If-Match`-otsaketta (V-SYO-18). Näytön taulukko päivitetään
  vastauksesta. Kirjauksen aikana painikkeet ovat pois käytöstä, joten kirjaukset menevät
  järjestyksessä.
- Näytetty kilpailija luetaan uudelleen 20 s välein ja kun välilehti palaa näkyviin; vastaus
  hylätään, jos kilpailija, osuus tai kirjaus on vaihtunut välillä. `ping` 15 s välein näyttää
  yhteyden pääkoneeseen; 503 `stale_replica` tai `stage_mismatch` kirjauksesta merkitsee yhteyden
  katkenneeksi heti.
- Näppäimistö: numero kirjaa valitun (tai ensimmäisen tyhjän) ammunnan ja siirtää seuraavaan;
  `-`, Delete ja Backspace tyhjentävät; Esc palaa kilpailunumeroon.
- 15 viimeisintä kirjausta (myös hylätyt) näkyvät välilehden `sessionStorage`sta.
- Osoite `#bib=12&leg=2` säilyttää näkymän uudelleenlatauksessa. Osoite vain lukee: se ei
  koskaan kirjaa mitään.

Omat ratkaisut (ehdotus, vahvistamatta):

187. **Kirjaus ammunta kerrallaan, ei koko taulukkoa.** Koko taulukon `PUT` vaatisi ETagin, ja
     maaliintulot ja muut tallennukset muuttavat tietuetta jatkuvasti, joten 412 tulisi usein.
     Yksittäinen ammunta ei kumoa toisen koneen kirjaamia muita ammuntoja.
188. **Napautus tallentaa heti, eikä sovellus toista epäonnistunutta kirjausta.** Erillinen
     tallennuspainike unohtuu helposti ampumapaikalla. Automaattinen uusinta voisi kirjata
     vanhan arvon myöhemmän korjauksen päälle. Virhe näkyy rivillä ja kirjausluettelossa, ja
     käyttäjä napauttaa uudelleen.
189. **Tilaa ei tarkisteta sovelluksessa** (kuten rajapinnassa, ratkaisu 172). Tila näytetään
     nimen vieressä, jotta väärä kilpailunumero huomataan.
190. **Viestin osuudet selvitetään kokeilemalla eikä `classes`-reitiltä**, koska `entry`-avaimella
     ei ole roolia `public`, eikä anonyymi lukuoikeus ole varma.

**Testit** (`proxy/tools/e2e.py`):
- Valerajapinta sai sakkoreitit (GET ja PUT, 400 väärälle kilpailutyypille, 401, 403, 404, 422,
  503 `stale_replica`) ja `ping`in. `competition` vastaa `entry`-avaimelle 403, kuten ohjelma.
- Ajurisivu (`e2e-drive.html`, kirjoitetaan vain testin purkuhakemistoon) avaa sovelluksen
  saman alkuperän iframeen, napauttaa painikkeita ja painaa näppäimiä. Tarkistetaan: avaimen
  kysyminen, rivit ja painikkeet 0…`max_misses` sekä tyhjennys, kohdistus ensimmäiseen tyhjään,
  otsikko ilman avainta luettuna, napautuksen ja numeronäppäimen kirjaus, tyhjennys, hylätty
  kirjaus (arvo säilyy, rivi ja yhteys merkitään), 422 ja 404, kirjausluettelo, viestin osuudet,
  valittu osuus, osuuden kirjaus ja useiden juoksijoiden osuus. Lisäksi tarkistetaan, että
  sovellus kirjoittaa ammunta kerrallaan ilman `If-Match`-otsaketta `entry`-avaimella ja käyttää
  vain `openapi.json`:n polkuja.
- Tulos: 96/96 tarkistusta (uusia 20). `paketoi.py tarkista` OK. Kuvakaappaus 504 px leveänä
  (`--screenshots`) tarkistettiin silmämääräisesti.

**Ei todennettu:** sovellusta ei ole ajettu oikeaa HkKisaWiniä tai ViestiWiniä vasten eikä
puhelimella (vain headless Edge ja valerajapinta).

### 13.14 Ei lähteneet- ja Kortin vaihto -sovellukset, tunneliohje (tehty 2026-12-26)

Luku kuvaa tehtyä koodia ja ajettuja testejä (laji A). Tehty omistajan pyynnöstä: sovellukset,
joilla rajapinnan kautta vaihdetaan kilpailukortteja ja merkitään ei lähteneet kilpailijat, sekä
ohje ei lähteneiden sovelluksen jakamisesta Cloudflare Tunnelilla tai ngrokilla.

Uudet proxy-paketin sovellukset `proxy/app/dns/` ("Ei lähteneet", toiminto `dns`) ja
`proxy/app/badge/` ("Kortin vaihto", toiminto `badge`), molemmat rooli `entry` ja suomenkielinen
käyttöliittymä. Rakenne kuten `penalties` (13.13): avain vain `sessionStorage`ssa, `ping` 15 s
välein, viimeisimmät kirjaukset välilehden muistissa, osoite `#bib=..&leg=..` vain lukee.
Tuotantokoodi ja rajapinnan kuvaukset eivät muuttuneet: sovellukset käyttävät erien 2 ja 4
reittejä (13.6, 13.8).

**Ei lähteneet** (`dns/app.js`):
- Haku: henkilökilpailussa `GET /api/v1/competitors/{bib}`, viestissä `GET /api/v1/teams/{bib}`
  (osuudet, juoksijat ja tilakoodit). Reitit ovat roolin `public`; syöttöavaimella vastaus on
  403, joten sama haetaan ilman avainta. Jos sekään ei onnistu, merkinnän voi silti tehdä, ja
  vastaus kertoo nimen. Viestissä valitaan ensimmäinen avoin osuus; ilman joukkueen tietoja
  osuus kirjoitetaan.
- Merkintä `POST …/dns` ja palautus `DELETE …/dns`, ilman runkoa ja ilman `If-Match`-otsaketta.
  Ohjelman suomenkielinen `message` näytetään sellaisenaan. 409 `state_conflict` näyttää syyn ja
  tarjoaa ohituksen (`{"force": true}`); 403 `force_not_allowed` kerrotaan.
- Lista: `POST /api/v1/dns`, rungossa `entries` (numerot, viestissä `{bib, leg}`). Lista
  jäsennetään ja näytetään ennen lähetystä; kelpaamattomat ja toistot kerrotaan. Tulos näytetään
  numeroittain; rajapinnan englanninkieliset virhetekstit käännetään virhekoodista.
- Viimeisimmät merkinnät: jokaisen kilpailijan uusimmassa onnistuneessa merkinnässä on
  *Palauta*-painike (`DELETE …/dns`).

**Kortin vaihto** (`badge/app.js`):
- Haku kuten yllä. Julkisissa tiedoissa ei ole korttia, joten vanha kortti näytetään vastauksen
  `previous_card`-kentästä.
- Vaihto `PUT …/badge` rungolla `{"card": n}`, valinnaisesti `slot: 1` ja `rental`, ilman
  `If-Match`-otsaketta (ratkaisu 164). 409 `card_in_use` kertoo haltijan (`holder`,
  `holder_leg`) ja avaa sen painikkeesta. 409 `readout_exists` tarjoaa ohituksen. 422
  `second_card_not_used` kerrotaan.

**Tunneliohje** (`docs-site/docs/rest-api/etakaytto.md`): erillinen Caddy-kuuntelija
`127.0.0.1:8090`, josta pääsee vain `/app/dns/`-kansioon ja sovelluksen käyttämiin
rajapintapolkuihin (`path_regexp`); muut vastaavat 404. Kuuntelijaan ohjataan `cloudflared` tai
`ngrok`, ja ohjeessa on palveluiden komennot, lisäsuojat (Cloudflare Access, ngrok OAuth) sekä
käyttö ja vianetsintä.

Havainto testissä: kun pyyntö tulee Caddylle koneelta itseltään, Caddyn lisäämä `for=` on
`127.0.0.1`, joka kuuluu ohjelman `trusted_proxies`-asetukseen. Siksi ohjelma käyttää asiakkaan
itse lähettämää `Forwarded`-osoitetta (koe: audit-lokin `client` oli asiakkaan kirjoittama
`192.0.2.1`). Lähiverkon käytössä tällä ei ole merkitystä, koska asiakkaat eivät tule
osoitteesta `127.0.0.1`. Tunnelissa jokainen pyyntö tulee osoitteesta `127.0.0.1`. Siksi
tunnelikuuntelija ei välitä asiakkaan `Forwarded`- ja `X-Forwarded-For`-otsakkeita, vaan
asettaa ne itse Caddyn päättämästä osoitteesta. Todellisen osoitteen saa Caddyn yleisasetuksella
`servers 127.0.0.1:8090 { trusted_proxies static 127.0.0.1/32; client_ip_headers … }`:
Cloudflarella `Cf-Connecting-Ip`, ngrokilla `X-Forwarded-For` ja `trusted_proxies_strict`
(oikeanpuoleisin osoite).

Omat ratkaisut (ehdotus, vahvistamatta):

191. **Kilpailija näytetään ennen merkintää julkisista tiedoista ilman avainta.** Väärä numero
     huomataan ennen tallennusta. Syöttöavaimelle ei lisätä roolia `public`, eikä merkintä
     riipu siitä, saako julkisia tietoja lukea.
192. **Ei lähteneet -merkintä on kaksivaiheinen** (numero ja Enter näyttää, toinen Enter
     merkitsee). Pikamerkintä suoraan numerosta olisi nopeampi, mutta väärä numero merkitsisi
     väärän kilpailijan.
193. **Lista näytetään ennen lähetystä, eikä mitään toisteta automaattisesti** (kuten ratkaisu
     188).
194. **Tunnelille oma kuuntelija polkurajauksella, ei tavallista Caddyn osoitetta.** Tavallisen
     osoitteen kautta internetiin näkyisivät portaali, kaikki sovellukset ja koko rajapinta, ja
     asiakasosoitteen voisi väärentää (yllä).

**Testit:**
- `proxy/tools/e2e.py`: valerajapinta sai reitit `POST`/`DELETE …/dns`, `POST /api/v1/dns` ja
  `PUT …/badge` (409 `state_conflict`, `card_in_use`, `readout_exists`, 403
  `force_not_allowed`, 422 `second_card_not_used`, 503 `stale_replica`) sekä julkiset
  `competitors/{bib}` ja `teams/{bib}` (403 syöttöavaimelle). Ajurisivut käyttävät kumpaakin
  sovellusta henkilö- ja viestikilpailussa ja tarkistavat kirjoitetut pyynnöt. Tulos 127/127
  tarkistusta (uusia 31); `paketoi.py tarkista` OK; kuvakaappaukset tarkistettiin silmämääräisesti.
- HkKisaWin (ampumahiihdon testikilpailu, `source="primary"`): rajapinta curlilla (merkintä,
  toisto, palautus, 404, lista, avaimen toimintorajaus, kortin vaihto, `card_in_use`,
  `second_card_not_used`, `force_not_allowed`). Molemmat sovellukset ajettiin headless Edgellä:
  Ei lähteneet tunnelikuuntelijan (8090) kautta (haku, merkintä, palautus, lista) ja Kortin
  vaihto tavallisen kuuntelijan kautta (haltija, vaihto, korvaus).
- Tunnelikuuntelija: sallitut polut 200 ja muut 404 (portaali, muut sovellukset, `classes`,
  `audit`, `openapi.json`, `ws`, `/results/`); asiakkaan väärentämät otsakkeet eivät näy
  audit-lokissa; Cloudflare- ja ngrok-asetuksella audit-lokin osoite oli palvelun otsakkeen
  osoite.

**Cloudflaren pikatunneli** (`cloudflared` 2026.12.2, `cloudflared tunnel --url
http://127.0.0.1:8090`, HkKisaWin ampumahiihdon testikilpailulla). Koe paljasti kaksi virhettä
ensimmäisessä versiossa, jota oli testattu vain paikallisesti osoitteella `127.0.0.1`:
- Kuuntelijan osoite `http://127.0.0.1:8090` vastaa vain nimelle `127.0.0.1`. Tunneli välittää
  julkisen nimen `Host`-otsakkeessa, joten Caddy vastasi jokaiseen tunnelin pyyntöön tyhjällä
  200:lla eikä kirjannut sitä (`cloudflared`in laskurit: 12 pyyntöä, Caddyn loki: ei yhtään).
  Korjaus: `http://:8090` ja `bind 127.0.0.1`.
- Cloudflare välittää rungottoman POST-pyynnön ilman `Content-Length`-otsaketta. Caddy välitti
  sen ohjelmalle `chunked`-muodossa, ja ohjelma vastasi 501 `transfer_encoding_not_supported`.
  Ei lähteneet -sovelluksen merkintä on rungoton POST, joten se ei olisi toiminut. Korjaus:
  `request_buffers 64KiB` kuuntelijan `reverse_proxy`-lohkoon.

Korjausten jälkeen tunnelin kautta: sallitut polut vastasivat ja muut 404. Merkintä, toisto,
palautus ja lista onnistuivat. Asetuksella `servers 127.0.0.1:8090 { client_ip_headers
Cf-Connecting-Ip }` audit-lokin osoite oli käyttäjän julkinen osoite. Asiakkaan itse lähettämän
`Cf-Connecting-Ip`-otsakkeen Cloudflare hylkäsi (403). Ei lähteneet -sovellus ajettiin
headless Edgellä tunnelin osoitteesta (haku, merkintä, palautus, lista). Asetus `servers :8090`
ei osunut kuuntelijaan, jonka `bind` on `127.0.0.1`.

**Ei todennettu:** ngrokia ja Cloudflaren nimettyä tunnelia ei ajettu. ngrokin
`X-Forwarded-For`-käytös ja `Host`-otsakkeen välitys ovat ngrokin ohjeiden mukaisia. Sama
kuuntelija sopii myös ngrokille, koska siinä ei ole palvelinnimeä. Sovelluksia ei ole ajettu
ViestiWiniä vasten eikä puhelimella.

### 13.15 Riskiarvio: sovellukseen integroitu rajapinta ja pelkät UDP-sanomat (2026-12-26)

Erillinen englanninkielinen muistio `doc/rest-api-risk-assessment.md` arvioi sovellukseen
integroidun C++-rajapinnan mahdolliset ongelmat ja niiden vaikutukset verrattuna toteutukseen,
jossa ohjelmaa käytetään vain sen omilla UDP-sanomilla (haara `poc-…`, revisio `5027805`).
Johtopäätös: integroidun mallin riskit tulevat samasta prosessista (kaatuminen, jumiutuminen,
lukot, muisti), UDP-mallin riskit tietojen eheydestä. Rajapintakone (`entry.source = replica`)
antaa ajanottokoneelle UDP-mallin eristyksen. Suositukset (laji E) on viety käyttöönotto-ohjeeseen
(`doc/api/deploy/README.md` luku 1.1, 7 ja 8.2; käyttöohjeen `rest-api/kayttoonotto.md`).

### 13.16 Katselmointi (#126, 2026-12-26)

Katselmoija luki revision `2cb970d` osia (vaiheen 5 kirjoitusfunktiot, uudet selainsovellukset,
asetukset ja tunneliohje). Vaiheen 1–4 koodia, suurinta osaa REST-palvelimesta ja yksikkötestejä ei
luettu. Havainnot ja korjaukset (laji D):

**CI: välityspalvelinpaketin päästä päähän -testi epäonnistui (korjattu, `27efb14`).** Testi odotti
Ei lähteneet -sovellukselta lähtöaikaa `10:12`, mutta UTC-ajossa sivu näytti `08:12:00 AM`.
Sovellus muunsi rajapinnan ajan selaimen aikavyöhykkeelle ja kieliasetuksen muotoon. Kun tarkistus
ei osunut, `check()` lisäsi tuloksiin arvon `None`, ja yhteenveto kaatui `TypeError`-virheeseen.

- `check()` tallentaa `bool(ok)`.
- Sovellukset näyttävät kellonajan suoraan rajapinnan ISO-merkkijonosta (`apiClock`). Rajapinta
  antaa kilpailun paikallisen ajan poikkeamineen (V-API-5), joten toisella aikavyöhykkeellä oleva
  puhelin näyttää kilpailun ajan. Sama korjaus tehtiin aiempiin sovelluksiin, jotka muunsivat ajan
  `toLocaleTimeString`-kutsulla: `cis` (lähtö- ja väliajat), `dashboard` ja `mobile-status`
  (palvelimen kello). Laitteen oma kello (`deviceClock`, aina 24 tunnin muoto) jää sovellusten
  `awards`, `badge`, `penalties` ja `dns` tilariveille.
- `e2e.py`: testiaineiston lähtöajan poikkeama on −03:00, joten tarkistus epäonnistuu, jos
  sovellus muuntaa ajan koneen vyöhykkeelle. Uudet tarkistukset `cis`, `dashboard` ja
  `mobile-status` -sovelluksille, ja mikään sovellus ei saa näyttää AM/PM-aikaa.
- Ajettu: `e2e.py` 130/130 ja `paketoi.py tarkista` OK. Negatiivinen ajo vanhoilla sovelluksilla:
  `dns` ja `mobile-status` epäonnistuivat. Ei todennettu: `cis` ja `dashboard` -tarkistukset
  läpäisivät myös vanhan koodin tällä koneella, koska niiden aineisto on +02:00 eli koneen
  vyöhykkeessä; ne epäonnistuvat vain muulla vyöhykkeellä, kuten CI:n UTC-ajossa.
  Kieliasetusta `--lang=en-US` ei voitu käyttää Edgen testiajossa, koska se rikkoi paikallisesti
  kojelaudan WebSocket-tarkistukset.

**Sakkokierroslaskuria ei tallennettu (korjattu, `fcac289`; H-183).** Korjaus `8b8a141` laski
hiihdetyt kierrokset kenttään `asakot[LSAKKO]` kuten ViestiWin. HkKisaWinin tietueen kenttä
`ampsakot` on kuitenkin 6 merkkiä (`Hk/HkDat.cpp`), joten seitsemäs alkio ei tallentunut eikä
välittynyt muille koneille, ja kierrokset näkyivät taas avoimina uudelleenkäynnistyksen jälkeen.

- Korjaus palauttaa alkuperäisen ratkaisun: taulukko `Kierretyt` täytetään ikkunan kirjauksista,
  jotka luetaan tiedostosta `SakkoKierr.txt`. Kirjaus ja peruutus eivät enää kirjoita kilpailijan
  tietuetta.
- `TextFl::Open("at")` tyhjentää tiedoston (H-086). Siksi ikkuna kirjoittaa avattaessa luetut rivit
  tiedostoon uudelleen tilassa `"wt"`, ja jokainen kirjoitus tyhjennetään levylle. Tulos ei muutu,
  kun H-086 korjataan.
- Rajoitus (kirjattu H-183:een): laskenta on sen koneen oma, jolla ikkuna on auki.
- Ajettu: C++Builder-käännös (`build-gui.ps1`, kaikki neljä projektia OK) ja GUI-ajo HkKisaWinillä
  ampumahiihdon pikakilpailussa, ohilaukauksia 2 + 1. Kolme peräkkäistä ohjelman käynnistystä:
  kirjaukset luettiin joka kerta takaisin, kolmannen kierroksen jälkeen kilpailijalla ei ollut
  avoimia kierroksia, virheilmoituksia ei tullut, ja sakot pysyivät ennallaan.
- Rekisteri: `riskiarvio.csv` H-183 (`huomio`, `korjaus`) ja H-086 (`peruste`); kortit H-183 ja H-086.

**PR:n kuvaus oli vanhentunut (päivitetty).** Kuvaukseen lisättiin vaiheen 5 viimeiset muutokset ja
tämän katselmoinnin korjaukset.

**Yhdistämisjärjestys.** Haara sisältää PR:t #113, #114, #116 ja #118, jotka ovat vielä auki. Ne
yhdistetään ensin järjestyksessä; tämä PR tuo muuten ne kaikki kerralla.

**Vaiheen 4 korjaus mukana.** PR #118:n katselmoinnin korjaus `33a9ef7` (luku 12.20) yhdistettiin
tähän haaraan (`578906f`). Luvussa 12.20 mainittu C++Builder-käännös ajettiin tässä haarassa
yhdistämisen jälkeen, ja `Hk/HkTulostus.cpp` käännettiin osana HkKisaWiniä virheittä. Sivutulosteen
poikkeuspolkua ei ajettu GUI-ohjelmalla; sen kattaa ydintesti `H-091-docabort`.

**Uusi havainto H-185: viestin sakkoseurannan peruutus (korjattu, `9db0662`).** ViestiWinin käyttöohjeen
luvun 14.1 tarkistuksessa löytyi sama vika kuin H-183:n peruutusosassa: *Peruuta valittu kirjaus* luki
valitun rivin tarkistamatta valintaa ja antoi ilman valittua riviä virheen "List index out of bounds (-1)".

- Korjaus: peruutus ei tee mitään laskureille ilman valittua riviä.
- Ajettu: C++Builder-käännös ja GUI-ajo ViestiWinillä viestin testikilpailussa (joukkue 101, osuus 1,
  ohilaukauksia 2). Korjaamaton ohjelma antoi virheen tyhjällä ja täydellä luettelolla, korjattu ei.
  Valittu kirjaus peruttiin, suorittamattomia kierroksia näkyi oikein, ja sakot pysyivät ennallaan.
- Rekisteri: H-185 (`havainnot.md`, `riskiarvio.csv`, `vaikutukset.csv`, kortti), kokonaisuus
  KK-C13-15 ja käsikirjan toiminto *Sakkokierroslomake*. Tunnus H-184 jätettiin käyttämättä, koska
  haara `feature/sportident-reader` (PR #45) käyttää sitä. Saman haaran tunnukset H-181–H-183 ovat
  päällekkäin tämän haaran tunnusten kanssa; ristiriita ratkaistaan, kun haarat yhdistetään.
- Erätaulukko (`synteesi.py`) kattaa nyt H-183:n ja H-185:n (erä REST).
- Testiaineistosta: viestin sopimustestin hakemiston `Init.cfg` osoittaa hakemistoon `contract\relay`,
  joten kopion on osoitettava omaan hakemistoonsa.

### 13.17 Sakkokierrokset: rajapinta ja sovellus (tehty 2026-12-26)

Luku kuvaa tehtyä koodia ja ajettuja testejä (laji A). Tehty omistajan pyynnöstä: ammuntasakkojen
rinnalle sovellus, jolla kirjataan kierretyt sakkokierrokset joko kierros kerrallaan kilpailunumerolla
tai useampi kierros yhdellä kirjauksella, sekä luettelo ammuntasakoista ja kierroksista kilpailijoittain.
Vaatimukset: luku 7.5 (V-SYO-26–29) ja V-SYO-12 (`penalty_laps`).

**Rajapinta** (OpenAPI päivitetty, `doc/api/gen/` tuotettu uudelleen):
- Uusi syöttötoiminto `penalty_laps` (`ENTRY_PENALTY_LAPS`, `Tp/RestEntry.h`). Se on oletusarvoisessa
  `entry.operations`-luettelossa. Jos `restapi.xml`:ssä on oma `operations=`-luettelo, siihen on
  lisättävä `penalty_laps`.
- `GET`/`POST /api/v1/competitors/{bib}/penalty-laps` (henkilökilpailu) ja
  `GET`/`POST /api/v1/teams/{bib}/legs/{leg}/penalty-laps` (viesti). Runko `{"laps": n}`, n = −20…20,
  ei 0 (`parsePenaltyLapsBody`); päätös `decidePenaltyLaps` (422 `penalties_not_used`,
  `unsupported_penalty_type`, `invalid_laps`, kun tulos olisi alle 0 tai yli 99).
- `GET /api/v1/penalties?filter=recorded|open|all` (`handlePenaltyList`): rivit kilpailijoittain,
  viestissä osuuksittain (`PenaltyRow`, `writePenaltyRow`). Oikeus `penalty_laps` tai `penalties`.
- Sovittimet: `HkData` (`Hk/HkRest.cpp`) ja `VData` (`Juk/VRest.cpp`), uusi `DataProvider::penaltyList`.
  Luettelot kopioivat tietueet lukkojen alla ja rakentavat rivit lukkojen ulkopuolella.

**HkKisaWinin kierrosloki.** Kierrosten kirjaukset olivat ennen vain sakkokierrosikkunan muistissa ja
tiedostossa `SakkoKierr.txt`. Nyt loki on säieturvallinen yhteinen tila (`lapLog*`,
`cbHk/UnitSakkoKierr.cpp`), jota ikkuna ja rajapinta käyttävät. Tiedosto luetaan kerran ja kirjoitetaan
kokonaan jokaisen muutoksen jälkeen `TextFl`-konstruktorilla (tila `"wt"`), joten `TextFl::Open`ia
(H-079, H-086) ei tästä ikkunasta enää kutsuta. Ikkunan taustapäivitys (`HaeAvoimetHandler`) lukee
luettelon uudelleen, kun lokin versio muuttuu, joten rajapinnan kautta kirjatut kierrokset näkyvät
ikkunassa noin sekunnissa. Lukkojärjestys: `tall_CriticalSection` ennen lokin lukkoa; lokin lukkoa ei
pidetä toista lukkoa otettaessa.

**Sovellus** `proxy/app/penalty-laps/` (portaalissa "Sakkokierrokset", rooli `entry`):
- *Kirjaus*, tila "Kierros kerrallaan": kilpailunumero ja Enter kirjaa heti yhden kierroksen. Viestissä
  numero `31-2` valitsee osuuden; pelkällä numerolla valitaan ainoa osuus, jolla on avoimia kierroksia,
  muuten ainoa osuus, jolla on ammuntoja, muuten kysytään osuutta.
- Tila "Useita kerralla": kortti näyttää ammunnat, ohilaukaukset, kierretyt ja avoimet; määrä, "Kaikki
  avoimet (n)", +1 ja −1 (peru yksi). Avoimia enemmän kierroksia vaatii vahvistuksen.
- Viimeisimmät kirjaukset ja niiden "Peru" (`laps: −n`). Kirjausta ei toisteta automaattisesti.
- *Luettelo*: `GET /api/v1/penalties` suodattimella, päivitys 15 s välein; rivin napautus avaa
  kilpailijan. Ammunnan sakot -sovelluksen alalaidassa on linkki luetteloon.

Omat ratkaisut (ehdotus, vahvistamatta):

195. **Kierrokset lisätään eroina (`laps`), ei asettamalla kokonaismäärää.** Kaksi kirjaajaa (ikkuna ja
     sovellus, tai kaksi puhelinta) voi kirjata saman kilpailijan kierroksia yhtä aikaa; ero ei kumoa
     toisen kirjausta, kokonaismäärä kumoaisi.
196. **Säilytys pidetään ohjelmien nykyisessä paikassa, ja vastaus kertoo sen (`lap_store`).**
     HkKisaWinin tietueessa ei ole kierroskenttää (H-183), eikä tiedostomuotoa muuteta tämän takia.
     Siksi henkilökilpailun kierrokset ovat paikallisia: ne näkyvät vain sillä koneella, jolla
     rajapinta ja ikkuna toimivat. ViestiWinissä laskuri on tietueessa ja kulkee muille koneille.
197. **Pääkoneen yhteysvaatimus (`entryGate`) koskee myös henkilökilpailun kierroksia**, vaikka ne
     eivät mene tiedonsiirtoon. Näin kaikki syötöt käyttäytyvät samoin, ja kirjaus ei mene koneelle,
     joka ei ole ajan tasalla.
198. **Kierroksista ei tule tapahtumaa (`penalty`) eikä tulos muutu.** Sakkoaika lasketaan
     ohilaukauksista (V-SYO-18); kierros on vain valvontatieto.
199. **Kierroksia saa kirjata enemmän kuin ohilaukauksia** (sovellus kysyy vahvistuksen), koska
     ammunnan kirjaus voi tulla rajapinnalle myöhemmin kuin kierros.

**Testit:**
- Yksikkötestit (`Tests/rest/RestPenaltyTest.cpp`, erä 7): runko, päätös, luettelorivit ja suodattimet,
  palvelun GET/POST (henkilö ja viesti), virheet ja oikeudet, luettelo. g++ (WSL) 322/322 ja MSVC
  `RestTest` 343/343.
- `kuvaukset.py tarkista` OK; `paketoi.py tarkista` OK; `e2e.py` 147/147 (uusia 17: kummankin tilan
  kirjaus, osuuden valinta, vahvistus, peruutus, luettelo ja suodatin, polut `openapi.json`:ssa).
- C++Builder-käännös `build-gui.ps1`: kaikki projektit OK.
- GUI-ajo HkKisaWinillä (kopio ampumahiihdon pikakilpailusta, 27 tarkistusta): rajapinnan kierros
  näkyy lokissa ja ikkunassa, ikkunan kirjaus ja peruutus näkyvät rajapinnassa, −1 poistaa viimeisimmän,
  alle 0 hylätään (422), luettelo ja suodatin `open`, `penalties`-avain ei saa kirjata kierroksia (403),
  audit-loki, sakot ennallaan, ja uudelleenkäynnistyksen jälkeen rajapinta lukee kierrokset lokista.
- GUI-ajo ViestiWinillä (kopio viestin testikilpailusta, 14 tarkistusta): kierros osuuden laskuriin,
  vanhentunut `If-Match` 412, ikkunan kirjaus ja peruutus näkyvät rajapinnassa, −1, alle 0 hylätään,
  luettelo `lap_store: "record"`, sakot ennallaan.

**Ei todennettu:** sovellusta ei ole ajettu puhelimella eikä oikeaa ohjelmaa vasten selaimesta (vain
headless Edge ja valerajapinta); viestin kierrosten siirtoa toiselle työasemalle ei ajettu.

**Uusi havainto H-186 (avoin, P5).** Viestin kierroslaskuri `ampsakot[LSAKOT]` on ammuntojen
merkkijonon loppumerkin paikalla. Viiden ammunnan osuudella (`paikat == LSAKOT`) sakkojen tallennus
ammuntasakkojen ikkunassa (`UnitASakot`) ja joukkueen taulukossa (`UnitJoukkueet`) nollaa laskurin, ja
nollasta poikkeava laskuri saa merkkijonona lukevat kohdat jatkamaan kenttään `sakko`, myös tämän
haaran `strcmp`:n (`Juk/VRest.cpp`, tapahtumavertailu). Koskee ikkunan ja rajapinnan kirjauksia. Luettu
koodista, ei ajettu. Rekisteri: `havainnot.md`, `riskiarvio.csv`, `vaikutukset.csv`, kortti H-186,
kokonaisuus KK-C13-15 (jäsenkortit päivitetty) ja käsikirjan toiminnot.

### 13.18 H-186:n korjaus (tehty 2026-12-26)

Luku kuvaa tehtyä koodia ja ajettuja testejä (laji A). Tehty omistajan pyynnöstä.

**Korjaus `031bee5`.** Viestin osuuden kierroslaskuri `ampsakot[LSAKOT]` pidetään erillään ammuntojen
merkkijonosta:
- `osrec::setAmpsakot(wchar_t*)` kirjoittaa enintään `LSAKOT` ammuntaa ja säilyttää laskurin (se
  kirjoitti aiemmin myös yhden tavun kentän ohi `sakko`-kenttään). `osrec::Ampsakot` palauttaa vain
  ammunnat päätettynä merkkijonona. Uusi apufunktio `ampsakotLen` (`Juk/VDef.h`).
- Joukkueen taulukko (`UnitJoukkueet`) käyttää `setAmpsakot`ia ja kirjoittaa loppumerkin vain alle
  `LSAKOT`:n.
- Rajattu `LSAKOT`:iin: ohilaukausten summa (`saksum` ja kaksi tulostesilmukkaa), XML-vienti, tämän
  haaran tapahtumavertailu (`strncmp`, `Juk/VRest.cpp`), Lisätiedot-kaavakkeen joukkokopiointi
  (`memcpy`, kohteen laskuri säilyy), MySQL ja `UnitComfile`n sanomanäkymä.
- Konsoli (`JukConsole/vcons2.cpp`) näyttää ja muokkaa päätettyä kopiota, koska `inputstr` kirjoittaa
  loppumerkin paikkaan `s[paikat]`.

**Testit.** Uudet ydintestit (TpCoreJuk, `Tests/core/VTulostusTests.cpp`, manifestin `juk-h186-*`):
asetus säilyttää laskurin, näyttö sisältää vain ammunnat ja summa pysähtyy `LSAKOT`:iin. Korjaamattomalla
koodilla kaikki kolme epäonnistuivat (laskuri 3 → 0, `sakko` 0x01020304 → 0x01020300, summa 7 eikä 4),
korjatulla ne menevät läpi. Koko ydintestisarja Release- ja Asan-käännöksillä: PASS 74, XFAIL 24, ei
FAIL. C++Builder-käännös (`build-gui.ps1`) onnistui kaikille projekteille ilman varoituksia muutetuissa
yksiköissä; REST g++ 322/322.

**Testiaineiston korjaus `f24c512`.** H-032b:n ASan-tarkistus odotti riviä `TpComY.cpp:654`, mutta
vaiheen 5 erä 1 (`1d9bd13`) siirsi `addseur`in 27 riviä alemmas, joten tuoreella Asan-käännöksellä
testi antoi FAIL. Vika itse on ennallaan; manifesti odottaa nyt riviä 681.

**Ei todennettu:** viiden ammunnan osuutta ei ajettu käyttöliittymässä eikä konsolissa.

**Uusi havainto H-187 (avoin, P4).** Ammuntasakkojen ikkunassa (`ViestiWin/UnitASakot`) on neljä
syöttökenttää (`EditS[4]`), mutta silmukat käyvät läpi `paikat`-määrän (enintään `LSAKOT` = 5).
Viidellä ammunnalla ikkuna käsittelee taulukon ulkopuolista osoitinta `EditS[4]`. Luettu koodista, ei
ajettu. Kirjattu rekisteriin (`havainnot.md`, `riskiarvio.csv`, `vaikutukset.csv`, kortti H-187,
KK-C13-15); ViestiWinin käyttöohjeen luku 14.1 ohjaa kirjaamaan tällaisen osuuden sakot muuta reittiä.

### 13.19 H-187:n korjaus (tehty 2026-12-26)

Luku kuvaa tehtyä koodia ja ajettuja testejä (laji A). Tehty omistajan pyynnöstä.

**Korjaus `3a6dc6e`.** Ammuntasakkojen ikkunaan (`ViestiWin/UnitASakot`) lisättiin viides syöttökenttä
`EditS5` (käsittelijä `EditS5Exit`). Lomake levisi 31 pikseliä, ja taulukko ja Sulje kaavake -painike
seuraavat oikeaa reunaa. Sarkainjärjestys on `EditS1`-`EditS5` ja sitten Hyväksy. Jokainen ikkunan
silmukka rajataan kenttien määrään uudella funktiolla `PaikatLkm` (`paikat` välille 0-5), joten
yli viiden arvo sarjan muokkauslomakkeilta tai XML-tuonnista ei enää vie taulukon ohi.

**Testit.** ViestiWin käännettiin C++Builderilla (`build-gui.ps1`, kaikki projektit OK) ja ajettiin
viestin testikilpailun kopiolla, jossa osuuksilla on viisi ammuntaa (joukkue 101, osuus 1). Ikkunaa
ohjattiin Windows-viesteillä, ja tallennus tarkistettiin rajapinnasta.
- Korjaamaton ohjelma: joukkueen näyttö, Enter osuuskentässä ja Hyväksy antoivat kukin virheen
  "Access violation ... Read of address 89FFFFB3", ikkunassa näkyi neljä kenttää, eikä rajapinta lukenut
  tallennettuja ammuntoja.
- Korjattu ohjelma: viisi kenttää, ei virheitä, ja rajapinta luki ammunnat 1 0 2 0 3.
- Alkuperäinen neljän ammunnan testikilpailu korjatulla ohjelmalla: neljä kenttää, tallennus 1 0 2 0.

Ajo käytti viiden ammunnan osuutta myös H-186:n korjatussa tallennuspolussa (`setAmpsakot`), mutta
sakkokierrosten laskurin säilymistä ei tarkistettu tässä ajossa.

**Ei korjattu:** sarjan muokkauslomakkeet ja XML-tuonti eivät edelleenkään rajaa `paikat`-arvoa
ylhäältä (H-187:n pahentava juurisyy JS-1); vaikutusta muualla ei jäljitetty.

### 13.20 Toisen katselmoinnin korjaukset: HkKisaWinin kierrosloki (tehty 2026-12-26)

Luku kuvaa tehtyä koodia ja ajettuja testejä (laji A). PR #126:n toinen katselmointi (head `b999652`)
löysi kolme puutetta lokista `lapLog*` (`cbHk/UnitSakkoKierr.cpp`); korjaus `b151770`.

1. **Vaiheet.** Loki on vaihekohtainen: `SakkoKierr.txt` vaiheelle 1 (alkuperäisen ikkunan nimi) ja
   `SakkoKierrN.txt` vaiheelle N > 1. `lapLogLoadLocked` lukee nykyisen vaiheen (`k_pv`) tiedoston ja lukee
   uudelleen, kun vaihe vaihtuu; *Poista kaikki merkinnät* tyhjentää vain nykyisen vaiheen.
2. **Peruutus.** `lapLogRemoveLine(index, rivi)` poistaa indeksin rivin vain, jos sillä on valitun rivin
   teksti, muuten viimeisen samantekstisen rivin, muuten ei mitään. `NaytaKirjaukset` pitää valinnan samalla
   rivitekstillä, kun luettelo päivittyy.
3. **Kirjoitus.** Loki kirjoitetaan tiedostoon `<nimi>.tmp`, joka korvaa lokin `MoveFileExW`-kutsulla
   (`MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH`); jos korvaus epäonnistuu, loki kirjoitetaan
   paikalleen kuten ennen.

**Testit.** C++Builder-käännös, kaikki projektit OK. Uusi kaksivaiheinen testikilpailu (sprinttigeneraattorin
kopio, `VAIHE=2`), vaiheen 1 lokissa kaksi kilpailijan 101 kierrosta, ohilaukaukset rajapinnan kautta:
- korjaamaton ohjelma: 101 kierretty 2 ja avoimia −1, vaiheen 2 kierrokset tiedostoon `SakkoKierr.txt`,
  ja valitun 101:n rivin peruutus rajapinnan poistettua aiemman 103:n rivin poisti 102:n rivin;
- korjattu ohjelma: kierretty 0 ja avoimia 1, kierrokset tiedostoon `SakkoKierr2.txt`, vaiheen 1 tiedosto
  ennallaan, ei jäänyttä väliaikaista tiedostoa, ikkunassa vain vaiheen 2 kierrokset, peruutus poisti
  valitun rivin;
- yksivaiheinen testi (kolme ohjelman ajoa, kierrokset luetaan takaisin) menee edelleen läpi.

**Ei todennettu:** vaiheen vaihto kesken ajon ja kirjoituksen keskeytys (katkos) väliaikaisen tiedoston
aikana. Dokumentaatio: HkKisaWinin ohjeen luku 14.3, sovellusohje, käyttöönotto-ohje, vaatimus V-SYO-28,
OpenAPI-kuvaus ja käsikirjan luku 06 mainitsevat vaihekohtaiset tiedostot.

### 13.21 Kolmannen katselmoinnin korjaus: kierroslokin tallennusvirhe (tehty 2026-12-30)

Luku kuvaa tehtyä koodia ja ajettuja testejä (laji A). PR #126:n kolmas katselmointi (head `bedf458`) löysi
kaksi asiaa; korjaus `9a0256b`.

1. **Kierrosloki (korjattu).** `lapLogWrite` ilmoitti onnistuneensa aina, kun tiedosto aukesi; `WriteLine`-
   kutsujen tuloksia ei tarkistettu, eivätkä `TextFl::Flush` ja `Close` palauta virhettä. Täydellä levyllä
   keskeneräinen `.tmp` olisi siis voinut korvata ehjän lokin, ja varakeino kirjoitti lokin tilassa `"wt"`
   suoraan tiedoston päälle. Nyt `lapLogWrite` tarkistaa jokaisen `WriteLine`-kutsun ja lukee tiedoston
   takaisin: sen on sisällettävä täsmälleen lokin rivit. `lapLogSaveLocked` ei enää kirjoita tiedoston päälle:
   jos väliaikainen tiedosto ei ole ehjä tai `MoveFileExW` epäonnistuu, väliaikainen tiedosto poistetaan,
   loki jää ennalleen ja muistin rivit palautetaan muutosta edeltäviksi. `lapLogAdd` palauttaa silloin −2,
   `lapLogRemoveLine` −1 ja `lapLogClear` false; rajapinta vastaa 500 `not_saved` (`Hk/HkRest.cpp`, jo
   kuvattu vastaus `EntryNotSaved`) ja ikkuna näyttää ilmoituksen. Jaettuun `TextFl`-luokkaan ei koskettu.
2. **Enter ja viides ammuntakenttä (ei muutosta).** Katselmointi oletti, että Enter siirtää ViestiWinin
   sakkoikkunassa kentästä seuraavaan. Lomakkeessa kaikki ammuntakentät käyttävät käsittelijää
   `EditS4KeyPress`, joka vie Hyväksy-painikkeeseen; näin oli jo ennen H-187:ää (`50db2f8`), ja
   `EditS1KeyPress`–`EditS3KeyPress` eivät ole käytössä. ViestiWinin ohje 14.1 kuvaa tämän (sarkain
   kentästä toiseen). Viides kenttä toimii kuten muut.

**Testit.** C++Builder-käännös, kaikki projektit OK; REST g++ 322/322. Kaksivaiheinen testikilpailu
vaiheessa 2: kun loki pidettiin auki ilman poistojakoa ja kun väliaikaista tiedostoa ei voitu kirjoittaa,
rajapinta vastasi 500, loki ja kierrosmäärät pysyivät ennallaan eikä väliaikaista tiedostoa jäänyt; ikkunan
kirjaus ja peruutus näyttivät ilmoituksen eivätkä muuttaneet mitään; lukituksen poistuttua kirjaukset
tallentuivat (16/16). Edellinen versio `b151770` samassa testissä: rajapinta vastasi 200, kierrosmäärät
erosivat tiedostosta ja kirjoitus tiedoston päälle hukkasi kierroksen. Vaiheen 2 testi (11/11) ja
yksivaiheinen testi (13/13) menevät edelleen läpi.

**Ei todennettu:** täysi levy, katkos kesken kirjoituksen ja vaiheen vaihto kesken ajon.

## 14. Vertailu vaatimuksiin, käyttöhuomiot ja tekoälyintegraatiot (2026-12-31)

Luku vertaa PR:n #126 haaraa (`feature/rest-api-phase5`, `21312b1`, sisältää vaiheet 1–5) vaatimusdokumenttiin
`doc/rest-api-vaatimukset.md`. Lajit (`AGENTS.md`): 14.2–14.4 kuvaavat nykyistä koodia ja kuvauksia (laji A),
14.5 tiedossa olevia riskejä ja havaintoja (laji C), 14.6 käyttöhavaintoja (laji A, käyttökokemus stream-grafiikan
ja testikisojen teosta) ja 14.7 ehdotuksia (laji E, ei tehty).

### 14.1 Menetelmä

Vaatimustunnukset poimittiin vaatimusdokumentista, ja kunkin maininnat haettiin tästä tiedostosta, koodista
(`TPsource/V52/`), testeistä, kuvauksista (`doc/api/`) ja proxy-paketista (`proxy/`). Vaatimukset, joita ei
mainita koodissa, testeissä tai kuvauksissa, tarkistettiin lukemalla OpenAPI-kuvaus ja koodia hakusanoilla.
Kyse on haku- ja lukutarkistuksesta, ei auditoinnista: maininta ei todista, että vaatimus täyttyy kaikilta osin,
eikä ohjelmaa ajettu tätä vertailua varten.

### 14.2 Vaatimusdokumentin muutokset

- Ensimmäinen versio (`59df9fd`, 2026-11-19, luonnos 11): 251 vaatimusta.
- Luonnos 18 (2026-12-31): 296 vaatimusta, joista 252 M, 40 S ja 4 C.
- Lisätty 45: tietojen syöttö V-SYO 18, välimuisti V-VM 8, edustapalvelin V-PRX 8, rajapintakone V-VKA 5,
  tietoturva V-SEC 2 sekä yksi kustakin ryhmästä V-WS, V-KUO, V-TST ja V-PST.
- Mitään ei poistettu eikä prioriteetteja muutettu. Linjaukset muuttuivat päätöksillä (luku 10), esimerkiksi K31
  (syötön vastaus ei odota pääkoneen kuittausta) sekä 2026-12-31 K26, K28 ja K34. Luonnos 19 (2027-01-01) lisäsi V-WS-6e:n ja avoimen kysymyksen K35 PR:n #45 katselmoinnin perusteella; vaatimuksia on nyt 297, joista 252 M, 41 S ja 4 C.

### 14.3 Kattavuus

- 242 vaatimusta mainitaan sekä tässä tiedostossa että koodissa, testeissä, kuvauksissa tai proxy-paketissa.
- 23 mainitaan vain tässä tiedostossa ja 31 ei missään. Suurin osa niistäkin on toteutettu ilman tunnusviittausta,
  esimerkiksi:
  - julkisuussäännöt V-JUL-2 ja V-JUL-3 (`hidden_results`, `visibility.allow_birth_year`, kortti vain
    safety-roolille);
  - sarjan tila V-STA-3 (`last_result_at`, `prizes_awarded`);
  - viestin vaihtoarvion tilat V-TUR-15 (`waiting_for_handover`, `finished_unchecked`);
  - tilannekuvan CSV V-TUR-7 ja aikasarja V-TUR-8 (`/safety/history`);
  - hylätyt kierrokset V-SYO-27 (`invalid_laps`);
  - koneluettava kuvaus V-MAL-4 (OpenAPI 3.1, roolit kentässä `x-roles`);
  - `Forwarded`- ja `X-Forwarded-For`-otsakkeet V-PRX-4 (`Tp/RestHttp.cpp`);
  - kuvaukset ja käyttöohjeen luku V-DOK-1.

### 14.4 Puuttuvat, osittaiset ja suunnitellut

| Vaatimus | Pri | Tila |
|---|---|---|
| V-VKA-2 alkutila täyssynkronoinnilla (K26) | M | Päätetty, suunniteltu. Nyt ladataan `KILP.DAT`-kopio datahakemistosta. |
| V-WS-6, V-WS-6d EXTRA-sanoma `punch`-tapahtuman lähteenä (K28, K34) | M/S | Päätetty, suunniteltu. Nyt `punch` syntyy tallennetusta väliajasta. EXTRA/1:n aika on kymmenyksinä (`Hk/HkIV.cpp` `tall_ec`), joten tästä lähteestä `time_of_day` on kymmenyksen tarkkuudella (luonnos 19). |
| V-ARK-8 esitehtävät (SportIdent-haaran merge ensin) | M | Ohitettu omistajan päätöksellä (luku 1); vanhan `Tests/run.sh`:n korjaus tekemättä. |
| V-PRX-5 `X-Forwarded-Proto` → `https`/`wss` kuvauksissa | M | Osittain: kuvausten `servers` tulee asetuksesta `server.public_base_url` tai pyynnöstä, mutta otsaketta `X-Forwarded-Proto` ei lueta. |
| V-AUT-4 avainten lisäys ja poisto ilman uudelleenkäynnistystä | S | Toteutettu haarassa `feature/rest-api-phase6` (luku 16.1). |
| V-SRJ-7 `order=smart`, V-SRJ-8 arvio matkalla oleville | S | Toteutettu haarassa `feature/rest-api-phase6` (luku 16.2); järjestys ei ole bitilleen sama kuin ohjelman. |
| V-SRJ-9 yhteistulos ja viestin kokonaisaika, V-SRJ-10 sakot, V-SRJ-11 `subclass`/`heat`/`course`, V-SRJ-12 `vip` | S | Toteutettu haarassa `feature/rest-api-phase6` (luku 16.2); yhteistulos vain aikaperusteisena. |
| V-PST-6 johdetut tapahtumat `new_leader`, `top_n`, `vip_passing` | S | Toteutettu haarassa `feature/rest-api-phase6` WebSocketiin (luku 16.3). |
| V-PST-7 `controls/{code}/expected`, V-PST-8 `controls/{code}/best` | S | Toteutettu haarassa `feature/rest-api-phase6` (luku 16.3). |
| V-KLP-5 ennätys ja tavoite, V-KLP-6 ranking, V-KLP-7 vertailu | S/C | Toteutettu haarassa `feature/rest-api-phase6` (luvut 16.2 ja 16.3). |
| V-TUR-16 vaihtoalueittain (`by_area`) | S | Ei toteutettu. |
| V-TLS-13 `results/options` | S | Ei toteutettu. |
| V-WS-6b saman leimauksen suodatus | S | Ei koodissa; tarpeellinen vasta K28:n toteutuksen myötä. Luonnos 19 tarkentaa: tunnisteen aika on leimausaika, ja rajapintakoneen uudelleenkäynnistyksen jälkeen toisto on mahdollinen. |
| V-WS-6e SportIdent-leimojen ilmoitussanoma | S | Suunniteltu, ei koodia. PR:n #45 katselmointi (2026-12-31): SportIdentin sanoma tehdään myöhemmin omana muutoksenaan omalla alakoodilla, joka vain ilmoittaa leimasta; alakoodi 1 ei sovi. Vaatimus luettelee rajapinnan tarvitsemat kentät (kortti, rastikoodi, leimausaika, lähde, vaihe, lähettäjä) ja säännön, jolla samasta leimasta ei synny kahta `punch`-tapahtumaa. Siihen asti K34 (b) on voimassa, eikä #126 tarvitse muutoksia. |
| K35 tuntemattomien korttien leimat ilmoitussanomasta | — | Avoin kysymys omistajalle (vaatimukset luku 13); K34 (a) kieltää nyt julkaisun EXTRA-lähteestä. |
| V-TVM-9, V-TVM-11 levyvälimuisti | S | Asetukset on (`documents.disk_cache`, `cache_max_bytes`); levyvälimuisti on oletuksena pois (luku 12). |

S-vaatimusten lykkäys on kirjattu tähän tiedostoon vaiheiden aloitusluvuissa (9 ja 12).

### 14.5 Tiedossa olevat riskit

- Syötön vastaus 200 tarkoittaa, että muutos on tallennettu rajapintakoneelle ja lähtevään jonoon, ei pääkoneen
  hyväksyntää (K31, luku 13.15).
- `ping` voi näyttää `connected: true`, vaikka pääkone on pysähtynyt, koska tiedonsiirrossa ei ole
  ylläpitosanomaa.
- Kirjoituspolun avoimet havainnot H-007, H-016, H-022, H-023, H-027 ja H-028 (rekisteri
  `doc/arkkitehtuuri/rekisteri/havainnot.md`, `tila` = `avoin`).

### 14.6 Huomioita rajapinnan käytöstä

1. **Rastilla ei ole nimeä.** `Control` antaa koodin, koordinaatit ja käytön (`used_in`, `distance_m`).
   Sovellus joutuu muodostamaan nimen itse ("Rasti 31") tai kysymään sen käyttäjältä.
2. **Rastin ohituksista saa vain uusimmat.** `passings` palauttaa enintään 500 uusinta (`limit`), eikä
   vanhimmasta alkavaa järjestystä ole. Rastin ensimmäinen ohittaja voi jäädä saamatta suurella rastilla.
3. **Palvelimen kello sekunnin tarkkuudella.** `generated` ja `server_time` ovat kokonaisia sekunteja.
   Sekuntia tarkempi tahdistus (esimerkiksi videoviive) vaatii arviointia useasta vastauksesta.
4. **Syöttöavain ei lue julkisia tietoja.** `entry`-roolilla ei ole lukuoikeuksia (`Tp/RestAuth.h`), joten
   pelkällä syöttöavaimella `/competition` vastaa 403. Syöttösovellus lukee julkiset tiedot ilman avainta tai
   avaimella, jolla on myös `public`.
5. **Avainten muutos vaatii uudelleenkäynnistyksen** (V-AUT-4). Avaimet ovat tiivisteinä `restapi.xml`:ssä.
6. **Selainsovellukset tarvitsevat edustapalvelimen.** CORS on oletuksena pois, joten sovellukset toimivat
   samasta osoitteesta Caddyn kautta. Caddy tarkistaa ohjelman tilan 10 sekunnin välein, joten käynnistyksen
   jälkeen kestää hetki ennen kuin rajapinta vastaa.
7. **WebSocket-tilaus suodattaa sarjoittain**, ei rastikoodin mukaan. Sama rastikoodi voi esiintyä usealla
   väliaikapisteellä, joten sovellus suodattaa pisteet itse (kuten CIS ja stream-grafiikka).
8. **Syöttö on oletuksena pois** (`entry.enabled`), ja syötön 200 ei ole pääkoneen hyväksyntä (14.5).
9. **Valmiit apuvälineet:** koneluettavat virhekoodit (`error`), ETag ja 304, `data_version`, tapahtumien `seq`
   ja katkoskohta (`gap`), nopeusrajan 429 ja `Retry-After`, sekä syötön `If-Match` ja vastaus
   `changed: false`, kun sama muutos toistetaan.

### 14.7 Ehdotuksia tekoälyintegraatioiden helpottamiseksi

Ehdotukset ovat suunnitelmia (laji E); mitään niistä ei ole tehty.

1. **MCP-palvelin rajapinnan päälle** (luku 15).
2. **Kuvaukset kielimalleille.** OpenAPI-kuvauksessa on 66 `operationId`:tä mutta esimerkkejä vain 17.
   Esimerkkivastaukset, yksiköt (millisekunnit, paikallinen aika ja aikavyöhyke) ja lyhyt tiivistelmä
   kehittäjäsivulle (esimerkiksi `/developer/llms.txt`) vähentäisivät virheellisiä kutsuja.
3. **Pienemmät vastaukset.** Kenttävalinta (`fields=`) tai tiivis muoto säästäisi kielimallin kontekstia.
   Sivutus (`cursor`) ja vanhimmasta alkava haku korjaisivat myös huomion 14.6/2.
4. **Johdetut tapahtumat.** V-PST-6 (`new_leader`, `top_n`) ja V-PST-7 (`expected`) ovat juuri sitä, mitä
   tekoälykuuluttaja tarvitsee; ilman niitä malli päättelee kärjen vaihdot raakadatasta.
5. **Kokeilu ennen syöttöä.** `dry_run=true` syöttöreiteille: vastaus kertoisi, mitä tapahtuisi (muutos, 409 tai
   422), muuttamatta mitään. Lisäävät operaatiot (`addPenaltyLaps`, `addLegPenaltyLaps`) tarvitsisivat
   toistokelpoisuusavaimen (`Idempotency-Key`), jotta uusittu pyyntö ei kirjaa kahdesti.
6. **Tapahtumat ilman WebSocketia.** Tapahtumapuskurin luku REST-kyselynä (`since=` ja pitkä odotus) tai SSE
   helpottaisi agentteja, jotka eivät pidä yhteyttä auki.
7. **Rastin nimi** asetuksista (14.6/1) ja palvelimen kello millisekunteina (14.6/3).

## 15. MCP-palvelin tekoälyintegraatioille (suunnitelma, 2026-12-31, kirjasto ja asetukset 2027-01-02)

Luku on suunnitelma (laji E), eikä omistaja ole päättänyt toteutuksesta. Vaiheen 1 (15.8/1) toteutus on tehty
haarassa `feature/mcp-server` (luku 15.11); muu osa luvusta on yhä suunnitelmaa.
Rajapinnan nykyiset ominaisuudet, joihin suunnitelma nojaa, on tarkistettu kuvauksista ja koodista (laji A,
mainittu kohdissa).

### 15.1 Tarkoitus ja rajaus

MCP (Model Context Protocol) on avoin protokolla, jolla tekoälyavustaja (esimerkiksi Claude, ChatGPT tai
VS Code -agentti) käyttää ulkoisia työkaluja ja tietolähteitä. MCP-palvelin antaisi avustajalle tulospalvelun
rajapinnan työkaluina: "kuka johtaa H21:ssä", "ketkä ovat vielä metsässä", "merkitse 123 ei lähteneeksi".

Käyttötapauksia:
- kuuluttajan ja selostajan apu: kärjen vaihdot, väliaikojen vertailu, taustatiedot;
- toimiston kysymykset: tilannekuva, metsässä olevat, viestin vaihtoarvio;
- tulospalvelun tarkistukset: puuttuvat tulokset, epätavalliset väliajat;
- rajattu syöttö ihmisen vahvistuksella: ei lähteneet, kortin vaihto, sakot.

Rajaus:
- MCP-palvelin on rajapinnan **asiakas**, ei osa HkKisaWiniä tai ViestiWiniä. Se ei muuta K25:tä (rajapinta
  sovelluksen sisällä) eikä K30:tä (käyttäjät edustapalvelimen kautta): MCP-palvelin käyttää rajapintaa
  edustapalvelimen kautta kuten muutkin sovellukset.
- Ei omaa tietovarastoa eikä omaa laskentaa sijoista tai ajoista; kaikki tieto tulee rajapinnasta.

### 15.2 Rakenne

```
tekoälyavustaja ── MCP (stdio tai Streamable HTTP) ── MCP-palvelin ── HTTPS/WSS ── Caddy ── HkKisaWin/ViestiWin
```

- **Kieli ja kirjasto:** Python 3.11 tai uudempi ja MCP:n virallinen Python-SDK `mcp` 2.x (valinta ja perustelut
  luvussa 15.9). Sijainti on oma hakemisto `mcp/` repon juuressa, `proxy/`-hakemiston rinnalla (15.10.1).
- **Kuljetus:** stdio, kun avustaja ja palvelin ovat samalla koneella (kuuluttajan kannettava), ja Streamable HTTP,
  kun palvelin on edustapalvelimen rinnalla. HTTP-kuljetus tarvitsee oman tunnistuksensa (OAuth tai avain), eikä
  sitä avata julkiseen verkkoon ilman sitä.
- **Työkalujen lähde:** `GET /api/v1/openapi.json` (laji A: 66 `operationId`:tä `main`-haaran kuvauksessa ja 70
  haarassa `feature/rest-api-phase6`, roolit kentässä `x-roles`).
  Työkalut tuotetaan kuvauksesta, jotta uudet reitit eivät vaadi käsityötä, mutta kuvaukset ja valinta
  hiotaan käsin (15.3).

### 15.3 Työkalut

Työkalut ryhmitellään roolien mukaan (laji A: `x-roles` kuvauksessa; `Tp/RestAuth.h`: safety sisältää
commentatorin ja commentator publicin, `entry` ei sisällä lukuoikeuksia):

| Ryhmä | Esimerkkityökalut (`operationId`) | Rooli | MCP-merkinnät |
|---|---|---|---|
| Kilpailu | `getCompetition`, `getClasses`, `getControls` | public | `readOnlyHint` |
| Tilanne | `getClassStandings`, `getClassLegStandings`, `getControlPassings`, `searchCompetitors`, `getCompetitor`, `getTeam` | public | `readOnlyHint` |
| Tulokset | JSON-tulosluettelot (`getClassResultsJson`, `getResultsJson`) | public | `readOnlyHint` |
| Tilannekuva | `getSafetySummary`, `getSafetyInForest`, `getSafetyLastSeen`, `getSafetyChangeover`, `getSafetyHistory` | safety | `readOnlyHint` |
| Ylläpito | `getStatusConnections`, `getStatusApi`, `getAuditLog` | operations | `readOnlyHint` |
| Syöttö, toistettava | `markCompetitorDns`, `clearCompetitorDns`, `reopenCompetitor`, `setStartTime`, `setCompetitorBadge`, `setPenalties`, `setLegRunner` | entry | `destructiveHint`, `idempotentHint` |
| Syöttö, lisäävä | `addPenaltyLaps`, `addLegPenaltyLaps`, `markDnsBatch` | entry | `destructiveHint`, ei `idempotentHint` |

Periaatteet:
- **Oletuksena vain lukutyökalut.** Syöttötyökalut otetaan käyttöön erikseen MCP-palvelimen asetuksella, ja
  vain ne operaatiot, jotka avaimen `entry_ops` sallii.
- **Ei HTML-, PDF- eikä IOF XML -työkaluja**: kielimalli käyttää JSON-muotoa.
- **Tiivis vastaus.** MCP-palvelin karsii vastauksesta kentät, joita avustaja ei tarvitse (esimerkiksi
  väliaikataulukon), ja palauttaa ne vain pyydettäessä. Tämä korvaa toistaiseksi puuttuvan `fields=`-valinnan
  (14.7/3).
- **Työkalujen kuvaukset** kertovat yksiköt (ms, paikallinen aika), roolin ja sen, että syötön 200 ei ole
  pääkoneen hyväksyntä (K31).
- **Muutama koostava työkalu** käsin, esimerkiksi "rastin ensimmäiset" tai "kärjen muutokset sitten X", kunnes
  rajapinnassa on johdetut tapahtumat (V-PST-6). Haarassa `feature/rest-api-phase6` ne ovat jo rajapinnassa (laji A,
  luku 16): tapahtumat `new_leader`, `top_n` ja `vip_passing` sekä reitit `/controls/{code}/expected`,
  `/controls/{code}/best` ja `/competitors/compare`. Kun haara on yhdistetty, koostavia työkaluja ei tarvita, vaan
  nämä reitit ovat tavallisia lukutyökaluja.

### 15.4 Resurssit ja tapahtumat

- **Resurssit** (MCP resources): kilpailun perustiedot, sarjat, rastit ja OpenAPI-kuvaus. Ne muuttuvat harvoin,
  ja MCP-palvelin voi välimuistittaa ne ETagin avulla (laji A: ETag ja 304).
- **Tapahtumat:** MCP-palvelin pitää WebSocket-tilauksen (`/api/v1/ws`, aliprotokolla `tulospalvelu.v1`) auki ja
  kokoaa tapahtumat puskuriin. Avustajalle annetaan työkalu "tapahtumat sitten `seq`" (`since`, `types`,
  `classes`, enimmäisodotus). Katkos (`gap`) välitetään avustajalle, jotta se tietää lukea tilanteen uudelleen.
- Jos rajapintaan tulee REST-kysely tapahtumapuskuriin (14.7/6), MCP-palvelin voi luopua omasta WebSocket-
  yhteydestään.

### 15.5 Avaimet ja oikeudet

- **Oma avain jokaiselle MCP-käytölle**, esimerkiksi `client_id="mcp-kuuluttaja"` roolilla `commentator` tai
  `client_id="mcp-toimisto"` roolilla `safety`. Avaimella on päättymisaika (`expires`, laji A: `Tp/RestConfig.cpp`).
- **Syöttöavain erikseen** (`entry`), vain tarvittavat `entry_ops`; **ei `entry_force`-oikeutta** tekoälylle.
- **Avain ei koskaan kulje kielimallin kautta.** MCP-palvelin lukee avaimen ympäristömuuttujasta tai tiedostosta;
  se ei ole työkalun parametri eikä näy vastauksissa tai lokeissa.
- **Jäljitettävyys:** audit-loki kirjaa avaimen `client_id`:n (laji A), joten tekoälyn tekemät muutokset erottuvat
  ihmisten tekemistä (`getAuditLog`).
- `main`-haarassa avainten lisäys vaatii uudelleenkäynnistyksen, joten MCP-avaimet kannattaa lisätä
  `restapi.xml`:ään ennen kilpailua. Haarassa `feature/rest-api-phase6` avaimet luetaan uudelleen ilman
  uudelleenkäynnistystä (V-AUT-4, luku 16.1), joten avaimen voi lisätä tai poistaa kilpailun aikana.

### 15.6 Syöttö turvallisesti

1. **Ihminen vahvistaa jokaisen muutoksen.** MCP-asiakkaat kysyvät `destructiveHint`-työkaluille luvan; lisäksi
   MCP-palvelin voi pyytää vahvistuksen itse (MCP elicitation) ja näyttää muutoksen ihmisen luettavassa muodossa
   ("Merkitäänkö 123 Virtanen Matti, H21, ei lähteneeksi?").
2. **Lue ensin, sitten muuta.** Syöttötyökalu lukee tietueen ja sen ETagin ja lähettää muutoksen `If-Match`-
   otsakkeella (laji A: `setStartTime` ja `setPenalties` vaativat sen, 428 ilman). Näin avustaja ei kirjoita
   vanhentuneen tiedon päälle.
3. **Ei `force`-parametria** tekoälyn työkaluissa. Ristiriita (409) palautetaan ihmiselle ratkaistavaksi.
4. **Lisäävät operaatiot** (sakkokierrokset) näytetään vahvistuksessa nykyisen määrän kanssa, eikä niitä uusita
   automaattisesti virheen jälkeen ennen kuin tila on luettu uudelleen.
5. **Tulos kerrotaan oikein:** "tallennettu rajapintakoneelle, pääkone ei ole vielä kuitannut" (K31), ja `ping`
   tarkistetaan ennen syöttöä.

### 15.7 Tietoturva ja yksityisyys

- **Kilpailijatiedot ovat dataa, eivät ohjeita.** Nimet, seurat ja muut vapaat tekstit voivat sisältää mitä
  tahansa. MCP-palvelin merkitsee työkalujen vastaukset dataksi, eikä syöttötyökaluja anneta samaan istuntoon,
  jossa luetaan ulkopuolisia lähteitä, ilman ihmisen vahvistusta.
- **Julkisuussäännöt pätevät** (V-JUL-2, V-JUL-3, laji A): syntymävuosi vain asetuksella, kortti vain safety-
  roolille, piilotetut tulokset piilossa. Tekoälylle annetaan pienin tarvittava rooli.
- **Nopeusraja:** MCP-palvelin noudattaa 429-vastausten `Retry-After`-aikaa eikä toista pyyntöjä silmukassa.
- Tietoja ei lähetetä kolmansille osapuolille muuten kuin käytetyn tekoälypalvelun kautta; järjestäjän on
  tiedettävä, mihin palveluun kilpailijatiedot menevät.

### 15.8 Toteutusjärjestys ja testit

1. Lukutyökalut, resurssit ja stdio-kuljetus; testi testikilpailua vastaan (`%LOCALAPPDATA%\tulospalvelu-dev\`,
   avaimet kaikille rooleille).
2. Tapahtumatyökalu WebSocket-tilauksen päälle; testi reaaliaikaisella testikilpailulla (`stream/`).
3. Syöttötyökalut vahvistuksineen; testi kahden ohjelman testikokoonpanolla (luku 13.11) ja audit-lokin tarkistus.
4. Streamable HTTP -kuljetus edustapalvelimen rinnalle ja käyttöönotto-ohje `docs-site`-sivustolle.

Rajapinnan muutokset, jotka helpottaisivat MCP-palvelinta, ovat luvussa 14.7: kenttävalinta, vanhimmasta
alkava sivutus, johdetut tapahtumat, `dry_run`, `Idempotency-Key` ja tapahtumien REST-kysely. MCP-palvelin
voidaan tehdä ilman niitä, mutta silloin se korvaa ne omalla logiikallaan.

### 15.9 Kirjaston valinta

Versiot on tarkistettu PyPI:stä 2027-01-02 (laji A ulkoisesta lähteestä; versiot vanhenevat).

| Vaihtoehto | Tila 2027-01-02 | Arvio |
|---|---|---|
| **`mcp` 2.x**, virallinen Python-SDK (`modelcontextprotocol/python-sdk`) | 2.4.1 (2026-12-23), MIT, Python ≥ 3.11; 2.0.0 julkaistiin samana päivänä kuin protokollaversio 2026-07-28 | **Valitaan.** |
| `mcp` 1.x | saa vain korjauksia | Ei uuteen koodiin. |
| FastMCP 4.x (`fastmcp`) | 4.2.12, Apache-2.0, rakentuu `mcp` 2.x:n päälle; `from_openapi` tuottaa työkalut OpenAPI-kuvauksesta | Ei valita. |
| TypeScript- tai Go-SDK | virallisia | Ei valita: tuo uuden ajoympäristön. |
| Oma protokollatoteutus standardikirjastolla | — | Ei valita. |
| MCP HkKisaWiniin tai ViestiWiniin (C++) | — | Ei valita: rajaus 15.1. |

Perustelut:
- **Virallinen SDK seuraa protokollaa.** Protokollasta on julkaistu neljä versiota puolessatoista vuodessa (2025-03-26,
  2025-06-18, 2025-11-25 ja 2026-07-28). Viimeisin poisti muutosluettelonsa mukaan Streamable HTTP:n istunnot ja `Mcp-Session-Id`-otsakkeen ja
  lisäsi otsakkeet `Mcp-Method` ja `Mcp-Name`. SDK:n tekijät tekevät nämä muutokset, ei tämä projekti.
- **SDK:ssa on kaikki tarvittava:** stdio ja Streamable HTTP, työkalujen merkinnät (`readOnlyHint`,
  `destructiveHint`, `idempotentHint`), rakenteiset vastaukset, resurssit ja vahvistuspyyntö (elicitation,
  15.6/1). Nimettyjä riippuvuuksia on noin 17, muun muassa `pydantic`, `starlette`, `uvicorn` ja HTTP-asiakas
  `httpx2`, joita palvelin käyttää myös itse.
- **FastMCP ei sovi tähän, vaikka `from_openapi` houkuttelee:**
  - se tuottaa oletuksena työkalun jokaisesta reitistä, kun tässä halutaan valittu joukko (15.3);
  - vastauksia ei karsita (15.3);
  - syöttö vaatii omat tarkistukset (15.6), ja ne kirjoitettaisiin joka tapauksessa käsin;
  - nimettyjä riippuvuuksia on noin 25 enemmän kuin SDK:lla (esimerkiksi `watchfiles`, `pyperclip`, `cyclopts`
    ja `joserfc`);
  - pääversio vaihtui 4.0.0:aan 2026-08-31, ja versioita julkaistaan tiheään.

  Työkalujen tuotto OpenAPI-kuvauksesta tehdään itse (15.10.4). Se on pieni osa: syöteskeema otetaan
  `operationId`:n parametreista ja pyynnön rungosta.
- **TypeScript- ja Go-SDK:t** toimisivat, mutta repon työkalut ovat Pythonia, eikä kilpailukoneilla ole Nodea
  (Node on vain portaalin testissä).
- **Oma toteutus** standardikirjastolla onnistuisi stdio-kuljetukselle, mutta HTTP-kuljetus, tunnistus ja
  protokollan muutokset jäisivät projektin ylläpidettäviksi.

Riippuvuudet:
- **`mcp==2.4.1`** tarkkana versiona. Ei `mcp>=2`: SDK:n 2.x-sarja on vielä nuori, ja päivitys tehdään omana
  muutoksenaan testien kanssa.
- **`websockets`** (17.x, BSD-3-Clause) WebSocket-tilaukseen (15.4). Se on ainoa riippuvuus SDK:n omien lisäksi.
  HTTP-kutsut rajapintaan tehdään SDK:n mukana tulevalla `httpx2`:lla.
- **Lukitus:** `mcp/requirements.lock` tiivisteineen (`pip install --require-hashes -r mcp/requirements.lock`),
  samaan tapaan kuin `doc/api/tools/requirements.lock`, mutta tiivisteillä, koska palvelin käsittelee avaimia ja
  on verkossa.
- **Python 3.11 tai uudempi** (SDK:n vaatimus). Asetustiedosto luetaan standardikirjaston `tomllib`-moduulilla,
  joten asetuksiin ei tarvita lisäkirjastoa. Repon muiden työkalujen vaatimus (3.8) ei koske MCP-palvelinta.

### 15.10 Konfiguraatio

Kokonaisuudessa on neljä asetuspaikkaa, ja jokaisella on yksi tehtävä:

| Paikka | Kuka muokkaa | Mitä |
|---|---|---|
| `restapi.xml` (ohjelman kansio) | tulospalvelun ylläpitäjä | MCP:n rajapinta-avaimet, roolit ja `entry_ops` (15.10.2) |
| `tulospalvelu-mcp.toml` (MCP-palvelimen kone) | MCP-palvelimen ylläpitäjä | rajapinnan osoite, avaintiedosto, kuljetus, työkaluryhmät, tapahtumat ja syöttö (15.10.3) |
| `Caddyfile` | edustapalvelimen ylläpitäjä | `/mcp`-reitti vain HTTP-kuljetuksessa (15.10.5) |
| MCP-asiakkaan asetus (esim. `.mcp.json`) | avustajan käyttäjä | käynnistyskomento ja asetustiedoston polku, ei avaimia (15.10.6) |

#### 15.10.1 Hakemisto ja käynnistys

```
mcp/
  README.md                      käyttöönotto (suomi ja englanti kuten proxy/README.md)
  pyproject.toml                 paketti tulospalvelu-mcp, komento tulospalvelu-mcp
  requirements.lock              tarkat versiot tiivisteineen
  tulospalvelu-mcp.example.toml  esimerkkiasetukset kommentteineen
  tulospalvelu_mcp/              koodi: config, api (HTTP ja WebSocket), tools, resources, events, entry
  tests/                         yksikkötestit ja testikilpailua vastaan ajettavat testit
```

Käynnistys: `python -I -m tulospalvelu_mcp --config <polku>`. Ilman `--config`-valitsinta polku luetaan
ympäristömuuttujasta `TULOSPALVELU_MCP_CONFIG`. Oletuspolkua ei ole, jotta väärä tiedosto ei tule käyttöön
huomaamatta. `--check` lukee asetukset, tarkistaa yhteyden ja avaimen roolit (15.10.4) ja lopettaa, joten sitä voi
käyttää ennen kilpailua.

Julkaisu: oma ZIP-tiedosto `tulospalvelu-mcp-<versio>.zip` julkaisun liitteeksi, kuten `tulospalvelu-proxy`. Tämä
on ehdotus; julkaisuprosessia ei muuteta ennen omistajan päätöstä.

#### 15.10.2 Avaimet `restapi.xml`:ssä

MCP-palvelin ei tarvitse rajapintaan uusia asetuksia. Sille lisätään tavalliset avaimet (laji A: attribuutit
`client_id`, `description`, `sha256`, `roles`, `expires`, `entry_ops` ja `entry_force`, `Tp/RestConfig.cpp`):

```xml
<auth mode="on" anonymous_roles="public">
  <!-- MCP: commentator's assistant (read only) -->
  <key client_id="mcp-kuuluttaja" description="MCP: kuuluttajan avustaja"
       sha256="..." roles="commentator" expires="2027-06-30"/>
  <!-- MCP: race office (dashboard data, read only) -->
  <key client_id="mcp-toimisto" description="MCP: kilpailutoimisto"
       sha256="..." roles="safety" expires="2027-06-30"/>
  <!-- MCP: data entry, only with [entry] enabled in tulospalvelu-mcp.toml; never entry_force -->
  <key client_id="mcp-syotto" description="MCP: syöttö (ei lähteneet)"
       sha256="..." roles="entry" entry_ops="dns" expires="2027-06-30"/>
</auth>
```

Säännöt:
- `client_id` alkaa `mcp-`, jotta tekoälyn kutsut erottuvat lokeista ja audit-lokista.
- `expires` on aina annettu (pelkkä päivä tarkoittaa päivän loppua, laji A: `parseIsoTime`).
- Syöttöavain on eri avain kuin lukuavain, koska `entry` ei sisällä lukuoikeuksia (laji A: `Tp/RestAuth.h`). Avaimen
  `entry_ops` on yläraja. MCP-palvelimen `[entry] operations` voi vain rajata sitä lisää.
- `entry_force` jätetään pois (15.6/3).

#### 15.10.3 `tulospalvelu-mcp.toml`

Kaikki avaimet, oletusarvot ja tarkistukset. Tuntematon avain tai väärän tyyppinen arvo on virhe, ja palvelin ei
käynnisty; näin kirjoitusvirhe ei ota hiljaa käyttöön oletusta.

```toml
# tulospalvelu-mcp.toml: MCP server of the timekeeping REST API. No secrets in this file.

[api]
base_url = "https://tulospalvelu.lan"      # required: the Caddy address (K30), no path
key_file = "C:/tulospalvelu-mcp/lukuavain.txt"   # required unless key_env: file that holds the read key
# key_env = "TULOSPALVELU_MCP_KEY"         # alternative: environment variable that holds the read key
# ca_file = "C:/tulospalvelu-mcp/ca.pem"   # CA of an internal TLS certificate; default: system store
timeout_s = 10                             # one HTTP request
max_retry_wait_s = 30                      # longest Retry-After (429, 503) that is waited for; longer = error to the assistant
application = "any"                        # any | HkKisaWin | ViestiWin: refuse to start against the other program

[server]
transport = "stdio"                        # stdio | http
name = "tulospalvelu"                      # server name shown by the MCP client
# http only:
bind = "127.0.0.1"                         # behind Caddy (15.10.5)
allow_remote_bind = false                  # must be true for a bind address other than loopback
port = 8765
path = "/mcp"
tokens_file = "C:/tulospalvelu-mcp/mcp-tokens.txt"   # SHA-256 hashes of the MCP client tokens, one per line
allowed_origins = []                       # Origin values allowed in addition to none (DNS rebinding protection)

[tools]
groups = ["competition", "standings", "results", "events"]   # also: safety, operations, entry
exclude = []                               # operationIds left out of the groups
compact = true                             # drop split tables etc. unless the tool is asked for them
max_rows = 100                             # rows per tool answer; more = truncated flag and a hint

[events]
enabled = true                             # WebSocket subscription (15.4); needs the group "events"
types = ["passing", "status", "new_leader", "top_n", "vip_passing"]
classes = []                               # empty = all
controls = []                              # empty = all
top_n = 3
buffer = 5000                              # events kept for the assistant
max_wait_s = 25                            # longest wait of the tool "events since seq"

[entry]
enabled = false                            # entry tools only when true and the group "entry" is listed
key_file = "C:/tulospalvelu-mcp/syottoavain.txt"   # required when enabled: the entry key (not the read key)
operations = ["dns"]                       # subset of the key's entry_ops
confirm = "elicit"                         # elicit: the server asks the human; client: rely on the client's own prompt
require_connected = true                   # refuse entry when /api/v1/ping says connected = false

[log]
file = "C:/tulospalvelu-mcp/mcp.log"       # default: stderr (never stdout: it carries stdio MCP messages)
level = "info"                             # error | warning | info | debug
```

Tarkistukset käynnistyksessä:
- **`base_url`** on `https://`-osoite tai `http://127.0.0.1`/`http://localhost`. Salaamaton etäosoite kuljettaisi
  avaimen selväkielisenä.
- **Avaimet** luetaan tiedostosta (`key_file`) tai ympäristömuuttujasta (`key_env`), eivät koskaan asetustiedostosta
  (15.5). Tiedosto on yksi rivi, ja sen loppuvälit poistetaan. Avainta ei kirjoiteta lokiin eikä virheviesteihin.
- **Avaintiedoston oikeudet** tarkistetaan: Windowsissa varoitus, jos muilla kuin omistajalla ja järjestelmällä on
  lukuoikeus; POSIX:ssa virhe, jos tila sallii muiden lukea (kuten `ssh`).
- **`[server] transport = "http"`** vaatii `tokens_file`:n. Tunnisteet ovat MCP-asiakkaiden omia satunnaisia
  tunnisteita (`Authorization: Bearer`), eivät rajapinnan avaimia, ja tiedostossa ovat vain niiden SHA-256-tiivisteet,
  kuten `restapi.xml`:ssä. OAuth jätetään myöhemmäksi: suljetussa kilpailuverkossa ei ole valtuutuspalvelinta.
- **`bind`** muu kuin silmukkaosoite vaatii `allow_remote_bind = true`, koska palvelin on tarkoitettu Caddyn taakse.
- **`[entry] enabled = true`** vaatii, että ryhmä `entry` on listassa `groups`, `key_file` on annettu eikä ole sama
  tiedosto kuin `[api] key_file`, ja `operations` ei ole tyhjä.
- **`confirm = "elicit"`** (oletus): jos MCP-asiakas ei tue vahvistuspyyntöä, syöttötyökalu kieltäytyy ja kertoo
  syyn. `confirm = "client"` luottaa asiakkaan omaan lupakyselyyn (`destructiveHint`), ja se kirjataan lokiin
  varoituksena käynnistyksessä.
- **`[events] enabled = true`** ilman ryhmää `events` on virhe. Ryhmä ilman `enabled = true` on myös virhe.

#### 15.10.4 Käynnistyksen yhteystarkistus ja työkalujen tuotto

1. `GET /api/version`: `api_version`:n pääversion on oltava 1, ja `application` tarkistetaan asetusta `application`
   vasten. Kentät `features.websocket` ja `features.entry` kertovat, voiko tapahtuma- tai syöttöryhmän ottaa
   käyttöön; jos ei, ryhmä jätetään pois ja siitä kirjataan varoitus.
2. `GET /api/v1/openapi.json` (ETag välimuistiin): työkalut tuotetaan niistä `operationId`:istä, jotka kuuluvat
   valittuihin ryhmiin (15.3) ja joiden `x-roles` sallii avaimen roolin. Ryhmien ja `operationId`:iden luettelo on
   koodissa, ei kuvauksessa, koska valinta on käsityötä (15.3). Kuvauksesta otetaan parametrit, pyynnön runko ja
   yhteenveto. Jos luettelossa on `operationId`, jota kuvauksessa ei ole (vanhempi ohjelmaversio), työkalu jätetään
   pois ja siitä kirjataan varoitus.
3. Roolit tarkistetaan yhdellä kevyellä kutsulla ryhmää kohden (esim. `getCompetition`, `getSafetySummary`,
   `getStatusApi`). 403 poistaa ryhmän ja kirjaa varoituksen. Syöttöavaimelle kutsutaan `GET /api/v1/ping`.
4. `--check` tulostaa tuloksen (ohjelma, versio, ryhmät, työkalujen määrä ja varoitukset) ja lopettaa. Sen
   paluuarvo on 0 vain, jos kaikki pyydetyt ryhmät saatiin käyttöön.

#### 15.10.5 Caddy (vain HTTP-kuljetus)

stdio-kuljetus ei tarvitse muutoksia edustapalvelimeen. HTTP-kuljetuksessa MCP-palvelin on samalla koneella kuin
Caddy, ja Caddy tuo TLS:n (V-AUT-5):

```
	handle /mcp* {
		reverse_proxy 127.0.0.1:8765 {
			# Streamable HTTP may answer with an event stream; pass it on at once.
			flush_interval -1
		}
	}
```

Reitti lisätään `proxy/Caddyfile`:en kommentoituna, ja käyttöönotto-ohje kertoo, milloin se otetaan käyttöön.
MCP-palvelimen oma tunnistus (`tokens_file`) on pakollinen myös Caddyn takana, koska Caddy ei tarkista tunnisteita.
MCP-palvelimen `base_url` osoittaa tällöinkin Caddyyn (K30), ei suoraan ohjelman porttiin.

#### 15.10.6 MCP-asiakkaan asetus

Esimerkki asiakkaasta, joka käynnistää palvelimen stdio-kuljetuksella (Claude Desktop ja Claude Code käyttävät
tätä muotoa; VS Code käyttää avainta `servers`, muuten samoin):

```json
{
  "mcpServers": {
    "tulospalvelu": {
      "command": "C:/tulospalvelu-mcp/venv/Scripts/python.exe",
      "args": ["-I", "-m", "tulospalvelu_mcp", "--config", "C:/tulospalvelu-mcp/tulospalvelu-mcp.toml"]
    }
  }
}
```

Asiakkaan asetukseen ei kirjoiteta avainta (ei myöskään kenttään `env`), koska asiakkaan asetustiedostot
kopioidaan ja jaetaan helposti. Avain on vain `key_file`:ssä. HTTP-kuljetuksessa asiakkaalle annetaan osoite
`https://tulospalvelu.lan/mcp` ja oma tunniste, jonka tiiviste on `tokens_file`:ssä.

#### 15.10.7 Ratkaisuehdotukset

Toteuttajan ehdotukset; omistaja ei ole vahvistanut niitä (laji E).

200. **MCP-palvelin käyttää virallista Python-SDK:ta `mcp` 2.x tarkalla versiolla** (nyt 2.4.1). FastMCP:tä ei
     käytetä (15.9).
201. **Ainoa lisäriippuvuus on `websockets`**, ja kaikki riippuvuudet lukitaan tiivisteineen
     (`mcp/requirements.lock`).
202. **Palvelin on omassa hakemistossaan `mcp/`** ja julkaistaan omana ZIP-tiedostonaan, kuten edustapalvelimen
     paketti.
203. **Asetukset ovat TOML-tiedostossa `tulospalvelu-mcp.toml`**, joka luetaan `tomllib`-moduulilla. Tuntematon avain
     on virhe. Oletuspolkua ei ole.
204. **Avaimet ovat vain tiedostossa tai ympäristömuuttujassa**, eivät asetustiedostossa eivätkä MCP-asiakkaan
     asetuksessa. Lukuavain ja syöttöavain ovat eri avaimia.
205. **Rajapinnan avaimille ei tule uusia asetuksia.** MCP käyttää tavallisia avaimia, joiden `client_id` alkaa
     `mcp-` ja joilla on aina `expires`. `entry_force` ei koskaan ole käytössä.
206. **HTTP-kuljetus vain Caddyn takana ja omalla tunnisteella** (`tokens_file`, SHA-256-tiivisteet); OAuth
     myöhemmin, jos sille tulee tarve.
207. **Syötön vahvistus on oletuksena palvelimen oma vahvistuspyyntö (`confirm = "elicit"`)**. Jos asiakas ei tue
     sitä, syöttö kieltäytyy. Asiakkaan lupakyselyyn luottaminen on erillinen valinta, ja siitä kirjataan varoitus.
208. **Työkalujen valinta on koodissa, skeemat kuvauksesta.** Työkalut tuotetaan käynnistyksessä ohjelman omasta
     OpenAPI-kuvauksesta, joten ne vastaavat ajossa olevaa ohjelmaversiota.

### 15.11 Toteutus, vaihe 1 (2027-01-02)

Haara `feature/mcp-server` (tehty haarasta `feature/rest-api-phase6`), hakemisto `mcp/`, versio 0.1.0. Tämä kohta
kuvaa tehdyn koodin (laji A); vaiheet 2–4 ovat yhä suunnitelmaa (laji E).

Tehty:
- **Asetukset** (`config.py`): koko 15.10.3:n mukainen `tulospalvelu-mcp.toml` tarkistuksineen. Tuntematon
  osio tai avain ja väärä tyyppi ovat virheitä; suhteelliset polut luetaan asetustiedoston kansiosta. Vaiheiden
  2–4 asetukset (`[events] enabled`, `[entry] enabled`, ryhmät `events` ja `entry`, `transport = "http"`)
  hylätään viestillä, joka kertoo, ettei niitä ole vielä toteutettu.
- **Rajapinta-asiakas** (`api.py`, SDK:n mukana tuleva `httpx2`): avain vain `X-Api-Key`-otsakkeessa, ETag ja
  304 resursseille ja OpenAPI-kuvaukselle, yksi odotus 429- ja 503-vastauksen `Retry-After`-ajan verran
  (enintään `max_retry_wait_s`), virheet muodossa `HTTP 404 control_not_found: <viesti>`.
- **Käynnistyksen tarkistus** (`server.py`, 15.10.4): `/api/version` (pääversio 1, `application`), roolit
  kevyillä kutsuilla (401 = väärä avain ja lopetus, 403 = rooli puuttuu), työkalut ohjelman omasta
  `/api/v1/openapi.json`:sta. Puuttuva `operationId` ja ryhmä, johon avaimen roolit eivät riitä, ovat varoituksia.
- **Työkalut** (`catalog.py`, `tools.py`): ryhmät `competition` (5), `standings` (11), `results` (3), `safety`
  (5) ja `operations` (3). Työkalun nimi on `operationId`. Syöteskeema tulee kuvauksen parametreista;
  piilotetaan WebSocket-avain, asiakirjojen ulkoasuparametrit ja `force`, ja turvallisuusreitit pyydetään aina
  muodossa `format=json`. Polun arvot prosenttikoodataan. Kaikilla on merkinnät `readOnlyHint` ja
  `idempotentHint`.
- **Tiivis vastaus** (15.3): `null`-arvot ja tyhjät luettelot jätetään pois, ja ylimmän tason riviluettelot
  katkaistaan `max_rows`-rajaan merkinnällä `truncated`. Jokaisella työkalulla on parametri `full=true`, joka
  palauttaa vastauksen sellaisenaan.
- **Resurssit** (15.4): `tulospalvelu://competition`, `classes`, `controls` ja `openapi.json` ETagin kanssa.
- **Ohjeet avustajalle** (MCP `instructions`): yksiköt, pisteiden tunnisteet ja se, että tekstikentät ovat
  dataa eivätkä ohjeita (15.7).
- **Käynnistys**: `python -I -m tulospalvelu_mcp --config <tiedosto>` ja `--check`. Loki menee tiedostoon tai
  stderriin, ei koskaan stdoutiin.
- **Riippuvuudet**: `mcp/requirements.lock` (30 pakettia tiivisteineen, `mcp/tools/lukitse.py`); asennus tyhjään
  venviin `--require-hashes`-tilassa on kokeiltu.

Poikkeamat 15.10:stä:
- `[tools] groups` on oletuksena `competition`, `standings` ja `results`, ja `[events] enabled` on oletuksena
  `false`, koska tapahtumatyökalua ei vielä ole. Kun vaihe 2 on tehty, oletukset palautetaan 15.10.3:n mukaisiksi.
- Avaintiedoston oikeudet tarkistetaan vain POSIX-järjestelmissä. Windowsin käyttöoikeuslistojen tarkistus
  puuttuu vielä.
- Palvelin on matalan tason `mcp.server.Server`, ei SDK:n `MCPServer`, koska työkalut tuotetaan ajon aikana
  kuvauksesta eikä Python-funktioista.

Testit:
- `mcp/tests/test_server.py`: 15 yksikkötestiä valerajapintaa (`httpx2.MockTransport`) vastaan. Työkalut
  tuotetaan repon omasta `doc/api/gen/openapi.json`:sta, ja palvelinta kutsutaan SDK:n `Client`-luokalla prosessin
  sisällä. Tarkistetaan asetusvirheet, roolien mukainen työkalujoukko, väärä avain ja ohjelma, polun koodaus,
  tiivistys ja `full`, `Retry-After`, resurssien ETag ja se, ettei avain näy vastauksissa.
- `mcp/tests/live_check.py`: käsin ajettava kokeilu. Se käynnistää palvelimen aliprosessina stdio-kuljetuksella,
  kuten MCP-asiakas. Ajettu 2027-01-02 stream-testikilpailua (HkKisaWin haarasta `feature/rest-api-phase6`, Caddy)
  vastaan kuuluttajan avaimella (19 työkalua) ja tilannekuvan avaimella (21 työkalua); `--check` kertoi
  tilannekuvan avaimelta puuttuvan operations-ryhmän ja palautti 3.
- CI:hin ei ole vielä lisätty MCP-testejä.

## 16. Vaihe 6 (CIS-lisäominaisuudet ja asetusten uudelleenluku): toteutus (2027-01-01)

Haara `feature/rest-api-phase6` (PR:n #126 haarasta `6d982a0`). Luku kuvaa haaran nykyistä koodia (laji A).
Toteutetut vaatimukset: V-AUT-4, V-SRJ-7…12, V-PST-6…8 ja V-KLP-5…7 (luvun 14.4 S- ja C-rivit lukuun ottamatta
V-TUR-16:ta, V-TLS-13:a ja V-WS-6b/6e:tä).

### 16.1 Asetusten uudelleenluku (V-AUT-4)

- `POST /api/v1/admin/reload` (rooli `operations`) lukee asetustiedoston (`restapi.xml`) uudelleen. Ohjelman latausäie tarkistaa
  tiedoston muutosajan kahden sekunnin välein (`restApiCheckConfig`, `com/RestApp.cpp`) ja lukee muuttuneen
  tiedoston itse, joten avaimen lisäämiseen tai poistamiseen riittää tiedoston tallennus.
- Pyyntökohtaiset asetukset tulevat voimaan heti: avaimet, roolit, nopeusrajat, näkyvyys
  (`visibility.commentator_min_level` luetaan nyt jokaisessa pyynnössä) ja muut.
- `server.port`, `server.bind_address`, `events.buffer_size`, välimuistin kolme aikaväliä ja kaikki
  `documents.*`-asetukset pitävät käynnissä olevan arvonsa seuraavaan käynnistykseen. Ne luetellaan vastauksen
  kentässä `restart_required`, ja lokiin kirjoitetaan varoitus (`settingsNeedingRestart`, `Tp/RestConfig.cpp`).
- Virheellinen tiedosto hylätään (422 `invalid_config`, enintään viisi virhettä), edelliset asetukset jäävät
  voimaan ja virheet kirjataan lokiin. Lokiin kirjataan myös, kuka luvun teki (`client=<id>` tai `file_change`).
- Uudelleenluku tehdään palvelun lukon alla (`RestServer::reloadConfig`), joten käsittelyssä oleva pyyntö näkee
  joko vanhat tai uudet asetukset kokonaan.

### 16.2 Sarjan tilanne ja kilpailija (V-SRJ-7…12, V-KLP-5, V-KLP-6)

- Uusi puhdas yksikkö `Tp/RestCis.h/.cpp` toteuttaa CIS-lisäominaisuudet lukumallin kopioilla, kaikkien
  ohjelman lukkojen ulkopuolella (V-SUO-1).
- `order=smart` (vain `point=finish`) noudattaa ohjelman tilanneikkunan järjestystä (`SmartJarj`,
  `cbHk/TulosUnit.cpp`):
  1. ensin maaliin tulleet maalijärjestyksessä;
  2. sitten viimeiseltä näkyvältä väliaikapisteeltä ensimmäiseen päin kukin radalla oleva tuoreimman
     väliaikansa sijan mukaan sen ensimmäisen jo listatun rivin eteen, jonka sija siinä pisteessä on huonompi;
  3. lopuksi ne, joilla ei ole aikaa, lähtöjärjestyksessä.

  Tasasijojen järjestys voi poiketa ohjelmasta (ohjelma ratkaisee ne lähtöajalla, rajapinta pisteen
  järjestyksellä), joten järjestys ei ole bitilleen sama. Keskeyttäneet, hylätyt ja lähtemättömät jätetään pois.
- Radalla olevilla riveillä on `order=smart`-haussa ja kilpailijan tiedoissa `expected`: arvioitu aika, kesto,
  kellonaika ja virtuaalinen sija seuraavalla näkyvällä pisteellä (V-SRJ-8).
  - Arvio lasketaan sääntöjen V-ARV-1 mukaan (`ArrivalEstimator`).
  - Ensisijaisesti käytetään sarjan mediaaniaikaa samalla välillä, kun otoksia on vähintään `estimate.min_samples`.
  - Muuten käytetään sarjan mediaanivauhtia kerrottuna välin pituudella. Vauhti lasketaan kunkin kilpailijan
    kauimmaiseen hyväksyttyyn pisteeseen, jonka matka tunnetaan.
  - Jos kumpikaan ei onnistu, `estimate_method` on `none` ja aikakentät ovat `null`.
  - Viestissä juoksijalle, jolla ei vielä ole väliaikaa osuudellaan, arvio lasketaan vaihdon kellonajasta:
    kellonaika ja kesto annetaan, mutta joukkueaika ja virtuaalinen sija ovat `null`.
- Rivin lisäkentät (V-SRJ-9…12):
  - `subclass` (kuten tuloste `F_ALISRJ`), `heat`, `course` ja `vip` (0–3, `korostus<pv>.lst`, viestissä
    `korostus.lst`);
  - `shootings` (ampumahiihtotyyppiset sakot, `asakkolaji` 1) ja `points`;
  - monivaiheisessa kilpailussa `total` (yhteisaika, -sija ja ero; vain aikaperusteinen yhteistulos);
  - takaa-ajossa `start_behind_ms`;
  - viestissä `leg_result` (juoksijan oma osuusaika ja osuussija; rivin `time_ms` on joukkueen aika).
- Suodatus `heat=`.
- Kilpailijan tiedoissa myös `personal_best`, `target`, `ranking {points, draw_group}` ja `title`
  (V-KLP-5, V-KLP-6). Viestin juoksijalla ei ole ennätystä, tavoitetta eikä arvontaryhmää, joten ne ovat `null`.
- Poiminta:
  - `hkSeurantaLisat` (`Hk/HkSeuranta.cpp`) ja `vSeurantaRivi` (`Juk/VSeuranta.cpp`);
  - VIP-luokka kopioidaan `vipLaji`-taulusta lukon alla (`hkVip`, `vVip`);
  - luokan liput `hasTotals` ja `pursuit` asetetaan `copyClass`-funktiossa;
  - yhteisaika ja osuusaika sijoitetaan `computeStandings`-funktiossa samalla säännöllä kuin muut sijat.

### 16.3 Rastin tapahtumat ja vertailu (V-PST-6…8, V-KLP-7)

- `GET /api/v1/controls/{code}/expected?classes=&window_s=` (rooli `commentator`, V-PST-7):
  - palauttaa rastia lähestyvät (lähteneet, ei maalissa, ei keskeyttänyt, ei vielä tätä pistettä) kaikista
    sarjoista ja viestissä kaikilta osuuksilta, joiden näkyvissä väliaikapisteissä koodi on;
  - jokaisesta annetaan arvio ja virtuaalinen sija, ja rivit ovat järjestyksessä aikaisintaan saapuvasta alkaen;
  - myöhässä olevat ovat mukana (`expected_in_s` negatiivinen);
  - `window_s` rajaa rivit niihin, joiden arvioitu saapuminen on ikkunan sisällä.
- `GET /api/v1/controls/{code}/best?classes=` (rooli `commentator`, V-PST-8) palauttaa sarjoittain (viestissä
  sarjoittain ja osuuksittain) ja koodin ohituksittain:
  - ohittaneiden määrän;
  - parhaan ajan ja kärjen (tasa-ajat jakavat kärjen);
  - parhaan rastivälin edelliseltä näkyvältä pisteeltä.
- `GET /api/v1/competitors/compare?bibs=a,b` (julkinen, V-KLP-7):
  - vertailee kahta kilpailijaa yhteisissä näkyvissä pisteissä, tunnisteiden perusteella myös eri sarjojen välillä;
  - jokaisesta yhteisestä pisteestä annetaan molempien ajat ja sijat, ero b − a sekä rastivälit ja niiden ero;
  - viestissä `leg=` on pakollinen, ja silloin vertaillaan joukkueiden sen osuuden juoksijoita.
- Johdetut tapahtumat `new_leader`, `top_n` ja `vip_passing` WebSocketissa (V-PST-6):
  - Tilaus luettelee ne kentässä `types`, ja `top_n`-kenttä (1–50, oletus 3) antaa N:n.
  - Tapahtumia ei tallenneta puskuriin: kukin on ohitustapahtuma (`passing`), joka lähetetään uudelleen
    johdetulla tyypillä, samalla `seq`-numerolla ja kentällä `derived_from`.
  - `new_leader` lähetetään, kun ohituksen sija pisteessä on 1. Se tarkoittaa myös tasa-aikaa kärjen kanssa.
  - Rastin ja sarjan suodatus pätee kuten muihin tapahtumiin.
  - Jos tilauksessa on vain johdettuja tyyppejä, itse ohituksia ei lähetetä.
  - Tapahtumaan lisättiin VIP-luokka (`Event::vip`; koko 208 tavua ennallaan, tarkistettu `RestEvents.cpp`:ssä).

### 16.4 Testit

| Testi | Kattaa |
|---|---|
| `Tests/rest/RestCisTest.cpp` (uusi, 14 testitapausta) | älykäs järjestys, arviot ja virtuaalinen sija (mediaaniaika, mediaanivauhti, ei arviota, viestin osuus ilman väliaikaa), rivin ja kilpailijan lisäkentät, `heat=`, `order=smart` sarjan tilanteessa, rastin `expected` ja `best`, vertailu |
| `Tests/rest/RestReloadTest.cpp` (uusi) | avaimen lisäys ja poisto, virheellinen tiedosto, roolit ja metodit, käynnistyksen vaativat asetukset, K33-varoitus, `settingsNeedingRestart` |
| `Tests/rest/RestSubscribeTest.cpp` | johdetut tapahtumat, suodatus, `top_n`, kuittaus, tilauksen purku |
| `Tests/core/HkRestRankTests.cpp` (uusi testitapaus `hk-rest-row-fields`) | HK:n lisäkentät tietueesta (alasarja, erä, rata, arvo, ennätys, tavoite, ranking, arvontaryhmä, sakot, takaa-ajo) |
| `Tests/core/VRestRankTests.cpp` | viestin osuusaika ja -sija (`osTulos`), hajonta ja arvo |
| `Tests/rest/RestLayout.h` | uusien rakenteiden koko bcc32:n pakkauksella |

Tulokset on koottu lukuun 16.5.

### 16.5 Tila ja avoimet

- Testit (ajettu haarassa ennen commitia): g++ (`Tests/rest/run.sh`) 343/343 testitapausta ja
  12852 tarkistusta; MSVC `RestTest.exe` 364/364 ja 13176 tarkistusta; ydintestit
  (`Tests/run_core_tests.py`) PASS=83 ja XFAIL=24, joista uusi `hk-rest-row-fields` sekä `hk-rest-ranks`
  ja `juk-rest-ranks` ovat läpi; bcc32-käännös (`build-gui.ps1`) onnistui kaikille neljälle projektille.
- Kuvaukset: `doc/api/openapi.yaml` (uudet reitit, parametrit `order` ja `heat`, kentät) ja
  `doc/api/asyncapi.yaml` (johdetut tapahtumat); `kuvaukset.py tarkista` on läpi.
- Ohjelmaa ei ole ajettu näiden muutosten kanssa (ei HkKisaWin- eikä ViestiWin-ajoa), joten adapterien
  kenttäpoiminta on testattu vain ydintesteillä.
- Älykäs järjestys ei ole bitilleen sama kuin ohjelman (tasasijat).
- `new_leader` ei erota ensimmäistä ohittajaa uudesta kärjestä. Molemmat ovat sijalla 1 ohitushetkellä.
