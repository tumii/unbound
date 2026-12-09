#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A two-agent ctf crossfire on t2_katabatic, written as a server replay. Alpha (light, team 1,
# chaingun S in the small slot) stands at (0, 0), aims at Bravo from tick 0, switches to the small
# slot and holds fire from 50 ms; Bravo (medium, team 2) starts 6 m away at (6000, 0) and strafes
# left for 3 s. The replay follows Alpha.
#
# Correct: one death, Alpha killing Bravo with the chaingun at about 4.7 s scene time; Bravo stays
# dead; both ctf flags stand at their bases; the list names Alpha and Bravo.
# Wrong: no death, bot names (bot_light, bot_medium) in the list or feed, the agents starting
# elsewhere than 6 m apart (the go-live respawn won), or a "forced ready" line or countdown in the
# replay.
#
# Run `bazel build //tools/scene_replay:scene_replay` first; this only runs the already-built
# binary. The first argument overrides the output path.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/scene_replay/demo_a_crossfire.replay.ubd}"

bazel-bin/tools/scene_replay/scene_replay --out "$out" \
    --mode ctf --viewer 0 --map t2_katabatic --spawn-xy 0,0 --suit light --ego-team 1 \
    --weapons "sword,pistol,chaingun_s" --name Alpha \
    --agent "suit=medium,team=2,x=6000,y=0,name=Bravo" \
    --do "0:aim_at:1@0,0:switch:2@0,0:fire_hold:6000@50,1:move:l:3000@0" --until 7000

echo "./play --replay $out"
