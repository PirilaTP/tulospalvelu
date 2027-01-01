# Merkistöt ja turvallinen muokkaus / Encodings and safe editing

Polut ovat suhteessa hakemistoon `TPsource/V52/`.
Paths are relative to `TPsource/V52/`.

## Sääntö / The rule

**Jokainen C- ja C++-lähdetiedosto (`.c`, `.cpp`, `.h`, `.hpp`) on UTF-8-muodossa ja alkaa
BOMilla (tavut `EF BB BF`).** CI tarkistaa tämän jokaisesta muutoksesta
(`.github/workflows/build.yml`, työ *Source encoding*), ja saman tarkistuksen voi ajaa itse
repon juuresta:

**Every C and C++ source file (`.c`, `.cpp`, `.h`, `.hpp`) is UTF-8 and starts with a BOM
(bytes `EF BB BF`).** CI checks this on every change (`.github/workflows/build.yml`, job
*Source encoding*), and the same check can be run from the repository root:

```
python -I doc/arkkitehtuuri/tyokalut/merkistot.py tarkista
```

Sääntö tuli voimaan 2026-12-20 (omistajan päätös OP-15). Sitä ennen puussa oli sekaisin kolmea
merkistöä; luku "Tilanne ennen muunnosta" kuvaa sen tilan ja syyn muutokseen.

The rule took effect on 2026-12-20 (owner decision OP-15). Before that the tree mixed three
encodings; the section "State before the conversion" describes that state and the reason for
the change.

### Miksi BOM / Why a BOM

Sekä MSVC että klassinen `bcc32` lukevat BOMittoman tiedoston käännöskoneen ANSI-koodisivuna
ja BOMillisen UTF-8:na (taulukko alla, mitattu erässä C-5). MSVC:n valitsin `/utf-8` ei auta,
koska `bcc32`:ssa ei ole vastaavaa. BOM on siis ainoa UTF-8-muoto, jonka molemmat kääntäjät
lukevat oikein, ja BOMillinen tiedosto kääntyy samoiksi tavuiksi kuin cp1252-tiedosto.

Both MSVC and classic `bcc32` read a file without a BOM as the build machine's ANSI code page
and a file with a BOM as UTF-8 (table below, measured in batch C-5). The MSVC switch `/utf-8`
does not help because `bcc32` has no equivalent. The BOM is therefore the only form of UTF-8
that both compilers read correctly, and a file with a BOM compiles to the same bytes as the
cp1252 file did.

### Muokkaussäännöt / Editing rules

1. **Älä poista BOMia äläkä vaihda merkistöä.** Uusi lähdetiedosto tallennetaan UTF-8:na
   BOMilla. `.editorconfig` asettaa tämän editoreille, jotka sitä tukevat (Visual Studio;
   VS Code EditorConfig-laajennuksella). Muuten: Visual Studiossa *Save with Encoding* →
   *Unicode (UTF-8 with signature)*, VS Codessa *UTF-8 with BOM*, C++Builderin editorissa
   pikavalikon *File Format* → *UTF8*.
2. **Älä muuta rivinvaihtoja.** Tiedostoissa on edelleen sekaisin CRLF:ää ja LF:ää.
   `git diff --stat` ei saa näyttää koko tiedoston muuttuneen.
3. **Kapeassa merkkijonossa (`"..."`, `'...'`) saa olla vain cp1252:n merkkejä.** Kääntäjä
   muuntaa kapean merkkijonon käännöskoneen ANSI-koodisivulle; muut merkit korvautuvat.
   Leveässä merkkijonossa (`L"..."`) käy mikä tahansa merkki.
4. **Tavu, joka ei ole tekstiä, kirjoitetaan escape-jaksona.** DOS-koodisivun (cp437/cp850)
   merkit näppäin- ja lajittelutaulukoissa ja vanhoissa konsoliteksteissä ovat muodossa
   `'\x8F'`. Älä muuta niitä kirjaimiksi: arvo on tavu, ei merkki.
5. **Skriptit.** PowerShell 5.1:n `Set-Content` ja `Out-File` pudottavat BOMin tai vaihtavat
   merkistön; älä käytä niitä lähdekoodiin. Python lukee lähteet koodauksella `utf-8-sig`.
6. **Kommentit** kirjoitetaan englanniksi (`CONTRIBUTING.md`); Pekka Pirilän alkuperäisiä
   kommentteja ei käännetä eikä kirjoiteta uudelleen.

1. **Do not remove the BOM or change the encoding.** Save a new source file as UTF-8 with a
   BOM. `.editorconfig` sets this for editors that support it (Visual Studio; VS Code with the
   EditorConfig extension). Otherwise: Visual Studio *Save with Encoding* → *Unicode (UTF-8
   with signature)*, VS Code *UTF-8 with BOM*, the C++Builder editor context menu *File
   Format* → *UTF8*.
