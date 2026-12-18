// teensy_node: translates between ROS topics and the Teensy's serial lines
// (docs/pi-teensy-protocol.md). It has no show logic of its own.

#include <algorithm>
#include <chrono>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "fun_hardware/serial_port.hpp"
// errors are fixed by the ROS build process which makes these types
#include "fun_interfaces/msg/analog_reading.hpp"
#include "fun_interfaces/msg/button_event.hpp"
#include "fun_interfaces/msg/key_event.hpp"
#include "fun_interfaces/msg/lamp_command.hpp"
#include "fun_interfaces/msg/strip_command.hpp"
#include "fun_interfaces/msg/timed_run.hpp"
#include "rclcpp/rclcpp.hpp"
#include "std_msgs/msg/empty.hpp"
#include "std_msgs/msg/u_int32.hpp"
#include "std_msgs/msg/u_int8.hpp"

using namespace std::chrono_literals;
using fun_interfaces::msg::AnalogReading;
using fun_interfaces::msg::ButtonEvent;
using fun_interfaces::msg::KeyEvent;
using fun_interfaces::msg::LampCommand;
using fun_interfaces::msg::StripCommand;
using fun_interfaces::msg::TimedRun;

// Must match the firmware (teensy.ino and pins.h).
constexpr int PROTOCOL_VERSION = 8;
constexpr int NUM_BUTTONS = 8;
constexpr int NUM_SLIDERS = 3;
constexpr int NUM_HALLS = 2;
constexpr int NUM_LAMPS = 2;
constexpr int NUM_ACTUATORS = 2;

class TeensyNode : public rclcpp::Node
{
public:
  TeensyNode()
  : Node("teensy")
  {
    port_ = declare_parameter<std::string>("port", "/dev/ttyACM0");

    // Inputs: one topic per button, slider and hall sensor. All keys share one topic.
    for (int i = 0; i < NUM_BUTTONS; i++) {
      btn_pubs_.push_back(create_publisher<ButtonEvent>("~/btn_" + std::to_string(i), 10));
    }
    for (int i = 0; i < NUM_SLIDERS; i++) {
      slider_pubs_.push_back(create_publisher<AnalogReading>("~/slider_" + std::to_string(i), 10));
    }
    for (int i = 0; i < NUM_HALLS; i++) {
      hall_pubs_.push_back(create_publisher<ButtonEvent>("~/hall_" + std::to_string(i), 10));
    }
    key_pub_ = create_publisher<KeyEvent>("~/key", 50);

    // Lamps, strip and magnet are saved states: they are resent whenever the Teensy (re)connects.
    for (int i = 0; i < NUM_LAMPS; i++) {
      subs_.push_back(create_subscription<LampCommand>(
        "~/lamp_" + std::to_string(i), 10, [this, i](const LampCommand & cmd) {set_lamp(i, cmd);}));
    }
    subs_.push_back(create_subscription<StripCommand>(
      "~/strip", 10, [this](const StripCommand & cmd) {set_strip(cmd);}));
    subs_.push_back(create_subscription<std_msgs::msg::UInt8>(
      "~/magnet", 10, [this](const std_msgs::msg::UInt8 & cmd) {
        set_state("MAGNET", "MAGNET " + std::to_string(cmd.data));
      }));

    // Motor, actuators and solenoid are one-time actions: sent once, never resent.
    subs_.push_back(create_subscription<TimedRun>(
      "~/motor_0", 10, [this](const TimedRun & cmd) {send(timed_run("MOTOR", 0, cmd));}));
    for (int i = 0; i < NUM_ACTUATORS; i++) {
      subs_.push_back(create_subscription<TimedRun>(
        "~/act_" + std::to_string(i), 10, [this, i](const TimedRun & cmd) {
          send(timed_run("ACT", i, cmd));
        }));
    }
    subs_.push_back(create_subscription<std_msgs::msg::UInt32>(
      "~/solenoid", 10, [this](const std_msgs::msg::UInt32 & cmd) {
        send("SOLENOID " + std::to_string(cmd.data));
      }));

    subs_.push_back(create_subscription<std_msgs::msg::Empty>(
      "~/snapshot", 10, [this](const std_msgs::msg::Empty &) {send("SNAPSHOT");}));
    subs_.push_back(create_subscription<std_msgs::msg::Empty>(
      "~/stop", 10, [this](const std_msgs::msg::Empty &) {stop();}));

    poll_timer_ = create_wall_timer(10ms, [this] {poll_serial();});
    RCLCPP_INFO(get_logger(), "Teensy on %s", port_.c_str());
  }

private:
  static std::string rgb(int r, int g, int b)
  {
    return std::to_string(r) + " " + std::to_string(g) + " " + std::to_string(b);
  }

