#pragma once
// Intro
//   1. Nobody nearby: lights off, the big red button dimly lit. Now and then an idle line
//      ("Hello?", a hum, a pop, a whistle).
//   2. Someone nearby: call-outs ("Hey you there!", "Person... thing... detected movement",
//      "Help me"). The big red button pulses brighter and the strip comes on faintly.
//   3. Someone at the machine (also already when the scene starts): "press_button".
//   4. The big red button is pressed at any level: straight to "startup".
// A playing line is not cut off by a level change, except that a call-out replaces an idle line.

#include <cstddef>
#include <cstdint>

#include "fun_core/machine.hpp"
#include "fun_core/scene.hpp"

namespace fun_core
{

class IntroScene : public Scene
{
public:
  explicit IntroScene(Machine & machine);
  void enter() override;
  bool uses_presence() const override {return true;}
  void on_button(int id, bool pressed) override;
  void on_presence(int level) override;

private:
  void show_level();     // the lights for the level
  void schedule_next();  // the next line after a pause that depends on the level
  void play_next();

  int level_ = 0;
  int line_timer_ = -1;
  size_t last_idle_ = SIZE_MAX;  // none yet
  size_t last_call_ = SIZE_MAX;
};

}  // namespace fun_core
