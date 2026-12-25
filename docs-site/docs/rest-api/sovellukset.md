# Sovellukset

Edustapalvelinpaketissa (`tulospalvelu-proxy-<versio>.zip`) on valmiit selainsovellukset. Ne
toimivat Caddyn kautta (käyttöönoton tapa B, ks. [Käyttöönotto](kayttoonotto.md)), eikä niitä
tarvitse asentaa käyttäjien koneille: riittää selain.

## Portaali

Osoite `http://<rajapintakoneen osoite>/` avaa portaalin. Siinä on linkki jokaiseen asennettuun
sovellukseen ja kehittäjäsivulle `/developer/`. Tulossivut ovat polulla `/results/` (ks. alla).

## API-avain sovelluksissa

Sovellus kysyy avaimen, kun sen tiedot vaativat roolin, jota ilman avainta ei saa. Avain
tallentuu vain selaimen välilehden muistiin: kun välilehti suljetaan, avain unohtuu. Sovelluksissa
on myös linkki *Unohda avain*. Avaimia ei ole sovellusten tiedostoissa, eikä Caddy lisää niitä
pyyntöihin, joten jokaisen käyttäjän rooli tulee hänen omasta avaimestaan.

Sovellukset näyttävät, milloin tiedot on viimeksi päivitetty, ja yrittävät itse uudelleen, jos
ohjelma ei vastaa. Kuuluttajan sovellus ja tilannekuva korostavat yli minuutin vanhan tiedon.

## Kuuluttaja

Sovellus `/app/cis/`, rooli `commentator`. Toimii henkilö- ja viestikilpailussa.

| Näkymä | Sisältö | Päivitys |
|---|---|---|
| Tilanne | Sarjan tilanne valitulla pisteellä: maali, väliaikapisteet, lähtö sekä hylätyt ja keskeyttäneet. Viestissä myös osuus. Tuore tulos (alle 60 s) ja kärki korostetaan. | 5 s |
| Rasti | Rastin ohitukset uusin ensin, sarjan voi rajata. | reaaliaikaisesti WebSocketin kautta, muuten 3 s |
| Haku | Haku nimen osalla tai tunnisteella. Pelkkä numero haetaan IOF- ja lisenssinumerona. | haettaessa |
| Kilpailija | Rivin napsautus: väliajat, sijat, erot, tulos, matkalla olevan juoksuaika ja arvioitu sija sekä tunnisteet. | 5 s |

Näkymä näkyy osoitteessa, joten sen voi tallentaa kirjanmerkiksi (esimerkiksi tietyn rastin
ohitukset).

Kuuluttaja näkee väliaikapisteet asetuksen `visibility.commentator_min_level` tasosta alkaen.
Jos kuuluttajan sovelluksen halutaan toimivan ilman avainta, roolin `commentator` voi lisätä
asetukseen `auth.anonymous_roles`. Tämä kannattaa vain suljetussa verkossa.

## Tilannekuva

Sovellus `/app/dashboard/`, rooli `safety`. Se näyttää, ketkä ovat vielä maastossa.

| Näkymä | Sisältö |
|---|---|
| Yhteenveto | Luvut: maastossa, myöhässä, epäselvät, maalissa, keskeyttäneet, hylätyt ja ei lähteneet; sarjoittain ja lähtöpaikoittain. |
| Maastossa | Lista: myöhässä ensin, sitten epäselvät, sitten pisimpään matkalla olleet. Suodattimet: sarja, vain myöhässä, vain epäselvät. |
| Viimeksi nähty | Maastossa olevien määrät rasteittain sen mukaan, missä heidät on viimeksi nähty. |
| Vaihtoalue | Viestissä: arvio vaihtoon tulevista juoksijoista. |

Kilpailija on **myöhässä**, kun juoksuaika ylittää ensimmäisen näistä rajoista:

- sarjan aikaraja, jos se on asetettu;
- `safety.max_time_min` (oletus 240 min);
- sarjan kärkiaika kerrottuna arvolla `safety.leader_factor` (oletus 2,0), kun sarjassa on jo
  maalituloksia.

Kilpailija on **epäselvä**, kun

- lähtöajasta on kulunut yli `safety.start_grace_min` (oletus 10 min), mutta hänestä ei ole
  yhtään havaintoa eikä ei lähtenyt -merkintää;
- hänellä on maaliaika tai maalileima, mutta korttia ei ole luettu; tai
- henkilökilpailussa häneltä puuttuu lähtöaika (näkyy syynä *lähtöaika puuttuu*).

Rajat ovat samat lajista riippumatta. Tilannekuva päivittyy 10 sekunnin välein ja heti uuden
tallennuksen jälkeen. Jos tieto on vanhaa, otsikossa lukee *TIEDOT EIVÄT OLE AJAN TASALLA*.

Tilannekuvan listat saa rajapinnasta myös CSV-tiedostoina taulukkolaskentaan (parametri
`format=csv`, esimerkiksi `/api/v1/safety/in-forest?format=csv`).

Polun `/app/dashboard/` voi lisäksi rajata kilpailukeskuksen verkkoon `Caddyfile`:n valmiiksi
kommentoidulla rajauksella. Varsinainen suoja on kuitenkin rooli `safety`.

## Palkintojenjako

Sovellus `/app/awards/`, ei vaadi avainta. Sovellus näyttää sarjoittain:

- linkin sarjan tulosluetteloon;
- montako on maalissa ja montako vielä radalla;
- ovatko kolme parasta ja kymmenen parasta selvillä.

