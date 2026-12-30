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

## Stream-grafiikka

Sovellus `/app/stream-overlay/`, rooli `commentator`. Se tekee videolähetykseen grafiikan yhdeltä
online-rastilta: sivu on 1920 × 1080 pikseliä ja taustaltaan läpinäkyvä, joten sen voi lisätä
videomikseriin (esimerkiksi OBS:n selainlähteeksi) kuvan päälle. Toimii henkilö- ja
viestikilpailussa.

- Ennen rastin ensimmäistä ohitusta grafiikassa näkyy rastin nimi ja kilpailuaika (kellonaika tai
  aika lähdöstä).
- Ensimmäisen ohituksen jälkeen siinä näkyvät viisi viimeisintä ohittajaa uusin ylimpänä,
  järjestysnumero rastilla, erotus ensimmäiseen sekä juokseva aika ensimmäisestä ohituksesta.
  Ensimmäisen ohittajan rivillä on hänen aikansa.

Ilman parametria `control` sovellus avaa asetussivun: valitse rasti ja asetukset, ja sivu muodostaa
grafiikan osoitteen, jonka voi kopioida videomikseriin.

| Parametri | Merkitys | Oletus |
|---|---|---|
| `control` | Rastikoodi tai `finish` (maali). Ilman tätä avautuu asetussivu. | |
| `classes` | Sarjat pilkuilla erotettuina. | kaikki |
| `leg` | Viestin osuus. | kaikki |
| `title`, `subtitle` | Otsikko ja alaotsikko. | *Rasti 31*, rastin matka ratatiedoista |
| `delay` | Viive kuvaan sekunteina (ks. alla). | 0 |
| `clock` | Ennen ensimmäistä ohitusta näkyvä aika: `time` kellonaika, `race` aika lähdöstä. | `time` |
| `zero` | Lähtöhetki ajalle lähdöstä, esim. `11:00`. Ilman tätä sarjan ensimmäinen lähtö (viestissä osuuden yhteislähtö). | |
| `gap` | Erotus: `clock` ohitusaikojen ero ensimmäiseen (yhteislähtö, viesti), `time` juoksuaikojen ero parhaaseen (väliaikalähtö). | `clock` |
| `after` | Ohitukset vasta tästä kellonajasta, esim. `11:30` (esimerkiksi toisen kierroksen ohitukset). | |
| `count` | Rivien määrä, 1–10. | 5 |
| `tenths` | `1`: erot ja juokseva aika kymmenyksin. | |
| `pos` | Paikka: `bl`, `br`, `tl`, `tr` (alas/ylös, vasen/oikea). | `bl` |
| `scale` | Koko, 0,5–2. | 1 |
| `bg` | Tausta: `transparent`, `green` (chroma key) tai `black`. | `transparent` |
| `errors` | `0`: virheilmoitukset eivät näy grafiikassa. | |

**Viive kuvaan.** Videokuva on yleensä jäljessä todellisesta ajasta, kun taas leimaustieto tulee
rajapinnasta lähes heti. Parametri `delay` siirtää grafiikan näyttämää hetkeä: ohitus tulee näkyviin
vasta, kun sen leimausajasta on kulunut viiveen verran, ja kellot näyttävät rajapintakoneen aikaa
miinus viive. Jos leimaustieto tulee vasta viiveen jälkeen (esimerkiksi online-rastin oma viive on
pitkä), ohitus näkyy heti saapuessaan. Viivettä voi säätää lähetyksen aikana grafiikassa
näppäimillä: ↑/↓ 0,5 s, PgUp/PgDn 5 s, +/− 0,1 s ja 0 nollaa (OBS:ssä selainlähteen *Interact*).
Säädetty viive päivittyy osoitteeseen, joten se säilyy, kun sivu ladataan uudelleen. H näyttää ohjeen.

Grafiikka seuraa rajapintakoneen kelloa, ei videomikserikoneen kelloa: aika luetaan rajapinnan
vastauksista.

**Avain.** Videomikserissä avainta ei yleensä voi kirjoittaa sivulle. Asetussivun valinta *Lisää
API-avain osoitteeseen* lisää avaimen osoitteen loppuun muodossa `#key=…`. Selain ei lähetä tätä
osaa palvelimelle, joten avain ei päädy pääsylokeihin. Sovellus siirtää avaimen välilehden muistiin
ja poistaa sen osoiteriviltä. Osoite on silti salasana: käytä sitä vain omassa videomikserissä,
mieluiten avaimella, jolla on vain rooli `commentator`.