2. **Do not change line endings.** Files still mix CRLF and LF. `git diff --stat` must not
   show the whole file as changed.
3. **A narrow literal (`"..."`, `'...'`) may hold only cp1252 characters.** The compiler
   converts a narrow literal to the build machine's ANSI code page; other characters are
   replaced. A wide literal (`L"..."`) may hold any character.
4. **A byte that is not text is written as an escape sequence.** The DOS code page
   (cp437/cp850) characters in the keyboard and sort tables and in old console texts are
   written as `'\x8F'`. Do not turn them into letters: the value is a byte, not a character.
5. **Scripts.** PowerShell 5.1 `Set-Content` and `Out-File` drop the BOM or change the
   encoding; do not use them on source. Python reads sources with the `utf-8-sig` codec.
6. **Comments** are written in English (`CONTRIBUTING.md`); Pekka Pirilä's original comments
   are not translated or rewritten.

### Mitä tarkistus hylkää / What the check rejects

`merkistot.py tarkista` hylkää tiedoston, jos siinä ei ole BOMia, se ei ole kelvollista
UTF-8:aa, siinä on U+FFFD-merkki (väärän muunnoksen tuhoama teksti), kahteen kertaan koodattua
tekstiä (`Ã¤`), C1-ohjausmerkki U+0080–U+009F (kirjoita escape-jaksona) tai kapeassa
merkkijonossa merkki, jota cp1252:ssa ei ole. Kolmen cp1252-poikkeuksen (taulukko alla) pitää
pysyä cp1252:na: tarkistus hylkää niistä BOMin ja UTF-8:ksi tallennetun tiedoston. Työkalun
testit: `tyokalut/test_merkistot.py`.

`merkistot.py tarkista` rejects a file that has no BOM, is not valid UTF-8, contains U+FFFD
(text destroyed by a wrong conversion), double-encoded text (`Ã¤`), a C1 control character
U+0080–U+009F (write it as an escape sequence) or, in a narrow literal, a character that
cp1252 does not have. The three cp1252 exceptions (table below) must stay cp1252: for them the
check rejects a BOM and a file saved as UTF-8. Tests of the tool: `tyokalut/test_merkistot.py`.

### Poikkeukset / Exceptions

| Tiedosto / File | Syy / Reason |
|---|---|
| `Tests/doctest.h` | Kolmannen osapuolen tiedosto, pidetään julkaisun mukaisena / third party, kept as released |
| `cbTp/UnitRadat.h`, `cbHk/TulostusUnit2.h`, `ViestiWin/TulostusUnit2.h` | Edelleen cp1252. Julkaistun VCL-kentän nimessä on ääkkösiä (`Lähtö`, `Sisältö`), ja lomakkeen lataus sitoo kentän nimen perusteella. Muunnetaan, kun on todennettu, että `bcc32` muodostaa BOMillisesta tiedostosta saman tunnisteen. / Still cp1252. A published VCL field name has non-ASCII letters and the form loader binds it by name. To be converted once it is verified that `bcc32` builds the same identifier from a file with a BOM. |

Poikkeukset ovat työkalussa (`EXCLUDED`, `LEGACY_CP1252`). Näitä kolmea otsikkotiedostoa
muokataan cp1252:na.

The exceptions are listed in the tool (`EXCLUDED`, `LEGACY_CP1252`). Edit these three headers
as cp1252.

### Ennen muunnosta tehdyn haaran päivitys / Updating a branch made before the conversion

Tavallinen `git merge main` tuottaa turhia ristiriitoja jokaiseen kohtaan, jossa haara on
muokannut riviä uudelleenkoodatun rivin vieressä. Käytä yhdistämisajuria: se muuntaa tiedoston
kaikki kolme versiota (yhteinen kanta, haara, `main`) ennen kolmisuuntaista yhdistämistä, jolloin
jäljelle jäävät vain todelliset ristiriidat. Aja haarassa repon juuresta:

A plain `git merge main` produces needless conflicts wherever the branch edited a line next to
a re-encoded one. Use the merge driver: it converts all three versions of a file (common base,
branch, `main`) before the three-way merge, so only real conflicts remain. Run on the branch
from the repository root:

```
git fetch origin
G="$(git rev-parse --git-common-dir)"
mkdir -p "$G/info"
git show origin/main:doc/arkkitehtuuri/tyokalut/merkistot.py > "$G/merkistot.py"
git config merge.merkistot.driver "python -I '$G/merkistot.py' yhdista %O %A %B %P"
echo "TPsource/V52/** merge=merkistot" >> "$G/info/attributes"
git check-attr merge TPsource/V52/Hk/HkAjat.cpp
git merge origin/main
```

`git rev-parse --git-common-dir` antaa repon git-hakemiston myös erillisessä työpuussa
(`git worktree`), jossa `.git` on tiedosto eikä hakemisto. / `git rev-parse --git-common-dir`
gives the repository's git directory also in a linked worktree (`git worktree`), where `.git` is
a file, not a directory.

