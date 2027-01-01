# REST API: risks of the in-process implementation compared with a UDP-only design

Implementation memo, written 2026-12-26. Language: English (the other REST API memos,
`doc/rest-api-toteutus.md` and `doc/rest-api-vaatimukset.md`, are in Finnish).

## 1. Scope and sources

The memo assesses problems that the REST API built into HkKisaWin and ViestiWin (C++, branch
`feature/rest-api-phase5`, revision `2cb970d`) may contain, and what they would mean for timing.
It compares each one with a design in which the program is reached only through its own UDP
messages over the network, as in the Java proof of concept on branch
`poc-on-crossplatform-compilation-and-network-level-java-support` (revision `5027805`, `webadmin`
and `pirila-comm`).

Each statement carries its basis, following the five kinds of knowledge in `AGENTS.md`:

| Tag | Meaning |
|---|---|
| **[code]** | read in the current code (kind A) |
| **[measured]** | measured and recorded in `doc/rest-api-toteutus.md` (kind A at that revision) |
| **[H-NNN]** | audit finding in `doc/arkkitehtuuri/rekisteri/havainnot.md`; every finding named here has `tila` = `avoin` (kind C) |
| **[inferred]** | my reasoning from the code or a finding; not shown by running the program |

No new tests were run for this memo. The recommendations in section 6 are proposals (kind E),
not decisions.

The architecture choice itself was made in owner decision K25 (`doc/rest-api-vaatimukset.md`,
chapter 10): the API is built into the program in C++ so that ranking and statistics are not
implemented twice. This memo does not reopen that decision; it records the residual risks and
how deployment reduces them.

## 2. Summary

- The largest risks do not come from careless code in the REST units but from running them in
  the same process as timing: a crash, a hang or a long lock in the API is a crash, hang or delay
  of the timing program.
- A UDP-only design isolates timing from these, but moves the risk to data integrity: the
  receiving program writes an incoming stage block as it is, without the checks the program makes
  for its own changes. Integrity errors show up as wrong results, which are harder to notice
  during a competition than a crash.
- Both designs share the open findings of the program's own data transfer (H-007, H-016, H-029,
  H-032, H-033). The UDP design does not remove them; all its changes go through exactly that
  receive path.
- Running the API on a dedicated API machine (`entry.source = replica`, already implemented and
  tested with two programs, `doc/rest-api-toteutus.md` 13.10) gives the timing machine the
  isolation of the UDP design: it receives the API's changes only as UDP messages from a normal
  peer. The logic still exists once.

## 3. State of the code

Size: about 19,000 lines in `Tp/Rest*`, `com/Rest*` and the document units, and about 5,900 lines
of adapters that touch program data (`Hk/HkRest.cpp`, `Hk/HkRestDoc.cpp`, `Juk/VRest.cpp`,
`Juk/VRestDoc.cpp`, `*Seuranta.cpp`, `com/RestApp.cpp`, `com/RestDocWorker.cpp`) **[code]**.

Protection already in place **[code]**:

- The server limits connections (`server.max_connections`, 503 above it), request size, request
  and idle time, and catches exceptions per connection thread (`com/RestServer.cpp`).
- Program locks are taken through guards (`rest::CsGuard`), in the program's order (`tall`, then
  `kilpdat`); levels left held by an exception passing through the print pipeline are given back
  (`rest::CsOwnedRestore`, `Hk/HkRestDoc.cpp`).
- The save-path hooks swallow every failure so that a save is never stopped (`restTallennus`,
  `Hk/HkRest.cpp:1978`). On shutdown the hooks are detached and their memory is kept for threads
  that may still run (`hkRestStop`).
- Shutdown waits a bounded time (loader 5 s, server `stopWaitMs`) and abandons threads that do not
  end instead of freeing memory they use.
- Review findings of PRs #113, #114 and #118 are fixed (lock left held on an exception, unsafe
  defaults, unbounded shutdown wait, unbounded request log; `doc/rest-api-toteutus.md` chapters
  11 and 12.13).

The risks below are therefore mainly structural or inherited from the program.

## 4. Risks and their effect in the two designs

### 4.1 Memory error or crash in API code

- **In-process:** brings the timing program down with it: chip reading, data transfer and saving
  stop. This is the most serious risk. The code is C++03 compiled by two compilers; the classic
  `bcc32` needs `#pragma pack(push, 8)` around the REST headers, and breaking that rule would
  shift fields between translation units without a compiler error **[code]**.
