#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds generated/advent/16/gameplay.mp4, the playtest highlights of video 16 (about 52 s,
# 1920x1080, 60 fps), from three server recordings of the 12-15 playtest, in 11 captures joined
# by gameplay_edit.json (hard cuts within a map, a 200 ms fade through black on a map change):
# - s1, drop: tumi chips Busch with two pistol rounds from 64 m, then discs him;
# - s2, arx novena: tumi's impact impulse grenade knocks the flag out of Katar's hands, the
#   bullet cam on the grenade; a fixed camera on Katar cratering and tumi returning the flag;
# - s3, dangerous crossing: Katar carrying the flag midairs Busch, captures, then midairs imot;
# - s4, dangerous crossing: imot's sped-up climb on three rubber grenade bounces, then Peero's
#   368.4 m disc hit on him, over his shoulder, then the bullet cam;
# - s5, drop: imot's 82.2 m disc on tumi, the bullet cam and an instant replay.
#
# First-person captures use the HUD set ego, all others killfeed (tools/capture/advent/config.sh).
# The replays are not tracked: they are read from replays/ of the main checkout, also when this
# runs in a worktree. Each capture opens a hidden window and needs a display. Everything is
# written under generated/advent/16/ of the checkout this runs in, the stills to its stills/.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

here=tools/capture/advent/16
out=generated/advent/16
config="$out/config"
replays="$(git rev-parse --path-format=absolute --git-common-dir)/../replays"
r_drop1="$replays/20261215-202700-ubd_drop-server-low.replay.ubd"
r_arx="$replays/20261215-204411-arx_novena_ta-server-low.replay.ubd"
r_dc="$replays/20261215-220625-dangerous_crossing_t1-server-low.replay.ubd"

bazel build //src/unbound/app:main

source tools/capture/advent/config.sh
advent_config "$config"

# capture NAME REPLAY FROM TO TRACK HUD: captures and muxes $out/NAME.mp4.
capture() {
    rm -rf "$out/cap_$1" "$out/$1.mp4"
    ./play --config-dir "$config" --replay "$2" --capture "$out/cap_$1" \
        --capture-from "$3" --capture-to "$4" --capture-track "$here/$5.track.ubd" --capture-hud "$6"
    python3 tools/capture/mux.py "$out/cap_$1" "$out/$1.mp4"
}

capture s1 "$r_drop1" 490400 493900 s1 ego
capture s2_pov1 "$r_arx" 1689870 1693380 s2 ego
capture s2_ride "$r_arx" 1693380 1693770 s2 killfeed
capture s2_after "$r_arx" 1693770 1700400 s2 killfeed
capture s3 "$r_dc" 317200 325000 s3 ego
capture s4_climb "$r_dc" 129700 171000 s4_climb killfeed
capture s4_pov "$r_dc" 171800 173420 s4 killfeed
capture s4_tp "$r_dc" 173420 177300 s4 killfeed
capture s5_pov "$r_drop1" 352270 353290 s5 ego
capture s5_tp "$r_drop1" 353290 355000 s5 killfeed
capture s5_replay "$r_drop1" 353290 353940 s5_replay killfeed

python3 tools/clip_edit/edit.py "$here/gameplay_edit.json" "$out/gameplay.mp4"

# still CLIP FRAME NAME: frame FRAME of $out/CLIP.mp4 to $out/stills/NAME.png.
still() { mkdir -p "$out/stills"; ffmpeg -v error -y -i "$out/$1.mp4" -vf "select=eq(n\,$2)" -frames:v 1 "$out/stills/$3.png"; }
still s1 178 s1_492600
still s1 208 s1_492750
still s2_pov1 216 s2_pov1_1693370
still s2_ride 33 s2_ride_1693600
still s2_after 20 s2_after_1693900
still s2_after 140 s2_after_1695600
still s2_after 200 s2_after_1697800
still s2_after 264 s2_after_1700000
still s2_after 276 s2_after_1700100
still s3 126 s3_318920
still s3 136 s3_318970
still s3 279 s3_320610
still s3 508 s3_324040
still s3 518 s3_324090
still s4_pov 119 s4_pov_173400
still s4_climb 96 s4_climb_131300
still s4_climb 330 s4_climb_141950
still s4_climb 652 s4_climb_158750
still s4_climb 498 s4_climb_152000
still s4_climb 808 s4_climb_168000
still s4_tp 90 s4_tp_174700
still s4_tp 229 s4_tp_176100
still s5_pov 83 s5_pov_353270
still s5_tp 82 s5_tp_353930
still s5_tp 109 s5_tp_354100
still s5_replay 37 s5_replay_353600
