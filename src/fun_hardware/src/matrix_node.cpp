// matrix_node: drives the 16x32 HUB75 LED matrix (rpi-rgb-led-matrix) from /matrix/command
// (MatrixCommand). Needs root, so the launch file starts it through sudo.
//
// The countdown ticks by itself: the brain sends the end time once and this node redraws it
// every frame, into negative time once it passes zero.

#include <sys/prctl.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>

#include "fun_interfaces/msg/matrix_command.hpp"
#include "led-matrix.h"
#include "rclcpp/rclcpp.hpp"

using fun_interfaces::msg::MatrixCommand;

const int ROWS = 16;
const int COLS = 32;
const int FPS = 30;
const double SCROLL_SEC = 5.0;  // one pass of scrolling text, whatever its length

// The fonts, drawn as text: '#' = lit. All rows of a glyph have the same length (its width).
// The large font is 7 rows tall, the small one 5. To add a character, add it to both.
struct Glyph
{
  char c;
  const char * rows[7];
};

// copied from a program
const Glyph LARGE_FONT[] = {
  {'A', {" ### ", "#   #", "#   #", "#####", "#   #", "#   #", "#   #"}},
  {'B', {"#### ", "#   #", "#   #", "#### ", "#   #", "#   #", "#### "}},
  {'C', {" ### ", "#   #", "#    ", "#    ", "#    ", "#   #", " ### "}},
  {'D', {"#### ", "#   #", "#   #", "#   #", "#   #", "#   #", "#### "}},
  {'E', {"#####", "#    ", "#    ", "#### ", "#    ", "#    ", "#####"}},
  {'F', {"#####", "#    ", "#    ", "#### ", "#    ", "#    ", "#    "}},
  {'G', {" ### ", "#   #", "#    ", "# ###", "#   #", "#   #", " ### "}},
  {'H', {"#   #", "#   #", "#   #", "#####", "#   #", "#   #", "#   #"}},
  {'I', {"###", " # ", " # ", " # ", " # ", " # ", "###"}},
  {'J', {"  ###", "   # ", "   # ", "   # ", "   # ", "#  # ", " ##  "}},
  {'K', {"#   #", "#  # ", "# #  ", "##   ", "# #  ", "#  # ", "#   #"}},
  {'L', {"#    ", "#    ", "#    ", "#    ", "#    ", "#    ", "#####"}},
  {'M', {"#   #", "## ##", "# # #", "# # #", "#   #", "#   #", "#   #"}},
  {'N', {"#   #", "#   #", "##  #", "# # #", "#  ##", "#   #", "#   #"}},
  {'O', {" ### ", "#   #", "#   #", "#   #", "#   #", "#   #", " ### "}},
  {'P', {"#### ", "#   #", "#   #", "#### ", "#    ", "#    ", "#    "}},
  {'Q', {" ### ", "#   #", "#   #", "#   #", "# # #", "#  # ", " ## #"}},
  {'R', {"#### ", "#   #", "#   #", "#### ", "# #  ", "#  # ", "#   #"}},
  {'S', {" ####", "#    ", "#    ", " ### ", "    #", "    #", "#### "}},
  {'T', {"#####", "  #  ", "  #  ", "  #  ", "  #  ", "  #  ", "  #  "}},
  {'U', {"#   #", "#   #", "#   #", "#   #", "#   #", "#   #", " ### "}},
  {'V', {"#   #", "#   #", "#   #", "#   #", "#   #", " # # ", "  #  "}},
  {'W', {"#   #", "#   #", "#   #", "# # #", "# # #", "# # #", " # # "}},
  {'X', {"#   #", "#   #", " # # ", "  #  ", " # # ", "#   #", "#   #"}},
  {'Y', {"#   #", "#   #", " # # ", "  #  ", "  #  ", "  #  ", "  #  "}},
  {'Z', {"#####", "    #", "   # ", "  #  ", " #   ", "#    ", "#####"}},
  {'0', {" ### ", "#   #", "#  ##", "# # #", "##  #", "#   #", " ### "}},
  {'1', {"  #  ", " ##  ", "  #  ", "  #  ", "  #  ", "  #  ", " ### "}},
  {'2', {" ### ", "#   #", "    #", "   # ", "  #  ", " #   ", "#####"}},
  {'3', {"#####", "   # ", "  #  ", "   # ", "    #", "#   #", " ### "}},
  {'4', {"   # ", "  ## ", " # # ", "#  # ", "#####", "   # ", "   # "}},
  {'5', {"#####", "#    ", "#### ", "    #", "    #", "#   #", " ### "}},
  {'6', {"  ## ", " #   ", "#    ", "#### ", "#   #", "#   #", " ### "}},
  {'7', {"#####", "    #", "   # ", "  #  ", " #   ", " #   ", " #   "}},
  {'8', {" ### ", "#   #", "#   #", " ### ", "#   #", "#   #", " ### "}},
  {'9', {" ### ", "#   #", "#   #", " ####", "    #", "   # ", " ##  "}},
  {' ', {"   ", "   ", "   ", "   ", "   ", "   ", "   "}},
  {':', {" ", "#", "#", " ", "#", "#", " "}},
  {'!', {"#", "#", "#", "#", "#", " ", "#"}},
  {'.', {" ", " ", " ", " ", " ", " ", "#"}},
  {',', {"  ", "  ", "  ", "  ", "  ", " #", "# "}},
  {'\'', {"#", "#", " ", " ", " ", " ", " "}},
  {'?', {" ### ", "#   #", "    #", "   # ", "  #  ", "     ", "  #  "}},
  {'-', {"   ", "   ", "   ", "###", "   ", "   ", "   "}},
  {'+', {"     ", "  #  ", "  #  ", "#####", "  #  ", "  #  ", "     "}},
  {'=', {"     ", "     ", "#####", "     ", "#####", "     ", "     "}},
  {'/', {"    #", "    #", "   # ", "  #  ", " #   ", "#    ", "#    "}},
  {'%', {"##   ", "##  #", "   # ", "  #  ", " #   ", "#  ##", "   ##"}},
  {'(', {"  #", " # ", "#  ", "#  ", "#  ", " # ", "  #"}},
  {')', {"#  ", " # ", "  #", "  #", "  #", " # ", "#  "}},
};

