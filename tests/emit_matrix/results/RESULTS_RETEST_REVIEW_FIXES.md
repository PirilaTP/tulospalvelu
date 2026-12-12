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
| Loppuun button on top of the wait panel (finding 3) | ViestiWin | R06 card 1 incomplete, answer Yes (wait panel shown); then browse back to an older record (Tietue 1) and import a new batch; import form closed | PASS (retested in the fourth round). The red "Kortti luettu. Siirry kasittelelemaan" button is shown on top of the wait panel and the panel is hidden behind it. The first attempt failed only because the button is evaluated after the import form is closed and only while an older record is shown. Without a wait, clicking it moves to the queued card as designed. No code change was needed (`BringToFront()` was already correct)|
| Index of `emit_taydennys` after a restart (finding 6c) | HkKisaWin | D03 card 1 (incomplete), program restarted, card 2 read (Badge2 registered) | FAIL / not fixed for this case. Error box "Kortin 980012 kilpailijalla 3051 jo tarkastusmerkinta tai vastaavaa rataa ei loytynyt", card 2 not merged (loss of the wait state over a restart). Fixed afterwards, see the third round |

Other observations:

* ViestiWin keeps the last imported record unprocessed until another record arrives (the reader needs one record
  after a card): a lone card 2 stays queued. In HK the card was handled when the import form was closed.
* After return code -3 the wait goes on in both programs (changed after review; it used to end).

## Third round: restart during a wait

The wait for a second card (competitor, leg, start time) and the report held back for it (AUTORAP=H) are now kept
in a small file next to the emit file (`EMIT1.LSA` for HK, `EMIT.LSA` for relay; `emitlisa_tallenna` /
`emitlisa_palauta`). It is written when the state changes (end of `pros_emit`, the new-card handlers, the wait
buttons) and read at startup after the emit records; an expired wait ends by the normal 180 s check and prints the
held-back report then.

