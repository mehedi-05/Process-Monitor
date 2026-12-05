#!/bin/bash
# integration_tests.sh - tests the real binaries against real Linux processes.
# Run from the project folder:   bash tests/integration_tests.sh
# Needs: bin/procmon and bin/zombie_demo (run `make` first), ps, awk, setpriv (optional).
# Output: one line per test:  [PASS|FAIL|NOT TESTED] ID  purpose  -- evidence
cd "$(dirname "$0")/.." || exit 1

PM=./bin/procmon
ZD=./bin/zombie_demo
TMP=$(mktemp -d /tmp/procmon_it.XXXXXX)
PASS=0; FAIL=0; NT=0
PIDS=()

cleanup() {
  for p in "${PIDS[@]}"; do kill -CONT "$p" 2>/dev/null; kill -KILL "$p" 2>/dev/null; done
  exec 3>&- 4>&- 2>/dev/null
  rm -rf "$TMP"
}
trap cleanup EXIT

result() {  # result STATUS ID "purpose" "evidence"
  case "$1" in
    PASS) PASS=$((PASS+1));; FAIL) FAIL=$((FAIL+1));; *) NT=$((NT+1));;
  esac
  printf '[%s] %s  %s\n        evidence: %s\n' "$1" "$2" "$3" "$4"
}
spawn() { "$@" >/dev/null 2>&1 & PIDS+=($!); LAST=$!; }
row_of() { awk -v p="$2" '$1==p {print; exit}' <<<"$1"; }   # row_of "<output>" PID

# ---------------------------------------------------------------- I01 build
make clean >/dev/null 2>&1
BUILD=$(make 2>&1)
if [ -x bin/procmon ] && [ -x bin/zombie_demo ] && ! grep -qiE "warning|error" <<<"$BUILD"; then
  result PASS I01 "Project builds with make, zero warnings (-Wall -Wextra -Wpedantic)" "bin/procmon and bin/zombie_demo created, no warning/error lines"
else
  result FAIL I01 "Project builds with make" "$(grep -iE 'warning|error' <<<"$BUILD" | head -3)"
fi

# ---------------------------------------------------------------- I02/I03/I05 real list, PID/PPID, RSS
spawn sleep 300; SP=$LAST
sleep 0.3
OUT=$($PM --once --wait 0.5 --no-color --log $TMP/a.log)
ROW=$(row_of "$OUT" $SP)
PS_PPID=$(ps -o ppid= -p $SP | tr -d ' ')
RSS_PROC=$(awk '/VmRSS/ {print $2}' /proc/$SP/status)
if [ -n "$ROW" ] && [ "$(awk '{print $2}' <<<"$ROW")" = "$PS_PPID" ]; then
  result PASS I02 "Process listing shows real processes with PID and PPID" "monitor row: $ROW | ps says PPID=$PS_PPID"
else
  result FAIL I02 "Process listing shows real processes with PID and PPID" "row='$ROW' ps_ppid=$PS_PPID"
fi
if [ -n "$ROW" ] && [ "$(awk '{print $6}' <<<"$ROW")" = "$RSS_PROC" ]; then
  result PASS I03 "RSS column equals VmRSS from /proc/<pid>/status" "monitor RSS=$(awk '{print $6}' <<<"$ROW") kB, /proc says $RSS_PROC kB"
else
  result FAIL I03 "RSS column equals VmRSS" "row='$ROW' proc=$RSS_PROC"
fi

# ---------------------------------------------------------------- I04 weird names
mkdir -p "$TMP/bin"
cp /bin/sleep "$TMP/bin/a (b) c"
spawn "$TMP/bin/a (b) c" 300; WP=$LAST
sleep 0.3
COMM=$(cat /proc/$WP/comm)
OUT=$($PM --once --wait 0.5 --no-color --log $TMP/a.log --filter "(b)")
ROW=$(row_of "$OUT" $WP)
if [ "$COMM" = "a (b) c" ] && grep -q "a (b) c" <<<"$ROW"; then
  result PASS I04 "Process name containing spaces and parentheses is parsed correctly" "kernel comm='$COMM'; monitor row: $ROW"
else
  result FAIL I04 "Process name with spaces/parentheses" "comm='$COMM' row='$ROW'"
fi

