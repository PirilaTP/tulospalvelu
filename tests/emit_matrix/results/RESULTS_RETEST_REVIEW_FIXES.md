# GUI retest of the review fixes (second card, PR #95)

Build: working tree on top of `e3e414d` (review fixes F1-F8, RAP-008, HK-042, not yet committed), built with
`RADStudio10\build-gui.ps1`; unit tests `tests\run-tests.ps1` pass (254 checks).
Programs: HkKisaWin (`C:\Temp\test_link_B`, matrix competition) and ViestiWin (`C:\Temp\relay_B`, class PARN).
Cards were read through the file import form, driven with Win32 messages (menu commands, BM_CLICK). The wait for a
second card expires after 180 s (`emitLisaAika`), so card 1 and card 2 must be imported within 3 minutes. A first
D19 attempt failed for that reason only (card 2 went to a vacant place, "luettu jo kilpailijalle 3068"): it was a
test timing error, not a program fault, and was repeated.

| Fix | Program | Case | Result |
|---|---|---|---|
| Blank card 1: clock shift taken from card 2 (`kellot()` bound/index) | HkKisaWin | D19: card 1 blank, answer Yes, card 2 registered | PASS. All 11 punches merged, status Tark., result 00.47.36, row 0 shows the shift (-138 s). `verify_emit_matrix.py --only=D19`: PASS, splits ok (10), result 2856 s (true 2855) |
| Unknown card 2 attach form only when it is the last record (HK-042) and wait kept after a declined foreign card (RAP-008) | HkKisaWin | D04: card 1 incomplete, then a foreign unknown card (nunk.dat), form closed with "Sulje kaavake", then card 2 unregistered | PASS. Foreign card: attach form offered and declined, message "Kortti ei ole rekisteroity - ei kaytetty", the "Peru toisen kortin odotus" button stays, the wait continues. Card 2 then gives the attach form, "Tallenna kilpailijan valinta" merges it ("liitetty toiseksi kortiksi (Badge2)"), Tark. `verify`: PASS, splits ok (10), Badge2 990013 |
| Queued foreign registered cards are not offered to the waiting competitor (HK-042) | HkKisaWin | D03: card 1, then next1.dat (two cards of other competitors), then card 2 | PASS. Banner "Kortti kuuluu toiselle kilpailijalle - toista korttia ei kaytetty, odotus jatkuu", no attach form, wait button still shown; card 2 then merged. `verify`: D03 PASS, splits ok (10), result 2776 s (true 2776) |
| "Kortti luettu. Siirry kasittelyyn tasta." (Loppuun) button on top of the wait panel (review finding 3) | HkKisaWin | Manual wait ("Lue toinen kortti nakyvissa olevalle") for D01 with "Nayta uusi tieto" unchecked, then another card imported | PASS. The red button sits on top of the "Peru toisen kortin odotus" panel and is visible |
| Manual wait command refused without a shown card (message "Hae ensin nakyviin ...") | HkKisaWin | menu command during a running wait | Observed: message box as designed (wait already running) |
| Two-card batch in one import; no startup dialog on restart (review finding 1) | ViestiWin | R06: [card 1, card 2] in one file, answer Yes; then program restarted with the processed records in EMIT.DAT | PASS. "Puuttuvat rastit taydennetty toiselta kortilta - tulos OK", Tark., result 02.48.33. After the restart no dialog except the unrelated "Portin COM8 avaaminen ei onnistu" (the test machine has no COM8) |

## Second round: the cases left over from the first round

| Fix | Program | Case | Result |
|---|---|---|---|
| 3-card batch, no re-entry loss (finding 2) and queued foreign card (HK-042) | ViestiWin | `[R08 card 1, R09 card 1, R08 card 2]` in one file, answer Yes once | PASS. R08 merged "Puuttuvat rastit taydennetty toiselta kortilta - tulos OK", Tark., result 02.49.38; R09 stored as its own team without a second question; the queued foreign card was not offered to R08. EMIT.DAT holds 4 records (108, 109, 108, merged 108) |
| Same card read again, raw badge code (finding 5, return code -3) | ViestiWin | R07 card 1 (wait started), then the same card with read time +5 s | PASS. "Sama kortti luettu jo - ei kaytetty." and no attach form for card 1. Note: the wait ends; card 2 (unregistered) read afterwards is an ordinary unknown card ("Tuntematon koodi") |
| Same card read again (return code -3) | HkKisaWin | D03 card 1 (wait started), then card 1 with read time +5 s | PASS. "Sama kortti luettu jo - ei kaytetty." |
| Declined unknown card keeps the wait (RAP-008) | ViestiWin | R07 card 1, foreign unregistered card (R11 card 2), "Sulje kaavake" | PASS. "Kortti ei ole rekisteroity - ei kaytetty.", the "Peru toisen kortin odotus" button stays |
| Loppuun button on top of the wait panel (finding 3) | ViestiWin | "Nayta uusi tieto" unchecked, card 2 imported during the wait | NOT VERIFIED. The button was not shown in this setup (the new record was stored, the form stayed on the old record; checking "Nayta uusi tieto" again jumped to the latest record instead). The HK form showed it in the same setup. The only change in ViestiWin is `BringToFront()` on a branch that was not reached |
| Index of `emit_taydennys` after a restart (finding 6c) | HkKisaWin | D03 card 1 (incomplete), program restarted, card 2 read (Badge2 registered) | FAIL / not fixed for this case. Error box "Kortin 980012 kilpailijalla 3051 jo tarkastusmerkinta tai vastaavaa rataa ei loytynyt", card 2 not merged. This is the known loss of the wait state over a restart (needs an owner decision); the startup index fix does not cover a card 2 whose card 1 was incomplete |

Other observations:

* ViestiWin keeps the last imported record unprocessed until another record arrives (the reader needs one record
  after a card): a lone card 2 stays queued. In HK the card was handled when the import form was closed.
* After return code -3 the wait is ended in both programs (by design of the change).
