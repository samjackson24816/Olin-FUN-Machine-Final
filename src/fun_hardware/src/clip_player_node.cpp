// clip_player: plays the show's videos, voice lines and sounds with mpv.
//
// Action /play_clip (PlayClip): one clip at a time. A new goal ends the old one (CANCELED);
//   no file, or mpv fails: FAILED. A picture (.png) is a backdrop: it stays up behind videos and
//   comes back when the video on top ends, until another picture or a looping video replaces it.
// Topic /audio/loop (SoundLoop): looping sounds on top, each its own mpv, volume changed live.
// Topic /audio/sfx (SoundEffect): one-shot sound effects on top. A new one cuts off the last.
// Topic /screen/text (ScreenText, latched): caption text over everything.
//
// We use three long-lived mpv players, one for screen (videos and pictures), one for voice (sounds), and one for sfx.

// Every voice and effect file must be 48 kHz stereo: mpv keeps its audio output open between
// files only while the format stays the same.


#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cctype>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "fun_hardware/media_process.hpp"
#include "fun_hardware/mpv_session.hpp"
#include "fun_interfaces/action/play_clip.hpp"
#include "fun_interfaces/msg/screen_text.hpp"
#include "fun_interfaces/msg/sound_effect.hpp"
#include "fun_interfaces/msg/sound_loop.hpp"
#include "rclcpp/rclcpp.hpp"
#include "rclcpp_action/rclcpp_action.hpp"

using namespace std::chrono_literals;
using fun_hardware::MediaProcess;
using fun_hardware::MpvSession;
using fun_interfaces::action::PlayClip;
using fun_interfaces::msg::ScreenText;
using fun_interfaces::msg::SoundEffect;
using fun_interfaces::msg::SoundLoop;
using GoalHandle = rclcpp_action::ServerGoalHandle<PlayClip>;
using Strings = std::vector<std::string>;

// A load that hasn't started by then is loaded again once (sounds start in 0.03-0.15 s on the Pi,
// videos in 0.2-0.5 s).
const double SOUND_START_TIMEOUT_SEC = 0.5;
const double VIDEO_START_TIMEOUT_SEC = 1.5;
const double LOOP_RETRY_SEC = 5.0;  // a loop that failed waits this long before the next try
// Endless silence in the voice files' format. The sound players rest on it between sounds.
const char * SILENCE = "av://lavfi:anullsrc=r=48000:cl=stereo,aformat=sample_fmts=s16";

enum Channel {SCREEN, VOICE, SFX};

struct Clip
{
  std::shared_ptr<GoalHandle> goal;  // null: no clip
  std::string id;
  std::string path;
  Channel channel = SCREEN;
  int token = -1;        // this clip's load in its MpvSession
  bool ended = false;    // mpv says it finished: report from update()
  bool completed = false;  // ended by playing to the end
  bool reported_up = false;
  rclcpp::Time started;
};

static std::string extension(const std::string & path)
{
  std::string ext = std::filesystem::path(path).extension().string();
  for (char & c : ext) {
    c = std::tolower(c);
  }
  return ext;
}

static bool is_picture(const std::string & path)
{
  const std::string ext = extension(path);
  return ext == ".png" || ext == ".jpg";
}

static bool is_sound(const std::string & path)
{
  const std::string ext = extension(path);
  return ext == ".mp3" || ext == ".wav" || ext == ".m4a";
}

static std::shared_ptr<PlayClip::Result> result(uint8_t status)
{
  auto r = std::make_shared<PlayClip::Result>();
  r->status = status;
  return r;
}

