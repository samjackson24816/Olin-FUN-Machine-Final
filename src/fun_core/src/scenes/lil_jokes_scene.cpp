#include "fun_core/scenes/lil_jokes_scene.hpp"

#include "rclcpp/logging.hpp"

namespace fun_core
{

namespace
{
const char * LEAVES = "lj_bonus_content";   // "We made strides... bonus content" (walks off)
const char * BACKGROUND = "lj_background";  // the empty background (a picture)
const char * COMES_BACK = "lj_no_more";     // walks back on: "no more content"
const char * NEXT_SCENE = "intro";          // the start of the show
const double AWAY_SEC = 3.0;                // the empty background before he comes back
}  // namespace

LilJokesScene::LilJokesScene(Machine & machine)
: Scene(machine), steps_(machine)
{
}

void LilJokesScene::enter()
{
  m_.strip(255, 255, 255);
  m_.button_leds_off();
  steps_.run({
      play(LEAVES),
      call([this] {m_.play(BACKGROUND, nullptr, true);}),
      wait(AWAY_SEC),
      play(COMES_BACK),
    }, [this] {
      waiting_ = true;
      m_.stop_clip();  // every clip, the background too: the screen goes black
      m_.button_led(btn::SPARE, 255, 255, 255);
    });
}

void LilJokesScene::on_button(int id, bool pressed)
{
  if (!pressed || id != btn::SPARE || !waiting_) {
    return;
  }
  waiting_ = false;
  RCLCPP_INFO(m_.logger(), "Lil' Jokes: spare button pressed, starting over");
  m_.button_led(btn::SPARE, 0, 0, 0);
  m_.go_to(NEXT_SCENE);
}

}  // namespace fun_core
