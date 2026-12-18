#pragma once
// The Punch (docs/Script.md)
//   1. "My gut is saying the big lever on the right..." Then a lever pull counts (already
//      pulled counts at once). He rambles, with the idle animation between rambles.
//   2. Lever pulled (or 90 s without a pull): the rambling stops, the punch goes forward,
//      "HAH! Did it get you?", the yes/no buttons light up, "Actually doesn't really matter".
//   3. The punch goes back once the lever is back in place. The next scene starts once the
//      lines are over, the lever is back and the punch is in.

#include <cstdint>

#include "fun_core/machine.hpp"
#include "fun_core/scene.hpp"
#include "fun_core/steps.hpp"

namespace fun_core
{

class PunchScene : public Scene
{
public:
  explicit PunchScene(Machine & machine);

  void enter() override;
  void exit() override;
  void on_hall(int id, bool sees_magnet) override;

private:
  void release();      // a pull counts from now on
  void idle();         // idle animation, then the next ramble
  void ramble();
  void pulled();       // the lever was pulled (or the wait gave up)
  void retract();      // the lever is back: the punch goes back
  void maybe_leave();  // the next scene, once the lines and the retract are over

  Steps steps_;
  bool waiting_ = false;     // a pull counts
  bool lever_out_ = false;   // pulled and not back in place yet
  bool retracting_ = false;
  bool lines_done_ = false;
  int give_up_timer_ = -1;
  int punch_timer_ = -1;
  int ramble_timer_ = -1;
  size_t last_ramble_ = SIZE_MAX;  // none yet
};

}  // namespace fun_core
