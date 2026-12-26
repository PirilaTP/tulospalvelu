# Tietojen syöttö

Rajapinnan kautta voi tehdä rajatun joukon muutoksia, esimerkiksi lähtöpaikalta tai
ampumapaikalta. Muutos tehdään ohjelman omalla tallennustoiminnolla, kuten se olisi syötetty
ohjelmaan, ja se lähtee muille koneille ohjelman tiedonsiirrolla.

Syöttö on oletuksena pois päältä. Edustapalvelinpaketissa on sovellukset
[Ammunnan sakot](sovellukset.md#ammunnan-sakot), [Sakkokierrokset](sovellukset.md#sakkokierrokset), [Ei lähteneet](sovellukset.md#ei-lahteneet) ja
[Kortin vaihto](sovellukset.md#kortin-vaihto). Muita toimintoja (uusi lähtöaika, viestin
juoksijatiedot) käyttävät erilliset sovellukset ja integraatiot. Lähtöpaikan sovelluksen voi jakaa
internetiin tunnelipalvelulla: [Jakaminen internetiin](etakaytto.md).

## Mitä voi syöttää

| Toiminto | Asetuksen nimi | Kilpailu | Ehdot |
|---|---|---|---|
| Ei lähtenyt | `dns` | henkilö, viestin osuus | Vain avoimelle kilpailijalle, jolla ei ole maali- tai väliaikaa, todellista lähtöaikaa eikä luettua korttia. Merkinnät voi tehdä myös listana. |
| Palautus avoimeksi | `dns` | henkilö, viestin osuus | Vain ei lähtenyt -merkinnän palautus, kuka tahansa sen tekikin. |
| Uusi lähtöaika | `start_time` | henkilö | Vain väliaikalähdössä (ei takaa-ajossa). Ks. [Lähtöajan sääntö](#lahtoajan-saanto). |
| Kortin vaihto | `badge` | henkilö, viestin osuus | Kortti ei saa olla toisella kilpailijalla; vastaus kertoo haltijan. |
| Ammunnan sakot | `penalties` | henkilö, viestin osuus | Ohiammunnat ammunnoittain, vain ampumahiihdon sakkotavalla (enintään 9 ohilaukausta ammuntaa kohden). Yksi ammunta kerrallaan tai kaikki kerralla. Sakkoajan laskee ohjelma. |
| Sakkokierrokset | `penalty_laps` | henkilö, viestin osuus | Kierretyt sakkokierrokset, yksi tai useampi kirjauksella (enintään 20), myös peruutus. Ei muuta sakkoaikaa. HkKisaWinissä kierrokset ovat vain rajapintakoneen omassa lokissa, ViestiWinissä osuuden tiedoissa: ks. [Sakkokierrokset](sovellukset.md#sakkokierrokset). |
| Juoksijan tiedot | `runner` | viestin osuus | Etu- ja sukunimi, lisenssinumero ja seura. |

Kun ehto ei täyty, muutosta ei tehdä ja vastaus kertoo syyn. Avaimella, jolla on siihen oikeus,
osan tilatarkistuksista voi ohittaa (`force`), esimerkiksi merkitä ei-lähteneeksi kilpailijan,
jolla on jo aika.

Juoksijan nimeä ja seuraa ei koskaan katkaista eikä muunneta: jos nimi ei mahdu ohjelman kenttään
(sukunimi ja etunimi yhteensä enintään 39 merkkiä, pelkkä sukunimi 40; seura enintään 30
merkkiä, joista ääkkönen vie kaksi) tai siinä on merkki, jota ohjelma ei
voi tallentaa, muutos hylätään. Tavallisessa merkistössä hylätään myös merkit ‚ „ † Ž ” ™ š,
koska ohjelma näyttäisi ne eri kirjaimina.

### Lähtöajan sääntö

Viimeisin lähtöaika voittaa. Rajapinnan kautta syötetty lähtöaika korvaa aiemman, myös
lähtöleimasta tulleen, ja myöhemmin tuleva lähtöleima tai ohjelmassa tehty muutos korvaa vastaavasti
rajapinnan kautta syötetyn ajan. Myöhässä tuleva leima voi siis korvata käsin korjatun ajan.
Rajapinta kirjaa tällaisen korvautumisen audit-lokiin.

Lähtöaikaa ei muuteta ilman ohitusoikeutta, jos kilpailijalla on lähtöportista tai lähtöleimasta
todellinen lähtöaika, joka poikkeaa arvotusta, tai jos väli- tai maaliaika ei olisi uuden lähdön
jälkeen. Maali- ja väliaikojen kellonajat säilyvät, joten niiden ajat lähdöstä muuttuvat.

## Asetukset

`restapi.xml`:n rivi `<entry .../>`:

```xml
<entry enabled="yes" source="replica" operations="dns,start_time,badge,penalties,runner,penalty_laps"
       max_stale_s="5" allow_force="no"/>
```

| Asetus | Oletus | Merkitys |
|---|---|---|
| `enabled` | `no` | `yes` ottaa syötön käyttöön. Muuten syöttöpyynnöt saavat vastauksen 403 `entry_disabled`. |
| `source` | `replica` | `replica`: rajapinta on rajapintakoneella, joka on pääkoneen kopio. `primary`: rajapinta on itse pääkoneella. |
| `operations` | kaikki | Sallitut toiminnot (taulukon sarake *Asetuksen nimi*). Jos luettelo on kirjoitettu tiedostoon aiemmin, lisää siihen `penalty_laps`, kun sakkokierroksia kirjataan. |
| `max_stale_s` | `5` | Kuinka monta sekuntia pääkoneen vastausta odotetaan, kun lähteviä sanomia on jonossa. |
| `allow_force` | `no` | Saako jokin avain ohittaa tilatarkistuksen. |
| `audit_file` | `restapi-audit.log` | Audit-loki kilpailun kansiossa. |

### Avaimet

Syöttöavaimella on rooli `entry`. Avaimen voi rajata toimintoihin määreellä `entry_ops`, ja
ohitusoikeuden antaa `entry_force="yes"` (vaatii myös `allow_force="yes"`). Esimerkiksi:

```xml
<key client_id="lahto" description="Lähtöpaikka" sha256="..." roles="entry" entry_ops="dns"/>
<key client_id="ampumapaikka" description="Ampumapaikka" sha256="..." roles="entry" entry_ops="penalties"/>
<key client_id="kierros" description="Sakkokierros" sha256="..." roles="entry" entry_ops="penalty_laps"/>
<key client_id="toimisto" description="Kilpailutoimisto" sha256="..." roles="entry" entry_ops="dns,start_time,badge"/>
```

Anna jokaiselle syöttöpisteelle oma avain. Audit-loki kertoo avaimen nimen, ja avaimen voi poistaa
muita koskematta.

## Rajapintakone ja pääkone

Kun `source="replica"`, rajapintakoneella on oltava `laskenta.cfg`:ssä tiedonsiirtoyhteys
pääkoneeseen (`YHTEYSn`, UDP tai TCP), joka välittää kaikki tiedot ja jonka kautta kone lähettää
omat muutoksensa. Pelkkä XML-yhteys, yleislähetys tai tiedostojen tuonti ei riitä. Kilpailun
tiedot kopioidaan pääkoneelta ennen käynnistystä, kuten muillekin työasemille.

Rajapintakone ottaa syötön vastaan, kun:

- yhteys on auki ja pääkoneelta on tullut jotain käynnistyksen jälkeen;
- pääkone on samassa vaiheessa ja sillä on sama määrä tietueita (muuten vastaus on 503
  `stage_mismatch`);
- jos lähteviä sanomia on jonossa, pääkone on vastannut viimeisten `max_stale_s` sekunnin aikana
  (muuten 503 `stale_replica`).

Ohjelman tiedonsiirrossa ei ole erillistä "olen elossa" -sanomaa. Siksi hiljaisena hetkenä yhteys
katsotaan toimivaksi, ja pysähtynyt pääkone huomataan vasta ensimmäisestä syötöstä, joka jää
jonoon: se otetaan vielä vastaan, mutta seuraavat hylätään `max_stale_s` sekunnin kuluttua.
Jonossa ollut syöttö lähtee, kun pääkone palaa. Pääkone kysyy käynnistyessään, säilytetäänkö sen
oma lähetysjono (*Tietojen säilyttäminen*); vastaa **Kyllä**.

Syöttösovellus näkee yhteyden tilan osoitteesta `/api/v1/ping` (`connected`), ja tulospalvelu
näkee yhteydet ja syyn osoitteesta `/api/v1/status/connections` (rooli `operations`).

## Rajoitukset

- **Vastaus ei odota pääkonetta.** Onnistunut vastaus tarkoittaa, että muutos on tallennettu
  rajapintakoneelle ja jonossa lähetettäväksi.
- **Samanaikaiset muutokset.** Tiedonsiirrossa ei ole versiotietoa. Jos samaa kilpailijaa
  muutetaan samaan aikaan pääkoneella ja rajapinnan kautta, viimeksi perille tullut muutos voittaa.
  Sovita siksi, kuka muuttaa mitäkin: esimerkiksi ampumapaikan sakkoja ei korjata samaan aikaan
  pääkoneella.
- **Toistettavuus.** Saman muutoksen voi lähettää uudelleen turvallisesti: jos kilpailijalla on jo
  sama arvo, mitään ei muuteta, ja vastaus kertoo sen (`changed: false`).

## Audit-loki

Jokainen syöttöpyyntö, myös hylätty, kirjataan tiedostoon `restapi-audit.log`: aika, avaimen
nimi, toiminto, kilpailija, vanha ja uusi arvo, tulos ja syöttäjän antama syy. Loki on luettavissa
myös rajapinnasta (`/api/v1/audit`, rooli `operations`). Avaimia lokiin ei kirjata.

## Käyttöönotto

1. Aseta `<entry enabled="yes" .../>` ja syöttöavaimet, ja käynnistä ohjelma uudelleen.
2. Tarkista `restapi.log`: rivit `config entry.enabled = yes` ja `config entry.source = ...`.
3. Tarkista syöttöavaimella `/api/v1/ping`: `{"ok": true, "connected": true}`.
4. Tee koesyöttö (esimerkiksi ei lähtenyt -merkintä ja sen palautus) ja tarkista, että se näkyy
   pääkoneella ja audit-lokissa.

## Vianetsintä

| Vastaus | Syy |
|---|---|
| 403 `entry_disabled` | Syöttö ei ole päällä (`enabled="no"`). |
| 403 `operation_not_allowed` | Toiminto puuttuu asetuksesta `operations` tai avaimen `entry_ops`-luettelosta. |
| 409 | Kilpailijan tila ei salli muutosta (esimerkiksi aika on jo kirjattu, tai kortti on toisella). Vastaus kertoo syyn. |
| 412 | Tietue on muuttunut välillä. Lue tiedot uudelleen ja päätä uudestaan. |
| 422 | Arvoa ei voi tallentaa: liian pitkä nimi, merkki jota ohjelma ei tue, ammuntaa ei ole, lähtö ei ole väliaikalähtö. |
| 503 `stale_replica` | Rajapintakoneella ei ole toimivaa yhteyttä pääkoneeseen. Viesti kertoo yhteyden numeron; tarkista pääkone ja yhteydet. |
| 503 `stage_mismatch` | Pääkone on eri vaiheessa tai sillä on eri määrä tietueita. Kopioi kilpailun tiedot pääkoneelta uudelleen. |
