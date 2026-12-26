## Review of #129 (head `a73e0d71`)

There is one bug that I would fix before merging: typed, pasted or piped input can be silently lost. The PR changes only files under `posix/`, so the Windows programs are not affected.

### 1. Input beyond 64 bytes in one read is thrown away

`TPsource/V52/posix/keys.cpp:154-160`

- Both readers take up to 256 bytes at a time (`terminal.cpp:366`, `console_stdio.cpp:108`).
- `tp_keys_feed` first copies them into the 64-byte decoder buffer and drops whatever does not fit, without any message.
- I compiled `keys.cpp` on Windows with a small test stub: 200 characters in one read gave 64 key events. The other 136 were gone.
- This affects pasting into the terminal and scripts that pipe input. The version in #128 read at most 64 bytes at a time, so it lost nothing.

Suggested fix: read at most `sizeof(decoder.buf) - decoder.n` bytes, or feed and decode in a loop until all the input is used. A test with a long input would cover it.

### 2. CI has not run the new code

The base is `linux-build`, so only the docs build ran. The extended smoke test has not run in CI.

### 3. Smaller points, from reading the code only

- Screen writes are not synchronized: the render thread, `tp_term_title` (`terminal.cpp:344`) and `restore` (`:67`) write to the terminal without a shared lock. A title change or an exit during a redraw could leave stray characters or a garbled screen.
- Commands that the programs start with `system` or `_wsystem` probably inherit the raw terminal and the blocked Ctrl-C and termination signals (`terminal.cpp:323`).

This branch is stacked on #128, so the `laina` bug reported there is here too until it is fixed there.

### Not checked

I did not run anything on Linux or macOS. The terminal display and the smoke test are untested by me.
