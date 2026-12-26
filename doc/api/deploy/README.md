# REST-rajapinnan käyttöönotto

Ohje koskee HkKisaWinin ja ViestiWinin REST-rajapintaa (vaatimukset V-DOK-2, V-PRX-8 ja V-SEC-6
tiedostossa `doc/rest-api-vaatimukset.md`). Rajapinta on vain GUI-ohjelmissa; konsoliohjelmissa
(HkMaali, ViestiMaali, ViestiLuenta) sitä ei ole.

Rajapinnan voi ottaa käyttöön kahdella tavalla:

| Profiili | Milloin | Käyttäjät näkevät |
|---|---|---|
| **A. Pelkkä ohjelma** | Yksi tai muutama luotettu ohjelma samalla koneella tai suljetussa verkossa, esimerkiksi oma näyttö tai integraatio. | Ohjelman portin (oletus `127.0.0.1:8080`). |
| **B. Edustapalvelin (Caddy)** | Käyttäjiä on muussa verkossa: kuuluttajat, turvallisuushenkilöstö, yleisö, selainsovellukset. | Vain Caddyn (portti 80 tai 443). |

Käyttäjien pääsy rajapintaan kulkee aina profiilin B kautta (V-SEC-6). Profiili A sopii, kun
rajapintaa käyttää vain sama kone tai ajanottoverkon luotettu ohjelma.

## 1. Rajapintakone

- Aja rajapinta omalla koneellaan, ei pääajanottokoneella eikä ajanoton työasemalla. Kone on
  tavallinen verkon työasema, joka saa tulokset ohjelman omalla tiedonsiirrolla. Ohjelma ei estä
  rajapinnan käynnistämistä muuallakaan; erotus perustuu tähän ohjeeseen ja verkon rakenteeseen.
- Kone on kahdessa verkossa: ajanottoverkossa (ohjelman tiedonsiirto) ja käyttäjäverkossa (vain
  Caddy). Käyttäjäverkosta ei saa olla pääsyä ajanottoverkkoon (luku 5).
- PDF-tulosluettelot tarvitsevat Windowsin tulostimen "Microsoft Print to PDF" (tai asetuksen
  `documents.pdf_printer` tulostimen). Ilman sitä PDF-pyynnöt saavat vastauksen 503
  `pdf_unavailable`, ja muut tulosluettelot toimivat.

### 1.1 Miksi rajapinta ei kuulu ajanottokoneelle

Rajapinta toimii ohjelman sisällä samassa prosessissa kuin ajanotto. Riskiarvio on tiedostossa
`doc/rest-api-risk-assessment.md` (englanniksi). Ajanottokoneella ajettuna:

- rajapinnan kaatuminen kaataa myös ajanoton (emit-luenta, tiedonsiirto ja tallennus pysähtyvät);
- rajapinnan säie voi joutua ohjelman virheikkunaan lukkojen ollessa varattuina (avoimet
  havainnot H-009, H-021, H-153), jolloin koko ohjelma jäätyy;
- tulosluetteloiden teko pitää ohjelman lukkoa enimmillään noin 50–60 ms ja kuormittaa
  suoritinta ja muistia (32-bittinen ohjelma);
- HTTP-pyyntöjen käsittely on ajanottokoneella, vaikka edessä olisi Caddy.

Rajapintakoneella (`source="replica"`, luku 8.2) nämä koskevat vain rajapintakonetta. Ajanottokone
saa rajapinnan muutokset ohjelman tavallisina tiedonsiirtosanomina kuten minkä tahansa työaseman
muutokset. Ohjelma ei estä rajapinnan käynnistämistä ajanottokoneella, joten erotus on tämän ohjeen
varassa. Asetus `source="primary"` sopii vain pieneen kilpailuun, jossa on yksi kone.

Rajapinta muutti myös ohjelman tulostuskoodia, joka on käytössä silloinkin, kun rajapinta on pois
päältä. Tarkista uutta versiota käyttöön ottaessa tavallinen tulostus ja automaattinen
tiedostotulostus ennen kilpailua.

