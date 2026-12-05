#include "process_view.hpp"

#include <algorithm>
#include <cctype>

const char* sortKeyName(SortKey key) {
  switch (key) {
    case SortKey::Cpu: return "CPU";
    case SortKey::Mem: return "MEM";
    case SortKey::Pid: return "PID";
    case SortKey::Name: return "NAME";
  }
  return "?";
}

std::string toLower(const std::string& s) {
  std::string r = s;
  std::transform(r.begin(), r.end(), r.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return r;
}

bool matchesView(const ProcessInfo& p, const ViewOptions& v) {
  if (!v.nameFilter.empty() && toLower(p.name).find(toLower(v.nameFilter)) == std::string::npos) {
    return false;
  }
  if (!v.userFilter.empty() && p.user != v.userFilter && std::to_string(p.uid) != v.userFilter) {
    return false;
  }
  if (v.stateFilter != 0 && p.state != v.stateFilter) return false;
  return true;
}

namespace {
int compareByKey(const ProcessInfo& a, const ProcessInfo& b, SortKey key) {
  switch (key) {
    case SortKey::Cpu: {
      double ca = a.cpuValid ? a.cpuPercent : -1.0;  // unknown CPU sorts as "lowest"
      double cb = b.cpuValid ? b.cpuPercent : -1.0;
      return ca < cb ? -1 : (ca > cb ? 1 : 0);
    }
    case SortKey::Mem: return a.rssKb < b.rssKb ? -1 : (a.rssKb > b.rssKb ? 1 : 0);
    case SortKey::Pid: return a.pid < b.pid ? -1 : (a.pid > b.pid ? 1 : 0);
    case SortKey::Name: {
      std::string na = toLower(a.name), nb = toLower(b.name);
      return na < nb ? -1 : (na > nb ? 1 : 0);
    }
  }
  return 0;
}
}  

std::vector<ProcessInfo> applyView(const std::vector<ProcessInfo>& all, const ViewOptions& v) {
  std::vector<ProcessInfo> out;
  for (const ProcessInfo& p : all) {
    if (matchesView(p, v)) out.push_back(p);
  }
  std::stable_sort(out.begin(), out.end(), [&v](const ProcessInfo& a, const ProcessInfo& b) {
    int c = compareByKey(a, b, v.key);
    if (c == 0) return a.pid < b.pid;  // stable, predictable order for ties
    return v.descending ? c > 0 : c < 0;
  });
  return out;
}

StateCounts countStates(const std::vector<ProcessInfo>& procs) {
  StateCounts c;
  for (const ProcessInfo& p : procs) {
    ++c.total;
    switch (p.state) {
      case 'R': ++c.running; break;
      case 'S': ++c.sleeping; break;
      case 'D': ++c.diskWait; break;
      case 'T': case 't': ++c.stopped; break;
      case 'Z': ++c.zombie; break;
      case 'I': ++c.idle; break;
      default: ++c.other; break;
    }
  }
  return c;
}
