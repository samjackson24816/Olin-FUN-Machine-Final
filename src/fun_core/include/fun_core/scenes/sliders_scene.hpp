#pragma once
// Sliders, the older one-voice version (the show uses sliders_chord).
//   1. "You know you haven't really been all that helpful..."
//   2. Each slider gets a random target. A droning "noooo" fades in and crossfades into
//      "yeeessss" as the sliders get closer. 5 s later the screen says "Sliders".
//   3. All three on target for 0.5 s: countdown stops, ding, "Self Destruct Sequence
//      Cancelled", "STATUS GOOD", "I think I figured out how to disab- oh...", "STATUS :(",
//      the sad idle loops, then reconciliation.

#include "fun_core/ids.hpp"
#include "fun_core/machine.hpp"
#include "fun_core/scene.hpp"
#include "fun_core/steps.hpp"

namespace fun_core
{

class SlidersScene : public Scene
{
public:
  explicit SlidersScene(Machine & machine);

  void enter() override;
  void tick() override;
  void on_slider(int id, int value) override;

private:
  enum State { INTRO_LINE, WAIT_POSITIONS, PLAYING, FINISHED };

  void start_game();     // after the intro line
  void update_drones();  // set the noooo / yeesss volumes
  bool all_on_target();
  void finish();

  Steps steps_;
  State state_ = INTRO_LINE;
  int start_[slider::COUNT];   // position when the targets were picked
  int target_[slider::COUNT];
  double fade_start_ = 0.0;
  double on_target_since_ = -1.0;  // < 0 = not all on target
  double last_volume_time_ = -1.0;
  float sent_no_ = -1.0f;  // last volumes sent
  float sent_yes_ = -1.0f;
  int pointer_timer_ = 0;
};

}  // namespace fun_core
