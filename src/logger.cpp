#include "logger.hpp"

#include <ctime>
#include <filesystem>
#include <system_error>

std::string Logger::timestamp(bool dateToo) {
  std::time_t now = std::time(nullptr);
  std::tm local{};
  localtime_r(&now, &local);  // thread-safe version of localtime
  char buf[32];
  std::strftime(buf, sizeof buf, dateToo ? "%Y-%m-%d %H:%M:%S" : "%H:%M:%S", &local);
  return buf;
}

bool Logger::open(const std::string& path, std::string& error) {
  path_ = path;
  std::error_code ec;
  std::filesystem::path p(path);
  if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
  if (ec) {
    error = "cannot create log folder: " + ec.message();
    return false;
  }
  file_.open(path, std::ios::app);
  if (!file_.is_open()) {
    error = "cannot open log file " + path;
    return false;
  }
  return true;
}

void Logger::log(const std::string& tag, const std::string& message) {
  if (!file_.is_open()) return;
  file_ << timestamp(true) << " [" << tag << "] " << message << '\n';
  file_.flush();  // flush every line so a crash or Ctrl-C never loses events
}
