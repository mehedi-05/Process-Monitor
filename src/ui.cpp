#include "ui.hpp"

#include <signal.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <thread>

#include "control.hpp"
#include "process_tree.hpp"
#include "raii.hpp"

namespace {

std::string sanitize(const std::string& s) {  
  std::string r = s;
  for (char& c : r) {
    if (static_cast<unsigned char>(c) < 32 || c == 127) c = '?';
  }
  return r;
}

std::string fmtMem(long long kb) {
  char buf[32];
  if (kb >= 1048576) std::snprintf(buf, sizeof buf, "%.2f GiB", static_cast<double>(kb) / 1048576.0);
  else std::snprintf(buf, sizeof buf, "%.0f MiB", static_cast<double>(kb) / 1024.0);
  return buf;
}

const char* colorFor(char state) {
  switch (state) {
    case 'Z': return "\033[31m";        
    case 'T': case 't': return "\033[33m";  
    case 'R': return "\033[32m";      
    default: return "";
  }
}

std::string trim(const std::string& s) {
  size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return "";
  size_t b = s.find_last_not_of(" \t\r\n");
  return s.substr(a, b - a + 1);
}

bool parseLong(const std::string& s, long& v) {
  if (s.empty()) return false;
  char* end = nullptr;
  errno = 0;
  v = std::strtol(s.c_str(), &end, 10);
  return errno == 0 && *end == '\0';
}

bool parseDouble(const std::string& s, double& v) {
  if (s.empty()) return false;
  char* end = nullptr;
  errno = 0;
  v = std::strtod(s.c_str(), &end);
  return errno == 0 && *end == '\0' && v == v;  
}

std::string formatRow(const ProcessInfo& p, const std::string& nameColumn) {
  char cpu[16];
  if (p.cpuValid) std::snprintf(cpu, sizeof cpu, "%.1f", p.cpuPercent);
  else std::snprintf(cpu, sizeof cpu, "--");
  char buf[512];
  std::snprintf(buf, sizeof buf, "%7d %7d %c %-10.10s %6s %9ld  %s", p.pid, p.ppid, p.state,
                sanitize(p.user).c_str(), cpu, p.rssKb, nameColumn.c_str());
  return buf;
}

const char* kTableHeader = "    PID    PPID S USER         CPU%   RSS(kB)  NAME";

} 

App::App(const Settings& settings)
    : s_(settings),
      events_(logger_),
      watcher_(events_),
      cpus_(onlineCpuCount()),
      cpu_(cpus_, clockTicksPerSecond()) {
  std::string err;
  if (!logger_.open(s_.logPath, err)) message_ = "WARNING: logging disabled (" + err + ")";
  watcher_.setCpuThreshold(s_.cpuAlert);
  watcher_.setMemThresholdMb(s_.memAlertMb);
  color_ = s_.color && term_.isTty();
  logger_.log("INFO", "monitor started, pid=" + std::to_string(::getpid()));
}

void App::scan() {
  unsigned long long total = 0;
  if (!readTotalCpuTicks(total)) total = 0;  // 0 => CpuTracker shows "--" instead of a guess
  std::vector<ProcessInfo> procs = scanProcesses(users_, scanStats_);
  cpu_.update(procs, total);
  watcher_.update(procs);
  haveMem_ = readMemInfo(mem_);
  procs_ = std::move(procs);
}

const ProcessInfo* App::findProcess(int pid) const {
  for (const ProcessInfo& p : procs_) {
    if (p.pid == pid) return &p;
  }
  return nullptr;
}

