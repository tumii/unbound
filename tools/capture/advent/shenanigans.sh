#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds generated/advent/NN/shenanigans.mp4 (1920x1080, 60 fps) for NN in 02 03 04 05, or for the
# one NN given as the argument: the "... and shenanigans" sections of advent videos 2 to 5, each a
# single capture from 20261202-214646-ubd_drop-client-low.ubreplay with the camera track
# tools/capture/advent/NN/shenanigans.track and no HUD:
# - 02: tumi swings imot round on a tether hooked to imot (500600 to 506100, 5.50 s);
# - 03: imot does donuts round a small orb and is flung away (1574000 to 1579400, 5.40 s);
# - 04: imot's highest rubber jump, sped up after the bounce (164400 to 176400, 4.56 s);
# - 05: the three-way grapple merry-go-round (669540 to 675040, 5.50 s).
#
# The replay is not tracked: it is read from replays/ of the main checkout, also when this runs in
# a worktree. Each NN uses the config directory generated/advent/NN/config (the shipped defaults
# with self_view = high and the no, pov and video HUD sets), filled when its no.hud.cfg is missing.
# Each capture opens a hidden window and needs a display. Everything is written under
# generated/advent/NN/ of the checkout this runs in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

if [ "$#" -eq 0 ]; then
    sections=(02 03 04 05)
elif [ "$#" -eq 1 ] && [[ "$1" =~ ^0[2-5]$ ]]; then
    sections=("$1")
else
    echo "usage: tools/capture/advent/shenanigans.sh [02|03|04|05]" >&2
    exit 2
fi

replays="$(git rev-parse --path-format=absolute --git-common-dir)/../replays"
replay="$replays/20261202-214646-ubd_drop-client-low.ubreplay"

bazel build //src/unbound/app:main

for nn in "${sections[@]}"; do
    case "$nn" in
        02) from=500600 to=506100 ;;
        03) from=1574000 to=1579400 ;;
        04) from=164400 to=176400 ;;
        05) from=669540 to=675040 ;;
    esac
    out="generated/advent/$nn"
    config="$out/config"
    if [ ! -f "$config/no.hud.cfg" ]; then
        mkdir -p "$config"
        cp configs/default.*.cfg configs/no.hud.cfg configs/pov.hud.cfg configs/video.hud.cfg "$config/"
        for file in configs/default.*.cfg; do
            kind="${file#configs/default.}"
            sed 's/^self_view = .*/self_view = high/' "$file" > "$config/player.$kind"
        done
    fi
    rm -rf "$out/cap_shenanigans"
    ./play --config-dir "$config" --replay "$replay" --capture "$out/cap_shenanigans" \
        --capture-from "$from" --capture-to "$to" \
        --capture-track "tools/capture/advent/$nn/shenanigans.track" --capture-hud no
    python3 tools/capture/mux.py "$out/cap_shenanigans" "$out/shenanigans.mp4"
done
