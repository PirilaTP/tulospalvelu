# SportIdent-tuki: kehittäjädokumentaatio

Tämä dokumentti kuvaa, miten SportIdent (SI) -tuki on kytketty ohjelmaan. Se on tarkoitettu
ohjelman kehittäjille. Käyttäjille tarkoitetut ohjeet ovat liitteissä
`docs-site/docs/hkkisawin/liite_11._srr-dongle_siac-korttien_ajanotto.md` ja
`liite_12._sportident-korttien_leimantarkastus.md` (HkKisaWin, Liite 11 ja 12) sekä
`docs-site/docs/viestiwin/liite_7._srr-dongle_siac-korttien_ajanotto.md` ja
`liite_6._sportident-korttien_leimantarkastus.md` (ViestiWin, Liite 7 ja 6).

Tunnetut puutteet on kirjattu erikseen tiedostoon `sportident-tunnetut-rajoitukset.md`.

## 1. Kolme tapaa saada SI-dataa

| Tapa | Asetus | Mitä saadaan | Käsittely |
|---|---|---|---|
| **SI-asema (BSM/BS-11)** sarjaportissa, kortti asetetaan asemaan | `SPORTIDENT` (laji `LID_SPORTIDENT`) | Koko kortin sisältö (kaikki leimat) | `lue_SI` → `tulkSI` → `tall_emit` |
| **SRR-dongle** (Air+, radioleimaus) | `SRRLUKIJA[n][=portti]` (laji `LID_SRRLUKIJA`) | Yksittäinen leima kerrallaan (D3-sanoma) | `lue_LUKIJA` → `lue_SRRsanomat` → synteettinen Emit-tietue → `tall_emit` |
| **SI Center REST** (GPRS-modeemit) | `SIGPRS=modeemi`, `SITIME=`, `SIHAKUVALI=`, `SISTARTKOODI=` | Yksittäinen leima kerrallaan, aika pilvipalvelusta | `siVahaku`-säie → `siParsePunch` |

Kaikki kolme päätyvät samaan kilpailijatietueeseen, mutta eri reittiä: asema ja dongle
menevät Emit-lukijan polun (`tall_emit`) kautta kuten Emit-kortti, REST-haku tallentaa
väliaikoja suoraan kilpailijan tietueeseen (`set_tulos`, `setMaali`).

SI-tuki on käytössä vain, jos jokin lukijapaikka on asetettu SI-lajiksi. Jos kilpailun
tunnistinlaji (`badgelaji`) ei ole `I` (SportIdent), `SITunnistinVaroitus`
(`TpLaitteet.cpp`) varoittaa; mitään ei muuteta.

## 2. Moduulit ja vastuut

Puhtaat, laitteesta ja tietokannasta riippumattomat osat ovat omissa käännösyksiköissään,
jotta ne voidaan yksikkötestata (kappale 7). `Tp/TpLaitteet.cpp` hoitaa vain sarjaportin ja
tietoliikenteen.

| Tiedosto | Sisältö |
|---|---|
| `Tp/SITulkinta.h/.cpp` | Kortin tavupuskurin tulkinta (`tulkSI`), aseman ilmoituksen tunnistus (`siTunnistaIlmoitus`), lukusekvenssin päätökset (`siLukuAloita`, `siLukuSeuraava`), SI5 auto-send (`siAutosendAlku`), tuloksen muunto Emit-leimoiksi (`siEmitLeimat`), toistuvat leimat (`siToistoAlkuun`, `siMaaliToistoAlkuun`), badge-numeron siirtoaskel (`siBadgeAskel` ym.) |
| `Tp/SID3Punch.h/.cpp` | SRR/D3-sanoman kehys (`siEtsiSanoma`), kenttien purku (`siPuraD3`), kortin numero (`decodeD3Siid`, `decodeD3SiidSI5`), kaksoisleimojen suodatus (`siToistoLeima`) |
| `Tp/SICenterJson.h/.cpp` | SI Center REST -vastauksen JSON-jäsennys (`parseSIPunches`), leiman merkitys (`siResolvePunch`), korvaussääntö (`siAikaSaaTallentaa`) |
| `Tp/EmitBadge.h/.cpp` | Emit-tietueen 3-tavuisen badge-kentän yhdistäminen (`combineBadge24LE`) |
| `include/sitypes.h` | Legacy-protokollan kortti-structit `SI5tp` ja `SI6tp` |
| `Tp/TpLaitteet.cpp` | Sarjaportin luku: `lue_SI`, `lue_LUKIJA`, `lue_SRRsanomat`, `lue_regnly` |
| `Hk/HkIV.cpp`, `Juk/VIv.cpp` | `tall_emit`-haara SI-datalle, `siVahaku`, `siParsePunch` (yksilökilpailu ja viesti erikseen) |
| `Hk/HkEmit.cpp`, `Juk/VEmit.cpp` | Leimojen tarkistus radan mukaan (toistuvat leimat). SI-säännöt koskevat vain SI-lukijalla luettuja kortteja: `ON_SPORTIDENT_EM(em)` (`emittp.package` = `EMITPKG_SPORTIDENT + r_no`, määritelty `HkDef.h`:ssa ja `VDef.h`:ssa; viestissä `package` asetetaan `Juk/VIv.cpp`:ssä) |
| `com/gethttp.cpp` | `httphaku`: HTTPS-haku Center-rajapinnasta |

