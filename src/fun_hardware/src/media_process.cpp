#include "fun_hardware/media_process.hpp"

#include <fcntl.h>
#include <signal.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <ctime>

namespace fun_hardware
{

MediaProcess::MediaProcess(const std::vector<std::string> & command, const std::string & socket)
: socket_(socket)
{
  // Build argv before fork(): the child may only make simple system calls.
  std::vector<char *> argv;
  for (const std::string & arg : command) {
    argv.push_back(const_cast<char *>(arg.c_str()));
  }
  argv.push_back(nullptr);
  unlink(socket_.c_str());  // left over from a crashed run

  pid_ = fork();
  if (pid_ == 0) {
    // Own process group, so Ctrl+C reaches only the node (which then stops mpv).
    setpgid(0, 0);
    prctl(PR_SET_PDEATHSIG, SIGKILL);  // never outlive the node
    const int devnull = open("/dev/null", O_RDONLY);
    dup2(devnull, STDIN_FILENO);
    execvp(argv[0], argv.data());
    _exit(127);
  }
  if (pid_ < 0) {
    exited_ = true;
    how_ = "fork failed";
  } else {
    setpgid(pid_, pid_);
  }
}

MediaProcess::~MediaProcess()
{
  if (!exited_) {
    kill(-pid_, SIGKILL);
    waitpid(pid_, nullptr, 0);
  }
  close_ipc();
}

bool MediaProcess::poll()
{
  if (exited_) {
    return true;
  }
  int status = 0;
  if (waitpid(pid_, &status, WNOHANG) == pid_) {
    exited_ = true;
    if (WIFEXITED(status)) {
      how_ = "exit code " + std::to_string(WEXITSTATUS(status));  // 127: mpv not found
    } else {
      how_ = "signal " + std::to_string(WTERMSIG(status));
    }
    close_ipc();
    return true;
  }
  if (stop_time_ != 0 && time(nullptr) - stop_time_ > 1) {
    kill(-pid_, SIGKILL);
  }
  pump_ipc();
  return false;
}

void MediaProcess::stop()
{
  if (!exited_ && stop_time_ == 0) {
    kill(-pid_, SIGTERM);
    stop_time_ = time(nullptr);
  }
}

void MediaProcess::send_line(const std::string & json)
{
  out_ += json + "\n";
  pump_ipc();
}

void MediaProcess::set_volume(double percent)
{
  send_line(R"({"command":["set_property","volume",)" + std::to_string(percent) + "]}");
}

std::vector<std::string> MediaProcess::take_lines()
{
  std::vector<std::string> lines = lines_;
  lines_.clear();
  return lines;
}

// Connect once mpv has made its socket, read what it wrote, and send what is waiting.
void MediaProcess::pump_ipc()
{
  if (exited_ || stop_time_ != 0) {
    return;
  }
  if (fd_ < 0) {
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::strncpy(addr.sun_path, socket_.c_str(), sizeof(addr.sun_path) - 1);
    fd_ = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (connect(fd_, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0) {
      close_ipc();  // mpv hasn't made it yet: try again next poll
      return;
    }
  }

  // mpv answers every command and reports events: read them all so its buffer never fills.
  char buf[1024];
  ssize_t n;
  while ((n = recv(fd_, buf, sizeof(buf), 0)) > 0) {
    in_.append(buf, n);
    size_t newline;
    while ((newline = in_.find('\n')) != std::string::npos) {
      if (lines_.size() < 4096) {  // nobody reads a loop's lines: don't let them pile up
        lines_.push_back(in_.substr(0, newline));
      }
      in_.erase(0, newline + 1);
    }
  }

  while (!out_.empty()) {
    const ssize_t sent = send(fd_, out_.data(), out_.size(), MSG_NOSIGNAL);
    if (sent > 0) {
      out_.erase(0, sent);
    } else if (errno == EAGAIN) {
      return;  // socket full: the rest goes next poll
    } else {
      out_.clear();
      close_ipc();
      return;
    }
  }
}

void MediaProcess::close_ipc()
{
  if (fd_ >= 0) {
    close(fd_);
    fd_ = -1;
  }
  if (exited_) {
    unlink(socket_.c_str());
  }
}

}  // namespace fun_hardware
