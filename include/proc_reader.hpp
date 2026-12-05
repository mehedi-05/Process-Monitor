// proc_reader.hpp - reads process and system information from /proc.
//
// /proc is a "virtual" folder: the kernel creates its files on demand, nothing is
// stored on disk. /proc/<pid>/stat and /proc/<pid>/status describe one process,
// /proc/meminfo describes memory, /proc/stat has total CPU time counters.
//
// The parse* functions work on plain strings (so they can be unit-tested with
// made-up text); the read* functions open the real files.
#pragma once

#include <map>
#include <string>
#include <vector>

// A process is identified by PID *and* its start time. PIDs get reused by the
// kernel after a process exits, but (pid, start time) is unique for the boot.
struct ProcId {
  int pid = 0;
  unsigned long long startTicks = 0;  // /proc/<pid>/stat field 22 (clock ticks since boot)

  bool operator==(const ProcId& o) const { return pid == o.pid && startTicks == o.startTicks; }
  bool operator<(const ProcId& o) const {
    return pid != o.pid ? pid < o.pid : startTicks < o.startTicks;
  }
};

struct ProcessInfo {
  int pid = 0;
  int ppid = 0;
  std::string name;  // "comm" from /proc/<pid>/stat (max 15 chars, may contain spaces/parentheses)
  char state = '?';  // R S D Z T t I ...
  unsigned long long utime = 0;      // CPU ticks spent in user mode
  unsigned long long stime = 0;      // CPU ticks spent in kernel mode
  unsigned long long startTicks = 0;
  long rssKb = 0;                    // resident memory in kB
  unsigned uid = static_cast<unsigned>(-1);
  std::string user = "?";
  long priority = 0;                 // kernel priority (stat field 18)
  long nice = 0;                     // nice value (stat field 19)
  long threads = 1;
  double cpuPercent = 0.0;           // filled in by CpuTracker
  bool cpuValid = false;             // false until two samples exist

  unsigned long long cpuTicks() const { return utime + stime; }
  ProcId id() const { return ProcId{pid, startTicks}; }
};

// Values we need from /proc/<pid>/status.
struct StatusInfo {
  bool hasUid = false;
  unsigned uid = 0;
  bool hasVmRss = false;  // kernel threads and zombies have no VmRSS line
  long vmRssKb = 0;
};

// Values from /proc/meminfo (all in kB).
struct MemInfo {
  long long totalKb = 0;
  long long freeKb = 0;
  long long availableKb = 0;
  long long buffersKb = 0;
  long long cachedKb = 0;
  bool hasAvailable = false;

  // Used = Total - Available (what applications really cannot get back easily).
  long long usedKb() const {
    long long avail = hasAvailable ? availableKb : (freeKb + buffersKb + cachedKb);
    long long used = totalKb - avail;
    return used < 0 ? 0 : used;
  }
};

enum class ReadResult {
  Ok,
  Vanished,   // process exited while we were looking (ENOENT / ESRCH)
  Denied,     // permission error (EACCES / EPERM)
  Malformed,  // file exists but text is incomplete / not understood
};

// Turns numeric UIDs into user names (cached, because lookups are slow).
class UserCache {
 public:
  std::string nameFor(unsigned uid);

 private:
  std::map<unsigned, std::string> cache_;
};

// ---- pure text parsers (testable without /proc) ----
bool parseStatText(const std::string& text, ProcessInfo& out, long& rssPages);
bool parseStatusText(const std::string& text, StatusInfo& out);
bool parseMemInfoText(const std::string& text, MemInfo& out);
// Sums the first line ("cpu  user nice system idle iowait irq softirq steal").
bool parseCpuStatText(const std::string& text, unsigned long long& totalTicks);

// ---- readers that touch the real /proc ----
ReadResult readProcess(int pid, UserCache& users, ProcessInfo& out);

struct ScanStats {
  int seen = 0;       // numeric folders found in /proc
  int ok = 0;
  int vanished = 0;   // exited during the scan (not an error)
  int denied = 0;
  int malformed = 0;
};
std::vector<ProcessInfo> scanProcesses(UserCache& users, ScanStats& stats);

bool readMemInfo(MemInfo& out);
bool readTotalCpuTicks(unsigned long long& total);
long onlineCpuCount();
long clockTicksPerSecond();
