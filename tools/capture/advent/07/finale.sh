#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the footage of advent video 07's finale: two captures of the developer's leaky-tube run on
# ubdev_rolling_hills, read from replays/20261211-120631-ubdev_rolling_hills-server-low.replay.ubd in
# the main checkout (git-ignored). A missing replay stops the script with "finale: missing <path>".
# - finale_pov: the developer's first person, 12000-15000, 1920x1080 with the ego HUD;
# - finale_stay: a fixed eye on the tube's axis, 15000-18000, 1920x1080 without HUD.
# Each capture opens a hidden window and needs a display. Everything is written under
# generated/advent/07/ of the checkout this runs in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
source tools/capture/advent/config.sh

bazel build //src/unbound/app:main
advent_config generated/advent/07/config

R="$(git rev-parse --path-format=absolute --git-common-dir)/../replays/20261211-120631-ubdev_rolling_hills-server-low.replay.ubd"
if [[ ! -f "$R" ]]; then
    echo "finale: missing $R" >&2
    exit 1
fi

finale_capture() {
    rm -rf "generated/advent/07/cap_$1"
    ./play --config-dir generated/advent/07/config --replay "$R" --capture "generated/advent/07/cap_$1" \
        --capture-hud "$2" --capture-size 1920x1080 \
        --capture-track "tools/capture/advent/07/$1.track.ubd" --capture-from "$3" --capture-to "$4"
    python3 tools/capture/mux.py "generated/advent/07/cap_$1" "generated/advent/07/$1.mp4"
}

finale_capture finale_pov ego 12000 15000
finale_capture finale_stay no 15000 18000
