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