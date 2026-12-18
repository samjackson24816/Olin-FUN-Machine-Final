#pragma once
// Reboot: the landing pad the brain always starts in.
//   1. Quiet and dark (the magnet is left as it is). The spare button glows dim white.
//   2. The matrix shows a white bar on the left while the drop lever is in place and one on
//      the right while the punch lever is in place, to help whoever resets the machine.
//   3. The spare button is released (not pressed, so a hold-to-restart does not start the
//      show): "intro".

#include "fun_core/machine.hpp"
#include "fun_core/scene.hpp"

namespace fun_core
{

class RebootScene : public Scene
{
public:
  explicit RebootScene(Machine & machine);
  void enter() override;
  void on_button(int id, bool pressed) override;
  void on_hall(int id, bool sees_magnet) override;

private:
  void show_levers();
  bool spare_down_ = false;  // a press that began before this scene does not count
};

}  // namespace fun_core