**ViestiLuenta:** `Juk/VEmit.cpp` ja `Juk/vajat.cpp` kuuluvat ViestiLuennan projektiin vasta SI-tuen myötä, koska SI-kortin leimojen käsittely (`tall_emit`, `e_maaliaika`, `tarkista`, `vatulkinta`) tarvitsee ne. Vain ajanottoohjelman tarvitsemat osat (ratojen XML-luku, badge-luettelot, `leimat()`-näyttö) on rajattu pois ehdolla `#if !defined(LUENTA)`. ViestiLuennan aiemmin kääntämä koodi ei muutu. Lohko, jonka ehto oli `MAALI && !LUENTA`, on nyt `MAALI`, koska ViestiLuenta käännetään `MAALI`-valitsimella ja käyttää sen funktioita.

**Käännösyksiköiden reunaehdot:** `SITulkinta.cpp`, `SID3Punch.cpp`, `SICenterJson.cpp` ja
`EmitBadge.cpp` eivät saa sisällyttää `tputil.h`:ta (se vetää mukaan `windows.h`:n ja
Borland-pragmat). Siksi `SIResultTp` ja `SIPunchTp` lukitaan `#pragma pack`illa ja
käännösaikaisella `sizeof`/`offsetof`-tarkistuksella: muuten klassinen bcc32 ja testikääntäjä
tulkitsisivat kentät eri tavalla. `SI5tp`/`SI6tp`-kentät ovat `char`-tyyppiä, joten tavut
>= 0x80 luetaan aina apufunktion `ub()` kautta.

## 3. SI-aseman luku (`lue_SI`)

```
lue_regnly → lue_SI
   1. STX-synkronointi, aseman ilmoitus puskurin alkuun
   2. siTunnistaIlmoitus(b, n)  → SIILM_*  (SI5, SI5-EXT, SI9-perhe, SI6, SI6-EXT, SI5 auto-send, D3)
   3. pyyntö asemalle (SI5pyynto, B1, EF lohko 0, E1 lohko 0 ...)
   4. siLukuAloita(&luku, SItype, SIext, &skip): odotettu pituus ja ohitettavat otsikkotavut
   5. lukusilmukka: tavut SIbuf-puskuriin
        – EXT-tilassa tavut talteen sellaisinaan (skip-otsikon jälkeen)
        – legacy-tilassa DLE-koodaus puretaan
        – kun lohko täynnä: siLukuSeuraava → seuraava lohkopyyntö (SIPYY_*)
   6. kun l == luku.datalen: tulkSI(SIbuf, &SIresult, ...) ja tall_emit(...)
```

**Puskurin rajat:** `SIbuf` on 640 tavua. Pisin kortti (SI6-EXT) on 512 tavua. Silmukka
keskeytetään, kun puskuri täyttyy, ja myös 90 kellotikin aikarajalla (~5 s).

**Kortin tyyppi** (`SItype`) määräytyy joko lukukomennosta (SI5, SI6, SI6-EXT) tai SIID:stä
lohkon 0 jälkeen (SI9-perhe):

| SIID / lähde | Kortti | `SItype` |
|---|---|---|
| lukukomento | SI5 | 5 |
| lukukomento, legacy | SI6 | 6 |
| < 1 000 000 EXT-protokollalla | SI6-EXT | 12 |
| 1 000 000 – 1 999 999 | SI9 | 7 |
| 2 000 000 – 3 999 999 | SI8 | 9 |
| 4 000 000 – 5 999 999 | pCard | 10 |
| 6 000 000 – 6 999 999 | tCard | 11 |
| >= 7 000 000 | SI10/SI11/SIAC | 8 |

SI10/SI11:n leimalohkojen määrä (1–4) luetaan lohkon 0 tavusta 22 (leimamäärä).

