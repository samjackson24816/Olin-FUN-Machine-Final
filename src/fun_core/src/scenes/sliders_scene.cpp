#include "fun_core/scenes/sliders_scene.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "fun_core/scene_logic.hpp"
#include "rclcpp/logging.hpp"

namespace fun_core
{

namespace
{
const char * BACKGROUND = "sliders_background";
const char * INTRO_CLIP = "sliders_intro";              // "You know you haven't really been..."
const char * DRONE_NO = "sliders_nooo";
const char * DRONE_YES = "sliders_yesss";
const char * DING = "sfx_ding";
const char * CANCELLED_LINE = "sliders_cancelled";      // "Self Destruct Sequence Cancelled"
const char * RETURN_LINE = "sliders_character_returns"; // "I think I figured out how to disab- oh..."
const char * SAD_IDLE = "sliders_sad_idle";
const char * POINTER = "Sliders";                       // screen text
const char * NEXT_SCENE = "reconciliation";

const int MIN_TARGET_DISTANCE = 350;  // a target is this far from the start (0..1023)...
const int EDGE_MARGIN = 80;           // ...and this far from both ends
const int TARGET_MARGIN = 258;        // on target = within this much (a zone 50% of the travel)
const double HOLD_SEC = 0.5;          // all on target this long
const double FADE_IN_SEC = 1.5;       // the drone fades in this long
const double POINTER_DELAY_SEC = 5.0;
const double VOLUME_INTERVAL_SEC = 0.05;  // send volumes at most 20 times per second...
const float VOLUME_STEP = 0.01f;          // ...and only when they change this much
}  // namespace

SlidersScene::SlidersScene(Machine & machine)
: Scene(machine), steps_(machine)
{
}

void SlidersScene::enter()
{
  m_.request_snapshot();  // fresh positions while the intro line plays
  m_.play(BACKGROUND, nullptr, true);
  m_.play(INTRO_CLIP, [this] {start_game();});
}

void SlidersScene::on_slider(int, int)
{
  if (state_ == WAIT_POSITIONS) {
    start_game();
  }
}

void SlidersScene::start_game()
{
  for (int i = 0; i < slider::COUNT; i++) {
    if (m_.slider(i) < 0) {
      if (state_ != WAIT_POSITIONS) {
        RCLCPP_WARN(m_.logger(), "Sliders: waiting for every slider's position...");
        m_.request_snapshot();
      }
      state_ = WAIT_POSITIONS;
      return;
    }
  }
  for (int i = 0; i < slider::COUNT; i++) {
    start_[i] = m_.slider(i);
    target_[i] = pick_target(start_[i], MIN_TARGET_DISTANCE, EDGE_MARGIN, m_.rng());
    RCLCPP_INFO(m_.logger(), "Sliders: slider %d is at %d, target %d", i, start_[i], target_[i]);
  }
  fade_start_ = m_.now();
  state_ = PLAYING;
  pointer_timer_ = m_.after(POINTER_DELAY_SEC, [this] {m_.screen_text(POINTER);});
}

void SlidersScene::tick()
{
  if (state_ != PLAYING) {
    return;
  }
  update_drones();
  if (!all_on_target()) {
    on_target_since_ = -1.0;
  } else if (on_target_since_ < 0.0) {
    on_target_since_ = m_.now();
  } else if (m_.now() - on_target_since_ >= HOLD_SEC) {
    finish();
  }
}

void SlidersScene::update_drones()
{
  if (m_.now() - last_volume_time_ < VOLUME_INTERVAL_SEC) {
    return;
  }
  // Progress = average closeness of the sliders to their targets
  double progress = 0.0;
  for (int i = 0; i < slider::COUNT; i++) {
    progress += closeness(m_.slider(i), start_[i], target_[i]);
  }
  progress /= slider::COUNT;

  const double fade_in = std::clamp((m_.now() - fade_start_) / FADE_IN_SEC, 0.0, 1.0);
  const Volumes v = crossfade(progress);
  const float no = static_cast<float>(v.no * fade_in);
  const float yes = static_cast<float>(v.yes * fade_in);
  if (std::fabs(no - sent_no_) < VOLUME_STEP && std::fabs(yes - sent_yes_) < VOLUME_STEP) {
    return;
  }
  m_.sound_loop(DRONE_NO, no);
  m_.sound_loop(DRONE_YES, yes);
  sent_no_ = no;
  sent_yes_ = yes;
  last_volume_time_ = m_.now();
}

bool SlidersScene::all_on_target()
{
  for (int i = 0; i < slider::COUNT; i++) {
    if (std::abs(m_.slider(i) - target_[i]) > TARGET_MARGIN) {
      return false;
    }
  }
  return true;
}

void SlidersScene::finish()
{
  state_ = FINISHED;
  RCLCPP_INFO(m_.logger(), "Sliders: all sliders on target, self destruct cancelled");
  m_.cancel(pointer_timer_);
  m_.screen_text_clear();
  m_.countdown_stop();
  m_.sound_loop(DRONE_NO, 0.0f);
  m_.sound_loop(DRONE_YES, 0.0f);
  m_.strip(0, 255, 0);
  m_.matrix_text("STATUS GOOD", 0, 255, 0);
  steps_.run({play(DING), play(CANCELLED_LINE), play(RETURN_LINE)}, [this] {
      m_.matrix_text("STATUS :(", 0, 0, 255);
      m_.strip(0, 0, 255);
      m_.play(SAD_IDLE, nullptr, true);  // keeps looping into the next scene
      m_.go_to(NEXT_SCENE);
    });
}

}  // namespace fun_core
