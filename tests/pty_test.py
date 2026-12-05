#!/usr/bin/env python3
"""pty_test.py - runs the monitor inside a REAL pseudo-terminal (like a user's terminal).
Checks: single-key commands without Enter, screen redraw, terminal settings restored on
quit and on Ctrl-C.   Run:  python3 tests/pty_test.py"""
import os, pty, select, sys, termios, time

def run(keys, delays, extra=()):
    pid, fd = pty.fork()
    if pid == 0:
        os.environ["TERM"] = "xterm"
        os.execv("./bin/procmon", ["procmon", "--interval", "1", "--log", "/tmp/pty_test.log", *extra])
    buf = b""
    def pump(sec):
        nonlocal buf
        end = time.time() + sec
        while time.time() < end:
            r, _, _ = select.select([fd], [], [], 0.1)
            if r:
                try: buf += os.read(fd, 65536)
                except OSError: return
    pump(2.5)
    for k, d in zip(keys, delays):
        os.write(fd, k); pump(d)
    # settings of the terminal while the program is (maybe) still running / after it ended
    try: lflag = termios.tcgetattr(fd)[3]
    except termios.error: lflag = None
    deadline = time.time() + 3
    status = None
    while time.time() < deadline:
        p, st = os.waitpid(pid, os.WNOHANG)
        if p: status = st; break
        pump(0.1)
    if status is None:
        os.kill(pid, 9); os.waitpid(pid, 0)
    return buf.decode("utf-8", "replace"), status, lflag

results = []
def check(id_, what, ok, ev=""):
    results.append(bool(ok)); print(f"[{'PASS' if ok else 'FAIL'}] {id_}  {what}\n        evidence: {ev}")

# T1: single keys (no Enter needed), screen is redrawn with ANSI codes, 'q' quits with status 0
out, st, lflag = run([b"t", b"o", b"q"], [1.5, 1.5, 0.5])
ok = ("view TREE" in out and "Sort: CPU asc" in out and "\x1b[H" in out and st is not None and os.WIFEXITED(st) and os.WEXITSTATUS(st) == 0)
check("P01", "Real terminal: single key presses (t = tree, o = reverse order, q = quit) work without Enter; screen redrawn in place",
      ok, f"saw 'view TREE'={'view TREE' in out}, 'Sort: CPU asc'={'Sort: CPU asc' in out}, cursor-home code={'\x1b[H' in out}, exit status={os.WEXITSTATUS(st) if st is not None and os.WIFEXITED(st) else st}")
ECHO, ICANON = termios.ECHO, termios.ICANON
check("P02", "Terminal settings (echo + line mode) are restored after 'q'", lflag is not None and (lflag & ECHO) and (lflag & ICANON), f"c_lflag ECHO={bool(lflag & ECHO) if lflag is not None else '?'} ICANON={bool(lflag & ICANON) if lflag is not None else '?'}")

# T3: Ctrl-C exits cleanly and restores the terminal
out, st, lflag = run([b"\x03"], [1.0])
ok = st is not None and os.WIFEXITED(st) and os.WEXITSTATUS(st) == 0 and lflag is not None and (lflag & ECHO) and (lflag & ICANON)
check("P03", "Ctrl-C: monitor stops cleanly (exit 0) and restores the terminal", ok, f"exit={os.WEXITSTATUS(st) if st is not None and os.WIFEXITED(st) else st}; 'Monitor stopped' printed={'Monitor stopped' in out}")

# T4: help via 'h' in tty mode, prompts need Enter, filter prompt works
out, st, lflag = run([b"h", b"\n", b"\n", b"\n", b"\n", b"f", b"zzzzz\n", b"q"], [0.5, 0.4, 0.4, 0.4, 0.4, 0.5, 1.5, 0.5])
check("P04", "Help pages (h) and the name-filter prompt (f) work in a real terminal", "WHAT IS /proc" in out and "no process matches the current filter" in out and "name=zzzzz" in out,
      f"help text seen={'WHAT IS /proc' in out}, filter result line seen={'no process matches the current filter' in out}")
print(f"\nPTY SUMMARY: {sum(results)} passed, {len(results)-sum(results)} failed")
sys.exit(0 if all(results) else 1)