**Tulkinta (`tulkSI`)** täyttää `SIResultTp`-rakenteen: `badge`, `lukija` (lukuhetki,
`t_time_l`-asteikolla), `start`, `check`, `finish` ja taulukot `cc[66]`/`ct[66]`
(rastikoodit ja leimausajat sekunteina). Huomioitavaa:

- SI tallentaa ajan 12 tunnin tarkkuudella. EXT-kortilla PTD-tavun bitti 0 kertoo
  puolipäivän; legacy-kortilla (SI5/SI6) se päätellään edellisen leiman ajasta.
- EXT-leimalistassa (`tulkExtLeimat`) lisätään 12 h edellistä pienempään aikaan vain, jos aika
  sen jälkeen yltää edelliseen leimaan. Puolenyön yli menevä aika (23:55 → 00:02) jää
  sellaisenaan, koska PTD on jo ratkaissut aamun ja illan ja kutsujat käyttävät kellonaikaa
  modulo 24 h. Aiemmin +12 h lisättiin aina, ja puolenyön jälkeinen leima 00:02:11 näkyi
  muodossa 12:02:11 (korjaus 19.12.2026, yksikkötesti oikealla kortilla 579671).
- Tyhjä leimapaikka on koodi 0 ja aika 0 yhdessä. Aika 0 yksin on oikea aika: 00:00:00 (SI5: 12:00:00).
  `tulkExtLeimat`, SI5-haara ja `siEmitLeimat` pitivät aiemmin pelkkää aikaa 0 tyhjänä, jolloin
  tasan sekunnilla 00:00:00 tehty leima jäi ilman puolenyön korjausta ja nollahetken valintaa ja sen
  väliaika oli väärin (rekisterin havainto H-181, korjaus 20.12.2026; ketjutesti `TulkSITest.cpp`).
- SI5:n aamu/ilta-valinta tehdään lukuhetken perusteella (`tulkSI5Puolipaiva`);
  leimasimen kello saa olla enintään tunnin PC:n edellä.
- Tyhjä aika on 0xEEEE (61166) tai tavu 0xEE; ne muutetaan arvoksi `TMAALI0`.
- EXT-leimalistat päättyvät CN = 0xEE -tietueeseen. Rakenteen kapasiteetti on 65 leimaa.

**Tulos Emit-tietueeksi (`siEmitLeimat`)** laskee ajat suhteessa nollahetkeen: lähtöleima,
sen puuttuessa tarkistus/nollausleima (jos enintään 12 h ennen ensimmäistä leimaa),
muuten ensimmäinen leima. Leimojen perään lisätään maalirivi (koodi 240) ja lukijarivi
(koodi 250). `MAXNLEIMA` on 50, joten kaksi viimeistä paikkaa on varattu näille.

**Ennakko (`siEnnakko`)** muuttaa nollahetkeen suhteutetut leimat ajoiksi kilpailijan lähdöstä:
väliaika = `ctrltime` − ennakko. HK:n `haeennakko` (`Hk/HkEmit.cpp`) laski ennakon lukuhetkestä
(`em->time`, kymmenyksiä) ja lukijarivin ajasta (`ctrltime`, kokonaissekunteja, katkaistu
kymmenyksistä). Kummankin termin erillinen katkaisu hävitti aina täsmälleen yhden sekunnin,
joten kaikki väliajat olivat 1 s liian suuria (viisi oikeaa korttia, SI5–SIAC). `siEnnakko`
(`Tp/SITulkinta.cpp`) lisää lukijarivin kadonneet kymmenykset takaisin ennen ainoaa jakolaskua.
`haeennakko` käyttää sitä vain SportIdent-lukuihin (`ON_SPORTIDENT_EM`); Emit-lukujen laskenta
on ennallaan. Releen `haeennakko` (`Juk/VEmit.cpp`) pyöristää `+9`-termillä alaspäin, on
aritmeettisesti tarkka eikä muuttunut.

## 4. SRR-dongle ja D3-sanomat

`lue_LUKIJA` ohjaa SRR-paikan puskurin `lue_SRRsanomat`-funktiolle. Sanoman kehys on

```
[FF] 02 <cmd> <dlen> <data[dlen]> <crc_hi> <crc_lo> 03
```

