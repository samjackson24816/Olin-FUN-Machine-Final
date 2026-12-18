#include "fun_core/scenes/sliders_chord_scene.hpp"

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
const char * NO_LOOP[] = {"sliders_no_low", "sliders_no_mid", "sliders_no_high"};
const char * YES_LOOP[] = {"sliders_yes_low", "sliders_yes_mid", "sliders_yes_high"};
const char * DING = "sfx_ding";
const char * CANCELLED_LINE = "sliders_cancelled";      // "Self Destruct Sequence Cancelled"
const char * RETURN_LINE = "sliders_character_returns"; // "I think I figured out how to disab- oh..."
const char * SAD_IDLE = "sliders_sad_idle";
const char * POINTER = "Sliders";                       // screen text
const char * NEXT_SCENE = "reconciliation";

const int MIN_TARGET_DISTANCE = 350;  // a target is this far from the start (0..1023)...
const int EDGE_MARGIN = 80;           // ...and this far from both ends
const double TOLERANCE = 0.05;        // on target = within this much (fraction of the travel)
const double HIGH_SCALE = 1.3;        // the high slider's (3rd) window is this much wider
const double WIDEN_AFTER_SEC = 30.0;  // after this long, every window gets...
const double WIDEN_SCALE = 2.0;       // ...this many times as wide
const double YES_ZONE = 0.40;         // "yes" starts fading in this far from the target
const double FOCUS_OTHERS = 0.10;     // sliders not being moved, relative to the one that is
const double ACTIVE_SEC = 0.7;        // a slider is "being moved" this long after it moves
const double POINTER_DELAY_SEC = 5.0;
const double LEVEL_ALL = 0.62;        // each voice when no slider is moving
const double LEVEL_FOCUS = 0.95;      // the voice of a slider being moved

const double SEND_INTERVAL_SEC = 0.05;  // send volumes at most 20 times per second...
const float SEND_STEP = 0.01f;          // ...and only when one changes this much
// A loop sent volume 0 stops, and would restart out of sync. So a silent voice gets this.
const float SILENT = 0.001f;
const double INAUDIBLE = 1e-4;   // a gain under this is sent as SILENT
const int TOUCH_MOVE = 4;        // a smaller move is a repeated value, not a touch
const double FAST_TAU = 0.07;    // volume smoothing (seconds)
const double SLOW_TAU = 0.25;    // ...for a voice joining in, and the fade out
const double JOIN_SEC = 0.9;     // a voice joins in slowly for this long
const double MAX_TICK_SEC = 0.1;

// How much "yes" (0..1) a voice sings at `distance` from its target (fractions of the
// travel): 1 on target, at most 45% just outside it, 0 from YES_ZONE on.
double yes_amount(double distance, double tolerance)
{
  const double zone = std::max(YES_ZONE, tolerance + 0.01);
  if (distance <= tolerance) {
    return 1.0;
  }
  if (distance >= zone) {
    return 0.0;
  }
  const double u = 1.0 - (distance - tolerance) / (zone - tolerance);
  const double smooth = u * u * (3.0 - 2.0 * u);  // smoothstep
  return 0.45 * smooth * smooth;
}

// Move `current` toward `target`, a first-order lag with time constant `tau`
double approach(double current, double target, double dt, double tau)
{
  return current + (target - current) * (1.0 - std::exp(-dt / tau));
}

// mpv's volume is cubic, so send the cube root of the gain wanted
float to_mpv(double gain)
{
  if (gain < INAUDIBLE) {
    return SILENT;
  }
  return std::max(SILENT, static_cast<float>(std::cbrt(std::min(gain, 1.0))));
}
}  // namespace

SlidersChordScene::SlidersChordScene(Machine & machine)
: Scene(machine), steps_(machine)
{
}

void SlidersChordScene::enter()
{
  m_.request_snapshot();  // fresh positions while the intro line plays
  m_.play(BACKGROUND, nullptr, true);
  m_.play(INTRO_CLIP, [this] {start_game();});
}

void SlidersChordScene::exit()
{
  stop_loops();
}

void SlidersChordScene::on_slider(int id, int value)
{
  if (state_ == WAIT_POSITIONS) {
    start_game();
    return;
  }
  if (state_ != PLAYING || id < 0 || id >= slider::COUNT) {
    return;
  }
  // A snapshot repeats the value the Teensy already sent: that is not a touch
  const bool moved = std::abs(value - seen_[id]) >= TOUCH_MOVE;
  seen_[id] = value;
  if (!moved) {
    return;
  }
  const double now = m_.now();
  if (touched_at_[id] < 0.0) {
    touched_at_[id] = now;
    RCLCPP_INFO(m_.logger(), "Sliders chord: slider %d joins in", id);
  }
  active_until_[id] = now + ACTIVE_SEC;
}

