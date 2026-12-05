# Test Report

Environment actually used: Ubuntu 24.04 userland, g++ 13.3.0, GNU Make 4.3, Linux kernel 6.18 (virtual machine), **1 online CPU**, commands run as **root** (permission tests were additionally run as user `nobody` with `setpriv`). Tests were run on 28 Nov 2026 (sandbox clock). Nothing below was invented: each line is copied from the saved result files in `tests/`.

## 1. Summary

| Suite | How to run | Result |
|---|---|---|
| Unit tests (23) | `make test` | as root: 22 passed, 0 failed, 1 skipped (U23 needs a non-root user); as `nobody`: **23 passed, 0 failed** |
| Integration tests (real processes) | `bash tests/integration_tests.sh` | **29 passed, 0 failed, 1 NOT TESTED** (I05b) |
| Real-terminal (pty) tests | `python3 tests/pty_test.py` | **4 passed, 0 failed** |
| Sanitizers | unit tests + monitor built with `-fsanitize=address,undefined` (includes LeakSanitizer) | no errors, no leaks reported (22 passed, 1 skipped as root; one-shot and interactive run exit 0, nothing on stderr) |
| Compiler warnings | `-Wall -Wextra -Wpedantic` | 0 warnings |

**NOT TESTED / honest gaps**
* I05b - state **D** (uninterruptible disk sleep) could not be produced on the test machine. Classification of `D` is only covered by a synthetic unit test (U12), not by a live process.
* Only a 1-CPU machine was available: "one busy core = ~100 %" was observed (99-100 %), but the multi-core scaling (x online CPUs) is verified by unit tests (U08, U09) with 4 CPUs, not on a real multi-core machine. With 2 `yes` processes on this 1-CPU VM each showed ~50 % - that is correct behaviour (they share one core).
* The test harness drives the monitor through pipes and a pseudo-terminal, not a human at a GUI terminal emulator. Please run both demos once yourself on your own Ubuntu machine.
* Slides PDF, GitHub commit history and the weekly teach-backs are not produced by this work.

## 2. Mapping of the 25 required tests

| # | Required test | Result | Evidence (test IDs) |
|---|---|---|---|
| 1 | Project builds | PASS | I01 |
| 2 | Listing shows real processes | PASS | I02, U17 |
| 3 | PID and PPID correct | PASS | I02 (compared with `ps`), U17 |
| 4 | Names with spaces/parentheses | PASS | U02, U03, I04 (real process `a (b) c`) |
| 5 | RSS read correctly | PASS | I03 (equals VmRSS), U17 |
| 6 | States R/S/D/Z/T | PARTIAL: R, S, T, Z PASS (I05, I14); **D NOT TESTED live** (only U12) | I05, I14, I05b |
| 7 | Memory summary | PASS | I06, U06, U17 |
| 8 | State counts consistent | PASS | I07, U12 |
| 9 | Refresh interval works | PASS | I24, I20, I27 |
| 10 | Disappearing process does not crash | PASS | I13, U18, U20 |
| 11 | CPU after two samples | PASS | I08, U09 |
| 12 | First-sample division by zero prevented | PASS (unit level; the live screen only starts after a 2-sample baseline) | U08, U09 |
| 13 | Sorting | PASS | I09, U10 |
| 14 | Name filtering | PASS | I10, U11 |
| 15 | User filtering | PASS | I11, U11 |
| 16 | SIGTERM with confirmation | PASS | I16, I16a, I22 |
| 17 | SIGSTOP / SIGCONT | PASS | I19, U22 |
| 18 | Priority handles permission failures | PASS (as `nobody`) | I21, U23, I22 |
| 19 | Tree uses PPID | PASS | I12, U13 |
| 20 | Alerts | PASS | I23, U15 |
| 21 | Logging | PASS | I17, I18, U14, U16 |
| 22 | Zombie genuinely observed | PASS | I14 |
| 23 | waitpid() removes zombie | PASS | I15 |
| 24 | Resource cleanup | PASS | U19 (fd count constant over 300 scans), I26, sanitizer run |
| 25 | `yes > /dev/null &` demo | PASS | I16 |

