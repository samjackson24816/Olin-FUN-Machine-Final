#include "fun_core/scenes/intro_scene.hpp"

#include <random>
#include <vector>

#include "fun_core/scene_logic.hpp"
#include "rclcpp/logging.hpp"

namespace fun_core
{

namespace
{
const std::vector<const char *> IDLE_LINES = {
  "intro_idle_hello", "intro_idle_hum", "intro_idle_pop", "intro_idle_whistle"};
const std::vector<const char *> CALL_OUTS = {
  "intro_call_hey_you", "intro_call_detected", "intro_call_help_me"};

const int IDLE_LAMP = 40;         // big red button with nobody nearby (0..255)
const int NEARBY_LAMP = 180;      // someone nearby: the top of each pulse...
const int NEARBY_LAMP_MS = 2000;  // ...this long
const int NEARBY_LIGHTS = 20;     // white strip with someone nearby
const double IDLE_MIN_SEC = 8.0;  // pause between idle lines
const double IDLE_MAX_SEC = 15.0;
const double CALL_MIN_SEC = 3.0;  // pause between call-outs
const double CALL_MAX_SEC = 5.0;
}  // namespace

IntroScene::IntroScene(Machine & machine)
: Scene(machine)
{
}

void IntroScene::enter()
{
  m_.stop_clip();
  m_.countdown_clear();
  m_.matrix_off();
  m_.button_leds_off();
  m_.lamp(lamp::START, 0);
  level_ = m_.presence();
  if (level_ == presence::AT_MACHINE) {
    RCLCPP_INFO(m_.logger(), "Intro: someone is already at the machine");
    m_.go_to("press_button");
    return;
  }
  show_level();
  if (level_ == presence::NEARBY) {
    play_next();
  } else {
    schedule_next();
  }
}

void IntroScene::on_button(int id, bool pressed)
{
  if (id == btn::BIG_RED && pressed) {
    RCLCPP_INFO(m_.logger(), "Intro: the big red button was pressed");
    m_.go_to("startup");
  }
}

void IntroScene::on_presence(int level)
{
  if (level == level_) {
    return;
  }
  RCLCPP_INFO(m_.logger(), "Intro: presence %d -> %d", level_, level);
  const int before = level_;
  level_ = level;
  if (level_ == presence::AT_MACHINE) {
    m_.go_to("press_button");
    return;
  }
  show_level();
  if (level_ == presence::NEARBY && before == presence::NOBODY) {
    play_next();  // a call-out at once, even over an idle line
  } else if (!m_.line_playing()) {
    schedule_next();
  } else {
    m_.cancel(line_timer_);  // the playing line schedules the next one when it ends
  }
}

void IntroScene::show_level()
{
  if (level_ == presence::NEARBY) {
    m_.lamp(lamp::BIG_RED, NEARBY_LAMP, NEARBY_LAMP_MS);
    m_.strip(NEARBY_LIGHTS, NEARBY_LIGHTS, NEARBY_LIGHTS);
  } else {
    m_.lamp(lamp::BIG_RED, IDLE_LAMP);
    m_.strip(0, 0, 0);
  }
}

void IntroScene::schedule_next()
{
  m_.cancel(line_timer_);
  double pause = 0.0;
  if (level_ == presence::NEARBY) {
    pause = std::uniform_real_distribution<double>(CALL_MIN_SEC, CALL_MAX_SEC)(m_.rng());
  } else {
    pause = std::uniform_real_distribution<double>(IDLE_MIN_SEC, IDLE_MAX_SEC)(m_.rng());
  }
  line_timer_ = m_.after(pause, [this] {play_next();});
}

void IntroScene::play_next()
{
  m_.cancel(line_timer_);
  // A random line for the level, never the same one twice in a row.
  if (level_ == presence::NEARBY) {
    last_call_ = pick_other(CALL_OUTS.size(), last_call_, m_.rng());
    m_.play(CALL_OUTS[last_call_], [this] {schedule_next();});
  } else {
    last_idle_ = pick_other(IDLE_LINES.size(), last_idle_, m_.rng());
    m_.play(IDLE_LINES[last_idle_], [this] {schedule_next();});
  }
}

}  // namespace fun_core
