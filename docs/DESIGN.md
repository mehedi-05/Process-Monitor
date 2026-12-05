# Design

## Layers
```
main.cpp  (options)  ->  ui.cpp App  ->  terminal.cpp (keys, poll, Ctrl-C)
                           |
        +------------------+------------------------------+
        | scan(): proc_reader  ->  cpu_tracker  ->  events (Watcher -> EventLog -> Logger)
        | view:   process_view (filter/sort/count)  process_tree (PPID tree)
        | actions: control (signals, priority)
        +------------------------------------------------+
raii.hpp: UniqueFd, DirHandle, readWholeFile (used everywhere /proc is touched)
zombie_demo.cpp: separate program
```
## One refresh cycle
1. `readTotalCpuTicks()` (`/proc/stat`) 2. `scanProcesses()` (list `/proc`, read each `stat` + `status`; vanished/denied processes are counted and skipped) 3. `CpuTracker::update()` 4. `Watcher::update()` (START/EXIT/STATE/alerts, logged) 5. `readMemInfo()` 6. draw 7. `poll()` waits for a key up to the interval (CPU idle).

## Key decisions
* Parse `stat` from the **last `)`**: comm may contain spaces/parentheses. Field N = word[N-3] after it.
* Process identity = (PID, start time field 22). Used by CPU %, events, alerts, signals and priority.
* CPU %: per-core convention (`delta_proc/delta_total * cpus * 100`), clamped to `cpus*100`; first sample and tiny intervals never produce a number ("--" shown).
* Used memory = MemTotal - MemAvailable (not MemFree); both Free and Available are displayed.
* Signals: confirm -> re-read /proc -> compare start time -> refuse PID 1/self/zombies -> `kill()` -> check the real effect in /proc (up to 3 s for SIGTERM) -> report truthfully.
* STATE events are logged only for transitions to/from Z or T (R<->S would flood the log).
* Non-tty input (pipes) is line-based so everything can be scripted and tested; tty uses cbreak mode and restores the terminal in the destructor / on Ctrl-C.
* No ncurses: fewer dependencies, simpler to explain.
