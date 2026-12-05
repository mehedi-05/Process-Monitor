// logger.hpp - timestamped log file (process starts, exits, user actions, alerts).
#pragma once

#include <fstream>
#include <string>

class Logger {
 public:
  // Opens (appends to) the log file; creates the folder if needed.
  // Returns false and fills `error` if logging is not possible (monitor still works).
  bool open(const std::string& path, std::string& error);
  void log(const std::string& tag, const std::string& message);
  bool isOpen() const { return file_.is_open(); }
  const std::string& path() const { return path_; }

  // "2026-11-29 14:03:11" (dateToo = true) or "14:03:11"
  static std::string timestamp(bool dateToo);

 private:
  std::ofstream file_;
  std::string path_;
};