## 2. Ohjelman asetukset (molemmat profiilit)

1. Kopioi esimerkki `restapi.xml` (tämä hakemisto) kilpailuhakemistoon ja muokkaa sitä. Asetukset
   ja oletusarvot on selitetty tiedoston kommenteissa. Tärkeimmät:
   - `<server port="8080" bind_address="127.0.0.1">`: ohjelma kuuntelee vain omaa konetta.
     Profiilissa B Caddy on samalla koneella, joten tätä ei muuteta.
   - `trusted_proxies="127.0.0.1"`: vain Caddylta luotetaan `Forwarded`-otsakkeeseen
     (asiakkaan osoite lokiin ja rajoituksiin). Profiilissa A jätä se tyhjäksi.
   - `<auth>`: avaimet (vain SHA-256-tiiviste; ohje tiedoston kommentissa) ja roolit. Ilman avainta
     pyyntö saa roolit `anonymous_roles` (oletus `public`).
   - `public_base_url` jäsennetään, mutta tämä versio ei vielä käytä sitä (V-SPEC-3).
2. Käynnistä ohjelma parametrilla `RESTAPI=1` (tiedosto `restapi.xml`) tai
   `RESTAPI=<tiedosto>`, komentorivillä tai `laskenta.cfg`:ssä.
3. Tarkista loki `restapi.log` kilpailuhakemistossa. Käynnistyksessä sinne kirjoitetaan rivit
   `start ...`, jokainen asetus (`config ...`) ja varoitukset:
   - `warning open_api ...`: rajapinta on avattu laajemmin kuin oletus (osoite tai anonyymit roolit);
   - `warning documents pdf_unavailable ...`: PDF-tulostinta ei löytynyt;
   - `start_failed ...`: asetustiedostoa ei voitu lukea tai siinä on virhe, eikä rajapinta käynnisty.
4. Tarkista selaimella tai PowerShellillä rajapintakoneella:
   - `http://127.0.0.1:8080/api/health` antaa `{"status":"ok"}`;
   - `http://127.0.0.1:8080/api/docs` näyttää operaatiot ja WebSocket-viestit.

## 3. Profiili A: pelkkä ohjelma

Luvun 2 asetukset riittävät. Ohjelma kuuntelee vain osoitetta `127.0.0.1`, joten rajapintaa voi
käyttää vain samalta koneelta. Jos sitä käytetään toiselta ajanottoverkon koneelta, aseta
`bind_address` koneen ajanottoverkon osoitteeksi ja rajaa palomuurilla portti 8080 vain sille
koneelle. Ohjelma kirjoittaa silloin varoituksen `warning open_api`, ja liikenne on salaamatonta
HTTP:tä. Selainsovellukset, portaali ja tulossivut ovat vain profiilissa B.

## 4. Profiili B: Caddy

Testattu Caddyn versio: **2.11.9** (Windows, amd64).

### 4.1 Asennus

1. Lataa Caddy 2 Windowsille sen omasta jakelusta <https://caddyserver.com/download>. Caddy ei
   kuulu ohjelman julkaisupakettiin.
2. Pura edustapalvelinpaketti `tulospalvelu-proxy-<versio>.zip` (julkaisun liite) esimerkiksi
   hakemistoon `C:\tulospalvelu-proxy\`. Paketin sisältö on kuvattu sen `README.md`:ssä.
3. Vaihda `Caddyfile`:ssä `USER_NETWORK_ADDRESS` rajapintakoneen käyttäjäverkon osoitteeksi
   (kaksi kohtaa). Caddy kuuntelee vain sitä osoitetta, ei ajanottoverkkoa.
4. Tulossivut (luku 4.3): aseta ympäristömuuttuja `TULOSPALVELU_RESULTS_DIR`.
5. Käynnistä ohjelma (luku 2) ja sitten Caddy paketin hakemistossa:

   ```
   cd C:\tulospalvelu-proxy
   caddy run --config Caddyfile
   ```

6. Avaa käyttäjäverkon koneelta `http://<osoite>/`. Se avaa portaalin, jossa on asennetut
   sovellukset (`/app/`), kehittäjäsivu `/developer/` ja rajapinta `/api/`.

