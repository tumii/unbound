#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds generated/advent/17/shenanigans.mp4 (about 13.9 s, 1920x1080, 60 fps) from the 12-15
# arx recording: tumi's first person as he brings the flag in and asks Busch to take it, Busch's
# first person as he boom-blasts tumi off the stand, then a fixed camera replaying the pass, the
# blast, tumi's crater and Busch's catch and capture. Three captures (sh_tumi, sh_busch,
# sh_replay) with hard cuts by shenanigans_edit.json, which puts the speed marks on. The two
# voice lines come from the shipped CORE stand-in pack (tumi and Busch are team 1) and are
# mixed into the first-person captures, because the match recorded none.
# The replay is read from replays/ of the main checkout; the captures need a display. Writes
# under generated/advent/17/, the stills to its stills/.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

here=tools/capture/advent/17
out=generated/advent/17
config="$out/config"
replays="$(git rev-parse --path-format=absolute --git-common-dir)/../replays"
r_arx="$replays/20261215-204411-arx_novena_ta-server-low.replay.ubd"

bazel build //src/unbound/app:main

source tools/capture/advent/config.sh
advent_config "$config"
python3 tools/capture/advent/speed_mark.py "$out/marks/x0.4.png" x0.4
python3 tools/capture/advent/speed_mark.py "$out/marks/x0.5.png" x0.5

# capture NAME FROM TO HUD: captures $out/NAME.mp4 from R_ARX with $here/NAME.track.ubd.
capture() {
    rm -rf "$out/cap_$1" "$out/$1.mp4"
    ./play --config-dir "$config" --replay "$r_arx" --capture "$out/cap_$1" \
        --capture-from "$2" --capture-to "$3" --capture-track "$here/$1.track.ubd" --capture-hud "$4"
    python3 tools/capture/mux.py "$out/cap_$1" "$out/$1.mp4"
}

# voice CLIP WAV AT_MS: $out/CLIP.mp4 with WAV mixed in from video ms AT_MS, as $out/CLIP_voiced.mp4.
voice() {
    ffmpeg -v error -y -i "$out/$1.mp4" -i "$2" -filter_complex \
        "[1:a]aformat=channel_layouts=stereo,adelay=$3:all=1[v];[0:a][v]amix=inputs=2:duration=first:normalize=0[a]" \
        -map 0:v -map "[a]" -c:v copy -c:a aac -b:a 192k -movflags +faststart "$out/$1_voiced.mp4"
}

capture sh_tumi 3603000 3606900 ego
capture sh_busch 3606900 3608100 ego
capture sh_replay 3606500 3613300 killfeed
voice sh_tumi sounds/voice/standin_core/take_flag.wav 1000
voice sh_busch sounds/voice/standin_core/thanks.wav 1000

python3 tools/clip_edit/edit.py "$here/shenanigans_edit.json" "$out/shenanigans.mp4"

# still CLIP FRAME NAME: frame FRAME of $out/CLIP.mp4 to $out/stills/NAME.png.
still() { mkdir -p "$out/stills"; ffmpeg -v error -y -i "$out/$1.mp4" -vf "select=eq(n\,$2)" -frames:v 1 "$out/stills/$3.png"; }
still sh_tumi 60 sh_tumi_3604000
still sh_tumi 232 sh_tumi_3606870
still sh_busch 33 sh_busch_3607120
still sh_busch 90 sh_busch_3607500
still sh_replay 25 sh_replay_3606870
still sh_replay 55 sh_replay_3607120
still sh_replay 195 sh_replay_3608990
still sh_replay 288 sh_replay_3610530
still sh_replay 417 sh_replay_3612690
still sh_replay 450 sh_replay_3613240
still shenanigans 293 shenanigans_mark_x0.4
still shenanigans 442 shenanigans_mark_x0.5
