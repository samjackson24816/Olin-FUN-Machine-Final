#include "fun_core/scenes/aughhh_scene.hpp"

#include <random>

#include "fun_core/scene_logic.hpp"
#include "rclcpp/logging.hpp"

namespace fun_core
{

namespace
{
const char * PUT_BACK = "ah_put_it_back";  // "AUGHHH Put it back! Put it back! Put it back!"
const char * IDLE = "ah_idle";             // looping pain animation
const char * THANKS = "ah_thanks";         // "Oh, thank goodness."
const char * FORGET = "ah_forget";         // "Forget about the lever"
const char * NUDGES[] = {"ah_nudge_why", "ah_nudge_put_back_on"};  // "Ah why'd you do that?!", "put it back on"
const char * NEXT_SCENE = "dollar_eater";

const double NUDGE_MIN_SEC = 2.5;    // idle line this long after the last line ended
const double NUDGE_MAX_SEC = 3.5;
const double GIVE_UP_MIN_SEC = 30.0;  // no lever by then (from the scene start): give up
const double GIVE_UP_MAX_SEC = 40.0;
}  // namespace

AughhhScene::AughhhScene(Machine & machine)
: Scene(machine), steps_(machine)
{
}

void AughhhScene::enter()
{
  m_.keep_strip();  // the lights stay on from the Startup
  m_.keep_lever_off();  // A Big Problem's sparks and lever watch go on here
  m_.magnet(MagnetPower::OFF);
  lever_away_ = !m_.hall(hall::DROP_LEVER).value_or(true);
  steps_.run({play(PUT_BACK)}, [this] {idle();});

  std::uniform_real_distribution<double> patience(GIVE_UP_MIN_SEC, GIVE_UP_MAX_SEC);
  m_.after(patience(m_.rng()), [this] {
      if (!finished_) {
        RCLCPP_INFO(m_.logger(), "AUGHHH: no lever, giving up on it");
        finish(FORGET);
      }
    });
}

void AughhhScene::on_lever_back()
{
  // The Machine has stopped the sparks, set the magnet to FULL and played the reattached sound
  if (!finished_) {
    RCLCPP_INFO(m_.logger(), "AUGHHH: the lever is back on");
    finish(THANKS);
  }
}

void AughhhScene::on_hall(int id, bool sees_magnet)
{
  // Only when started on its own: the lever seen away, then back, counts as put back.
  if (id != hall::DROP_LEVER || m_.lever_off_active() || finished_) {
    return;
  }
  if (!sees_magnet) {
    lever_away_ = true;
  } else if (lever_away_) {
    m_.magnet(MagnetPower::FULL);
    on_lever_back();
  }
}

void AughhhScene::idle()
{
  m_.play(IDLE, nullptr, true);
  m_.cancel(nudge_timer_);
  std::uniform_real_distribution<double> pause(NUDGE_MIN_SEC, NUDGE_MAX_SEC);
  nudge_timer_ = m_.after(pause(m_.rng()), [this] {play_nudge();});
}

void AughhhScene::play_nudge()
{
  last_nudge_ = pick_other(2, last_nudge_, m_.rng());  // never the same line twice in a row
  m_.play(NUDGES[last_nudge_], [this] {idle();});
}

void AughhhScene::finish(const char * line)
{
  // The magnet stays as it is (FULL if the lever is back); the next scene sets it to rest.
  finished_ = true;
  steps_.cancel();
  m_.cancel(nudge_timer_);
  m_.play(line, [this] {m_.go_to(NEXT_SCENE);});
}

}  // namespace fun_core
