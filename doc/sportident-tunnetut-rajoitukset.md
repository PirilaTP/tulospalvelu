# SportIdent-tuki: tunnetut rajoitukset

Tarkistettu haarasta `feature/sportident-reader` (katselmoinnin kohdat 6 ja 7). Näitä
ei ole korjattu; ne on kirjattu tähän, jotta ne eivät huku.

## SI-kortin luenta (SRR/SportIdent-asema, `Tp/SITulkinta.cpp`)

- Sanoman alkua (STX) ja tarkistussummaa (CRC) ei tarkisteta kortin tietoja luettaessa.
  `Tp/TpLaitteet.cpp`:n CRC-funktio on Lajunen/FEIG-protokollalle, ei SI-sanomille.
- Jos kortti vedetään pois kesken luennan tai seuraava kortti asetetaan heti, luenta voi
  mennä sekaisin ja virheellinen sanoma voidaan hyväksyä.
- **Tekemättä:** lisää STX- ja CRC-tarkistus ja testaa tilanne oikealla asemalla
  (kortti pois kesken luennan, kaksi korttia peräkkäin).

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
- **Vastauksen koko:** palvelu antaa enintään 1000 leimaa kerralla; loput tulevat seuraavilla hauilla (`afterId`).
  Käyttöliittymässä toista sivua ei ole testattu.
- **Uudelleenkäynnistys:** hakukohta (`siParam.afterId`) tallennetaan jokaisen haun jälkeen tiedostoon
  `sicenter.sta`, ja uudelleenkäynnistyksen jälkeen jatketaan siitä, jos tiedosto on tältä päivältä ja
  asetukset (`SIHOST`, `SIGPRS`, `SIUSER`, `SITIME`) ovat samat. Jos päivän leimat halutaan hakea uudelleen,
  poista `sicenter.sta`.
- **Verkkokatko:** virheilmoitus näytetään kerran katkon alussa ja kerran sen päättyessä. Jokainen
  epäonnistunut haku kirjataan lokiin (`LOKI`).
- **HTTP-tila:** vain tilakoodi 200 tulkitaan leimoiksi; muusta näytetään virheilmoitus.