class ClipPlayerNode : public rclcpp::Node
{
public:
  ClipPlayerNode()
  : Node("clip_player")
  {
    media_dir_ = declare_parameter<std::string>("media_dir", "");
    audio_device_ = declare_parameter<std::string>("audio_device", "auto");
    hwdec_ = declare_parameter<std::string>("hwdec", "no");

    // The clips.<clip_id> names aren't known in advance: declare each one the YAML file gives.
    for (const auto & override : get_node_parameters_interface()->get_parameter_overrides()) {
      const std::string & name = override.first;
      if (name.rfind("clips.", 0) != 0) {
        continue;
      }
      if (override.second.get_type() == rclcpp::ParameterType::PARAMETER_STRING) {
        clips_[name.substr(6)] = {declare_parameter<std::string>(name, "")};
      } else {
        clips_[name.substr(6)] = declare_parameter<Strings>(name, Strings{});
      }
    }

    server_ = rclcpp_action::create_server<PlayClip>(
      this, "/play_clip",
      [](const rclcpp_action::GoalUUID &, std::shared_ptr<const PlayClip::Goal>) {
        return rclcpp_action::GoalResponse::ACCEPT_AND_EXECUTE;
      },
      [](const std::shared_ptr<GoalHandle>) {return rclcpp_action::CancelResponse::ACCEPT;},
      [this](const std::shared_ptr<GoalHandle> goal) {start(goal);});
    loop_sub_ = create_subscription<SoundLoop>(
      "/audio/loop", 10, [this](const SoundLoop & msg) {set_loop(msg.clip_id, msg.volume);});
    sfx_sub_ = create_subscription<SoundEffect>(
      "/audio/sfx", 10, [this](const SoundEffect & msg) {play_sfx(msg.clip_id);});
    screen_text_sub_ = create_subscription<ScreenText>(
      "/screen/text", rclcpp::QoS(1).reliable().transient_local(),
      [this](const ScreenText & msg) {set_screen_text(msg.text);});
    timer_ = create_wall_timer(20ms, [this] {update();});

    start_screen();
    voice_ = start_sound_player("voice");
    sfx_ = start_sound_player("sfx");
    warm_up();
  }

  ~ClipPlayerNode() override
  {
    // Ask every loop to quit, and wait up to 0.5 s. 
    for (auto & loop : loops_) {
      loop.second->stop();
    }
    for (int i = 0; i < 50 && !loops_.empty(); i++) {
      std::this_thread::sleep_for(10ms);
      for (auto it = loops_.begin(); it != loops_.end(); ) {
        it = it->second->poll() ? loops_.erase(it) : std::next(it);
      }
    }
  }

private:
  // Options for every mpv: no user config, no keyboard or on-screen controls, only errors logged.
  Strings mpv_command(const std::string & socket)
  {
    return {"mpv", "--no-config", "--input-terminal=no", "--no-input-default-bindings",
      "--msg-level=all=error", "--audio-display=no", "--audio-device=" + audio_device_,
      "--input-ipc-server=" + socket};
  }

  std::string socket_path(const std::string & name)
  {
    return "/tmp/fun_" + std::to_string(getpid()) + "_" + name + ".sock";
  }

  void start_screen()
  {
    Strings cmd = mpv_command(socket_path("screen"));
    cmd.insert(cmd.end(), {"--idle=yes", "--force-window=yes", "--keep-open=yes", "--fs",
      "--panscan=1.0", "--hwdec=" + hwdec_, "--input-vo-keyboard=no", "--osd-level=0",
      "--script-opts=osc-visibility=never", "--cursor-autohide=always",
      "--image-display-duration=inf"});
    screen_ = std::make_unique<MpvSession>(cmd, socket_path("screen"), MpvSession::LAST_FRAME,
      VIDEO_START_TIMEOUT_SEC);
    if (!screen_text_.empty()) {
      screen_->overlay(screen_text_ass(screen_text_));  // the text comes back with a new mpv
    }
  }

  // The sound players never close their audio output: --keep-open so they never go idle,
  // --keep-open-pause=no so they don't cut off the last of a sound, and rest_on(SILENCE).
  std::unique_ptr<MpvSession> start_sound_player(const std::string & name)
  {
    Strings cmd = mpv_command(socket_path(name));
    cmd.insert(cmd.end(), {"--idle=yes", "--no-video", "--keep-open=yes", "--keep-open-pause=no"});
    auto player = std::make_unique<MpvSession>(cmd, socket_path(name), MpvSession::SOUND_PLAYED,
      SOUND_START_TIMEOUT_SEC);
    player->rest_on(SILENCE);
    return player;
  }

  // Ask the OS to read every clip into memory, and let the screen set up its video output now,
  // so the first real clip is as fast as the rest.
  void warm_up()
  {
    std::string first_video;
    for (const auto & clip : clips_) {
      for (const std::string & take : clip.second) {
        const std::string path = media_dir_ + "/" + take;
        const int fd = open(path.c_str(), O_RDONLY);
        if (fd >= 0) {
          posix_fadvise(fd, 0, 0, POSIX_FADV_WILLNEED);
          close(fd);
          if (first_video.empty() && !is_sound(path) && !is_picture(path)) {
            first_video = path;
          }
        }
      }
    }
    if (!first_video.empty()) {
      screen_->prime(first_video);
    }
  }

