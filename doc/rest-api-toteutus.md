# REST-rajapinta: toteutuksen tila

> Päivitetty 2026-11-29. Haara `feature/rest-api`. Vaatimukset: `doc/rest-api-vaatimukset.md`
> (luonnos 14). Työn seuranta: GitHub-issue #97.
>
> Tämä tiedosto on jatko-ohje: mitä on tehty, miten se testataan ja mitä seuraavaksi tehdään.
> Koodiviitteiden polut ovat suhteessa hakemistoon `TPsource/V52/`. Tiedon lajit (`AGENTS.md`):
> luku 2 kuvaa tehtyä koodia, luku 5 nykyisen koodin kohtia, joihin seuraava erä kytkeytyy
> (luettu revisiosta f7fe553, ei muuttunut d42aa5a:ssa), ja luvut 6–7 suunniteltua työtä.

## 1. Tilanne lyhyesti

| Vaihe (vaatimukset luku 11) | Tila |
|---|---|
| 0. Esitehtävät (SportIdent-haaran merge, testien CI-kytkentä) | **Ohitettu toistaiseksi** omistajan päätöksellä: työ tehdään `main`in päältä (poikkeama V-ARK-8, kirjattu vaatimuksiin). Testien CI-kytkentä on tekemättä. |
| 1. Perusta, erä 1: puhtaat yksiköt | **Valmis.** Testattu g++:lla (Linux ja WSL) ja MSVC:llä. |
| 1. Perusta, erä 2: Windows-kytkentä | **Kesken.** Valmis: Winsock-palvelin `com/RestServer`, sen integraatiotestit, MSVC-testiprojekti ja Caddy-ajo (luku 2.6). Tekemättä: sovittimet, käynnistys ja RAD Studio -projektit (luku 6), koska ne vaativat C++Builderin. |
| 2–5 | Aloittamatta. |

Erän 1 yksiköt ja `com/RestServer.cpp` on käännetty MSVC:llä (v145), mutta ei vielä C++Builderin
`bcc32`:lla. `RestServer.cpp` on tarkistettu C++03-tilassa 32-bittisellä MinGW-kääntäjällä
(`i686-w64-mingw32-g++ -std=c++03 -pedantic -Werror`), myös `<windows.h>`:n jälkeen
sisällytettynä. Vasta bcc32-käännös todentaa yhteensopivuuden.

Päätökset, jotka ohjaavat toteutusta: K25 (C++ sovelluksen sisällä), K30 (käyttäjät vain
edustapalvelimen kautta, erillään tulospalveluverkosta), K21 (vain HkKisaWin ja ViestiWin).
Avoimet: K23, K26–K29, K31 (vaatimukset luku 13).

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
| `/api/docs` | avoin | valmis, minimaalinen sivu reittitaulukosta (V-SPEC-6) |
| `/api/v1/openapi.{json,yaml}`, `/api/v1/asyncapi.{json,yaml}` | avoin | valmis, jos sisältö annetaan `ApiDescriptions`issa; muuten 503 `not_available` |
| `/api/v1/competition` | public | **odottaa sovitinta** |
| `/api/v1/classes` | public | **odottaa sovitinta** |
| `/api/v1/classes/{class}/splits` | public | **odottaa sovitinta** |
| `/api/v1/classes/{class}/legs/{leg}/splits` | public, vain viesti | **odottaa sovitinta** |
| `/api/v1/controls` | public | **odottaa sovitinta** |
| `/api/v1/status` | commentator, operations | **odottaa sovitinta** |
| `/api/v1/status/connections` | operations | **odottaa sovitinta** |

Uusi operaatio lisätään kolmeen paikkaan: `RouteId` (`RestRouter.h`), `ROUTES[]`
(`RestRouter.cpp`) ja `doc/api/openapi.yaml`. Testi `RestSpecTest` kaatuu, jos ne eroavat.

### 2.4 Kuvaukset ja käyttöönotto (`doc/api/`)

| Tiedosto | Tila |
|---|---|
| `openapi.yaml` | OpenAPI 3.1, vaiheen 1 operaatiot ja skeemat. Validoitu `openapi-spec-validator`illa (ei vielä osa käännöstä). Kenttien skeemat ovat ehdotuksia, jotka tarkennetaan sovitinta tehtäessä. |
| `asyncapi.yaml` | AsyncAPI 3.0 -luonnos (`hello`, `subscribe`, `unsubscribe`, `passing`, `gap`, `error`). Valmistuu vaiheessa 3. |
| `deploy/restapi.xml` | Esimerkkiasetukset. Esimerkkiavainten tiivisteet ovat sanojen `example-cis` ja `example-safety` SHA-256-arvot. |
| `deploy/Caddyfile` | Profiilin runko K30:n mukaan: Caddy käyttäjäverkon osoitteessa, sovellus `127.0.0.1:8080`:ssa, avain pois lokista, terveystarkistus. **Ajettu Caddy 2.11.9:llä 2026-11-29** (luku 3.1). |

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

