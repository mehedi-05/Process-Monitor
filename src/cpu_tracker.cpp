#include "cpu_tracker.hpp"

CpuTracker::CpuTracker(long cpuCount, long clockTicksPerSec)
    : cpuCount_(cpuCount < 1 ? 1 : cpuCount),
      minDeltaTotal_(static_cast<unsigned long long>(cpuCount_) *
                     static_cast<unsigned long long>(clockTicksPerSec) / 5) {}

bool CpuTracker::computePercent(unsigned long long prevProcTicks, unsigned long long curProcTicks,
                                unsigned long long prevTotalTicks, unsigned long long curTotalTicks,
                                long cpuCount, double& percent) {
  if (curTotalTicks <= prevTotalTicks) return false;  
  if (curProcTicks < prevProcTicks) return false;     
  double deltaProc = static_cast<double>(curProcTicks - prevProcTicks);
  double deltaTotal = static_cast<double>(curTotalTicks - prevTotalTicks);
  double pct = deltaProc / deltaTotal * static_cast<double>(cpuCount) * 100.0;
  double maxPct = static_cast<double>(cpuCount) * 100.0;
  if (pct > maxPct) pct = maxPct; 
  percent = pct;
  return true;
}

void CpuTracker::update(std::vector<ProcessInfo>& procs, unsigned long long totalTicks) {
  for (ProcessInfo& p : procs) {
    p.cpuValid = false;
    p.cpuPercent = 0.0;
  }
  if (totalTicks == 0) return;  
  auto remember = [&]() {
    prev_.clear();
    for (const ProcessInfo& p : procs) prev_[p.pid] = Sample{p.startTicks, p.cpuTicks()};
    prevTotal_ = totalTicks;
    havePrev_ = true;
  };

  if (!havePrev_) {  
    remember();
    return;
  }

  if (totalTicks <= prevTotal_ || totalTicks - prevTotal_ < minDeltaTotal_) {
  
    for (ProcessInfo& p : procs) {
      auto it = last_.find(p.pid);
      if (it != last_.end() && it->second.startTicks == p.startTicks) {
        p.cpuValid = true;
        p.cpuPercent = it->second.percent;
      }
    }
    return;
  }

  last_.clear();
  for (ProcessInfo& p : procs) {
    auto it = prev_.find(p.pid);
    if (it == prev_.end() || it->second.startTicks != p.startTicks) continue;
    double pct = 0.0;
    if (computePercent(it->second.ticks, p.cpuTicks(), prevTotal_, totalTicks, cpuCount_, pct)) {
      p.cpuValid = true;
      p.cpuPercent = pct;
      last_[p.pid] = Result{p.startTicks, pct};
    }
  }
  remember();
}