| Fix | Program | Case | Result |
|---|---|---|---|
| Wait survives a restart | HkKisaWin | D03 card 1 incomplete, answer Yes, program killed and started again, card 2 read | PASS. EMIT1.LSA written (24 bytes); after the restart card 2 merged: "Puuttuvat rastit taydennetty toiselta kortilta - tulos OK", Tark., result 00.46.16 |
| Wait survives a restart | ViestiWin | R06 card 1 incomplete, answer Yes, program killed and started again, card 2 read | PASS. EMIT.LSA written; after the restart the "Peru toisen kortin odotus" button is shown again; card 2 merged, "tulos OK", Tark., result 02.48.33 |
| Held-back report after a restart | HkKisaWin | `AUTORAP=H` and `LISTA=` file in the config; D03 card 1 incomplete, answer Yes; program killed and started again | PASS. EMIT1.LSA held both the wait and the held-back report (competitor 3051). After the restart the wait panel was back. When the expired wait ended on the next card, the held-back report was released: the field in EMIT1.LSA was cleared and the list file grew from 0 to 67 bytes. The text of the file is not readable in this setup, so the report content was not checked |
| Held-back report after a restart | ViestiWin | config `AUTORAP` + `LISTA=` file; R06 card 1 incomplete, answer Yes; program killed and started again; after the wait expired another card was read | PASS. EMIT.LSA held the wait and the held-back report (team 106). After the restart the wait panel was back; on the next card the report was released: EMIT.LSA fully cleared and the list file written (124 bytes; its text is not readable in this setup, so the content was not checked) |
| Same card read twice, then a restart (V-027) | ViestiWin | R03 card 1 (incomplete), answered Yes, card 1 read again (+5 s), program restarted | Before the fix: startup dialog "J)atka, L)opeta" (code mismatch, 1 difference). After the fix (`lueemitfile` accepts a record that equals the first card of the same leg by its original code): no startup dialog, only the usual config error box. PASS (1 run after, 1 run before). Not tested: the startup of the other stations, which also receive the re-read record |
| Same card read twice, then a restart of the other station (V-027) | ViestiWin, two stations over UDP | Station A (reader, `relay_A`): R07 card 1, Yes, card 1 again (+5 s); station B (`relay_B`) received both records, then B was restarted | PASS. B holds the same 2 records and starts without the startup dialog and without `DATA_ERR.TXT` |
| Console programs (HkMaali, ViestiMaali, ViestiLuenta) | console | Release builds of all three with the changes | Build only. Not run: the console is a text screen driven by the keyboard and reads cards from a reader or, with `LUKIJA1=901`, from `EMIT_IN.DAT` through menu keys; an attempt to drive it through the console input buffer from a helper script did not work in this environment, so the console code paths (the exit question with the `wselectopt` prompt, the queue swap) were not exercised |
| Same card read again keeps the wait going (V-009) | ViestiWin | R07 card 1, answered Yes, card 1 read again (+5 s) | PASS. `EMIT.LSA` unchanged (wait and held-back report kept), `RAP.TXT` still empty, so the report is not printed yet. Was: the wait ended |
| Same card read again keeps the wait going | HkKisaWin | D04 card 1, answered Yes, card 1 read again (+5 s) | PASS. `EMIT1.LSA` unchanged, `RAP.TXT` still empty |
| Held-back report at program exit (RAP-007, RAP-012, RAP-013) | ViestiWin | R07 wait with held-back report, window closed, Yes to the exit question, then the new question "Tulostetaanko raportti nyt?" | PASS. Yes: the list file got the report (282 bytes after exit) and the held-back field of `EMIT.LSA` was cleared. No: the program exits, the report stays in `EMIT.LSA`, nothing printed; after a restart card 2 (attach form, Tallenna) completed the result and cleared the held-back field, so no report is printed for a result that ended OK (RAP-012). The list file is written to disk only when the program closes it |
| Held-back report at program exit (RAP-007, RAP-012, RAP-013) | HkKisaWin | D04 wait with held-back report, window closed, Yes, then the new question | PASS. Yes: the list file got the report (13 bytes after exit) and the held-back field of `EMIT1.LSA` was cleared. No: nothing printed, the report stays in `EMIT1.LSA`; after a restart card 2 completed D04 and the held-back field was cleared (not printed). Not done: reading the printed text (the list file text is not readable) |
| Own card 2 skipped in a queue (HK-042) | HkKisaWin and ViestiWin | HK: D04 (3052) wait; batch: card 2 of 3052 (990013, unregistered) then a foreign unregistered card (990029). Relay: R07 (team 107) wait; batch: card 2 (990007) then a foreign unregistered card (990011) | PASS in both. The first and the last queued unregistered records swap places once, so the card read first is the one that is merged: the attach form is offered for it, Tallenna merges it (merged record appended, wait cleared) and the later foreign card is stored without an owner (kilpno 0). The swap is skipped when either record is registered or processed, because registered records have index entries. Limits: only the first and the last queued record are considered; with a blank record behind the card the card is still not the last one (not changed here) |
| Same card 2 on legs 1 and 3 of one team, only card 1 registered (VS-013, VS-016) | ViestiWin | Team 107: leg 1 card 970007, leg 3 card 2970007 (KILP.DAT edited), card 2 990007 not registered. Leg 1: card 1 (control 5 missing), Yes, card 2, attach form Tallenna -> merged. Leg 3: card 1 (import with "Kayta Badge", hand-made record), Yes, the same card 2 (990007) read again | PASS. No "Kortti ei kuulu samalle osuudelle", no attach form: card 2 stored on team 107 leg 3, merged record appended, wait file cleared. Restart after leg 1 and after leg 3 (VS-016): PASS in a second run, no startup dialog, EMIT.DAT unchanged (3, then 6 records). Not done: the run before the fix (the old build was not rebuilt), checking the printed result of leg 3 |
| Same card 2 on legs 1 and 3, run before the fix and the result of leg 3 (VS-013) | ViestiWin | Same data as above; first with a build without the VS-013 change, then with it | FAIL before the fix: on leg 3 card 2 was stored on no team (990007, kilpno 0) and not merged, the wait stayed open. PASS with the fix. Leg 3 result: after the merge the leg 3 block of team 107 in `KILP.DAT` has the same result fields changed as the leg 1 block (result time, status), which shows that leg 3 was completed; the printed result was not read |

The finding "foreign unknown card is offered as the second card of the waiting competitor" is not changed: an
unregistered card cannot be told from the real second card by the program (same course, same controls). The
operator sees the attach form and can decline it with "Sulje kaavake"; the wait then continues (tested above).


## Fourth round: the two cases left open

Both are in the table above. The relay GUI does set and release a held-back report (tested, see the ViestiWin row); my earlier note that it never does was wrong. The console programs HkMaali and ViestiMaali could not be run end to end: the file reader (`EMITFILE`) is switched off in `HkIV.cpp` / `VIv.cpp` and the card reader needs hardware. The held-back code (`pros_emit` in `HkIV.cpp` / `VIv.cpp`, `emitlisa_*`) is shared with the GUI programs and was exercised there; only the console K/E prompt after it is not run. Both console programs were rebuilt with the changes and compile cleanly.

