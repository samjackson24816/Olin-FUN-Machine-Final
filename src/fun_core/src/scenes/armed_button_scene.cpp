#include "fun_core/scenes/armed_button_scene.hpp"

#include "fun_core/scene_logic.hpp"
#include "rclcpp/logging.hpp"

namespace fun_core
{

namespace
{
const int HAND_SPEED = 113;       // forward; the mash bursts use it too
const int RUN1_MS = 2840;         // just before "ah here we go" ends
const int RUN2_MS = 2200;         // "AGAIN!" starts 2.2 s into the clip
const int RUN3_MS = 500;
const int MASH_MIN_MS = 80;       // each mash burst, random in this range
const int MASH_MAX_MS = 200;
const double CHAOS_AFTER_SEC = 4.0;    // from the first mash press: bursts go both ways
const double FINISH_AFTER_SEC = 12.0;  // from the first mash press: the mashing is over
const double BACKWARD_CHANCE = 0.3;
const int FINISH_MAX_MS = 10000;  // the last run, until the green button (firmware cap)
const int RETRACT_SPEED = 255;    // back in after the green button
const int RETRACT_MS = 10000;     // the soft stop makes a long run safe
const int MARBLE_PULSES = 3;
const int MARBLE_PULSE_MS = 120;
const double MARBLE_GAP_SEC = 0.6;

// The strip LEDs by the green button, lit as he says "Oh, there it is!" (2.9 s into ab_oh_there)
const int GREEN_FIRST_LED = 36;
const int GREEN_LAST_LED = 46;
const double OH_THERE_SPOTTED_SEC = 2.9;
}  // namespace

ArmedButtonScene::ArmedButtonScene(Machine & machine)
: Scene(machine), steps_(machine)
{
}

void ArmedButtonScene::enter()
{
  steps_.run({
    play("ab_read_manual"),
    call([this] {
      m_.after(OH_THERE_SPOTTED_SEC, [this] {
        m_.strip_range(GREEN_FIRST_LED, GREEN_LAST_LED, 0, 255, 0);
      });
    }),
    play("ab_oh_there"),
    play("ab_blue_hint"),
  }, [this] {wait_for_press();});
}

void ArmedButtonScene::wait_for_press()
{
  if (presses_ < 3) {
    state_ = State::WAIT_PRESS;
  } else {
    state_ = State::MASHING;
  }
  m_.button_led(btn::BLUE, 0, 0, 255);
  m_.play("ab_idle", nullptr, true);
}

void ArmedButtonScene::on_button(int id, bool pressed)
{
  if (id == btn::GREEN) {
    if (pressed && (state_ == State::MASHING || state_ == State::FINISHING)) {
      m_.strip(0, 255, 0);
      green_reached();
    }
    return;
  }
  if (id != btn::BLUE) {
    return;
  }
  if (pressed && state_ != State::DONE) {
    m_.sound_effect("ab_button_sfx");  // cuts off the last one
    m_.strip(0, 0, 255);
  }
  if (state_ == State::MASHING) {
    mash(pressed);
  } else if (state_ == State::WAIT_PRESS && pressed) {
    start_run();
  }
}

void ArmedButtonScene::start_run()
{
  presses_++;
  RCLCPP_INFO(m_.logger(), "Armed Button: blue press %d", presses_);
  state_ = State::MOVING;
  m_.button_led(btn::BLUE, 0, 0, 0);
  // The Teensy stops the hand by itself after the run.
  if (presses_ == 1) {
    m_.actuator(actuator::HAND, HAND_SPEED, RUN1_MS);
    m_.play("ab_here_we_go", [this] {after_run();});
  } else if (presses_ == 2) {
    m_.actuator(actuator::HAND, HAND_SPEED, RUN2_MS);
    m_.play("ab_back_on_track", [this] {after_run();});
  } else {
    m_.actuator(actuator::HAND, HAND_SPEED, RUN3_MS);  // the idle animation keeps looping
    m_.after(RUN3_MS / 1000.0, [this] {after_run();});
  }
}

void ArmedButtonScene::after_run()
{
  if (presses_ == 1) {
    m_.play("ab_what_happened", [this] {wait_for_press();});
  } else if (presses_ == 2) {
    m_.play("ab_you_know", [this] {wait_for_press();});
  } else {
    m_.play("ab_moving_less", [this] {wait_for_press();});  // then the mashing
  }
}

void ArmedButtonScene::mash(bool pressed)
{
  if (!pressed) {
    m_.button_led(btn::BLUE, 0, 0, 255);
    return;
  }
  m_.button_led(btn::BLUE, 0, 0, 0);
  if (presses_ == 3) {
    // The first mash press starts the clock.
    presses_++;
    RCLCPP_INFO(m_.logger(), "Armed Button: mashing");
    m_.after(CHAOS_AFTER_SEC, [this] {chaos_ = true;});
    mash_timer_ = m_.after(FINISH_AFTER_SEC, [this] {finish();});
  }
  const MashBurst burst = mash_burst(MASH_MIN_MS, MASH_MAX_MS, chaos_, BACKWARD_CHANCE, m_.rng());
  if (burst.backward) {
    m_.actuator(actuator::HAND, -HAND_SPEED, burst.ms);
  } else {
    m_.actuator(actuator::HAND, HAND_SPEED, burst.ms);
  }
}

void ArmedButtonScene::finish()
{
  RCLCPP_INFO(m_.logger(), "Armed Button: mashing over, moving to the green button");
  state_ = State::FINISHING;
  m_.button_led(btn::BLUE, 0, 0, 0);
  if (m_.button(btn::GREEN).value_or(false)) {
    green_reached();  // already pressed
    return;
  }
  m_.actuator(actuator::HAND, HAND_SPEED, FINISH_MAX_MS);  // waits for the green button
}

void ArmedButtonScene::green_reached()
{
  RCLCPP_INFO(m_.logger(), "Armed Button: green button pressed, the hand goes back in");
  state_ = State::DONE;
  m_.button_led(btn::BLUE, 0, 0, 0);
  m_.cancel(mash_timer_);
  m_.actuator(actuator::HAND, -RETRACT_SPEED, RETRACT_MS);
  end_parts_left_ = 2;
  m_.after(RETRACT_MS / 1000.0, [this] {end_part_done();});
  for (int i = 0; i < MARBLE_PULSES; i++) {
    m_.after(i * MARBLE_GAP_SEC, [this] {m_.solenoid(MARBLE_PULSE_MS);});
  }
  steps_.run({play("sfx_victory"), play("ab_reread_manual")}, [this] {end_part_done();});
}

void ArmedButtonScene::end_part_done()
{
  end_parts_left_--;
  if (end_parts_left_ == 0) {
    m_.go_to("punch");
  }
}

}  // namespace fun_core
