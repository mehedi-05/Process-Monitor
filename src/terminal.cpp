#include "terminal.hpp"

#include <poll.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <cerrno>

volatile sig_atomic_t g_stopRequested = 0;

namespace {
void onStopSignal(int) { g_stopRequested = 1; }  // only sets a flag: safe inside a signal handler
}

void installSignalHandlers() {
  struct sigaction sa{};
  sa.sa_handler = onStopSignal;
  sigemptyset(&sa.sa_mask);
  sa.sa_flags = 0;  // no SA_RESTART: poll()/read() return EINTR so the loop can notice the flag
  sigaction(SIGINT, &sa, nullptr);
  sigaction(SIGTERM, &sa, nullptr);
  sigaction(SIGHUP, &sa, nullptr);
}

Terminal::Terminal() : tty_(::isatty(STDIN_FILENO) && ::isatty(STDOUT_FILENO)) {
  if (tty_ && tcgetattr(STDIN_FILENO, &original_) == 0) saved_ = true;
}

Terminal::~Terminal() { restore(); }

void Terminal::cbreak() {
  if (!tty_ || !saved_) return;
  termios t = original_;
  t.c_lflag &= static_cast<tcflag_t>(~(ICANON | ECHO));
  t.c_cc[VMIN] = 1;
  t.c_cc[VTIME] = 0;
  tcsetattr(STDIN_FILENO, TCSANOW, &t);
}

void Terminal::cooked() {
  if (tty_ && saved_) tcsetattr(STDIN_FILENO, TCSANOW, &original_);
}

void Terminal::restore() { cooked(); }

int Terminal::rows() const {
  winsize ws{};
  if (tty_ && ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_row > 0) return ws.ws_row;
  return 30;
}

int Terminal::cols() const {
  winsize ws{};
  if (tty_ && ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0) return ws.ws_col;
  return 120;
}

int Terminal::waitInput(int ms) {
  pollfd pfd{};
  pfd.fd = STDIN_FILENO;
  pfd.events = POLLIN;
  int r = ::poll(&pfd, 1, ms);
  if (r < 0) return -1;  // EINTR (signal) or error
  return r > 0 ? 1 : 0;
}

bool Terminal::readLine(std::string& line) {
  line.clear();
  for (;;) {
    char c = 0;
    ssize_t n = ::read(STDIN_FILENO, &c, 1);
    if (n == 1) {
      if (c == '\n') return true;
      if (c != '\r') line += c;
    } else if (n == 0) {
      return !line.empty();  // end of input
    } else if (errno == EINTR) {
      if (g_stopRequested) return false;
    } else {
      return false;
    }
  }
}

int Terminal::readCommand() {
  if (!tty_) {
    std::string line;
    if (!readLine(line)) return -1;
    return line.empty() ? '\n' : static_cast<unsigned char>(line[0]);
  }
  for (;;) {
    char c = 0;
    ssize_t n = ::read(STDIN_FILENO, &c, 1);
    if (n == 1) return static_cast<unsigned char>(c);
    if (n == 0) return -1;
    if (errno == EINTR) {
      if (g_stopRequested) return -1;
      continue;
    }
    return -1;
  }
}
