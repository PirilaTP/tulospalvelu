# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

Rules for all AI agents, the map of the knowledge base and the maintenance commands are in
`AGENTS.md` (shared with Codex and other tools): @AGENTS.md

## What this project is

Pekka Pirilä's sports timekeeping suite ("tulospalvelu"), originally developed around 1986, released under GPLv3. It handles competitor timing, split recording, results calculation and publishing — primarily for orienteering, with extensions for skiing, biathlon, and relay races. The UI and most variable names/comments are in Finnish.

## Build instructions

### Console programs (MSVC)

The projects use the `v145` toolset (Visual Studio 2026 / v18). With Visual Studio
2022 pass `/p:PlatformToolset=v143`, as CI does.

Build order matters — the utility library must be built first:

1. Open `TPsource\V52\VS\Libs\tputilv2.sln` → F7 (creates `vc10/` and `TPexe/` directories)
2. Open `TPsource\V52\VS\Hk\HkMaali520.sln` → F7 → produces `TPexe\Hk\V521\HkMaali.exe`
3. For relay version: `TPsource\V52\VS\V\JukMaali520.sln` → F7 → produces `TPexe\Juk\V52\ViestiMaali.exe` and `ViestiLuenta.exe`

Command line: `MSBuild.exe <sln> /p:Configuration=Release /p:Platform=Win32`.

Language standard: C++03 (the doctest unit tests need C++11).

### Console programs on Linux and macOS (g++)

```sh
cd TPsource/V52
make            # build/<system>/HkMaali and JukMaali
make test       # unit tests
make smoke      # runs both programs (posix/smoke_test.py)
```

Same sources; `TPsource/V52/posix/` stands in for the Windows API and the Makefile
takes sources and defines from the Visual Studio projects. macOS needs Homebrew GCC
(`brew install gcc`; the Makefile finds it). Read `TPsource/V52/posix/README.md` before changing anything there
or code that depends on the size of `wchar_t` (4 bytes on Linux and macOS, 2 on
Windows). CI builds and runs them on Linux in the `posix` job of
`.github/workflows/build.yml` (macOS is left out of CI for now).

### Windows GUI programs (Embarcadero C++ Builder Community Edition)

No third-party add-ons are required.

Build order:
1. `DBboxm-XE.cbproj` → right-click → Make
2. `Tputil-XE.cbproj` → right-click → Make
3. `HkKisaWin.cbproj` → Run (individual competition GUI)
4. `ViestiWin.cbproj` → Run (relay GUI)

