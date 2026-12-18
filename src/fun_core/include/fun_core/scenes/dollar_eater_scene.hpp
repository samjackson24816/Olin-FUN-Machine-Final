#pragma once
// Dollar Eater (docs/Script.md)
//   1. "Hey do you have a dollar?" The yes/no buttons light up; the idle animation loops, with
//      an idle line now and then. A press during the question or an idle line counts.
//   2. NO: "No? WEAK", then the next scene.
//   3. YES: "Oh we're saved", "ok can you put one crisp US dollar into the money slot", then the
//      idle animation and now and then "I also take fives...".
//   4. Once the slot line is over, the dollar switch (a bill going in, or already in) counts:
//      the motor pulls it in and the lights run a loading animation.
//   5. Then a rejected noise, red lights and "REJECTED" on the matrix (the bill stays inside).
//   6. "huh shame", then the next scene. "REJECTED" stays a bit, then the countdown comes back.
//      No bill after 90 s: straight to "huh shame".

#include "fun_core/machine.hpp"
#include "fun_core/scene.hpp"
#include "fun_core/steps.hpp"

namespace fun_core
{

class DollarEaterScene : public Scene
{
public:
  explicit DollarEaterScene(Machine & machine);

  void enter() override;
  void exit() override;
  void on_button(int id, bool pressed) override;

private:
  enum class State {ASK, SLOT_LINE, WAIT_BILL, DONE};

  void ask_done();        // the buttons light up, idle lines start
  void answer_no();
  void answer_yes();
  void slot_line_done();  // the dollar switch counts from now on
  void idle();            // the looping animation, then an idle line after a pause
  void play_nudge();
  void eat_bill();
  void reject();
  void finish();          // "huh shame", then the next scene
  void show_countdown();  // "REJECTED" goes, the countdown comes back
  void next();

  Steps steps_;
  State state_ = State::ASK;
  int nudge_timer_ = -1;
  int bill_timer_ = -1;
  int hold_timer_ = -1;
  bool rejected_shown_ = false;  // "REJECTED" is on the matrix
};

}  // namespace fun_core