std::string App::buildScreen(int maxRows, bool batch) {
  const bool color = color_ && !batch;
  const size_t cols = static_cast<size_t>(term_.cols());
  std::vector<std::string> out;

  out.push_back("Process Monitor (mini htop)   " + Logger::timestamp(true) + "   refresh " +
                [&] { char b[16]; std::snprintf(b, sizeof b, "%.1f", s_.intervalSec); return std::string(b); }() +
                "s   view " + (s_.treeMode ? "TREE" : "LIST"));
  out.push_back(std::string("Sort: ") + sortKeyName(s_.view.key) + (s_.view.descending ? " desc" : " asc") +
                "   Filter: name=" + (s_.view.nameFilter.empty() ? "-" : s_.view.nameFilter) +
                " user=" + (s_.view.userFilter.empty() ? "-" : s_.view.userFilter) +
                " state=" + (s_.view.stateFilter ? std::string(1, s_.view.stateFilter) : "-"));
  if (haveMem_) {
    out.push_back("Memory: Total " + fmtMem(mem_.totalKb) + " | Used " + fmtMem(mem_.usedKb()) + " | Free " +
                  fmtMem(mem_.freeKb) + " | Available " + fmtMem(mem_.hasAvailable ? mem_.availableKb : 0) +
                  "   (Used = Total - Available)");
  } else {
    out.push_back("Memory: /proc/meminfo could not be read");
  }
  StateCounts c = countStates(procs_);
  out.push_back("CPUs online: " + std::to_string(cpus_) + " | Processes: " + std::to_string(c.total) +
                " | not readable: " + std::to_string(scanStats_.denied + scanStats_.malformed) +
                " | exited during scan: " + std::to_string(scanStats_.vanished));
  out.push_back("States: Running(R) " + std::to_string(c.running) + " | Sleeping(S) " + std::to_string(c.sleeping) +
                " | Disk-wait(D) " + std::to_string(c.diskWait) + " | Stopped(T) " + std::to_string(c.stopped) +
                " | Zombie(Z) " + std::to_string(c.zombie) + " | Idle(I) " + std::to_string(c.idle) +
                " | Other " + std::to_string(c.other));
  {
    std::string a = "Alerts: ";
    char b[32];
    if (watcher_.cpuThreshold() > 0) { std::snprintf(b, sizeof b, "CPU > %.1f%%", watcher_.cpuThreshold()); a += b; }
    else a += "CPU off";
    a += watcher_.memThresholdMb() > 0 ? "  |  RSS > " + std::to_string(watcher_.memThresholdMb()) + " MB" : "  |  RSS off";
    out.push_back(a);
  }
  out.push_back("");
  out.push_back(kTableHeader);

  const size_t nameWidth = cols > 52 ? cols - 50 : 10;
  const size_t visible = static_cast<size_t>(maxRows < 3 ? 3 : maxRows);
  size_t total = 0;
  std::vector<std::string> rows;
  std::vector<char> rowState;

  std::vector<ProcessInfo> view;           
  std::vector<TreeLine> treeLines;
  if (s_.treeMode) {
    treeLines = buildTreeLines(procs_, &s_.view);
    total = treeLines.size();
  } else {
    view = applyView(procs_, s_.view);
    total = view.size();
  }
  if (pageOffset_ >= total) pageOffset_ = total > visible ? total - visible : 0;
  const size_t end = std::min(total, pageOffset_ + visible);
  for (size_t i = pageOffset_; i < end; ++i) {
    if (s_.treeMode) {
      const TreeLine& tl = treeLines[i];
      std::string name = tl.prefix + sanitize(tl.proc->name) + (tl.note.empty() ? "" : "  [" + tl.note + "]");
      if (name.size() > nameWidth) name.resize(nameWidth);
      rows.push_back(formatRow(*tl.proc, name));
      rowState.push_back(tl.proc->state);
    } else {
      std::string name = sanitize(view[i].name);
      if (name.size() > nameWidth) name.resize(nameWidth);
      rows.push_back(formatRow(view[i], name));
      rowState.push_back(view[i].state);
    }
  }
  for (size_t i = 0; i < rows.size(); ++i) {
    if (color) out.push_back(std::string(colorFor(rowState[i])) + rows[i] + (colorFor(rowState[i])[0] ? "\033[0m" : ""));
    else out.push_back(rows[i]);
  }
  if (total == 0) out.push_back("  (no process matches the current filter)");
  if (total > rows.size()) {
    out.push_back("  showing " + std::to_string(pageOffset_ + 1) + "-" + std::to_string(end) + " of " +
                  std::to_string(total) + "   (n = next page, b = previous page)");
  }

  out.push_back("");
  out.push_back("Recent events (full history in " + (logger_.isOpen() ? logger_.path() : std::string("no log file")) + "):");
  const auto& recent = events_.recent();
  size_t shown = std::min<size_t>(recent.size(), 5);
  if (shown == 0) out.push_back("  (none yet)");
  for (size_t i = recent.size() - shown; i < recent.size(); ++i) {
    std::string line = "  " + sanitize(recent[i]);
    if (line.size() > cols) line.resize(cols);
    out.push_back(line);
  }
  if (!message_.empty()) out.push_back(">> " + sanitize(message_));
  if (!batch) {
    out.push_back("Keys: r refresh | q quit | h help | i interval | s sort | o order | f name | u user | z zombies | x clear");
    out.push_back("      t tree/list | k signal | p priority | a alerts | l log | c compare | n/b page");
  }

  std::string text;
  const char* eol = (term_.isTty() && !batch) ? "\033[K\n" : "\n";
  for (const std::string& line : out) text += line + eol;
  return text;
}

