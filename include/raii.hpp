// raii.hpp - tiny helpers that make "no resource leaks" automatic.
//
// RAII = "Resource Acquisition Is Initialization": a resource (file descriptor,
// directory handle) is owned by an object. When the object goes out of scope its
// destructor releases the resource, even if we return early because of an error.
#pragma once

#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <memory>
#include <string>

// Owns a file descriptor and closes it in the destructor.
class UniqueFd {
 public:
  explicit UniqueFd(int fd = -1) : fd_(fd) {}
  ~UniqueFd() { reset(); }
  UniqueFd(const UniqueFd&) = delete;             // copying would double-close
  UniqueFd& operator=(const UniqueFd&) = delete;

  int get() const { return fd_; }
  bool valid() const { return fd_ >= 0; }
  void reset(int fd = -1) {
    if (fd_ >= 0) ::close(fd_);
    fd_ = fd;
  }

 private:
  int fd_;
};

// Owns a DIR* from opendir() and calls closedir() automatically.
struct DirCloser {
  void operator()(DIR* d) const {
    if (d != nullptr) ::closedir(d);
  }
};
using DirHandle = std::unique_ptr<DIR, DirCloser>;

// Reads a whole (small) text file into `out`.
// Returns 0 on success, otherwise the errno value (ENOENT, EACCES, ESRCH, ...).
// /proc files can disappear at any moment, so the caller must handle errors.
inline int readWholeFile(const std::string& path, std::string& out) {
  out.clear();
  UniqueFd fd(::open(path.c_str(), O_RDONLY | O_CLOEXEC));
  if (!fd.valid()) return errno;
  char buf[4096];
  for (;;) {
    ssize_t n = ::read(fd.get(), buf, sizeof buf);
    if (n > 0) {
      out.append(buf, static_cast<size_t>(n));
    } else if (n == 0) {
      return 0;  // end of file
    } else if (errno != EINTR) {
      return errno;  // e.g. ESRCH: the process exited while we were reading
    }
  }
}
