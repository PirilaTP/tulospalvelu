## Review of #128 (head `12871862`)

The Windows programs look unaffected, but there is one bug on Linux and macOS that I would fix before merging.

### 1. `laina` is read and written wrongly on Linux and macOS

`TPsource/V52/Hk/HkDat.cpp:283` (pack) and `:343` (unpack).

`kilppvtp::laina` is `wchar_t[2]`, but it is still copied with `memcpy(..., fld->size*fld->count)`, which is 4 bytes. Where `wchar_t` is 4 bytes:

- on reading, both characters of the file go into `laina[0]`, and `laina[1]` is not filled;
- on writing, `laina[1]` is not saved, so a change to the rental-card mark is lost;
- workstation messages that use `pack0`/`unpack0` carry the same error.

The bytes on Windows are correct. Suggested fix, the same helpers the text fields already use:

```cpp
// pack0
wtext_pack(buf + fld->bufpos, laina, fld->count);
// unpack0
wtext_unpack(laina, buf + fld->bufpos, fld->count);
```

`keskhyl` (`:292` and `:351`) uses the same `memcpy` pattern. It gives the right result for BMP characters on a little-endian machine when the field starts as zero, but I would convert it the same way (`&keskhyl`).

The unit tests do not cover either field. A round-trip test of `kilppvtp::pack0`/`unpack0` would catch this. I found this by reading the code; I did not run it on Linux.

### 2. CI has not built this PR

The base is `merkistot-utf8-bom`, and the build workflow only runs for pull requests to `main`. Only the docs build has run: neither the new POSIX job nor the Windows jobs. Please check that they pass after retargeting to `main`.

### 3. Smaller points

- The existing defects listed in the description are not yet in the registers. `AGENTS.md` asks for the register row first.
- The description gives both 46 and 69 unit test cases. I got 71.
- A trial merge with #120 has one conflict, in the include lines of `Hk/HkEmit.cpp`. Keeping the includes from #120, written with `/`, should resolve it. I did not build the merged result.

### What I checked on Windows (compared with #127, head `82926011`)

- All console solutions (MSVC) and GUI projects (C++Builder 12) build.
- `TpTest`: 71 of 71 test cases pass (MSVC).
- `merkistot.py tarkista` passes.
- MSVC: 48 of 251 objects differ. The code changes come from the named `autofileparam` types, the new record packing and message conversion, `ftell` replacing `fgetpos`, and small edits in `Inputstr.cpp`, `poistano.cpp` and `wcr2oem.cpp`. I found no change in normal behaviour.
- C++Builder: 13 of 405 objects differ. I inspected the bytes of five of them, and they fit the source changes.
- The relay competitor record stores text as `char`, so point 1 does not apply to it.

### Not checked

- Nothing was run on Linux or macOS.
- I did not review most of the new `posix/` layer.
- Messages between a Linux station and a Windows station were not tested.