void App::render() {
  const int reserved = 20;  
  std::string screen = buildScreen(term_.rows() - reserved, false);
  if (term_.isTty()) {
    std::fputs("\033[H", stdout);
    std::fputs(screen.c_str(), stdout);
    std::fputs("\033[J", stdout);
  } else {
    std::fputs("\n=========== snapshot ===========\n", stdout);
    std::fputs(screen.c_str(), stdout);
  }
  std::fflush(stdout);
}

bool App::ask(const std::string& prompt, std::string& answer) {
  term_.cooked();
  std::fputs(prompt.c_str(), stdout);
  std::fflush(stdout);
  bool ok = term_.readLine(answer);
  answer = trim(answer);
  term_.cbreak();
  return ok;
}

void App::pause() {
  std::string dummy;
  ask("\nPress Enter to continue...", dummy);
}

bool App::askPid(const std::string& prompt, int& pid) {
  std::string answer;
  if (!ask(prompt + " (Enter = cancel): ", answer) || answer.empty()) {
    message_ = "cancelled";
    return false;
  }
  long v = 0;
  if (!parseLong(answer, v) || v < 1 || v > 4194304) {
    message_ = "invalid PID: '" + answer + "' (must be a whole number between 1 and 4194304)";
    return false;
  }
  pid = static_cast<int>(v);
  return true;
}

void App::doSignal() {
  int pid = 0;
  if (!askPid("PID to send a signal to", pid)) return;
  const ProcessInfo* p = findProcess(pid);
  if (p == nullptr) {
    message_ = "PID " + std::to_string(pid) + " is not in the current process list";
    return;
  }
  const ProcId id = p->id();
  const std::string desc = describeProcess(*p);
  std::printf("Target: PID %d  name=%s  user=%s  state=%c  start=%llu\n", p->pid, sanitize(p->name).c_str(),
              sanitize(p->user).c_str(), p->state, p->startTicks);

  if (isProtectedPid(pid)) {
    message_ = "refused: PID 1 and the monitor itself can never be signalled";
    events_.add("ACTION", "refused signal request for protected " + desc);
    return;
  }

  std::string choice;
  if (!ask("Signal: 1 = SIGTERM (ask to exit)   2 = SIGSTOP (pause)   3 = SIGCONT (resume)   Enter = cancel: ",
           choice) || choice.empty()) {
    message_ = "cancelled";
    return;
  }
  int sig = 0;
  if (choice == "1") sig = SIGTERM;
  else if (choice == "2") sig = SIGSTOP;
  else if (choice == "3") sig = SIGCONT;
  else { message_ = "invalid choice '" + choice + "' (use 1, 2 or 3)"; return; }

  std::string confirm;
  ask(std::string("Really send ") + signalName(sig) + " to PID " + std::to_string(pid) + " (" + sanitize(p->name) +
          ")?  Type y to confirm [y/N]: ",
      confirm);
  if (confirm != "y" && confirm != "Y" && confirm != "yes" && confirm != "YES") {
    message_ = "cancelled - no signal was sent";
    return;
  }

  ActionResult r = sendSignalChecked(id, sig, users_);
  events_.add("ACTION", std::string("user requested ") + signalName(sig) + " for " + desc + " -> " +
                            (r.ok ? "OK: " : "NOT DONE: ") + r.message);
  message_ = (r.ok ? "OK: " : "NOT DONE: ") + r.message;
}