# ---------------------------------------------------------------- I05 states R S T (Z in I14, D not testable)
spawn yes; YP=$LAST          # R
spawn sleep 300; SL=$LAST    # S
spawn sleep 300; ST=$LAST    # T after SIGSTOP
sleep 0.3; kill -STOP $ST; sleep 0.3
OUT=$($PM --once --wait 1 --no-color --log $TMP/a.log)
sR=$(awk -v p=$YP '$1==p {print $3}' <<<"$OUT"); sS=$(awk -v p=$SL '$1==p {print $3}' <<<"$OUT"); sT=$(awk -v p=$ST '$1==p {print $3}' <<<"$OUT")
if [ "$sR" = "R" ] && [ "$sS" = "S" ] && [ "$sT" = "T" ]; then
  result PASS I05 "States R (yes), S (sleep) and T (SIGSTOPped sleep) are shown correctly" "yes=$sR sleep=$sS stopped sleep=$sT"
else
  result FAIL I05 "States R/S/T" "yes=$sR sleep=$sS stopped=$sT"
fi
result "NOT TESTED" I05b "State D (uninterruptible disk wait) observed live" "cannot create a D-state process reliably here; classification of 'D' is covered only by synthetic unit test U12"

# ---------------------------------------------------------------- I06 memory summary
TOTAL_KB=$(awk '/^MemTotal/ {print $2}' /proc/meminfo)
EXP=$(awk -v k=$TOTAL_KB 'BEGIN{ if (k>=1048576) printf "%.2f GiB", k/1048576; else printf "%.0f MiB", k/1024 }')
if grep -q "Total $EXP" <<<"$OUT" && grep -q "Used = Total - Available" <<<"$OUT"; then
  result PASS I06 "Memory summary shows Total/Used/Free(/Available) from /proc/meminfo" "$(grep '^Memory' <<<"$OUT")  | /proc/meminfo MemTotal=$TOTAL_KB kB (=$EXP)"
else
  result FAIL I06 "Memory summary" "expected Total $EXP; got: $(grep '^Memory' <<<"$OUT")"
fi

# ---------------------------------------------------------------- I07 state counts consistent
LINE=$(grep '^States' <<<"$OUT"); N=$(grep -o 'Processes: [0-9]*' <<<"$OUT" | awk '{print $2}')
SUM=$(grep -oE '\) [0-9]+|Other [0-9]+' <<<"$LINE" | awk '{s+=$NF} END{print s}')
TCOUNT=$(grep -o 'Stopped(T) [0-9]*' <<<"$LINE" | awk '{print $2}')
if [ "$SUM" = "$N" ] && [ "$TCOUNT" -ge 1 ]; then
  result PASS I07 "State counts add up to the process total and Stopped(T) counts the stopped sleep" "$LINE | total=$N sum=$SUM"
else
  result FAIL I07 "State counts consistent" "$LINE total=$N sum=$SUM"
fi

# ---------------------------------------------------------------- I08 CPU near 100% (teacher DEMO 1 prerequisite)
CPU=$(awk -v p=$YP '$1==p {print $5}' <<<"$OUT")
if awk -v c="$CPU" 'BEGIN{exit !(c>=90 && c<=100.0001*'"$(nproc)"')}'; then
  result PASS I08 "CPU% of 'yes' is near 100% for one busy core after two samples" "yes PID $YP shows $CPU% (cpus online: $(nproc))"
else
  result FAIL I08 "CPU% near 100" "got '$CPU'"
fi

# ---------------------------------------------------------------- I09 sorting
O1=$($PM --once --wait 0.4 --no-color --log $TMP/a.log --sort pid --asc --top 3)
O2=$($PM --once --wait 0.4 --no-color --log $TMP/a.log --sort pid --desc --top 3)
O3=$($PM --once --wait 0.4 --no-color --log $TMP/a.log --sort mem --top 3)
O4=$($PM --once --wait 0.4 --no-color --log $TMP/a.log --sort cpu --top 2)
O5=$($PM --once --wait 0.4 --no-color --log $TMP/a.log --sort name --asc --top 3)
rows() { awk '/^ *[0-9]+ +[0-9]+ [A-Za-z] /' <<<"$1"; }
p_first=$(rows "$O1" | awk 'NR==1{print $1}'); d_first=$(rows "$O2" | awk 'NR==1{print $1}')
m1=$(rows "$O3" | awk 'NR==1{print $6}'); m2=$(rows "$O3" | awk 'NR==2{print $6}')
c1=$(rows "$O4" | awk 'NR==1{print $NF}')
n1=$(rows "$O5" | awk 'NR==1{print $NF}'); n2=$(rows "$O5" | awk 'NR==2{print $NF}')
if [ "$p_first" = "1" ] && [ "$d_first" -gt 100 ] && [ "$m1" -ge "$m2" ] && [ "$c1" = "yes" ] && [[ ! "$n1" > "$n2" ]]; then
  result PASS I09 "Sorting works: PID asc/desc, memory desc, CPU desc (yes first), name asc" "pid asc first=$p_first, pid desc first=$d_first, mem $m1>=$m2, top cpu=$c1, names $n1 <= $n2"
