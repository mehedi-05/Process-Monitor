// terminal.hpp - raw keyboard input with timeout, terminal size, clean shutdown on Ctrl-C.
#pragma once

#include <signal.h>
#include <termios.h>

#include <string>

// Set to 1 by the signal handler when SIGINT / SIGTERM / SIGHUP arrives.
extern volatile sig_atomic_t g_stopRequested;
void installSignalHandlers();

class Terminal {
 public:
  Terminal();
  ~Terminal();  // always restores the original terminal settings
  Terminal(const Terminal&) = delete;
  Terminal& operator=(const Terminal&) = delete;

  // true when both stdin and stdout are a real terminal (not a pipe/file)
  bool isTty() const { return tty_; }
  void cbreak();   // react to single key presses, no echo (only on a tty)
  void cooked();   // normal line input with echo (used for prompts)
  void restore();
  int rows() const;
  int cols() const;

  // Waits up to `ms` milliseconds for input using poll() - the process sleeps, no busy loop.
  // Returns 1 = input ready, 0 = timeout, -1 = interrupted by a signal / error.
  int waitInput(int ms);
  // One command key. On a pipe (scripted tests) a whole line is read and its first character used.
  // Returns -1 on end-of-input or when a stop was requested.
  int readCommand();
  bool readLine(std::string& line);

 private:
  bool tty_;
  bool saved_ = false;
  termios original_{};
};