**Windowsissa aja nämä Git Bashissa, älä PowerShellissä.** Windows PowerShell 5.1:ssä `>` ja `>>`
kirjoittavat UTF-16:ta: Python ei silloin pysty ajamaan tiedostoa `.git/merkistot.py`, ja Git
ohittaa tiedoston `.git/info/attributes` rivin ilmoittamatta, jolloin yhdistäminen ajetaan ilman
ajuria. Komennon `git check-attr` pitää tulostaa `merge: merkistot`; jos se tulostaa
`merge: unspecified`, ajuri ei ole käytössä, eikä yhdistämistä pidä jatkaa.

**On Windows run these in Git Bash, not in PowerShell.** In Windows PowerShell 5.1 `>` and `>>`
write UTF-16: Python then cannot run `.git/merkistot.py`, and Git silently ignores the line in
`.git/info/attributes`, so the merge runs without the driver. `git check-attr` must print
`merge: merkistot`; if it prints `merge: unspecified`, the driver is not in use and the merge
must not be continued.

Ratkaise jäljelle jääneet ristiriidat tavalliseen tapaan. Muunna sitten tiedostot, jotka haara
on itse lisännyt, ja tarkista tulos ennen yhdistämiscommitia:

Resolve the remaining conflicts as usual. Then convert the files that the branch itself added
and check the result before the merge commit:

```
python -I doc/arkkitehtuuri/tyokalut/merkistot.py escapet --kirjoita
python -I doc/arkkitehtuuri/tyokalut/merkistot.py muunna --kirjoita
python -I doc/arkkitehtuuri/tyokalut/merkistot.py tarkista
```

**Aja `tarkista` jokaisen yhdistämisen jälkeen, myös silloin, kun Git ei ilmoita
ristiriidoista.** Ilman ajuria tehty yhdistäminen voi mennä läpi ilman yhtään ristiriitaa ja
jättää silti rikkinäisiä tiedostoja: PR #120:n koeyhdistämisessä (PR #127:n katselmointi) neljään
`.cpp`-tiedostoon jäi virheellistä UTF-8:aa ja kaksi uutta otsikkoa jäi ilman BOMia. Ajurin
kanssa jäljelle jäivät vain haaran omat uudet tiedostot, jotka `muunna` korjaa. Haaran vanhat
CI-tulokset eivät kerro tästä mitään: merkistötarkistus epäonnistuu vasta, kun yhdistetty
tulos tarkistetaan.

**Run `tarkista` after every merge, also when Git reports no conflicts.** A merge without the
driver can go through without a single conflict and still leave broken files: in a trial merge
of PR #120 (review of PR #127) four `.cpp` files were left with invalid UTF-8 and two new
headers without a BOM. With the driver only the branch's own new files remained, which `muunna`
fixes. The branch's old CI results say nothing about this: the encoding check fails only when
the merged result is checked.

Sama ajuri toimii myös `git rebase`- ja `git cherry-pick` -komennoissa. Älä aja
`muunna`-komentoa haarassa ennen yhdistämistä: silloin molemmat puolet ovat muuttaneet samoja
rivejä ja ristiriitoja tulee enemmän.

The same driver also works with `git rebase` and `git cherry-pick`. Do not run
`muunna` on the branch before merging: both sides would then have changed the same lines and
there would be more conflicts.

Kokeiltu kuudella avoimella haaralla 2026-12-20: ajurilla ristiriitoja jäi yhtä monta kuin
haaralla oli ennestään `main`ia vasten (lähdetiedostoissa ei yhtään muunnoksen aiheuttamaa);
ilman ajuria enimmillään 18 lisää.

Tried on six open branches on 2026-12-20: with the driver as many conflicts remained as the
branch already had against `main` (none caused by the conversion in source files); without it
up to 18 more.

## Tilanne ennen muunnosta / State before the conversion

*Tämä luku ja kaksi seuraavaa kuvaavat auditoinnin aikaista tilaa (marraskuu 2026, revisio
`f7fe553`). Ne on säilytetty, koska ne perustelevat säännön. / This section and the next two
describe the state at audit time (November 2026, revision `f7fe553`). They are kept because
they give the reasons for the rule.*

631 lähdetiedostosta 275 on pelkkää ASCII:ta, 204 Windows-1252:ta (cp1252), 148
UTF-8:aa ilman BOMia, 2 UTF-8:aa BOMin kanssa ja 2 sekoitettuja
(`tputilv2/aakjarjws.cpp`, `tputilv2/aakjarjws2.cpp`). UTF-8-tiedostot ovat
pääosin `tputilv2/`- ja `dbboxm/`-hakemistoissa. Hakemistokohtainen jakauma:
`inventaario.md`. [todennettu: `tyokalut/inventaario.py`]

