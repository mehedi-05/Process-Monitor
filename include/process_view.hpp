// process_view.hpp - sorting, filtering and state counting of a process snapshot.
#pragma once

#include <string>
#include <vector>

#include "proc_reader.hpp"

enum class SortKey { Cpu, Mem, Pid, Name };

struct ViewOptions {
  SortKey key = SortKey::Cpu;
  bool descending = true;
  std::string nameFilter;  // case-insensitive substring of the process name
  std::string userFilter;  // exact user name or numeric UID
  char stateFilter = 0;    // 0 = all, otherwise e.g. 'Z'

  bool hasFilter() const { return !nameFilter.empty() || !userFilter.empty() || stateFilter != 0; }
};

const char* sortKeyName(SortKey key);
std::string toLower(const std::string& s);
bool matchesView(const ProcessInfo& p, const ViewOptions& v);
std::vector<ProcessInfo> applyView(const std::vector<ProcessInfo>& all, const ViewOptions& v);

struct StateCounts {
  int total = 0;
  int running = 0;   // R
  int sleeping = 0;  // S
  int diskWait = 0;  // D (uninterruptible sleep) - counted separately on purpose
  int stopped = 0;   // T and t
  int zombie = 0;    // Z
  int idle = 0;      // I (idle kernel threads)
  int other = 0;     // X, K, W, P ... anything else
};
StateCounts countStates(const std::vector<ProcessInfo>& procs);
