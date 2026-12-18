#!/usr/bin/env bash
# Runs the show on the real machine.

set -euo pipefail
PORT="${1:?usage: $0 <teensy port> [name:=value ...]}"
shift
cd "$(dirname "$0")/.."
export PATH="$HOME/.local/bin:$HOME/.pixi/bin:$PATH"

# UDP only, no shared memory
export FASTDDS_BUILTIN_TRANSPORTS=UDPv4

# Over SSH there is no desktop session, so point mpv at the Pi's screen and sound.
export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"
if [ -z "${WAYLAND_DISPLAY:-}" ] && [ -S "$XDG_RUNTIME_DIR/wayland-0" ]; then
  export WAYLAND_DISPLAY=wayland-0
fi

# Stop WirePlumber suspending the USB adapter: waking it cuts off the start of the next clip.
RULE=scripts/wireplumber/51-usb-audio-no-suspend.conf
WP_DIR="$HOME/.config/wireplumber/wireplumber.conf.d"
if ! cmp -s "$RULE" "$WP_DIR/$(basename "$RULE")"; then
  mkdir -p "$WP_DIR"
  cp "$RULE" "$WP_DIR/"
  systemctl --user restart wireplumber || echo "could not restart WirePlumber" >&2
  sleep 2
fi

# Quiet noise bed so the adapter never goes into sleep mode
SHOW_PID=$$
(
  scripts/keep_audio_awake.sh > /dev/null 2>&1 < /dev/null &
  NOISE_PID=$!
  while kill -0 "$SHOW_PID" 2>/dev/null && kill -0 "$NOISE_PID" 2>/dev/null; do sleep 1; done
  kill "$NOISE_PID" 2>/dev/null || true
) &

source scripts/audio_sink.sh

# PipeWire's pulse/ device mixes sounds
# v4l2m2m-copy is the Pi's hardware video decoder, which we want to make sure we use to save on memory
# --frozen keeps pixi from changing pixi.lock, which would block the next git pull.
# ROS setup does not work with 'set -u', so use a new shell.
exec pixi run --frozen bash -c \
  'source install/setup.bash && exec ros2 launch fun_bringup scenes.launch.xml "$@"' \
  launch use_sim:=false matrix_hw:=true camera:=true "port:=$PORT" \
  "media_dir:=$PWD/clipped_footage" "audio_device:=pulse/$AUDIO_SINK" hwdec:=v4l2m2m-copy "$@"
