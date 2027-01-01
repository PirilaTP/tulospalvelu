# Käyttöönotto

Sivu kertoo rajapinnan käyttöönoton pääkohdat. Lähdekoodin mukana tulevassa ohjeessa
`doc/api/deploy/README.md` on samat asiat tarkemmin, mm. Caddy Windows-palveluna.

## Kaksi tapaa ottaa käyttöön

| Tapa | Milloin | Käyttäjät näkevät |
|---|---|---|
| **A. Pelkkä ohjelma** | Rajapintaa käyttää vain sama kone tai luotettu ohjelma ajanottoverkossa, esimerkiksi oma näyttö tai integraatio. | Ohjelman portin (oletus `127.0.0.1:8080`). |
| **B. Ohjelma ja Caddy** | Käyttäjiä on muussa verkossa: kuuluttajat, turvallisuushenkilöstö, yleisö, selainsovellukset. | Vain Caddyn (portti 80 tai 443). |

Selainsovellukset, portaali ja tulossivut ovat vain tavassa B.

## 1. Rajapintakone

- Aja rajapinta omalla koneellaan, ei pääajanottokoneella eikä ajanoton työasemalla. Kone saa
  tulokset ohjelman tiedonsiirrolla kuten muutkin työasemat (ks. HkKisaWin-referenssin liite 2,
  Tiedonsiirron käyttöönotto).
- Tavassa B koneessa on kaksi verkkoliitäntää: ajanottoverkko (ohjelman tiedonsiirto) ja
  käyttäjäverkko (vain Caddy).
- PDF-tulosluettelot tarvitsevat Windowsin tulostimen *Microsoft Print to PDF* tai asetuksessa
  nimetyn tulostimen.

!!! warning "Älä aja rajapintaa ajanottokoneella"
    Rajapinta toimii ohjelman sisällä. Ajanottokoneella sen kaatuminen kaataa myös ajanoton, ja
    rajapinnan säie voi jäädyttää koko ohjelman, jos se joutuu ohjelman virheikkunaan lukkojen
    ollessa varattuina. Tulosluetteloiden teko myös kuormittaa ohjelmaa. Rajapintakoneella nämä
    koskevat vain rajapintakonetta, ja ajanottokone saa sen muutokset tavallisina
    tiedonsiirtosanomina. Syötön asetus `source="primary"` (rajapinta pääkoneella) sopii vain
    pieneen kilpailuun, jossa on yksi kone.

    Suuri erämerkintä kulkee pääkoneelle sanoma kerrallaan ja vie arviolta puolesta minuutista
    minuuttiin. Tee suuret erät hiljaisina hetkinä.

    Rajapinnan muutokset koskevat myös ohjelman tulostuskoodia. Kun otat uuden version käyttöön,
    tarkista tavallinen tulostus ja automaattinen tiedostotulostus ennen kilpailua.

    Tarkempi riskiarvio (englanniksi): `doc/rest-api-risk-assessment.md` lähdekoodin mukana.

## 2. Asetustiedosto `restapi.xml`

Asetukset ovat XML-tiedostossa kilpailun kansiossa. Esimerkki on lähdekoodin tiedostossa
`doc/api/deploy/restapi.xml`; kopioi se kilpailun kansioon ja muokkaa. Kaikki asetukset ja niiden
oletusarvot ovat sivulla [Asetukset](asetukset.md). Puuttuva asetus saa oletusarvon.

Pienin toimiva tiedosto, jossa on kuuluttajan avain:

```xml
<?xml version="1.0" encoding="UTF-8"?>
<restapi version="1">
  <server port="8080" bind_address="127.0.0.1" trusted_proxies="127.0.0.1"/>
  <auth mode="on" anonymous_roles="public">
    <key client_id="kuuluttaja" description="Kuuluttaja"
         sha256="(avaimen SHA-256-tiiviste)" roles="commentator"/>
  </auth>
</restapi>
```

Oletukset ovat varovaiset: ohjelma kuuntelee vain omaa konetta (`127.0.0.1`), ja ilman avainta
tuleva pyyntö saa vain roolin `public`. Jos avaat rajapinnan laajemmin, ohjelma kirjoittaa
lokiin varoituksen `warning open_api`.

Virheellinen tai tuntematon asetus hylkää koko tiedoston, eikä rajapinta silloin käynnisty
(lokiin rivi `start_failed`). Käynnissä oleva ohjelma lukee muuttuneen tiedoston uudelleen
muutaman sekunnin kuluessa, joten avaimen voi lisätä tai poistaa ohjelmaa käynnistämättä; osa
asetuksista tulee voimaan vasta uudelleenkäynnistyksessä ([Asetukset](asetukset.md)).

### API-avaimet

Tiedostoon tallennetaan vain avaimen SHA-256-tiiviste, ei itse avainta. Keksi avaimeksi pitkä
satunnainen merkkijono ja laske tiiviste PowerShellillä:

```powershell
$k = "avain"
-join ([Security.Cryptography.SHA256]::Create().ComputeHash(
  [Text.Encoding]::UTF8.GetBytes($k)) | ForEach-Object { $_.ToString("x2") })
```

Avaimen määreet:

| Määre | Merkitys |
|---|---|
| `client_id` | Avaimen nimi lokeissa. Pakollinen ja yksilöllinen. |
| `description` | Vapaa kuvaus. |
| `sha256` | Avaimen tiiviste (64 heksadesimaalimerkkiä). |
| `roles` | Roolit pilkuin erotettuna, esimerkiksi `commentator` tai `safety`. |
| `expires` | Voimassaolon loppu, esimerkiksi `2026-12-31`. |
| `ip` | Osoitteet, joista avain kelpaa. |
| `entry_ops`, `entry_force` | Syöttöavaimen rajaukset (ks. [Tietojen syöttö](tietojen-syotto.md#avaimet)). |

Anna jokaiselle käyttäjäryhmälle oma avain. Avaimen voi silloin poistaa muita koskematta, ja loki
kertoo, kuka pyynnön teki. Avain ei päädy ohjelman eikä Caddyn lokiin.

## 3. Käynnistys

Käynnistä ohjelma parametrilla `RESTAPI=1` (tiedosto `restapi.xml` kilpailun kansiossa) tai
`RESTAPI=<tiedosto>`, komentorivillä tai `laskenta.cfg`:ssä.

Tarkista sitten:

1. Loki `restapi.log` kilpailun kansiossa: siinä on rivi `start ...`, jokainen asetus (`config
   ...`) ja mahdolliset varoitukset.
2. Selaimella rajapintakoneella: `http://127.0.0.1:8080/api/health` antaa `{"status":"ok"}`,
   ja `http://127.0.0.1:8080/api/docs` näyttää operaatiot.

Kun ohjelma on juuri käynnistynyt, tiedot luetaan taustalla. Siihen asti pyynnöt saavat vastauksen
503 `not_ready`; sovellukset yrittävät uudelleen itse.

## 4. Caddy (tapa B)

1. Lataa Caddy 2 Windowsille sen omasta jakelusta (<https://caddyserver.com/download>). Testattu
   versio on 2.11.9. Caddy ei kuulu ohjelman julkaisupakettiin.
2. Pura edustapalvelinpaketti `tulospalvelu-proxy-<versio>.zip` (julkaisun liite) esimerkiksi
   kansioon `C:\tulospalvelu-proxy\`.
3. Vaihda paketin `Caddyfile`-tiedostossa `USER_NETWORK_ADDRESS` rajapintakoneen
   käyttäjäverkon osoitteeksi (kaksi kohtaa).
4. Käynnistä ensin ohjelma, sitten Caddy:

    ```
    cd C:\tulospalvelu-proxy
    caddy run --config Caddyfile
    ```

5. Avaa käyttäjäverkon koneelta `http://<osoite>/`. Se avaa portaalin, josta pääsee
   sovelluksiin (ks. [Sovellukset](sovellukset.md)).

Caddy tarkistaa ohjelman 10 sekunnin välein. Jos ohjelma käynnistetään uudelleen, rajapinta
vastaa Caddyn kautta 503, kunnes seuraava tarkistus onnistuu.

## Verkot

Ohjelman oma tiedonsiirto (`laskenta.cfg`:n `YHTEYSn`) ei kestä vihamielistä verkkoa:
auditoinnissa on löytynyt korjaamattomia virheitä, joihin pääsee käsiksi tiedonsiirron
porteista. Siksi:

- Käyttäjäverkosta saa näkyä vain Caddy (portti 80, salattuna 443).
- Ohjelman rajapintaportti (8080) on vain osoitteessa `127.0.0.1`.
- Tiedonsiirron portit eivät saa näkyä käyttäjäverkkoon.

Määritä käyttäjäverkon liitäntä Windowsissa julkiseksi (Public) verkoksi ja salli siinä vain
Caddy. Tarkista ennen kilpailua käyttäjäverkon koneelta:

```powershell
Test-NetConnection <rajapintakoneen osoite> -Port 80     # TcpTestSucceeded: True
Test-NetConnection <rajapintakoneen osoite> -Port 8080   # False
```

## Ennen kilpailua

- [ ] Rajapintakone saa tulokset ohjelman tiedonsiirrolla.
- [ ] Rajapinta ei ole käytössä ajanottokoneella eikä ajanoton työasemilla.
- [ ] Uusi ohjelmaversio: tavallinen tulostus ja automaattinen tiedostotulostus toimivat.
- [ ] `restapi.xml`: omat avaimet (ei esimerkkiavaimia), `bind_address="127.0.0.1"`.
- [ ] `restapi.log`: ei `start_failed`-rivejä eikä odottamattomia varoituksia.
- [ ] Caddy käynnistyy, ja portaali, sovellukset ja tulossivut toimivat käyttäjäverkon koneelta.
- [ ] Verkkojen tarkistus käyttäjäverkon koneelta.
- [ ] Jos syöttö on käytössä: koesyöttö näkyy pääkoneella (ks. [Tietojen
      syöttö](tietojen-syotto.md#kayttoonotto)).

## Vianetsintä

| Oire | Syy ja korjaus |
|---|---|
| `/api/health` ei vastaa | Ohjelma ei ole käynnissä, `RESTAPI`-parametri puuttuu tai lokissa on `start_failed`. Portti voi olla varattu; loki kertoo. |
| Caddyn kautta 502 tai 503 | Ohjelma ei vastaa osoitteessa `127.0.0.1:8080`, tai Caddy ei ole vielä tehnyt onnistunutta tarkistusta (enintään 10 s). |
| 401 | Avain puuttuu, on väärä tai vanhentunut. Sovellus kysyy avaimen. |
| 403 `forbidden` | Avaimella ei ole operaation roolia. |
| 429 | Avaimen pyyntöraja ylittyi; odota vastauksen `Retry-After`-ajan verran. |
| Tulosluettelo 503 `busy` tai `timeout` | Tulosluettelon muodostus kesti tai jono on täynnä; sovellukset yrittävät uudelleen. |
| PDF 503 `pdf_unavailable` | PDF-tulostinta ei löytynyt ohjelman käynnistyessä. |
| Lokissa asiakkaan osoite on aina `127.0.0.1` | `trusted_proxies` ei sisällä Caddyn osoitetta. |