## 3. Integration tests (copied from the run)

| ID | Purpose | Result | Evidence |
|---|---|---|---|
| I01 | Project builds with make, zero warnings (-Wall -Wextra -Wpedantic) | PASS | bin/procmon and bin/zombie_demo created, no warning/error lines |
| I02 | Process listing shows real processes with PID and PPID | PASS | monitor row:     939     890 S root          0.0      1724  sleep / ps says PPID=890 |
| I03 | RSS column equals VmRSS from /proc/<pid>/status | PASS | monitor RSS=1724 kB, /proc says 1724 kB |
| I04 | Process name containing spaces and parentheses is parsed correctly | PASS | kernel comm='a (b) c'; monitor row:     956     890 S root          0.0      1724  a (b) c |
| I05 | States R (yes), S (sleep) and T (SIGSTOPped sleep) are shown correctly | PASS | yes=R sleep=S stopped sleep=T |
| I05b | State D (uninterruptible disk wait) observed live | NOT TESTED | cannot create a D-state process reliably here; classification of 'D' is covered only by synthetic unit test U12 |
| I06 | Memory summary shows Total/Used/Free(/Available) from /proc/meminfo | PASS | Memory: Total 3.90 GiB / Used 239 MiB / Free 3.73 GiB / Available 3.66 GiB   (Used = Total - Available)  / /proc/meminfo MemTotal=4087660 kB (=3.90 GiB) |
| I07 | State counts add up to the process total and Stopped(T) counts the stopped sleep | PASS | States: Running(R) 2 / Sleeping(S) 27 / Disk-wait(D) 0 / Stopped(T) 1 / Zombie(Z) 0 / Idle(I) 29 / Other 0 / total=59 sum=59 |
| I08 | CPU% of 'yes' is near 100% for one busy core after two samples | PASS | yes PID 963 shows 99.0% (cpus online: 1) |
| I09 | Sorting works: PID asc/desc, memory desc, CPU desc (yes first), name asc | PASS | pid asc first=1, pid desc first=998, mem 30548>=5756, top cpu=yes, names 9 <= c |
| I10 | Name filter (case-insensitive) shows only matching processes | PASS | filter 'YES' -> 1 row(s), names: yes |
| I11 | User filter by name and by numeric UID; other users excluded | PASS | 'nobody' row:    1041     890 S nobody        0.0      1728  sleep ; --user 65534 finds it; --user root does not |
| I12 | Tree view shows child under its parent using PPID (ancestors kept when filtering) | PASS |  1061 890 S root 0.0 3364 `- bash; 1062 1061 S root 0.0 1728 `- sleep; |
| I13 | Monitor survives processes appearing/disappearing during scans (400 short-lived processes, 5 runs) | PASS | all runs exit 0, nothing on stderr (plus unit tests U18, U20) |
| I14 | Zombie child is shown in the monitor with real state Z, parent alive (teacher DEMO 2, step 1) | PASS | child PID 1492, parent PID 1490; ps says STAT=Z; monitor row:  1492 1490 Z root 0.0 0 zombie_demo |
| I15 | After waitpid() the zombie entry disappears (teacher DEMO 2, step 2) and the EXIT is logged | PASS | ps: no such process; monitor: Zombie(Z) 0; log: [EXIT] pid=1492 start=11394 name="zombie_demo" (last state Z) |
| I16a | Answering 'n' at the confirmation prompt sends nothing | PASS | message shown: cancelled - no signal was sent; process was still running before the second attempt |
| I16 | TEACHER DEMO 1: yes found by name, CPU ~100%, SIGTERM after confirmation, process verifiably gone | PASS | PID 1523 CPU seen up to 100.0%; monitor said: OK: SIGTERM sent to PID 1523 and the p; kill -0 now fails |
| I17 | Log file records the user-issued action and the process exit with timestamps | PASS | 2026-11-29 04:39:25 [ACTION] user requested SIGTERM for pid=1523 start=11838 name="yes" -> OK: SIGTERM sent to PID 1523 and the process has exited;2026-11-29 04:39:25 [EXIT] pid=1523 start=11838 name="yes" (last state R); |
| I18 | First scan is a baseline: processes that already existed (like yes PID 1523) are not logged as START | PASS | baseline line present; no START for PID 1523 |
| I19 | SIGSTOP puts a process in state T and SIGCONT resumes it (checked from /proc after each action) | PASS | OK: SIGCONT sent to PID 1553: state ;OK: SIGCONT sent to PID 1553: state is now R (running again);OK: SIGSTOP sent to PID 1553: state ;OK: SIGSTOP sent to PID 1553: state is now T (stopped); |
| I20 | PID 1 refused; invalid PID / interval / nice input rejected with clear messages; no crash | PASS | 8 invalid inputs all produced the expected error text |
| I21 | As a normal user: raising nice works (verified), lowering it and changing another user's process fail with a permission message | PASS | >> NOT DONE: permission denied: normal users can only RAISE the nice value (lower priority) of their own proce;>> OK: nice value of PID 1593 changed from 0 to 5 (verified); |
| I22 | Signalling another user's process fails with EPERM message and the process stays alive (no false success) | PASS | >> NOT DONE: permission denied: you cannot send SIGTERM to PID 964 (it belongs to another user; root would be required) |
| I23 | CPU alert fires exactly once for a process that stays above the threshold for ~6 scans (no flooding) | PASS | yes PID 1622: 1 CPU alert(s); duplicate identical CPU alerts: 0; memory alerts for other processes: 7 |
| I24 | Refresh interval is honoured (2 s -> 4-5 refreshes in 9 s) | PASS | snapshots in 9 s: 4 |
| I25 | No busy loop: the monitor sleeps between refreshes (low CPU use) | PASS | monitor used 0 clock ticks (0.00 s CPU) in 9 s |
| I26 | No file-descriptor leak while running: open fds unchanged between refreshes | PASS | fds at start: 4, after 4 refreshes: 4 |
| I27 | Bad command-line values are rejected (exit 2); --help works (exit 0) | PASS | exit codes: interval 0 -> 2, interval abc -> 2, unknown option -> 2, --help -> 0 |
| I28 | Built-in help covers /proc, PID/PPID, states R/S/D/Z/T, CPU formula, signals, zombie vs orphan, lifecycle demo | PASS | 4 help pages displayed, all keywords present |