const Glyph SMALL_FONT[] = {
  {'A', {" # ", "# #", "###", "# #", "# #"}},
  {'B', {"## ", "# #", "## ", "# #", "## "}},
  {'C', {" ##", "#  ", "#  ", "#  ", " ##"}},
  {'D', {"## ", "# #", "# #", "# #", "## "}},
  {'E', {"###", "#  ", "## ", "#  ", "###"}},
  {'F', {"###", "#  ", "## ", "#  ", "#  "}},
  {'G', {" ##", "#  ", "# #", "# #", " ##"}},
  {'H', {"# #", "# #", "###", "# #", "# #"}},
  {'I', {"###", " # ", " # ", " # ", "###"}},
  {'J', {"  #", "  #", "  #", "# #", " # "}},
  {'K', {"# #", "# #", "## ", "# #", "# #"}},
  {'L', {"#  ", "#  ", "#  ", "#  ", "###"}},
  {'M', {"#   #", "## ##", "# # #", "#   #", "#   #"}},
  {'N', {"#  #", "## #", "# ##", "#  #", "#  #"}},
  {'O', {" # ", "# #", "# #", "# #", " # "}},
  {'P', {"## ", "# #", "## ", "#  ", "#  "}},
  {'Q', {" # ", "# #", "# #", "## ", " ##"}},
  {'R', {"## ", "# #", "## ", "# #", "# #"}},
  {'S', {" ##", "#  ", " # ", "  #", "## "}},
  {'T', {"###", " # ", " # ", " # ", " # "}},
  {'U', {"# #", "# #", "# #", "# #", "###"}},
  {'V', {"# #", "# #", "# #", "# #", " # "}},
  {'W', {"#   #", "#   #", "# # #", "## ##", "#   #"}},
  {'X', {"# #", "# #", " # ", "# #", "# #"}},
  {'Y', {"# #", "# #", " # ", " # ", " # "}},
  {'Z', {"###", "  #", " # ", "#  ", "###"}},
  {'0', {"###", "# #", "# #", "# #", "###"}},
  {'1', {" # ", "## ", " # ", " # ", "###"}},
  {'2', {"## ", "  #", " # ", "#  ", "###"}},
  {'3', {"## ", "  #", " # ", "  #", "## "}},
  {'4', {"# #", "# #", "###", "  #", "  #"}},
  {'5', {"###", "#  ", "## ", "  #", "## "}},
  {'6', {" ##", "#  ", "###", "# #", "###"}},
  {'7', {"###", "  #", " # ", " # ", " # "}},
  {'8', {"###", "# #", "###", "# #", "###"}},
  {'9', {"###", "# #", "###", "  #", "## "}},
  {' ', {"  ", "  ", "  ", "  ", "  "}},
  {':', {" ", "#", " ", "#", " "}},
  {'!', {"#", "#", "#", " ", "#"}},
  {'.', {" ", " ", " ", " ", "#"}},
  {',', {"  ", "  ", "  ", " #", "# "}},
  {'\'', {"#", "#", " ", " ", " "}},
  {'?', {"## ", "  #", " # ", "   ", " # "}},
  {'-', {"   ", "   ", "###", "   ", "   "}},
  {'+', {"   ", " # ", "###", " # ", "   "}},
  {'=', {"   ", "###", "   ", "###", "   "}},
  {'/', {"  #", "  #", " # ", "#  ", "#  "}},
  {'%', {"# #", "  #", " # ", "#  ", "# #"}},
  {'(', {" #", "# ", "# ", "# ", " #"}},
  {')', {"# ", " #", " #", " #", "# "}},
};