## 3. Testit

Ajo hakemistosta `TPsource/V52`:

```
./Tests/rest/run.sh                # g++, 32-bittinen wchar_t
CXX="g++ -fsanitize=address,undefined -fno-sanitize-recover=all" ./Tests/rest/run.sh
CXX="g++ -funsigned-char -fshort-wchar" ./Tests/rest/run.sh   # Windows-kääntäjiä vastaava char/wchar_t
```

Skripti kääntää ensin jokaisen yksikön erikseen tilassa `-std=c++03 -pedantic -Werror`
(V-YHT-3) ja sitten testit (doctest, C++11). Tulos 2026-11-29 (WSL, Ubuntu 24.04, g++ 13.3):
**62 testitapausta, kaikki läpi** kaikilla kolmella tavalla. Testiohjelma on `./RestTest`
(`.gitignore`ssa).

Windowsissa `run.sh` haetaan CRLF-rivinvaihdoin (`core.autocrlf=true`), jolloin `sh` antaa
virheen `set: Illegal option -`. WSL:ssä ajetaan kopio, josta CR-merkit on poistettu:

```
tr -d '\r' < Tests/rest/run.sh > /tmp/run.sh; OUT=/tmp/RestTest sh /tmp/run.sh
```

**MSVC:** `VS/Tests/RestTest.sln` (Release/Debug, Win32, v145). Samat testitiedostot ja lisäksi
`RestServerTest.cpp` (vain Windows, Winsock). Ajetaan hakemistosta `TPsource/V52`, jotta
`doc/api` löytyy:

```
MSBuild.exe VS\Tests\RestTest.sln /p:Configuration=Release /p:Platform=Win32
VS\Tests\Release\RestTest.exe
```

Tulos 2026-11-29 (MSVC 19.52): **72 testitapausta, kaikki läpi** Release- ja Debug-käännöksellä.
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
5. **`expires="2026-12-31"`** tarkoittaa päivän loppua UTC-aikaa (yksikkö ei tunne aikavyöhykettä).
6. **Avaimen IP-rajaus** vertaa osoitetta merkkijonona; verkkoalueita (CIDR) ei tueta.
7. **Kuvausten ETag** on SHA-256:n 32 ensimmäistä heksamerkkiä; heikko `W/`-tagi hyväksytään (V-PRX-7 b).

## 5. Nykyisen koodin kohdat seuraavaa erää varten

Luettu revisiosta f7fe553 (koodi ei muuttunut d42aa5a:ssa). Tarkista rivit ennen käyttöä.

| Tarve | Kohta |
|---|---|
| Käynnistysparametri `RESTAPI` (V-KONF-1) | Parametrien luku: `Hk/HkInit.cpp:748` (vrt. `SQLSTART`), `Juk/VInit.cpp:837`, GUI-asetukset `cbHk/UnitCfg.cpp:2380` |
| Versiotiedot (V-VER-1) | `Hk/BuildNo.h:17-18` (`VERSIOKDI`, `BUILD`, `wchar_t`-literaaleja) |
| Status-luvut (V-STA-1/2) | `cbHk/UnitStatus.cpp` (`TFormStatus::Lukumaarat`), globaalit luvussa 2.1 vaatimuksissa; H-139 (HK:n laskurivirhe) |
| Yhteyksien tila (V-STA-4) | `naytayhteydet()` `cbHk/UnitStatus.cpp:153`, `ViestiWin/UnitStatus.cpp:93`; `lahettamatta()` `Tp/TpComY.cpp:471` |
| Muutoslaskurin ja tapahtumien kytkentä (V-VM-1, V-VM-13) | `addtapahtuma` kutsut `Hk/HkDat.cpp:1247`, `Juk/vdat.cpp:795,807`; `kirjKilpSQL(d)` `Hk/HkDat.cpp:592`; konsolin tyhjät vastineet `HkConsole/HkCons0.cpp:79,141`, `JukConsole/laskent0.cpp:38` |
| Väliaikapisteet (V-VAP-1/2) | `sarjatietue::va_matka`, `va_koodi`, `va_piilota`; ratatiedot `ratatp.rastikoodi[]`, `matka[]` (vaatimukset luku 2.1) |
| Lukko | `tall_CriticalSection`; lue tietue vain lukon sisällä (V-ARK-6; H-007, SI-1) |
| Winsock-pohja | `com/WinUDP.cpp` (TCP-palvelin; huomaa avoimet H-027, H-028, H-155 – älä kopioi niiden malleja) |
| Projektit | `RADStudio10/HkKisaWin.cbproj`, `ViestiWin.cbproj`: `<CppCompile Include="..\Tp\TpComY.cpp"><BuildOrder>77</BuildOrder></CppCompile>` -muotoiset rivit |