## 4. Unit tests - run as root
```
[PASS] U01  stat parse: plain process, field positions (state, ppid, utime, stime, nice, start, rss)
[PASS] U02  stat parse: name with spaces and parentheses
[PASS] U03  stat parse: name that imitates later fields "x) S 9 (y"
[PASS] U04  stat parse: malformed / truncated input is rejected (no crash)
[PASS] U05  status parse: Uid and VmRSS; kernel thread without VmRSS
[PASS] U06  meminfo parse and Used = Total - Available (Free != Available)
[PASS] U07  /proc/stat total: sums 8 columns, ignores guest columns and cpuN lines
[PASS] U08  CPU formula: value, division by zero, backwards counters, clamp
[PASS] U09  CpuTracker: first sample invalid, second valid, PID reuse invalid, too-soon sample reuses value
[PASS] U10  sorting by CPU, memory, PID, name, ascending and descending
[PASS] U11  filtering by name (case-insensitive), user name, numeric UID and state
[PASS] U12  state counts R/S/D/T/Z are separate and add up to the total
[PASS] U13  process tree: PPID links, missing parent, parent cycle, filter keeps ancestors
[PASS] U14  Watcher: baseline has no START; START, EXIT, Z-state change, PID reuse
[PASS] U15  Alerts: fire once per crossing, re-arm after dropping; memory alert; no CPU alert without valid sample
[PASS] U16  Logger writes timestamped lines to the file
[PASS] U17  real /proc: this test process is listed with correct PID, PPID, name, state, RSS, user
[PASS] U18  real /proc: a PID that does not exist is reported as Vanished (no crash)
[PASS] U19  resource cleanup: file descriptor count is unchanged after 300 scans
[PASS] U20  a process that disappears mid-scan does not crash the scanner (200 short-lived children)
[PASS] U21  control safety: PID 1 and the monitor itself are never signalled or re-niced
[PASS] U22  control on a real child: SIGSTOP -> T, SIGCONT -> running, PID-reuse refused, SIGTERM -> exits
[SKIP] U23  priority: raising nice works and is verified; lowering it fails with a permission message for normal users  (SKIP: running as root, lowering nice is allowed (re-run as a normal user to test the permission error))
```
## 5. Unit tests - run as user nobody
```
[PASS] U01  stat parse: plain process, field positions (state, ppid, utime, stime, nice, start, rss)
[PASS] U02  stat parse: name with spaces and parentheses
[PASS] U03  stat parse: name that imitates later fields "x) S 9 (y"
[PASS] U04  stat parse: malformed / truncated input is rejected (no crash)
[PASS] U05  status parse: Uid and VmRSS; kernel thread without VmRSS
[PASS] U06  meminfo parse and Used = Total - Available (Free != Available)
[PASS] U07  /proc/stat total: sums 8 columns, ignores guest columns and cpuN lines
[PASS] U08  CPU formula: value, division by zero, backwards counters, clamp
[PASS] U09  CpuTracker: first sample invalid, second valid, PID reuse invalid, too-soon sample reuses value
[PASS] U10  sorting by CPU, memory, PID, name, ascending and descending
[PASS] U11  filtering by name (case-insensitive), user name, numeric UID and state
[PASS] U12  state counts R/S/D/T/Z are separate and add up to the total
[PASS] U13  process tree: PPID links, missing parent, parent cycle, filter keeps ancestors
[PASS] U14  Watcher: baseline has no START; START, EXIT, Z-state change, PID reuse
[PASS] U15  Alerts: fire once per crossing, re-arm after dropping; memory alert; no CPU alert without valid sample
[PASS] U16  Logger writes timestamped lines to the file
[PASS] U17  real /proc: this test process is listed with correct PID, PPID, name, state, RSS, user
[PASS] U18  real /proc: a PID that does not exist is reported as Vanished (no crash)
[PASS] U19  resource cleanup: file descriptor count is unchanged after 300 scans
[PASS] U20  a process that disappears mid-scan does not crash the scanner (200 short-lived children)
[PASS] U21  control safety: PID 1 and the monitor itself are never signalled or re-niced
[PASS] U22  control on a real child: SIGSTOP -> T, SIGCONT -> running, PID-reuse refused, SIGTERM -> exits
[PASS] U23  priority: raising nice works and is verified; lowering it fails with a permission message for normal users
```
## 6. Real terminal (pty)
```
[PASS] P01  Real terminal: single key presses (t = tree, o = reverse order, q = quit) work without Enter; screen redrawn in place
        evidence: saw 'view TREE'=True, 'Sort: CPU asc'=True, cursor-home code=True, exit status=0
[PASS] P02  Terminal settings (echo + line mode) are restored after 'q'
        evidence: c_lflag ECHO=True ICANON=True
[PASS] P03  Ctrl-C: monitor stops cleanly (exit 0) and restores the terminal
        evidence: exit=0; 'Monitor stopped' printed=True
[PASS] P04  Help pages (h) and the name-filter prompt (f) work in a real terminal
        evidence: help text seen=True, filter result line seen=True

PTY SUMMARY: 4 passed, 0 failed
```
## 7. Bugs found and fixed while testing
* Test-script problems (not program bugs): two `yes` processes on a 1-CPU VM split the CPU (~50 % each) - the test now stops the first one; after `SIGCONT` a process can legitimately be `R` for a moment, so the test accepts R or S; unprivileged test runs now use per-user temp files.
* Improvement: START log lines now include the process state, so a child that is already a zombie when first seen is clearly visible.