else
  result FAIL I09 "Sorting" "p_first=$p_first d_first=$d_first m=$m1,$m2 c1=$c1 n=$n1,$n2"
fi

# ---------------------------------------------------------------- I10 name filter
OUT=$($PM --once --wait 0.5 --no-color --log $TMP/a.log --filter YES)
NR=$(rows "$OUT" | wc -l); ALLYES=$(rows "$OUT" | awk '{print $NF}' | sort -u)
if [ "$NR" -ge 1 ] && [ "$ALLYES" = "yes" ]; then
  result PASS I10 "Name filter (case-insensitive) shows only matching processes" "filter 'YES' -> $NR row(s), names: $ALLYES"
else
  result FAIL I10 "Name filter" "rows=$NR names=$ALLYES"
fi

kill $YP 2>/dev/null   # only one busy process from here on, so a single core shows ~100% for it

# ---------------------------------------------------------------- I11 user filter
if command -v setpriv >/dev/null && [ "$(id -u)" = "0" ]; then
  setpriv --reuid=65534 --regid=65534 --clear-groups sleep 300 >/dev/null 2>&1 & NP=$!; PIDS+=($NP)
  sleep 0.3
  OA=$($PM --once --wait 0.4 --no-color --log $TMP/a.log --user nobody)
  OB=$($PM --once --wait 0.4 --no-color --log $TMP/a.log --user 65534)
  OC=$($PM --once --wait 0.4 --no-color --log $TMP/a.log --user root)
  rA=$(row_of "$(rows "$OA")" $NP); rB=$(row_of "$(rows "$OB")" $NP); rC=$(row_of "$(rows "$OC")" $NP)
  if [ -n "$rA" ] && [ -n "$rB" ] && [ -z "$rC" ] && ! rows "$OA" | awk '$4!="nobody"{f=1} END{exit !f}'; then
    result PASS I11 "User filter by name and by numeric UID; other users excluded" "'nobody' row: $rA ; --user 65534 finds it; --user root does not"
  else
    result FAIL I11 "User filter" "rA='$rA' rB='$rB' rC='$rC'"
  fi
else
  result "NOT TESTED" I11 "User filter" "needs root + setpriv to create a process of another user"
fi

# ---------------------------------------------------------------- I12 tree uses PPID
spawn bash -c 'sleep 300 & wait'; BP=$LAST
sleep 0.5
CHILD=$(pgrep -P $BP sleep | head -1)
OUT=$($PM --once --wait 0.4 --no-color --log $TMP/a.log --tree --filter sleep)
bl=$(grep -nE "^ *$BP +[0-9]+ " <<<"$OUT" | cut -d: -f1); cl=$(grep -nE "^ *$CHILD +$BP " <<<"$OUT" | cut -d: -f1)
if [ -n "$bl" ] && [ -n "$cl" ] && [ "$cl" -gt "$bl" ] && grep -E "^ *$CHILD +$BP " <<<"$OUT" | grep -q '`- sleep\|[|]- sleep'; then
  result PASS I12 "Tree view shows child under its parent using PPID (ancestors kept when filtering)" "$(grep -E "^ *($BP|$CHILD) " <<<"$OUT" | tr -s ' ' | tr '\n' ';')"
else
  result FAIL I12 "Tree view" "bash=$BP sleepchild=$CHILD"
fi

