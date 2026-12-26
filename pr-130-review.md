## Review of #130 (head `0647a640`)

One row in an audit register is broken and should be fixed, and there is one question about the test data to settle before merging. I found no bug in the integration tests from reading them.

### 1. The test data is pseudonymised rather than anonymised

`TPsource/V52/Tests/data/hk/kevat2025/`

- Names, licence numbers and card numbers are replaced, but the event date (2025-04-20), clubs, classes, bib numbers, start times and courses are real.
- If that event's start list was published, each of the 1,493 made-up names can be matched back to the real person. I did not try this.
- The data adds little beyond such a start list, but calling it anonymised overstates it.

Options: shift the start times and bibs and change the date and clubs, or get the organiser's approval and describe the data as pseudonymised. The data is already visible on this branch, and after a merge it is hard to remove from the history.

### 2. A register row is split in two

`doc/arkkitehtuuri/rekisteri/vaikutukset.csv:625` (`H-039,palautuminen`)

- The text has a comma and is not quoted, so it is cut off at "(päätelty".
- The rest of the sentence has replaced the source column, so the original sources are lost.
- The cut-off sentence also shows in `vikakortit/H/H-039.md:99` and `vikakortisto.md`.

Fix: quote the field, restore the sources and regenerate the cards. The maintenance checks do not catch this.

### 3. Smaller points

- `TPsource/V52/Tests/integration/.DS_Store`, a macOS housekeeping file, is committed by mistake.
- The branch is stacked on #128 and #129, so the `laina` bug and the 64-byte input loss reported there are here too.

### What I checked

- Test data: all 1,513 competitor records are active, and the fields the tool empties hold no leftover text. I found no birth years, email addresses or phone numbers. Without the originals I could not confirm that the card and licence numbers really changed.
- The audit checks pass on a clean checkout, and so does `merkistot.py tarkista`.
- CI: the manually started Build run on `0647a640` passed all five jobs (encoding, Linux, MSVC, C++Builder, integration tests). That run also covers the code from #128 and #129, so my remarks there that it had not been built in CI apply only to their own commits.

### Not checked

I did not run the integration tests (no Docker on this machine). That H-039 shows up in every run is the author's result.