Of 631 source files, 275 are pure ASCII, 204 Windows-1252 (cp1252), 148 UTF-8
without BOM, 2 UTF-8 with BOM and 2 mixed (`tputilv2/aakjarjws.cpp`,
`tputilv2/aakjarjws2.cpp`). The UTF-8 files are mostly in `tputilv2/` and
`dbboxm/`. Distribution per directory: `inventaario.md`. [verified:
`tyokalut/inventaario.py`]

Sekoitetuissa tiedostoissa koodi ja merkkivakiot (`L'É'` jne.) ovat cp1252:ta ja
oikein, mutta kevään 2026 kommentoinnissa lisätyt kommentit ovat UTF-8:aa. Kääntäjä
ei välitä kommenteista, mutta editori näyttää aina osan tiedostosta väärin, ja
tallennus väärällä merkistöllä rikkoo koodin merkkivakiot. [todennettu: tavut]

In the mixed files the code and character constants (`L'É'` etc.) are cp1252 and
correct, but the comments added in the spring 2026 commenting pass are UTF-8. The
compiler ignores comments, but an editor always shows part of the file wrongly,
and saving with the wrong encoding breaks the code's character constants.
[verified: bytes]

## Miten kääntäjät lukevat tiedostot / How the compilers read the files

Järjestelmän ANSI-koodisivu tällä koneella on 1252. GUI-ohjelmat käännetään
**klassisella `bcc32`-kääntäjällä** (ei Clang-pohjaisella `bcc32c`:llä), mikä näkyy
käännöslokissa (`RADStudio10/build-logs/*.log`: "bcc32 command line").

The system ANSI code page on this machine is 1252. The GUI programs are built with
the **classic `bcc32` compiler** (not the Clang-based `bcc32c`), as the build log
shows (`RADStudio10/build-logs/*.log`: "bcc32 command line").

*Korjattu erässä C-5 (2026-11-25). Aiempi versio väitti bcc32:n lukevan BOMittoman
UTF-8:n oikein; väite oli väärä. Yksityiskohdat ja todisteet: `kaantajaerot.md` luku 5. /
Corrected in batch C-5. The earlier version claimed bcc32 reads UTF-8 without a BOM
correctly; that was wrong. Details: `kaantajaerot.md` section 5.*

| Tiedoston merkistö / File encoding | MSVC (konsoli / console) | bcc32 (GUI) |
|---|---|---|
| cp1252 | oikein / correct | oikein / correct |
| UTF-8 ilman BOMia / without BOM | **väärin / wrong**: `ä` → `Ã¤` | **väärin / wrong**: `ä` → `Ã¤` (C-5) |
| UTF-8 BOMilla / with BOM | oikein / correct | oikein / correct (C-5, Q7) |

Miten todennettu / How verified:

- **MSVC:** testiohjelma, jossa `L"äö"` ja `"äö"` tallennettuna kolmella
  merkistöllä, käännettynä `cl /J`:llä ja ajettuna. UTF-8 ilman BOMia tuotti
  merkit `00C3 00A4 00C3 00B6`, muut `00E4 00F6`. [todennettu]
- **bcc32 (C-5):** `bcc32.exe` toimii komentoriviltä. Sama koeohjelma kolmella
  merkistöllä tuotti täsmälleen samat tavut kuin MSVC: BOMiton UTF-8 väärin, BOM ja
  cp1252 oikein, myös merkkivakioissa ja sisällytetyissä otsikoissa. Aiempi
  todiste oli väärin tulkittu: `Tp/TpLaitteet.cpp:2581` on `#ifdef _CONSOLE`
  -lohkossa, eikä bcc32 käännä sitä; GUI:n oikea teksti tulee cp1252-tiedostosta
  `cbTp/UnitEmiTag.cpp:168`. Toimitetuissa GUI-ohjelmissa on BOMittomien
  UTF-8-tiedostojen tekstit rikkinäisinä. [todennettu]

- **MSVC:** a test program with `L"äö"` and `"äö"` saved in three encodings,
  compiled with `cl /J` and run. UTF-8 without BOM produced `00C3 00A4 00C3 00B6`,
  the others `00E4 00F6`. [verified]
- **bcc32 (C-5):** `bcc32.exe` runs from the command line. The same probe gave
  exactly the same bytes as MSVC. The earlier evidence was misattributed:
  `Tp/TpLaitteet.cpp:2581` is inside `#ifdef _CONSOLE` and not compiled by bcc32; the
  correct GUI text comes from the cp1252 file `cbTp/UnitEmiTag.cpp:168`. The shipped
  GUI programs contain the UTF-8 texts broken. [verified]

