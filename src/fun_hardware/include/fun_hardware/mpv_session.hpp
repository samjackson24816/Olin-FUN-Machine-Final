#pragma once

#include <map>
#include <string>
#include <vector>

#include "fun_hardware/media_process.hpp"

namespace fun_hardware
{

// Workarounds for mpv problems seen on the Pi:
// - Sound sessions rest on endless silence (rest_on). mpv sitting at the end of a file spins its
//   audio thread (choppy sound), and pausing there instead sometimes hangs mpv 0.40 for good.

// - A sound counts as ended only once it has been heard (End::SOUND_PLAYED): mpv reaches the end
//   of the file ~0.35 s before the speaker does, and loading the next file would cut that off.

// - Start watchdog: now and then mpv takes a file and never plays it. A load that hasn't started
//   after the start timeout is loaded again, once, then given up ("no-start").




class MpvSession
{
public:
  struct Event
  {
    enum Type {PLAYING, ENDED, RELOADED};
    Type type;
    int token;           // from load()
    std::string reason;  // ENDED: "eof" (played to the end), "error" or "no-start"
  };

  enum End {
    LAST_FRAME,    // ended when mpv reaches the end of the file (videos: the last frame stays)
    SOUND_PLAYED,  // ended when the last of the sound has been heard
  };

  MpvSession(const std::vector<std::string> & command, const std::string & socket, End end,
    double start_timeout_sec);

  int load(const std::string & path, bool loop);  // replaces what is playing; returns a token
  void stop();
  void prime(const std::string & path);  // load once, paused, so mpv sets up its video output now
  void rest_on(const std::string & silence);  // sound sessions: rest on this between sounds
  void overlay(const std::string & ass);  // text over the picture until replaced; "" removes it

  std::vector<Event> poll();  // call often
  bool alive() const {return !process_.exited();}
  const std::string & exit_info() const {return process_.how();}

private:
  void send_load(int token, const std::string & path, bool loop);
  void load_silence();
  void ask_time_remaining();
  void check_start(std::vector<Event> & events);
  void failed(int token, std::vector<Event> & events);
  void handle_line(const std::string & line, std::vector<Event> & events);

  MediaProcess process_;
  End end_;
  double start_timeout_sec_;
  std::string silence_;
  int next_token_ = 0;
  int current_token_ = -1;   // the load playing now
  int silence_token_ = -1;   // the last silence load: nothing is reported about it
  int priming_token_ = -1;
  int playing_reported_ = -1;
  std::map<long, int> entry_token_;  // mpv's playlist entry id
  long unresolved_start_ = -1;       // an entry that started before mpv told us its token

  // SOUND_PLAYED: the sound that reached the end of its file. Times in steady_seconds(), -1 = none.
  int draining_token_ = -1;
  double heard_at_ = -1;    // when the last of it will have been heard
  double deadline_ = -1;    // stop waiting for a believable answer then
  double requery_at_ = -1;  // ask mpv again then

  // Start watchdog
  int watched_token_ = -1;
  std::string watched_path_;
  bool watched_loop_ = false;
  bool watched_reloaded_ = false;
  double watched_since_ = 0;
};

}  // namespace fun_hardware
