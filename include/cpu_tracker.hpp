// cpu_tracker.hpp - CPU % per process from two samples.
//
// Formula (documented in help, README and viva guide):
//   process_ticks      = utime + stime                       (/proc/<pid>/stat 14 + 15)
//   delta_process      = process_ticks_now - process_ticks_before
//   delta_total        = total_cpu_ticks_now - total_cpu_ticks_before   (/proc/stat "cpu" line,
//                        which adds up ALL cores)
//   CPU%               = delta_process / delta_total * online_cpu_count * 100
// With this "per-core" convention one process that keeps one core 100% busy shows ~100%,
// a process using two cores fully shows ~200%, and the maximum is online_cpu_count * 100.
#pragma once

#include <map>
#include <vector>

#include "proc_reader.hpp"

class CpuTracker {
 public:
  CpuTracker(long cpuCount, long clockTicksPerSec);

  // Fills cpuPercent / cpuValid for every process.
  // totalTicks == 0 means "could not read /proc/stat" -> nothing is valid.
  void update(std::vector<ProcessInfo>& procs, unsigned long long totalTicks);

  // The pure calculation (public so it can be unit-tested).
  // Returns false (no percentage) when it would be wrong or divide by zero.
  static bool computePercent(unsigned long long prevProcTicks, unsigned long long curProcTicks,
                             unsigned long long prevTotalTicks, unsigned long long curTotalTicks,
                             long cpuCount, double& percent);

 private:
  struct Sample {
    unsigned long long startTicks;  // identity check: detects PID reuse
    unsigned long long ticks;
  };
  struct Result {
    unsigned long long startTicks;
    double percent;
  };

  long cpuCount_;
  unsigned long long minDeltaTotal_;  // ignore samples closer than ~0.2 s (too noisy)
  bool havePrev_ = false;
  unsigned long long prevTotal_ = 0;
  std::map<int, Sample> prev_;
  std::map<int, Result> last_;
};
