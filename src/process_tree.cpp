#include "process_tree.hpp"

#include <algorithm>
#include <map>
#include <set>

namespace {

struct Builder {
  const std::vector<ProcessInfo>& procs;
  std::map<int, size_t> indexOf;               
  std::map<int, std::vector<size_t>> children;  
  std::vector<bool> keep;
  std::vector<bool> visited;
  std::vector<TreeLine> lines;

  explicit Builder(const std::vector<ProcessInfo>& p) : procs(p) {}

  void emit(size_t i, const std::string& prefix, const std::string& childIndent, const std::string& note,
            int depth) {
    if (visited[i]) return; 
    visited[i] = true;
    TreeLine line;
    line.proc = &procs[i];
    line.prefix = prefix;
    line.note = note;
    lines.push_back(line);
    if (depth > 200) return;  

    std::vector<size_t> kids;
    auto it = children.find(procs[i].pid);
    if (it != children.end()) {
      for (size_t k : it->second) {
        if (keep[k] && !visited[k]) kids.push_back(k);
      }
    }
    for (size_t n = 0; n < kids.size(); ++n) {
      bool last = (n + 1 == kids.size());
      emit(kids[n], childIndent + (last ? "`- " : "|- "), childIndent + (last ? "   " : "|  "), "",
           depth + 1);
    }
  }
};

} 

std::vector<TreeLine> buildTreeLines(const std::vector<ProcessInfo>& procs, const ViewOptions* filter) {
  Builder b(procs);
  const size_t n = procs.size();
  b.keep.assign(n, true);
  b.visited.assign(n, false);
  for (size_t i = 0; i < n; ++i) b.indexOf[procs[i].pid] = i;

  if (filter != nullptr && filter->hasFilter()) {
    b.keep.assign(n, false);
    for (size_t i = 0; i < n; ++i) {
      if (!matchesView(procs[i], *filter)) continue;
      size_t cur = i;
      for (size_t steps = 0; steps <= n; ++steps) {  // step limit = cycle protection
        b.keep[cur] = true;
        auto parent = b.indexOf.find(procs[cur].ppid);
        if (procs[cur].ppid <= 0 || parent == b.indexOf.end() || parent->second == cur) break;
        cur = parent->second;
      }
    }
  }

  std::vector<size_t> roots;
  for (size_t i = 0; i < n; ++i) {
    auto parent = b.indexOf.find(procs[i].ppid);
    if (procs[i].ppid > 0 && parent != b.indexOf.end() && procs[i].ppid != procs[i].pid) {
      b.children[procs[i].ppid].push_back(i);
    } else {
      roots.push_back(i);  // PPID 0, missing parent (exited / hidden) or self-parent
    }
  }
  for (auto& kv : b.children) {
    std::sort(kv.second.begin(), kv.second.end(),
              [&procs](size_t x, size_t y) { return procs[x].pid < procs[y].pid; });
  }
  std::sort(roots.begin(), roots.end(), [&procs](size_t x, size_t y) { return procs[x].pid < procs[y].pid; });

  for (size_t r : roots) {
    if (!b.keep[r]) continue;
    std::string note;
    if (procs[r].ppid > 0 && procs[r].ppid != procs[r].pid && b.indexOf.count(procs[r].ppid) == 0) {
      note = "parent " + std::to_string(procs[r].ppid) + " not visible";
    }
    b.emit(r, "", "", note, 0);
  }

  for (size_t i = 0; i < n; ++i) {
    if (b.keep[i] && !b.visited[i]) b.emit(i, "", "", "inconsistent parent link", 0);
  }
  return b.lines;
}