All `.cbproj` files are in `TPsource\V52\RADStudio10\`.

Command-line build of the same projects: `TPsource\V52\RADStudio10\build-gui.ps1`
(uses `bds.exe -b`, works with the Community Edition; `-Tool msbuild` for licensed
editions). CI runs it in the `gui` job of `.github/workflows/build.yml` on the
self-hosted Windows runner (labels `self-hosted, Windows, X64`).

`build-gui.ps1` first validates the REST API descriptions that the GUI programs embed
(`doc/api/tools/kuvaukset.py tarkista`, requirement V-TST-7) and stops if they are invalid
or `doc/api/gen/*.json` is out of date. It needs Python 3.8+ with the locked tools:
`pip install -r doc/api/tools/requirements.lock` (choose the interpreter with `-Python` or
`TP_PYTHON`). After editing `doc/api/*.yaml`, run `python -I doc/api/tools/kuvaukset.py tuota`.

Releases: pushing a `v*` tag runs `.github/workflows/release.yml`, which builds
console + GUI programs, collects the C++Builder runtime (BPL/DLL) files with
`TPsource\V52\RADStudio10\collect-gui-runtime.ps1` and publishes one ZIP as a
GitHub Release. The GUI programs link to runtime packages (`UsePackages`,
`DynamicRTL`), so they need those files next to the .exe.

The GUI is compiled with the classic `bcc32` compiler. C++Builder 13 needs a Windows
SDK version it recognises (up to 10.0.26100.6584; 10.0.26100.4188 works). A newer
SDK, e.g. installed by a VS update, makes the build fail with "Error creating
platform SDK".

If linker heap errors occur: run `bcdedit /set IncreaseUserVa 3072` as Administrator and reboot.

### Unit tests

doctest tests in `TPsource\V52\Tests\`: build `TPsource\V52\VS\Tests\TpTest.sln` and
run `TpTest.exe`, or with g++ `make test` in `TPsource/V52` (the same test files, from
`TpTest.vcxproj`; `Tests/run.sh` builds only two of them); CI runs
the latter on Linux.

Integration tests: HkMaali workstations in Docker containers exchanging data over
UDP, as user stories (`TPsource/V52/Tests/integration/README.md`):
`python3 -I -m unittest discover -s Tests/integration` in `TPsource/V52` (needs Docker);
CI runs them in the `integration` job.

GUI end-to-end tests: two HkKisaWin on one Windows machine over UDP, driven through
their windows with Windows UI Automation (pywinauto) (`TPsource/V52/Tests/gui/README.md`).
CI runs them on the self-hosted runner in the `gui-e2e` job after `gui`
(`.github/workflows/gui-e2e.yml`; machine set-up: `.github/self-hosted-runner.md`, section 5).

Apart from these, there are no automated tests for the GUI or the database layers. Pure helper logic without dependencies (currently `TPsource/V52/include/emitmerge.h` and `emitanalyysi.h`) has standalone unit tests in `tests/`; run them with `tests\run-tests.ps1` (uses the clang-based `bcc32c` from the Embarcadero install, or pass `-Compiler`).

REST API tests (`TPsource\V52\Tests\rest\`): `VS\Tests\RestTest.sln` (MSVC, run
`VS\Tests\Release\RestTest.exe` from `TPsource\V52`) and `Tests/rest/run.sh` (g++). CI runs
both: the `rest-linux` job (g++ three ways and the description check) and the `console` job
(MSVC). Status of the REST work: `doc/rest-api-toteutus.md`.

Proxy package (`proxy/`: Caddyfile, `/portal`, `/developer`, web applications under `app/<name>/`):
check with `python -I proxy/tools/paketoi.py tarkista`, test with `python -I proxy/tools/e2e.py`
(needs Caddy; Edge or Chrome for the browser checks). CI job `proxy`; the release attaches
`tulospalvelu-proxy-<version>.zip` as a separate file.

## Architecture documentation and editing rules

Detailed, bilingual (Finnish/English) architecture docs are in `doc/arkkitehtuuri/`;
start from its `README.md`. Before editing source files read
`doc/arkkitehtuuri/merkistot.md`: every C/C++ source file is UTF-8 with a BOM, which
is the only form of UTF-8 both compilers read correctly. Do not remove the BOM or
change a file's encoding or line endings; create new source files as UTF-8 with a
BOM; write new comments in English. CI checks this; run
`python -I doc/arkkitehtuuri/tyokalut/merkistot.py tarkista` before committing.

## Architecture

### Two competition domains

**HK (henkilökilpailu = individual competition)**
- Core logic: `TPsource/V52/Hk/` — `HkDef.h` (data structures), `HkDeclare.h` (function declarations), `HkInit.cpp`, `HkEmit.cpp` (chipcard/RFID), `HkAjat.cpp` (time calculation), `HkIV.cpp` (screen output), `HkMuotoilu.cpp` (output formatting), `HkCom32.cpp` (communications)
- Windows GUI: `TPsource/V52/cbHk/` — ~76 VCL form units

**Juk/Viesti (relay/team competition)**
- Core logic: `TPsource/V52/Juk/` — `VDef.h`, `VDeclare.h`, `VEmit.cpp`, `VInit.cpp`, `VMuotoilu.cpp`, `VTulostus.cpp`, `VXml.cpp`, `VXml_IOF30.cpp`
- Windows GUI: `TPsource/V52/ViestiWin/` — ~60 VCL form units

Both domains share the same utility and database layers, and compile to both a console TUI and a Windows VCL GUI from the same source via `#ifdef _CONSOLE`.

### Shared layers

**Utilities** (`TPsource/V52/tputilv2/`, `TPsource/V52/include/`):
- `tputil.h` — master header: `TextFl` (file I/O), `PRFILE` (printer/GDI), time conversion (`aikatos`/`aikatostr`), string utilities, XML/HTML output
- `tptype.h` — cross-platform type definitions
- `TpDef.h` (in `TPsource/V52/Tp/`) — global constants and keyboard codes
- `wincom.h` — network abstraction (RS-232, UDP, TCP, XML)

**Database** (`TPsource/V52/dbboxm/`): Custom binary record files with fixed-size records and no index files; indexes are built in memory at startup. File layouts: `doc/arkkitehtuuri/tiedostomuodot.md`. Records are accessed by numeric `DATAREF`. Competitor records can additionally be written to MySQL (optional, `kilptietue::write`).

### Key data structures

- `kilptietue` — competitor record (name, club, category, bib, split time pointers)
- `kilppvtp` — per-stage data (split times array `vatp[]`, status, penalties)
- `tulosmuottp` — output formatting configuration (60+ flags for HTML/print styling)
- `kaavatp` / `pistekaavatp` — points calculation formulas

### Communications

Supports RS-232 (legacy), UDP, TCP, and XML message transport. The `comtp` and `iptype` enums in `wincom.h` define the protocol variants. Used to sync split times between distributed timing stations.

### Output formats

Results can be emitted as HTML, plain text, IOF 3.0 XML, and GDI print output. The `tulosmuottp` struct controls all formatting decisions and is passed to the formatter functions in `HkMuotoilu.cpp` / `VMuotoilu.cpp`.