Caddy tarkistaa ohjelman 10 sekunnin välein (`/api/health`). Jos ohjelma käynnistyy Caddyn jälkeen
tai käynnistetään uudelleen, `/api/...` vastaa 503, kunnes seuraava tarkistus onnistuu.

### 4.2 Caddy Windows-palveluna

Kun Caddy ajetaan palveluna, sen työhakemisto ei ole paketin hakemisto. Siksi:

- `Caddyfile`:n polku annetaan kokonaisena;
- `Caddyfile`:n lokitiedosto (`output file caddy-access.log`) vaihdetaan kokonaiseksi poluksi,
  esimerkiksi `output file C:\tulospalvelu-proxy\caddy-access.log`;
- ympäristömuuttujat annetaan palvelulle.

Komentokehotteessa järjestelmänvalvojana:

```
sc.exe create caddy start= auto binPath= "C:\caddy\caddy.exe run --config C:\tulospalvelu-proxy\Caddyfile"
reg add HKLM\SYSTEM\CurrentControlSet\Services\caddy /v Environment /t REG_MULTI_SZ /d "TULOSPALVELU_PROXY_ROOT=C:\tulospalvelu-proxy\0TULOSPALVELU_RESULTS_DIR=C:\tulokset" /f
sc.exe start caddy
```

Palvelun poisto: `sc.exe stop caddy` ja `sc.exe delete caddy`. Palveluasennusta ei ole kokeiltu
tämän ohjeen kirjoittamisen yhteydessä; tarkista se ennen kilpailua (luku 7).

### 4.3 Tulossivut `/results/` (automaattinen tiedostotulostus)

Caddy jakaa ohjelman automaattisen tiedostotulostuksen (`autofile`) tiedostot polulta
`/results/` (V-PRX-6 b).

1. Tee tulossivuille oma hakemisto, esimerkiksi `C:\tulokset`. **Älä käytä kilpailuhakemistoa**:
   siellä ovat `KILP.DAT` ja muut kilpailun tiedostot.
2. Aseta ohjelman automaattinen tiedostotulostus kirjoittamaan siihen hakemistoon: GUI:n
   automaattitiedostokaavake tai asetus `HTML=nimi/väli` (yksi tiedosto) tai `HTML=nimi/väli/S`
   (sarjakohtaiset tiedostot), ks. ohjelman käyttöohje. Yhden tiedoston tilassa anna nimeksi
   `C:\tulokset\index.html`, jolloin sivu näkyy osoitteessa `/results/`.
3. Aseta ympäristömuuttuja `TULOSPALVELU_RESULTS_DIR=C:\tulokset` ennen Caddyn käynnistystä
   (palveluna luku 4.2). Ilman sitä Caddy käyttää työhakemistonsa alihakemistoa `results`.

Caddy jakaa vain HTML-, XML-, CSS- ja kuvatiedostot, ja selain tarkistaa ne joka latauksella
(`Cache-Control: no-cache`). Hakemistolistausta ei ole: `/results/` näyttää tiedoston
`index.html`, ja sarjakohtaisiin tiedostoihin pääsee niiden nimillä tai omalta
`index.html`-sivulta linkitettyinä.

Tiedossa olevat rajoitukset (rekisteri `doc/arkkitehtuuri/rekisteri/havainnot.md`):

- Ohjelma kirjoittaa tiedoston suoraan sen paikalle (H-147, avoin). Jos sivu haetaan kesken
  kirjoituksen, se voi olla vajaa; seuraava lataus näyttää kokonaisen sivun.
- Viestin automaattinen XML-tiedosto sisältää vain loppuosan (H-158, avoin). Käytä viestissä
  HTML-tiedostoja tai rajapinnan IOF XML -tulosluetteloa `/api/v1/results/iof.xml`.
- H-149 (viesti) ja H-151 (HK) on korjattu tässä versiossa (`doc/rest-api-toteutus.md` 12.12.3):
  aiemmin automaattinen HTML-tulostus saattoi kaataa ohjelman.

