#!/usr/bin/env bash
# Compile and upload firmware/teensy to the Teensy 4.1, then open the serial monitor.
# remember that the electromagnet turns on when the program boots


set -euo pipefail
FQBN=teensy:avr:teensy41
SKETCH="$(dirname "$0")/../firmware/teensy"

UPLOAD_PORT="$(arduino-cli board list | awk '$2 == "teensy" { print $1; exit }')"
[ -n "$UPLOAD_PORT" ] || { echo "No Teensy found. Check the USB cable or press the Teensy's button." >&2; exit 1; }


arduino-cli compile --fqbn "$FQBN" "$SKETCH"

# If this fails, Teensy Loader still has the firmware and flashes it when the button is pressed.
arduino-cli upload --fqbn "$FQBN" -p "$UPLOAD_PORT" "$SKETCH" || echo "Upload failed: press the Teensy's button."
read -r -p "When Teensy Loader is done, press Enter to open the serial monitor... "

shopt -s nullglob
PORTS=(/dev/cu.usbmodem* /dev/ttyACM*)
[ "${#PORTS[@]}" -eq 1 ] || { echo "Expected one USB serial port, found: ${PORTS[*]:-none}" >&2; exit 1; }
echo "Type a command (try PING). Ctrl+C quits."
exec arduino-cli monitor -p "${PORTS[0]}" --config baudrate=115200
