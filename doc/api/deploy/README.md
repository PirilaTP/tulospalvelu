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
| `/results/` 404 | `TULOSPALVELU_RESULTS_DIR` puuttuu tai osoittaa väärään hakemistoon, tai hakemistossa ei ole `index.html`:ää. |
| Asiakkaan osoite lokissa on `127.0.0.1` | `trusted_proxies` ei sisällä Caddyn osoitetta. |

Lokit: ohjelman `restapi.log` (kilpailuhakemisto) ja Caddyn `caddy-access.log`. Avaimet eivät
päädy kumpaankaan lokiin.

## 7. Ennen kilpailua

- [ ] Rajapintakone on oma koneensa ja saa tulokset ohjelman tiedonsiirrolla.
- [ ] `restapi.xml`: omat avaimet (ei esimerkkiavaimia), `bind_address="127.0.0.1"`.
- [ ] `restapi.log`: ei `start_failed`- eikä odottamattomia `warning`-rivejä.
- [ ] Caddy käynnistyy (myös palveluna koneen uudelleenkäynnistyksen jälkeen, jos sitä käytetään).
- [ ] Palomuuritarkistus (luku 5) käyttäjäverkon koneelta.
- [ ] Portaali, sovellukset ja `/results/` toimivat käyttäjäverkon koneelta.
- [ ] Kehittäjille: sopimustesti (`TPsource/V52/Tests/contract/`) ajaa jokaisen operaation
      ohjelmaa vastaan suoraan ja Caddyn kautta.
