# Teacher Demonstration Guide (3-minute demo)

Before the demo: `make clean && make`, open **two terminals** in the project folder, make the font large. Have `docs/VIVA_GUIDE.md` open.

## Demo 1 - CPU monitoring and process control (about 1.5 min)
1. Terminal B: `yes > /dev/null &` -> note the PID, e.g. `[1] 4321`.
2. Terminal A: `./bin/procmon --interval 1`
3. Say: "It reads /proc/<pid>/stat. CPU % uses two samples." Press `f`, type `yes`, Enter.
4. Show: yes row, state R, CPU about 100 (one busy core). Mention header: states, memory, alerts.
5. Press `k`, type the PID, Enter, `1`, Enter, `y`, Enter. Point at `>> OK: SIGTERM sent ... and the process has exited`.
6. Terminal B: `ps -p 4321` (nothing) -> proof. Press `l` to show the log lines (ACTION + EXIT).
7. Optional extras if time: `x` then `t` (tree), `s` + `m` (sort by memory), `h` (help).

## Demo 2 - Zombie (about 1.5 min)
1. Terminal A: monitor running, press `z` (only zombies) - list is empty, "Zombie(Z) 0".
2. Terminal B: `./bin/zombie_demo` -> it prints the child PID and "state read from /proc is Z".
3. Terminal A: child appears with **Z**, PPID = demo parent PID; counter "Zombie(Z) 1". Press `t` to show it under its parent. Say: "child exited, parent has not called wait(), so the kernel keeps the entry. You cannot kill it."
4. Try `k` on it -> the monitor explains it is already dead (shows honesty).
5. Terminal B: press Enter -> `waitpid()` runs -> Terminal A: Z gone, log shows EXIT.
6. Say orphan vs zombie; optionally run `./bin/zombie_demo --orphan` and show PPID change.

## If something fails
* Backup: run `bash tests/integration_tests.sh` output is in `tests/integration_results.txt`; also record a screen video before the presentation (Common Rules ask for a backup recording).
* `Permission denied` when signalling: you are targeting another user's process; use your own `yes`.
* Terminal looks broken after a crash: type `reset`.
