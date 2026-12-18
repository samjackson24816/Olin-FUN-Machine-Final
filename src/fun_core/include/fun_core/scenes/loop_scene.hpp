#pragma once
// Loop: the matrix shows "END"; the spare button goes back to "intro".

#include "fun_core/machine.hpp"
#include "fun_core/scene.hpp"

namespace fun_core
{

class LoopScene : public Scene
{
public:
  explicit LoopScene(Machine & machine);
  void enter() override;
  void on_button(int id, bool pressed) override;
};

}  // namespace fun_core