  static std::string timed_run(const std::string & command, int id, const TimedRun & run)
  {
    return command + " " + std::to_string(id) + " " + std::to_string(run.speed) + " " +
           std::to_string(run.duration_ms);
  }


  // Steady and pulsing share one saved state per lamp, so only the newest is resent.
  void set_lamp(int id, const LampCommand & cmd)
  {
    const std::string name = "LAMP " + std::to_string(id);
    if (cmd.period_ms == 0) {
      set_state(name, name + " " + std::to_string(cmd.value));
    } else if (cmd.period_ms >= 100 && cmd.period_ms <= 60000) {
      set_state(name, "LAMPPULSE " + std::to_string(id) + " " + std::to_string(cmd.value) + " " +
        std::to_string(cmd.period_ms));
    } else {
      RCLCPP_WARN(get_logger(), "Lamp %d: period_ms must be 0 or 100..60000, got %d. Ignored.",
        id, static_cast<int>(cmd.period_ms));
    }
  }

  

  void set_strip(const StripCommand & cmd)
  {
    std::string line;
    if (cmd.mode == StripCommand::MODE_CHASE) {
      line = "STRIP CHASE " + rgb(cmd.r, cmd.g, cmd.b);
      if (cmd.step_ms > 0) {  // 0: the Teensy's default step
        line += " " + std::to_string(std::clamp<int>(cmd.step_ms, 10, 10000));
      }
    } else if (cmd.count > 0) {
      const int last = cmd.first + cmd.count - 1;
      line = "STRIPRANGE " + std::to_string(cmd.first) + " " + std::to_string(last) + " " +
        rgb(cmd.r, cmd.g, cmd.b);
    } else {
      line = "STRIP " + rgb(cmd.r, cmd.g, cmd.b);
    }
    set_state("STRIP", line);
  }

  


  // Everything off, and "off" becomes the saved state of every output, so a reconnect
  // doesn't turn the old settings back on.
  void stop()
  {
    send("STOP");
    for (int i = 0; i < NUM_LAMPS; i++) {
      const std::string name = "LAMP " + std::to_string(i);
      state_[name] = name + " 0";
    }
    state_["STRIP"] = "STRIP 0 0 0";
    state_["MAGNET"] = "MAGNET 0";
  }




  void set_state(const std::string & output, const std::string & line)
  {
    state_[output] = line;
    send(line);
  }

  


  // The Teensy forgets everything when it restarts: resend the saved states, then ask for
  // every input.
  void resync()
  {
    for (const auto & [output, line] : state_) {
      send(line);
    }
    send("SNAPSHOT");
  }

  


  void send(const std::string & line)
  {
    if (!serial_.write_line(line)) {
      RCLCPP_WARN(get_logger(), "Teensy not connected, could not send: %s", line.c_str());
    }
  }

  