Sijat ovat selvillä, kun sarjassa ei ole enää ketään radalla. Ne ovat selvillä myös silloin, kun
kaikki ovat lähteneet ja jokaisen radalla olevan juoksuaika on jo pidempi kuin kolmannen (tai
kymmenennen) tulos. Juoksuaikasääntöä ei käytetä viestissä, takaa-ajossa eikä silloin, kun
lähtöajat eivät ole tältä päivältä. Siksi kilpailun päivämäärän pitää olla ohjelmassa oikein.

Sarjan voi merkitä jaetuksi. Merkintä tallentuu vain kyseiseen selaimeen.

## Ammunnan sakot

Sovellus `/app/penalties/` ampumapaikalle, rooli `entry`. Avaimella pitää olla toiminto
`penalties`, ja tietojen syötön pitää olla käytössä (ks. [Tietojen syöttö](tietojen-syotto.md)).
Toimii henkilö- ja viestikilpailussa ampumahiihdon sakkotavalla.

1. Kirjoita kilpailunumero ja paina *Hae* (tai Enter). Sovellus näyttää nimen, tilan ja jokaisen
   ammunnan omana rivinään.
2. Napauta ammunnan ohilaukausten määrää. Kirjaus tallentuu heti ohjelmaan, ja ohjelma laskee
   sakkoajan. Painike *–* tyhjentää ammunnan (ei vielä ammuttu).
3. *Seuraava kilpailija* (tai Esc) palaa kilpailunumeroon.

| Ominaisuus | Toiminta |
|---|---|
| Viesti | Sovellus näyttää joukkueen osuudet juoksijoineen ja avaa osuuden, jonka ammunnat ovat kesken. Osuuden voi vaihtaa painikkeesta. |
| Näppäimistö | Numero kirjaa valitun ammunnan ja siirtää seuraavaan; `-`, Delete tai Backspace tyhjentää. |
| Kirjaus | Jokainen napautus tallentaa yhden ammunnan. Kaksi ampumapaikan konetta voi kirjata samaa kilpailijaa: kumpikin muuttaa vain napauttamaansa ammuntaa. |
| Epäonnistunut kirjaus | Rivi merkitään punaisella, arvo jää ennalleen ja syy näytetään (esimerkiksi *Ei yhteyttä pääkoneeseen*). Sovellus ei yritä uudelleen itse: napauta uudelleen. |
| Yhteys | Otsikon alla näkyy, onko rajapintakoneella yhteys pääkoneeseen (tarkistus 15 s välein). Ilman yhteyttä kirjaukset hylätään. |
| Viimeisimmät kirjaukset | Tämän välilehden 15 viimeisintä kirjausta, myös hylätyt. Ohjelman audit-loki kertoo kaikki kirjaukset avaimen nimellä. |

Sovellus ei tarkista kilpailijan tilaa: sakot voi kirjata myös keskeyttäneelle tai ennen
maaliintuloa, kuten ammuntapaikan sanomallakin. Tila näytetään, jotta väärä kilpailunumero
huomataan. Jos sarjassa ei ole ammuntoja, kilpailussa on muu sakkotapa tai viestin osuudella on
useita juoksijoita, sovellus kertoo sen, ja sakot kirjataan ohjelmassa.

## Tulosluettelot

Ohjelma muodostaa tulosluettelot omalla tulostustoiminnollaan ja omilla muotoiluasetuksillaan,
joten ne näyttävät samalta kuin ohjelman tulosteet. Kaikki voivat hakea niitä:

| Osoite | Sisältö |
|---|---|
| `/api/v1/results/classes/<sarja>.html` | sarjan tulokset HTML-sivuna (viestissä joukkueet) |
| `/api/v1/results/classes/<sarja>/legs/<osuus>.html` | viestin osuuden tulokset |
| `/api/v1/results.html` | useiden sarjojen tulokset samalla sivulla |
| `.json`, `.pdf` | samat JSON- ja PDF-muodossa |
| `/api/v1/results/iof.xml` | koko kilpailun tulokset IOF XML 3.0 -muodossa |

Piilotettujen sarjojen tulokset näkyvät vain roolille `safety`. PDF tarvitsee rajapintakoneelle
PDF-tulostimen.

## Tulossivut `/results/`

Caddy voi jakaa ohjelman automaattisen tiedostotulostuksen sivut polulta `/results/`
(HkKisaWin-referenssin luku 9.7, automaattinen tiedostotulostus).

1. Tee sivuille oma kansio, esimerkiksi `C:\tulokset`. **Älä käytä kilpailun kansiota**: siellä
   ovat kilpailun tiedostot.
2. Aseta automaattinen tiedostotulostus kirjoittamaan siihen kansioon. Yhden tiedoston tilassa
   anna nimeksi `C:\tulokset\index.html`, jolloin sivu näkyy osoitteessa `/results/`.
3. Aseta ympäristömuuttuja `TULOSPALVELU_RESULTS_DIR=C:\tulokset` ennen Caddyn käynnistystä.

Caddy jakaa vain HTML-, XML-, CSS- ja kuvatiedostot, eikä kansion sisältöä listata. Ohjelma
kirjoittaa tiedoston suoraan paikalleen, joten kesken kirjoituksen haettu sivu voi olla vajaa;
seuraava lataus näyttää kokonaisen sivun.

## Omat sovellukset

Sovellus on kansio `app/<nimi>/` edustapalvelinpaketissa: HTML-, CSS- ja JavaScript-tiedostot
sekä kuvaus `app.json`. Portaali näyttää uuden kansion heti. Ohjeet ja esimerkkisovellus
`mobile-status` ovat kehittäjäsivulla `/developer/`.
