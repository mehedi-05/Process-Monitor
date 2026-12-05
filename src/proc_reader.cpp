#include "proc_reader.hpp"

#include <dirent.h>
#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <sstream>

#include "raii.hpp"

namespace {

std::vector<std::string> splitWords(const std::string& s) {
  std::istringstream in(s);
  std::vector<std::string> words;
  std::string w;
  while (in >> w) words.push_back(w);
  return words;
}

bool parseULL(const std::string& s, unsigned long long& v) {
  if (s.empty() || s[0] == '-') return false;
  char* end = nullptr;
  errno = 0;
  v = std::strtoull(s.c_str(), &end, 10);
  return errno == 0 && end != s.c_str() && *end == '\0';
}

bool parseLL(const std::string& s, long long& v) {
  if (s.empty()) return false;
  char* end = nullptr;
  errno = 0;
  v = std::strtoll(s.c_str(), &end, 10);
  return errno == 0 && end != s.c_str() && *end == '\0';
}

ReadResult classifyErrno(int err) {
  if (err == ENOENT || err == ESRCH) return ReadResult::Vanished;
  if (err == EACCES || err == EPERM) return ReadResult::Denied;
  return ReadResult::Malformed;
}

bool numberAfterKey(const std::string& line, const char* key, long long& value) {
  std::string k(key);
  if (line.compare(0, k.size(), k) != 0) return false;
  std::istringstream in(line.substr(k.size()));
  return static_cast<bool>(in >> value);
}

}  
bool parseStatText(const std::string& text, ProcessInfo& out, long& rssPages) {
  const size_t open = text.find('(');
  const size_t close = text.rfind(')');
  if (open == std::string::npos || close == std::string::npos || close < open) return false;

  long long pid = 0;
  {
    std::vector<std::string> head = splitWords(text.substr(0, open));
    if (head.size() != 1 || !parseLL(head[0], pid) || pid <= 0) return false;
  }

  std::vector<std::string> w = splitWords(text.substr(close + 1));
  if (w.size() < 22) return false;  
  auto field = [&w](int n) -> const std::string& { return w[static_cast<size_t>(n - 3)]; };

  if (field(3).size() != 1) return false;

  long long ppid = 0, priority = 0, nice = 0, threads = 0, rss = 0;
  unsigned long long utime = 0, stime = 0, start = 0;
  if (!parseLL(field(4), ppid) || !parseULL(field(14), utime) || !parseULL(field(15), stime) ||
      !parseLL(field(18), priority) || !parseLL(field(19), nice) || !parseLL(field(20), threads) ||
      !parseULL(field(22), start) || !parseLL(field(24), rss)) {
    return false;
  }

  out.pid = static_cast<int>(pid);
  out.name = text.substr(open + 1, close - open - 1);
  out.state = field(3)[0];
  out.ppid = static_cast<int>(ppid);
  out.utime = utime;
  out.stime = stime;
  out.priority = static_cast<long>(priority);
  out.nice = static_cast<long>(nice);
  out.threads = static_cast<long>(threads);
  out.startTicks = start;
  rssPages = static_cast<long>(rss);
  return true;
}

bool parseStatusText(const std::string& text, StatusInfo& out) {
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    long long v = 0;
    if (numberAfterKey(line, "Uid:", v) && v >= 0) {  // first number = real UID
      out.hasUid = true;
      out.uid = static_cast<unsigned>(v);
    } else if (numberAfterKey(line, "VmRSS:", v) && v >= 0) {
      out.hasVmRss = true;
      out.vmRssKb = static_cast<long>(v);
    }
  }
  return out.hasUid || out.hasVmRss;
}

bool parseMemInfoText(const std::string& text, MemInfo& out) {
  std::istringstream in(text);
  std::string line;
  bool haveTotal = false, haveFree = false;
  while (std::getline(in, line)) {
    long long v = 0;
    if (numberAfterKey(line, "MemTotal:", v)) { out.totalKb = v; haveTotal = true; }
    else if (numberAfterKey(line, "MemFree:", v)) { out.freeKb = v; haveFree = true; }
    else if (numberAfterKey(line, "MemAvailable:", v)) { out.availableKb = v; out.hasAvailable = true; }
    else if (numberAfterKey(line, "Buffers:", v)) out.buffersKb = v;
    else if (numberAfterKey(line, "Cached:", v)) out.cachedKb = v;
  }
  return haveTotal && haveFree && out.totalKb > 0;
}

