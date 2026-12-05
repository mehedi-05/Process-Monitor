#include "control.hpp"

#include <signal.h>
#include <sys/resource.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstring>
#include <thread>

const char* signalName(int sig) {
  switch (sig) {
    case SIGTERM: return "SIGTERM";
    case SIGSTOP: return "SIGSTOP";
    case SIGCONT: return "SIGCONT";
    default: return "SIG?";
  }
}

bool isProtectedPid(int pid) { return pid <= 1 || pid == static_cast<int>(::getpid()); }

namespace {


bool verifyIdentity(const ProcId& target, UserCache& users, ProcessInfo& current, std::string& error) {
  switch (readProcess(target.pid, users, current)) {
    case ReadResult::Ok: break;
    case ReadResult::Vanished: error = "process " + std::to_string(target.pid) + " no longer exists"; return false;
    case ReadResult::Denied: error = "permission denied while reading /proc/" + std::to_string(target.pid); return false;
    case ReadResult::Malformed: error = "could not read /proc/" + std::to_string(target.pid) + " reliably"; return false;
  }
  if (current.startTicks != target.startTicks) {
    error = "PID " + std::to_string(target.pid) +
            " now belongs to a DIFFERENT process (PID was reused) - refusing to act";
    return false;
  }
  return true;
}

void sleepMs(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

}

ActionResult sendSignalChecked(const ProcId& target, int sig, UserCache& users) {
  ActionResult r;
  const std::string who = "PID " + std::to_string(target.pid);

  if (sig != SIGTERM && sig != SIGSTOP && sig != SIGCONT) {
    r.message = "only SIGTERM, SIGSTOP and SIGCONT are supported";
    return r;
  }
  if (target.pid == 1) { r.message = "refused: PID 1 (init/systemd) is never signalled"; return r; }
  if (isProtectedPid(target.pid)) { r.message = "refused: the monitor will not signal itself"; return r; }

  ProcessInfo cur;
  std::string err;
  if (!verifyIdentity(target, users, cur, err)) { r.message = err; return r; }

  if (cur.state == 'Z') {
    r.message = who + " is a ZOMBIE: it is already dead, so signals have no effect. "
                      "Only its parent (PPID " + std::to_string(cur.ppid) + ") can remove it by calling wait().";
    return r;
  }

  errno = 0;
  if (::kill(static_cast<pid_t>(target.pid), sig) != 0) {  // the actual system call
    int e = errno;
    if (e == EPERM) r.message = std::string("permission denied: you cannot send ") + signalName(sig) + " to " + who +
                                " (it belongs to another user; root would be required)";
    else if (e == ESRCH) r.message = who + " no longer exists (kill: No such process)";
    else r.message = std::string("kill() failed: ") + std::strerror(e);
    return r;
  }


  const int waitMs = (sig == SIGTERM) ? 3000 : 1000;
  ProcessInfo after;
  for (int waited = 0; waited <= waitMs; waited += 50) {
    ReadResult rr = readProcess(target.pid, users, after);
    bool gone = (rr == ReadResult::Vanished) || (rr == ReadResult::Ok && after.startTicks != target.startTicks);
    if (sig == SIGTERM) {
      if (gone) { r.ok = true; r.message = std::string("SIGTERM sent to ") + who + " and the process has exited"; return r; }
      if (rr == ReadResult::Ok && after.state == 'Z') {
        r.ok = true;
        r.message = std::string("SIGTERM sent to ") + who + ": it terminated but is now a ZOMBIE until its parent (PID " +
                    std::to_string(after.ppid) + ") calls wait()";
        return r;
      }
    } else if (sig == SIGSTOP) {
      if (gone) { r.message = who + " exited before it could be stopped"; return r; }
      if (rr == ReadResult::Ok && (after.state == 'T' || after.state == 't')) {
        r.ok = true; r.message = std::string("SIGSTOP sent to ") + who + ": state is now T (stopped)"; return r;
      }
    } else { 
      if (gone) { r.message = who + " exited before SIGCONT"; return r; }
      if (rr == ReadResult::Ok && after.state != 'T' && after.state != 't') {
        r.ok = true;
        r.message = std::string("SIGCONT sent to ") + who + ": state is now " + std::string(1, after.state) + " (running again)";
        return r;
      }
    }
    sleepMs(50);
  }

  ReadResult rr = readProcess(target.pid, users, after);
  std::string st = (rr == ReadResult::Ok) ? std::string(1, after.state) : "unknown";
  r.message = std::string(signalName(sig)) + " was delivered to " + who + " but the expected effect was NOT observed (state " +
              st + ")" + (sig == SIGTERM ? ": the process may be catching or ignoring SIGTERM" : "");
  return r;
}

bool getNiceValue(int pid, int& nice, std::string& error) {
  errno = 0;  
  int v = ::getpriority(PRIO_PROCESS, static_cast<id_t>(pid));
  if (v == -1 && errno != 0) {
    error = std::strerror(errno);
    return false;
  }
  nice = v;
  return true;
}

ActionResult changePriority(const ProcId& target, int newNice, UserCache& users) {
  ActionResult r;
  const std::string who = "PID " + std::to_string(target.pid);

  if (newNice < -20 || newNice > 19) { r.message = "nice value must be between -20 and 19"; return r; }
  if (isProtectedPid(target.pid)) { r.message = "refused: PID 1 and the monitor itself are never modified"; return r; }

  ProcessInfo cur;
  std::string err;
  if (!verifyIdentity(target, users, cur, err)) { r.message = err; return r; }

  errno = 0;
  if (::setpriority(PRIO_PROCESS, static_cast<id_t>(target.pid), newNice) != 0) {
    int e = errno;
    if (e == EACCES || e == EPERM) {
      r.message = "permission denied: normal users can only RAISE the nice value (lower priority) of their own "
                  "processes; lowering it or changing other users' processes needs root";
    } else if (e == ESRCH) {
      r.message = who + " no longer exists";
    } else {
      r.message = std::string("setpriority() failed: ") + std::strerror(e);
    }
    return r;
  }

  int actual = 0;
  std::string gerr;
  if (!getNiceValue(target.pid, actual, gerr)) { r.message = "setpriority succeeded but re-reading failed: " + gerr; return r; }
  if (actual != newNice) {
    r.message = "requested nice " + std::to_string(newNice) + " but the kernel reports " + std::to_string(actual);
    return r;
  }
  r.ok = true;
  r.message = "nice value of " + who + " changed from " + std::to_string(cur.nice) + " to " + std::to_string(actual) + " (verified)";
  return r;
}
