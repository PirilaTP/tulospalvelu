## Review of #118 (head `0b2560c3`)

**No blocker found, one low-severity issue.** This review covers what changed since the review at `961b16c1`: the page print thread fix, the renumbered finding and the merge of `main`.

### Finding (low)

**A failed page print can also spoil the next print** (`Hk/HkTulostus.cpp`, `sivuTuloste`, line 937).

- `SivuTulosteLukko` releases the print lock when an exception occurs, but `enddoc` is skipped. The global `inGDIdoc` stays 1 and the printer document stays open.
- The next GDI print then skips starting its own document. If that is a result list, its output can be lost or go wrong until an `enddoc` resets the flag.
- So "an exception loses this page only" may not hold.

Suggested fix: call `abortdoc(&tulprm)` when the function exits without reaching `enddoc`. The REST document builders already restore this flag after an exception.

This comes from reading the code and was not reproduced. `H-091-exception` cannot catch it, because it replaces the whole `sivuTuloste` function with one that throws.

### Checked

- **Earlier review points:** the lock is now released after an exception, the IOF finding is renumbered to H-182 with the right fix commit, and the CHANGELOG names the two export changes.
- **CI:** the console build, REST unit tests and proxy package passed. The GUI job was skipped.
- **Core tests (not run by CI):** built with MSVC (Release) and run: 58 PASS, 19 XFAIL (known findings), 16 SKIP (AddressSanitizer programs, not built), no FAIL.
- **Register checks:** `tarkista_auditointi`, `synteesi --tarkista`, `viitteet`, `tietopohja tarkista` and `sivusto --tarkista` pass on a clean clone.
- **Merge:** the branch includes current `main` and has no conflicts.

### Not covered

The rest of phase 4 and phases 1–3 were not read again, and the C++Builder GUI was not built.

### Merge order

This branch also contains #113, #114 and #116, which are still open. Merge those first, or merging this PR brings them all in at once.
