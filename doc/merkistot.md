# Lähdekoodin merkistöt

Lähdekoodi ei ole yhtenäisessä merkistössä. Tämä sivu kirjaa, miten tiedostot
luetaan eri kääntäjillä ja mitä uusilta ja muokatuilta tiedostoilta odotetaan.

## Tilanne (`TPsource/V52`, `.cpp`/`.h`/`.c`, 629 tiedostoa)

| Merkistö | Tiedostoja |
|---|---|
| Pelkkä ASCII (sama kaikissa merkistöissä) | 273 |
| ANSI / cp1252 (ei kelvollista UTF-8:aa) | 206 |
| UTF-8 ilman BOM:ia | 148 |
| UTF-8 BOM:in kanssa | 2 + tämän haaran lisäämät |

## Miten kääntäjät lukevat tiedostot

- **MSVC (konsoliohjelmat):** projekteissa ei ole `/utf-8`-, `/source-charset`- eikä
  `/execution-charset`-valitsinta (vain `/J`). BOM:ia vailla oleva tiedosto luetaan
  Windowsin ANSI-koodisivulla (cp1252). Tiedosto, jonka alussa on UTF-8 BOM, luetaan
  UTF-8:na.
- **C++Builder (GUI-ohjelmat):** projekteissa ei ole lähdemerkistöasetusta.
  `CodePage 1252` on vain exe-tiedoston versiotieto. Miten C++Builder lukee
  BOM:ittoman tiedoston, on tarkistamatta; BOM:in kanssa tiedosto luetaan UTF-8:na.
- **g++ (Tests/run.sh, CI):** lukee lähteet UTF-8:na.

## Seuraus

UTF-8-tiedoston merkkijonoliteraali, jossa on skandi (esim. `L"Häiriö"`), kääntyy
MSVC:llä väärin (`HÃ¤iriÃ¶`), jos tiedostossa ei ole BOM:ia. Koneella, jolla tiedosto
on tallennettu BOM:in kanssa, sama koodi näyttää toimivan. Julkaisu rakennetaan
repositorion tiedostoista, joten ero näkyy vasta julkaistussa ohjelmassa.

## Säännöt

1. **UTF-8-tiedostossa, jossa on skandeja literaaleissa, on oltava BOM.** Esimerkki:
   `Tp/TpLaitteet.cpp` sai BOM:in, koska sen UTF-8-literaalit (emiTag-viestit ym.)
   muuten näkyvät rikkinäisinä MSVC-käännöksessä. Älä poista BOM:ia.
2. **Uusi koodi ilman BOM:ia:** kirjoita skandit literaaleissa escape-merkintänä
   (`\x00E4` = ä, `\x00F6` = ö, `\x00E5` = å) tai pidä tiedosto pelkkänä ASCII:na.
   Huom. `\x`-escape jatkuu niin kauan kuin seuraavat merkit ovat heksanumeroita
   (0-9, a-f): katkaise literaali tarvittaessa (`"\x00E4" "a"`).
3. **Uudet testitiedostot** (`Tests/`) ovat pelkkää ASCII:a, ks. `Tests/README.md`.
4. **Älä muunna olemassa olevan tiedoston merkistöä** muun muutoksen yhteydessä:
   muutoksesta tulee luettavuudeltaan käyttökelvoton diff. Tee merkistömuutos omana
   commitinaan.
5. Pidä rivinvaihdot tiedoston sisällä yhtenäisinä: lisää CRLF-tiedostoon CRLF-rivejä.

## Avoin

- Tarkista, miten C++Builder lukee BOM:ittoman UTF-8-tiedoston.
- Harkitse `/utf-8`-valitsinta MSVC-projekteihin; se korjaisi kaikki BOM:ittomat
  UTF-8-tiedostot kerralla, mutta rikkoisi cp1252-tiedostot (206 kpl), joten se vaatii
  ensin niiden muuntamisen.
