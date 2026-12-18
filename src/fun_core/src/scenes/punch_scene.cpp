#include "fun_core/scenes/punch_scene.hpp"

#include <random>

#include "fun_core/scene_logic.hpp"
#include "rclcpp/logging.hpp"

namespace fun_core
{

namespace
{
const char * GUT = "pu_lever_on_right";           // "My gut is saying the big lever on the right..."
const char * IDLE = "pu_idle";
const char * HAH = "pu_did_it_get_you";           // "HAH! Did it get you? Really?"
const char * DOESNT_MATTER = "pu_doesnt_matter";  // "Actually doesn't really matter"
const char * RAMBLES[] = {"pu_ramble_short", "pu_ramble_long"};  // "I mean if I were trying..."
const char * NEXT_SCENE = "sliders_chord";

const double PUNCH_DELAY_SEC = 0.3;  // lever pulled -> punch forward this much later
const int RELEASE_SPEED = 255;       // punch forward
const int RELEASE_MS = 1200;
const int BACK_SPEED = 255;          // punch back, once the lever is back
const int BACK_MS = 1300;
const double IDLE_MIN_SEC = 4.0;     // idle animation between rambles
const double IDLE_MAX_SEC = 7.0;
const double HAH_DELAY_SEC = 1.0;    // lever pulled -> "HAH!" this much later
const double BUTTONS_SEC = 1.0;      // yes/no buttons lit this long
const double GIVE_UP_SEC = 90.0;     // no pull by then: go on anyway
}  // namespace

PunchScene::PunchScene(Machine & machine)
: Scene(machine), steps_(machine)
{
}

void PunchScene::enter()
{
  steps_.run({play(GUT)}, [this] {release();});
  give_up_timer_ = m_.after(GIVE_UP_SEC, [this] {
      RCLCPP_WARN(m_.logger(), "The Punch: no lever pull after %.0f s, going on", GIVE_UP_SEC);
      pulled();
    });
}

void PunchScene::exit()
{
  m_.button_led(btn::YES, 0, 0, 0);
  m_.button_led(btn::NO, 0, 0, 0);
}

void PunchScene::release()
{
  RCLCPP_INFO(m_.logger(), "The Punch: waiting for a pull");
  waiting_ = true;
  if (m_.hall(hall::PUNCH_LEVER) == false) {
    RCLCPP_INFO(m_.logger(), "The Punch: the lever is already pulled");
    lever_out_ = true;
    pulled();
    return;
  }
  ramble();
}

void PunchScene::idle()
{
  m_.play(IDLE, nullptr, true);
  std::uniform_real_distribution<double> pause(IDLE_MIN_SEC, IDLE_MAX_SEC);
  m_.cancel(ramble_timer_);
  ramble_timer_ = m_.after(pause(m_.rng()), [this] {ramble();});
}

void PunchScene::ramble()
{
  last_ramble_ = pick_other(2, last_ramble_, m_.rng());
  m_.play(RAMBLES[last_ramble_], [this] {idle();});
}

void PunchScene::on_hall(int id, bool sees_magnet)
{
  if (id != hall::PUNCH_LEVER) {
    return;
  }
  if (sees_magnet) {
    if (lever_out_) {
      lever_out_ = false;
      retract();
    }
    return;
  }
  if (waiting_) {
    RCLCPP_INFO(m_.logger(), "The Punch: lever pulled");
    lever_out_ = true;
    pulled();
  }
}

void PunchScene::pulled()
{
  if (lever_out_) {
    punch_timer_ = m_.after(PUNCH_DELAY_SEC, [this] {
        RCLCPP_INFO(m_.logger(), "The Punch: punch!");
        m_.actuator(actuator::PUNCH, RELEASE_SPEED, RELEASE_MS);
      });
  }
  waiting_ = false;
  m_.cancel(give_up_timer_);
  m_.cancel(ramble_timer_);
  steps_.cancel();
  m_.play(IDLE, nullptr, true);  // cuts off the rambling
  steps_.run({
    wait(HAH_DELAY_SEC),
    play(HAH),
    call([this] {
      m_.button_led(btn::YES, 0, 255, 0);
      m_.button_led(btn::NO, 255, 0, 0);
    }),
    wait(BUTTONS_SEC),
    call([this] {
      m_.button_led(btn::YES, 0, 0, 0);
      m_.button_led(btn::NO, 0, 0, 0);
    }),
    play(DOESNT_MATTER),
  }, [this] {
      lines_done_ = true;
      maybe_leave();
    });
}

void PunchScene::retract()
{
  RCLCPP_INFO(m_.logger(), "The Punch: the lever is back, the punch goes back");
  m_.cancel(punch_timer_);  // back before the punch even started: it does not go out
  m_.actuator(actuator::PUNCH, -BACK_SPEED, BACK_MS);
  retracting_ = true;
  m_.after(BACK_MS / 1000.0, [this] {
      retracting_ = false;
      maybe_leave();
    });
}

void PunchScene::maybe_leave()
{
  if (!lines_done_ || retracting_) {
    return;
  }
  if (lever_out_) {  // wait for the lever to be put back
    RCLCPP_INFO(m_.logger(), "The Punch: waiting for the lever to be put back");
    m_.play(IDLE, nullptr, true);
    return;
  }
  m_.go_to(NEXT_SCENE);
}

}  // namespace fun_core
