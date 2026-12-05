#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "ui.hpp"

namespace {

void printUsage(const char* prog) {
  std::printf(
      "Usage: %s [options]\n"
      "Process and System Monitor (mini htop) - reads /proc, terminal only.\n\n"
      "  -i, --interval SEC   refresh interval in seconds, 0.5 .. 3600 (default 2)\n"
      "  -s, --sort KEY       cpu | mem | pid | name (default cpu)\n"
      "      --asc | --desc   sort order (default: desc for cpu/mem, asc for pid/name)\n"
      "  -f, --filter TEXT    only processes whose name contains TEXT\n"
      "  -u, --user USER      only processes of this user name or numeric UID\n"
      "  -z, --zombies        only zombie (Z) processes\n"
      "  -t, --tree           start in tree view\n"
      "      --cpu-alert PCT  alert when a process uses more than PCT %% CPU (0 = off)\n"
      "      --mem-alert MB   alert when a process uses more than MB megabytes RSS (0 = off)\n"
      "      --log FILE       log file (default logs/procmon.log)\n"
      "      --no-color       no colours\n"
      "      --once           print one snapshot (after --wait seconds) and exit\n"
      "      --wait SEC       time between the two samples in --once mode (default 2)\n"
      "      --top N          in --once mode print at most N rows\n"
      "  -h, --help           this text\n\n"
      "Inside the monitor press h for help.\n",
      prog);
}

bool toDouble(const char* s, double& v) {
  char* end = nullptr;
  errno = 0;
  v = std::strtod(s, &end);
  return errno == 0 && end != s && *end == '\0' && v == v;
}

bool toLong(const char* s, long& v) {
  char* end = nullptr;
  errno = 0;
  v = std::strtol(s, &end, 10);
  return errno == 0 && end != s && *end == '\0';
}

int fail(const std::string& msg) {
  std::fprintf(stderr, "procmon: %s (try --help)\n", msg.c_str());
  return 2;
}

} 

int main(int argc, char** argv) {
  Settings s;
  bool once = false, orderGiven = false;
  double waitSec = 2.0;
  long top = 0;

  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    auto next = [&](const char*& out) -> bool {
      if (i + 1 >= argc) return false;
      out = argv[++i];
      return true;
    };
    const char* v = nullptr;
    if (a == "-h" || a == "--help") { printUsage(argv[0]); return 0; }
    else if (a == "-i" || a == "--interval") {
      if (!next(v) || !toDouble(v, s.intervalSec) || s.intervalSec < 0.5 || s.intervalSec > 3600.0)
        return fail("--interval needs a number between 0.5 and 3600");
    } else if (a == "-s" || a == "--sort") {
      if (!next(v)) return fail("--sort needs a value");
      std::string k = v;
      if (k == "cpu") s.view.key = SortKey::Cpu;
      else if (k == "mem") s.view.key = SortKey::Mem;
      else if (k == "pid") s.view.key = SortKey::Pid;
      else if (k == "name") s.view.key = SortKey::Name;
      else return fail("--sort must be cpu, mem, pid or name");
    } else if (a == "--asc") { s.view.descending = false; orderGiven = true; }
    else if (a == "--desc") { s.view.descending = true; orderGiven = true; }
    else if (a == "-f" || a == "--filter") {
      if (!next(v)) return fail("--filter needs a value");
      s.view.nameFilter = v;
    } else if (a == "-u" || a == "--user") {
      if (!next(v)) return fail("--user needs a value");
      s.view.userFilter = v;
    } else if (a == "-z" || a == "--zombies") s.view.stateFilter = 'Z';
    else if (a == "-t" || a == "--tree") s.treeMode = true;
    else if (a == "--cpu-alert") {
      if (!next(v) || !toDouble(v, s.cpuAlert) || s.cpuAlert < 0) return fail("--cpu-alert needs a number >= 0");
    } else if (a == "--mem-alert") {
      if (!next(v) || !toLong(v, s.memAlertMb) || s.memAlertMb < 0) return fail("--mem-alert needs a whole number >= 0");
    } else if (a == "--log") {
      if (!next(v)) return fail("--log needs a file name");
      s.logPath = v;
    } else if (a == "--no-color") s.color = false;
    else if (a == "--once") once = true;
    else if (a == "--wait") {
      if (!next(v) || !toDouble(v, waitSec) || waitSec < 0.3 || waitSec > 60) return fail("--wait needs a number between 0.3 and 60");
    } else if (a == "--top") {
      if (!next(v) || !toLong(v, top) || top < 1) return fail("--top needs a whole number >= 1");
    } else return fail("unknown option '" + a + "'");
  }

  if (!orderGiven) s.view.descending = (s.view.key == SortKey::Cpu || s.view.key == SortKey::Mem);

  App app(s);
  return once ? app.runOnce(waitSec, static_cast<int>(top)) : app.runInteractive();
}
