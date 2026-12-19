#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds generated/advent/16/gameplay.mp4 (about 34 s) and shenanigans.mp4 (about 21 s), the
# playtest highlights of video 16 (1920x1080, 60 fps), from four server recordings of the 12-15
# playtest, in 10 captures joined by gameplay_edit.json and shenanigans_edit.json (hard cuts within
# a map, a 200 ms fade through black on a map change):
# - s1, drop: tumi chips Busch with two pistol rounds from 64 m, then discs him;
# - s2, rabbit hole: Busch blasts imot into the air, then midairs him from 37.5 m;
# - s3, arx novena: tumi's impact impulse grenade knocks the flag out of Katar's hands, the
#   bullet cam on the grenade; a fixed camera on Katar cratering and tumi returning the flag;
# - s4, dangerous crossing: Katar carrying the flag midairs Busch, captures, then midairs imot;
# - s5, dangerous crossing, in shenanigans.mp4: imot's sped-up climb on three rubber grenade
#   bounces, then Peero's two discs from his first person, the bullet cam, a camera that stops below the hit and turns onto imot;
# - s6, drop: imot's 82.2 m disc on tumi in his first person.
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
r_rabbit="$replays/20261215-192925-ubd_rabbit_hole-server-low.replay.ubd"

bazel build //src/unbound/app:main

source tools/capture/advent/config.sh
advent_config "$config"
for l in x0.25 x0.3 x0.4 x0.5 x3 x4; do python3 tools/capture/advent/speed_mark.py "$out/marks/$l.png" "$l"; done

# capture NAME REPLAY FROM TO TRACK HUD: captures and muxes $out/NAME.mp4.
capture() {
    rm -rf "$out/cap_$1" "$out/$1.mp4"
    ./play --config-dir "$config" --replay "$2" --capture "$out/cap_$1" \
        --capture-from "$3" --capture-to "$4" --capture-track "$here/$5.track.ubd" --capture-hud "$6"
    python3 tools/capture/mux.py "$out/cap_$1" "$out/$1.mp4"
}

capture s1 "$r_drop1" 490400 493900 s1 ego
capture s2 "$r_rabbit" 3136800 3141000 s2 ego
capture s3_pov1 "$r_arx" 1689870 1693380 s3 ego
capture s3_ride "$r_arx" 1693380 1693770 s3 killfeed
capture s3_after "$r_arx" 1693770 1700400 s3 killfeed
capture s4 "$r_dc" 317200 325000 s4 ego
capture s5_climb "$r_dc" 129700 171000 s5_climb killfeed
capture s5_pov "$r_dc" 170500 173420 s5 ego
capture s5_tp "$r_dc" 173420 176250 s5 killfeed
capture s6 "$r_drop1" 351270 354600 s6 ego

python3 tools/clip_edit/edit.py "$here/gameplay_edit.json" "$out/gameplay.mp4"
python3 tools/clip_edit/edit.py "$here/shenanigans_edit.json" "$out/shenanigans.mp4"

# still CLIP FRAME NAME: frame FRAME of $out/CLIP.mp4 to $out/stills/NAME.png.
still() { mkdir -p "$out/stills"; ffmpeg -v error -y -i "$out/$1.mp4" -vf "select=eq(n\,$2)" -frames:v 1 "$out/stills/$3.png"; }
still s1 178 s1_492600
still s1 208 s1_492750
still s2 130 s2_3138890
still s2 242 s2_3140030
still s2 286 s2_3140250
still s3_pov1 216 s3_pov1_1693370
still s3_ride 33 s3_ride_1693600
still s3_after 20 s3_after_1693900
still s3_after 140 s3_after_1695600
still s3_after 200 s3_after_1697800
still s3_after 264 s3_after_1700000
still s3_after 276 s3_after_1700100
still s4 126 s4_318920
still s4 136 s4_318970
still s4 279 s4_320610
still s4 508 s4_324040
still s4 518 s4_324090
still s5_climb 96 s5_climb_131300
still s5_climb 330 s5_climb_141950
still s5_climb 652 s5_climb_158750
still s5_climb 498 s5_climb_152000
still s5_climb 808 s5_climb_168000
still s5_pov 107 s5_pov_172280
still s5_pov 197 s5_pov_173400
still s5_tp 90 s5_tp_174700
still s5_tp 171 s5_tp_175850
still s5_tp 195 s5_tp_175950
still s5_tp 219 s5_tp_176050
still s5_tp 265 s5_tp_176250
still s6 143 s6_353270
still s6 277 s6_353940
still s6 320 s6_354400
still gameplay 540 gameplay_mark_x0.3
still shenanigans 180 shenanigans_mark_x4
