#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds generated/advent/17/stats.mp4, the playtest statistics card of video 17 (9 s, 1920x1080,
# 60 fps, a silent audio track), from the six 12-15 evening server recordings: the facts of each
# by `replay_info --facts` into generated/advent/17/facts/, the rows and the clip by
# playtest_stats.py (it prints the rows), then three stills into generated/advent/17/stills/.
# The replays are not tracked: they are read from replays/ of the main checkout, also when this
# runs in a worktree. No display is needed.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out=generated/advent/17
replays="$(git rev-parse --path-format=absolute --git-common-dir)/../replays"

bazel build //src/unbound/replay:replay_info

rm -rf "$out/facts"
mkdir -p "$out/facts"
for stem in 20261215-192925-ubd_rabbit_hole 20261215-202700-ubd_drop \
    20261215-204411-arx_novena_ta 20261215-215501-ubd_drop \
    20261215-220625-dangerous_crossing_t1 20261215-231945-dangerous_crossing_ta; do
    bazel-bin/src/unbound/replay/replay_info --facts "$replays/$stem-server-low.replay.ubd" \
        > "$out/facts/$stem.jsonl"
done

python3 tools/capture/advent/playtest_stats.py "$out/stats.mp4" "$out"/facts/*.jsonl

# still CLIP FRAME NAME: frame FRAME of $out/CLIP.mp4 to $out/stills/NAME.png.
still() { mkdir -p "$out/stills"; ffmpeg -v error -y -i "$out/$1.mp4" -vf "select=eq(n\,$2)" -frames:v 1 "$out/stills/$3.png"; }
still stats 60 stats_1000
still stats 240 stats_4000
still stats 539 stats_8983
