#include "fun_core/scenes/loop_scene.hpp"

#include "rclcpp/logging.hpp"

namespace fun_core
{

LoopScene::LoopScene(Machine & machine)
: Scene(machine)
{
}

void LoopScene::enter()
{
  m_.matrix_text("END");
  RCLCPP_INFO(m_.logger(), "Loop: press the spare button to start over");
}

void LoopScene::on_button(int id, bool pressed)
{
  if (id == btn::SPARE && pressed) {
    m_.go_to("intro");
  }
}

}  // namespace fun_core
