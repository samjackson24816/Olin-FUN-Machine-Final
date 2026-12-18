#include "fun_core/scenes/reboot_scene.hpp"

#include "rclcpp/logging.hpp"

namespace fun_core
{

namespace
{
const int SPARE_LEVEL = 40;  // the spare button's white glow
}  // namespace

RebootScene::RebootScene(Machine & machine)
: Scene(machine)
{
}

void RebootScene::enter()
{
  m_.stop_clip();
  m_.button_leds_off();
  for (int i = 0; i < lamp::COUNT; i++) {
    m_.lamp(i, 0);
  }
  m_.strip(0, 0, 0);
  m_.countdown_clear();
  show_levers();
  m_.button_led(btn::SPARE, SPARE_LEVEL, SPARE_LEVEL, SPARE_LEVEL);
  RCLCPP_INFO(m_.logger(), "Reboot: waiting. Press the spare button to start the show");
}

void RebootScene::on_button(int id, bool pressed)
{
  if (id != btn::SPARE) {
    return;
  }
  if (pressed) {
    spare_down_ = true;
  } else if (spare_down_) {
    RCLCPP_INFO(m_.logger(), "Reboot: spare button pressed, starting the show");
    m_.button_led(btn::SPARE, 0, 0, 0);
    m_.matrix_off();
    m_.go_to("intro");
  }
}

void RebootScene::on_hall(int /*id*/, bool /*sees_magnet*/)
{
  show_levers();
}

void RebootScene::show_levers()
{
  // No reading yet counts as not in place.
  m_.matrix_bars(
    m_.hall(hall::DROP_LEVER).value_or(false), m_.hall(hall::PUNCH_LEVER).value_or(false));
}

}  // namespace fun_core