void App::doPriority() {
  int pid = 0;
  if (!askPid("PID whose priority you want to view/change", pid)) return;
  const ProcessInfo* p = findProcess(pid);
  if (p == nullptr) {
    message_ = "PID " + std::to_string(pid) + " is not in the current process list";
    return;
  }
  const ProcId id = p->id();
  const std::string desc = describeProcess(*p);
  int nice = 0;
  std::string err;
  if (getNiceValue(pid, nice, err)) {
    std::printf("PID %d (%s): nice = %d, kernel priority = %ld  (nice -20 = highest priority, 19 = lowest)\n", pid,
                sanitize(p->name).c_str(), nice, p->priority);
  } else {
    std::printf("PID %d: cannot read priority (%s)\n", pid, err.c_str());
  }
  std::string answer;
  if (!ask("New nice value -20..19 (Enter = only view): ", answer) || answer.empty()) {
    message_ = "priority not changed";
    return;
  }
  long v = 0;
  if (!parseLong(answer, v) || v < -20 || v > 19) {
    message_ = "invalid nice value '" + answer + "' (must be a whole number from -20 to 19)";
    return;
  }
  ActionResult r = changePriority(id, static_cast<int>(v), users_);
  events_.add("ACTION", "user requested nice " + std::to_string(v) + " for " + desc + " -> " +
                            (r.ok ? "OK: " : "NOT DONE: ") + r.message);
  message_ = (r.ok ? "OK: " : "NOT DONE: ") + r.message;
}

void App::doCompare() {
  int a = 0, b = 0;
  if (!askPid("First PID to compare", a) || !askPid("Second PID to compare", b)) return;
  const ProcessInfo* pa = findProcess(a);
  const ProcessInfo* pb = findProcess(b);
  if (pa == nullptr || pb == nullptr) {
    message_ = "both PIDs must be in the current process list";
    return;
  }
  auto cpuText = [](const ProcessInfo& p) {
    char buf[24];
    if (p.cpuValid) std::snprintf(buf, sizeof buf, "%.1f %%", p.cpuPercent);
    else std::snprintf(buf, sizeof buf, "-- (not measured yet)");
    return std::string(buf);
  };
  const long tps = clockTicksPerSecond();
  auto row = [](const char* label, const std::string& x, const std::string& y) {
    std::printf("%-16s %-26s %-26s\n", label, x.substr(0, 25).c_str(), y.substr(0, 25).c_str());
  };
  std::printf("\n");
  row("", "Process A", "Process B");
  row("PID", std::to_string(pa->pid), std::to_string(pb->pid));
  row("Name", sanitize(pa->name), sanitize(pb->name));
  row("User", sanitize(pa->user), sanitize(pb->user));
  row("State", std::string(1, pa->state), std::string(1, pb->state));
  row("CPU %", cpuText(*pa), cpuText(*pb));
  row("RSS (kB)", std::to_string(pa->rssKb), std::to_string(pb->rssKb));
  row("Threads", std::to_string(pa->threads), std::to_string(pb->threads));
  row("Nice", std::to_string(pa->nice), std::to_string(pb->nice));
  row("CPU time (s)", std::to_string(static_cast<double>(pa->cpuTicks()) / static_cast<double>(tps)).substr(0, 8),
      std::to_string(static_cast<double>(pb->cpuTicks()) / static_cast<double>(tps)).substr(0, 8));
  row("Parent (PPID)", std::to_string(pa->ppid), std::to_string(pb->ppid));
  pause();
}

void App::doInterval() {
  std::string answer;
  if (!ask("New refresh interval in seconds (0.5 - 3600, Enter = keep): ", answer) || answer.empty()) {
    message_ = "interval unchanged";
    return;
  }
  double v = 0;
  if (!parseDouble(answer, v) || v < 0.5 || v > 3600.0) {
    message_ = "invalid interval '" + answer + "': enter a number from 0.5 to 3600";
    return;
  }
  s_.intervalSec = v;
  message_ = "refresh interval set to " + answer + " s";
}