Rajoitus: sovellus hakee käynnistyessään rastin 500 viimeisintä ohitusta. Jos rastilla on jo
enemmän ohituksia, ensimmäinen ohitus voi puuttua, ja erot lasketaan haetuista. Rajaa silloin
ohitukset parametrilla `classes`, `leg` tai `after`.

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

## Sakkokierrokset

Sovellus `/app/penalty-laps/` sakkokierroksen valvojalle, rooli `entry`. Avaimella pitää olla
toiminto `penalty_laps`, ja tietojen syötön pitää olla käytössä (ks.
[Tietojen syöttö](tietojen-syotto.md)). Toimii henkilö- ja viestikilpailussa ampumahiihdon
sakkotavalla. Sovelluksessa on kaksi välilehteä: *Kirjaus* ja *Luettelo*.

**Kierros kerrallaan.** Kirjoita kilpailunumero ja paina Enter: yksi kierretty kierros tallentuu
heti, ja kenttä on valmis seuraavalle numerolle. Kun ampuja kiertää kolme kierrosta, numero
syötetään kolme kertaa. Viestissä osuuden voi antaa numeron perään (`31-2`). Pelkällä numerolla
sovellus valitsee ainoan osuuden, jolla on avoimia sakkokierroksia (tai ainoan osuuden, jolla on
ammuntoja); muuten se pyytää valitsemaan osuuden.

**Useita kerralla.** Kirjoita kilpailunumero ja paina *Näytä*. Kortti näyttää ammunnat,
ohilaukaukset, kierretyt ja avoinna olevat kierrokset. Kirjaa määrä kenttään ja paina *Kirjaa*, tai
paina *Kaikki avoimet (n)*. *+1 kierros* lisää yhden, *−1 (peru yksi)* peruu viimeksi kirjatun.

| Ominaisuus | Toiminta |
|---|---|
| Enemmän kuin avoimia | Jos kierroksia kirjataan enemmän kuin ohilaukauksia on kirjattu, sovellus kysyy vahvistuksen (*Kirjaa silti* / *Älä kirjaa*). Ammunnan kirjaus voi tulla myöhemmin; avoinna-luku on silloin negatiivinen. |
| Peruutus | *Viimeisimmät kirjaukset* -luettelon *Peru* poistaa kirjauksen kierrokset. Peruutus menee audit-lokiin kuten kirjauskin. |
| Epäonnistunut kirjaus | Syy näytetään, eikä sovellus yritä uudelleen itse: kirjaa uudelleen. |
| Yhteys | Kuten Ammunnan sakot -sovelluksessa: ilman yhteyttä pääkoneeseen kirjaukset hylätään. |
| Luettelo | Ammunnan sakot ja kierretyt kierrokset kilpailijoittain (viestissä osuuksittain): ammunnat, ohilaukaukset, kierretyt ja avoinna. Valinnat *Kirjatut ammunnat tai kierrokset*, *Avoimet sakkokierrokset* ja *Kaikki ampujat*. Päivittyy 15 s välein. Rivin napautus avaa kilpailijan *Useita kerralla* -tilaan. Luettelon näkee myös ampumapaikan avaimella (toiminto `penalties`); Ammunnan sakot -sovelluksen alalaidassa on linkki. |

Kirjaus ei muuta sakkoaikaa eikä tulosta: sakkoajan ohjelma laskee ohilaukauksista. Kierrokset
kirjataan samaan paikkaan kuin ohjelman *Sakkokierrosten seuranta* -ikkunassa, joten ikkunan ja
sovelluksen kirjaukset lasketaan yhteen.

!!! note "Erot henkilökilpailun ja viestin välillä"
    - **HkKisaWin (henkilökilpailu):** kilpailijan tiedoissa ei ole kierroslaskuria. Kierrokset
      tallentuvat tiedostoon `SakkoKierr.txt` (vaiheessa 2 `SakkoKierr2.txt` jne.) sen koneen
      kilpailukansioon, jolla rajapinta toimii, eivätkä ne siirry muille koneille. Ohjelman *Sakkokierrosten seuranta* -ikkuna näyttää
      sovelluksen kirjaukset vain samalla koneella; aja ikkunaa ja rajapintaa siis samalla koneella.
      Kirjaukset säilyvät ohjelman uudelleenkäynnistyksessä. Sovellus kertoo tämän
      huomautuksella ensimmäisen haun jälkeen.
    - **ViestiWin (viesti):** kierrokset ovat osuuden laskurissa joukkueen tiedoissa. Kirjaus
      tallennetaan ja lähtee muille koneille kuten ohjelman ikkunan kirjaus, ja kaikkien koneiden
      *Sakkoseuranta* näyttää sen. Kierrokset kirjataan osuudelle; osuudelle, jolla on useita
      juoksijoita, kierrokset kirjataan ohjelmassa.

