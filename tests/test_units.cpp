// test_units.cpp - unit tests (no external framework). Run with:  make test
//
// Each test has an ID (U01, U02, ...), prints PASS / FAIL / SKIP and a reason.
// Tests that need the real /proc or real child processes are included, so these
// are partly integration tests too.
#include <dirent.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cmath>
#include <cstdlib>
#include <deque>
#include <cstdio>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

#include "control.hpp"
#include "cpu_tracker.hpp"
#include "events.hpp"
#include "logger.hpp"
#include "proc_reader.hpp"
#include "process_tree.hpp"
#include "process_view.hpp"
#include "raii.hpp"

namespace {

int g_pass = 0, g_fail = 0, g_skip = 0;

// A test returns "" = PASS, "SKIP: reason" = SKIP, anything else = FAIL with that message.
#define REQ(cond)                                                                   \
  do {                                                                              \
    if (!(cond)) return std::string("line ") + std::to_string(__LINE__) + ": " + #cond; \
  } while (0)

void runTest(const char* id, const char* what, const std::function<std::string()>& fn) {
  std::string r = fn();
  if (r.empty()) { ++g_pass; std::printf("[PASS] %s  %s\n", id, what); }
  else if (r.rfind("SKIP", 0) == 0) { ++g_skip; std::printf("[SKIP] %s  %s  (%s)\n", id, what, r.c_str()); }
  else { ++g_fail; std::printf("[FAIL] %s  %s  -> %s\n", id, what, r.c_str()); }
}

// Builds a realistic 52-field /proc/<pid>/stat line.
std::string makeStat(int pid, const std::string& comm, char state, int ppid, unsigned long long utime,
                     unsigned long long stime, long nice, long threads, unsigned long long start, long rss) {
  std::vector<std::string> f(52, "0");
  f[0] = std::to_string(pid);
  f[1] = "(" + comm + ")";
  f[2] = std::string(1, state);
  f[3] = std::to_string(ppid);
  f[13] = std::to_string(utime);
  f[14] = std::to_string(stime);
  f[17] = std::to_string(20 + nice);
  f[18] = std::to_string(nice);
  f[19] = std::to_string(threads);
  f[21] = std::to_string(start);
  f[23] = std::to_string(rss);
  std::string s;
  for (size_t i = 0; i < f.size(); ++i) s += (i ? " " : "") + f[i];
  return s + "\n";
}

ProcessInfo mk(int pid, int ppid, const std::string& name, char state, unsigned long long start,
               double cpu, bool cpuValid, long rssKb, const std::string& user = "alice", unsigned uid = 1000) {
  ProcessInfo p;
  p.pid = pid; p.ppid = ppid; p.name = name; p.state = state; p.startTicks = start;
  p.cpuPercent = cpu; p.cpuValid = cpuValid; p.rssKb = rssKb; p.user = user; p.uid = uid;
  return p;
}

// Per-user file name so the tests also work when run by different users.
std::string tmpLog(const char* what) {
  return "/tmp/procmon_unit_" + std::to_string(getuid()) + "_" + what + ".log";
}

int countFds() {
  int n = 0;
  DirHandle d(::opendir("/proc/self/fd"));
  if (!d) return -1;
  while (::readdir(d.get()) != nullptr) ++n;
  return n;
}

int countOccurrences(const std::deque<std::string>& lines, const std::string& needle) {
  int n = 0;
  for (const std::string& l : lines) if (l.find(needle) != std::string::npos) ++n;
  return n;
}

}  // namespace