void App::doSort() {
  std::string answer;
  if (!ask("Sort by: c = CPU, m = memory, p = PID, n = name (Enter = keep): ", answer) || answer.empty()) {
    message_ = "sort unchanged";
    return;
  }
  std::string a = toLower(answer);
  if (a == "c" || a == "cpu") { s_.view.key = SortKey::Cpu; s_.view.descending = true; }
  else if (a == "m" || a == "mem" || a == "memory") { s_.view.key = SortKey::Mem; s_.view.descending = true; }
  else if (a == "p" || a == "pid") { s_.view.key = SortKey::Pid; s_.view.descending = false; }
  else if (a == "n" || a == "name") { s_.view.key = SortKey::Name; s_.view.descending = false; }
  else { message_ = "unknown sort key '" + answer + "' (use c, m, p or n)"; return; }
  pageOffset_ = 0;
  message_ = std::string("sorted by ") + sortKeyName(s_.view.key) + (s_.view.descending ? " (descending)" : " (ascending)") +
             " - press o to reverse";
}

void App::doAlerts() {
  std::string answer;
  double cpu = 0;
  long mem = 0;
  if (!ask("CPU alert threshold in % (0 = off, Enter = keep): ", answer)) return;
  if (!answer.empty()) {
    if (!parseDouble(answer, cpu) || cpu < 0 || cpu > static_cast<double>(cpus_) * 100.0) {
      message_ = "invalid CPU threshold (0 to " + std::to_string(cpus_ * 100) + ")";
      return;
    }
    watcher_.setCpuThreshold(cpu);
  }
  if (!ask("Memory (RSS) alert threshold in MB (0 = off, Enter = keep): ", answer)) return;
  if (!answer.empty()) {
    if (!parseLong(answer, mem) || mem < 0) {
      message_ = "invalid memory threshold (whole number of MB, 0 = off)";
      return;
    }
    watcher_.setMemThresholdMb(mem);
  }
  message_ = "alert thresholds updated";
  events_.add("INFO", "alert thresholds now CPU=" + std::to_string(watcher_.cpuThreshold()) + "% RSS=" +
                          std::to_string(watcher_.memThresholdMb()) + "MB");
}

void App::showLog() {
  std::string text;
  if (!logger_.isOpen() || readWholeFile(logger_.path(), text) != 0) {
    message_ = "log file is not available";
    return;
  }
  std::vector<std::string> lines;
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) lines.push_back(line);
  size_t from = lines.size() > 20 ? lines.size() - 20 : 0;
  std::printf("\n--- last %zu lines of %s ---\n", lines.size() - from, logger_.path().c_str());
  for (size_t i = from; i < lines.size(); ++i) std::printf("%s\n", sanitize(lines[i]).c_str());
  pause();
}

void App::showHelp() {
  std::vector<std::string> pages = helpPages();
  for (size_t i = 0; i < pages.size(); ++i) {
    if (term_.isTty()) std::fputs("\033[2J\033[H", stdout);
    std::printf("%s\n[help page %zu of %zu]", pages[i].c_str(), i + 1, pages.size());
    std::string answer;
    ask(i + 1 < pages.size() ? "  Enter = next page, q = back to monitor: " : "  Enter = back to monitor: ", answer);
    if (answer == "q" || answer == "Q") break;
  }
  if (term_.isTty()) std::fputs("\033[2J\033[H", stdout);
}

