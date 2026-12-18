#pragma once

#include <sys/types.h>

#include <string>
#include <vector>

namespace fun_hardware
{


// One mpv child process, and its JSON IPC socket (https://mpv.io/manual/stable/#json-ipc).
class MediaProcess
{
public:
  // Starts `command` in its own process group. mpv must have been given
  // --input-ipc-server=<socket>.
  MediaProcess(const std::vector<std::string> & command, const std::string & socket);
  ~MediaProcess();  // kills it. Never copy one: the copy would kill it too.

  // Call often. Returns true once the process has ended; `how` then says why.
  bool poll();
  bool exited() const {return exited_;}
  const std::string & how() const {return how_;}

  void stop();  // SIGTERM, then SIGKILL after a second if it is still running
  void send_line(const std::string & json);  // sent as soon as the socket is connected
  std::vector<std::string> take_lines();  // the lines mpv wrote since the last call
  void set_volume(double percent);  // 0..100

private:
  void pump_ipc();
  void close_ipc();

  pid_t pid_ = -1;
  bool exited_ = false;
  std::string how_;
  time_t stop_time_ = 0;  // when stop() was called; 0 = not stopping
  std::string socket_;
  int fd_ = -1;
  std::string out_;  // waiting to be sent
  std::string in_;   // the start of a line mpv has not finished
  std::vector<std::string> lines_;
};

}  // namespace fun_hardware
