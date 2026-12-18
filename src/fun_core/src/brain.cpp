// brain: runs the scenes of docs/Script.md, one at a time.
//
// This file is only the ROS side. All the scene rules live in fun_core::Machine (no ROS, unit
// tested); this node gives the Machine its hardware (fun_core::Hardware), its inputs and a
// 50 Hz tick, and registers the scenes.
//
// Topics and actions (N = device ID):
//   subscribes /teensy/btn_N, /teensy/slider_N, /teensy/hall_N,
//   subscribes /presence (Presence)                               from the camera node / dashboard
//   publishes  /teensy/lamp_N, /teensy/strip, /teensy/magnet, /teensy/motor_N,
//              /teensy/act_N, /teensy/solenoid, /teensy/snapshot  to teensy_node
//   publishes  /button_leds/led_N                                 to button_led_node
//   publishes  /audio/loop (SoundLoop), /audio/sfx (SoundEffect), /matrix/command (MatrixCommand)
//   publishes  /camera/detect (std_msgs/Bool, transient local)    to the camera node: true while
//                                                                 the scene uses presence
//   publishes  /screen/text (ScreenText, transient local)         to clip_player: caption-style
//                                                                 text on the HDMI screen
//   action client /play_clip (PlayClip)                           clip_player
//
// Parameters:
//   start_scene      (string, "intro")  the scene the show starts with. The brain always begins
//                                       in "reboot" (quiet, spare button lit); pressing the
//                                       spare button there goes to start_scene
//   restart_button   (int, 3)           holding this button restart_hold_sec ends the brain,
//   restart_hold_sec (double, 5.0)      which ends the whole launch (on_exit="shutdown"). The
//                                       fun-show service then pulls, builds and starts it again
//                                       (scripts/show_service.sh). 0 = off
//   reboot.spare_level (int, 40)        the spare button's glow while in "reboot"
//   start_delay_sec  (double, 1.0)      wait for the other nodes to connect before starting
//   num_buttons, num_sliders, num_halls, num_lamps, num_actuators: must match teensy_node
//   button_leds      (int[], [0,2,1,3]) button_leds[i] = the button (ID) that LED i sits in;
//                                       its length must match button_led_node's num_leds
//   arrival_button   (int, 3)           until the camera works: pressing this button toggles
//                                       presence between AT_MACHINE ("I arrived") and NOBODY
//                                       ("I left"). -1 = off. A /presence message still works.
//   punch_hold_speed (int, 255)         outside the punch scene the punch actuator always pulls
//                                       back at this speed (its limit switch stops it). 0 = off
//   magnet_hold_level (int, 102)        the magnet's resting level (MagnetPower::REST), 1..255:
//                                       every scene uses it unless it sets another. FULL = 255.
//                                       Read each time, so `ros2 param set` takes effect at the
//                                       next scene start
//   music.volume, music.duck_db, music.duck_sec, music.unduck_sec, music.duck_hold_sec,
//   music.fade_in_sec, music.fade_out_sec: background music, see MachineConfig

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "fun_core/hardware.hpp"
#include "fun_core/machine.hpp"
#include "fun_core/scenes/armed_button_scene.hpp"
#include "fun_core/scenes/aughhh_scene.hpp"
#include "fun_core/scenes/big_problem_scene.hpp"
#include "fun_core/scenes/dollar_eater_scene.hpp"
#include "fun_core/scenes/intro_scene.hpp"
#include "fun_core/scenes/lil_jokes_scene.hpp"
#include "fun_core/scenes/loop_scene.hpp"
#include "fun_core/scenes/press_button_scene.hpp"
#include "fun_core/scenes/punch_scene.hpp"
#include "fun_core/scenes/reboot_scene.hpp"
#include "fun_core/scenes/sliders_chord_scene.hpp"
#include "fun_core/scenes/sliders_scene.hpp"
#include "fun_core/scenes/startup_scene.hpp"
#include "fun_core/scenes/reconciliation_scene.hpp"
#include "fun_interfaces/action/play_clip.hpp"
#include "fun_interfaces/msg/analog_reading.hpp"
#include "fun_interfaces/msg/button_event.hpp"
#include "fun_interfaces/msg/key_event.hpp"
#include "fun_interfaces/msg/lamp_command.hpp"
#include "fun_interfaces/msg/led_command.hpp"
#include "fun_interfaces/msg/matrix_command.hpp"
#include "fun_interfaces/msg/presence.hpp"
#include "fun_interfaces/msg/screen_text.hpp"
#include "fun_interfaces/msg/sound_effect.hpp"
#include "fun_interfaces/msg/sound_loop.hpp"
#include "fun_interfaces/msg/strip_command.hpp"
#include "fun_interfaces/msg/timed_run.hpp"
#include "rclcpp/rclcpp.hpp"
#include "rclcpp_action/rclcpp_action.hpp"
#include "std_msgs/msg/bool.hpp"
#include "std_msgs/msg/empty.hpp"
#include "std_msgs/msg/u_int32.hpp"
#include "std_msgs/msg/u_int8.hpp"

