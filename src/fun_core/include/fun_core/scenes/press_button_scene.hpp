#pragma once
// Press the Button
//   1. Mostly off; the big red button pulses at full brightness.
//   2. "Hey can you help power me on?", "Press the big red glowing button", "It may say
//      something like do not press... you can ignore that". Then a nudge now and then.
//   3. The person walks away (AT_MACHINE -> lower): "No wait don't back away". Back at the
//      machine when it ends, or during a short wait after it: the opening lines start over.
//      Still gone after the wait: "intro".
//   4. The big red button is pressed: "startup".

#include <cstddef>
#include <cstdint>

#include "fun_core/machine.hpp"
#include "fun_core/scene.hpp"
#include "fun_core/steps.hpp"

namespace fun_core
{

class PressButtonScene : public Scene
{
public:
  explicit PressButtonScene(Machine & machine);
  void enter() override;
  bool uses_presence() const override {return true;}
  void on_button(int id, bool pressed) override;
  void on_presence(int level) override;

private:
  void start_opening();     // the three opening lines, then the nudges
  void schedule_nudge();    // a random nudge after a random pause
  void play_nudge();
  void after_dont_leave();  // start over, or wait and go back to "intro"

  Steps steps_;
  bool was_at_machine_ = false;
  bool leaving_ = false;    // "don't back away" or the wait after it
  int leave_timer_ = -1;
  int nudge_timer_ = -1;
  size_t last_nudge_ = SIZE_MAX;  // none yet
};

}  // namespace fun_core
