#include "events.hpp"

#include <cstdio>
#include <iterator>

void EventLog::add(const std::string& tag, const std::string& message) {
  logger_.log(tag, message);
  recent_.push_back("[" + Logger::timestamp(false) + "] " + tag + " " + message);
  while (recent_.size() > keep_) recent_.pop_front();
}

std::string describeProcess(const ProcessInfo& p) {
  return "pid=" + std::to_string(p.pid) + " start=" + std::to_string(p.startTicks) + " name=\"" + p.name +
         "\"";
}

namespace {
bool isInteresting(char s) { return s == 'Z' || s == 'T' || s == 't'; }
}  // namespace

void Watcher::update(const std::vector<ProcessInfo>& procs) {
  std::map<ProcId, Known> now;
  for (const ProcessInfo& p : procs) now[p.id()] = Known{p.name, p.state, p.ppid};

  if (!baselineDone_) {
    known_ = now;
    baselineDone_ = true;
    events_.add("INFO", "baseline established: " + std::to_string(now.size()) + " processes already running");
  } else {
    for (const ProcessInfo& p : procs) {
      auto it = known_.find(p.id());
      if (it == known_.end()) {
        events_.add("START", describeProcess(p) + " ppid=" + std::to_string(p.ppid) + " user=" + p.user +
                                 " state=" + std::string(1, p.state));
      } else if (it->second.state != p.state && (isInteresting(it->second.state) || isInteresting(p.state))) {
        events_.add("STATE", describeProcess(p) + " state " + std::string(1, it->second.state) + " -> " +
                                 std::string(1, p.state));
      }
    }
    for (const auto& kv : known_) {
      if (now.find(kv.first) == now.end()) {
        events_.add("EXIT", "pid=" + std::to_string(kv.first.pid) + " start=" + std::to_string(kv.first.startTicks) +
                                " name=\"" + kv.second.name + "\" (last state " + std::string(1, kv.second.state) + ")");
      }
    }
    known_ = now;
  }

  for (auto it = cpuAlerted_.begin(); it != cpuAlerted_.end();) it = now.count(*it) ? std::next(it) : cpuAlerted_.erase(it);
  for (auto it = memAlerted_.begin(); it != memAlerted_.end();) it = now.count(*it) ? std::next(it) : memAlerted_.erase(it);

  for (const ProcessInfo& p : procs) {
    if (cpuThreshold_ > 0.0 && p.cpuValid) {
      bool over = p.cpuPercent > cpuThreshold_;
      if (over && cpuAlerted_.insert(p.id()).second) {  // insert().second == "was newly added"
        char buf[96];
        std::snprintf(buf, sizeof buf, " CPU %.1f%% exceeds threshold %.1f%%", p.cpuPercent, cpuThreshold_);
        events_.add("ALERT", describeProcess(p) + buf);
      } else if (!over) {
        cpuAlerted_.erase(p.id());  // re-arm
      }
    }
    if (memThresholdMb_ > 0) {
      bool over = p.rssKb / 1024 > memThresholdMb_;
      if (over && memAlerted_.insert(p.id()).second) {
        events_.add("ALERT", describeProcess(p) + " RSS " + std::to_string(p.rssKb / 1024) +
                                 " MB exceeds threshold " + std::to_string(memThresholdMb_) + " MB");
      } else if (!over) {
        memAlerted_.erase(p.id());
      }
    }
  }
}