using namespace std::chrono_literals;
using fun_interfaces::action::PlayClip;
using fun_interfaces::msg::AnalogReading;
using fun_interfaces::msg::ButtonEvent;
using fun_interfaces::msg::KeyEvent;
using fun_interfaces::msg::LampCommand;
using fun_interfaces::msg::LedCommand;
using fun_interfaces::msg::MatrixCommand;
using fun_interfaces::msg::Presence;
using fun_interfaces::msg::ScreenText;
using fun_interfaces::msg::SoundEffect;
using fun_interfaces::msg::SoundLoop;
using fun_interfaces::msg::StripCommand;
using fun_interfaces::msg::TimedRun;

class Brain : public rclcpp::Node, public fun_core::Hardware
{
public:
  Brain()
  : Node("brain")
  {
    const std::string start_scene = declare_parameter<std::string>("start_scene", "intro");
    const double start_delay = declare_parameter<double>("start_delay_sec", 1.0);
    arrival_button_ = declare_parameter<int>("arrival_button", fun_core::btn::SPARE);
    restart_button_ = declare_parameter<int>("restart_button", fun_core::btn::SPARE);
    restart_hold_sec_ = declare_parameter<double>("restart_hold_sec", 5.0);
    declare_parameter<int>("magnet_hold_level", 102);

    fun_core::MachineConfig cfg;
    cfg.num_buttons = declare_parameter<int>("num_buttons", cfg.num_buttons);
    cfg.num_sliders = declare_parameter<int>("num_sliders", cfg.num_sliders);
    cfg.num_halls = declare_parameter<int>("num_halls", cfg.num_halls);
    cfg.num_actuators = declare_parameter<int>("num_actuators", cfg.num_actuators);
    cfg.punch_hold_speed = declare_parameter<int>("punch_hold_speed", cfg.punch_hold_speed);
    cfg.music_volume =
      static_cast<float>(declare_parameter<double>("music.volume", cfg.music_volume));
    cfg.music_duck_db = declare_parameter<double>("music.duck_db", cfg.music_duck_db);
    cfg.music_duck_sec = declare_parameter<double>("music.duck_sec", cfg.music_duck_sec);
    cfg.music_unduck_sec = declare_parameter<double>("music.unduck_sec", cfg.music_unduck_sec);
    cfg.music_duck_hold_sec =
      declare_parameter<double>("music.duck_hold_sec", cfg.music_duck_hold_sec);
    cfg.music_fade_in_sec = declare_parameter<double>("music.fade_in_sec", cfg.music_fade_in_sec);
    cfg.music_fade_out_sec =
      declare_parameter<double>("music.fade_out_sec", cfg.music_fade_out_sec);
    const int num_lamps = declare_parameter<int>("num_lamps", fun_core::lamp::COUNT);
    const auto leds = declare_parameter<std::vector<int64_t>>(
      "button_leds", std::vector<int64_t>(cfg.button_leds.begin(), cfg.button_leds.end()));
    cfg.button_leds.assign(leds.begin(), leds.end());

    // Outputs.
    for (size_t i = 0; i < cfg.button_leds.size(); i++) {
      led_pubs_.push_back(create_publisher<LedCommand>("/button_leds/led_" + std::to_string(i), 10));
    }
    for (int i = 0; i < num_lamps; i++) {
      lamp_pubs_.push_back(create_publisher<LampCommand>("/teensy/lamp_" + std::to_string(i), 10));
    }
    for (int i = 0; i < cfg.num_motors; i++) {
      motor_pubs_.push_back(create_publisher<TimedRun>("/teensy/motor_" + std::to_string(i), 10));
    }
    for (int i = 0; i < cfg.num_actuators; i++) {
      act_pubs_.push_back(create_publisher<TimedRun>("/teensy/act_" + std::to_string(i), 10));
    }
    strip_pub_ = create_publisher<StripCommand>("/teensy/strip", 10);
    magnet_pub_ = create_publisher<std_msgs::msg::UInt8>("/teensy/magnet", 10);
    solenoid_pub_ = create_publisher<std_msgs::msg::UInt32>("/teensy/solenoid", 10);
    snapshot_pub_ = create_publisher<std_msgs::msg::Empty>("/teensy/snapshot", 10);
    loop_pub_ = create_publisher<SoundLoop>("/audio/loop", 10);
    sfx_pub_ = create_publisher<SoundEffect>("/audio/sfx", 10);
    matrix_pub_ = create_publisher<MatrixCommand>("/matrix/command", 10);
    // Transient local: a camera node that starts (or restarts) later still gets the current state
    detect_pub_ = create_publisher<std_msgs::msg::Bool>(
      "/camera/detect", rclcpp::QoS(1).reliable().transient_local());
    // Transient local too: a clip_player that starts (or restarts) later shows the current text
    screen_text_pub_ = create_publisher<ScreenText>(
      "/screen/text", rclcpp::QoS(1).reliable().transient_local());
    clip_client_ = rclcpp_action::create_client<PlayClip>(this, "/play_clip");


    machine_ = std::make_unique<fun_core::Machine>(*this, cfg, std::random_device{}());
    add_scenes();


    // Inputs: straight into the Machine, which keeps the latest values and tells the scene.
    for (int i = 0; i < cfg.num_buttons; i++) {
      subs_.push_back(create_subscription<ButtonEvent>(
        "/teensy/btn_" + std::to_string(i), 10,
        [this, i](const ButtonEvent & msg) {
          if (i == restart_button_) {
            restart_down_at_ = msg.pressed ? now_sec() : -1.0;
          }
          if (restarting_) {
            return;  // the show is ending: the scene gets no more inputs
          }
          machine_->button_input(i, msg.pressed);
          // Not in the landing pad: there the spare button only starts the show.
          if (i == arrival_button_ && msg.pressed && machine_->scene_name() != LANDING_SCENE) {
            // The stand-in for presence detection: each press is "arrived" or "left".
            const bool here = machine_->presence() == fun_core::presence::AT_MACHINE;
            RCLCPP_INFO(
              get_logger(), "Arrival button: %s", here ? "the person left" : "the person arrived");
            machine_->presence_input(
              here ? fun_core::presence::NOBODY : fun_core::presence::AT_MACHINE);
          }
        }));
    }
    for (int i = 0; i < cfg.num_sliders; i++) {
      subs_.push_back(create_subscription<AnalogReading>(
        "/teensy/slider_" + std::to_string(i), 10,
        [this, i](const AnalogReading & msg) {machine_->slider_input(i, msg.value);}));
    }
    for (int i = 0; i < cfg.num_halls; i++) {
      subs_.push_back(create_subscription<ButtonEvent>(
        "/teensy/hall_" + std::to_string(i), 10,
        [this, i](const ButtonEvent & msg) {machine_->hall_input(i, msg.pressed);}));
    }
    subs_.push_back(create_subscription<KeyEvent>(
      "/teensy/key", 50, [this](const KeyEvent & msg) {
        if (msg.key.size() == 1) {
          machine_->key_input(msg.key[0], msg.pressed);
        }
      }));
    subs_.push_back(create_subscription<Presence>(
      "/presence", 10, [this](const Presence & msg) {machine_->presence_input(msg.level);}));

    start_at_ = now_sec() + start_delay;
    tick_timer_ = create_wall_timer(20ms, [this] {tick();});
    RCLCPP_INFO(
      get_logger(), "Starting in %.1f s with scene \"%s\"; the spare button there starts \"%s\"",
      start_delay, LANDING_SCENE, start_scene.c_str());
    if (restart_hold_sec_ > 0.0) {
      RCLCPP_INFO(
        get_logger(), "Hold button %d for %.1f s to restart (pull, build, start over)",
        restart_button_, restart_hold_sec_);
    }
  }

