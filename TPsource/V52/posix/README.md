# Console programs on Linux and macOS

HkMaali and ViestiMaali (JukMaali) build with g++ on Linux and macOS from the same
sources as the Windows programs. `posix/` stands in for the parts of Windows the
programs use, so that the program code stays as it is; `../Makefile` builds them.

```sh
cd TPsource/V52
make                 # build/<system>/HkMaali and build/<system>/JukMaali
make test            # unit tests: all of VS/Tests/TpTest.vcxproj
```

Needs g++ (GCC 9 or later) and Python 3. macOS needs GCC from Homebrew
(`brew install gcc`); the Makefile takes the newest `g++-NN` there. Apple's clang
cannot compile narrow string literals to Windows-1252 (`-fexec-charset`).
On macOS the programs link with `-no_fixup_chains`: their packed structures hold
pointers at unaligned addresses, which the default format of the macOS linker
refuses (arm64 reads them fine).

## How it is built

- **Sources and switches come from the Visual Studio projects.** `vcxproj.py` reads
  the source list, the preprocessor definitions of the Release|Win32 configuration,
  the character set (UNICODE or _MBCS) and `/J` (unsigned `char`) from
  `VS/Libs/tputilv2.vcxproj`, `VS/Libs/dbboxm/dbboxm.vcxproj`,
  `VS/Hk/HkMaali/HkMaali.vcxproj` and `VS/V/JukMaali520.vcxproj`. A file or a define
  added there is built the same way here. `make test` builds the unit tests the
  same way from `VS/Tests/TpTest.vcxproj`, with its include directories.
- **Text as on Windows.** Sources are UTF-8 with BOM; narrow literals are compiled
  to Windows-1252 (`-fexec-charset=CP1252`), as MSVC and C++Builder compile them.
  `char` is unsigned, as the projects say with `/J`.
- **`include/posix_prelude.h`** is included first in every file. It reads the C and
  C++ standard headers before anything can define `min`, `max` or the C library
  names the layer replaces, and then `include/windows.h`.
- `__linux__` marks the POSIX build in the code (macOS defines it too); `WIN32` is
  defined as in the projects, because this layer is the Win32 the code expects.

## What the layer provides

| Part | File | Notes |
|---|---|---|
| Types, constants, A/W names | `include/windows.h` | `DWORD` and `LONG` are 32 bits as on Win32. Generic names (`CreateFile`) follow `UNICODE` |
| Files, time, threads, events, locks, code pages, Winsock names | `win32compat.cpp` | `CRITICAL_SECTION` is a recursive mutex. Events (`CreateEvent`) are unnamed; `Interlocked*` are GCC atomics with full barriers. File names: `\` becomes `/`, a name that does not exist as written is looked up without regard to case. Code pages: CP_ACP = 1252, CP_OEMCP = 850 |
| C run-time extensions | `include/msvcrt.h`, `win32compat.cpp` | See "printf and scanf" below; two-argument `wcstok`; `_wfopen`, `_itow`, ... |
| Console | `include/wincon.h`, `console.cpp`, `console_stdio.cpp`, `terminal.cpp`, `keys.cpp` | See "Console" below |
| `main` | `main.cpp` | Converts the arguments from UTF-8 and calls `wmain`, as on Windows |
| Print spooler, GDI | `include/wingdi.h` | Declared only; printing to a Windows printer fails with an error, printing to a file works |
| Serial ports, WinHTTP | `include/windows.h`, `include/WinHTTP.h` | Not available: opening `COMn` fails and the HTTP features report an error |

### printf and scanf

In Microsoft's wide functions (`swprintf`, `swscanf`, `fwprintf`) a plain `%s` or
`%c` takes a wide argument; in ISO C it takes a narrow one. And `long` is 32 bits on
Windows but 64 on Linux and macOS, so `%ld` with an `int` argument works only on
Windows. `msvcrt.h` puts wrappers in place of these functions that rewrite the
format before calling the C library: `%s` becomes `%ls`, `%S` becomes `%s`, the `l`
of an integer conversion is dropped (the value is read or stored as 32 bits), `%I64d`
becomes `%lld`. Both `swprintf(buf, fmt, ...)` (Microsoft) and
`swprintf(buf, size, fmt, ...)` (ISO) work.

### Console

The programs draw into a console screen buffer of `CHAR_INFO` cells and read key
events, as on Windows. `console.cpp` keeps the buffer and the input queue and
implements the console API on them; the narrow (A) functions convert with the
console code page, which the programs set to 850. `CHAR_INFO` is 4 bytes as on
Windows (the character is UTF-16), because the programs size their screen save
buffers as 4 bytes a cell.

The back end (`console_stdio.cpp`) connects the console to the outside world:

- **On a terminal** (standard input and output are terminals, `TERM` is not
  `dumb`) `terminal.cpp` shows the console as the console window does on Windows.
  The terminal is in raw mode on its alternate screen while the program runs and
  is put back when it ends, also through `_exit` (which the programs end with)
  and after a crash signal. A render thread draws only the cells that changed,
  in the 16 console colours, UTF-8. A smaller terminal shows the top left part of
  the console (HkMaali uses 80 x 50) and says on its last row how large it must
  be; a larger one leaves the rest empty.
- **Otherwise** the bytes of standard input become key events and the screen is
  not shown; `TP_CONSOLE=stdio` chooses this on a terminal too.

Keys come from the bytes in both cases (`keys.cpp`): UTF-8 characters, Enter,
Backspace, Tab, Esc, Ctrl+letter, Alt+character (Esc followed by it), and the
escape sequences of xterm-compatible terminals for arrows, Home, End, Insert,
Delete, PgUp, PgDn and F1-F12, with Shift, Ctrl and Alt. Esc alone is the Esc key
when nothing follows within 30 ms (50 ms on a pipe). A script that sends Esc and
then another key must wait in between.

Ctrl-C is a key, as the programs ask for it (no `ENABLE_PROCESSED_INPUT`). When a
program asks for it as a signal, Ctrl-C and SIGINT go to its
`SetConsoleCtrlHandler` handlers as `CTRL_C_EVENT`. SIGTERM and SIGHUP go to them
as `CTRL_CLOSE_EVENT`; HkMaali then closes its files and ends, as when its
console window is closed on Windows.

With `TP_CONSOLE_DUMP=<file>` the screen is also written to that file as UTF-8 text
after every change, so a script can drive a program and see what it shows:

```sh
mkdir /tmp/kisa && cp Tests/data/hk/run1_kilpsrj.xml /tmp/kisa/KilpSrj.xml
cd /tmp/kisa && (sleep 1; printf 'H'; sleep 2) | \
    TP_CONSOLE_DUMP=screen.txt timeout 5 .../build/Linux/HkMaali; cat screen.txt