Johtopäätös: kumpikin kääntäjä lukee BOMittoman tiedoston käännöskoneen
ANSI-koodisivuna (tällä koneella 1252) ja BOMillisen oikein. BOMittomat
UTF-8-tiedostot, joissa on ei-ASCII-merkkijonoja, ovat siis väärin **kaikissa**
ohjelmissa, ja BOMin lisääminen niihin korjaisi molemmat ohjelmaryhmät ilman
käännösasetusten muutosta. Sellainen muutos on silti oma, erikseen testattava
työnsä (H-004, H-005).

Conclusion: both compilers read a file without a BOM as the build host's ANSI code
page (1252 here) and a file with a BOM correctly. UTF-8 files without a BOM that
contain non-ASCII literals are therefore wrong in **all** programs, and adding a BOM
would fix both program groups without changing build settings. Such a change is still
separate work to be tested on its own (H-004, H-005).

## Ohjelman tekstejä koskevat viat / Defects in program text

Skripti `tyokalut/utf8_literaalit.py` listaa UTF-8-tiedostojen ei-ASCII-merkkijonot,
jotka eivät ole kommenteissa. Skriptin 2026-11-24 tulos (3 kohtaa) oli vajaa:
säännöllinen lauseke hylkäsi kirjaimen `n`, ja skripti tulosti vain kolme osumaa
tiedostoa kohti. Korjattu C-5:ssä; tulos 2026-11-25: **36 merkkijonoa** kolmessa
tiedostossa (`Hk/HkAjat.cpp` 3, `Juk/vajat.cpp` 4, `Tp/TpLaitteet.cpp` 29), joista 34
käännetään johonkin ohjelmaan. Ohjelmakohtainen taulukko: `kaantajaerot.md` luku 5.

The script `tyokalut/utf8_literaalit.py` lists non-ASCII string literals outside
comments in UTF-8 files. Its 2026-11-24 result (3 places) was incomplete: the regex
excluded the letter `n` and only three hits per file were printed. Fixed in C-5;
result on 2026-11-25: **36 literals** in three files, 34 of them compiled into some
program. Per-program table: `kaantajaerot.md` section 5.

| Paikka / Location | Teksti / Text | Vaikutus / Effect |
|---|---|---|
| `Hk/HkAjat.cpp:191`, `:234`, `:235` | esim. / e.g. `L"AIKATAULUKKO T�YSI"` (U+FFFD) | Rikki HK-ohjelmissa kääntäjästä riippumatta / broken in HK programs with any compiler |
| `Juk/vajat.cpp:155`, `:191`, `:193` | esim. / e.g. `"AIKATAULUKKO T�YSI"` (U+FFFD) | Rikki viestiohjelmissa kääntäjästä riippumatta / broken in relay programs with any compiler |
| `Juk/vajat.cpp:417` | `L"…Lähde…"` | Rikki ViestiWinissä / broken in ViestiWin |
| `Tp/TpLaitteet.cpp` (29 kpl, esim. / e.g. `:1548`, `:2581`) | esim. / e.g. `L"Muisti ei riitä sanomapuskureille"` | Korjattu PR #45:ssä (escape-merkintä, ks. alla). Aiemmin rikki kaikissa ohjelmissa, joihin rivi käännetään (GUI ja konsoli) / fixed in PR #45 (escapes, see below); earlier broken in every program the line is compiled into |

U+FFFD-merkit syntyivät commitissa `5a65c64`, kun tiedosto muunnettiin UTF-8:ksi
ja alkuperäiset cp1252-merkit korvautuivat. Alkuperäiset tekstit ovat commitissa
`50db2f8`. Samoissa tiedostoissa on myös kommentoituja tekstejä, joissa on U+FFFD
(yhteensä noin 37 riviä). Vika on kirjattu erikseen: `issue-drafts/04`.

The U+FFFD characters were introduced in commit `5a65c64`, when the file was
converted to UTF-8 and the original cp1252 characters were replaced. The original
texts are in commit `50db2f8`. The same files also have commented-out text with
U+FFFD (about 37 lines in total). The defect is recorded separately:
`issue-drafts/04`.

## Muunnos 2026-12-20 / The conversion of 2026-12-20

Muunnos tehtiin työkalulla `tyokalut/merkistot.py` kolmessa vaiheessa, kukin omana
commitinaan:

1. **Escape-jaksot** (`escapet`): 14 tiedostossa oli merkkijonoissa DOS-koodisivun tavuja
   0x80–0x9F, joista viittä (81, 8D, 8F, 90, 9D) ei ole cp1252:ssa lainkaan. Ne kirjoitettiin
   muotoon `\xNN`; tiedostot pysyivät cp1252:na ja käännetty tavu samana. Lisäksi
   `tputilv2/drawlines.cpp`:n kaksi viivanpiirtomerkkijonoa käsin.
2. **Muunnos** (`muunna`): 654 tiedostoa. 308 ASCII- ja 148 UTF-8-tiedostoon lisättiin vain
   BOM; 198 cp1252- tai sekatiedostoa koodattiin uudelleen (3874 riviä). Kommenttien
   DOS-kirjaimet (35 riviä, esim. `lis<84>ys`) luettiin kirjaimina (`lisäys`).
