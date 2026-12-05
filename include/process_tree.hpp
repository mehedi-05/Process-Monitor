// process_tree.hpp - builds the parent/child tree from PPID.
#pragma once

#include <string>
#include <vector>

#include "process_view.hpp"
#include "proc_reader.hpp"

struct TreeLine {
  const ProcessInfo* proc = nullptr;  // points into the vector given to buildTreeLines
  std::string prefix;                 // drawing characters such as "|- " or "`- "
  std::string note;                   // e.g. "parent 999 not visible", "cycle?"
};

// `procs` must stay alive while the returned lines are used.
// If `filter` is given, only matching processes AND their ancestors are listed.
std::vector<TreeLine> buildTreeLines(const std::vector<ProcessInfo>& procs, const ViewOptions* filter);
