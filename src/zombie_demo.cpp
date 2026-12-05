#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include "raii.hpp"

namespace {


char readState(pid_t pid) {
  std::string text;
  if (readWholeFile("/proc/" + std::to_string(pid) + "/stat", text) != 0) return 0;
  size_t close = text.rfind(')');  // the name is in (...) and may contain spaces
  if (close == std::string::npos) return '?';
  size_t i = text.find_first_not_of(' ', close + 1);
  return i == std::string::npos ? '?' : text[i];
}

void sleepMs(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

bool readLineFromUser(std::string& line) { return static_cast<bool>(std::getline(std::cin, line)); }

int zombieRound(int children) {
  std::printf("\n=== ZOMBIE DEMO: parent PID %d ===\n", static_cast<int>(getpid()));
  std::fflush(stdout);

  std::vector<pid_t> kids;
  for (int i = 0; i < children; ++i) {
    std::fflush(stdout); 
    pid_t pid = fork();   
    if (pid < 0) {
      std::perror("fork");
      break;
    }
    if (pid == 0) {
      std::printf("[child %d] PID %d, parent (PPID) %d: exiting now with status %d\n", i + 1,
                  static_cast<int>(getpid()), static_cast<int>(getppid()), 10 + i);
      std::fflush(stdout);
      _exit(10 + i);  
    }
    kids.push_back(pid);  
  }
  if (kids.empty()) return 1;

  bool allZombie = true;
  for (pid_t k : kids) {
    char st = 0;
    for (int tries = 0; tries < 200 && st != 'Z'; ++tries) {
      st = readState(k);
      if (st != 'Z') sleepMs(10);
    }
    std::printf("[parent] /proc/%d/stat says the child's state is: %c  %s\n", static_cast<int>(k), st ? st : '-',
                st == 'Z' ? "(Z = ZOMBIE: exited, not yet reaped)" : "(unexpected - not a zombie)");
    if (st != 'Z') allZombie = false;
  }

  std::printf("\nThe parent (PID %d) is alive and has NOT called waitpid().\n", static_cast<int>(getpid()));
  std::printf("Zombie child PID(s):");
  for (pid_t k : kids) std::printf(" %d", static_cast<int>(k));
  std::printf("\n-> Look at the monitor now: the state column must show Z.\n");
  std::printf("   (command line check: ps -o pid,ppid,stat,comm -p <PID>)\n");
  std::printf("\nPress Enter to call waitpid() and remove the zombie(s)... ");
  std::fflush(stdout);
  std::string line;
  bool gotInput = readLineFromUser(line);
  if (!gotInput) std::printf("\n(no more input: reaping now)\n");

  int failures = allZombie ? 0 : 1;
  for (pid_t k : kids) {
    int status = 0;
    pid_t r;
    do {
      r = waitpid(k, &status, 0);  // reaps the zombie: the kernel frees its entry
    } while (r < 0 && errno == EINTR);
    if (r < 0) {
      std::perror("waitpid");
      ++failures;
      continue;
    }
    if (WIFEXITED(status)) {
      std::printf("[parent] waitpid(%d) returned: child exited normally with status %d\n", static_cast<int>(k),
                  WEXITSTATUS(status));
    } else {
      std::printf("[parent] waitpid(%d) returned: child ended abnormally\n", static_cast<int>(k));
    }
    char st = readState(k);
    if (st == 0) {
      std::printf("[parent] /proc/%d no longer exists -> the zombie entry is gone.\n", static_cast<int>(k));
    } else {
      std::printf("[parent] /proc/%d still exists with state %c (unexpected)\n", static_cast<int>(k), st);
      ++failures;
    }
  }
  return failures == 0 ? 0 : 1;
}

int orphanDemo() {
  std::printf("\n=== ORPHAN DEMO: parent PID %d ===\n", static_cast<int>(getpid()));
  std::fflush(stdout);
  pid_t pid = fork();
  if (pid < 0) {
    std::perror("fork");
    return 1;
  }
  if (pid == 0) {
    pid_t original = getppid();
    std::printf("[child] PID %d started, parent is %d. I will keep running for 20 seconds.\n",
                static_cast<int>(getpid()), static_cast<int>(original));
    std::fflush(stdout);
    bool reported = false;
    for (int i = 0; i < 40; ++i) {
      sleepMs(500);
      if (!reported && getppid() != original) {
        std::printf("[child] my parent died! My PPID is now %d (adopted by init / a subreaper) -> I am an ORPHAN, not a zombie.\n",
                    static_cast<int>(getppid()));
        std::fflush(stdout);
        reported = true;
      }
    }
    _exit(0);
  }
  std::printf("[parent] created child PID %d (state S, sleeping). Check it in the monitor (PPID = %d).\n",
              static_cast<int>(pid), static_cast<int>(getpid()));
  std::printf("Press Enter: the PARENT will exit first, so the child becomes an orphan... ");
  std::fflush(stdout);
  std::string line;
  readLineFromUser(line);
  std::printf("[parent] exiting now. Watch the child's PPID change in the monitor.\n");
  return 0;  // no wait(): the parent simply ends
}

void usage(const char* prog) {
  std::printf(
      "Usage: %s [-n COUNT] [--orphan]\n"
      "  (default)    zombie demo: child exits, parent waits for you, then calls waitpid()\n"
      "  -n COUNT     create COUNT zombie children at once (1..20, default 1)\n"
      "  --orphan     orphan demo: the parent exits first, the child is adopted\n",
      prog);
}

}  

int main(int argc, char** argv) {
  int count = 1;
  bool orphan = false;
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    if (a == "-h" || a == "--help") { usage(argv[0]); return 0; }
    else if (a == "--orphan") orphan = true;
    else if (a == "-n" && i + 1 < argc) {
      char* end = nullptr;
      long v = std::strtol(argv[++i], &end, 10);
      if (*end != '\0' || v < 1 || v > 20) { std::fprintf(stderr, "-n needs a number from 1 to 20\n"); return 2; }
      count = static_cast<int>(v);
    } else { usage(argv[0]); return 2; }
  }

  signal(SIGCHLD, SIG_DFL);

  if (orphan) return orphanDemo();

  int rc = 0;
  for (;;) {
    rc |= zombieRound(count);
    std::printf("\nPress Enter to run the demo again, or type q + Enter to quit: ");
    std::fflush(stdout);
    std::string line;
    if (!readLineFromUser(line) || line == "q" || line == "Q") break;
  }
  std::printf("Done.\n");
  return rc;
}