```

`posix/smoke_test.py` (`make smoke`) does this, and runs HkMaali on a
pseudo-terminal through a small VT emulator: the terminal must show what the
console buffer holds, F1 and Esc must work as escape sequences, and the terminal
must be back in its modes after the program ends.

## wchar_t is 4 bytes

On Windows `wchar_t` is 2 bytes, on Linux and macOS 4. What this build changes for it
in the program code:

- `sizeof(x)/2` as the length of a `wchar_t` array is `sizeof(x)/sizeof(wchar_t)`;
  `calloc(n, 2)` and `memcpy(..., 2*n)` of wide text likewise. On Windows these are
  the same numbers.
- KILP.DAT of the individual competition stores its text fields as UTF-16LE through
  a field table (`Hk/HkDat.cpp`); `include/wtext16.h` converts when packing and
  unpacking, so the file is byte for byte the Windows format. The relay programs
  store narrow text and are not affected.

- Workstation messages are the bytes of `combufrec` (`Hk/HkDef.h`), which Windows
  workstations, the webadmin and programs outside this repository read as Windows
  lays them out. Their character fields (`d.sra`, `d.lm`, `emitvatp.rata`) are of
  type `wchar16` from `include/wtext16.h`: `wchar_t` on Windows, so nothing changes
  there, and 2 bytes on Linux and macOS, which convert when they write or read them
  (`w16ncpy`, `w16towcs`). The status character and the shooting penalties that
  `VAIN_TULOST` carries in its time field, and the file name of a file transfer, are
  written and read the same way. `Hk/HkCom32.cpp` fails to compile if the size of a
  message structure differs from the Windows one. The relay programs' messages
  have no wide text.

Other binary files with `wchar_t` in their records still need the same review.

## Defects found on the way

Building and running the programs on Linux showed these. They are in the Windows
programs too; the port keeps the Windows behaviour and does not fix them:

- `Hk/HkApu.cpp`, `maaraa_piste`: `Sarjat[...].valuku` is compared with 0, but it is
  an array, so the test is always false or always true; `valuku[k_pv]` was probably
  meant.
- `Tp/TpLaitteet.cpp`: `PYYNTOVIIVE=` in the settings never reaches the reader code,
  which has its own static `pyyntoviive` (now `laite_pyyntoviive`).
- `Tp/TpLaitteet.cpp`, MTR "clear memory": `memcpy(san, L"/CL", 3)` copies 3 bytes
  of a wide literal into a narrow command, so the device gets `/`, NUL, `C`.
- `Juk/VTulostus.cpp`, club list: `wmemmove((wchar_t *)lp+1, ...)` moves an array of
  pointers by one `wchar_t` instead of one element.
- `HkConsole/HkCons0.cpp:433`: `memmove(jrj+l+1, jrj+l, 2*(...))` moves half of an
  `INT` array range.
- `tputilv2/dbindex.cpp`, `searchix`: when the key is smaller than every key in
  the index, `ip -= idx->recl` points before the array and 4 bytes are read from
  there (adding a competitor to an empty KILP.DAT, AddressSanitizer).
- AddressSanitizer stops at `tputilv2/xmlparser.cpp:41` (`new[]` released with
  `delete`) and `HkConsole/HkKilp.cpp:906` (`Sarjat[Sarja()]` with no class yet,
  index -1). Run with `ASAN_OPTIONS=alloc_dealloc_mismatch=0` to get past the first.
