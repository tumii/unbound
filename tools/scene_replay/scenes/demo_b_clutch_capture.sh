#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A staged ctf clutch capture on t2_katabatic, written as a server replay. The match starts at 4:4
# with 20 s on the clock. Alpha (light, team 1) carries team 2's flag from the first frame,
# starting 3 m short (-x) of team 1's stand at its exact height, facing +x, and walks in; Bravo
# (medium, team 2) stands at (6000, 0). The replay follows Alpha; the digest goes to stdout.
#
# Correct: from the first frame the scoreboard reads 4:4 with about 20 s left and Alpha carries
# the red flag; within half a second Alpha captures, the score turns 5:4 and the match-won banner
# shows; the digest has a `flag ... kind=captured agent="Alpha" flag_team=2 agent_team=1` line.
# Wrong: the scoreboard starts at 0:0 or switches from 0:0 to 4:4 after up to 2 s; Alpha has no
# flag at the start; no capture.
#
# Run `bazel build //tools/scene_replay:scene_replay` first; this only runs the already-built
# binary. The first argument overrides the output path.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/scene_replay/demo_b_clutch_capture.replay.ubd}"

bazel-bin/tools/scene_replay/scene_replay --out "$out" \
    --mode ctf --viewer 0 --map t2_katabatic --spawn-xy -180553,-463373,96036 --suit light \
    --ego-team 1 --ego-flag 2 --name Alpha \
    --agent "suit=medium,team=2,x=6000,y=0,name=Bravo" \
    --team-score 1=4 --team-score 2=4 --clock-left 20 \
    --do "0:move:f:3000@0" --until 4000 --digest -

echo "./play --replay $out"