void App::handleKey(int key) {
  message_.clear();
  switch (key) {
    case 'q': case 'Q': quit_ = true; break;
    case 'r': case 'R': case '\n': case ' ': break;  // the loop refreshes right after this
    case 'h': case 'H': case '?': showHelp(); break;
    case 'i': case 'I': doInterval(); break;
    case 's': case 'S': doSort(); break;
    case 'o': case 'O':
      s_.view.descending = !s_.view.descending;
      message_ = s_.view.descending ? "order: descending" : "order: ascending";
      break;
    case 'f': case 'F': {
      std::string a;
      if (ask("Name filter (part of the process name, Enter = clear): ", a)) {
        s_.view.nameFilter = a;
        pageOffset_ = 0;
        message_ = a.empty() ? "name filter cleared" : "name filter: " + a;
      }
      break;
    }
    case 'u': case 'U': {
      std::string a;
      if (ask("User filter (user name or numeric UID, Enter = clear): ", a)) {
        s_.view.userFilter = a;
        pageOffset_ = 0;
        message_ = a.empty() ? "user filter cleared" : "user filter: " + a;
      }
      break;
    }
    case 'z': case 'Z':
      s_.view.stateFilter = (s_.view.stateFilter == 'Z') ? 0 : 'Z';
      pageOffset_ = 0;
      message_ = s_.view.stateFilter ? "showing only zombie (Z) processes - press z again to show all" : "state filter cleared";
      break;
    case 'x': case 'X':
      s_.view.nameFilter.clear();
      s_.view.userFilter.clear();
      s_.view.stateFilter = 0;
      pageOffset_ = 0;
      message_ = "all filters cleared";
      break;
    case 't': case 'T':
      s_.treeMode = !s_.treeMode;
      pageOffset_ = 0;
      break;
    case 'k': case 'K': doSignal(); break;
    case 'p': case 'P': doPriority(); break;
    case 'a': case 'A': doAlerts(); break;
    case 'l': case 'L': showLog(); break;
    case 'c': case 'C': doCompare(); break;
    case 'n': case 'N': pageOffset_ += static_cast<size_t>(std::max(3, term_.rows() - 20)); break;
    case 'b': case 'B': {
      size_t step = static_cast<size_t>(std::max(3, term_.rows() - 20));
      pageOffset_ = pageOffset_ > step ? pageOffset_ - step : 0;
      break;
    }
    default: message_ = "unknown key - press h for help"; break;
  }
}

int App::runInteractive() {
  installSignalHandlers();
  std::printf("Taking the first CPU sample (1 second)...\n");
  std::fflush(stdout);
  scan();  // sample 1: becomes the baseline (no START events, no CPU %)
  std::this_thread::sleep_for(std::chrono::seconds(1));
  scan();  // sample 2: CPU % can now be computed

  term_.cbreak();
  if (term_.isTty()) std::fputs("\033[2J", stdout);
  bool needScan = false;
  while (!quit_ && !g_stopRequested) {
    if (needScan) scan();
    needScan = true;
    render();
    int ms = static_cast<int>(s_.intervalSec * 1000.0);
    int w = term_.waitInput(ms);  // sleeps in poll(): no busy loop
    if (w > 0) {
      int key = term_.readCommand();
      if (key < 0) break;  // end of input or Ctrl-C
      handleKey(key);
    }
  }
  term_.restore();
  if (term_.isTty()) std::fputs("\033[2J\033[H", stdout);
  std::printf("Monitor stopped. Log file: %s\n", logger_.isOpen() ? logger_.path().c_str() : "(none)");
  logger_.log("INFO", "monitor stopped");
  return 0;
}

int App::runOnce(double waitSeconds, int topRows) {
  scan();
  std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<int>(waitSeconds * 1000.0)));
  scan();
  std::string screen = buildScreen(topRows > 0 ? topRows : 1000000, true);
  std::fputs(screen.c_str(), stdout);
  std::fflush(stdout);
  logger_.log("INFO", "monitor stopped (batch mode)");
  return 0;
}

