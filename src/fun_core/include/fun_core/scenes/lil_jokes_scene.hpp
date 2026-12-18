#pragma once
// Lil' Jokes (docs/Script.md), from the clips in clipped_footage/lil_jokes:
//   1. "We made strides... bonus content" (he walks off screen).
//   2. The empty background stays on screen for a pause.
//   3. He comes back on: "no more content".
//   4. The screen goes black and the spare button lights up white.
//   5. The spare button is pressed: the show starts over ("intro").

#include "fun_core/machine.hpp"
#include "fun_core/scene.hpp"
#include "fun_core/steps.hpp"

namespace fun_core
{

class LilJokesScene : public Scene
{
public:
  explicit LilJokesScene(Machine & machine);

  void enter() override;
  void on_button(int id, bool pressed) override;

private:
  Steps steps_;
  bool waiting_ = false;  // for the spare button
};

}  // namespace fun_core
