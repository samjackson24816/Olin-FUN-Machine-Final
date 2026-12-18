#!/usr/bin/env bash
# Run by fun-show.service: pull, build, then run the show. When the show stops (holding the
# spare button 5 s, a crash) systemd runs this again.

# In a function so bash reads the whole file first: the pull may rewrite it.
main() {
  cd "$(dirname "$0")/.." || exit 1
  export PATH="$HOME/.local/bin:$HOME/.pixi/bin:$PATH"
  export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"

  # mpv needs the desktop (Wayland), which comes up after this service at boot.
  until [ -S "$XDG_RUNTIME_DIR/wayland-0" ]; do sleep 1; done
  # Just booted: give the desktop and sound a moment to settle.
  local up
  up="$(cut -d. -f1 /proc/uptime)"
  [ "$up" -lt 90 ] && sleep $((90 - up))

  timeout 60 git pull --ff-only || echo "pull failed, using the code that is here"
  pixi run --frozen build || echo "build failed, running the last good build"
  [ -f install/setup.bash ] || { echo "nothing is built"; sleep 10; exit 1; }

  # Wait for the Teensy, and for any other program (e.g. a serial monitor) to let go of its port.
  local port
  while true; do
    port="$(ls /dev/serial/by-id/usb-Teensyduino_* 2>/dev/null | head -n 1)"
    [ -n "$port" ] && ! fuser -s "$port" 2>/dev/null && break
    sleep 1
  done

  echo "starting the show $(git rev-parse --short HEAD) on $port"
  exec scripts/run_show.sh "$port"
}

main "$@"