`siEtsiSanoma` palauttaa `SISAN_KESKEN` (odota), `SISAN_OHITA` (pudota yksi tavu ja yritä
uudelleen, näin virheellinen sanoma ei jumita lukijaa) tai `SISAN_OK`. D3-sanoman CRC:tä ei
tarkisteta (ks. tunnetut rajoitukset). EXT-protokollan korttiluvussa (`lue_SI`) kehykset
tarkistetaan `siTarkistaKehykset`-funktiolla (STX, ETX, CRC, `siCrc16`): luenta kerää
kaikki tavut puskuriin `SIraw`, odottaa viimeisen kehyksen CRC:n ja ETX:n ja hylkää
virheellisen luvun ennen `tulkSI`-kutsua. Hylkäyksestä näytetään `writeerror_w`-ilmoitus
(vain OK, 4 s) ja syy kirjataan lokiin.

D3-sanoman data on `CN1 CN0 SI3 SI2 SI1 SI0 TD TH TL TSS [MEM...]`. `siPuraD3` purkaa
kentät ja `decodeD3SiidSI5` päättelee kortin numeron:

- 24-bittinen luku >= 500 000 on SI6/SI9/SIAC:n SIID sellaisenaan.
- Alle 500 000 on SI5: `sn2 < 2` → `sn1sn0`, muuten `sn2*100000 + sn1sn0` (sama kuin `tulkSI`:n
  SI5-haara). SRR-vastaanotin välittää myös SI5-kortin kontaktileimauksen.

Sama leima voi tulla useita kertoja (useita vastaanottimia). `siToistoLeima` hylkää
leiman, jos sama kortti on leimannut samalla rastilla alle 3 s sitten samalta lukijalta.

Leimasta rakennetaan synteettinen Emit-muotoinen tietue (`r12`), jotta `tall_emit` voi
käsitellä sen kuten oikean Emit-kortin. `combineBadge24LE` pitää badge-numeron koodauksen
ja purun yhdenmukaisena (`Tests/EmitBadgeTest.cpp`).

## 5. SI Center REST -haku

Asetukset luetaan `HkInit.cpp`:ssä/`VInit.cpp`:ssä ja tallennetaan rakenteeseen
`siParam` (`Hk/HkDef.h`):

| Asetus | Merkitys |
|---|---|
| `SIGPRS=modeemi` | modeemin sarjanumero(t) pilkuin eroteltuna, ilman välilyöntejä; saman tiedoston rivit täydentävät toisiaan, yhteensä enintään 255 merkkiä (`siParam.sigprs[256]`, `siLisaaModeemit`); poisjääneistä varoitetaan |
| `SIUSER=tunnus` | SI Center -haun `user`-parametri (valinnainen, `SIGPRS`:n kanssa tai yksin) |
| `SITIME=aika` | "after"-aika (ms, paikallinen aika); oletus kuluvan päivän alku |
| `SIHAKUVALI=n` | hakuväli sekunneissa (vähintään 1) |
| `SISTARTKOODI=koodi` | lähtörastin koodi: tyypin "Unknown" leima voi olla lähtö |
| (isäntänimi) | `siParam.sihost`, haku portista 443 (HTTPS) |

`siCenterHaku` käynnistää haun: konsoliohjelmissa ja ViestiWinissä `tausta()`-säikeestä, HkKisaWinissä
`LukumaaratTh`-säikeestä (`cbHk/WinHk.cpp`), koska HkKisaWin ei käynnistä `tausta()`-säiettä.
`siVahaku` (oma säie, käynnistetään `_beginthread`illa) hakee leimat `httphaku`-funktiolla.
Pyynnön polun muodostaa `siPunchPolku` (`Tp/SICenterJson.cpp`, yksikkötestattu): `modem` (`SIGPRS`)
kirjoitetaan sellaisenaan, `user` (`SIUSER`) prosenttikoodataan UTF-8:na. `SIGPRS`-arvo muunnetaan asetusten
luvussa isoiksi kirjaimiksi, `SIUSER` säilyttää kirjainkoon.

Kohdistin (`afterId`) tallennetaan tiedostoon `sicenter.sta` (päivä ja haun asetukset mukana,
`siTilaMuodosta`/`siTilaLue`), joten uudelleenkäynnistys ei hae päivää uudelleen. `httphaku` palauttaa
HTTP-tilakoodin, ja vain 200 käsitellään. Virheilmoitus näytetään katkon alussa ja lopussa (`siVirheIlmoitus`).
Ensimmäisen haun jälkeen kysely tehdään viimeisimmän leiman tunnisteen (`afterId`)
jälkeen. Vastaus puretaan `parseSIPunches`illa ja jokainen leima käsitellään
`siParsePunch`illa:

1. badge → kilpailija, kilpailijan rata ja sarja
2. `siResolvePunch(type, code, sistartkoodi, isFinishCode, va_koodi, valuku)` päättää, onko
   leima lähtö, maali vai väliaika (indeksi >= 1) vai tuntematon
