#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds generated/advent/17/gameplay.mp4, the playtest highlights of video 17 (about 45 s,
# 1920x1080, 60 fps), from three server recordings of the 12-15 playtest, in 11 captures joined
# by gameplay_edit.json (hard cuts within a map, a 200 ms fade through black on a map change):
# - s1, drop: imot's two impaler M rounds into tumi from about 40 m;
# - s2, arx novena: imot grabs the flag in the air at 61.7 m/s, takes two hits and keeps it, the run home at 400 % and the capture;
# - s3, dangerous crossing: Busch's disc kills Katar from 37.5 m, a short bullet cam, then
#   Busch's first person through his own death;
# - s4, arx novena: tumi's impaler S pair stops vorpalkitty's 30 m/s run;
# - s5, arx novena: tumi's 3.66 s flag pass to Busch, Busch's catch and capture;
# - s6, drop: Busch's 65.7 m midair mortar on tumi, the bullet cam, a fixed camera on the blast
#   and an instant replay.
#
# First-person captures use the HUD set ego, all others killfeed (tools/capture/advent/config.sh).
# The replays are not tracked: they are read from replays/ of the main checkout, also when this
# runs in a worktree. Each capture opens a hidden window and needs a display. Everything is
# written under generated/advent/17/ of the checkout this runs in, the stills to its stills/.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

here=tools/capture/advent/17
out=generated/advent/17
config="$out/config"
replays="$(git rev-parse --path-format=absolute --git-common-dir)/../replays"
r_drop1="$replays/20261215-202700-ubd_drop-server-low.replay.ubd"
r_arx="$replays/20261215-204411-arx_novena_ta-server-low.replay.ubd"
r_dc="$replays/20261215-220625-dangerous_crossing_t1-server-low.replay.ubd"

bazel build //src/unbound/app:main

source tools/capture/advent/config.sh
advent_config "$config"
python3 tools/capture/advent/speed_mark.py "$out/marks/x0.3.png" x0.3
python3 tools/capture/advent/speed_mark.py "$out/marks/x4.png" x4
python3 tools/capture/advent/speed_mark.py "$out/marks/x0.4.png" x0.4
python3 tools/capture/advent/speed_mark.py "$out/marks/x0.25.png" x0.25
python3 tools/capture/advent/speed_mark.py "$out/marks/x0.5.png" x0.5

# capture NAME REPLAY FROM TO TRACK HUD: captures and muxes $out/NAME.mp4.
capture() {
    rm -rf "$out/cap_$1" "$out/$1.mp4"
    ./play --config-dir "$config" --replay "$2" --capture "$out/cap_$1" \
        --capture-from "$3" --capture-to "$4" --capture-track "$here/$5.track.ubd" --capture-hud "$6"
    python3 tools/capture/mux.py "$out/cap_$1" "$out/$1.mp4"
}

capture s1 "$r_drop1" 932400 935800 s1 ego
capture s2 "$r_arx" 3379140 3414000 s2 ego
capture s3_pov1 "$r_dc" 803600 805390 s3 ego
capture s3_ride "$r_dc" 805390 805620 s3 killfeed
capture s3_pov2 "$r_dc" 805620 807140 s3 ego
capture s4 "$r_arx" 4063600 4066800 s4 ego
capture s5_throw "$r_arx" 3605400 3607250 s5 killfeed
capture s5_catch "$r_arx" 3607250 3612830 s5 ego
capture s6_pov "$r_drop1" 660600 662840 s6 ego
capture s6_tp "$r_drop1" 662840 664700 s6 killfeed
capture s6_replay "$r_drop1" 662840 663900 s6_replay killfeed

python3 tools/clip_edit/edit.py "$here/gameplay_edit.json" "$out/gameplay.mp4"

# still CLIP FRAME NAME: frame FRAME of $out/CLIP.mp4 to $out/stills/NAME.png.
still() { mkdir -p "$out/stills"; ffmpeg -v error -y -i "$out/$1.mp4" -vf "select=eq(n\,$2)" -frames:v 1 "$out/stills/$3.png"; }
still s1 131 s1_934220
still s1 213 s1_934630
still s2 150 s2_3381640
still s2 253 s2_3383350
still s2 492 s2_3398000
still s2 796 s2_3413340
still s3_pov1 128 s3_pov1_805370
still s3_ride 42 s3_ride_805600
still s3_pov2 101 s3_pov2_807100
still s4 129 s4_4065380
still s4 187 s4_4065670
still s5_throw 108 s5_throw_3606900
still s5_catch 0 s5_catch_3607250
still s5_catch 233 s5_catch_3610520
still s5_catch 412 s5_catch_3612780
still s6_pov 155 s6_pov_662820
still s6_tp 88 s6_tp_663500
still s6_tp 112 s6_tp_663620
still s6_replay 43 s6_replay_663200
still s6_replay 93 s6_replay_663620
still gameplay 180 gameplay_mark_x0.3
still gameplay 720 gameplay_mark_x4