# ---------------------------------------------------------------- I13 disappearing processes
( for i in $(seq 1 400); do ( : ) & done; wait ) >/dev/null 2>&1 &
CH=$!
FAILS=0
for k in 1 2 3 4 5; do
  $PM --once --wait 0.3 --no-color --log $TMP/a.log >/dev/null 2>$TMP/err.txt || FAILS=$((FAILS+1))
done
wait $CH 2>/dev/null
if [ "$FAILS" = 0 ] && [ ! -s $TMP/err.txt ]; then
  result PASS I13 "Monitor survives processes appearing/disappearing during scans (400 short-lived processes, 5 runs)" "all runs exit 0, nothing on stderr (plus unit tests U18, U20)"
else
  result FAIL I13 "Disappearing processes" "failed runs=$FAILS stderr=$(head -2 $TMP/err.txt)"
fi

# ---------------------------------------------------------------- I14 zombie demo (teacher DEMO 2)
mkfifo $TMP/zin $TMP/min
$PM --interval 1 --log $TMP/z.log --no-color < $TMP/min > $TMP/mout.txt 2>&1 & MP=$!; PIDS+=($MP)
exec 4>$TMP/min
sleep 3
$ZD < $TMP/zin > $TMP/zout.txt 2>&1 & DP=$!; PIDS+=($DP)
exec 3>$TMP/zin
for i in $(seq 1 60); do grep -q "Press Enter to call waitpid" $TMP/zout.txt 2>/dev/null && break; sleep 0.1; done
ZP=$(grep -o 'Zombie child PID(s): [0-9]*' $TMP/zout.txt | awk '{print $NF}')
PS_Z=$(ps -o stat= -p "$ZP" 2>/dev/null | tr -d ' ')
echo z >&4; sleep 1.7
BEFORE=$(tail -22 $TMP/mout.txt)
echo >&3; sleep 0.5
PS_AFTER=$(ps -o stat= -p "$ZP" 2>/dev/null | tr -d ' ')
sleep 1.7
AFTER=$(tail -22 $TMP/mout.txt)
echo q >&4; echo q >&3; sleep 0.4; exec 3>&- 4>&-
if [ -n "$ZP" ] && [ "$PS_Z" = "Z" ] && grep -qE "^ *$ZP +$DP Z " <<<"$BEFORE" && grep -q "Zombie(Z) 1" <<<"$BEFORE"; then
  result PASS I14 "Zombie child is shown in the monitor with real state Z, parent alive (teacher DEMO 2, step 1)" "child PID $ZP, parent PID $DP; ps says STAT=$PS_Z; monitor row: $(grep -E "^ *$ZP " <<<"$BEFORE" | tr -s ' ')"
else
  result FAIL I14 "Zombie observed in monitor" "zp=$ZP ps=$PS_Z"
fi
if [ -z "$PS_AFTER" ] && ! grep -qE "^ *$ZP " <<<"$AFTER" && grep -q "Zombie(Z) 0" <<<"$AFTER" && grep -q "waitpid($ZP) returned" $TMP/zout.txt && grep -q "\[EXIT\] pid=$ZP .*last state Z" $TMP/z.log; then
  result PASS I15 "After waitpid() the zombie entry disappears (teacher DEMO 2, step 2) and the EXIT is logged" "ps: no such process; monitor: Zombie(Z) 0; log: $(grep "\[EXIT\] pid=$ZP" $TMP/z.log | cut -c21-)"
else
  result FAIL I15 "Zombie removed by waitpid" "ps_after='$PS_AFTER'"
fi

# ---------------------------------------------------------------- I16 teacher DEMO 1: yes + SIGTERM with confirmation, and cancel path
spawn yes; Y2=$LAST
sleep 0.5
DEMOOUT=$( ( sleep 3.2; printf 'f\nyes\n'; sleep 2.2; printf 'k\n%s\n1\nn\n' $Y2; sleep 1.5; printf 'k\n%s\n1\ny\n' $Y2; sleep 1.5; printf 'q\n' ) | $PM --interval 1 --log $TMP/d1.log --no-color 2>&1 )
sleep 0.3
ALIVE=0; kill -0 $Y2 2>/dev/null && [ "$(ps -o stat= -p $Y2 | tr -d ' ')" != "Z" ] && ALIVE=1
CPU_SEEN=$(grep -E "^ *$Y2 +[0-9]+ R" <<<"$DEMOOUT" | awk '{print $5}' | sort -n | tail -1)
if grep -q "cancelled - no signal was sent" <<<"$DEMOOUT"; then
  result PASS I16a "Answering 'n' at the confirmation prompt sends nothing" "message shown: cancelled - no signal was sent; process was still running before the second attempt"