3. `siAikaSaaTallentaa(ed, tm, uusinaika)`: väliaika tai maali tallennetaan vain tyhjään
   paikkaan, tai jos aika on `uusinaika`n sisällä entisestä. Näin viivästynyt GPRS-leima ei
   korvaa valokennon tai käsin korjattua aikaa. Lähtöleima korvaa lähtöajan aina.

Väliaikapisteen numero haetaan `Sarjat[].va_koodi`-listasta, ei radan rastilistasta.
`siParsePunch` on kirjoitettu erikseen yksilökilpailulle (`HkIV.cpp`) ja viestille
(`VIv.cpp`).

## 6. Badge-numeron siirtoaskel

Kun sama kortti käytetään uudelleen (esim. viestin useat osuudet), ohjelma tallentaa
numeron muodossa `numero + n * askel`. Emit-numerot ovat alle miljoonan, joten askel on
1 000 000. SportIdent-numerot ulottuvat lähes kymmeneen miljoonaan, joten siirretty
numero voisi osua toisen oikean kortin numeroon. Siksi SI-kilpailussa (`badgelaji = 'I'`)
askel on 10 000 000 (`siBadgeAskel`). Muut apufunktiot:

- `siNaytettavaBadge`: näyttää kortin oman numeron, jos siirretty numero ei mahdu kenttään
- `siMaxSiirrot`: pitää `badge + n*askel` alle 2 000 000 000:n (`INT32`-ylivuoto)
- `siViallinenEmit200`: koodi 200 on Emit-kortin "viallinen kortti", mutta SI-kilpailussa
  oikea SI5-kortin numero

## 7. Testit

Puhtaat moduulit testataan doctest-kehyksellä (`Tests/`, ks. `Tests/README.md`):

| Testi | Kohde |
|---|---|
| `TulkSITest.cpp` | `tulkSI`, `siEmitLeimat`, `siEnnakko`, `siLuku*`, badge-askel, toistuvat leimat, puolenyön ylitys (kortit 579671 ja 229401); ketjutesti kortti - leimat - ennakko - väliaika kaikilla korttityypeillä tunnetuista ajoista, kaksi oikeaa korttia (1009090, 2170603), leima 00:00:00 |
| `SID3PunchTest.cpp` | D3-purku, kehyksen haku, kaksoisleimat |
| `SICenterJsonTest.cpp` | JSON-jäsennys, `siResolvePunch`, `siAikaSaaTallentaa`, `siPunchPolku` |
| `EmitBadgeTest.cpp` | badge-numeron yhdistäminen |

Ajo: `Tests/run.sh` (g++, CI:n `unit-tests-gcc`) tai `VS/Tests/TpTest.sln` (MSVC).
Sarjaporttia, `lue_SI`-silmukkaa ja `siParsePunch`ia ei testata automaattisesti, vaan ne
vaativat oikean aseman tai Center-yhteyden.

GUI-testi ilman lukijaa (tiedostotuonti, toistuvat leimat): `tests/sportident_gui/README.md`.

**Releen keskiyötesti** (`TPsource/V52/Tests/relay_midnight/`, käsin ajettava): 12 releen
Emit-tapausta, joissa lähtö on 23:40 ja kortit luetaan keskiyön jälkeen. Välisekuntien ja
osuusaikojen pitää olla samat kuin päiväajossa. ViestiWinillä (PR #45) kaikki 12 korttia
antoivat täsmälleen odotetut välisekunnit (`check_form_values.py`: 12/12). Ajo-ohje on
kansion `README.txt`:ssä. Aineisto on synteettistä, eikä sitä ajeta CI:ssä.

## 8. Uuden korttityypin tai laitteen lisääminen

1. Selvitä SIID-alue ja lukuprotokolla. Lisää alue tämän dokumentin taulukkoon.
2. `siLukuSeuraava`: päätä `SItype` ja `datalen` SIID:stä; lisää tarvittaessa
   `SIPYY_*`-vakio ja vastaava lohkopyyntö `lue_SI`:ssä.
3. `tulkSI`: uusi `case`. Käytä `tulkExtOtsikko` ja `tulkExtLeimat` (alkukohta, askel,
   yläraja), jos kortti noudattaa EXT-protokollan asettelua.
4. Lisää testi `Tests/TulkSITest.cpp`:iin oikealla tallennetulla korttidatalla.
5. Jos `SIdatalen`-taulukko (`SITulkinta.cpp`) ei kata uutta `SItype`-arvoa, laajenna se.