Finding 6c, index of `emit_taydennys` after a restart (HkKisaWin, D03 data): card 1 (n1) answered No, card 2 read as a separate record, program restarted, then card 1 read again with control 75 added (same badge and read time): accepted as an extension, a new record 2 in EMIT1.DAT with 11 controls. The identical card 1 read again afterwards was rejected as a duplicate (EMIT1.DAT stays at 3 records). This shows that duplicate detection and extension work after a restart; it does not isolate the `emitkorttipos` index from the direct lookup by competitor.

## Fifth round: round 4 retest findings (HK-059, VS-009, VS-019)

Runs on the GUI programs through the emit file import. All three findings were first reproduced with a build
of 3c81f81 and then rerun with the fixed build.

Changes:

- HK-059: the blind swap of the first and last queued unknown card is gone. When several unregistered cards
  are queued during a wait, the program asks for each earlier one "is this card the competitor's second card?"
  (Yes / No) and moves the chosen card to the end of the queue. After No to all, the last card is offered in
  the attach form as before. The first-card-own case (HK-042) now needs one Yes.
- VS-019, VS-009: a card registered as another leg's own card (badge[0]) of the waiting team is processed
  for its own leg and the wait goes on.

| Case | Program | Result |
|---|---|---|
| Foreign card, then own card 2 (HK-059) | HkKisaWin (D04), ViestiWin (R07) | PASS: asked about the foreign card, No, own card offered and merged |
| Own card 2, then foreign card (HK-042) | HkKisaWin, ViestiWin | PASS: asked about the own card, Yes, merged |
| Own card between two foreign cards (HK-060) | HkKisaWin | PASS: No, Yes, merged |
| Only own card queued | HkKisaWin | PASS: no question |
| Leg 2 card during a leg 1 wait (VS-019) | ViestiWin, team 103 | PASS: leg 2 gets its result, leg 1 keeps waiting |
| Same with Badge2 registered on leg 1, then card 2 (VS-009) | ViestiWin, team 106 | PASS: both legs get a result |
| Same card 2 on legs 1 and 3 (VS-013) | ViestiWin, team 107 | PASS: card 2 attached to leg 3 and merged |

Console programs (same day). HkMaali and ViestiMaali were run with the cards preloaded into EMIT1.DAT /
EMIT.DAT with the kirjaus field marked unprocessed. The queue question was cut off at the screen edge and was
shortened, as was the relay "card of another team or leg" message.

| Case | Program | Result |
|---|---|---|
| Foreign card, then own card 2 | HkMaali, ViestiMaali | PASS: No, own card attached as Badge2 and merged |
| Own card 2, then foreign card | HkMaali, ViestiMaali | PASS: Yes, own card attached and merged |
| Leg 2 card during a leg 1 wait | ViestiMaali, team 103 | PASS: stored for leg 2, message fits the screen |

Seen and not changed: ViestiMaali offers to attach an unknown card that is not the last queued one (it is then
refused), which HkMaali does not do. This predates these changes.

HK-061: a card read while the attach form is open. HkKisaWin now keeps the offered card like a chosen one
(emit_jono_tarjottu) and forgets it if the form is closed without saving. Before this, the case with No
answered left the own card unmerged.

| Case (late foreign card while the form is open) | Result |
|---|---|
| No to the queue question | PASS: second Save merges the own card |
| Only the own card was queued | PASS: second Save merges the own card |
| Yes to the queue question | PASS: second Save merges the own card |
| Form for a foreign card closed, own card arrived meanwhile | PASS: own card offered and merged |

HK-042, HK-059, HK-060 and the only-own-card case were rerun after the change: PASS with one Save.

ViestiWin had the same gap, and Save on the reopened form attached the foreign card to the team (team 107,
reproduced before the change). Now, if cards were read while the form was open, the offered card stays in the
queue, is moved behind them and is offered again.

| Case (ViestiWin, team 107, late foreign card while the form is open) | Result |
|---|---|
| Only the own card was queued | PASS: second Save merges the own card |
| No to the queue question | PASS: second Save merges the own card |
| Yes to the queue question | PASS: second Save merges the own card |
| Form for a foreign card closed, own card arrived meanwhile | PASS: own card offered and merged |

HK-042, HK-059, the only-own-card case and VS-019 were rerun after the change: PASS.

Not covered: a late card that is registered to another competitor or team (from the code, the own card is
skipped with the "other cards queued" message and has to be read again), and late cards in the console
programs.

Not tested: real reader devices. Unit tests: 51 cases pass; they do not cover these paths.
