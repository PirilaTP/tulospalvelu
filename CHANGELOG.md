# Changelog

Muutoshistoria pääkehityshaaraan (main) tehdyistä committeista, uusin ensin.

| Pvm | # | Muutos |
| 2026-12-26 | #127 | Kaikki ohjelmat: ä-, ö- ja å-kirjaimet näkyvät oikein ilmoituksissa, valikoissa ja lokiteksteissä, jotka aiemmin näkyivät muodossa "Ã¤" tai "�" (esim. ajanottolaitteiden viestit ja ajanlaskennan kehotteet; H-004, H-005). Lähdetiedostot ovat nyt UTF-8:aa BOM-merkillä, ja CI tarkistaa merkistön |
| 2026-12-15 | #45 | SportIdent-korttien luku HkKisaWinissä, ViestiWinissä ja konsoliohjelmissa: SRR-dongle (Air+-radioleimaus, SIAC) ja SI-asemat (SI5, SI6, SI8, SI9, SI10/SI11, pCard, tCard; vanha ja EXT-protokolla), SportIdent Center -kysely (SIGPRS), kortin numeron siirtoaskel 10 000 000 (badgelaji I), toistuvien leimojen ja 12 tunnin kierron käsittely, EXT-protokollan korttiluvun kehysten STX/ETX/CRC-tarkistus (virheellinen luku hylätään ja siitä näytetään ilmoitus), gethttp.cpp: HTTPS-haku lopettaa lukemisen kun puskuri täyttyy ja palauttaa katkaisutiedon ja HTTP-tilakoodin (vaikuttaa myös olemassa olevaan EMITHTTP-kyselyyn), varoitus jos lukija on määritelty mutta kilpailun tunnistin ei ole SportIdent; käyttöohjeet liitteet 11 ja 12 (HkKisaWin, ViestiWin); yksikkötestit ja CI-työ unit-tests-gcc; TpLaitteet.cpp:n skandit sisältävät merkkijonot kirjoitettu escape-merkinnällä (BOMia ei lisätä, ks. doc/arkkitehtuuri/merkistot.md); 19.12.2026 korjaukset: EXT-kortin puolenyön jälkeiset leimat eivät enää saa +12 h (00:02:11 näkyi muodossa 12:02:11, rekisterin havainto H-182, korjattu), SportIdent-välisekunnit eivät ole enää 1 s liian suuria (`siEnnakko`, HK; releen laskenta jo tarkka; rekisterin havainto H-183, korjattu), EMITHTTP-haun katkaisu kirjataan lokiin, `lue_SI`:n käyttämättömät muuttujat poistettu; uusi käsin ajettava releen keskiyötesti `Tests/relay_midnight` (12/12 tarkkaa); 20.12.2026: SportIdent-leima tasan kello 00:00:00 (SI5: 12:00:00) tulkittiin tyhjäksi paikaksi, joten sen väliaika oli väärin (rekisterin havainto H-181, korjattu); uusi ketjutesti kortti - leimat - ennakko - väliaika kaikilla korttityypeillä, kaksi oikeaa korttia; Emit-lomakkeen edellisen koodin haku pysähtyy kortin ensimmäiseen koodiin (HkKisaWin ja ViestiWin); 21.12.2026: SI-aseman maalimoodin maalikenttä kelpaa maaliaikana ja maalirastin leimana, kun radalla on maalirasti ja maalilaji on suurempi kuin 1 (`e_maaliaika` ja `tarkista`, HK ja viesti); tyhjentämättömän kortin vanha maalikentän aika jätetään pois; ydintestit si-finish-field-* ja päivitetyt ohjeet (liitteet 12 ja 6, luku 13.2); luentanäkymä (HkKisaWin ja ViestiWin) näyttää maalikentän rivillä radan maalirastin leimasinkoodin (esim. 100), kun rivi tulkitaan maalirastiksi (`emitNaytaKoodi`), ja emit-tietue (EMIT1.DAT) tallentaa rivin koodiksi maalirastin leimasinkoodin, kun kortti liitetään kilpailijaan (`emitMaaliKoodiRadalle`); 22.12.2026: uusi asetus `SIAIKARAJA=s` (SportIdent-kortin luvun aikaraja sekunteina, oletus 5 s, 1-60 s; aiemmin kiinteä noin 4,9 s); SportIdent-kortin toistuvan luvun tunnistus vertaa kaikkien rivien koodeja, joten myös lukijakoodien alueen koodilla (esim. lisäleimaus) tehty uusi leima tunnistetaan uudeksi luvuksi (`siSamaLeimalista`) Leimantarkastus ei enää kirjoita muistialueensa yli, kun radalla on enimmäismäärä kohtia (HK 48, viesti 50; H-184).; 30.12.2026: ViestiWinin sisäänluenta: huomautus nollaamattomasta SportIdent-kortista (valikko Valinnat ja `IKKUNAT.XML`: `EiHuomautaNollaamattomasta`), ei varoitusta korttiin mahtumattomista leimoista, ennen kilpailijan valintaa luettu kortti jää odottamaan, ilman valittua kilpailijaa ei tallenneta (aiemmin koodi kirjoitettiin tietueeseen 0), perutun SportIdent-kortin voi lukea uudelleen ja Esc peruu kaikista kentistä |
| 2026-12-14 | #95 | HkKisaWin, ViestiWin ja konsoliohjelmat: kun ensimmäiseltä Emit-kortilta puuttuu rasteja, puuttuvat voidaan täydentää kilpailijan tai osuuden toiselta kortilta; odotus säilyy uudelleenkäynnistyksen yli ja hylkäysraportti odottaa ratkaisua. HkKisaWin- ja HkMaali-ohjelmissa hylkäysesityksen leimaustulosteeseen tulee syyselitys (viestiohjelmissa ei). Kaavake *Tarkastuksen tulos* näyttää kysymyksen ajan tekstin *Odota hetki* ja odotuksen ajan kehotuksen lukea toinen kortti. Kaavakkeen tallennettu virhenäytön kesto palautetaan nyt oikein. Odotuksen päättyessä pidätetty raportti tulostuu ilman uutta korttia |
| 2026-12-14 | #121 | HkKisaWin: *Tallenna ikkunat* tallentaa myös kaavakkeet *Henkilötietokanta* (näytettävine sarakkeineen), *Tarkastusmerkintöjen kirjaus* ja *Kilpailijatiedot*; ilmoittautumiskaavake ei enää avaudu uudelleen ilman kilpailijaluetteloa. Korjattu: nuolinäppäin tai kaksoisnapsautus tyhjässä henkilötietokantaluettelossa aiheutti *Access violation* -virheen; vaiheen ulkopuolisten sarjojen vakantit lisättiin henkilötietokantaan |
| 2026-12-13 | #123 | HkKisaWin: csv-vientiin valinta *Kirjoita vakantit* (oletuksena ruksattu); ilman ruksia jätetään pois kilpailijat, jotka ovat vakantteja kaikissa siirrettävissä vaiheissa |
| 2026-11-20 | #88 | emiTag-aseman koodi asetetaan automaattisesti käynnistyksessä (cfg SETECUCODE, SETECUCODEy) ja samalla asemalle asetetaan tietokoneen kellonaika; tulos pääikkunan viestikentässä |
| 2026-10-02 | #82 | Osanottajat: valinnaiset Ennätys- ja Tavoite-sarakkeet (Kentät-valikko), vaihekohtaiset, oletuksena piilossa; muokattavissa F9-tilassa; lajittelu ennätyksen tai tavoitteen mukaan (puuttuvat viimeisiksi) |
| 2026-10-12 | — | HkKisaWin: emit-väliaikatuloste: Rata-sarake näytetään vain, jos sarjan kilpailijat kiertävät eri ratoja (aiemmin aina, kun sarjan nimi ei ollut radan nimi). Muutos koskee myös vanhaa (ei-responsiivista) html- ja tekstitulostetta |
| 2026-10-02 | — | HkKisaWin: lähtöluettelo myös mobiili-HTML:nä (responsiivinen: sarakeluokat ja -leveydet, seura nimen alle kapealla näytöllä, ei sarjalinkkejä); Näytä heti ei enää avaa vanhaa tiedostoa, jos tulostus estettiin virheilmoituksella |
| 2026-09-29 | — | HkKisaWin: responsiivinen html-tulostetila (css-muotoilu *Responsiivinen*, mobiilitulosteen oletus): viewport, utf-8, sarakekohtaiset css-luokat, kapealla näytöllä toissijaiset sarakkeet piiloon ja seura nimen alle, vieritettävät väliaikataulukot, ei sarjalinkkejä eikä riviraidoitusta, pääsivu framesetin tilalle, html-merkkien koodaus |
| 2026-09-21 | #70 | Joukkuetiedot: Peruuta toistuvien lisäysten tilassa jättää muokkaustilan päälle |
| 2026-09-20 | #70 | Joukkuetiedot: Salli muokkaus piilotetaan muokkaustilassa; pois muokkaustilasta Tallenna, Peruuta tai Sulje |
| 2026-09-21 | #68 | Kilpailijatiedot: epäonnistunut Tallenna jättää muokkaustilan päälle, jotta virheen voi korjata heti |
| 2026-09-20 | #66 | Maastossa (ViestiWin): listalla vain emit ja merkitty lähtöaika; suljettu aiempi osuus ei riitä ilman lähtöaikaa |
| 2026-09-20 | #66 | Maastossa (ViestiWin): ääkköset seuran, sarjan ja väliaikaotsikoiden näytössä (Seura/Sarjanimi/MbsToWcs) |
| 2026-09-19 | #68 | Kilpailijatiedot: Peruuta muutokset poistaa muokkaustilan ja palauttaa haku- ja katselutilan |
| 2026-09-19 | — | Kilpailijatiedot: Salli muokkaus piilotetaan muokkaustilassa; pois muokkauksesta Tallenna, Peruuta tai Sulje |
| 2026-09-19 | #66 | Maastossa: sarjan valuku määrää väliaikasarakkeet (ei kilpailun globaali valuku); statusselitteet yhteiseen tark_selite-funktioon (Osanottajat + Maastossa) |
| 2026-09-18 | #66 | Maastossa olevat kilpailijat: Osanottajat-valikkoon taulukko ilman maaliaikaa olevista (lähtöpaikka, lähtöaika, käytössä olevat väliajat); HkKisaWin ja ViestiWin |
| 2026-09-18 | #67 | Kilpailijatiedot: sulku muokkaustilassa kysyy *Tallennetaanko muutokset?* ja palauttaa haku- ja katselutilan, jotta seuraava avaus ei jää muokattavaksi |
| 2026-07-28 | #50 | Ratatietoja: kartan kulmapisteiden muokkaus merkitsee nyt muutokset tallentamattomiksi — EdtMapLeft/Top/Right/Bottom- ja EdtScale-kentillä ei ollut OnChange-käsittelijää, joten pelkkien karttakalibrointitietojen muokkaus ei merkinnyt tietoja muuttuneiksi (rataMuutoksia). Tämä saattoi johtaa siihen, että käyttäjä sulki Ratatiedot-ikkunan ja muutokset katosivat tallentamatta ilman varoitusta. Korjattu lisäämällä yhteinen käsittelijä kaikille viidelle kentälle; koskee sekä HkKisaWiniä että ViestiWiniä, koska UnitRadat.cpp/h/dfm on jaettu koodi. |
| 2026-07-26 | #47 | 253 and 254 reader code fix — Emit-lukijakoodien 253 ja 254 käsittelyn korjaus relay-puolella |
| 2026-07-16 | — | Build & layout changes to Relay — Zebra-lukijatuki puuttui viestipuolelta; tulostuksen layout-muutoksia |
| 2026-07-16 | #43 | 42 support for zebra fx9600 rfid reader — Zebra FX9600 RFID-lukijatuki |
| 2026-07-16 | #40 | Show competitor number instead of OK text on accepted punch-check result — Näytetään kilpailijanumero "OK"-tekstin sijaan hyväksytyssä leimantarkistuksessa |
| 2026-07-13 | #41 | Fix cbHk/UnitSarja — Korjaus cbHk/UnitSarja.cpp:hen |
| 2026-06-28 | #34 | Fix badge registration for new relay team — Korjattu emit-badgen rekisteröinti uudelle viestijoukkueelle |
| 2026-06-26 | #29 | Fix piikkikuvio sequence numbering and red-marking for partio courses — Piikkikuvion juokseva numerointi ja punainen merkintä partioradoilla korjattu |
| 2026-06-26 | #25 | HenkHaku: fix sort order and Unicode search inconsistency — Henkilöhaun lajittelu ja Unicode-hakuepäjohdonmukaisuus korjattu |
| 2026-06-26 | #23 | print EI LÄHTIJÖITÄ for every empty start minute — "EI LÄHTIJÖITÄ" tulostetaan jokaiselle tyhjälle lähtöminuutille |
| 2026-06-24 | #31 | automatic file printing in viestiwin — Viestikisassa automaattinen tulostus HTML-muotoon; korjattu oletustila ja lisätty Sulje-painike |
| 2026-06-17 | — | Add optional free-text field (Lisäteksti) to start list and result printouts — Valinnainen vapaa tekstikenttä lähtö- ja tuloslistoihin |
| 2026-06-07 | #21 | fix: reading back split configurations — Korjattu CSV-tuonti (Luetekstitiedostosta1Click): kenttämäärän tarkistus ja lohkon offset olivat väärin, minkä takia kaikki rivit hylättiin ääneti |
| 2026-06-07 | #19 | Fix/pakotalaikaraja comparison — PAKOTALAIKARAJA-vertailu oli >= eikä <=, jolloin pakotettu lähtöaika tallentui vain kun ero ylitti rajan eikä kun se oli rajan sisällä |
| 2026-05-25 | #17 | UnitGAZ.dfm resize — Yhteydet-välilehden ruudukko ja painike venyvät nyt ikkunan koon mukaan |
| 2026-05-19 | #15 | wcstok ISO C11 — wcstok-kutsut päivitetty ISO C11 -muotoon (3-argumentti + ctx) koko koodikannassa; yhteensopivuusmakro bcc32:lle |
| 2026-05-14 | #13 | VInit.cpp: revert korostus.lst to hardcoded name — korostus.lst-nimi palautettu kovakoodatuksi |
| 2026-05-12 | — | CI: add manual console binary package workflow — manuaalinen konsoliversion paketointi CI:hin |
| 2026-05-13 | #12 | fix/getversionex-deprecated — Poistettu vanhentunut GetVersionEx Windows API -kutsu |
| 2026-05-13 | #11 | update_build_version_to_5.22 — HK:n versio päivitetty 5.22:een |
| 2026-05-12 | #10 | rsync_docs — Dokumentaatio: rsync-pohjainen automaattinen tulosten siirto palvelimelle |
| 2026-05-12 | #9 | fix/partio-readout-dialog — Korjattu leimantarkistuskaavake partiokisoissa |
| 2026-05-09 | #7 | korostus-file-with-paiva-number — korostus.lst nimetään päivämäärän mukaan (korostus1.lst, korostus2.lst ...) kun kilpailupäiviä on useita |
| 2026-05-11 | — | Update HkIV.cpp |
| 2026-05-10 | #6 | start-time-from-rfid-over-raspi — Lähtöaika tallennetaan RFID-lukijalta kun käytetään PAKOTALAIKA + LÄHDEPISTEET L-parametrilla |
| 2026-05-09 | #8 | fix/consolsize-error-87 — Korjattu konsoli-ikkunan koon asetus (Windows virhekoodi 87) |
| 2026-05-09 | — | Save start time — Lähtöajan tallennus |
| 2026-05-09 | — | Revert HkCom32.cpp: remove lahdepistehaku block from tark_aika |
| 2026-05-08 | — | haelahdepiste + tark_aika — haelahdepiste-funktion linkitys TU-moduulien välille ja tark_aika-integraatio |
| 2026-04-20 | #5 | docs-import — Olemassa oleva dokumentaatio tuotu repositorioon |
| 2026-04-20 | — | Remove orphaned VTulostus_1.cpp experimental fork |
| 2026-04-20 | — | Remove FTP distribution feature |
| 2026-04-18 | — | Updated readme |
| 2026-04-17 | #3 | remove-secure-bridge-dependency — Secure Bridge -riippuvuus poistettu |
| 2026-04-17 | #2 | piikikuviofiksi — Korjattu piikkien sijainnit suurilla emit-koodeilla (>176) |
| 2026-04-16 | #1 | ci/github-actions-build — GitHub Actions CI -buildi lisätty Windows-käännökselle |
| 2026-04-16 | #1 | Show-all-controls-same-emit-code — Karttanäkymässä näytetään kaikki rastitunnukset joilla on sama emit-koodi, kun rasti puuttuu |
| 2026-04-14 | — | Update HkInitVanha.cpp |
| 2026-04-14 | — | scandinavian letters |
| 2026-04-14 | — | Visual studio 2026 & SecureBridge for RAD Studio 12 |
| 2026-04-14 | — | Update README.md |
| 2026-04-14 | — | Päivitetty CLAUDE.md vastaamaan nykytilannetta |
| 2026-04-14 | — | Päivitetty README vastaamaan nykytilannetta (VS2022, C++ Builder Community) |
| 2026-04-14 | — | Lisätty suomenkieliset kommentit koko koodipohjaan ja korjattu VS2022 yhteensopivuus |

Ennen tätä jaksoa historia jatkuu suoraan projektin alkuperäiseen 2016 vuoden pohjaan
(mm. `Initial commit`, 2016-10-12), noin kymmenen vuoden tauon takana.