  // HARDWARE

  double now_sec() override
  {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
  }

  rclcpp::Logger logger() override {return get_logger();}

  void play_clip(const std::string & clip_id, bool loop, std::function<void()> ended) override
  {
    if (!clip_client_->action_server_is_ready()) {
      RCLCPP_WARN(get_logger(), "clip_player is not running, skipping clip %s", clip_id.c_str());
      ended();
      return;
    }
    PlayClip::Goal goal;
    goal.clip_id = clip_id;
    goal.loop = loop;
    auto options = rclcpp_action::Client<PlayClip>::SendGoalOptions();
    options.goal_response_callback = [this, ended, clip_id](auto goal_handle) {
        if (!goal_handle) {
          RCLCPP_WARN(get_logger(), "clip_player refused clip %s, skipping it", clip_id.c_str());
          ended();
        }
      };

    // Completed, failed (missing file) or canceled: in every case the clip has ended.
    options.result_callback = [ended](const auto &) {ended();};
    clip_client_->async_send_goal(goal, options);
  }

  void stop_clip() override
  {
    clip_client_->async_cancel_all_goals();
  }

  void sound_loop(const std::string & clip_id, float volume) override
  {
    SoundLoop msg;
    msg.clip_id = clip_id;
    msg.volume = volume;
    loop_pub_->publish(msg);
  }