### 4.4 Sovellukset

Sovellukset ovat hakemistoja `app/<nimi>/`. Uusi sovellus asennetaan kopioimalla hakemisto sinne,
ja portaali näyttää sen heti (`/developer/#apps`). Turvallisuusroolin tilannekuvan
(`app/dashboard/`) voi lisäksi rajata kilpailukeskuksen verkkoon `Caddyfile`:n kommentoidulla
rajauksella. Varsinainen suoja on rajapinnan `safety`-rooli.

Palkintojenjaon sovellus (`app/awards/`) ei tarvitse avainta. Se näyttää sarjoittain linkin
tulosluetteloon ja sen, ovatko kolme ja kymmenen parasta selvillä. Päättely käyttää radalla
olevien juoksuaikaa, joten kilpailun päivämäärän pitää olla ohjelmassa oikein. Jos lähtöajat
eivät ole tältä päivältä, sovellus toteaa sijat vasta, kun kaikki ovat maalissa.

Ampumapaikan sovellus (`app/penalties/`, *Ammunnan sakot*) kirjaa ohilaukaukset ammunnoittain
kilpailunumeron perusteella. Se tarvitsee tietojen syötön (`<entry enabled="yes" .../>`, luku 8) ja
avaimen, jolla on rooli `entry` ja toiminto `penalties`, esimerkiksi
`<key client_id="ampumapaikka" roles="entry" entry_ops="penalties" .../>`. Anna jokaiselle
ampumapaikan koneelle oma avain, niin audit-loki kertoo, mistä kirjaus tuli.

Sakkokierrossovellus (`app/penalty-laps/`, *Sakkokierrokset*) kirjaa kierretyt sakkokierrokset
kilpailunumerolla, yksi kierros kerrallaan tai useampi yhdellä kirjauksella, ja listaa ammunnan
sakot ja kierrokset kilpailijoittain. Se tarvitsee toiminnon `penalty_laps`, esimerkiksi
`<key client_id="kierros" roles="entry" entry_ops="penalty_laps" .../>`; luettelon näkee myös
ampumapaikan avaimella. Jos `<entry>`-rivillä on oma `operations`-luettelo, lisää siihen
`penalty_laps`. HkKisaWinissä kierrokset tallentuvat vain rajapintakoneen sakkokierroslokiin
(`SakkoKierr.txt`, vaiheessa N > 1 `SakkoKierrN.txt`) eivätkä siirry muille koneille; ViestiWinissä ne ovat osuuden tiedoissa ja
siirtyvät tiedonsiirrolla. Käyttöohje: `docs-site/docs/rest-api/sovellukset.md`.

Lähtöpaikan sovellus (`app/dns/`, *Ei lähteneet*) merkitsee kilpailijat ei lähteneiksi
kilpailunumerolla, yksitellen tai listana, ja palauttaa vahingossa tehdyn merkinnän (toiminto
`dns`). Korttien vaihtosovellus (`app/badge/`, *Kortin vaihto*) vaihtaa kilpailijan kortin ja
kertoo, kenellä jo käytössä oleva kortti on (toiminto `badge`). Molemmat tarvitsevat syöttöavaimen
omalla toiminnollaan, esimerkiksi `entry_ops="dns"` tai `entry_ops="badge"`. Ei lähteneet
-sovelluksen voi jakaa internetiin Cloudflare Tunnelilla tai ngrokilla omasta Caddy-kuuntelijasta,
joka päästää läpi vain sovelluksen ja sen rajapintapolut. Ohje: käyttöohjeen sivu
*Jakaminen internetiin* (`docs-site/docs/rest-api/etakaytto.md`).

## 5. Verkot ja palomuuri (V-SEC-6)

Ohjelman oma tiedonsiirto (asetukset `YHTEYSn` `laskenta.cfg`:ssä, UDP ja TCP) ei kestä
vihamielistä verkkoa: auditoinnissa on avoimia muistiturvallisuusvirheitä, jotka ovat
saavutettavissa näistä porteista (H-033, H-061, H-071, H-072). Siksi:

