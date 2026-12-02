#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A medium draws the arm-slot railgun, level, looking down 45 and up 45 degrees. Correct: at 50 the
# railgun hangs down-back from a two-segment arm; it swings up over the right shoulder with the arm
# always gripping it; at 250+ the arm grips it along its underside (on the medium the held railgun
# lies out of the arm's reach, so the arm stretches toward it). Wrong: a gap between the grip and
# the gun while it hangs or swings; the gun through the head.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/rig_c_railgun_medium}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/level" \
    --suit medium \
    --arm-item weapon \
    --weapons sword,pistol,chaingun_s,none,none,railgun \
    --camera side \
    --size 1280x720 \
    --do switch:5@100 \
    --at 50,140,170,180,250,400

bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/down" \
    --suit medium \
    --arm-item weapon \
    --weapons sword,pistol,chaingun_s,none,none,railgun \
    --camera side \
    --size 1280x720 \
    --do "look:0,-45@0,switch:5@100" \
    --at 50,140,170,180,250,400

bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/up" \
    --suit medium \
    --arm-item weapon \
    --weapons sword,pistol,chaingun_s,none,none,railgun \
    --camera side \
    --size 1280x720 \
    --do "look:0,45@0,switch:5@100" \
    --at 50,140,170,180,250,400