  // Read new lines, or try to connect once per second while disconnected.
  void poll_serial()
  {
    if (serial_.is_open()) {
      for (const std::string & line : serial_.read_lines()) {
        handle_line(line);
      }
      if (!serial_.is_open()) {
        RCLCPP_ERROR(get_logger(), "Teensy disconnected");
      }
      return;
    }

    const auto now = std::chrono::steady_clock::now();
    if (now - last_connect_try_ < 1s) {
      return;
    }
    last_connect_try_ = now;
    if (serial_.open(port_)) {
      // Opening the port doesn't restart the Teensy, so its READY may be long gone: resync now.
      RCLCPP_INFO(get_logger(), "Connected to %s", port_.c_str());
      resync();
    } else {
      RCLCPP_WARN_THROTTLE(get_logger(), *get_clock(), 5000, "Waiting for Teensy on %s ...",
        port_.c_str());
    }
  }
  



  void handle_line(const std::string & line)
  {
    std::istringstream in(line);
    std::string kind;
    in >> kind;

    if (kind == "KEY") {
      std::string key;
      int value = -1;
      in >> key >> value;
      if (key.size() == 1 && std::string("0123456789abcdef").find(key) != std::string::npos &&
        (value == 0 || value == 1))
      {
        KeyEvent event;
        event.stamp = now();
        event.key = key;
        event.pressed = value == 1;
        key_pub_->publish(event);
        RCLCPP_INFO(get_logger(), "Key %s %s", key.c_str(), event.pressed ? "PRESSED" : "released");
        return;
      }
    }

    int id = -1;
    int value = -1;
    in >> id >> value;
    const bool on_off = value == 0 || value == 1;

    if (kind == "BTN" && valid(id, NUM_BUTTONS) && on_off) {
      ButtonEvent event;
      event.stamp = now();
      event.pressed = value == 1;
      btn_pubs_[id]->publish(event);
      RCLCPP_INFO(get_logger(), "Button %d %s", id, event.pressed ? "PRESSED" : "released");
    } else if (kind == "HALL" && valid(id, NUM_HALLS) && on_off) {
      ButtonEvent event;
      event.stamp = now();
      event.pressed = value == 1;  // the sensor sees its magnet: lever in place
      hall_pubs_[id]->publish(event);
      RCLCPP_INFO(get_logger(), "Hall %d %s", id, event.pressed ? "lever IN" : "lever out");
    } else if (kind == "SLIDER" && valid(id, NUM_SLIDERS) && value >= 0 && value <= 1023) {
      AnalogReading reading;
      reading.stamp = now();
      reading.value = static_cast<uint16_t>(value);
      slider_pubs_[id]->publish(reading);
      RCLCPP_DEBUG(get_logger(), "Slider %d = %d", id, value);
    } else if (kind == "READY") {
      RCLCPP_INFO(get_logger(), "Teensy: %s", line.c_str());
      if (id != PROTOCOL_VERSION) {
        RCLCPP_ERROR(get_logger(), "Teensy speaks protocol %d, this node %d: flash the Teensy.",
          id, PROTOCOL_VERSION);
      }
      resync();
    } else if (kind == "OK" || kind == "PONG") {
      RCLCPP_INFO(get_logger(), "Teensy: %s", line.c_str());
    } else {
      RCLCPP_WARN(get_logger(), "Teensy: %s", line.c_str());  // ERR, or a line we don't know
    }
  }

  static bool valid(int id, int count) {return id >= 0 && id < count;}

  std::string port_;
  fun_hardware::SerialPort serial_;
  std::chrono::steady_clock::time_point last_connect_try_{};
  std::map<std::string, std::string> state_;  // output name -> last command line

  std::vector<rclcpp::Publisher<ButtonEvent>::SharedPtr> btn_pubs_;
  std::vector<rclcpp::Publisher<AnalogReading>::SharedPtr> slider_pubs_;
  std::vector<rclcpp::Publisher<ButtonEvent>::SharedPtr> hall_pubs_;
  rclcpp::Publisher<KeyEvent>::SharedPtr key_pub_;
  std::vector<rclcpp::SubscriptionBase::SharedPtr> subs_;
  rclcpp::TimerBase::SharedPtr poll_timer_;
};

int main(int argc, char * argv[])
{
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<TeensyNode>());
  rclcpp::shutdown();
  return 0;
}
