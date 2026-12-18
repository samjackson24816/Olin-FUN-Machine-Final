#pragma once
// AUGHHH (docs/Script.md)
//   1. "AUGHHH Put it back! Put it back! Put it back!" The magnet stays off.
//   2. While the person hesitates, a looping pain animation, and now and then "Ah why'd you do
//      that?!" or "put it back on".
//   3. The lever goes back on: "whew, thanks", then the next scene.
//   4. No lever after 30 to 40 s: "Forget about the lever", then the next scene.
//
// The lever drop from A Big Problem carries on here (Machine::lever_off): the Machine loops the
// sparks, watches for the lever, and when it is back sets the magnet to FULL, plays the
// reattached sound and calls on_lever_back(). Started on its own (no lever drop going on), the
// lever seen away and then back counts as put back.

#include <cstdint>

#include "fun_core/machine.hpp"
#include "fun_core/scene.hpp"
#include "fun_core/steps.hpp"

namespace fun_core
{

class AughhhScene : public Scene
{
public:
  explicit AughhhScene(Machine & machine);

  void enter() override;
  void on_hall(int id, bool sees_magnet) override;
  void on_lever_back() override;

private:
  void idle();  // the looping animation, then an idle line after a pause
  void play_nudge();
  void finish(const char * line);  // one last line, then the next scene

  Steps steps_;
  bool lever_away_ = false;  // seen away (only when started on its own)
  bool finished_ = false;
  int nudge_timer_ = -1;
  size_t last_nudge_ = SIZE_MAX;  // none yet
};

}  // namespace fun_core