bool parseCpuStatText(const std::string& text, unsigned long long& totalTicks) {
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    if (line.compare(0, 4, "cpu ") != 0) continue;  // skip "cpu0", "cpu1" lines
    std::istringstream ls(line.substr(4));
    unsigned long long sum = 0, v = 0;
    int count = 0;
    while (count < 8 && ls >> v) {
      sum += v;
      ++count;
    }
    if (count < 4) return false;
    totalTicks = sum;
    return true;
  }
  return false;
}

std::string UserCache::nameFor(unsigned uid) {
  if (uid == static_cast<unsigned>(-1)) return "?";
  auto it = cache_.find(uid);
  if (it != cache_.end()) return it->second;

  std::string name = std::to_string(uid); 
  long size = ::sysconf(_SC_GETPW_R_SIZE_MAX);
  if (size < 1024) size = 16384;
  std::vector<char> buf(static_cast<size_t>(size));
  struct passwd pw;
  struct passwd* result = nullptr;
  if (::getpwuid_r(uid, &pw, buf.data(), buf.size(), &result) == 0 && result != nullptr) {
    name = pw.pw_name;
  }
  cache_[uid] = name;
  return name;
}

ReadResult readProcess(int pid, UserCache& users, ProcessInfo& out) {
  const std::string base = "/proc/" + std::to_string(pid);

  std::string statText;
  int err = readWholeFile(base + "/stat", statText);
  if (err != 0) return classifyErrno(err);

  ProcessInfo p;
  long rssPages = 0;
  if (!parseStatText(statText, p, rssPages) || p.pid != pid) return ReadResult::Malformed;

  std::string statusText;
  StatusInfo st;
  bool haveStatus = (readWholeFile(base + "/status", statusText) == 0) && parseStatusText(statusText, st);

  if (haveStatus && st.hasVmRss) {
    p.rssKb = st.vmRssKb;
  } else {
    long pageKb = ::sysconf(_SC_PAGESIZE) / 1024;
    p.rssKb = rssPages > 0 ? rssPages * pageKb : 0;
  }

  if (haveStatus && st.hasUid) {
    p.uid = st.uid;
  } else {
    struct stat sb;
    if (::stat(base.c_str(), &sb) == 0) p.uid = sb.st_uid;
  }
  p.user = users.nameFor(p.uid);

  out = p;
  return ReadResult::Ok;
}

std::vector<ProcessInfo> scanProcesses(UserCache& users, ScanStats& stats) {
  stats = ScanStats();
  std::vector<ProcessInfo> result;

  DirHandle dir(::opendir("/proc"));  // closedir() happens automatically
  if (!dir) return result;

  while (struct dirent* entry = ::readdir(dir.get())) {
    const char* name = entry->d_name;
    if (name[0] < '0' || name[0] > '9') continue;  // only numeric folders are processes
    char* end = nullptr;
    long pid = std::strtol(name, &end, 10);
    if (*end != '\0' || pid <= 0) continue;

    ++stats.seen;
    ProcessInfo p;
    switch (readProcess(static_cast<int>(pid), users, p)) {
      case ReadResult::Ok: ++stats.ok; result.push_back(std::move(p)); break;
      case ReadResult::Vanished: ++stats.vanished; break;   // exited meanwhile: just skip it
      case ReadResult::Denied: ++stats.denied; break;
      case ReadResult::Malformed: ++stats.malformed; break;
    }
  }
  std::sort(result.begin(), result.end(),
            [](const ProcessInfo& a, const ProcessInfo& b) { return a.pid < b.pid; });
  return result;
}

bool readMemInfo(MemInfo& out) {
  std::string text;
  if (readWholeFile("/proc/meminfo", text) != 0) return false;
  MemInfo m;
  if (!parseMemInfoText(text, m)) return false;
  out = m;
  return true;
}

bool readTotalCpuTicks(unsigned long long& total) {
  std::string text;
  if (readWholeFile("/proc/stat", text) != 0) return false;
  return parseCpuStatText(text, total);
}

long onlineCpuCount() {
  long n = ::sysconf(_SC_NPROCESSORS_ONLN);
  return n < 1 ? 1 : n;
}

long clockTicksPerSecond() {
  long t = ::sysconf(_SC_CLK_TCK);
  return t < 1 ? 100 : t;
}
