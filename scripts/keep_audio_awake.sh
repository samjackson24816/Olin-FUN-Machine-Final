#!/usr/bin/env bash
# Plays pink noise at -70 dBFS forever, so the USB audio adapter never mutes itself in silence
# and clips the start of the next sound. run_show.sh starts it.
set -euo pipefail
export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"
source "$(dirname "$0")/audio_sink.sh"

NOISE="$HOME/.cache/fun_keepawake.wav"
if [ ! -f "$NOISE" ]; then
  mkdir -p "$(dirname "$NOISE")"
  # This noise measures -20.1 dBFS , so -49.9 dB brings it to -70.
  ffmpeg -v error -y -f lavfi -i "anoisesrc=color=pink:sample_rate=48000:duration=10:amplitude=0.5:seed=1" \
    -af volume=-49.9dB -ac 2 -c:a pcm_s24le "$NOISE"
fi
exec mpv --no-config --really-quiet --no-video --loop-file=inf --audio-device="pulse/$AUDIO_SINK" "$NOISE"
