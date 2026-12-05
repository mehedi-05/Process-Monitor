// ui.hpp - the terminal application: screen drawing, key commands, prompts, help.
#pragma once

#include <string>
#include <vector>

#include "cpu_tracker.hpp"
#include "events.hpp"
#include "logger.hpp"
#include "process_view.hpp"
#include "proc_reader.hpp"
#include "terminal.hpp"

struct Settings {
  double intervalSec = 2.0;
  ViewOptions view;
  bool treeMode = false;
  double cpuAlert = 0.0;     // % ; 0 = off
  long memAlertMb = 0;       // MB ; 0 = off
  std::string logPath = "logs/procmon.log";
  bool color = true;
};

class App {
 public:
  explicit App(const Settings& settings);

  int runInteractive();                         // live monitor
  int runOnce(double waitSeconds, int topRows);  // print one snapshot and exit (scripts/tests)

  static std::vector<std::string> helpPages();

 private:
  void scan();
  std::string buildScreen(int maxRows, bool batch);
  void render();
  void handleKey(int key);

  bool ask(const std::string& prompt, std::string& answer);
  void pause();
  bool askPid(const std::string& prompt, int& pid);
  const ProcessInfo* findProcess(int pid) const;

  void doSignal();
  void doPriority();
  void doCompare();
  void doInterval();
  void doSort();
  void doAlerts();
  void showHelp();
  void showLog();

  Settings s_;
  Logger logger_;
  EventLog events_;
  Watcher watcher_;
  UserCache users_;
  long cpus_;
  CpuTracker cpu_;
  Terminal term_;

  std::vector<ProcessInfo> procs_;
  MemInfo mem_;
  bool haveMem_ = false;
  ScanStats scanStats_;
  std::string message_;
  size_t pageOffset_ = 0;
  bool quit_ = false;
  bool color_ = false;
};
