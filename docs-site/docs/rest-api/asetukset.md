# Asetukset

Rajapinnan asetukset ovat tiedostossa `restapi.xml` kilpailun kansiossa (käynnistysparametri
`RESTAPI=1`) tai parametrissa `RESTAPI=<tiedosto>` nimetyssä tiedostossa. Jokainen osa on oma
elementtinsä, ja asetukset ovat sen määreitä, esimerkiksi
`<server port="8080" bind_address="127.0.0.1"/>`. Puuttuva asetus saa oletusarvon.

Ohjelma kirjoittaa käynnistyksessä jokaisen käytetyn arvon lokiin `restapi.log` (rivit
`config osa.asetus = arvo`). Tuntematon asetus tai virheellinen arvo hylkää koko tiedoston, eikä
rajapinta silloin käynnisty.

Ohjelma huomaa tiedoston muutoksen käydessään muutaman sekunnin kuluessa ja lukee sen uudelleen;
saman tekee pyyntö `POST /api/v1/admin/reload` (rooli `operations`). Avaimet, roolit, näkyvyys,
pyyntöraja ja muut pyyntöä koskevat asetukset tulevat voimaan heti. `server`-osan osoite ja portti,
`events buffer_size`, `cache`-osan aikavälit ja koko `documents`-osa tulevat voimaan vasta, kun
ohjelma käynnistetään uudelleen; lokiin tulee niistä rivi `warning config ... changed`.
Virheellinen tiedosto ei kaada käynnissä olevaa rajapintaa: edelliset asetukset jäävät voimaan ja
lokiin tulee rivi `config_reload_rejected`.

Kyllä/ei-arvot kirjoitetaan `yes` tai `no`. Luettelot erotetaan pilkuilla.

## `server`: palvelin

| Asetus | Oletus | Merkitys |
|---|---|---|
| `port` | `8080` | Portti. |
| `bind_address` | `127.0.0.1` | Osoite, jota ohjelma kuuntelee. Oletus on vain oma kone; muu arvo kirjoittaa lokiin varoituksen. |
| `max_connections` | `64` | Yhtäaikaisten yhteyksien enimmäismäärä. |
| `max_request_bytes` | `16384` | Pyynnön enimmäiskoko tavuina. |
| `trusted_proxies` | ei mitään | Edustapalvelimet (Caddy), joiden ilmoittamaan asiakkaan osoitteeseen luotetaan. Caddyn kanssa `127.0.0.1`. |
| `cors_origins` | ei mitään | Muut sivustot, joiden selainsovellukset saavat käyttää rajapintaa suoraan. |
| `public_base_url` | ei | Rajapinnan julkinen osoite. Tämä versio ei vielä käytä sitä. |

## `docs`: kuvaukset

| Asetus | Oletus | Merkitys |
|---|---|---|
| `public` | `yes` | Versiotiedot ja rajapinnan kuvaukset ilman avainta. Ne eivät sisällä kilpailun tietoja. |
| `public_details` | `no` | Ohjelman käynnistysaika ja käännöksen tunniste kaikille (muuten vain roolille `operations`). |

## `auth`: avaimet ja roolit

| Asetus | Oletus | Merkitys |
|---|---|---|
| `mode` | `on` | `off` kytkee avaimet pois: kaikki pyynnöt saavat roolit `anonymous_roles`. Vain suljettuun verkkoon. |
| `anonymous_roles` | `public` | Ilman avainta tulevan pyynnön roolit. |
| `allow_anonymous_privileged` | `no` | Saako `anonymous_roles` sisältää roolit `safety`, `operations` tai `entry`. |

