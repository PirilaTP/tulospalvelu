# Pekka Pirilän tulospalveluohjelmat

Pekka Pirilän (1945-2015) alun perin vuonna 1986 aloittamien tulospalveluohjelmien
käyttöohjeet. Tämä sivusto kokoaa alkuperäiset [tulospalvelu.fi/pirila](https://www.tulospalvelu.fi/pirila/ohjeet/)
-sivuston ohjeet yhteen paikkaan ja pitää ne helposti saatavilla.

## Ohjelmaperhe

**HkKisaWin** ja **HkMaali** — henkilökohtaisen kilpailun ohjelmisto (hk =
henkilökilpailu). Käytetään suunnistuksessa, hiihdossa, ampumahiihdossa ja
muissa yksilölajien ajanotossa.

**ViestiWin** ja **JukMaali** — viesti- ja joukkuekilpailujen ohjelmisto.
Käytetään viestijuoksuissa ja -hiihdoissa, Jukolan viestissä ja vastaavissa
tapahtumissa.

Ohjelmat julkaistiin GPLv3-lisenssillä Pekan perheen toimesta vuonna 2016.
Lähdekoodi on [PirilaTP/tulospalvelu-repositoriossa](https://github.com/PirilaTP/tulospalvelu).

## Mistä aloittaa

Jos olet uusi käyttäjä:

1. **[Asentaminen ja tutustuminen](asentaminen/yleista.md)** — asennusohjeet
   ja yleisperehdytys ohjelmaperheeseen
2. Kilpailulajin mukaan:
    - **[Ensimmäisen suunnistuskilpailun tulospalvelu](suunnistuskilpailu/johdanto.md)**
    - **[Hiihtokilpailun tulospalvelu](hiihtokilpailu/johdanto.md)**
3. Yksityiskohtaisempi referenssi:
    - **[HkKisaWin-referenssi](hkkisawin/hkkisahelp.md)** (noin 120 sivua,
      kattaa ohjelman kaikki toiminnot)
    - **[ViestiWin-ohjeet](viestiwin/index.md)** (alustavat ohjeet)
4. **[PDF-manuaalit](pdf-manuaalit.md)** — HkMaali, Emit-leimantarkastus ja
   TCP-tuki erillisinä PDF-tiedostoina
5. **[REST-rajapinta](rest-api/index.md)** — uusi, kokeellinen: tiedot kuuluttajan
   sovellukselle, tilannekuvalle, palkintojenjakoon ja tulosluetteloille verkossa sekä
   rajattu tietojen syöttö (kirjoitettu 2026, ei osa alkuperäisiä ohjeita)

## Kehittäjille ja ohjelmiston laatu

- **[Kehittäjille](kehittajat/index.md)** — aloitusohje, kehitysympäristö,
  arkkitehtuuri, toiminnallinen käsikirja, tiedostomuodot, tiedonsiirto,
  laitteet, asetukset ja tekoälyavusteinen kehitys
- **[Ohjelmiston laatu](laatu/index.md)** — ohjelmiston auditointi: tunnetut
  ongelmat, vikakortit, kattavuus, juurisyyt, korjaussuunnitelma ja
  [interaktiivinen tietopohjaportaali](laatu/portaali.md)

Nämä osiot kuvaavat ohjelmaa sen lähdekoodin perusteella. Ne eivät muuta
alla olevia käyttöohjeita; joillakin käyttöohjesivuilla on lopussa erikseen
merkitty tietolaatikko, joka linkittää aiheen tekniseen kuvaukseen ja tunnettuihin
ongelmiin.

## Huomioita dokumentaatiosta

- Ohjeet on tuotu automaattisella muunnoksella alkuperäiseltä HTML-sivustolta.
  Muotoilu saattaa paikoin olla keskeneräinen. Jos havaitset ongelmia, voit
  muokata sivua suoraan Githubissa "Edit this page" -painikkeella jokaisen
  sivun yläreunassa.
- Ohjelmat ja ohjeet ovat pääosin suomeksi. Ohjelmien käyttöliittymä ja
  sisäinen nimeämislogiikka on niin ikään suomenkielinen.
- Ohjeet ovat vuosien 2012–2015 aikakaudelta ja liittyvät HkKisaWin
  5.x -version toimintaan. Osa yksityiskohdista, erityisesti tiedostomuodoista
  ja laiteliitännöistä, on saattanut muuttua uudemmissa versioissa.
