# Code Explanations (every file) - read this before the viva

You must be able to explain the code line by line (Common Rules). Read each file in the order below, with this page open.

| File | What it does | Key ideas to explain |
|---|---|---|
| `include/raii.hpp` | `UniqueFd` closes a file descriptor in its destructor; `DirHandle` calls `closedir`; `readWholeFile()` opens, reads in a loop and returns 0 or `errno`. | RAII: the resource is released automatically on every return path, so nothing leaks. `EINTR` = interrupted by a signal, just retry. `ESRCH` = process died while reading. |
| `include/proc_reader.hpp`, `src/proc_reader.cpp` | Data structures (`ProcessInfo`, `ProcId`, `MemInfo`) and everything that reads `/proc`. | `parseStatText`: find first `(` and **last** `)`; comm is between; split the rest; field N is `words[N-3]`. `readProcess` returns Ok/Vanished/Denied/Malformed. `scanProcesses` lists numeric folders of `/proc`. `UserCache` uses `getpwuid_r` (thread-safe) once per UID. |
| `include/cpu_tracker.hpp`, `src/cpu_tracker.cpp` | CPU % per process. | Remember last sample per PID with its start time; new sample - old sample; formula; guards: first sample, `delta_total == 0`, counters going backwards, PID reuse, samples < 0.2 s apart, clamp to cpus*100. |
| `include/process_view.hpp`, `src/process_view.cpp` | Filter, sort, state counts. | `std::stable_sort` with a comparator; tie-break by PID; unknown CPU sorts as lowest; D counted separately. |
| `include/process_tree.hpp`, `src/process_tree.cpp` | Tree from PPID. | Map PID -> index; children lists; roots = PPID 0 / missing parent / self-parent; recursive print with prefixes `\|- ` and `` `- ``; `visited` array prevents printing twice -> cycles cannot loop; filter keeps ancestors. |
| `include/control.hpp`, `src/control.cpp` | Signals and priority with safety checks. | `verifyIdentity` (PID + start time), protected PIDs, `kill()` result via `errno` (EPERM, ESRCH), then re-read `/proc` to prove the effect. `getpriority` can return -1 legitimately, so set `errno = 0` first. `setpriority` fails with EACCES for normal users lowering nice. |
| `include/logger.hpp`, `src/logger.cpp` | Timestamped log file. | `localtime_r`, `std::filesystem::create_directories`, flush after each line. |
| `include/events.hpp`, `src/events.cpp` | `EventLog` (file + last lines for screen) and `Watcher` (START/EXIT/STATE/ALERT). | First scan = baseline; compare maps keyed by (pid, start time); alert set remembers who already alerted and re-arms when the value drops. |
| `include/terminal.hpp`, `src/terminal.cpp` | Keyboard and terminal handling. | `termios` cbreak mode (no Enter, no echo) and restore; `poll()` with timeout = sleep without busy loop; `sigaction` without `SA_RESTART` so Ctrl-C wakes `poll`; handler only sets a flag. |
| `include/ui.hpp`, `src/ui.cpp` | The application: `scan()`, `buildScreen()`, key handling, prompts, help text. | Main loop: scan -> render -> `waitInput(interval)` -> handle key. Signals flow: PID -> look up in snapshot -> choose -> confirm -> `sendSignalChecked` -> log -> show truthful result. |
| `src/main.cpp` | Command-line options with validation. | `strtod`/`strtol` with end-pointer checks, exit code 2 on bad input. |
| `src/zombie_demo.cpp` | Lifecycle demo. | `fork()` returns 0 in the child, child PID in the parent, -1 on error. Child `_exit`s. Parent reads `/proc/<pid>/stat` (not wait!) to confirm `Z`, waits for Enter, then `waitpid()`. `signal(SIGCHLD, SIG_DFL)` because ignoring SIGCHLD would make the kernel reap children automatically. |
| `tests/test_units.cpp` | 23 unit tests with a tiny macro `REQ`. | Each test returns "" for pass. |
| `tests/integration_tests.sh`, `tests/pty_test.py` | End-to-end tests with real processes and a real pseudo-terminal. | `mkfifo` lets the script type into the monitor with timing. |
| `Makefile` | Builds objects into `build/`, binaries into `bin/`. | `-Wall -Wextra -Wpedantic`, `-MMD` dependency files. |

## The stat fields we parse (whole-record numbering)
`1 pid | 2 comm | 3 state | 4 ppid | 14 utime | 15 stime | 18 priority | 19 nice | 20 num_threads | 22 starttime | 24 rss (pages)`
After splitting the text behind the last `)`: `words[0]` is field 3, so `words[N-3]` is field N (state = words[0], ppid = words[1], utime = words[11], stime = words[12], starttime = words[19], rss = words[21]).
RSS shown comes from `VmRSS` in `/proc/<pid>/status` (kB); if missing (kernel threads, zombies) we fall back to rss pages x page size, which is 0 for them.