  void sound_effect(const std::string & clip_id) override
  {
    SoundEffect msg;
    msg.clip_id = clip_id;
    sfx_pub_->publish(msg);
  }

  void button_led(int led, int r, int g, int b) override
  {
    if (!valid(led, led_pubs_.size(), "button LED")) {
      return;
    }
    LedCommand msg;
    msg.r = byte(r);
    msg.g = byte(g);
    msg.b = byte(b);
    led_pubs_[led]->publish(msg);
  }

  void lamp(int id, int value, int period_ms) override
  {
    if (!valid(id, lamp_pubs_.size(), "lamp")) {
      return;
    }
    LampCommand msg;
    msg.value = byte(value);
    msg.period_ms = static_cast<uint16_t>(std::clamp(period_ms, 0, 60000));
    lamp_pubs_[id]->publish(msg);
  }

  void strip(int r, int g, int b, fun_core::StripMode mode, int chase_step_ms) override
  {
    StripCommand msg;
    msg.mode = mode == fun_core::StripMode::CHASE ? StripCommand::MODE_CHASE : StripCommand::MODE_SOLID;
    msg.r = byte(r);
    msg.g = byte(g);
    msg.b = byte(b);
    msg.step_ms = static_cast<uint16_t>(std::clamp(chase_step_ms, 0, 10000));
    strip_pub_->publish(msg);
  }

  void strip_range(int first, int count, int r, int g, int b) override
  {
    StripCommand msg;
    msg.mode = StripCommand::MODE_SOLID;
    msg.r = byte(r);
    msg.g = byte(g);
    msg.b = byte(b);
    msg.first = static_cast<uint16_t>(std::clamp(first, 0, 65535));
    msg.count = static_cast<uint16_t>(std::clamp(count, 1, 65535));
    strip_pub_->publish(msg);
  }


  void matrix_text(const std::string & text, int r, int g, int b, fun_core::MatrixLayout layout) override
  {
    MatrixCommand msg;
    msg.mode = MatrixCommand::MODE_TEXT;
    switch (layout) {
      case fun_core::MatrixLayout::FIT: msg.layout = MatrixCommand::LAYOUT_FIT; break;
      case fun_core::MatrixLayout::TAIL: msg.layout = MatrixCommand::LAYOUT_TAIL; break;
      case fun_core::MatrixLayout::SCROLL: msg.layout = MatrixCommand::LAYOUT_SCROLL; break;
    }
    msg.text = text;
    msg.r = byte(r);
    msg.g = byte(g);
    msg.b = byte(b);
    matrix_pub_->publish(msg);
  }


  void matrix_countdown(double seconds_left, int r, int g, int b) override
  {
    MatrixCommand msg;
    msg.mode = MatrixCommand::MODE_COUNTDOWN;
    msg.countdown_end = now() + rclcpp::Duration::from_seconds(seconds_left);
    msg.r = byte(r);
    msg.g = byte(g);
    msg.b = byte(b);
    matrix_pub_->publish(msg);
  }

