#pragma once

#include <string>
#include <vector>

namespace fun_hardware
{

// A serial port for text lines, at 115200 baud. Never blocks.
class SerialPort
{
public:
  SerialPort() = default;
  ~SerialPort();
  SerialPort(const SerialPort &) = delete;
  SerialPort & operator=(const SerialPort &) = delete;

  bool open(const std::string & path);  // false if it fails
  void close();
  bool is_open() const;

  bool write_line(const std::string & line);  // sends line + "\n"

  // Every complete line received so far, without the line ending.
  // Closes the port if the device was unplugged.
  std::vector<std::string> read_lines();

private:
  int fd_ = -1;          // -1 = not open
  std::string pending_;  // received text not ending in "\n" yet
};

}  // namespace fun_hardware
