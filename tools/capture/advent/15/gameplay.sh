#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds generated/advent/15/gameplay.mp4, the playtest highlights of video 15 (about 45 s,
# 1920x1080, 60 fps), from four server recordings of the 12-15 playtest, in 14 captures joined
# by gameplay_edit.json (hard cuts within a map, a 200 ms fade through black on a map change):
# - s1, rabbit hole: imot's disc meets tumi head-on;
# - s2, drop: Katar discs vorpalkitty out of the air from 40.3 m;
# - s3, arx novena: Busch hits Katar's flight from 50.8 m, first person, then the bullet cam;
# - s4, dangerous crossing: three quick cuts of tumi midairing vorpalkitty, tumi's miss, then
#   vorpalkitty's grab in first person and the capture;
# - s5, arx novena: imot and tumi trade kills 170 ms apart, then an instant replay;
# - s6, rabbit hole: tumi's 131.6 m midair disc on Busch, the bullet cam, then a fixed camera on Busch.
#
# First-person captures use the HUD set ego, all others killfeed (tools/capture/advent/config.sh).
# The replays are not tracked: they are read from replays/ of the main checkout, also when this
# runs in a worktree. Each capture opens a hidden window and needs a display. Everything is
# written under generated/advent/15/ of the checkout this runs in, the stills to its stills/.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

here=tools/capture/advent/15
out=generated/advent/15
config="$out/config"
replays="$(git rev-parse --path-format=absolute --git-common-dir)/../replays"
r_rabbit="$replays/20261215-192925-ubd_rabbit_hole-server-low.replay.ubd"
r_drop2="$replays/20261215-215501-ubd_drop-server-low.replay.ubd"
r_arx="$replays/20261215-204411-arx_novena_ta-server-low.replay.ubd"
r_dc="$replays/20261215-220625-dangerous_crossing_t1-server-low.replay.ubd"

bazel build //src/unbound/app:main

source tools/capture/advent/config.sh
advent_config "$config"
python3 tools/capture/advent/speed_mark.py "$out/marks/x0.3.png" x0.3
python3 tools/capture/advent/speed_mark.py "$out/marks/x0.4.png" x0.4
python3 tools/capture/advent/speed_mark.py "$out/marks/x0.25.png" x0.25
python3 tools/capture/advent/speed_mark.py "$out/marks/x0.5.png" x0.5
python3 tools/capture/advent/speed_mark.py "$out/marks/x3.png" x3

# capture NAME REPLAY FROM TO TRACK HUD: captures and muxes $out/NAME.mp4.
capture() {
    rm -rf "$out/cap_$1" "$out/$1.mp4"
    ./play --config-dir "$config" --replay "$2" --capture "$out/cap_$1" \
        --capture-from "$3" --capture-to "$4" --capture-track "$here/$5.track.ubd" --capture-hud "$6"
    python3 tools/capture/mux.py "$out/cap_$1" "$out/$1.mp4"
}

capture s1 "$r_rabbit" 3257600 3261200 s1 ego
capture s2 "$r_drop2" 54400 57980 s2 ego
capture s3_pov "$r_arx" 2543600 2545510 s3 ego
capture s3_tp "$r_arx" 2545510 2546900 s3 killfeed
# ISSUE 26-12-16-08 m1 shows vorpalkitty already carrying the flag
capture s4_m1 "$r_dc" 149590 152300 s4_m1 ego
capture s4_m2 "$r_dc" 199720 202500 s4_m2 ego
capture s4_m3 "$r_dc" 282690 285400 s4_m3 ego
capture s4_tumi "$r_dc" 594880 597240 s4_tumi ego
capture s4_pov "$r_dc" 596240 610800 s4 ego
capture s4_cap "$r_dc" 610800 612000 s4 killfeed
capture s5 "$r_arx" 2873500 2875980 s5 ego
capture s5_replay "$r_arx" 2875400 2876400 s5_replay killfeed
capture s6_pov "$r_rabbit" 2399000 2401390 s6 ego
capture s6_tp "$r_rabbit" 2401390 2403000 s6 killfeed

python3 tools/clip_edit/edit.py "$here/gameplay_edit.json" "$out/gameplay.mp4"

# still CLIP FRAME NAME: frame FRAME of $out/CLIP.mp4 to $out/stills/NAME.png.
still() { mkdir -p "$out/stills"; ffmpeg -v error -y -i "$out/$1.mp4" -vf "select=eq(n\,$2)" -frames:v 1 "$out/stills/$3.png"; }
still s1 193 s1_3260060
still s2 216 s2_56770
still s3_tp 55 s3_tp_2545800
still s4_m1 137 m1_151880
still s4_m2 141 m2_202070
still s4_m3 138 m3_284990
still s4_tumi 150 s4_tumi_597040
still s4_pov 156 s4_pov_598430
still s5 278 s5_2875960
still s5_replay 120 s5_replay_2875900
still s5_replay 192 s5_replay_2876200
still s6_tp 88 s6_tp_2402200
still gameplay 180 gameplay_mark_x0.3
still gameplay 1560 gameplay_mark_x3