void SlidersChordScene::start_game()
{
  for (int i = 0; i < slider::COUNT; i++) {
    if (m_.slider(i) < 0) {
      if (state_ != WAIT_POSITIONS) {
        RCLCPP_WARN(m_.logger(), "Sliders chord: waiting for every slider's position...");
        m_.request_snapshot();
      }
      state_ = WAIT_POSITIONS;
      return;
    }
  }
  for (int i = 0; i < slider::COUNT; i++) {
    seen_[i] = m_.slider(i);
    target_[i] = pick_target(seen_[i], MIN_TARGET_DISTANCE, EDGE_MARGIN, m_.rng());
    touched_at_[i] = -1.0;
    active_until_[i] = -1.0;
    no_[i] = 0.0;
    yes_[i] = 0.0;
    RCLCPP_INFO(m_.logger(), "Sliders chord: slider %d is at %d, target %d", i, seen_[i],
      target_[i]);
  }
  state_ = PLAYING;
  last_tick_ = m_.now();
  pointer_timer_ = m_.after(POINTER_DELAY_SEC, [this] {m_.screen_text(POINTER);});
  m_.after(WIDEN_AFTER_SEC, [this] {
      if (state_ == PLAYING) {
        widened_ = true;
        RCLCPP_INFO(m_.logger(), "Sliders chord: no solve yet, target windows now wider");
      }
    });
  send_volumes(m_.now(), true);  // all six loops start in the same tick, so they stay in sync
}

void SlidersChordScene::tick()
{
  if (state_ != PLAYING && state_ != FINISHED) {
    return;
  }
  const double now = m_.now();
  update_voices(now);
  send_volumes(now, false);
}

void SlidersChordScene::update_voices(double now)
{
  const double dt = std::clamp(now - last_tick_, 0.0, MAX_TICK_SEC);
  last_tick_ = now;

  if (state_ == FINISHED) {  // fade everything out under the ending
    for (int i = 0; i < slider::COUNT; i++) {
      no_[i] = approach(no_[i], 0.0, dt, SLOW_TAU);
      yes_[i] = approach(yes_[i], 0.0, dt, SLOW_TAU);
    }
    return;
  }

  double yes[slider::COUNT];
  bool active[slider::COUNT];
  bool solved = true;
  bool any_active = false;
  for (int i = 0; i < slider::COUNT; i++) {
    const double distance = std::abs(m_.slider(i) - target_[i]) / 1023.0;
    double tolerance = TOLERANCE;
    if (i == 2) {
      tolerance *= HIGH_SCALE;
    }
    if (widened_) {
      tolerance *= WIDEN_SCALE;
    }
    yes[i] = yes_amount(distance, tolerance);
    solved = solved && distance <= tolerance;
    active[i] = active_until_[i] > now;
    any_active = any_active || active[i];
  }
  if (solved) {
    finish();
    return;
  }

  for (int i = 0; i < slider::COUNT; i++) {
    double level = LEVEL_ALL;
    if (touched_at_[i] < 0.0) {
      level = 0.0;  // silent until first moved
    } else if (active[i]) {
      level = LEVEL_FOCUS;
    } else if (any_active) {
      level = LEVEL_FOCUS * FOCUS_OTHERS;
    }
    const bool joining = touched_at_[i] >= 0.0 && now - touched_at_[i] < JOIN_SEC;
    const double tau = joining ? SLOW_TAU : FAST_TAU;
    // Equal-power split of the level between "no" and "yes"
    const double p = yes[i] * M_PI / 2;
    no_[i] = approach(no_[i], std::cos(p) * level, dt, tau);
    yes_[i] = approach(yes_[i], std::sin(p) * level, dt, tau);
  }
}

void SlidersChordScene::send_volumes(double now, bool force)
{
  if (!force && now - last_send_ < SEND_INTERVAL_SEC) {
    return;
  }
  last_send_ = now;
  bool audible = false;
  for (int i = 0; i < slider::COUNT; i++) {
    const float no = to_mpv(no_[i]);
    const float yes = to_mpv(yes_[i]);
    if (force || std::fabs(no - sent_no_[i]) >= SEND_STEP || (no == SILENT && sent_no_[i] != SILENT)) {
      m_.sound_loop(NO_LOOP[i], no);
      sent_no_[i] = no;
    }
    if (force || std::fabs(yes - sent_yes_[i]) >= SEND_STEP ||
      (yes == SILENT && sent_yes_[i] != SILENT))
    {
      m_.sound_loop(YES_LOOP[i], yes);
      sent_yes_[i] = yes;
    }
    audible = audible || no > SILENT || yes > SILENT;
  }
  loops_on_ = true;
  if (state_ == FINISHED && !audible) {
    stop_loops();  // faded out: free the six mpv processes
  }
}

void SlidersChordScene::stop_loops()
{
  if (!loops_on_) {
    return;
  }
  for (int i = 0; i < slider::COUNT; i++) {
    m_.sound_loop(NO_LOOP[i], 0.0f);
    m_.sound_loop(YES_LOOP[i], 0.0f);
  }
  loops_on_ = false;
  if (state_ == FINISHED) {
    state_ = DONE;  // nothing left to tick
  }
}

void SlidersChordScene::finish()
{
  state_ = FINISHED;
  RCLCPP_INFO(m_.logger(), "Sliders chord: solved, self destruct cancelled");
  m_.cancel(pointer_timer_);
  m_.screen_text_clear();
  m_.countdown_stop();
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