## Ei lähteneet

Sovellus `/app/dns/` lähtöpaikalle, rooli `entry`. Avaimella pitää olla toiminto `dns`, ja
tietojen syötön pitää olla käytössä (ks. [Tietojen syöttö](tietojen-syotto.md)). Toimii henkilö-
ja viestikilpailussa. Lähtöpaikalle, josta ei pääse käyttäjäverkkoon, sovelluksen voi jakaa
internetiin: [Jakaminen internetiin](etakaytto.md).

1. Kirjoita kilpailunumero ja paina Enter. Sovellus näyttää nimen, sarjan, seuran, lähtöajan ja
   tilan.
2. Paina *Ei lähtenyt* (tai uudelleen Enter). Merkintä tallentuu heti ohjelmaan, ja ohjelman
   vastaus näytetään. Kenttä on heti valmis seuraavalle numerolle.
3. Vahingossa tehdyn merkinnän saa pois painikkeella *Palauta avoimeksi* tai viimeisimpien
   merkintöjen *Palauta*-painikkeella.

| Ominaisuus | Toiminta |
|---|---|
| Ehdot | Ohjelma merkitsee vain avoimen kilpailijan, jolla ei ole maali- tai väliaikaa, todellista lähtöaikaa eikä luettua korttia. Muuten se kertoo syyn. Painike *Merkitse silti* ohittaa tarkistuksen vain avaimella, jolla on siihen oikeus (`entry_force`, `allow_force`). |
| Lista | *Merkitse useita kerralla*: numerot välilyönnein, pilkuin tai riveittäin (viestissä numero ja osuus, esim. `31-2`). Sovellus tarkistaa listan ja näyttää numerot ennen tallennusta. Jokainen numero ratkaistaan erikseen, ja tulos näytetään numeroittain. Enintään 500 kerralla. |
| Viesti | Sovellus näyttää joukkueen osuudet juoksijoineen ja valitsee ensimmäisen avoimen osuuden. Osuuden voi vaihtaa painikkeesta. |
| Kilpailijan tiedot | Luetaan julkisista tiedoista ilman avainta, koska syöttöavaimella ei ole roolia `public`. Jos niitä ei saa lukea, merkinnän voi silti tehdä; vastaus kertoo nimen. |
| Epäonnistunut merkintä | Syy näytetään (esimerkiksi *Ei yhteyttä pääkoneeseen*). Sovellus ei yritä uudelleen itse. |
| Yhteys | Otsikon alla näkyy, onko rajapintakoneella yhteys pääkoneeseen (tarkistus 15 s välein). |
| Viimeisimmät merkinnät | Tämän välilehden 30 viimeisintä merkintää, myös hylätyt. Ohjelman audit-loki kertoo kaikki merkinnät avaimen nimellä. |

## Kortin vaihto

Sovellus `/app/badge/` kilpailutoimistoon tai lähtöön, rooli `entry`. Avaimella pitää olla
toiminto `badge`. Toimii henkilö- ja viestikilpailussa.

1. Kirjoita kilpailunumero ja paina Enter. Sovellus näyttää nimen, sarjan ja seuran.
2. Kirjoita uuden kortin numero (tai lue se viivakoodinlukijalla) ja paina Enter. Vaihto
   tallentuu heti ohjelmaan, ja sovellus näyttää vanhan ja uuden kortin.

| Ominaisuus | Toiminta |
|---|---|
| Kortti toisella | Jos kortti on jo toisella kilpailijalla (viestissä myös toisella osuudella), vaihtoa ei tehdä. Sovellus kertoo haltijan ja avaa sen painikkeesta: vaihda ensin haltijalle toinen kortti. |
| Luettu kortti | Jos kilpailijalle on jo luettu kortti tässä vaiheessa, vaihtoa ei tehdä. *Vaihda silti* toimii vain avaimella, jolla on ohitusoikeus; luettu tieto jää kilpailijalle. |
| Toinen kortti | Valinta *Toinen kortti* vaihtaa toisen kortin, kun kilpailussa on käytössä kaksi korttia. |
| Vuokrakortti | *ei muutosta* (oletus), *kyllä* tai *ei*. |
| Vaiheet | Henkilökilpailussa ohjelma vaihtaa kortin päivän ensimmäisestä vaiheesta, jolla ei ole tulosta, viimeiseen vaiheeseen. Monivaiheisessa kilpailussa vastaus kertoo vaiheet. |
| Vanha kortti | Julkisissa tiedoissa ei ole korttia, joten vanha kortti näkyy vasta ohjelman vastauksesta. |
| Viesti | Osuuden voi valita painikkeesta. |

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