`<auth>`-elementin sisällä on avaimet, yksi `<key .../>` kutakin kohden. Avaimen määreet on
lueteltu sivulla [Käyttöönotto](kayttoonotto.md#api-avaimet).

## `visibility`: näkyvyys

| Asetus | Oletus | Merkitys |
|---|---|---|
| `commentator_min_level` | `1` | Pienin väliaikapisteen julkisuustaso, jonka kuuluttaja näkee (0–10). |
| `allow_birth_year` | `no` | Syntymävuosi kuuluttajalle. |

## `events` ja `websocket`: tapahtumat

| Asetus | Oletus | Merkitys |
|---|---|---|
| `events buffer_size` | `5000` | Muistissa pidettävien tapahtumien määrä. Asiakas, joka on ollut poissa pidempään, lataa tiedot alusta. |
| `websocket max_clients` | `32` | Yhtäaikaisten WebSocket-yhteyksien enimmäismäärä. `0` kytkee WebSocketin pois. |
| `websocket ping_interval_s` | `30` | Yhteyden tarkistusväli sekunteina. |
| `websocket max_queue` | `1000` | Lähettämättömien tapahtumien enimmäismäärä asiakasta kohden. |

## `safety`: tilannekuva

| Asetus | Oletus | Merkitys |
|---|---|---|
| `max_time_min` | `240` | Juoksuaika minuutteina, jonka jälkeen kilpailija on myöhässä. |
| `leader_factor` | `2.0` | Myöhässä, kun juoksuaika ylittää sarjan kärkiajan tällä kerrottuna. |
| `start_grace_min` | `10` | Minuutit lähtöajasta, joiden jälkeen kilpailija ilman havaintoa on epäselvä. |
| `stale_s` | `60` | Sekunnit, joiden jälkeen tilannekuva merkitään vanhentuneeksi. |

Myöhässä- ja epäselvä-säännöt: [Sovellukset](sovellukset.md#tilannekuva).

## `estimate`: arviot

| Asetus | Oletus | Merkitys |
|---|---|---|
| `min_samples` | `3` | Arvioitu saapumisaika lasketaan sarjan mediaaniajasta, kun välin on kulkenut vähintään näin moni; muuten mediaanivauhdista ja etäisyydestä. |

## `entry`: tietojen syöttö

| Asetus | Oletus | Merkitys |
|---|---|---|
| `enabled` | `no` | Tietojen syöttö käyttöön. |
| `source` | `replica` | `replica` (rajapintakone) tai `primary` (pääkone). |
| `operations` | `dns,start_time,badge,penalties,runner` | Sallitut toiminnot. |
| `max_stale_s` | `5` | Pääkoneen vastauksen odotusaika, kun sanomia on jonossa. |
| `allow_force` | `no` | Tilatarkistuksen ohitus avaimille, joilla on `entry_force`. |
| `audit_file` | `restapi-audit.log` | Audit-loki. |
| `audit_max_bytes` | `10485760` | Audit-lokin enimmäiskoko; sen jälkeen aloitetaan uusi ja edellinen jää varatiedostoksi. |

Tarkemmin: [Tietojen syöttö](tietojen-syotto.md).

## `rate_limit`: pyyntöraja

| Asetus | Oletus | Merkitys |
|---|---|---|
| `requests_per_min_per_key` | `600` | Pyyntöjä minuutissa avainta kohden (ilman avainta osoitetta kohden). Ylitys: 429. |

## `cache`: välimuisti

| Asetus | Oletus | Merkitys |
|---|---|---|
| `max_bytes` | `16777216` | Vastausten välimuistin enimmäiskoko. |
| `rebuild_min_interval_ms` | `250` | Sarjan tilanteen uudelleenlaskennan vähimmäisväli. |
| `stale_max_ms` | `1000` | Kuinka vanhan tilanteen saa antaa, kun samaa sarjaa lasketaan jo uudelleen. |
| `snapshot_interval_ms` | `1000` | Koko kilpailun taulukon (tilannekuva, rastiohitukset, haku) päivityksen vähimmäisväli. |

Oletusarvoja ei yleensä tarvitse muuttaa.

## `documents`: tulosluettelot

| Asetus | Oletus | Merkitys |
|---|---|---|
| `html_format_file`, `pdf_format_file` | ohjelman asetukset | Muotoiluasetukset tulosluetteloille. Oletuksena ohjelman omat. |
| `pdf_printer` | `Microsoft Print to PDF` | PDF-tulostin. |
| `temp_dir` | `restapi_tmp` | Väliaikaistiedostojen kansio. |
| `queue_max` | `10` | Odottavien tulosluettelopyyntöjen enimmäismäärä. |
| `timeout_s` | `30` | Tulosluettelon muodostuksen enimmäisaika. |
| `min_interval_html_s`, `min_interval_pdf_s` | `10`, `30` | Saman luettelon uudelleenmuodostuksen vähimmäisväli. |
| `iof_min_interval_s` | `30` | Sama IOF XML -tulosluettelolle. |
| `stale_max_s` | `120` | Kuinka vanhan luettelon saa antaa, kun uutta muodostetaan. |
| `format_check_interval_s` | `30` | Kuinka usein muotoiluasetusten muutos tarkistetaan. |
| `prewarm_minutes`, `prewarm_max` | `10`, `50` | Äskettäin pyydetyt luettelot muodostetaan valmiiksi taustalla, kun tulokset muuttuvat. |
| `cache_max_bytes` | `33554432` | Luetteloiden välimuistin enimmäiskoko. |
| `disk_cache` | `no` | PDF- ja IOF XML -luettelot säilytetään levyllä (`temp_dir`) välimuistin sijaan. Levy tyhjennetään käynnistyksessä. |

## `log`: pyyntöloki

| Asetus | Oletus | Merkitys |
|---|---|---|
| `file` | `restapi.log` | Lokitiedosto. Tyhjä arvo kytkee lokin pois. Polussa vain ASCII-merkkejä. |
| `max_bytes` | `10485760` | Enimmäiskoko; edellinen jää varatiedostoksi `restapi.log.1`. |
| `max_target` | `200` | Lokiin kirjattavan pyyntöosoitteen enimmäispituus. |
| `max_reject_lines_per_min` | `120` | Hylättyjen pyyntöjen rivit minuutissa; loput lasketaan yhdelle riville. |
