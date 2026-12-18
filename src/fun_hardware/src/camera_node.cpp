// camera_node: who is near the machine, from the USB camera. Publishes /presence when the level
// changes. Detection takes most of a core, so it runs only while the brain sets /camera/detect
// (in the scenes that use presence).
//
// A thread reads the camera all the time and keeps only the newest frame (OpenCV queues frames,
// so reading only when needed would give old ones). A timer runs the YOLOX-Nano person detector
// (models/yolox_nano.onnx, trained on COCO) on it. "Closeness" is how much of the picture the
// nearest person fills (0..1); a filter turns it into a steady level.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "ament_index_cpp/get_package_share_path.hpp"
#include "fun_interfaces/msg/presence.hpp"
#include "opencv2/core/utils/logger.hpp"
#include "opencv2/dnn.hpp"
#include "opencv2/imgproc.hpp"
#include "opencv2/videoio.hpp"
#include "rclcpp/rclcpp.hpp"
#include "std_msgs/msg/bool.hpp"

using fun_interfaces::msg::Presence;
using namespace std::chrono_literals;

const char * DEVICE = "/dev/v4l/by-id/usb-HD_USB_Camera_HD_USB_Camera_2020040501-video-index0";
const int INPUT_SIZE = 416;    // YOLOX-Nano's input is 416 x 416
const float MIN_SCORE = 0.4f;  // weaker detections are ignored
const float ROI_LEFT = 0.1f;   // only people whose box center is in this part of the width
const float ROI_RIGHT = 0.9f;
// Calibrated on site 12/09/2026.
const float NEARBY = 0.45f;
const float AT_MACHINE = 0.87f;
const float HYSTERESIS = 0.05f;  // a level, once entered, is kept down to its threshold minus this
const double ENTER_SEC = 0.5;    // closeness must stay at a level this long to enter it
const double LEAVE_SEC = 3.0;    // and below it this long to leave (bending over the keypad)