  // The file for a clip ID, or "" if there is none.
  std::string find_file(const std::string & id)
  {
    if (clips_.count(id) && !clips_[id].empty()) {
      const Strings & takes = clips_[id];
      size_t pick = 0;
      if (takes.size() > 1) {
        // Any take but the last one played.
        if (last_take_.count(id)) {
          pick = std::rand() % (takes.size() - 1);
          if (pick >= last_take_[id]) {
            pick++;
          }
        } else {
          pick = std::rand() % takes.size();
        }
        last_take_[id] = pick;
      }
      const std::string path = media_dir_ + "/" + takes[pick];
      return std::filesystem::is_regular_file(path) ? path : "";
    }
    for (const char * ext : {".mp4", ".mp3", ".wav"}) {
      const std::string path = media_dir_ + "/" + id + ext;
      if (std::filesystem::is_regular_file(path)) {
        return path;
      }
    }
    return "";
  }

  // The player for a channel, started again if it stopped.
  MpvSession & player(Channel channel)
  {
    if (channel == SCREEN) {
      if (!screen_) {
        start_screen();
      }
      return *screen_;
    }
    if (!voice_) {
      voice_ = start_sound_player("voice");
    }
    return *voice_;
  }

  void start(const std::shared_ptr<GoalHandle> goal)
  {

    Clip clip;
    clip.goal = goal;
    clip.id = goal->get_goal()->clip_id;
    clip.started = now();
    clip.path = find_file(clip.id);
    if (clip.path.empty()) {
      // Changes nothing that is playing. Failed from update(), not inside this callback.
      RCLCPP_ERROR(get_logger(), "No file for clip %s", clip.id.c_str());
      unplayable_.push_back(goal);
      return;
    }
    clip.channel = is_sound(clip.path) ? VOICE : SCREEN;
    const bool loop = goal->get_goal()->loop;
    clip.token = player(clip.channel).load(clip.path, loop);
    RCLCPP_INFO(get_logger(), "Playing %s%s (%s)", clip.id.c_str(), loop ? " (loop)" : "",
      clip.path.c_str());

    // The new clip is already loading. Now the old ones end.
    bool screen_stopped = false;
    if (is_picture(clip.path)) {
      // A picture replaces everything: the clip playing and the old picture.
      end_old(current_, clip, screen_stopped);
      end_old(backdrop_, clip, screen_stopped);
      backdrop_ = clip;
    } else {
      end_old(current_, clip, screen_stopped);
      if (!is_sound(clip.path) && loop) {
        end_old(backdrop_, clip, screen_stopped);  // a looping video takes over the screen
      }
      current_ = clip;
      if (screen_stopped) {
        show_backdrop();  // a sound replaced a video: the picture comes back
      }
    }
  }

  // The clip in `slot` ends because `next` took over. If `next` went to the same player, its
  // load already replaced the old file; otherwise the old player is stopped.
  void end_old(Clip & slot, const Clip & next, bool & screen_stopped)
  {
    if (!slot.goal) {
      return;
    }
    if (slot.goal->is_active()) {
      RCLCPP_INFO(get_logger(), "Interrupted %s", slot.id.c_str());
      slot.goal->abort(result(PlayClip::Result::STATUS_CANCELED));
    }
    if (!slot.ended && next.channel != slot.channel) {
      if (slot.channel == SCREEN) {
        screen_->stop();
        screen_stopped = true;
      } else {
        voice_->stop();
      }
    }
    slot = Clip();
  }

  // Bring the backdrop picture back after the video on top of it.
  void show_backdrop()
  {
    if (screen_ && backdrop_.goal) {
      backdrop_.token = screen_->load(backdrop_.path, false);
      backdrop_.reported_up = false;
    }
  }

  void update()
  {
    for (const auto & goal : unplayable_) {
      if (goal->is_active()) {
        goal->abort(result(PlayClip::Result::STATUS_FAILED));
      }
    }
    unplayable_.clear();

    poll_player(screen_, SCREEN, "screen");
    poll_player(voice_, VOICE, "voice");
    poll_player(sfx_, SFX, "sfx");  // nobody waits for a sound effect: only problems are logged
    check_loops();
    update_slot(current_);
    update_slot(backdrop_);
  }