  void matrix_bars(bool left, bool right, int r, int g, int b) override
  {
    MatrixCommand msg;
    msg.mode = MatrixCommand::MODE_BARS;
    msg.bar_left = left;
    msg.bar_right = right;
    msg.r = byte(r);
    msg.g = byte(g);
    msg.b = byte(b);
    matrix_pub_->publish(msg);
  }

  void matrix_pixels(const fun_core::PixelGrid & grid) override
  {
    MatrixCommand msg;
    msg.mode = MatrixCommand::MODE_PIXELS;
    msg.pixels_width = static_cast<uint16_t>(std::clamp(grid.width, 0, 65535));
    msg.pixels_height = static_cast<uint16_t>(std::clamp(grid.height, 0, 65535));
    msg.pixels = grid.rgb;
    msg.frame_sec = static_cast<float>(grid.frame_sec);
    matrix_pub_->publish(msg);
  }

  void matrix_off() override
  {
    MatrixCommand msg;
    msg.mode = MatrixCommand::MODE_OFF;
    matrix_pub_->publish(msg);
  }

  void screen_text(const std::string & text) override
  {
    ScreenText msg;
    msg.text = text;
    screen_text_pub_->publish(msg);
  }

  void magnet(fun_core::MagnetPower power) override
  {
    std_msgs::msg::UInt8 msg;
    const int64_t hold = get_parameter("magnet_hold_level").as_int();
    switch (power) {
      case fun_core::MagnetPower::OFF: msg.data = 0; break;
      case fun_core::MagnetPower::REST:
        msg.data = static_cast<uint8_t>(std::clamp<int64_t>(hold, 1, 255));
        break;
      case fun_core::MagnetPower::FULL: msg.data = 255; break;
    }
    magnet_pub_->publish(msg);
  }

  void motor(int id, int speed, int ms) override
  {
    if (valid(id, motor_pubs_.size(), "motor")) {
      motor_pubs_[id]->publish(timed_run(speed, ms));
    }
  }

  void actuator(int id, int speed, int ms) override
  {
    if (valid(id, act_pubs_.size(), "actuator")) {
      act_pubs_[id]->publish(timed_run(speed, ms));
    }
  }

  void solenoid(int ms) override
  {
    std_msgs::msg::UInt32 msg;
    msg.data = static_cast<uint32_t>(std::clamp(ms, 0, 500));
    solenoid_pub_->publish(msg);
  }

  void request_snapshot() override
  {
    snapshot_pub_->publish(std_msgs::msg::Empty());
  }

  void presence_detection(bool on) override
  {
    std_msgs::msg::Bool msg;
    msg.data = on;
    detect_pub_->publish(msg);
  }

private:
  // Every scene, by name. A new scene is added here.
  void add_scenes()
  {
    machine_->add_scene(LANDING_SCENE, [](fun_core::Machine & m) {return std::make_unique<fun_core::RebootScene>(m);});
    machine_->add_scene("intro", [](fun_core::Machine & m) {return std::make_unique<fun_core::IntroScene>(m);});
    machine_->add_scene("press_button", [](fun_core::Machine & m) {return std::make_unique<fun_core::PressButtonScene>(m);});
    machine_->add_scene("startup", [](fun_core::Machine & m) {return std::make_unique<fun_core::StartupScene>(m);});
    machine_->add_scene("big_problem", [](fun_core::Machine & m) {return std::make_unique<fun_core::BigProblemScene>(m);});
    machine_->add_scene("aughhh", [](fun_core::Machine & m) {return std::make_unique<fun_core::AughhhScene>(m);});
    machine_->add_scene("dollar_eater", [](fun_core::Machine & m) {return std::make_unique<fun_core::DollarEaterScene>(m);});
    machine_->add_scene("armed_button", [](fun_core::Machine & m) {return std::make_unique<fun_core::ArmedButtonScene>(m);});
    machine_->add_scene("punch", [](fun_core::Machine & m) {return std::make_unique<fun_core::PunchScene>(m);});
    machine_->add_scene("sliders", [](fun_core::Machine & m) {return std::make_unique<fun_core::SlidersScene>(m);});
    machine_->add_scene("sliders_chord", [](fun_core::Machine & m) {return std::make_unique<fun_core::SlidersChordScene>(m);});
    machine_->add_scene("reconciliation", [](fun_core::Machine & m) {return std::make_unique<fun_core::ReconciliationScene>(m);});
    machine_->add_scene("lil_jokes", [](fun_core::Machine & m) {return std::make_unique<fun_core::LilJokesScene>(m);});
    machine_->add_scene("loop", [](fun_core::Machine & m) {return std::make_unique<fun_core::LoopScene>(m);});
  }