- **UDP-only:** only the separate application stops. Timing continues.

### 4.2 Program hang (deadlock)

- **In-process:** an HTTP thread takes the program's `tall` lock and writes through the program's
  own path (`tallenna` with `kielto = -1`, then `laheta`). That path has routes to message boxes
  shown while locks are held: a full memory queue with `COMFILE=EI` (H-021), `SendMessage` under
  the lock (H-009) and the "exit program" dialog on a disk error (H-153). The API adds one more
  thread that can reach them, and the batch call (`POST /api/v1/dns`, up to 500 entries) raises
  the write rate **[inferred]**. The effect is that the whole program freezes.
- **UDP-only:** the application cannot hold the program's locks. Its messages are applied by the
  program's receive thread, which reaches the same routes in the same situations (H-021, H-153).
  The risk does not disappear, but it does not grow.

### 4.3 Lock hold time and CPU load

- **In-process [measured]** (`doc/rest-api-toteutus.md` 9.12 and 12.16):
  - read responses hold the lock at most 2–14 ms;
  - capturing a result list holds it at most 47 ms (individual); a 3000-team relay PDF capture
    48–63 ms, above the 50 ms target;
  - the program used 13–77 % of one core under API load;
  - the data-transfer acknowledgement delay was the same as without the API (individual 95th
    percentile 66–67 ms);
  - producing PDF lists raised the 95th percentile of `standings` responses from 103 to 176 ms.
- Long holds also widen the window of H-007: the receive thread reads a record before taking the
  lock, so the longer the lock is held elsewhere, the more likely a concurrent local change is
  undone **[inferred from H-007]**.
- **UDP-only:** no read load in the timing program. Writes are ordinary received packets with the
  same H-007 window as a change from any workstation.

### 4.4 Write throughput

- **In-process:** a write is applied directly, outside the receive queue. A batch of 500 marks
  does not delay other stations' messages.
- **UDP-only:** the program queues only one unprocessed incoming packet at a time for the whole
  program (`doc/arkkitehtuuri/tiedonsiirto.md`, "Frame and acknowledgement"). Each change is a
  separate acknowledged packet; 500 marks take roughly half a minute to a minute **[inferred from
  the measured acknowledgement delay]**, and meanwhile they compete with finish and split
  messages.

### 4.5 Data integrity

- **In-process:** changes use the program's own functions and checks (`set_tark`, `tall_asakot`,
  `tallenna`). Two weak points **[code]**:
  - some globals are read without a lock (H-010, comment at `Hk/HkRest.cpp:59`); this can give a
    momentarily wrong value in a response but does not corrupt stored data;
  - with `kielto = -1` the program moves a card from another competitor without asking, so the
    API checks the holder itself (`bdg2kno`); if that check failed, the card would move silently.
- **UDP-only:** the receiving program writes the incoming stage block as it is (`tark_kilp`,
  `Hk/HkCom32.cpp:242`):
  - the stage index and the competitor number are not checked on receipt (H-033, H-022);
  - the last arrival wins (H-016);
  - a block sent from the application's own, possibly stale copy can undo newer data;
  - for shooting penalties the result is not recalculated unless the sender does it, because the
    program recalculates only in its own save (`kilptietue::tall_asakot`, `Hk/HkTls.cpp:965`).
  The integrity risk is larger in this design.

### 4.6 Attack surface

- **In-process:** the HTTP parser and JSON reader are C++ inside the timing program. Mitigations:
  Caddy in front, listening only on `127.0.0.1` or the internal network, API keys, and the review
  verdict that parser and limits are sound (`doc/rest-api-toteutus.md` 11.1). A memory error in the
  parser would still be a remotely triggered crash of a timing machine **[inferred]**.
- **UDP-only:** HTTP is handled in a memory-safe language in another process. The timing program
  is reachable only over UDP, which has no authentication (H-029) and has open P1 findings in its
  receive path (H-032 overflow, H-033). Those exist today in both designs. Overall this design
  isolates better, provided the user network is separated from the timing network.

### 4.7 Changes to shared production code

