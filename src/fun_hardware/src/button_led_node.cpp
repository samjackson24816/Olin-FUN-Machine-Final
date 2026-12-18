// button_led_node: drives the four button NeoPixels from Pi GPIO21 (rpi_ws281x).
// Topics /button_leds/led_0 .. led_3. Needs root, so the launch file starts it through sudo.

#include <sys/prctl.h>

#include <csignal>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <ws2811.h>

#include "fun_interfaces/msg/led_command.hpp"
#include "rclcpp/rclcpp.hpp"

using fun_interfaces::msg::LedCommand;

const int NUM_LEDS = 4;
const int GPIO = 21;

class ButtonLedNode : public rclcpp::Node
{
public:
  ButtonLedNode()
  : Node("button_leds")
  {
    strip_.freq = WS2811_TARGET_FREQ;  // 800 kHz
    strip_.dmanum = 10;                // a DMA channel that is free on the Pi
    auto & channel = strip_.channel[0];
    channel.gpionum = GPIO;
    channel.count = NUM_LEDS;
    channel.brightness = 255;
    channel.strip_type = WS2811_STRIP_RGB;  // checked on the hardware: these LEDs are RGB
    const ws2811_return_t result = ws2811_init(&strip_);
    if (result != WS2811_SUCCESS) {
      throw std::runtime_error(std::string("ws2811_init failed: ") +
        ws2811_get_return_t_str(result) + " (the node must run as root)");
    }

    for (int i = 0; i < NUM_LEDS; i++) {
      subs_.push_back(create_subscription<LedCommand>(
        "~/led_" + std::to_string(i), 10, [this, i](const LedCommand & cmd) {

          // The library wants 0x00RRGGBB. NeoPixels can only be updated all together
          strip_.channel[0].leds[i] = (cmd.r << 16) | (cmd.g << 8) | cmd.b;
          ws2811_render(&strip_);
        }));
    }
    ws2811_render(&strip_);  // all off
    RCLCPP_INFO(get_logger(), "Button LEDs on GPIO%d", GPIO);
  }

  ~ButtonLedNode() override
  {
    // Leave the LEDs off, or they keep their last color
    for (int i = 0; i < NUM_LEDS; i++) {
      strip_.channel[0].leds[i] = 0;
    }
    ws2811_render(&strip_);
    ws2811_wait(&strip_);
    ws2811_fini(&strip_);
  }

private:
  ws2811_t strip_{};
  std::vector<rclcpp::Subscription<LedCommand>::SharedPtr> subs_;
};

int main(int argc, char ** argv)
{
  // Started through sudo, so the show (not root) can't stop this node itself. The kernel sends
  prctl(PR_SET_PDEATHSIG, SIGTERM);
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<ButtonLedNode>());
  rclcpp::shutdown();
  return 0;
}