  void tick()
  {
    if (restarting_) {
      if (now_sec() >= restart_at_) {
        RCLCPP_WARN(get_logger(), "Restart: stopping the brain (the launch stops with it)");
        rclcpp::shutdown();
      }
      return;
    }
    if (restart_hold_sec_ > 0.0 && restart_down_at_ >= 0.0 &&
      now_sec() - restart_down_at_ >= restart_hold_sec_)
    {
      begin_restart();
      return;
    }
    if (!started_) {
      if (now_sec() < start_at_) {
        return;
      }
      request_snapshot();  // the scenes start with every input known
      machine_->go_to(LANDING_SCENE);
      started_ = true;
    }
    machine_->tick();
  }

  // The restart button was held long enough. Show it (the button flashes red, the matrix says
  // so), make the machine safe and quiet, then stop the brain a moment later.
  void begin_restart()
  {
    RCLCPP_WARN(
      get_logger(), "Restart: button %d held %.1f s, restarting the show",
      restart_button_, restart_hold_sec_);
    restarting_ = true;
    restart_at_ = now_sec() + 1.5;  // long enough to see the red flash
    machine_->stop_motion();
    machine_->stop_clip();
    machine_->music_stop(0.0);  // now: the Machine does not tick any more, so no fade
    machine_->button_leds_off();
    machine_->button_led(restart_button_, 255, 0, 0);
    machine_->matrix_text_fit("RESTART");
  }

  bool valid(int id, size_t count, const char * what)
  {
    if (id < 0 || static_cast<size_t>(id) >= count) {
      RCLCPP_WARN(get_logger(), "No %s with ID %d", what, id);
      return false;
    }
    return true;
  }

  static uint8_t byte(int v) {return static_cast<uint8_t>(std::clamp(v, 0, 255));}

  static TimedRun timed_run(int speed, int ms)
  {
    TimedRun msg;
    msg.speed = static_cast<int16_t>(std::clamp(speed, -255, 255));
    msg.duration_ms = static_cast<uint32_t>(std::clamp(ms, 0, 10000));
    return msg;
  }

  std::unique_ptr<fun_core::Machine> machine_;
  static constexpr const char * LANDING_SCENE = "reboot";
  bool started_ = false;
  int arrival_button_ = -1;
  double start_at_ = 0.0;
  int restart_button_ = -1;
  double restart_hold_sec_ = 0.0;
  double restart_down_at_ = -1.0;  // when the restart button went down; -1 = it is up
  bool restarting_ = false;
  double restart_at_ = 0.0;

  std::vector<rclcpp::SubscriptionBase::SharedPtr> subs_;
  std::vector<rclcpp::Publisher<LedCommand>::SharedPtr> led_pubs_;
  std::vector<rclcpp::Publisher<LampCommand>::SharedPtr> lamp_pubs_;
  std::vector<rclcpp::Publisher<TimedRun>::SharedPtr> motor_pubs_;
  std::vector<rclcpp::Publisher<TimedRun>::SharedPtr> act_pubs_;
  rclcpp::Publisher<StripCommand>::SharedPtr strip_pub_;
  rclcpp::Publisher<std_msgs::msg::UInt8>::SharedPtr magnet_pub_;
  rclcpp::Publisher<std_msgs::msg::UInt32>::SharedPtr solenoid_pub_;
  rclcpp::Publisher<std_msgs::msg::Empty>::SharedPtr snapshot_pub_;
  rclcpp::Publisher<SoundLoop>::SharedPtr loop_pub_;
  rclcpp::Publisher<SoundEffect>::SharedPtr sfx_pub_;
  rclcpp::Publisher<MatrixCommand>::SharedPtr matrix_pub_;
  rclcpp::Publisher<std_msgs::msg::Bool>::SharedPtr detect_pub_;
  rclcpp::Publisher<ScreenText>::SharedPtr screen_text_pub_;
  rclcpp_action::Client<PlayClip>::SharedPtr clip_client_;
  rclcpp::TimerBase::SharedPtr tick_timer_;
};

int main(int argc, char * argv[])
{
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<Brain>());
  rclcpp::shutdown();
  return 0;
}