int main() {
  // ---------------- parsing ----------------
  runTest("U01", "stat parse: plain process, field positions (state, ppid, utime, stime, nice, start, rss)", []() -> std::string {
    ProcessInfo p; long rss = 0;
    REQ(parseStatText(makeStat(4242, "bash", 'S', 1000, 111, 222, 5, 3, 987654, 321), p, rss));
    REQ(p.pid == 4242 && p.name == "bash" && p.state == 'S' && p.ppid == 1000);
    REQ(p.utime == 111 && p.stime == 222 && p.cpuTicks() == 333);
    REQ(p.nice == 5 && p.priority == 25 && p.threads == 3 && p.startTicks == 987654 && rss == 321);
    return "";
  });
  runTest("U02", "stat parse: name with spaces and parentheses", []() -> std::string {
    ProcessInfo p; long rss = 0;
    REQ(parseStatText(makeStat(77, "a (b) c", 'R', 5, 1, 2, 0, 1, 10, 4), p, rss));
    REQ(p.name == "a (b) c" && p.state == 'R' && p.ppid == 5 && p.utime == 1 && p.stime == 2);
    return "";
  });
  runTest("U03", "stat parse: name that imitates later fields \"x) S 9 (y\"", []() -> std::string {
    ProcessInfo p; long rss = 0;
    REQ(parseStatText(makeStat(88, "x) S 9 (y", 'T', 6, 7, 8, 0, 1, 10, 4), p, rss));
    REQ(p.name == "x) S 9 (y" && p.state == 'T' && p.ppid == 6 && p.utime == 7 && p.stime == 8);
    return "";
  });
  runTest("U04", "stat parse: malformed / truncated input is rejected (no crash)", []() -> std::string {
    ProcessInfo p; long rss = 0;
    REQ(!parseStatText("", p, rss));
    REQ(!parseStatText("123 no parentheses here S 1", p, rss));
    REQ(!parseStatText("123 (short) S 1 2 3", p, rss));
    REQ(!parseStatText("abc (x) S 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0", p, rss));
    REQ(!parseStatText(")(", p, rss));
    return "";
  });
  runTest("U05", "status parse: Uid and VmRSS; kernel thread without VmRSS", []() -> std::string {
    StatusInfo s;
    REQ(parseStatusText("Name:\tbash\nUid:\t1000\t1000\t1000\t1000\nVmRSS:\t  5432 kB\n", s));
    REQ(s.hasUid && s.uid == 1000 && s.hasVmRss && s.vmRssKb == 5432);
    StatusInfo k;
    REQ(parseStatusText("Name:\tkthreadd\nUid:\t0\t0\t0\t0\n", k));
    REQ(k.hasUid && k.uid == 0 && !k.hasVmRss);
    StatusInfo e;
    REQ(!parseStatusText("garbage\n", e));
    return "";
  });
  runTest("U06", "meminfo parse and Used = Total - Available (Free != Available)", []() -> std::string {
    MemInfo m;
    REQ(parseMemInfoText("MemTotal:       8000000 kB\nMemFree:        1000000 kB\nMemAvailable:   5000000 kB\n"
                         "Buffers:         200000 kB\nCached:         3000000 kB\n", m));
    REQ(m.totalKb == 8000000 && m.freeKb == 1000000 && m.availableKb == 5000000 && m.hasAvailable);
    REQ(m.usedKb() == 3000000);
    MemInfo old;  // very old kernel without MemAvailable
    REQ(parseMemInfoText("MemTotal: 1000 kB\nMemFree: 100 kB\nBuffers: 50 kB\nCached: 150 kB\n", old));
    REQ(!old.hasAvailable && old.usedKb() == 700);
    MemInfo bad;
    REQ(!parseMemInfoText("Nothing: 1 kB\n", bad));
    return "";
  });
  runTest("U07", "/proc/stat total: sums 8 columns, ignores guest columns and cpuN lines", []() -> std::string {
    unsigned long long t = 0;
    REQ(parseCpuStatText("cpu  100 10 50 800 20 5 5 10 999 999\ncpu0 1 1 1 1 1 1 1 1 1 1\n", t));
    REQ(t == 1000);
    REQ(!parseCpuStatText("cpu0 1 1 1 1\n", t));
    return "";
  });

  // ---------------- CPU calculation ----------------
  runTest("U08", "CPU formula: value, division by zero, backwards counters, clamp", []() -> std::string {
    double pct = -1;
    REQ(CpuTracker::computePercent(100, 150, 1000, 1400, 4, pct));  // 50/400*4*100
    REQ(std::fabs(pct - 50.0) < 1e-9);
    REQ(CpuTracker::computePercent(0, 100, 0, 100, 1, pct) && std::fabs(pct - 100.0) < 1e-9);  // one busy core = 100%
    REQ(!CpuTracker::computePercent(100, 150, 1000, 1000, 4, pct));  // delta_total == 0
    REQ(!CpuTracker::computePercent(100, 150, 1000, 900, 4, pct));   // total went backwards
    REQ(!CpuTracker::computePercent(200, 150, 1000, 1400, 4, pct));  // process ticks went backwards
    REQ(CpuTracker::computePercent(0, 1000, 0, 100, 2, pct) && std::fabs(pct - 200.0) < 1e-9);  // clamp to cpus*100
    return "";
  });
  runTest("U09", "CpuTracker: first sample invalid, second valid, PID reuse invalid, too-soon sample reuses value", []() -> std::string {
    CpuTracker t(4, 100);
    std::vector<ProcessInfo> a{mk(10, 1, "p", 'R', 100, 0, false, 0)};
    a[0].utime = 100;
    t.update(a, 1000);
    REQ(!a[0].cpuValid);  // first sample: no percentage
    std::vector<ProcessInfo> b{mk(10, 1, "p", 'R', 100, 0, false, 0)};
    b[0].utime = 150;
    t.update(b, 1400);
    REQ(b[0].cpuValid && std::fabs(b[0].cpuPercent - 50.0) < 1e-6);
    std::vector<ProcessInfo> c{mk(10, 1, "p", 'R', 100, 0, false, 0)};
    c[0].utime = 151;
    t.update(c, 1410);  // only 10 ticks later (< 0.2 s): value reused, not recomputed
    REQ(c[0].cpuValid && std::fabs(c[0].cpuPercent - 50.0) < 1e-6);
    std::vector<ProcessInfo> d{mk(10, 1, "p", 'R', 100, 0, false, 0)};
    d[0].utime = 350;
    t.update(d, 1810);  // 200 ticks / 410 total ticks * 4 cpus * 100
    REQ(d[0].cpuValid && std::fabs(d[0].cpuPercent - 195.122) < 0.01);
    std::vector<ProcessInfo> e{mk(10, 1, "newproc", 'R', 555, 0, false, 0)};  // same PID, different start time
    e[0].utime = 5;
    t.update(e, 2300);
    REQ(!e[0].cpuValid);
    std::vector<ProcessInfo> f{mk(10, 1, "newproc", 'R', 555, 0, false, 0)};
    t.update(f, 0);  // /proc/stat unreadable
    REQ(!f[0].cpuValid);
    return "";
  });

  // ---------------- sorting / filtering / counting ----------------
  runTest("U10", "sorting by CPU, memory, PID, name, ascending and descending", []() -> std::string {
    std::vector<ProcessInfo> v{mk(30, 1, "Zed", 'S', 1, 5.0, true, 100), mk(10, 1, "alpha", 'R', 2, 90.0, true, 900),
                               mk(20, 1, "Beta", 'S', 3, 0, false, 500)};
    ViewOptions o;
    o.key = SortKey::Cpu; o.descending = true;
    auto r = applyView(v, o);
    REQ(r[0].pid == 10 && r[1].pid == 30 && r[2].pid == 20);  // unknown CPU sorts last
    o.descending = false; r = applyView(v, o);
    REQ(r[0].pid == 20 && r[2].pid == 10);
    o.key = SortKey::Mem; o.descending = true; r = applyView(v, o);
    REQ(r[0].pid == 10 && r[1].pid == 20 && r[2].pid == 30);
    o.key = SortKey::Pid; o.descending = false; r = applyView(v, o);
    REQ(r[0].pid == 10 && r[1].pid == 20 && r[2].pid == 30);
    o.descending = true; r = applyView(v, o);
    REQ(r[0].pid == 30 && r[2].pid == 10);
    o.key = SortKey::Name; o.descending = false; r = applyView(v, o);  // case-insensitive: alpha, Beta, Zed
    REQ(r[0].name == "alpha" && r[1].name == "Beta" && r[2].name == "Zed");
    return "";
  });
  runTest("U11", "filtering by name (case-insensitive), user name, numeric UID and state", []() -> std::string {
    std::vector<ProcessInfo> v{mk(1, 0, "Firefox", 'S', 1, 0, false, 1, "alice", 1000),
                               mk(2, 0, "firefox-bin", 'S', 2, 0, false, 1, "bob", 1001),
                               mk(3, 0, "sshd", 'Z', 3, 0, false, 1, "root", 0)};
    ViewOptions o;
    o.nameFilter = "FIRE";
    REQ(applyView(v, o).size() == 2);
    o = ViewOptions(); o.userFilter = "bob";
    REQ(applyView(v, o).size() == 1 && applyView(v, o)[0].pid == 2);
    o = ViewOptions(); o.userFilter = "0";
    REQ(applyView(v, o).size() == 1 && applyView(v, o)[0].pid == 3);
    o = ViewOptions(); o.stateFilter = 'Z';
    REQ(applyView(v, o).size() == 1 && applyView(v, o)[0].name == "sshd");
    o = ViewOptions(); o.nameFilter = "fire"; o.userFilter = "bob";
    REQ(applyView(v, o).size() == 1);
    o = ViewOptions(); o.nameFilter = "nothing-matches";
    REQ(applyView(v, o).empty());
    return "";
  });
  runTest("U12", "state counts R/S/D/T/Z are separate and add up to the total", []() -> std::string {
    std::vector<ProcessInfo> v;
    const char states[] = {'R', 'R', 'S', 'S', 'S', 'D', 'T', 't', 'Z', 'I', 'X'};
    int pid = 1;
    for (char s : states) v.push_back(mk(pid++, 0, "p", s, 1, 0, false, 0));
    StateCounts c = countStates(v);
    REQ(c.total == 11 && c.running == 2 && c.sleeping == 3 && c.diskWait == 1 && c.stopped == 2 && c.zombie == 1 &&
        c.idle == 1 && c.other == 1);
    REQ(c.running + c.sleeping + c.diskWait + c.stopped + c.zombie + c.idle + c.other == c.total);
    return "";
  });

  // ---------------- tree ----------------
  runTest("U13", "process tree: PPID links, missing parent, parent cycle, filter keeps ancestors", []() -> std::string {
    std::vector<ProcessInfo> v{mk(1, 0, "init", 'S', 1, 0, false, 0), mk(2, 1, "two", 'S', 2, 0, false, 0),
                               mk(3, 1, "three", 'S', 3, 0, false, 0), mk(4, 2, "four", 'S', 4, 0, false, 0),
                               mk(50, 999, "orphan", 'S', 5, 0, false, 0), mk(60, 61, "cycA", 'S', 6, 0, false, 0),
                               mk(61, 60, "cycB", 'S', 7, 0, false, 0), mk(70, 70, "self", 'S', 8, 0, false, 0)};
    auto lines = buildTreeLines(v, nullptr);
    REQ(lines.size() == v.size());  // every process printed exactly once (no loop, nothing lost)
    REQ(lines[0].proc->pid == 1 && lines[0].prefix.empty());
    REQ(lines[1].proc->pid == 2 && lines[1].prefix == "|- ");
    REQ(lines[2].proc->pid == 4 && lines[2].prefix == "|  `- ");
    REQ(lines[3].proc->pid == 3 && lines[3].prefix == "`- ");
    REQ(lines[4].proc->pid == 50 && lines[4].note.find("999") != std::string::npos);  // missing parent noted
    ViewOptions f; f.nameFilter = "four";
    auto fl = buildTreeLines(v, &f);
    REQ(fl.size() == 3 && fl[0].proc->pid == 1 && fl[1].proc->pid == 2 && fl[2].proc->pid == 4);
    return "";
  });

  // ---------------- events / alerts / logging ----------------
  runTest("U14", "Watcher: baseline has no START; START, EXIT, Z-state change, PID reuse", []() -> std::string {
    Logger lg; std::string err;
    REQ(lg.open(tmpLog("events"), err));
    EventLog ev(lg, 100);
    Watcher w(ev);
    std::vector<ProcessInfo> a{mk(10, 1, "a", 'S', 100, 0, false, 0), mk(11, 1, "b", 'S', 110, 0, false, 0)};
    w.update(a);
    REQ(countOccurrences(ev.recent(), "START") == 0);   // existing processes are not "new"
    REQ(countOccurrences(ev.recent(), "baseline") == 1);
    std::vector<ProcessInfo> b = a;
    b.push_back(mk(12, 10, "c", 'S', 300, 0, false, 0));
    w.update(b);
    REQ(countOccurrences(ev.recent(), "START") == 1);
    std::vector<ProcessInfo> c{b[0], b[2]};  // pid 11 gone
    w.update(c);
    REQ(countOccurrences(ev.recent(), "EXIT") == 1);
    std::vector<ProcessInfo> d = c;
    d[1].state = 'Z';
    w.update(d);
    REQ(countOccurrences(ev.recent(), "STATE") == 1 && countOccurrences(ev.recent(), "S -> Z") == 1);
    std::vector<ProcessInfo> e = d;
    e[0].state = 'R';  // S -> R is not logged (would be noise)
    w.update(e);
    REQ(countOccurrences(ev.recent(), "STATE") == 1);
    std::vector<ProcessInfo> f = e;
    f[0].startTicks = 777;  // same PID, new start time = old process exited, new one started
    int startsBefore = countOccurrences(ev.recent(), "START"), exitsBefore = countOccurrences(ev.recent(), "EXIT");
    w.update(f);
    REQ(countOccurrences(ev.recent(), "START") == startsBefore + 1 && countOccurrences(ev.recent(), "EXIT") == exitsBefore + 1);
    return "";
  });
  runTest("U15", "Alerts: fire once per crossing, re-arm after dropping; memory alert; no CPU alert without valid sample", []() -> std::string {
    Logger lg; std::string err;
    REQ(lg.open(tmpLog("events"), err));
    EventLog ev(lg, 100);
    Watcher w(ev);
    w.setCpuThreshold(50.0);
    w.setMemThresholdMb(100);
    std::vector<ProcessInfo> base{mk(10, 1, "hog", 'R', 100, 10.0, true, 1024)};
    w.update(base);  // baseline: rss 1 MB, cpu 10 -> nothing
    REQ(countOccurrences(ev.recent(), "ALERT") == 0);
    auto hot = base; hot[0].cpuPercent = 80.0;
    w.update(hot); w.update(hot); w.update(hot);  // three scans over threshold -> ONE alert
    REQ(countOccurrences(ev.recent(), "ALERT") == 1);
    w.update(base);  // drops below
    w.update(hot);   // crosses again -> second alert
    REQ(countOccurrences(ev.recent(), "ALERT") == 2);
    auto big = base; big[0].rssKb = 300 * 1024;
    w.update(big); w.update(big);
    REQ(countOccurrences(ev.recent(), "ALERT") == 3 && countOccurrences(ev.recent(), "RSS 300 MB") == 1);
    auto unknown = base; unknown[0].cpuValid = false; unknown[0].cpuPercent = 99.0;
    w.update(unknown);
    REQ(countOccurrences(ev.recent(), "ALERT") == 3);  // CPU not measured -> no CPU alert
    return "";
  });
  runTest("U16", "Logger writes timestamped lines to the file", []() -> std::string {
    std::remove(tmpLog("logger").c_str());
    Logger lg; std::string err;
    REQ(lg.open(tmpLog("logger"), err));
    lg.log("START", "pid=1 test");
    lg.log("EXIT", "pid=1 test");
    std::string text;
    REQ(readWholeFile(tmpLog("logger"), text) == 0);
    // format: YYYY-MM-DD HH:MM:SS [TAG] message
    REQ(text.size() > 20 && text[4] == '-' && text[7] == '-' && text[10] == ' ' && text[13] == ':');
    REQ(text.find("[START] pid=1 test") != std::string::npos && text.find("[EXIT] pid=1 test") != std::string::npos);
    Logger bad;
    REQ(!bad.open("/proc/nonexistent_dir/x.log", err) && !err.empty());  // failure is reported, not fatal
    return "";
  });

  // ---------------- real /proc ----------------
  runTest("U17", "real /proc: this test process is listed with correct PID, PPID, name, state, RSS, user", []() -> std::string {
    UserCache users;
    ScanStats st;
    auto procs = scanProcesses(users, st);
    REQ(st.ok > 0 && procs.size() == static_cast<size_t>(st.ok));
    const ProcessInfo* me = nullptr;
    for (const auto& p : procs) if (p.pid == static_cast<int>(getpid())) me = &p;
    REQ(me != nullptr);
    REQ(me->ppid == static_cast<int>(getppid()));
    std::string comm;
    REQ(readWholeFile("/proc/self/comm", comm) == 0);  // independent source for the expected name
    while (!comm.empty() && comm.back() == '\n') comm.pop_back();
    REQ(me->name == comm);
    REQ(me->state == 'R');
    REQ(me->uid == static_cast<unsigned>(getuid()) && !me->user.empty() && me->user != "?");
    std::string status;
    REQ(readWholeFile("/proc/self/status", status) == 0);
    size_t pos = status.find("VmRSS:");
    REQ(pos != std::string::npos);
    long rss = std::atol(status.c_str() + pos + 6);
    REQ(me->rssKb > 0 && std::labs(me->rssKb - rss) < 2048);
    MemInfo mi;
    REQ(readMemInfo(mi) && mi.totalKb > 0 && mi.usedKb() <= mi.totalKb);
    unsigned long long total = 0;
    REQ(readTotalCpuTicks(total) && total > 0);
    return "";
  });
  runTest("U18", "real /proc: a PID that does not exist is reported as Vanished (no crash)", []() -> std::string {
    UserCache users;
    ProcessInfo p;
    REQ(readProcess(2147483000, users, p) == ReadResult::Vanished);
    REQ(readProcess(-5, users, p) == ReadResult::Vanished);
    return "";
  });
  runTest("U19", "resource cleanup: file descriptor count is unchanged after 300 scans", []() -> std::string {
    UserCache users;
    ScanStats st;
    scanProcesses(users, st);  // warm up (user cache etc.)
    int before = countFds();
    for (int i = 0; i < 300; ++i) {
      scanProcesses(users, st);
      MemInfo m; readMemInfo(m);
      unsigned long long t; readTotalCpuTicks(t);
    }
    int after = countFds();
    REQ(before > 0 && before == after);
    return "";
  });
  runTest("U20", "a process that disappears mid-scan does not crash the scanner (200 short-lived children)", []() -> std::string {
    UserCache users;
    ScanStats st;
    int vanishedTotal = 0;
    for (int round = 0; round < 20; ++round) {
      std::vector<pid_t> kids;
      for (int i = 0; i < 10; ++i) {
        pid_t c = fork();
        if (c == 0) _exit(0);
        kids.push_back(c);
      }
      auto procs = scanProcesses(users, st);  // children are exiting right now
      vanishedTotal += st.vanished;
      REQ(!procs.empty());
      for (pid_t c : kids) waitpid(c, nullptr, 0);
    }
    (void)vanishedTotal;
    return "";
  });

  // ---------------- control ----------------
  runTest("U21", "control safety: PID 1 and the monitor itself are never signalled or re-niced", []() -> std::string {
    UserCache users;
    REQ(isProtectedPid(1) && isProtectedPid(static_cast<int>(getpid())) && isProtectedPid(0));
    ActionResult r = sendSignalChecked(ProcId{1, 1}, SIGTERM, users);
    REQ(!r.ok && r.message.find("PID 1") != std::string::npos);
    r = sendSignalChecked(ProcId{static_cast<int>(getpid()), 1}, SIGSTOP, users);
    REQ(!r.ok && r.message.find("itself") != std::string::npos);
    r = changePriority(ProcId{1, 1}, 5, users);
    REQ(!r.ok);
    r = sendSignalChecked(ProcId{12345, 1}, SIGKILL, users);
    REQ(!r.ok && r.message.find("only SIGTERM") != std::string::npos);  // unsupported signal rejected
    REQ(!changePriority(ProcId{12345, 1}, 99, users).ok);               // out-of-range nice rejected
    return "";
  });
  runTest("U22", "control on a real child: SIGSTOP -> T, SIGCONT -> running, PID-reuse refused, SIGTERM -> exits", []() -> std::string {
    UserCache users;
    pid_t c = fork();
    if (c == 0) { for (;;) pause(); }
    ProcessInfo ci;
    for (int i = 0; i < 50 && readProcess(c, users, ci) != ReadResult::Ok; ++i) usleep(10000);
    ProcId id = ci.id();
    ActionResult r = sendSignalChecked(id, SIGSTOP, users);
    ProcessInfo after;
    REQ(r.ok && readProcess(c, users, after) == ReadResult::Ok && (after.state == 'T' || after.state == 't'));
    r = sendSignalChecked(id, SIGCONT, users);
    REQ(r.ok && readProcess(c, users, after) == ReadResult::Ok && after.state != 'T');
    ProcId wrong{static_cast<int>(c), id.startTicks + 1};  // pretend the PID was reused
    r = sendSignalChecked(wrong, SIGTERM, users);
    REQ(!r.ok && r.message.find("DIFFERENT") != std::string::npos);
    REQ(readProcess(c, users, after) == ReadResult::Ok && after.state != 'Z');  // the child was NOT touched
    r = sendSignalChecked(id, SIGTERM, users);
    REQ(r.ok);  // child terminated (it is a zombie until we wait for it, because WE are its parent)
    r = sendSignalChecked(id, SIGTERM, users);
    REQ(!r.ok && r.message.find("ZOMBIE") != std::string::npos);  // signalling a zombie is refused honestly
    waitpid(c, nullptr, 0);
    REQ(readProcess(c, users, after) == ReadResult::Vanished);
    r = sendSignalChecked(id, SIGTERM, users);
    REQ(!r.ok && r.message.find("no longer exists") != std::string::npos);
    return "";
  });
  runTest("U23", "priority: raising nice works and is verified; lowering it fails with a permission message for normal users", []() -> std::string {
    UserCache users;
    pid_t c = fork();
    if (c == 0) { for (;;) pause(); }
    ProcessInfo ci;
    for (int i = 0; i < 50 && readProcess(c, users, ci) != ReadResult::Ok; ++i) usleep(10000);
    ProcId id = ci.id();
    ActionResult r = changePriority(id, 7, users);
    int nice = 0; std::string err;
    REQ(r.ok && getNiceValue(c, nice, err) && nice == 7);
    std::string result;
    if (geteuid() == 0) {
      result = "SKIP: running as root, lowering nice is allowed (re-run as a normal user to test the permission error)";
    } else {
      r = changePriority(id, -5, users);
      if (r.ok || r.message.find("permission denied") == std::string::npos) result = "expected a permission error, got: " + r.message;
    }
    kill(c, SIGKILL);
    waitpid(c, nullptr, 0);
    return result;
  });

  std::printf("\nSummary: %d passed, %d failed, %d skipped\n", g_pass, g_fail, g_skip);
  return g_fail == 0 ? 0 : 1;
}
