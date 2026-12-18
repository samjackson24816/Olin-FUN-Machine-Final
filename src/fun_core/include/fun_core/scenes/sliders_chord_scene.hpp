#pragma once
// Sliders, chord version (the one the show uses). Same story as SlidersScene, but each
// slider has its own voice: slider 1 low, 2 mid, 3 high, each a looping "nooo" and "yeees".
// All six loops start together and stay in sync; only their volumes change.
//   - A voice is silent until its slider is first moved.
//   - Each voice turns "nooo" into "yeees" as its own slider gets close to its target.
//   - The slider being moved is loud; the other two drop to 10% of that.
//   - 5 s after the sliders go live the screen says "Sliders"; after 30 s the target
//     windows get twice as wide.
//   - All three on target: the loops fade out under the ending (as in SlidersScene).

#include "fun_core/ids.hpp"
#include "fun_core/machine.hpp"
#include "fun_core/scene.hpp"
#include "fun_core/steps.hpp"

namespace fun_core
{

class SlidersChordScene : public Scene
{
public:
  explicit SlidersChordScene(Machine & machine);

  void enter() override;
  void exit() override;
  void tick() override;
  void on_slider(int id, int value) override;

private:
  enum State { INTRO_LINE, WAIT_POSITIONS, PLAYING, FINISHED, DONE };  // DONE = faded out

  void start_game();  // after the intro line
  void update_voices(double now);
  void send_volumes(double now, bool force);
  void finish();
  void stop_loops();

  Steps steps_;
  State state_ = INTRO_LINE;
  int target_[slider::COUNT];
  int seen_[slider::COUNT];             // last position seen, to tell a move from a repeat
  double touched_at_[slider::COUNT];    // < 0 = not touched yet
  double active_until_[slider::COUNT];  // being moved until then
  double no_[slider::COUNT];            // smoothed gains per voice
  double yes_[slider::COUNT];
  float sent_no_[slider::COUNT];        // last volumes sent
  float sent_yes_[slider::COUNT];
  double last_tick_ = -1.0;
  double last_send_ = -1.0;
  int pointer_timer_ = 0;
  bool widened_ = false;  // the target windows are twice as wide
  bool loops_on_ = false;
};

}  // namespace fun_core
