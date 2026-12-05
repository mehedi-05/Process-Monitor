// events.hpp - detects process starts/exits/state changes and CPU/memory alerts.
//
// EventLog   : writes an event to the log file AND keeps the last few for the screen.
// Watcher    : compares each new snapshot with the previous one.
//              * First snapshot = baseline (no "START" events for existing processes).
//              * New (pid, start time) -> START, vanished -> EXIT.
//              * State changes to/from Z or T are logged (R<->S flapping would be noise).
//              * Alerts fire once when a process crosses a threshold and are re-armed
//                when it drops below again (so the screen is not flooded).
#pragma once

#include <deque>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "logger.hpp"
#include "proc_reader.hpp"

class EventLog {
 public:
  explicit EventLog(Logger& logger, size_t keep = 8) : logger_(logger), keep_(keep) {}
  void add(const std::string& tag, const std::string& message);
  const std::deque<std::string>& recent() const { return recent_; }

 private:
  Logger& logger_;
  size_t keep_;
  std::deque<std::string> recent_;
};

class Watcher {
 public:
  explicit Watcher(EventLog& events) : events_(events) {}

  void setCpuThreshold(double percent) { cpuThreshold_ = percent; }      // 0 = off
  void setMemThresholdMb(long megabytes) { memThresholdMb_ = megabytes; }  // 0 = off
  double cpuThreshold() const { return cpuThreshold_; }
  long memThresholdMb() const { return memThresholdMb_; }

  void update(const std::vector<ProcessInfo>& procs);

 private:
  struct Known {
    std::string name;
    char state;
    int ppid;
  };

  EventLog& events_;
  bool baselineDone_ = false;
  std::map<ProcId, Known> known_;
  std::set<ProcId> cpuAlerted_;
  std::set<ProcId> memAlerted_;
  double cpuThreshold_ = 0.0;
  long memThresholdMb_ = 0;
};

// "pid=123 start=4567 name=foo" - PID plus start time identifies a process uniquely.
std::string describeProcess(const ProcessInfo& p);