std::vector<std::string> App::helpPages() {
  std::vector<std::string> p;
  p.push_back(
      "KEYS\n"
      "  r or Enter  refresh now          q  quit            h  this help\n"
      "  i  set refresh interval (0.5 - 3600 seconds)\n"
      "  s  choose sort key: c = CPU, m = memory, p = PID, n = name     o  reverse the order\n"
      "  f  filter by process name        u  filter by user name or UID\n"
      "  z  show only zombies (toggle)    x  clear all filters\n"
      "  t  switch between LIST and TREE view (tree is built from PPID)\n"
      "  k  send a signal: SIGTERM, SIGSTOP or SIGCONT (always asks for confirmation)\n"
      "  p  view or change priority (nice value)\n"
      "  a  set CPU % and memory (RSS) alert thresholds\n"
      "  l  show the end of the log file         c  compare two processes\n"
      "  n / b  next / previous page when the list is longer than the screen\n"
      "\n"
      "The screen refreshes by itself. The monitor sleeps between refreshes (poll()),\n"
      "so it does not burn CPU. CPU % shows '--' until two samples exist.");
  p.push_back(
      "WHAT IS /proc ?\n"
      "  /proc is a virtual folder made by the kernel while you read it - nothing is stored on disk.\n"
      "  /proc/<pid>/stat and /proc/<pid>/status describe one process, /proc/meminfo describes\n"
      "  memory, /proc/stat has the total CPU time counters. This monitor only READS these files.\n"
      "\n"
      "PID AND PPID\n"
      "  PID  = Process ID: the number the kernel gives each process.\n"
      "  PPID = Parent PID: the PID of the process that created it (with fork()).\n"
      "\n"
      "PROCESS STATES (letter in the S column)\n"
      "  R  Running or ready to run on a CPU      S  Sleeping, waiting for an event (interruptible)\n"
      "  D  Disk sleep: uninterruptible wait, usually I/O; cannot be killed until it finishes\n"
      "  T  Stopped (SIGSTOP, or traced by a debugger)\n"
      "  Z  Zombie: the process has exited but its parent has not called wait() yet\n"
      "  I  Idle kernel thread (shown separately in the summary)");
  p.push_back(
      "CPU % (needs two samples)\n"
      "  process_ticks = utime + stime       (/proc/<pid>/stat fields 14 and 15)\n"
      "  CPU% = (change in process_ticks / change in total CPU ticks) * online_CPUs * 100\n"
      "  Total ticks come from the first line of /proc/stat and add up ALL cores. Per-core convention:\n"
      "  one process fully using one core shows about 100 %, two cores about 200 %.\n"
      "  Samples closer than 0.2 s are ignored; a reused PID (different start time) starts again.\n"
      "\n"
      "MEMORY SUMMARY (/proc/meminfo)\n"
      "  Total = MemTotal.  Free = MemFree (memory nobody uses at all).\n"
      "  Available = MemAvailable (what programs could get, including reclaimable cache).\n"
      "  Used = MemTotal - MemAvailable. Free and Available are NOT the same thing.\n"
      "\n"
      "SIGNALS (sent with the kill() system call - it only delivers a signal, it does not always kill)\n"
      "  SIGTERM  polite request to exit; the program may handle or ignore it.\n"
      "  SIGSTOP  pauses the process; it cannot be caught or ignored. SIGCONT resumes it.\n"
      "  After sending, the monitor re-reads /proc and reports what really happened.\n"
      "  PRIORITY: nice -20 = highest priority ... 19 = lowest. Normal users may only increase nice\n"
      "  (lower priority) of their own processes; otherwise setpriority() fails with 'permission denied'.");
  p.push_back(
      "ZOMBIE vs ORPHAN\n"
      "  Zombie: the CHILD has exited, but the PARENT is alive and has not called wait()/waitpid().\n"
      "          The kernel keeps a tiny entry (state Z) so the parent can read the exit status.\n"
      "          You cannot kill a zombie - it is already dead; only the parent's wait() removes it.\n"
      "  Orphan: the PARENT exited first while the child still runs. The kernel re-parents the\n"
      "          child to init (PID 1) or a 'subreaper', which will wait() for it later.\n"
      "\n"
      "LIFECYCLE DEMO (run in a second terminal while this monitor is running)\n"
      "  ./bin/zombie_demo\n"
      "  1. The parent calls fork() to create a child.      2. The child exits immediately.\n"
      "  3. The parent does NOT call waitpid() yet -> the child appears here with state Z.\n"
      "     (press z to show only zombies, or t for the tree, to see it under its parent)\n"
      "  4. Press Enter in the demo: the parent calls waitpid(); the Z entry disappears.\n"
      "  The log file records the START, the state change to Z and the EXIT of the child.");
  return p;
}
