# Process and System Monitor (Mini htop) with Process Lifecycle and Zombie Demonstration

Operating Systems project (Sol 6.1) - C++17, Ubuntu Linux, terminal only, reads `/proc` directly.
Deadline: 30 November 2026.

It contains **two programs**:

| Program | What it is |
|---|---|
| `bin/procmon` | The monitor: process list, CPU %, memory summary, state counts, sorting/filtering, signals (SIGTERM/SIGSTOP/SIGCONT), priority, process tree, alerts, log file, built-in help. |
| `bin/zombie_demo` | The lifecycle demo: `fork()` a child, child exits, parent does **not** `wait()` -> real zombie (state Z) -> you press Enter -> `waitpid()` removes it. Also an `--orphan` mode. |

## 1. Build (Ubuntu)

```bash
sudo apt update && sudo apt install -y g++ make     # only if g++/make are missing
make                                                 # builds bin/procmon and bin/zombie_demo
```
No other libraries are needed (no ncurses, no Qt). Expected: no warnings.

## 2. Run

```bash
./bin/procmon                    # live monitor, refresh every 2 s, press h for help
./bin/procmon --interval 1       # refresh every second
./bin/procmon --once --wait 2    # print one snapshot and exit (useful for scripts)
./bin/procmon --help             # all options
```
Inside the monitor (single key presses, no Enter needed):

| Key | Action | Key | Action |
|---|---|---|---|
| `r` / Enter | refresh now | `k` | send signal (SIGTERM / SIGSTOP / SIGCONT), asks to confirm |
| `q` | quit | `p` | view / change priority (nice) |
| `h` | help pages | `a` | set CPU % / memory alert thresholds |
| `i` | refresh interval | `l` | show end of log file |
| `s` | sort key (c/m/p/n), `o` reverse | `c` | compare two processes |
| `f` | name filter, `u` user filter | `t` | tree / list view |
| `z` | only zombies, `x` clear filters | `n` / `b` | next / previous page |

## 3. Demonstrations for the teacher

**Demo 1 - CPU monitoring and process control**
```
Terminal B:  yes > /dev/null &          # note the PID that is printed
Terminal A:  ./bin/procmon --interval 1
             press f, type: yes, Enter   # the yes process, CPU% about 100
             press k, type the PID, Enter, choose 1 (SIGTERM), type y, Enter
             -> ">> OK: SIGTERM sent to PID ... and the process has exited"
Terminal B:  jobs   /   ps -p <PID>      # the process is gone
```
**Demo 2 - Zombie**
```
Terminal A:  ./bin/procmon --interval 1   (press z to show only zombies, or t for the tree)
Terminal B:  ./bin/zombie_demo            # prints the child PID, waits for Enter
Terminal A:  the child PID appears with state Z, its PPID is the demo's PID
Terminal B:  press Enter                  # parent calls waitpid()
Terminal A:  the Z entry disappears; log shows EXIT
```
Step-by-step script with talking points: `docs/DEMO_GUIDE.md`.

## 4. Tests
```bash
make test                          # 23 unit tests (parsers, CPU formula, tree, alerts, real /proc, signals)
bash tests/integration_tests.sh    # 30 tests with real processes (needs root for the user/permission tests)
python3 tests/pty_test.py          # 4 tests in a real pseudo-terminal
```
Results of the last run are in `docs/TEST_REPORT.md` and `tests/*_results.txt`.

## 5. Files
```
Makefile  README.md
include/  headers (raii, proc_reader, cpu_tracker, process_view, process_tree, control, logger, events, terminal, ui)
src/      implementation + main.cpp + zombie_demo.cpp
tests/    test_units.cpp, integration_tests.sh, pty_test.py, saved results
examples/ sample /proc lines used in explanations
docs/     PROPOSAL, DESIGN, CODE_EXPLANATIONS, TEST_REPORT, FEATURE_COMPLIANCE, VIVA_GUIDE, DEMO_GUIDE, AI_USAGE_LOG
logs/     procmon.log is created here when you run the monitor
```

## 6. Formulas used
* CPU % = (change in `utime+stime` of the process / change in total CPU ticks from `/proc/stat`) x online CPUs x 100. One busy core = about 100 %.
* Memory: Total = MemTotal, Used = MemTotal - MemAvailable, Free = MemFree (Available is shown separately; Free and Available are different things).

## 7. Known limitations
See `docs/FEATURE_COMPLIANCE.md` (section "Limitations"): no ncurses (optional item not done), state D only tested with synthetic data, tested on a 1-CPU Ubuntu 24.04 VM, signal safety uses `kill()` after a /proc identity re-check (a tiny race window remains, as with any kill by PID).
