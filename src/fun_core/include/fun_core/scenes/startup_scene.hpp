#pragma once
// Startup Sequence: the big red button was pressed.
//   1. Its light goes off. A loud alarm, the strip flashes red, a few marbles drop.
//   2. The matrix shows a 10 minute countdown.
//   3. After a few seconds the alarm and flashing stop and the strip stays on.
//   4. "Oh hooray! You actually did it?!" with a power-on sound, then "big_problem".

#include "fun_core/machine.hpp"
#include "fun_core/scene.hpp"

namespace fun_core
{

class StartupScene : public Scene
{
public:
  explicit StartupScene(Machine & machine);
  void enter() override;

private:
  void flash();      // switch the strip, then again soon
  void end_alarm();  // alarm and flashing stop, the thank-you line

  int flash_timer_ = -1;
  bool flash_on_ = false;
};

}  // namespace fun_core