## 6. Seuraava erä: Windows-kytkentä (vaihe 1, erä 2)

Ehdotettu järjestys. Jokainen kohta on suunniteltu muutos (laji E).

### 6.1 Ennen koodia

- Arvioi ristiriitojen riski SportIdent-haaran kanssa (SI-11), koska tämä erä koskee `Hk/`-,
  `Juk/`- ja GUI-tiedostoja (vaatimukset V-ARK-8, poikkeama).
- Lue `doc/arkkitehtuuri/merkistot.md` ennen kuin muokkaat olemassa olevaa tiedostoa. Älä muuta
  merkistöä, BOMia tai rivinvaihtoja. Uudet kommentit englanniksi ja ASCII:na.

### 6.2 Uudet tiedostot (vain RAD Studio -projekteihin, V-ARK-7)

1. ~~**`com/RestServer.cpp/.h`**~~ **Tehty 2026-11-29** (luku 2.6). Ei vielä lisätty
   `.cbproj`-tiedostoihin: se lisätään samassa muutoksessa kuin käynnistys (kohta 3), jotta
   bcc32-käännös todennetaan kerralla. Lokifunktioksi tarvitaan säieturvallinen kirjoitus
   sovelluksen lokiin.
2. **`Hk/HkRest.cpp`** ja **`Juk/VRest.cpp`**: `DataProvider`-toteutukset. Kopioivat tarvittavat
   kentät `tall_CriticalSection`in sisällä ja muodostavat JSONin lukon ulkopuolella (V-SUO-1).
   Vaiheessa 1 suora kopiointi pyynnöstä riittää; lukumallit (V-VM-*) tulevat vaiheessa 2.
   Merkkijonot: `utf8FromWide` / `utf8FromCp1252`.
3. **Käynnistys**: parametri `RESTAPI=<polku>` tai `RESTAPI=1` (luku 5), tiedoston luku
   (`parseRestConfig`), käytetyt arvot lokiin (`describe()`), virheet näkyviin käyttäjälle.
   Uudelleenluku (V-KONF-3) voi odottaa vaiheeseen 2.
4. **`AppInfo`**: `VERSIOKDI`, `BUILD` (`wchar_t` → UTF-8), `SPORTIDENT`-käännösehto,
   käynnistysaika. `git_commit` jää `null`iksi, kunnes käännös antaa sen.

### 6.3 Kuvausten sulautus ja validointi (V-SPEC-2, V-TST-7)

- Käännöksen esivaihe: validoi `openapi.yaml` ja `asyncapi.yaml`, tuota JSON-muodot ja
  RC-tiedosto (`RCDATA`), josta `ApiDescriptions` täytetään. Työkalujen versiot lukitaan
  (`doc/api/`), ja puuttuva työkalu keskeyttää käännöksen. Ajetaan `build-gui.ps1`:ssä ja CI:ssä.
- `info.version` → `ApiDescriptions.openapiVersion`/`asyncapiVersion`.
- `servers`-kenttien täyttö ajon aikana (V-SPEC-3) on tekemättä.

### 6.4 Testit Windowsilla

- ~~MSVC-testiprojekti REST-yksiköille~~ **Tehty 2026-11-29:** `VS/Tests/RestTest.sln` (luku 3).
- CI: `Tests/rest/run.sh` Linux-työhön ja `RestTest.sln` Windows-työhön (vaatimus V-TST-5).
  Tekemättä. CI käyttää työkalusarjaa `v143` (`/p:PlatformToolset=v143`), jolla projektia ei
  ole vielä käännetty. `run.sh` tarvitsee Linux-työssä LF-rivinvaihdot; repossa ne ovat LF,
  joten ongelma koskee vain Windows-checkoutia (luku 3).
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
- Vaihe 5: syötöt; K31 on päätettävä ennen V-VKA-4:n toteutusta.

## 8. Ympäristöt

**Erä 1:** Linux, g++ 14.2 (Debian). Windows-kääntäjiä ei ollut käytettävissä. Python-työkaluja
(`pyyaml`, `openapi-spec-validator`) käytettiin vain kertaluonteiseen tarkistukseen; niitä ei
ole lisätty repoon.

**Erä 2 (2026-11-29):** Windows 11, VS 2026 Build Tools (MSVC 19.52, v145), Windows SDK
10.0.26100.4188 (ei uudempaa, ks. CLAUDE.md), WSL 2 + Ubuntu 24.04 (g++ 13.3,
`g++-mingw-w64-i686`), Python 3.13 (openapi-spec-validator 0.9.0, PyYAML 6.0.4), Caddy 2.11.9.
C++Builder 13 ei ollut asennettuna, joten bcc32-käännös ja erän loput kohdat (luku 6.2, kohdat
2–4) jäivät tekemättä.
