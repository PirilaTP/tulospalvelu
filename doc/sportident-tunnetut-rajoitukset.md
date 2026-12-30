# SportIdent-tuki: tunnetut rajoitukset

Tarkistettu haarasta `feature/sportident-reader` (katselmoinnin kohdat 6 ja 7). Näitä
ei ole korjattu; ne on kirjattu tähän, jotta ne eivät huku.

## SI-kortin luenta (SRR/SportIdent-asema, `Tp/SITulkinta.cpp`)

- **EXT-protokolla (SI5-EXT, SI6-EXT, SI8/SI9/SI10/SI11, pCard, tCard):** `lue_SI` kerää
  kortin luvun kaikki tavut ja tarkistaa jokaisen kehyksen `STX CMD LEN data CRC ETX`
  (`siTarkistaKehykset`, `siCrc16`, `Tp/SITulkinta.cpp`) ennen kuin tiedot tulkitaan.
  Virheellinen luku (STX, ETX tai CRC väärin, tai kehys jää kesken aikarajaan mennessä)
  hylätään: tulosta ei tallenneta eikä asema piippaa, joten kortti on luettava uudelleen.
  Ohjelma näyttää siitä ilmoituksen ("SportIdent-kortin luku hylättiin ... Lue kortti
  uudelleen", syynä sanoman alku, loppu, tarkistussumma tai kesken jäänyt sanoma); ilmoitus
  sulkeutuu itsestään 4 sekunnissa ja pysäyttää lukusäikeen siksi aikaa. Syy kirjataan lokiin (`LOKI`) rivillä "SI luenta hylatty (kehys)" ja raakatavut riville
  "SI raaka". CRC-funktio on tarkistettu 12 pcap-lokista varmennettua pyyntökehystä vastaan
  (yksikkötesti), mutta tarkistusta ei ole kokeiltu oikealla asemalla.
- **Ei tarkisteta:** vanha protokolla (SI5/SI6, DLE-koodattu, SI5:n automaattilähetys) ja
  SRR-donglen D3-leimasanomat (`lue_SRRsanomat`): D3:ssa sanoman loppu (ETX) tarkistetaan,
  CRC:tä ei. `Tp/TpLaitteet.cpp`:n oma CRC-funktio on Lajunen/FEIG-protokollalle, ei
  SI-sanomille.
- **Tekemättä:** kokeile tarkistus oikealla asemalla (kortti pois kesken luennan, kaksi
  korttia peräkkäin, kaikki korttityypit) ja harkitse CRC-tarkistusta D3-sanomille.
- **Ei lähtö- eikä nollausleimaa:** jos kortilla ei ole lähtöleimaa eikä tarkistus- tai nollausleimaa,
  nollahetki on kortin ensimmäinen leima. Ennakko eli kilpailijan lähtöaika suhteessa nollahetkeen
  rajataan välille -3 h ... +12 h (sama laskenta kuin Emit-kortilla, `haeennakko`). Jos lähtöaika on
  yli 3 h ennen ensimmäistä leimaa, ennakoksi tulee 0 ja väliajat ovat aikaa ensimmäisestä leimasta,
  ei lähdöstä; mitään ilmoitusta ei näytetä. Yksikkötesti kattaa lähtöajat 3 h sisällä; oikealla
  kortilla ei ole kokeiltu. Ensimmäisen rastin leima tasan 00:00:00 on tässä tapauksessa nollahetki;
  HK:n ja releen rata hyväksyy sen (koodin luku, ei ajettu).
- **Kortilla ei maalileimaa:** jos radan maali on viimeinen rasti (`maalilaji` > 1), viimeinen
  rasti toimii maalina. Tulos ja maaliaika lasketaan sen leimasta, eikä rastia viedä IOF XML 3.0
  -tiedoston `SplitTime`-elementiksi (`Hk/HkXml_IOF30.cpp`). Tulosjärjestelmä, joka odottaa
  jokaista radan rastia väliaikana, näkee rastin puuttuvan, vaikka tila on `OK`.

## Saman kortin uusi luku (rekisterin havainto H-168, aiemmin olemassa)

- Kaksoiskappaleiden suodatus (`samatleimat`, `Hk/HkIV.cpp`, `Juk/VIv.cpp`) vertaa
  leimausaikaa itseensä, joten aika ei vaikuta tulokseen. Jos sama kortti luetaan uudelleen
  samalla lukijalla samoilla rastikoodeilla eikä välissä ole luettu toista korttia, luku
  hylätään hiljaa kaksoiskappaleena ja kuitataan lukijalle.
- Vika on rekisterissä (`doc/arkkitehtuuri/rekisteri/havainnot.md`, H-168, prioriteetti P4,
  tila `avoin`), eikä se ole tämän haaran aiheuttama. SportIdent-lukija tekee siitä
  kuitenkin helposti osuvan: lainakortin uusi lähtö samalle radalle tai kortin lukeminen
  uudelleen tarkistusta varten ei tuota uutta tietuetta.
- **Tekemättä:** korjaus kuuluu H-168:n korjauskokonaisuuteen (KK-C10-2). Kunnes se on
  tehty, käyttäjän on tiedettävä tämä; uudelleenluku toisen kortin jälkeen toimii.

## SI Center -haku (SIGPRS, `Hk/HkIV.cpp` `siVahaku`, `Juk/VIv.cpp`)

- **Tuntemattomat kortit:** jaetulla modeemilla tai pelkällä `SIUSER`-haulla jokaisesta kilpailuun kuulumattomasta
  kortista tulee oma virheikkuna. `ILMTUNT=EI` poistaa ilmoitukset.
- **Modeemien määrä:** `SIGPRS`-arvosta luetaan enintään 63 merkkiä (`siParam.sigprs`), eli kahdeksan
  seitsennumeroista modeemia. Ylittävä osa jää pois ilman varoitusta, ja viimeinen numero voi katketa. Usea
  `SIGPRS`-rivi ei täydennä luetteloa, vaan viimeisin jää voimaan. Jos modeemeja on enemmän ja ne kuuluvat samalle
  Center-käyttäjälle, käytä `SIUSER`-hakua ilman `SIGPRS`-parametria.
- **Vastauksen koko:** palvelu antaa enintään 1000 leimaa kerralla; loput tulevat seuraavilla hauilla (`afterId`).
  Käyttöliittymässä toista sivua ei ole testattu.
- **Uudelleenkäynnistys:** hakukohta (`siParam.afterId`) tallennetaan jokaisen haun jälkeen tiedostoon
  `sicenter.sta`, ja uudelleenkäynnistyksen jälkeen jatketaan siitä, jos tiedosto on tältä päivältä ja
  asetukset (`SIHOST`, `SIGPRS`, `SIUSER`, `SITIME`) ovat samat. Jos päivän leimat halutaan hakea uudelleen,
  poista `sicenter.sta`.
- **Verkkokatko:** virheilmoitus näytetään kerran katkon alussa ja kerran sen päättyessä. Jokainen
  epäonnistunut haku kirjataan lokiin (`LOKI`).
- **HTTP-tila:** vain tilakoodi 200 tulkitaan leimoiksi; muusta näytetään virheilmoitus.
- **Uudelleenkäytetty kortti:** Center-leimat haetaan kortin todellisella numerolla
  (`bdg2kno(badge)`), kuten tavallisessa korttiluvussa, mutta ilman kysymystä. Jos sama
  kortti on rekisteröity toiselle kilpailijalle siirretyllä koodilla (`BADGEASKEL`, esim.
  toinen osuus tai toinen vaihe), Center ei tiedä siitä: leimat kohdistuvat ensimmäiselle
  haltijalle, ja jos hänellä on jo aika samassa pisteessä, leimaa ei tallenneta ja
  ohjelma ilmoittaa siitä. Tavallisessa korttiluvussa operaattori valitsee, kenelle kortti
  luetaan (S/T/O). Tarkistettu HK-koodista (`siParsePunch`, `tall_emit`); releen
  koodi on sen peilikuva.