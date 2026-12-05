// control.hpp - sending signals and changing priority, with safety checks.
//
// Both operations first RE-READ /proc/<pid> and compare the start time with the
// one the user saw on screen. If the PID now belongs to a different process
// (PID reuse) the action is refused.
#pragma once

#include <string>

#include "proc_reader.hpp"

struct ActionResult {
  bool ok = false;          // true only if the intended effect was really observed
  std::string message;      // human-readable explanation (shown on screen and logged)
};

// sig must be SIGTERM, SIGSTOP or SIGCONT.
ActionResult sendSignalChecked(const ProcId& target, int sig, UserCache& users);

// Valid nice range is -20 (highest priority) .. 19 (lowest).
ActionResult changePriority(const ProcId& target, int newNice, UserCache& users);

// getpriority() wrapper. Returns false and sets `error` on failure.
bool getNiceValue(int pid, int& nice, std::string& error);

const char* signalName(int sig);

// Safety rule used by both functions (public for tests): PID 1 and ourselves are never touched.
bool isProtectedPid(int pid);
