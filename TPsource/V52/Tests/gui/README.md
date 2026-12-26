# GUI end-to-end tests (HkKisaWin)

Two HkKisaWin workstations on one Windows machine, connected over UDP on
127.0.0.1, driven through their windows with Windows UI Automation
([pywinauto](https://pywinauto.readthedocs.io/)) from Python. What one does
must reach the other, read straight from its `KILP.DAT` with `kilpdat.py` of
the Docker tests (`../integration/`).

| Test (`test_two_hkkisawin.py`) | Story |
|---|---|
| `test_competitor_change` | A opens Osanottajat -> Yksi osanottaja, fetches competitor 10, allows editing, types a new first name (with ä) and saves; B's `KILP.DAT` gets it. |
| `test_emit_code` | B opens Osanottajat -> Syötä Emit-koodeja, types competitor 10 and a new code into the table and chooses Toteuta merkinnät; A gets the code. |
| `test_finish_time_and_result` | A opens Tulospalvelu -> Ajanotto -> Ajanotto - 1, adds a row (Luo uusi tietue), types 12.34.56, competitor 10 and point M, saves and confirms; A and B have the result (finish - start, to the second) and so the finish time. |
| `test_catch_up_after_restart` | B is closed (killed); A changes competitor 10; B gets the change when it is started again. |

The forms are in `forms.py`, named as the user sees them.

## Running

In CI: `.github/workflows/gui-e2e.yml` on the self-hosted Windows runner.

- **Build** (`build.yml`) calls it in job `gui-e2e` after job `gui`, with the
  `HkKisaWin.exe` that run built: on pushes to the main branch, on pull
  requests to it (not from forks, as `gui`) and when Build is run by hand.
- **By hand** (Actions -> GUI end-to-end -> Run workflow) on any branch, with
  `HkKisaWin.exe` from the latest Build run that made one, so that a change to
  the tests does not wait for C++Builder. With `explore` set it also runs
  `explore.py`; `explore_menus` names the menu paths it opens.

The machine is set up as in `.github/self-hosted-runner.md`, section 5
(Python, the Visual C++ x64 runtime, a firewall rule, an unlocked desktop);
the job installs pywinauto and Pillow (`requirements.txt`) into a virtual
environment of its own.

By hand on Windows, from `TPsource/V52`, with the libraries installed:

```
set TP_GUI_EXE=C:\...\TPexe\Hk\V521\HkKisaWin.exe
set TP_GUI_OUT=C:\temp\gui-tests
python -m unittest discover -s Tests\gui -v
```

Do not use the mouse or keyboard while they run: the tests type into the
windows. Each test leaves its workstations' directories in `TP_GUI_OUT`
(in CI the artifact `gui-tests`) with `windows_at_end.png`, a picture of the
two programs' windows as the test left them. The pictures show only
HkKisaWin's own windows, not the rest of the desktop.

## How

- **Start.** HkKisaWin takes no command line. It reads `Init.cfg` from its
  working directory; `TULOSP`, `AVAA` and `CFG=<laskenta.cfg>` open the
  competition at start-up (`cbHk/WinHk.cpp`, `lueInit`, `Aloita`). Each
  workstation gets a copy of `Tests/data/hk/kevat2025`, a `laskenta.cfg` with
  its machine id, `COMFILE=S` and its UDP connections, and an `Init.cfg`
  (`hkkisawin.py`). It is up when it has made `COMFILE.DAT`.
- **Menus.** A main menu item is chosen by posting its command (`WM_COMMAND`)
  to the main window, so it does not matter which window is in front.
- **Fields.** VCL does not give UI Automation its component names
  (`EdtSukunimi` ...), and labels are not windows at all. `vcl.py` reads the
  form's `.dfm` file and matches its controls to what UI Automation sees by
  position and size. Tests name fields as the `.dfm` does.
- **Typing.** The forms act when a field is left (`OnExit`), so the tests
  type as a user does: focus the field, select all, type, Tab or Enter.
- **Exploring a form.** `explore.py` records every window HkKisaWin shows
  (control trees, rectangles, screenshots); run it with the workflow's
  *Run workflow* and `explore` set, and read the artifact.

The tests use 64-bit Python on the 32-bit HkKisaWin; pywinauto warns about it,
but UI Automation works across the boundary.