3. **H-004:n tekstit** palautettiin revisiosta `50db2f8` (37 riviä tiedostoissa `Hk/HkAjat.cpp`
   ja `Juk/vajat.cpp`).

The conversion was done with `tyokalut/merkistot.py` in three steps, each its own commit:

1. **Escape sequences** (`escapet`): 14 files had DOS code page bytes 0x80–0x9F in literals,
   five of which (81, 8D, 8F, 90, 9D) do not exist in cp1252 at all. They were written as
   `\xNN`; the files stayed cp1252 and the compiled byte the same. In addition the two
   box-drawing strings of `tputilv2/drawlines.cpp` by hand.
2. **Conversion** (`muunna`): 654 files. 308 ASCII and 148 UTF-8 files only got the BOM; 198
   cp1252 or mixed files were re-encoded (3874 lines). DOS letters in comments (35 lines, e.g.
   `lis<84>ys`) were read as letters (`lisäys`).
3. **The H-004 texts** were restored from revision `50db2f8` (37 lines in `Hk/HkAjat.cpp` and
   `Juk/vajat.cpp`).

Käännettyyn koodiin muunnoksen pitää vaikuttaa vain H-005:n 36 merkkijonossa (29
`Tp/TpLaitteet.cpp`, 4 `Juk/vajat.cpp`, 3 `Hk/HkAjat.cpp`), jotka kääntyvät nyt oikein.
Muunnoksen yhteydessä todennettiin tavutasolla, että kommenttien ulkopuolinen sisältö koodautuu
takaisin alkuperäisiksi cp1252-tavuiksi. Objektivertailu (seuraava luku) kuuluu tehdä
molemmilla kääntäjillä.

Objektivertailu tehtiin PR #127:n katselmoinnissa (Arto Puro-Aho, lähtötilanne `88cc26a2`,
muunnettu `82926011`, sama hakemisto). MSVC v145: 251 objektista 5 eroaa (`TpLaitteet` 3,
`vajat`, `HkAjat`). C++Builder 12 `bcc32`: 405 objektista 6 eroaa (`TpLaitteet` 2, `vajat`,
`HkAjat`, `TpComY`, `xml_put`). Kun lähtötilanteen kolme tiedostoa tallennettiin cp1252:na,
`TpLaitteet` oli sama kuin muunnetussa, ja `vajat` ja `HkAjat` erosivat vain palautetuissa
H-004:n merkeissä. `bcc32`:n `TpComY` ja `xml_put` eroavat paikallisten muuttujien
pinosijainneissa (ja `xml_put` vastaavissa virheenjäljitystiedoissa); käskyt ovat samat. Eron
aiheuttaa muunnos, mutta täsmällistä syytä ei löydetty. Väite "sama koodi" ei siis päde
`bcc32`:lle tavulleen.

Sama vertailu tehtiin 2026-12-26 CI:n kääntäjällä (C++Builder 13, itse ylläpidetty runner,
Build-ajo 51949996044 tilapäisestä haarasta `tmp/bcc32-objektivertailu`): kolme muunnelmaa
käännettiin peräkkäin samassa hakemistossa ja verrattiin työkalulla `vertaa_omf.py`. Tulos on
sama kuin C++Builder 12:lla: 405 objektista 6 eroaa (`TpLaitteet` 2, `vajat`, `HkAjat`,
`TpComY`, `xml_put`). cp1252:na tallennettuun lähtötilanteeseen verrattuna `TpLaitteet` on
identtinen, ja `HkAjat` ja `vajat` eroavat vain datassa (palautetut merkit). `TpComY` ja
`xml_put` eroavat myös siihen verrattuna, ja lähtötilanne ja cp1252-vertailukohta ovat niissä
keskenään samat. `xml_put.cpp`:hen muunnos lisäsi vain BOMin (tiedostossa on yksi ei-ASCII-merkki,
kommentin `→`), ja silti funktion `put_xml_s` pinokehys pieneni 176 tavusta 112:een.
`TpComY`:ssä funktion `kirjaahyvStream` kehys kasvoi 32 tavusta 148:aan. Kummassakin vain
kehyksen koko ja muuttujien paikka muuttuvat; muuttujien järjestys ja käskyt ovat samat.