else
  result FAIL I16a "Cancel at confirmation" "no 'cancelled' message"
fi
if [ "$ALIVE" = 0 ] && grep -q "OK: SIGTERM sent to PID $Y2 and the process has exited" <<<"$DEMOOUT" && awk -v c="$CPU_SEEN" 'BEGIN{exit !(c>=90)}'; then
  result PASS I16 "TEACHER DEMO 1: yes found by name, CPU ~100%, SIGTERM after confirmation, process verifiably gone" "PID $Y2 CPU seen up to $CPU_SEEN%; monitor said: $(grep -o 'OK: SIGTERM sent[^|]*' <<<"$DEMOOUT" | head -1); kill -0 now fails"
else
  result FAIL I16 "yes + SIGTERM demo" "alive=$ALIVE cpu=$CPU_SEEN"
fi
if grep -q "\[ACTION\] user requested SIGTERM for pid=$Y2 " $TMP/d1.log && grep -q "\[EXIT\] pid=$Y2 " $TMP/d1.log; then
  result PASS I17 "Log file records the user-issued action and the process exit with timestamps" "$(grep -E "ACTION|EXIT\] pid=$Y2" $TMP/d1.log | cut -c1-150 | tr '\n' ';')"
else
  result FAIL I17 "Log of action/exit" "$(cat $TMP/d1.log | tail -5)"
fi
if ! grep -q "\[START\].*name=\"sleep\" ppid=$$ " $TMP/d1.log && grep -q "baseline established" $TMP/d1.log && ! grep -q "\[START\] pid=$Y2 " $TMP/d1.log; then
  result PASS I18 "First scan is a baseline: processes that already existed (like yes PID $Y2) are not logged as START" "baseline line present; no START for PID $Y2"
else
  result FAIL I18 "Baseline" "$(head -5 $TMP/d1.log)"
fi

# ---------------------------------------------------------------- I19 STOP / CONT via monitor
spawn sleep 300; SS=$LAST
sleep 0.3
OUT=$( ( sleep 3; printf 'k\n%s\n2\ny\n' $SS; sleep 1.5; printf 'k\n%s\n3\ny\n' $SS; sleep 1.5; printf 'q\n' ) | $PM --interval 1 --log $TMP/sc.log --no-color 2>&1 )
if grep -q "OK: SIGSTOP sent to PID $SS: state is now T" <<<"$OUT" && grep -qE "OK: SIGCONT sent to PID $SS: state is now [RS]" <<<"$OUT"; then
  result PASS I19 "SIGSTOP puts a process in state T and SIGCONT resumes it (checked from /proc after each action)" "$(grep -o "OK: SIG[A-Z]* sent to PID $SS[^|]*" <<<"$OUT" | sort -u | tr '\n' ';')"
else
  result FAIL I19 "STOP/CONT" "$(grep -E '>> ' <<<"$OUT" | sort -u | head -4)"
fi

# ---------------------------------------------------------------- I20 protected PIDs and invalid input
OUT=$( ( sleep 3; printf 'k\n1\n'; sleep 1.2; printf 'k\nabc\n'; sleep 1.2; printf 'k\n99999999\n'; sleep 1.2; printf 'k\n2000000\n'; sleep 1.2; printf 'i\n0.1\n'; sleep 1.2; printf 'i\nxyz\n'; sleep 1.2; printf 'p\n%s\nabc\n' $SS; sleep 1.2; printf 'p\n%s\n99\n' $SS; sleep 1.2; printf 'q\n' ) | $PM --interval 1 --log $TMP/inv.log --no-color 2>&1 )
ok=1
grep -q "refused: PID 1 and the monitor itself can never be signalled" <<<"$OUT" || ok=0
grep -q "invalid PID: 'abc'" <<<"$OUT" || ok=0
grep -q "invalid PID: '99999999'" <<<"$OUT" || ok=0
grep -q "PID 2000000 is not in the current process list" <<<"$OUT" || ok=0
grep -q "invalid interval '0.1'" <<<"$OUT" || ok=0
grep -q "invalid interval 'xyz'" <<<"$OUT" || ok=0
grep -q "invalid nice value 'abc'" <<<"$OUT" || ok=0
grep -q "invalid nice value '99'" <<<"$OUT" || ok=0
[ $ok = 1 ] && result PASS I20 "PID 1 refused; invalid PID / interval / nice input rejected with clear messages; no crash" "8 invalid inputs all produced the expected error text" \
            || result FAIL I20 "Invalid input handling" "$(grep '>> ' <<<"$OUT" | sort -u | head -10)"

