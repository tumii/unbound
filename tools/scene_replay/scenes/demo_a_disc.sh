#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A two-agent ctf disc shot on t2_katabatic, written as a server replay. Alpha (light, team 1,
# disc launcher S in the small slot) stands at (0, 0), aims at Bravo from tick 0, switches to the
# small slot and holds fire from 1 s for 1 s; Bravo (medium, team 2) starts 50 m away at
# (-50000, 0) and strafes left for 3 s. The replay follows Alpha.
#
# Correct: one disc, fired at 1.0 s and exploding beside Bravo at about 1.33 s, damaging Bravo
# (no death); the list names Alpha and Bravo.
# Wrong: no disc, a second disc, Bravo dead, or the agents starting elsewhere than 50 m apart.
#
# Run `bazel build //tools/scene_replay:scene_replay` first; this only runs the already-built
# binary. The first argument overrides the output path.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/scene_replay/demo_a_disc.replay.ubd}"

bazel-bin/tools/scene_replay/scene_replay --out "$out" \
    --mode ctf --viewer 0 --map t2_katabatic --spawn-xy 0,0 --suit light --ego-team 1 \
    --weapons "sword,pistol,disc_launcher_s" --name Alpha \
    --agent "suit=medium,team=2,x=-50000,y=0,name=Bravo" \
    --do "0:aim_at:1@0,0:switch:2@0,0:fire_hold:1000@1000,1:move:l:3000@0" --until 4000

echo "./play --replay $out"