static double steady_seconds()
{
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// How close the nearest person in the middle of the view is: the larger of their box's width and
// height as a fraction of the picture, or 1 if the box reaches from the top to the bottom.
// YOLOX output: one row of 85 floats per grid cell, for strides 8, 16 and 32: centre x, centre y,
// log width, log height, objectness, then 80 class scores (class 0 = person).
static float nearest_closeness(const cv::Mat & out, float scale, int width, int height)
{
  float nearest = 0;
  const float * r = out.ptr<float>();
  for (int stride : {8, 16, 32}) {
    const int cells = INPUT_SIZE / stride;
    for (int gy = 0; gy < cells; gy++) {
      for (int gx = 0; gx < cells; gx++, r += 85) {
        if (r[4] * r[5] < MIN_SCORE) {
          continue;
        }
        const float cx = (r[0] + gx) * stride / scale;
        const float cy = (r[1] + gy) * stride / scale;
        const float w = std::exp(r[2]) * stride / scale;
        const float h = std::exp(r[3]) * stride / scale;
        const float x1 = std::max(cx - w / 2, 0.0f);
        const float x2 = std::min(cx + w / 2, float(width));
        const float y1 = std::max(cy - h / 2, 0.0f);
        const float y2 = std::min(cy + h / 2, float(height));
        const float centre = (x1 + x2) / 2 / width;
        if (centre < ROI_LEFT || centre > ROI_RIGHT) {
          continue;
        }
        float closeness = std::max((x2 - x1) / width, (y2 - y1) / height);
        if (y1 <= 4 && y2 >= height - 4) {
          closeness = 1;
        }
        nearest = std::max(nearest, std::min(closeness, 1.0f));
      }
    }
  }
  return nearest;
}

class CameraNode : public rclcpp::Node
{
public:
  CameraNode()
  : Node("camera")
  {
    cv::setNumThreads(1);
    // OpenCV's warnings would repeat at every retry while the camera is missing.
    cv::utils::logging::setLogLevel(cv::utils::logging::LOG_LEVEL_ERROR);
    net_ = cv::dnn::readNet(
      (ament_index_cpp::get_package_share_path("fun_hardware") / "models/yolox_nano.onnx").string());

    presence_pub_ = create_publisher<Presence>("/presence", 10);
    detect_sub_ = create_subscription<std_msgs::msg::Bool>(
      "/camera/detect", rclcpp::QoS(1).reliable().transient_local(),
      [this](const std_msgs::msg::Bool & msg) {set_detecting(msg.data);});
    // 2 Hz: one detection takes ~0.4 s on one core; the rest is left for video.
    timer_ = create_wall_timer(500ms, [this] {detect();});
    reader_ = std::thread([this] {read_camera();});
  }

  ~CameraNode() override
  {
    running_ = false;
    reader_.join();
  }

private:
  // Runs in its own thread. While detection is off, frames are only grabbed, not decoded
  // (nearly free), so the camera keeps streaming and detection is back within a frame.
  void read_camera()
  {
    while (running_) {
      cv::VideoCapture cap(DEVICE, cv::CAP_V4L2);
      if (!cap.isOpened()) {
        RCLCPP_ERROR_THROTTLE(get_logger(), *get_clock(), 60000, "Cannot open the camera");
        std::this_thread::sleep_for(2s);
        continue;
      }
      cap.set(cv::CAP_PROP_FOURCC, cv::VideoWriter::fourcc('M', 'J', 'P', 'G'));
      cap.set(cv::CAP_PROP_FRAME_WIDTH, 640);
      cap.set(cv::CAP_PROP_FRAME_HEIGHT, 480);
      RCLCPP_INFO(get_logger(), "Camera open");
      int failures = 0;
      while (running_ && failures < 20) {
        cv::Mat frame;  // a new one each time: the last one may still be in use
        const bool ok = detecting_ ? cap.read(frame) && !frame.empty() : cap.grab();
        if (!ok) {
          failures++;
          std::this_thread::sleep_for(50ms);
          continue;
        }
        failures = 0;
        if (detecting_) {
          std::lock_guard<std::mutex> lock(mutex_);
          frame_ = frame;
          frame_time_ = steady_seconds();
        }
      }
      RCLCPP_ERROR(get_logger(), "No frames from the camera, opening it again");
    }
  }

  void set_detecting(bool on)
  {
    if (on == detecting_) {
      return;
    }
    detecting_ = on;
    RCLCPP_INFO(get_logger(), "Detection %s", on ? "on" : "off");
    if (!on) {
      // Start over next time: nothing carries over to the next scene that uses presence.
      since_[1] = since_[2] = -1;
      last_seen_[1] = last_seen_[2] = -1e9;
      publish(Presence::NOBODY, 0);
    }
  }

  void detect()
  {
    cv::Mat frame;
    double frame_time;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      frame = frame_;
      frame_time = frame_time_;
    }
    const double now = steady_seconds();
    // No new frame, or the camera stalled (a frame older than 1 s): keep the last level.
    if (!detecting_ || frame.empty() || frame_time == last_frame_time_ || now - frame_time > 1.0) {
      return;
    }
    last_frame_time_ = frame_time;

    cv::Mat upright;
    cv::rotate(frame, upright, cv::ROTATE_90_CLOCKWISE);  // the camera is mounted on its side

    // Scale into the top-left corner of a gray 416 x 416 square, as YOLOX was trained.
    const float scale = std::min(float(INPUT_SIZE) / upright.cols, float(INPUT_SIZE) / upright.rows);
    cv::Mat input(INPUT_SIZE, INPUT_SIZE, CV_8UC3, cv::Scalar(114, 114, 114));
    cv::Mat resized;
    cv::resize(upright, resized, cv::Size(upright.cols * scale, upright.rows * scale));
    resized.copyTo(input(cv::Rect(0, 0, resized.cols, resized.rows)));
    net_.setInput(cv::dnn::blobFromImage(input));
    const cv::Mat out = net_.forward();  // 1 x 3549 x 85

    const float closeness = nearest_closeness(out, scale, upright.cols, upright.rows);
    publish(next_level(closeness, now), closeness);
  }

  // A level is entered after ENTER_SEC at or above its threshold, and kept until LEAVE_SEC
  // below it, so one missed detection doesn't count as walking away.
  int next_level(float closeness, double now)
  {
    const float threshold[3] = {0, NEARBY, AT_MACHINE};
    for (int level = 1; level <= 2; level++) {
      const float margin = level_ >= level ? HYSTERESIS : 0.0f;
      if (closeness >= threshold[level] - margin) {
        last_seen_[level] = now;
        if (since_[level] < 0) {
          since_[level] = now;
        }
      } else {
        since_[level] = -1;
      }
    }
    for (int level = 2; level >= 1; level--) {
      const bool held = level_ >= level && now - last_seen_[level] <= LEAVE_SEC;
      const bool entered = since_[level] >= 0 && now - since_[level] >= ENTER_SEC;
      if (held || entered) {
        return level;
      }
    }
    return Presence::NOBODY;
  }

  void publish(int level, float closeness)
  {
    if (level == level_) {
      return;
    }
    RCLCPP_INFO(get_logger(), "Presence %d -> %d (closeness %.2f)", level_, level, closeness);
    level_ = level;
    Presence msg;
    msg.stamp = now();
    msg.level = level;
    presence_pub_->publish(msg);
  }

  cv::dnn::Net net_;
  std::thread reader_;
  std::atomic<bool> running_{true};
  std::atomic<bool> detecting_{true};  // until the brain says otherwise
  std::mutex mutex_;
  cv::Mat frame_;           // the newest frame
  double frame_time_ = 0;   // when it arrived
  double last_frame_time_ = -1;

  int level_ = Presence::NOBODY;
  double since_[3] = {-1, -1, -1};          // per level: start of the run at or above it
  double last_seen_[3] = {-1e9, -1e9, -1e9};  // per level: last time at or above it

  rclcpp::Publisher<Presence>::SharedPtr presence_pub_;
  rclcpp::Subscription<std_msgs::msg::Bool>::SharedPtr detect_sub_;
  rclcpp::TimerBase::SharedPtr timer_;
};

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<CameraNode>());
  rclcpp::shutdown();
  return 0;
}
