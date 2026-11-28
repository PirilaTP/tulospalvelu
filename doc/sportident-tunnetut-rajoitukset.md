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

- **Uudelleenkäynnistys:** hakukohta (`siParam.afterId`) on vain muistissa. Ohjelman
  käynnistyessä haetaan koko päivän leimat uudelleen (`SITIME`-oletus). Koska
  lähtöleima korvaa lähtöajan aina (myös käsin korjatun), uudelleenkäynnistys voi
  ylikirjoittaa korjatut lähtöajat. **Ehdotus:** tallenna `afterId` (esim. cfg- tai
  tilatiedostoon) ja käytä sitä käynnistyksessä.
- **Verkkokatko:** jokainen epäonnistunut haku näyttää virheilmoituksen, eli katkon
  aikana ilmoitus tulee `SIHAKUVALI`-välein (oletus 5 s). **Ehdotus:** näytä ilmoitus
  kerran katkon alussa ja kerran sen päättyessä.
- **HTTP-tila:** `httphaku` (`com/gethttp.cpp`) ei tarkista vastauksen tilakoodia, joten
  esim. 401/404/500-vastauksen runko yritetään tulkita leimoina. **Ehdotus:** palauta ja
  tarkista tilakoodi; hyväksy vain 200.