// The glyph for c. Lowercase is drawn as uppercase, unknown characters as '?'.
static const Glyph & glyph(char c, bool small)
{
  const Glyph * font = small ? SMALL_FONT : LARGE_FONT;
  const int count = small ? sizeof(SMALL_FONT) / sizeof(Glyph) : sizeof(LARGE_FONT) / sizeof(Glyph);
  c = std::toupper(static_cast<unsigned char>(c));
  for (int i = 0; i < count; i++) {
    if (font[i].c == c) {
      return font[i];
    }
  }
  return glyph('?', small);
}

// Width in pixels, with one empty column between characters.
static int text_width(const std::string & text, bool small)
{
  int width = 0;
  for (char c : text) {
    width += std::strlen(glyph(c, small).rows[0]) + 1;
  }
  return std::max(width - 1, 0);
}

class MatrixNode : public rclcpp::Node
{
public:
  MatrixNode()
  : Node("matrix")
  {
    rgb_matrix::RGBMatrix::Options options;  // defaults: "regular" wiring, full brightness
    options.rows = ROWS;
    options.cols = COLS;
    rgb_matrix::RuntimeOptions runtime;
    runtime.gpio_slowdown = 2;    // the Pi 4 is too fast for the panel without it
    runtime.drop_privileges = 0;  // stay root: dropping to 'daemon' breaks ROS
    matrix_.reset(rgb_matrix::RGBMatrix::CreateFromOptions(options, runtime));
    if (!matrix_) {
      throw std::runtime_error("Could not start the LED matrix (the node must run as root)");
    }
    canvas_ = matrix_->CreateFrameCanvas();

    sub_ = create_subscription<MatrixCommand>(
      "~/command", 10, [this](const MatrixCommand & cmd) {on_command(cmd);});
    timer_ = create_wall_timer(std::chrono::milliseconds(1000 / FPS), [this] {draw();});
  }

  ~MatrixNode() override
  {
    matrix_->Clear();  // leave the panel dark
  }

private:
  void on_command(const MatrixCommand & cmd)
  {
    cmd_ = cmd;
    std::replace(cmd_.text.begin(), cmd_.text.end(), '\n', ' ');
    if (cmd.r == 0 && cmd.g == 0 && cmd.b == 0) {
      cmd_.r = 255;  // no colour given: red
    }
    shown_since_ = std::chrono::steady_clock::now();
    if (cmd.mode == MatrixCommand::MODE_TEXT) {
      RCLCPP_INFO(get_logger(), "Text \"%s\"", cmd_.text.c_str());
    } else {
      RCLCPP_INFO(get_logger(), "Mode %d", cmd.mode);
    }
  }

  void draw()
  {
    const double elapsed = std::chrono::duration<double>(
      std::chrono::steady_clock::now() - shown_since_).count();
    canvas_->Clear();
    if (cmd_.mode == MatrixCommand::MODE_TEXT && cmd_.layout == MatrixCommand::LAYOUT_TAIL) {
      // For typing: whole characters drop off the front until the end fits.
      size_t start = 0;
      while (text_width(cmd_.text.substr(start), false) > COLS) {
        start++;
      }
      draw_line(cmd_.text.substr(start), 0);
    } else if (cmd_.mode == MatrixCommand::MODE_TEXT && cmd_.layout == MatrixCommand::LAYOUT_FIT) {
      draw_fit(cmd_.text, elapsed);
    } else if (cmd_.mode == MatrixCommand::MODE_TEXT) {
      draw_line(cmd_.text, elapsed);
    } else if (cmd_.mode == MatrixCommand::MODE_COUNTDOWN) {
      // e.g. "4:59". Partial seconds round up; past zero it goes "-0:01", "-0:02", ...
      const rclcpp::Time end(cmd_.countdown_end, get_clock()->get_clock_type());
      const long left = std::ceil((end - now()).seconds());
      char text[32];
      std::snprintf(text, sizeof(text), "%s%ld:%02ld", left < 0 ? "-" : "", std::labs(left) / 60,
        std::labs(left) % 60);
      draw_line(text, elapsed);
    } else if (cmd_.mode == MatrixCommand::MODE_PIXELS) {
      draw_pixels(elapsed);
    } else if (cmd_.mode == MatrixCommand::MODE_BARS) {
      // Full-height bars 3 pixels wide at the left and/or right edge.
      for (int y = 0; y < ROWS; y++) {
        for (int x = 0; x < 3; x++) {
          if (cmd_.bar_left) {
            set_pixel(x, y);
          }
          if (cmd_.bar_right) {
            set_pixel(COLS - 1 - x, y);
          }
        }
      }
    }
    // Double buffering: shown at the next refresh, and the old buffer comes back to draw into.
    canvas_ = matrix_->SwapOnVSync(canvas_);
  }

