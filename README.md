# Olin FUN Machine

Final repo for the Olin FUN Machine, Principles of Integrated Engineering 2026.

This repo is contains the slimmed-down, simplified, and cleaned-up code from our project.  We decided to create a final repo because our original version control system was very messy and convoluted.  We have documented our development process extensively on our website.

An interactive prank machine. A Raspberry Pi runs the show using ROS 2. A Teensy 4.1 reads the buttons, sliders and sensors and drives the motors and lights. The show is described scene by scene in [docs/Script.md](docs/Script.md), and the Pi-Teensy serial protocol is in [docs/pi-teensy-protocol.md](docs/pi-teensy-protocol.md).

## Layout

- `src/fun_interfaces`: ROS messages and the PlayClip action
- `src/fun_core`: the scene state machine and one class per scene
- `src/fun_hardware`: nodes for the Teensy, clip playback (mpv), LED matrix, button LEDs and camera
- `src/fun_bringup`: the launch file
- `firmware/teensy`: Teensy firmware
- `scripts`: starting the show on the Pi, and one-time setup
- `clipped_footage`: the show's videos and sounds

## Commands

Run these from the repo folder on the Pi.

```
pixi run build              # build everything
pixi run clean              # delete the build
pixi run upload-teensy      # flash the Teensy (turn the 12 V supply off first)
pixi run setup-pi           # one time: install mpv and let the root-only nodes run
pixi run install-services   # one time: start the show at boot
pixi run show-start         # run the show, with reset logic
pixi run show-logs          # follow the show's log
```

To set up a new Pi, run `build`, `setup-pi`, `upload-teensy` and `install-services`, in that order.
