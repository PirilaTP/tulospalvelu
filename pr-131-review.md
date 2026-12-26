## Review of #131 (head `30c2f913`)

There are two problems to fix before merging, both about the self-hosted runner in a public repository (findings 1 and 2). The tests themselves passed on this head in CI.

### 1. A manual run can execute a program built from someone else's code

`.github/workflows/gui-e2e.yml`, step "HkKisaWin.exe from the latest Build run"

- The step takes the newest `windows-gui-win32` artifact from any completed Build run, then runs it on the self-hosted machine.
- It does not check which repository, branch or event produced it, and it accepts failed runs too.
- The fork restriction on the `gui` job does not protect this step, because a pull request can change the workflow file that contains it.

Fix: accept only successful `push` or `workflow_dispatch` runs whose `head_repository` is this repository, preferably from the same branch.

### 2. Screenshots of the whole desktop are uploaded as artifacts

`TPsource/V52/Tests/gui/hkkisawin.py` (`screenshot`) and `explore.py`

`ImageGrab.grab()` captures everything on the runner's screen, not just HkKisaWin, so anything open there would be in an artifact of a public repository. Fix: capture only the program's own windows.

### 3. The failure screenshot is taken too late

`TPsource/V52/Tests/gui/test_two_hkkisawin.py` (`run`)

`super().run()` already runs the cleanups that kill both HkKisaWin processes, so `failure.png` cannot show them. I confirmed the order with a small `unittest` example. Fix: take the screenshot in a cleanup registered after the `stop` cleanups, so that it runs first.

### 4. The firewall rule is wider than the tests need

`.github/self-hosted-runner.md`, section 5.7

The rule allows inbound UDP to HkKisaWin from any network, but the tests use only `127.0.0.1`. Please limit it to local traffic. The same instructions turn off the screen lock, so that machine should be physically protected.

### Smaller points

- After a restart, `start()` returns at once because `COMFILE.DAT` already exists. The test still works, since it waits for the data.
- This branch is stacked on #130, so the points reported there and on #128 and #129 are here too.

### What I checked

- The manual Build run on `30c2f913` passed all six jobs, including the new GUI tests.
- I read the workflows, the test code and the runner instructions.

### Not checked

I did not run the GUI tests locally, and I did not check the `.dfm` control matching against a running program.