# ---------------------------------------------------------------- I21 priority + permission failure (as an unprivileged user)
if command -v setpriv >/dev/null && [ "$(id -u)" = "0" ]; then
  mkdir -p $TMP/nb; chmod 777 $TMP/nb; chmod 755 $TMP; cp $PM $TMP/procmon_nobody; chmod 755 $TMP/procmon_nobody
  setpriv --reuid=65534 --regid=65534 --clear-groups sleep 300 >/dev/null 2>&1 & NP2=$!; PIDS+=($NP2)
  sleep 0.3
  OUT=$( ( sleep 3; printf 'p\n%s\n5\n' $NP2; sleep 1.3; printf 'p\n%s\n0\n' $NP2; sleep 1.3; printf 'p\n%s\n3\n' $SL; sleep 1.3; printf 'q\n' ) | setpriv --reuid=65534 --regid=65534 --clear-groups $TMP/procmon_nobody --interval 1 --log $TMP/nb/nobody.log --no-color 2>&1 )
  if grep -q "OK: nice value of PID $NP2 changed from 0 to 5 (verified)" <<<"$OUT" \
     && grep -q "NOT DONE: permission denied: normal users can only RAISE the nice value" <<<"$OUT" \
     && [ "$(grep -c 'NOT DONE: permission denied' <<<"$OUT")" -ge 2 ]; then
    result PASS I21 "As a normal user: raising nice works (verified), lowering it and changing another user's process fail with a permission message" "$(grep '^>> ' <<<"$OUT" | sort -u | cut -c1-110 | tr '\n' ';')"
  else
    result FAIL I21 "Priority permission handling" "$(grep '>> ' <<<"$OUT" | sort -u | cut -c1-150)"
  fi
else
  result "NOT TESTED" I21 "Priority permission failure" "needs root + setpriv to run the monitor as an unprivileged user"
fi

# ---------------------------------------------------------------- I22 signalling another user's process as normal user -> EPERM
if command -v setpriv >/dev/null && [ "$(id -u)" = "0" ]; then
  OUT=$( ( sleep 3; printf 'k\n%s\n1\ny\n' $SL; sleep 1.5; printf 'q\n' ) | setpriv --reuid=65534 --regid=65534 --clear-groups $TMP/procmon_nobody --interval 1 --log $TMP/nb/nobody.log --no-color 2>&1 )
  if grep -q "NOT DONE: permission denied: you cannot send SIGTERM to PID $SL" <<<"$OUT" && kill -0 $SL 2>/dev/null; then
    result PASS I22 "Signalling another user's process fails with EPERM message and the process stays alive (no false success)" "$(grep '^>> NOT DONE' <<<"$OUT" | head -1 | cut -c1-150)"
  else
    result FAIL I22 "EPERM handling" "$(grep '>> ' <<<"$OUT" | sort -u | head -3)"
  fi
else
  result "NOT TESTED" I22 "EPERM signalling" "needs root + setpriv"
fi

# ---------------------------------------------------------------- I23 alerts (no flooding) and memory alert
spawn yes; Y3=$LAST
sleep 0.3
( sleep 7; printf 'q\n' ) | $PM --interval 1 --log $TMP/al.log --no-color --cpu-alert 50 --mem-alert 1 >/dev/null 2>&1
CPU_ALERTS=$(grep -c "\[ALERT\] pid=$Y3 .*CPU" $TMP/al.log)
MEM_ALERTS=$(grep -c "\[ALERT\].*RSS" $TMP/al.log)
DUPS=$(grep "\[ALERT\].*CPU" $TMP/al.log | sed 's/^[^ ]* [^ ]* //' | sort | uniq -d | wc -l)
if [ "$CPU_ALERTS" = "1" ] && [ "$DUPS" = "0" ] && [ "$MEM_ALERTS" -ge 1 ]; then
  result PASS I23 "CPU alert fires exactly once for a process that stays above the threshold for ~6 scans (no flooding)" "yes PID $Y3: $CPU_ALERTS CPU alert(s); duplicate identical CPU alerts: $DUPS; memory alerts for other processes: $MEM_ALERTS"
