#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds generated/advent/NN/shenanigans.mp4 (1920x1080, 60 fps) for NN in 02 03 04 05, or for the
# one NN given as the argument: the "... and shenanigans" sections of advent videos 2 to 5, from
# 20261202-214646-ubd_drop-client-low.replay.ubd. 02, 03 and 05 are a single capture with the camera
# track tools/capture/advent/NN/shenanigans.track.ubd and no HUD; 04 is three captures, muxed to
# generated/advent/04/shenanigans_04_1..3.mp4 and joined by clip_edit with
# tools/capture/advent/04/shenanigans_edit.json:
# - 02: tumi swings imot round on a tether hooked to imot (498600 to 506100, 7.50 s);
# - 03: imot does donuts round a small orb and is flung away (1574000 to 1579400, 5.40 s);
# - 04: imot's highest rubber jump, sped up after the bounce (shenanigans.track.ubd, 164400 to 172000,
#   no HUD, 3.46 s); imot's first person through the rubber-grenade throw that catapults him
#   forward (shenanigans_pov.track.ubd, 85960 to 88200, ego HUD, 2.24 s); a fixed ground eye on that
#   catapult (shenanigans_ground.track.ubd, 87000 to 89000, no HUD, 2.00 s);
# - 05: the three-way grapple merry-go-round (669540 to 675040, 5.50 s).
#
# The replay is not tracked: it is read from replays/ of the main checkout, also when this runs in
# a worktree. Each NN uses the config directory generated/advent/NN/config, written by
# advent_config (tools/capture/advent/config.sh).
# Each capture opens a hidden window and needs a display. Everything is written under
# generated/advent/NN/ of the checkout this runs in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
source tools/capture/advent/config.sh

if [ "$#" -eq 0 ]; then
    sections=(02 03 04 05)
elif [ "$#" -eq 1 ] && [[ "$1" =~ ^0[2-5]$ ]]; then
    sections=("$1")
else
    echo "usage: tools/capture/advent/shenanigans.sh [02|03|04|05]" >&2
    exit 2
fi

replays="$(git rev-parse --path-format=absolute --git-common-dir)/../replays"
replay="$replays/20261202-214646-ubd_drop-client-low.replay.ubd"

bazel build //src/unbound/app:main

# capture <nn> <cap> <mp4> <from> <to> <track> <hud>: one capture of the replay into
# generated/advent/<nn>/<cap>, muxed to generated/advent/<nn>/<mp4>.
capture() {
    local out="generated/advent/$1"
    rm -rf "${out:?}/$2"
    ./play --config-dir "$out/config" --replay "$replay" --capture "$out/$2" \
        --capture-from "$4" --capture-to "$5" \
        --capture-track "tools/capture/advent/$1/$6" --capture-hud "$7"
    python3 tools/capture/mux.py "$out/$2" "$out/$3"
}

for nn in "${sections[@]}"; do
    advent_config "generated/advent/$nn/config"
    case "$nn" in
        02) capture 02 cap_shenanigans shenanigans.mp4 498600 506100 shenanigans.track.ubd no ;;
        03) capture 03 cap_shenanigans shenanigans.mp4 1574000 1579400 shenanigans.track.ubd no ;;
        04)
            capture 04 cap_shenanigans_1 shenanigans_04_1.mp4 164400 172000 shenanigans.track.ubd no
            capture 04 cap_shenanigans_2 shenanigans_04_2.mp4 85960 88200 shenanigans_pov.track.ubd ego
            capture 04 cap_shenanigans_3 shenanigans_04_3.mp4 87000 89000 shenanigans_ground.track.ubd no
            python3 tools/clip_edit/edit.py tools/capture/advent/04/shenanigans_edit.json \
                generated/advent/04/shenanigans.mp4
            ;;
        05) capture 05 cap_shenanigans shenanigans.mp4 669540 675040 shenanigans.track.ubd no ;;
    esac
done
