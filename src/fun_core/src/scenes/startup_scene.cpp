#include "fun_core/scenes/startup_scene.hpp"

namespace fun_core
{

namespace
{
const double ALARM_SEC = 6.0;         // how long the alarm and the flashing last
const double FLASH_PERIOD_SEC = 0.3;  // the strip switches on/off this often
const int MARBLE_PULSES = 3;
const int MARBLE_PULSE_MS = 150;
const double MARBLE_GAP_SEC = 0.5;
const double COUNTDOWN_SEC = 600.0;   // 10 minutes
const int LIGHTS = 180;               // white strip once the alarm is over
}  // namespace

StartupScene::StartupScene(Machine & machine)
: Scene(machine)
{
}

void StartupScene::enter()
{
  m_.lamp(lamp::BIG_RED, 0);
  m_.button_leds_off();
  m_.play("startup_alarm", nullptr, true);
  flash();
  for (int i = 0; i < MARBLE_PULSES; i++) {
    m_.after(i * MARBLE_GAP_SEC, [this] {m_.solenoid(MARBLE_PULSE_MS);});
  }
  m_.countdown_clear();
  m_.countdown_start(COUNTDOWN_SEC);  // also puts it on the matrix
  m_.after(ALARM_SEC, [this] {end_alarm();});
}

void StartupScene::flash()
{
  flash_on_ = !flash_on_;
  m_.strip(flash_on_ ? 255 : 0, 0, 0);
  flash_timer_ = m_.after(FLASH_PERIOD_SEC, [this] {flash();});
}

void StartupScene::end_alarm()
{
  m_.cancel(flash_timer_);
  m_.strip(LIGHTS, LIGHTS, LIGHTS);
  // "Oh hooray! You actually did it?!" replaces the alarm; the power-on sound plays on top.
  m_.play("startup_thanks", [this] {m_.go_to("big_problem");});
  m_.sound_effect("sfx_power_on");
}

}  // namespace fun_core