else
  result FAIL I23 "Alerts" "cpu_alerts=$CPU_ALERTS dups=$DUPS"
fi

# ---------------------------------------------------------------- I24 refresh interval honoured; no busy loop
mkfifo $TMP/min2
$PM --interval 2 --log $TMP/iv.log --no-color < $TMP/min2 > $TMP/iv.txt 2>&1 & IP=$!; PIDS+=($IP)
exec 4>$TMP/min2
sleep 1.5                         # startup sample takes ~1 s
T0=$(awk '{print $14+$15}' /proc/$IP/stat); S0=$(grep -c "snapshot" $TMP/iv.txt)
FD0=$(ls /proc/$IP/fd | wc -l)
sleep 9
T1=$(awk '{print $14+$15}' /proc/$IP/stat); S1=$(grep -c "snapshot" $TMP/iv.txt)
FD1=$(ls /proc/$IP/fd | wc -l)
echo q >&4; exec 4>&-; sleep 0.3
SNAP=$((S1-S0)); TICKS=$((T1-T0))
if [ "$SNAP" -ge 4 ] && [ "$SNAP" -le 5 ]; then
  result PASS I24 "Refresh interval is honoured (2 s -> 4-5 refreshes in 9 s)" "snapshots in 9 s: $SNAP"
else
  result FAIL I24 "Refresh interval" "snapshots in 9 s: $SNAP"
fi
if [ "$TICKS" -le 30 ]; then   # 30 ticks = 0.30 s of CPU in 9 s = <3.4% (rendering ~60 processes 4 times)
  result PASS I25 "No busy loop: the monitor sleeps between refreshes (low CPU use)" "monitor used $TICKS clock ticks ($(awk -v t=$TICKS 'BEGIN{printf "%.2f", t/100}') s CPU) in 9 s"
else
  result FAIL I25 "Busy loop check" "ticks=$TICKS"
fi
if [ "$FD0" = "$FD1" ]; then
  result PASS I26 "No file-descriptor leak while running: open fds unchanged between refreshes" "fds at start: $FD0, after 4 refreshes: $FD1"
else
  result FAIL I26 "FD leak" "fd0=$FD0 fd1=$FD1"
fi

# ---------------------------------------------------------------- I27 CLI argument validation and help
$PM --interval 0 >/dev/null 2>&1; r1=$?
$PM --interval abc >/dev/null 2>&1; r2=$?
$PM --bogus >/dev/null 2>&1; r3=$?
$PM --help >/dev/null 2>&1; r4=$?
if [ $r1 = 2 ] && [ $r2 = 2 ] && [ $r3 = 2 ] && [ $r4 = 0 ]; then
  result PASS I27 "Bad command-line values are rejected (exit 2); --help works (exit 0)" "exit codes: interval 0 -> $r1, interval abc -> $r2, unknown option -> $r3, --help -> $r4"
else
  result FAIL I27 "CLI validation" "$r1 $r2 $r3 $r4"
fi

# ---------------------------------------------------------------- I28 built-in help content
HELP=$( ( sleep 2.5; printf 'h\n\n\n\n\n'; sleep 0.5; printf 'q\n' ) | $PM --interval 1 --log $TMP/h.log --no-color 2>&1 )
missing=""
for kw in "/proc" "PID" "PPID" "Zombie" "Orphan" "CPU% =" "SIGTERM" "SIGSTOP" "waitpid" "Total = MemTotal" "Disk sleep"; do grep -q -- "$kw" <<<"$HELP" || missing="$missing [$kw]"; done
[ -z "$missing" ] && result PASS I28 "Built-in help covers /proc, PID/PPID, states R/S/D/Z/T, CPU formula, signals, zombie vs orphan, lifecycle demo" "4 help pages displayed, all keywords present" \
                  || result FAIL I28 "Help content" "missing:$missing"

echo
echo "SUMMARY: $PASS passed, $FAIL failed, $NT not tested"
[ "$FAIL" = 0 ]