Syy selvitettiin kääntämällä tiedostot yksinään oikean käännöksen komentorivillä (Build-ajo
51953533540): otsikot ja tiedosto erikseen ennen tai jälkeen muunnoksen, ilman esikäännettyä
otsikkoa (.pch) ja sen kanssa. Kehyksen koko vaihtelee muunnelmasta toiseen (`put_xml_s` 40,
128 tai 176 tavua, `kirjaahyvStream` 72–264 tavua). Se riippuu otsikoiden ja tiedoston
tekstistä ja .pch-tiedoston sisällöstä, vaikka koodi ei muutu: pelkkä kommentin `→` korvaaminen
merkeillä `->` ilman BOMia muutti `put_xml_s`:n kehyksen 176 tavusta 40:een. Ilman .pch:ta
`put_xml_s` käännetään kaikissa muunnelmissa samaksi (40 tavua). Kyse on siis `bcc32`:n
optimoinnin ominaisuudesta, jossa käyttämätöntä pinotilaa varataan syötteen tekstistä
riippuen, eikä merkistömuunnoksen vaikutuksesta koodiin. Ero on vaaraton, ellei funktiossa ole
pinomuistin virhettä; sellaista ei löytynyt kummastakaan funktiosta. `bcc32`-objektivertailussa
pelkästä kehyksen koosta johtuva ero on siksi tunnistettava disassembloimalla, ja vertailu on
puhtain ilman esikäännettyjä otsikoita.

The conversion should affect compiled code only in the 36 literals of H-005 (29 in
`Tp/TpLaitteet.cpp`, 4 in `Juk/vajat.cpp`, 3 in `Hk/HkAjat.cpp`), which now compile correctly.
At conversion time it was verified at byte level that everything outside comments encodes back
to the original cp1252 bytes. The object comparison (next section) is to be done with both
compilers.

The object comparison was done in the review of PR #127 (Arto Puro-Aho, base `88cc26a2`,
converted `82926011`, same folder). MSVC v145: 5 of 251 objects differ (`TpLaitteet` 3, `vajat`,
`HkAjat`). C++Builder 12 `bcc32`: 6 of 405 differ (`TpLaitteet` 2, `vajat`, `HkAjat`, `TpComY`,
`xml_put`). With the three files of the base re-saved as cp1252, `TpLaitteet` matched the
converted build, and `vajat` and `HkAjat` differed only in the restored H-004 characters. With
`bcc32`, `TpComY` and `xml_put` differ in the stack offsets of local variables (and `xml_put` in
the matching debug information); the instructions are the same. The conversion causes the
difference, but the exact trigger was not found. So "the same code" does not hold byte for byte
for `bcc32`.

The same comparison was done on 2026-12-26 with the CI compiler (C++Builder 13, self-hosted
runner, Build run 51949996044 from the temporary branch `tmp/bcc32-objektivertailu`): three
variants were built one after another in the same folder and compared with `vertaa_omf.py`.
The result is the same as with C++Builder 12: 6 of 405 objects differ (`TpLaitteet` 2, `vajat`,
`HkAjat`, `TpComY`, `xml_put`). Against the base re-saved as cp1252, `TpLaitteet` is identical,
and `HkAjat` and `vajat` differ only in data (the restored characters). `TpComY` and `xml_put`
differ against it too, and for them the base and the cp1252 control are equal to each other.
The conversion added only the BOM to `xml_put.cpp` (the file has one non-ASCII character, `→`
in a comment), and still the stack frame of `put_xml_s` shrank from 176 bytes to 112. In
`TpComY` the frame of `kirjaahyvStream` grew from 32 bytes to 148. In both only the frame size
and the position of the variables change; the order of the variables and the instructions are
the same.

The cause was found by compiling the files alone with the command line of the real build (Build
run 51953533540): headers and file separately from before or after the conversion, without a
precompiled header (.pch) and with one. The frame size varies from variant to variant
(`put_xml_s` 40, 128 or 176 bytes, `kirjaahyvStream` 72-264 bytes). It depends on the text of
the headers and the file and on the content of the .pch, although the code does not change:
replacing only the `→` of the comment with `->`, without a BOM, changed the frame of
`put_xml_s` from 176 bytes to 40. Without a .pch, `put_xml_s` compiles the same in every
variant (40 bytes). So this is a property of the `bcc32` optimiser, which reserves unused stack
space depending on the input text, and not an effect of the encoding conversion on the code.
The difference is harmless unless the function has a stack memory defect; none was found in
either function. In a `bcc32` object comparison a difference in the frame size alone must
therefore be recognised by disassembly, and the comparison is cleanest without precompiled
headers.

Avoimeksi jäi / left open:

- Ruotsinkielisissä leveissä merkkijonoissa on DOS-tavuja, jotka näkyvät väärin (esim.
  `HkConsole/HkCons2.cpp:216` `M†l`, `Juk/VIv.cpp:2724` `M\x8FL`; tarkoitus `Mål`, `MÅL`).
  Käytös on ennallaan; korjaus on erillinen muutos. / Swedish wide literals contain DOS bytes
  that display wrong; behaviour unchanged, the fix is a separate change.
