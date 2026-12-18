#!/usr/bin/env bash
# One-time Pi setup: pixi run setup-pi (after pixi run build)
set -euo pipefail
[ "$(id -u)" -eq 0 ] || { echo "Run with sudo: pixi run setup-pi" >&2; exit 1; }

USER_NAME="${SUDO_USER:-pi}"
BIN="$(cd "$(dirname "$0")/.." && pwd)/install/fun_hardware/lib/fun_hardware"
[ -e "$BIN/button_led_node" ] && [ -e "$BIN/matrix_node" ] || { echo "Build first: pixi run build" >&2; exit 1; }

command -v mpv >/dev/null || apt-get install -y mpv

# Real-time priority for PipeWire, so a busy CPU doesn't make the sound choppy. Needs a reboot.
getent group pipewire >/dev/null && usermod -aG pipewire "$USER_NAME"

# button_led_node and matrix_node need root for /dev/mem. Let the launch file start just these
# two with sudo, no password. SETENV passes them the ROS environment (sudo -E).
TMP="$(mktemp)"
echo "$USER_NAME ALL=(root) NOPASSWD:SETENV: $BIN/button_led_node, $BIN/matrix_node" > "$TMP"
visudo -cf "$TMP" >/dev/null || { echo "Generated sudoers rule is invalid" >&2; exit 1; }
install -m 0440 "$TMP" /etc/sudoers.d/fun-machine
rm -f "$TMP"
cat /etc/sudoers.d/fun-machine
