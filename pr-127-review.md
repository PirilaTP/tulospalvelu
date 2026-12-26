## Review: the conversion is correct; one fix needed before merging

I found no change in behaviour beyond the intended text fixes. Please fix item 1 before merging; items 2-4 are smaller.

### To fix

**1. The branch-update instructions fail in stock Windows PowerShell 5.1** (`doc/arkkitehtuuri/merkistot.md`, "Updating a branch made before the conversion")

There `>` and `>>` write UTF-16. Running the two setup commands that way:
- Python cannot run `.git/merkistot.py` (`SyntaxError`).
- Git ignores the line in `.git/info/attributes` (`git check-attr` gives `merge: unspecified`).

The second failure is silent, so `git merge origin/main` would run without the merge driver. Suggestion: say that the block must be run in Git Bash, or add a PowerShell version.

**2. Bookkeeping**
- H-004 and H-005 are still `avoin` in `riskiarvio.csv`. `AGENTS.md` asks for the register update in the same PR.
- The description still says no Windows compiler has been run. CI has since built the console and GUI programs, and the object comparison is below.
- "All other code should compile to identical bytes" (and the similar text in `merkistot.md`) is not quite true for `bcc32`; see below.

### Smaller points

**3. Build machines not using cp1252** (reasoning, not tested): with a BOM, narrow literals are converted from Unicode to the build machine's code page instead of passing through. On a cp1250 machine, for example, `å` has no equivalent. Consider setting the execution character set to 1252 for MSVC, or documenting that release builds need a cp1252 machine.

**4. The check skips the three cp1252 headers entirely** (`merkistot.py`, `LEGACY_CP1252`). If an editor re-saved one as UTF-8 without a BOM, CI would pass and a form field name could stop matching. The check could require that these files stay cp1252.

### Object comparison

Base `88cc26a2`, PR `82926011`, both built in the same folder.

| Compiler | Objects | Differ | Which |
|---|---|---|---|
| MSVC v145 (14.50) | 251 | 5 | `TpLaitteet` (3), `vajat`, `HkAjat` |
| C++Builder 12 `bcc32` | 405 | 6 | `TpLaitteet` (2), `vajat`, `HkAjat`, `TpComY`, `xml_put` |

As a control I also built the base with `TpLaitteet.cpp`, `vajat.cpp` and `HkAjat.cpp` re-saved as cp1252:
- `TpLaitteet` then matches the PR exactly with both compilers.
- `vajat` and `HkAjat` differ only in the restored `ä` / `Ä` characters (H-004).
- `TpComY` and `xml_put` (`bcc32` only) differ in stack offsets of local variables, and in `xml_put` also the matching debug information. The instructions are the same. The control matches the base for these two, so the conversion causes the difference. I did not find the exact trigger.

C++Builder 13 was not tested.

### Other checks

- 198 re-encoded files: line and CR counts unchanged; everything outside comments encodes back to the original bytes.
- 456 ASCII and UTF-8 files: exactly BOM + old content.
- Escape commit: all 116 escapes restore the original bytes; none runs into a following hex digit.
- Changed literals: 36 lines in formerly UTF-8 files, as the description says.
- `merkistot.py tarkista`, its 22 tests and `tarkista_auditointi.py` pass.
- `HkMaali` and `HkKisaWin` built from the PR: the screens I looked at, including the labels from the cp1252 headers, were correct. The relay programs were not run.
- The hash in `.git-blame-ignore-revs` is correct, so please merge with a merge commit, not squash or rebase.

The merge driver was not tried on real branches.
