#!/usr/bin/env bash
# On the Pi run pixi run install-services. Runs the show at boot, and starts it now.
set -euo pipefail
REPO="$(cd "$(dirname "$0")/../.." && pwd)"
mkdir -p ~/.config/systemd/user
sed "s|REPO|$REPO|g" "$REPO/scripts/service/fun-show.service" > ~/.config/systemd/user/fun-show.service

# User services start at boot without a login only with lingering on.
[ "$(loginctl show-user "$USER" -p Linger --value 2>/dev/null)" = yes ] || sudo loginctl enable-linger "$USER"

systemctl --user daemon-reload
systemctl --user enable fun-show
systemctl --user restart fun-show