- Kapea suoritusmerkistö riippuu edelleen käännöskoneen ANSI-koodisivusta (T-027). BOMillisesta
  tiedostosta kääntäjä muuntaa kapeat merkkijonot tälle koodisivulle, joten julkaisut pitää
  kääntää koneella, jonka ANSI-koodisivu on 1252 (CI:n koneet ovat); esimerkiksi koodisivulla
  1250 merkillä `å` ei ole vastinetta. MSVC:lle suoritusmerkistön voisi kiinnittää valitsimella
  `/execution-charset:windows-1252`; tätä ei ole tehty eikä kokeiltu. / The narrow execution
  character set still depends on the build machine's ANSI code page (T-027). From a file with a
  BOM the compiler converts narrow literals to that code page, so releases must be built on a
  machine whose ANSI code page is 1252 (the CI machines are); on code page 1250, for example,
  `å` has no equivalent. For MSVC the execution character set could be fixed with
  `/execution-charset:windows-1252`; this has not been done or tried.
- Rivinvaihtojen yhtenäistäminen. / Unifying line endings.

## Todennus: muuttiko muutos koodia? / Verification: did a change alter code?

Kommentointi- tai merkistömuutoksen pitää jättää käännetty koodi ennalleen. Se voidaan
todistaa MSVC:llä:

1. Käännä muutosta edeltävä versio: ympäristömuuttuja `CL=/Brepro` ja MSBuild-
   parametri `/p:DebugInformationFormat=None`. Kopioi `.obj`-tiedostot talteen.
2. Tee muutos ja käännä samoin. Kopioi `.obj`-tiedostot.
3. Vertaa: `python -I tyokalut/vertaa_objektit.py <dumpbin.exe> <ennen> <jälkeen>`.
   Skripti ohittaa aikaleiman sekä osiot `.debug$*` ja `.chks64`, joissa on
   lähdetiedoston tarkistussumma ja polkuja. Koodi-, data-, relokaatio- ja
   symbolitietojen pitää olla identtiset.

A commenting or encoding change must leave the compiled code unchanged. This can be
proved with MSVC:

1. Build the version before the change with the environment variable `CL=/Brepro`
   and the MSBuild parameter `/p:DebugInformationFormat=None`. Save the `.obj`
   files.
2. Make the change and build the same way. Save the `.obj` files.
3. Compare: `python -I tyokalut/vertaa_objektit.py <dumpbin.exe> <before> <after>`.
   The script ignores the time stamp and the `.debug$*` and `.chks64` sections,
   which hold the source file checksum and paths. Code, data, relocation and
   symbol information must be identical.

Menettely testattiin 2026-11-24 `tputilv2`-kirjastolla (146 objektia) erillisessä
työpuussa: [todennettu]

The procedure was tested on 2026-11-24 with the `tputilv2` library (146 objects)
in a separate worktree: [verified]

| Muutos / Change | Tulos / Result |
|---|---|
| Ei muutosta, uudelleenkäännös / no change, rebuild | 0 / 146 eroaa / differ |
| 2 kommenttiriviä tiedoston alkuun + kommentti rivin perään / 2 comment lines at top + trailing comment | 0 / 146 eroaa / differ |
| `ct[8] = 0;` → `ct[9] = 0;` (`tputilv2/kello.cpp`) | 1 / 146 eroaa (`kello.obj`) / differs |

Rajoitukset / Limitations:

- `__LINE__`-makroa käyttävissä tiedostoissa rivien lisääminen muuttaa koodia
  oikeasti: `tputilv2/perr.cpp`, `tputilv2/consolesize.cpp`, `tputilv2/initcon.cpp`
  (`PERR`-makro, `include/Console.h:18`). Niihin kommentit vain rivien perään tai
  hyväksytään ero tietoisesti.
- Yllä oleva menettely kattaa MSVC:llä käännettävät tiedostot. GUI-hakemistoille
  (`cbHk/`, `ViestiWin/`, `cbTp/`), jotka käännetään vain C++Builderilla, on C-5:ssä
  tehty vastine: käännä tallennetulla bcc32-komentorivillä (`RADStudio10/build-logs/*.log`,
  tulosteet väliaikaishakemistoon, sama `-H`-asetus molemmilla kerroilla) ja vertaa
  `python -I tyokalut/vertaa_omf.py <ennen> <jälkeen>`. Testattu 10 yksiköllä; ks.
  `kaantajaerot.md` luku 13.1. [todennettu] (Q8 ratkaistu)

- In files using the `__LINE__` macro, adding lines really changes the code:
  `tputilv2/perr.cpp`, `tputilv2/consolesize.cpp`, `tputilv2/initcon.cpp`
  (`PERR` macro, `include/Console.h:18`). Use trailing comments there, or accept
  the difference knowingly.
- The procedure above covers files built with MSVC. For the GUI directories, built
  only with C++Builder, C-5 added an equivalent: build with the recorded bcc32 command
  line (outputs redirected, the same `-H` setting both times) and compare with
  `python -I tyokalut/vertaa_omf.py <before> <after>`. Tested on 10 units; see
  `kaantajaerot.md` section 13.1. [verified] (Q8 resolved)
