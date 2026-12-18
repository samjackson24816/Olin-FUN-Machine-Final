#include "fun_core/scenes/press_button_scene.hpp"

#include <random>
#include <vector>

#include "fun_core/scene_logic.hpp"
#include "rclcpp/logging.hpp"

namespace fun_core
{

namespace
{
const std::vector<const char *> NUDGES = {
  "pb_nudge_just_click", "pb_nudge_right_there", "pb_nudge_click_click",
  "pb_nudge_calling_name", "pb_nudge_cant_miss"};

const int LAMP_LEVEL = 255;        // big red button at the top of each pulse...
const int LAMP_PERIOD_MS = 2000;   // ...one pulse
const double LINE_GAP_SEC = 0.5;   // between the opening lines
const double NUDGE_MIN_SEC = 2.5;  // pause before a nudge
const double NUDGE_MAX_SEC = 3.5;
const double LEAVE_SEC = 3.0;      // still gone this long after "don't back away": "intro"
}  // namespace

PressButtonScene::PressButtonScene(Machine & machine)
: Scene(machine), steps_(machine)
{
}

void PressButtonScene::enter()
{
  m_.countdown_clear();
  m_.matrix_off();
  m_.strip(0, 0, 0);
  m_.button_leds_off();
  m_.lamp(lamp::BIG_RED, LAMP_LEVEL, LAMP_PERIOD_MS);
  was_at_machine_ = m_.presence() == presence::AT_MACHINE;
  start_opening();
}

void PressButtonScene::start_opening()
{
  steps_.run({
    play("pb_help_power"),
    wait(LINE_GAP_SEC),
    play("pb_press_red"),
    wait(LINE_GAP_SEC),
    play("pb_do_not_press"),
  }, [this] {schedule_nudge();});
}

void PressButtonScene::on_button(int id, bool pressed)
{
  if (id == btn::BIG_RED && pressed) {
    RCLCPP_INFO(m_.logger(), "Press the Button: the big red button was pressed");
    m_.strip(255, 0, 0);  // red, like the button (Startup's flashing carries it on)
    m_.go_to("startup");
  }
}

void PressButtonScene::on_presence(int level)
{
  const bool at_machine = level == presence::AT_MACHINE;
  if (was_at_machine_ && !at_machine && !leaving_) {
    RCLCPP_INFO(m_.logger(), "Press the Button: the person walked away");
    leaving_ = true;
    steps_.cancel();
    m_.cancel(nudge_timer_);
    m_.play("pb_dont_leave", [this] {after_dont_leave();});
  } else if (at_machine && leave_timer_ >= 0) {
    // Back during the wait (during the line, after_dont_leave() sees it)
    RCLCPP_INFO(m_.logger(), "Press the Button: the person came back");
    m_.cancel(leave_timer_);
    leave_timer_ = -1;
    leaving_ = false;
    start_opening();
  }
  was_at_machine_ = at_machine;
}

void PressButtonScene::after_dont_leave()
{
  if (m_.presence() == presence::AT_MACHINE) {
    leaving_ = false;
    start_opening();
    return;
  }
  leave_timer_ = m_.after(LEAVE_SEC, [this] {
      RCLCPP_INFO(m_.logger(), "Press the Button: the person is gone, back to intro");
      m_.go_to("intro");
    });
}

void PressButtonScene::schedule_nudge()
{
  m_.cancel(nudge_timer_);
  std::uniform_real_distribution<double> pause(NUDGE_MIN_SEC, NUDGE_MAX_SEC);
  nudge_timer_ = m_.after(pause(m_.rng()), [this] {play_nudge();});
}

void PressButtonScene::play_nudge()
{
  // Never the same nudge twice in a row.
  last_nudge_ = pick_other(NUDGES.size(), last_nudge_, m_.rng());
  m_.play(NUDGES[last_nudge_], [this] {schedule_nudge();});
}

}  // namespace fun_core
