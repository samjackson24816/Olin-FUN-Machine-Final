#pragma once
// Armed Button
//   0. "hmmm 'To reset the something something green button...'", "There! Oh ok I see what's
//      going on here" (the strip LEDs by the green button light green), "The blue button you
//      have should move the hand". The blue LED comes on and the idle animation loops.
//   A blue press only counts while the blue LED is on.
//   1. The hand moves while "ah here we go" plays, then "What happened? ... Try pressing the
//      button again".
//   2. The hand moves while "Back on track smooth- AGAIN!" plays, stopping at "AGAIN!", then
//      "you know what to do".
//   3. The hand moves (no line), then "it's definitely moving less now... mash that button".
//   4. Mashing: each press moves the hand a short random burst (the LED is off while held).
//      After a few seconds some bursts go backwards. Later the mashing ends either way.
//   5. The hand moves forward until it presses the green button (also while mashing), then
//      goes back in. Victory jingle, marbles, "...Reading comprehension tsk tsk". Once that
//      line is over and the hand is back in: "punch".
// Every blue press until the green button plays a random button noise on top of the line.

#include "fun_core/machine.hpp"
#include "fun_core/scene.hpp"
#include "fun_core/steps.hpp"

namespace fun_core
{

class ArmedButtonScene : public Scene
{
public:
  explicit ArmedButtonScene(Machine & machine);
  void enter() override;
  void on_button(int id, bool pressed) override;

private:
  enum class State {INTRO, WAIT_PRESS, MOVING, MASHING, FINISHING, DONE};

  void wait_for_press();  // the blue LED comes on, the idle animation loops
  void start_run();       // presses 1..3
  void after_run();
  void mash(bool pressed);
  void finish();          // move until the green button
  void green_reached();
  void end_part_done();   // the last line or the retract is over

  Steps steps_;
  State state_ = State::INTRO;
  int presses_ = 0;         // blue presses counted in stages 1..3 (4 once mashing started)
  bool chaos_ = false;      // the mash bursts go both ways
  int mash_timer_ = -1;     // the end of the mashing
  int end_parts_left_ = 0;  // the last line and the retract still going
};

}  // namespace fun_core