  void poll_player(std::unique_ptr<MpvSession> & player, Channel channel, const char * name)
  {
    if (!player) {
      return;
    }
    for (const MpvSession::Event & event : player->poll()) {
      if (channel == SFX && event.type == MpvSession::Event::ENDED && event.reason != "eof") {
        RCLCPP_ERROR(get_logger(), "A sound effect failed (%s)", event.reason.c_str());
      }
      for (Clip * clip : {&current_, &backdrop_}) {
        if (!clip->goal || clip->channel != channel || clip->token != event.token) {
          continue;
        }
        if (event.type == MpvSession::Event::RELOADED) {
          RCLCPP_WARN(get_logger(), "%s didn't start, reloading", clip->id.c_str());
        } else if (event.type == MpvSession::Event::PLAYING && !clip->reported_up) {
          clip->reported_up = true;
          RCLCPP_INFO(get_logger(), "%s is playing (%.2f s after the request)", clip->id.c_str(),
            (now() - clip->started).seconds());
        } else if (event.type == MpvSession::Event::ENDED) {
          clip->ended = true;
          clip->completed = event.reason == "eof";
          if (!clip->completed) {
            RCLCPP_ERROR(get_logger(), "%s failed (%s)", clip->id.c_str(), event.reason.c_str());
          }
        }
      }
    }
    if (!player->alive()) {
      RCLCPP_ERROR(get_logger(), "The %s player stopped (%s); it restarts with the next clip",
        name, player->exit_info().c_str());
      for (Clip * clip : {&current_, &backdrop_}) {
        if (clip->goal && clip->channel == channel) {
          clip->ended = true;
          clip->completed = false;
        }
      }
      player.reset();
    }
  }

  // Finish or cancel the clip in slot
  void update_slot(Clip & slot)
  {
    if (!slot.goal) {
      return;
    }
    if (!slot.goal->is_active()) {
      slot = Clip();
      return;
    }
    if (slot.goal->is_canceling()) {
      RCLCPP_INFO(get_logger(), "Stopped %s", slot.id.c_str());
      slot.goal->canceled(result(PlayClip::Result::STATUS_CANCELED));
      stop_for_cancel(slot);
      slot = Clip();
      return;
    }
    if (!slot.ended) {
      return;
    }
    if (slot.completed) {
      RCLCPP_INFO(get_logger(), "Finished %s", slot.id.c_str());
      slot.goal->succeed(result(PlayClip::Result::STATUS_COMPLETED));
    } else {
      slot.goal->abort(result(PlayClip::Result::STATUS_FAILED));
    }
    const bool video_ended = &slot == &current_ && slot.channel == SCREEN;
    slot = Clip();
    if (video_ended) {
      show_backdrop();
    }
  }

  // The brain canceled the clip in `slot`: stop what it was playing
  void stop_for_cancel(Clip & slot)
  {
    if (slot.channel == VOICE) {
      if (voice_) {
        voice_->stop();
      }
    } else if (&slot == &current_) {
      if (screen_) {
        screen_->stop();
      }
      show_backdrop();  // the picture under the video comes back
    } else if (screen_ && !(current_.goal && current_.channel == SCREEN)) {
      screen_->stop();  // nothing over the picture: the screen goes black
    }
  }

  // Caption style: white, black outline and soft shadow, bottom centre, on a 720-high canvas.
  static std::string screen_text_ass(const std::string & text)
  {
    std::string escaped;
    for (char c : text) {
      if (c == '\\') {
        escaped += "\\\xEF\xBB\xBF";  // a zero-width space keeps "\N" from being read as a code
      } else if (c == '{' || c == '}') {
        escaped += std::string("\\") + c;
      } else if (c == '\n') {
        escaped += "\\N";
      } else {
        escaped += c;
      }
    }
    return R"({\an2\fs56\bord3.5\shad1.5\1c&HFFFFFF&\3c&H000000&\4c&H000000&\4a&H60&})" + escaped;
  }

  void set_screen_text(const std::string & text)
  {
    if (text == screen_text_) {
      return;
    }
    screen_text_ = text;
    RCLCPP_INFO(get_logger(), "Screen text: \"%s\"", text.c_str());
    player(SCREEN).overlay(text.empty() ? "" : screen_text_ass(text));
  }

