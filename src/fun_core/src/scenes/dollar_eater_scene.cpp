#include "fun_core/scenes/dollar_eater_scene.hpp"

#include <random>

#include "rclcpp/logging.hpp"

namespace fun_core
{

namespace
{
const char * ASK = "de_ask";                  // "Hey do you have a dollar?"
const char * NO_WEAK = "de_no_weak";          // "No? WEAK"
const char * YES_SAVED = "de_yes_saved";      // "Oh, we're saved."
const char * PUT_IN_SLOT = "de_put_in_slot";  // "ok can you put one crisp US dollar into the money slot"
const char * IDLE = "de_idle";
const char * ANSWER_NUDGE = "de_nudge_broke_lever";  // "I mean you were the one who broke my lever"
const char * BILL_NUDGE = "de_nudge_fives_tens";     // "I also take fives... tens... hundreds"
const char * REJECTED = "sfx_rejected";
const char * SHAME = "de_shame";              // "huh shame"
const char * NEXT_SCENE = "armed_button";

const double LINE_GAP_SEC = 0.5;      // between "we're saved" and the slot line
const double NUDGE_MIN_SEC = 2.5;     // idle line this long after the last line ended
const double NUDGE_MAX_SEC = 3.5;
const int MOTOR_SPEED = 200;          // the sign pulls the bill in
const int MOTOR_MS = 3000;
const double BILL_TIMEOUT_SEC = 90.0;  // from the end of the slot line
const double EAT_SEC = 4.0;           // bill in -> rejected
const double REJECT_SEC = 2.0;        // red lights and "REJECTED" before "huh shame"
const double REJECT_HOLD_SEC = 5.0;   // "REJECTED" stays this long into "huh shame"
}  // namespace

DollarEaterScene::DollarEaterScene(Machine & machine)
: Scene(machine), steps_(machine)
{
}

void DollarEaterScene::enter()
{
  m_.keep_strip();  // the lights stay on from the Startup
  steps_.run({play(ASK)}, [this] {ask_done();});
}

void DollarEaterScene::exit()
{
  m_.button_led(btn::YES, 0, 0, 0);
  m_.button_led(btn::NO, 0, 0, 0);
}

void DollarEaterScene::ask_done()
{
  m_.button_led(btn::YES, 0, 255, 0);
  m_.button_led(btn::NO, 255, 0, 0);
  idle();
}

void DollarEaterScene::on_button(int id, bool pressed)
{
  if (!pressed) {
    return;
  }
  if (state_ == State::ASK && id == btn::NO) {
    answer_no();
  } else if (state_ == State::ASK && id == btn::YES) {
    answer_yes();
  } else if (state_ == State::WAIT_BILL && id == btn::DOLLAR_SWITCH) {
    eat_bill();
  }
}

void DollarEaterScene::answer_no()
{
  RCLCPP_INFO(m_.logger(), "Dollar Eater: no dollar");
  state_ = State::DONE;
  m_.strip(255, 0, 0);
  steps_.cancel();  // the question may still be playing
  m_.cancel(nudge_timer_);
  exit();  // buttons off
  m_.play(NO_WEAK, [this] {next();});
}

void DollarEaterScene::answer_yes()
{
  RCLCPP_INFO(m_.logger(), "Dollar Eater: yes, a dollar");
  state_ = State::SLOT_LINE;
  m_.strip(0, 255, 0);
  m_.cancel(nudge_timer_);
  exit();  // buttons off
  steps_.run({play(YES_SAVED), wait(LINE_GAP_SEC), play(PUT_IN_SLOT)}, [this] {slot_line_done();});
}

void DollarEaterScene::slot_line_done()
{
  state_ = State::WAIT_BILL;
  bill_timer_ = m_.after(BILL_TIMEOUT_SEC, [this] {
      RCLCPP_INFO(m_.logger(), "Dollar Eater: no bill came, moving on");
      m_.cancel(nudge_timer_);
      finish();
    });
  if (m_.button(btn::DOLLAR_SWITCH).value_or(false)) {
    eat_bill();  // a bill is already in the slot
  } else {
    idle();
  }
}

void DollarEaterScene::idle()
{
  if (state_ != State::ASK && state_ != State::WAIT_BILL) {
    return;
  }
  m_.play(IDLE, nullptr, true);
  m_.cancel(nudge_timer_);
  std::uniform_real_distribution<double> pause(NUDGE_MIN_SEC, NUDGE_MAX_SEC);
  nudge_timer_ = m_.after(pause(m_.rng()), [this] {play_nudge();});
}

void DollarEaterScene::play_nudge()
{
  m_.play(state_ == State::WAIT_BILL ? BILL_NUDGE : ANSWER_NUDGE, [this] {idle();});
}

void DollarEaterScene::eat_bill()
{
  RCLCPP_INFO(m_.logger(), "Dollar Eater: a bill is going in");
  state_ = State::DONE;
  steps_.cancel();
  m_.cancel(nudge_timer_);
  m_.cancel(bill_timer_);
  m_.motor(motor::DOLLAR, MOTOR_SPEED, MOTOR_MS);
  m_.stop_clip();  // the idle animation or an idle line
  m_.strip(0, 160, 255, StripMode::CHASE);  // loading animation
  m_.after(EAT_SEC, [this] {reject();});
}

void DollarEaterScene::reject()
{
  m_.play(REJECTED);
  m_.strip(255, 0, 0);
  m_.matrix_text("REJECTED", 255, 0, 0);
  rejected_shown_ = true;
  m_.after(REJECT_SEC, [this] {finish();});
}

void DollarEaterScene::finish()
{
  state_ = State::DONE;
  m_.strip(180, 180, 180);  // the lights as after the Startup
  m_.play(SHAME, [this] {next();});
  if (rejected_shown_) {
    hold_timer_ = m_.after(REJECT_HOLD_SEC, [this] {show_countdown();});
  } else {
    show_countdown();
  }
}

void DollarEaterScene::show_countdown()
{
  m_.cancel(hold_timer_);
  rejected_shown_ = false;
  if (m_.countdown_running()) {
    m_.countdown_show();
  } else {
    m_.matrix_off();  // no countdown (the show started here)
  }
}

void DollarEaterScene::next()
{
  if (rejected_shown_) {
    show_countdown();  // "huh shame" ended before the hold did
  }
  m_.go_to(NEXT_SCENE);
}

}  // namespace fun_core