- Käyttäjäverkosta saa näkyä vain Caddy (portti 80, TLS:n kanssa 443).
- Ohjelman REST-portti (8080) on vain `127.0.0.1`:ssä.
- Ohjelman tiedonsiirtoportit eivät saa näkyä käyttäjäverkkoon.

Esimerkki Windowsin palomuurin säännöstä (PowerShell järjestelmänvalvojana; muuta polku ja
osoitealue):

```powershell
New-NetFirewallRule -DisplayName "tulospalvelu Caddy" -Direction Inbound -Action Allow `
  -Program "C:\caddy\caddy.exe" -Protocol TCP -LocalPort 80 -LocalAddress <käyttäjäverkon osoite>
```

Määritä käyttäjäverkon liittymä Windowsissa julkiseksi (Public) verkoksi ja salli siinä vain yllä
oleva sääntö.

**Tarkistus ennen kilpailua** käyttäjäverkon koneelta (PowerShell):

```powershell
Test-NetConnection <rajapintakoneen osoite> -Port 80     # TcpTestSucceeded: True
Test-NetConnection <rajapintakoneen osoite> -Port 8080   # False
Test-NetConnection <rajapintakoneen osoite> -Port <ohjelman TCP-tiedonsiirtoportti>   # False
```

UDP-portteja `Test-NetConnection` ei testaa; tarkista palomuurin säännöistä, ettei
tiedonsiirron UDP-portteja ole sallittu käyttäjäverkon liittymässä.

## 6. Vianetsintä

| Oire | Syy ja korjaus |
|---|---|
| `/api/health` ei vastaa rajapintakoneella | Ohjelma ei ole käynnissä, `RESTAPI`-parametri puuttuu tai `restapi.log`:ssa on `start_failed`. Portti voi olla varattu: loki kertoo. |
| Caddyn kautta `/api/...` antaa 502 tai 503 | Ohjelma ei vastaa osoitteessa `127.0.0.1:8080`, tai Caddy ei ole vielä tehnyt onnistunutta tarkistusta (enintään 10 s). |
| 401 `key_required`, `invalid_key` tai `expired_key` | Operaatio vaatii avaimen, tai avain on väärä tai vanhentunut. Selainsovellus kysyy avaimen; `/api/docs` kertoo kunkin operaation roolit. |
| 403 `forbidden` | Avaimella ei ole operaation roolia. |
| 429 | Avaimen pyyntöraja (`rate_limit`) ylittyi; ks. `Retry-After`. |
| Tulosluettelo 503 `busy` tai `timeout` | Tulosluettelon muodostus kesti tai jono on täynnä; sovellukset yrittävät uudelleen. Raja `documents.timeout_s`. |
| PDF 503 `pdf_unavailable` | Tulostinta `documents.pdf_printer` ei löytynyt ohjelman käynnistyessä (loki). |
| Syöttö 403 `entry_disabled` | `entry enabled="no"` (oletus) `restapi.xml`:ssä (luku 8). |
| Syöttö 403 `operation_not_allowed` | Toiminto puuttuu asetuksesta `entry operations` tai avaimen `entry_ops`-luettelosta. |
| Syöttö 503 `stale_replica` | Rajapintakoneella ei ole toimivaa yhteyttä pääkoneeseen: yhteys puuttuu, pääkonetta ei ole vielä kuultu, tai lähteviä sanomia odottaa eikä pääkone ole vastannut `entry.max_stale_s` sekunnissa. Viesti kertoo yhteyden numeron. Tarkista pääkone ja `GET /api/v1/status/connections`. |
| Syöttö 503 `stage_mismatch` | Pääkone on eri vaiheessa tai sillä on eri määrä tietueita kuin rajapintakoneella, tai ohjelma hylkäsi pääkoneen avaussanoman. Kopioi kilpailun tiedot pääkoneelta uudelleen. |
| `/results/` 404 | `TULOSPALVELU_RESULTS_DIR` puuttuu tai osoittaa väärään hakemistoon, tai hakemistossa ei ole `index.html`:ää. |
| Asiakkaan osoite lokissa on `127.0.0.1` | `trusted_proxies` ei sisällä Caddyn osoitetta. |

Lokit: ohjelman `restapi.log` (kilpailuhakemisto) ja Caddyn `caddy-access.log`. Avaimet eivät
päädy kumpaankaan lokiin.

## 7. Ennen kilpailua

- [ ] Rajapintakone on oma koneensa ja saa tulokset ohjelman tiedonsiirrolla. Rajapinta ei ole
      käytössä ajanottokoneella eikä ajanoton työasemilla (luku 1.1).
- [ ] Uusi ohjelmaversio: tavallinen tulostus ja automaattinen tiedostotulostus toimivat (luku 1.1).
- [ ] `restapi.xml`: omat avaimet (ei esimerkkiavaimia), `bind_address="127.0.0.1"`.
- [ ] `restapi.log`: ei `start_failed`- eikä odottamattomia `warning`-rivejä.
- [ ] Caddy käynnistyy (myös palveluna koneen uudelleenkäynnistyksen jälkeen, jos sitä käytetään).
- [ ] Palomuuritarkistus (luku 5) käyttäjäverkon koneelta.
- [ ] Portaali, sovellukset ja `/results/` toimivat käyttäjäverkon koneelta.
- [ ] Jos syöttö on käytössä (luku 8): jokaisella syöttöpisteellä oma avain ja vain sen toiminnot,
      `GET /api/v1/ping` antaa `connected: true`, ja koesyöttö näkyy pääkoneella.
- [ ] Kehittäjille: sopimustesti (`TPsource/V52/Tests/contract/`) ajaa jokaisen operaation
      ohjelmaa vastaan suoraan ja Caddyn kautta.

## 8. Tietojen syöttö (vaihe 5)

Rajapinnan kautta voi merkitä ei-lähteneet ja palauttaa avoimiksi, muuttaa lähtöajan (HK), vaihtaa
kortin, kirjata ammunnan sakot sekä muuttaa viestin osuuden juoksijan nimen, seuran ja lisenssin.
Muutos tehdään ohjelman omalla tallennuspolulla, kuten se olisi syötetty ohjelmaan, ja lähetetään
muille koneille ohjelman tiedonsiirrolla. Syöttö on oletuksena pois päältä.

### 8.1 Asetukset

`restapi.xml`:n rivi `<entry ...>` (esimerkki tämän hakemiston tiedostossa):

| Asetus | Oletus | Merkitys |
|---|---|---|
| `enabled` | `no` | `yes` ottaa syötön käyttöön. Muuten syöttöreitit vastaavat 403 `entry_disabled`. |
| `source` | `replica` | `replica`: rajapintakone on pääkoneen kopio (suositus, luku 1). `primary`: rajapinta on itse pääkoneella, esimerkiksi pienessä kilpailussa, jossa on vain yksi kone. Silloin rajapinnan viat koskevat suoraan ajanottoa (luku 1.1). |
| `operations` | kaikki | Sallitut toiminnot: `dns`, `start_time`, `badge`, `penalties`, `runner`, `penalty_laps`. |
| `max_stale_s` | `5` | Kuinka kauan pääkoneen vastausta odotetaan, kun lähteviä sanomia on jonossa (luku 8.2). |
| `allow_force` | `no` | Saako jokin avain ohittaa tilatarkistuksen (`?force=true`). |
| `audit_file`, `audit_max_bytes` | `restapi-audit.log`, 10 Mt | Audit-loki: jokainen syöttöpyyntö JSON-rivinä, yksi varatiedosto. |

Avaimet: syöttöavaimella on rooli `entry`. Avaimen voi rajata toimintoihin määreellä
`entry_ops`, esimerkiksi ampumapaikan avain:

```xml
<key client_id="ampumapaikka" description="Ampumapaikka" sha256="..." roles="entry" entry_ops="penalties"/>
```

`entry_force="yes"` antaa avaimelle oikeuden `?force=true`-ohitukseen, jos `allow_force="yes"`.
Anna jokaiselle syöttöpisteelle oma avain: audit-loki kertoo avaimen `client_id`:n, ja avaimen voi
poistaa muita koskematta.

### 8.2 Rajapintakone (`source="replica"`)

Rajapintakoneella on oltava `laskenta.cfg`:ssä tiedonsiirtoyhteys pääkoneeseen (`YHTEYSn`, UDP tai
TCP), joka kuljettaa kaikki sanomat ja jonka kautta kone lähettää omat muutoksensa. Pelkkä XML-TCP,
yleislähetys, loki tai tuonti ei riitä (V-VKA-5). Kilpailun tiedot kopioidaan pääkoneelta ennen
käynnistystä, kuten muillekin työasemille.

Rajapintakone ottaa syötön vastaan, kun:

- yhteys on auki ja pääkone on kuultu ainakin kerran käynnistyksen jälkeen;
- pääkoneen vaihe (HK) ja tietuemäärä ovat samat kuin rajapintakoneella (muuten 503
  `stage_mismatch`);
- jos lähteviä sanomia on jonossa, pääkone on vastannut viimeisen `max_stale_s` sekunnin aikana
  (muuten 503 `stale_replica`).

Ohjelman tiedonsiirrossa ei ole elonmerkkiä, joten hiljaisena hetkenä yhteys katsotaan toimivaksi.
Jos pääkone on pysähtynyt, ensimmäinen syöttö menee vielä jonoon, ja seuraavat hylätään
`max_stale_s` sekunnin kuluttua. Jonossa ollut syöttö lähtee, kun pääkone palaa. Pääkone kysyy
käynnistyessään, säilytetäänkö sen oma lähetysjono (`COMFILE`); vastaa kyllä.

Kaikki rajapintakoneen muutokset kulkevat pääkoneelle tiedonsiirtosanomina, ja pääkone käsittelee
saapuvat sanomat yksi kerrallaan. Suuri erämerkintä (`POST /api/v1/dns`, enintään 500 kilpailijaa)
vie siksi pääkoneella arviolta puolesta minuutista minuuttiin ja kilpailee sinä aikana maali- ja
väliaikasanomien kanssa. Tee suuret erät ennen lähtöjä tai maaliintulojen hiljaisina hetkinä. Jos
rajapinta on pääkoneella (`source="primary"`) ja pääkone käyttää muistijonoa (`COMFILE=EI`), älä
käytä suuria eriä: täyttyvän jonon varoitusikkuna voi tulla lukkojen ollessa varattuina (H-021).
Käytä levyjonoa.

`GET /api/v1/ping` kertoo syöttösovellukselle yhteyden tilan (`connected`), ja
`GET /api/v1/status/connections` (rooli `operations`) näyttää yhteydet ja syyn.

Tiedossa olevat rajoitukset:

- Vastaus ei odota pääkoneen kuittausta: 200 tarkoittaa, että muutos on tallennettu
  rajapintakoneelle ja lähetysjonoon (V-VKA-4 e).
- Tiedonsiirrossa ei ole versiota eikä vertaa ja vaihda -toimintoa. Jos samaa tietuetta muutetaan
  samaan aikaan pääkoneella, viimeksi perille tullut muutos voittaa (H-016, H-022, avoimia).
  `If-Match` suojaa vain rajapintakoneen omaa kopiota.

### 8.3 Käyttöönotto

1. Aseta `<entry enabled="yes" .../>` ja syöttöavaimet, ja käynnistä ohjelma uudelleen.
2. Tarkista `restapi.log`: rivit `config entry.enabled = yes`, `config entry.source = ...` ja
   muut `config entry.*`-rivit kertovat asetukset.
3. Tarkista syöttöavaimella `GET /api/v1/ping`: `{"ok": true, "connected": true}`.
4. Tee koesyöttö (esimerkiksi ei-lähteneeksi merkintä ja sen palautus) ja tarkista, että se näkyy
   pääkoneella ja audit-lokissa (`GET /api/v1/audit`).

Kahden ohjelman testi samalla koneella: `TPsource/V52/Tests/contract/run-replica.ps1`.