- **In-process:** the API work changed code that runs even when the API is off **[code]**:
  - the print pipeline: `Hk/HkTulostus.cpp`, `Juk/VTulostus.cpp`, `Hk/HkXml_IOF30.cpp`,
    `Juk/VXml_IOF30.cpp`, `tputilv2/Wrttext.cpp` (read-only mode, document sink, PDF);
  - save hooks in `PUTREC`, `addtall`, `deltall` (empty when the API is off);
  - link state in `Tp/TpComY.cpp` (a few word-sized writes per message).
  The hooks are small. The print pipeline changes can regress ordinary printing and automatic file
  output also for users who never enable the API **[inferred]**.
- **UDP-only:** no change to the timing program is needed.

### 4.8 Memory in a 32-bit process

- **In-process:** response cache, read models, event buffer and PDF production share the
  program's address space (about 2 GB). Measured growth under load was 5–16 MB **[measured]**. If
  memory still ran out, the program's own code could fail or leave a save half done
  **[inferred]**.
- **UDP-only:** separate memory.

### 4.9 Start-up and shutdown

- **In-process:** closing the program waits for API threads (loader up to 5 s, server
  `stopWaitMs`). A thread stuck in a program lock is abandoned, so closing can be delayed; this
  resembles H-167 but is bounded **[code]**.
- **UDP-only:** the separate application does not affect closing.

### 4.10 Maintenance and correctness

- **In-process:** calculation, checks and record layout exist once.
- **UDP-only:** they must be written a second time: record layout constants, penalty calculation,
  relay records and messages, and for read endpoints ranking and statistics (K25 estimate: 2–3
  months). A change in the C++ record layout breaks the application silently.

### 4.11 Overview

| Risk | Better in |
|---|---|
| 4.1 crash, 4.3 lock and CPU, 4.6 attack surface, 4.7 shared code, 4.8 memory, 4.9 shutdown | UDP-only (isolation) |
| 4.2 hang | UDP-only, partly (inherited routes remain) |
| 4.4 throughput, 4.5 integrity, 4.10 maintenance | in-process |
| H-007, H-016, H-029, H-032, H-033 | neither: shared |

## 5. Effect of the dedicated API machine

With `entry.source = replica` the API runs in a separate HkKisaWin or ViestiWin connected to the
timing machine by the program's own data transfer (`doc/api/deploy/README.md` sections 1 and 8.2).
Then:

- 4.1, 4.2, 4.3, 4.6, 4.8 and 4.9 affect the API machine, not the timing machine;
- the timing machine receives the API's changes as UDP messages from a full peer whose copy is
  complete and whose writes were checked by the program's own code, so 4.5 keeps the in-process
  checks; the shared findings H-007, H-016 and H-022 apply as for any workstation;
- 4.4 changes: writes reach the timing machine through its receive queue, so a large batch is
  limited by the same one-packet-at-a-time rate as in the UDP design;
- 4.7 remains: it concerns the program binary on every machine.

Nothing in the code prevents running the API on the timing machine (review note H3,
`doc/rest-api-toteutus.md` 11.1); separation relies on the deployment guide.

## 6. Recommendations (proposals, kind E)

1. **Run the API on a dedicated API machine, not on the timing machine or a timing workstation.**
   Use `entry.source = primary` only in a small competition with a single machine. Added to the
   deployment guide (`doc/api/deploy/README.md` section 1.1 and checklist, user manual page
   `docs-site/docs/rest-api/kayttoonotto.md`).
2. **Add the print pipeline to regression testing:** ordinary printing and automatic file output
   with the API off, in both programs, before a release (4.7).
3. **Reduce the relay PDF capture lock** (48–63 ms against the 50 ms target), for example by
   capturing large classes in parts (4.3).
4. **Limit batch entries when the timing machine uses the memory queue** (`COMFILE=EI`): the warning
   dialog of H-021 can appear while locks are held. Prefer a disk queue (`COMFILE`) on machines
   that receive API writes (4.2). Added to the deployment guide.
5. **Fix H-032 and H-033 (P1) first.** They concern both designs, and the UDP design depends
   entirely on that receive path.

## 7. Not verified

- No crash, hang or memory exhaustion of the API was provoked; 4.1, 4.2 and 4.8 are reasoning from
  the code and the findings.
- The H-007 effect of long locks (4.3) has not been measured.
- The batch duration over UDP (4.4) is calculated from the measured acknowledgement delay, not run.
- The UDP-only column describes the proof of concept as read at `5027805`; it was not run for
  this memo.
