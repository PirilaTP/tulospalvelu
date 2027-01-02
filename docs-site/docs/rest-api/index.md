# REST-rajapinta

HkKisaWin ja ViestiWin voivat antaa kilpailun tiedot muille ohjelmille ja selaimille
HTTP-rajapinnan kautta. Rajapinnan avulla toimivat esimerkiksi kuuluttajan sovellus,
turvallisuuden tilannekuva, palkintojenjaon seuranta ja tulosluettelot verkossa. Rajatusti sen
kautta voi myös syöttää tietoja, esimerkiksi lähtöpaikalta tai ampumapaikalta.

!!! warning "Kokeellinen ominaisuus"
    Rajapinta on uusi ja kokeellinen. Se on oletuksena pois päältä, eikä se vaikuta ohjelman
    toimintaan, ellei sitä käynnistetä. Kokeile sitä ennen kilpailua omalla aineistolla
    (ks. [Käyttöönotto](kayttoonotto.md)).

Rajapinta on vain Windows-ohjelmissa HkKisaWin ja ViestiWin. Konsoliohjelmissa (HkMaali,
ViestiMaali, ViestiLuenta) sitä ei ole.

## Miten rajapinta sijoittuu kilpailuun

Rajapinta ajetaan tavallisesti omalla koneellaan, **rajapintakoneella**. Se on kilpailun verkossa
tavallinen työasema: se saa tulokset pääkoneelta ohjelman omalla tiedonsiirrolla, kuten
muutkin työasemat. Käyttäjät eivät ole yhteydessä ohjelmaan suoraan, vaan edustapalvelimen
(Caddy) kautta, joka on samalla koneella.

```mermaid
flowchart LR
    P[Pääkone] -- ohjelman tiedonsiirto --- R[Rajapintakone<br/>HkKisaWin / ViestiWin]
    T[Muut työasemat] -- ohjelman tiedonsiirto --- P
    R -- 127.0.0.1:8080 --- C[Caddy<br/>samalla koneella]
    C -- käyttäjäverkko --- K[Kuuluttajat, tilannekuva,<br/>yleisö, sovellukset]
```

Ajanottoverkko ja käyttäjäverkko pidetään erillään: käyttäjäverkosta näkyy vain Caddy. Ohjelman
tiedonsiirto ei ole tehty kestämään vihamielistä verkkoa (ks. [Käyttöönotto](kayttoonotto.md#verkot)).

Pienessä kilpailussa rajapinnan voi ajaa myös ilman Caddyä samalla koneella toimivalle
ohjelmalle, ja tietojen syötön voi sallia suoraan pääkoneella.

## Mitä rajapinnasta saa

| Tiedot | Kenelle | Lisätietoja |
|---|---|---|
| Kilpailu, sarjat, väliaikapisteet, rastit | kaikille | |
| Sarjan tilanne maalissa tai väliaikapisteellä, kilpailijan ja joukkueen tiedot | kaikille (piilotetun sarjan tulokset vain turvallisuusroolille) | [Sovellukset](sovellukset.md#kuuluttaja) |
| Rastiohitukset ja haku nimellä tai tunnisteella | kuuluttaja | [Sovellukset](sovellukset.md#kuuluttaja) |
| Rastia lähestyvät arvioituine saapumisaikoineen, rastin paras aika ja kärki | kuuluttaja | |
| Kahden kilpailijan väliaikavertailu | kaikille | |
| Tapahtumat reaaliajassa (WebSocket) | rooleittain | |
| Tilannekuva: maastossa olevat, myöhässä olevat, viimeksi nähdyt, viestin vaihtoalue | turvallisuus | [Sovellukset](sovellukset.md#tilannekuva) |
| Tulosluettelot HTML-, JSON-, PDF- ja IOF XML -muodossa | kaikille | [Sovellukset](sovellukset.md#tulosluettelot) |
| Tietojen syöttö | syöttö | [Tietojen syöttö](tietojen-syotto.md) |

## Roolit ja avaimet

Jokainen pyyntö saa roolit API-avaimesta. Ilman avainta tuleva pyyntö saa oletuksena vain roolin
`public`. Avaimet ja niiden roolit määritellään asetustiedostossa `restapi.xml`.

| Rooli | Tarkoitettu | Näkee tai saa tehdä |
|---|---|---|
| `public` | yleisö, yleensä ilman avainta | kilpailun ja sarjojen tiedot, julkiset väliaikapisteet (taso 9–10), tulokset sarjoista, joiden tuloksia ei ole piilotettu |
| `commentator` | kuuluttajat | lisäksi väliaikapisteet asetuksen tasosta alkaen (oletus 1), rastiohitukset, haku |
| `safety` | turvallisuushenkilöstö | lisäksi piilotetut väliaikapisteet ja tulokset, korttinumerot ja tilannekuva |
| `operations` | tulospalvelun henkilöstö | yhteyksien tila, rajapinnan tilastot, audit-loki |
| `entry` | syöttöpisteet | tietojen syöttö, kun se on sallittu |

`safety` sisältää roolin `commentator`, ja `commentator` roolin `public`. Väliaikapisteen taso on
sama julkisuustaso, joka asetetaan väliaikapisteiden määrittelyssä (HkKisaWin-referenssin luku
2.5: piilota = 0, tasot 1–3, julkinen = 10).

Syntymäaikaa, osoitetta, maksutietoja eikä ilmoittautujan yhteystietoja anneta koskaan.
Syntymävuoden voi sallia kuuluttajalle asetuksella.

## Tämän luvun sivut

- [Käyttöönotto](kayttoonotto.md): asetustiedosto, käynnistys, avaimet, Caddy, verkot ja
  tarkistukset ennen kilpailua.
- [Sovellukset](sovellukset.md): portaali, kuuluttajan sovellus, tilannekuva,
  palkintojenjako, ammunnan sakot, ei lähteneet, kortin vaihto, tulosluettelot ja tulossivut.
- [Tietojen syöttö](tietojen-syotto.md): mitä voi syöttää, syöttöpisteiden avaimet,
  rajapintakone ja pääkone sekä rajoitukset.
- [Jakaminen internetiin](etakaytto.md): Ei lähteneet -sovellus lähtöpaikalle Cloudflare
  Tunnelin tai ngrokin kautta.
- [Asetukset](asetukset.md): kaikki `restapi.xml`:n asetukset oletusarvoineen.

Ohjelmoijille: rajapinnan kuvaus on käynnissä olevassa ohjelmassa osoitteissa `/api/docs` (luettelo
operaatioista), `/api/v1/openapi.json` ja `/api/v1/asyncapi.json`, ja Caddyn kautta
kehittäjäsivulla `/developer/`.