  void set_pixel(int x, int y) {canvas_->SetPixel(x, y, cmd_.r, cmd_.g, cmd_.b);}

  // Text with its top-left corner at (x, y), each font row scale_y pixels tall.
  void draw_text(const std::string & text, int x, int y, int scale_y, bool small)
  {
    for (char c : text) {
      const Glyph & g = glyph(c, small);
      const int width = std::strlen(g.rows[0]);
      for (int row = 0; row < (small ? 5 : 7); row++) {
        for (int col = 0; col < width; col++) {
          for (int dy = 0; g.rows[row][col] == '#' && dy < scale_y; dy++) {
            set_pixel(x + col, y + row * scale_y + dy);
          }
        }
      }
      x += width + 1;
    }
  }

  // One line in the large font at double height. Text that fits is centred; wider text scrolls
  // in from the right and out at the left in SCROLL_SEC, then comes round again.
  void draw_line(const std::string & text, double elapsed)
  {
    const int width = text_width(text, false);
    int x = (COLS - width) / 2;
    if (width > COLS) {
      x = COLS - static_cast<int>(std::fmod(elapsed / SCROLL_SEC, 1.0) * (width + COLS));
    }
    draw_text(text, x, 1, 2, false);
  }

  // The biggest font that shows the text without scrolling: 14, 10, 7 or 5 pixels tall.
  // Scrolls if none does.
  void draw_fit(const std::string & text, double elapsed)
  {
    const bool small[] = {false, true, false, true};
    const int scale_y[] = {2, 2, 1, 1};
    for (int i = 0; i < 4; i++) {
      const int width = text_width(text, small[i]);
      if (width <= COLS) {
        const int height = (small[i] ? 5 : 7) * scale_y[i];
        draw_text(text, (COLS - width) / 2, (ROWS - height) / 2, scale_y[i], small[i]);
        return;
      }
    }
    draw_line(text, elapsed);
  }

  // Pictures: frames back to back, each width x height pixels of r g b bytes, shown centred
  // for frame_sec each, looping.
  void draw_pixels(double elapsed)
  {
    const int frame_bytes = cmd_.pixels_width * cmd_.pixels_height * 3;
    if (frame_bytes <= 0 || cmd_.pixels.empty() || cmd_.pixels.size() % frame_bytes != 0) {
      RCLCPP_WARN_ONCE(get_logger(), "Pixels: not a whole number of frames");
      return;
    }
    const int frames = cmd_.pixels.size() / frame_bytes;
    const int index = cmd_.frame_sec > 0 ? static_cast<long>(elapsed / cmd_.frame_sec) % frames : 0;
    const int x0 = (COLS - cmd_.pixels_width) / 2;
    const int y0 = (ROWS - cmd_.pixels_height) / 2;
    const uint8_t * p = cmd_.pixels.data() + index * frame_bytes;
    for (int y = 0; y < cmd_.pixels_height; y++) {
      for (int x = 0; x < cmd_.pixels_width; x++, p += 3) {
        canvas_->SetPixel(x0 + x, y0 + y, p[0], p[1], p[2]);
      }
    }
  }

  std::unique_ptr<rgb_matrix::RGBMatrix> matrix_;
  rgb_matrix::FrameCanvas * canvas_ = nullptr;  // owned by matrix_
  MatrixCommand cmd_;  // the command being shown (mode starts at MODE_OFF)
  std::chrono::steady_clock::time_point shown_since_;
  rclcpp::Subscription<MatrixCommand>::SharedPtr sub_;
  rclcpp::TimerBase::SharedPtr timer_;
};

int main(int argc, char ** argv)
{
  // Started through sudo, so the show (not root) can't stop this node itself. The kernel sends
  // SIGTERM when sudo goes away, so the node never outlives the show.
  prctl(PR_SET_PDEATHSIG, SIGTERM);
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<MatrixNode>());
  rclcpp::shutdown();
  return 0;
}