  void play_sfx(const std::string & id)
  {
    const std::string path = find_file(id);
    if (path.empty()) {
      RCLCPP_ERROR(get_logger(), "No file for sound effect %s", id.c_str());
      return;
    }
    if (!sfx_) {
      sfx_ = start_sound_player("sfx");
    }
    sfx_->load(path, false);  // cuts off the one playing
    RCLCPP_INFO(get_logger(), "Sound effect %s", id.c_str());
  }

  void set_loop(const std::string & id, float volume)
  {
    volume = std::isfinite(volume) ? std::min(std::max(volume, 0.0f), 1.0f) : 0.0f;
    if (volume == 0.0f) {
      loop_retry_at_.erase(id);
      if (loops_.count(id)) {
        RCLCPP_INFO(get_logger(), "Loop %s stopped", id.c_str());
        loops_[id]->stop();
        stopping_.push_back(std::move(loops_[id]));
        loops_.erase(id);
      }
      return;
    }
    if (loops_.count(id)) {
      loops_[id]->set_volume(volume * 100.0);  // changes many times a second; not logged
      return;
    }
    if (loop_retry_at_.count(id) && now() < loop_retry_at_[id]) {
      return;
    }
    const std::string path = find_file(id);
    if (path.empty()) {
      RCLCPP_ERROR(get_logger(), "No file for loop %s (next try in %.0f s)", id.c_str(),
        LOOP_RETRY_SEC);
      loop_retry_at_[id] = now() + rclcpp::Duration::from_seconds(LOOP_RETRY_SEC);
      return;
    }
    const std::string socket = socket_path("loop_" + std::to_string(++loop_count_));
    Strings cmd = mpv_command(socket);
    cmd.insert(cmd.end(), {"--no-video", "--loop-file=inf",
      "--volume=" + std::to_string(volume * 100.0), "--", path});
    loops_[id] = std::make_unique<MediaProcess>(cmd, socket);
    RCLCPP_INFO(get_logger(), "Loop %s started at volume %.2f", id.c_str(), volume);
  }

  // A loop never ends by itself: if its mpv does, log it and try again later.
  void check_loops()
  {
    for (auto it = loops_.begin(); it != loops_.end(); ) {
      if (it->second->poll()) {
        RCLCPP_ERROR(get_logger(), "Loop %s stopped (%s)", it->first.c_str(),
          it->second->how().c_str());
        loop_retry_at_[it->first] = now() + rclcpp::Duration::from_seconds(LOOP_RETRY_SEC);
        it = loops_.erase(it);
      } else {
        ++it;
      }
    }
    for (auto it = stopping_.begin(); it != stopping_.end(); ) {
      it = (*it)->poll() ? stopping_.erase(it) : std::next(it);
    }
  }

  std::string media_dir_;
  std::string audio_device_;
  std::string hwdec_;
  std::map<std::string, Strings> clips_;      // clip ID -> takes
  std::map<std::string, size_t> last_take_;   // clip ID -> take played last

  std::unique_ptr<MpvSession> screen_;
  std::unique_ptr<MpvSession> voice_;
  std::unique_ptr<MpvSession> sfx_;
  Clip current_;   // the video or sound playing now
  Clip backdrop_;  // the picture behind it
  std::vector<std::shared_ptr<GoalHandle>> unplayable_;
  std::string screen_text_;

  std::map<std::string, std::unique_ptr<MediaProcess>> loops_;
  std::map<std::string, rclcpp::Time> loop_retry_at_;
  std::vector<std::unique_ptr<MediaProcess>> stopping_;  // stopped loops, not exited yet
  int loop_count_ = 0;

  rclcpp_action::Server<PlayClip>::SharedPtr server_;
  rclcpp::Subscription<SoundLoop>::SharedPtr loop_sub_;
  rclcpp::Subscription<SoundEffect>::SharedPtr sfx_sub_;
  rclcpp::Subscription<ScreenText>::SharedPtr screen_text_sub_;
  rclcpp::TimerBase::SharedPtr timer_;
};

int main(int argc, char * argv[])
{
  rclcpp::init(argc, argv);
  std::srand(std::time(nullptr));
  rclcpp::spin(std::make_shared<ClipPlayerNode>());
  rclcpp::shutdown();
  return 0;
}
