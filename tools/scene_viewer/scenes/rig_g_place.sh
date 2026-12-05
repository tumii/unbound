#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A heavy charges a protector, a light a ground mine, both in first person. Correct: the arm lifts
# the item into the top of the view, hanging from the hand; on release it is placed on the ground
# ahead and the arm drops back. The protector's 1m body may fill the lower half of the view on the
# heavy (accepted). Wrong: a throw swing; the item behind the camera.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/rig_g_place}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/protector" \
    --suit heavy \
    --arm-item protector \
    --camera first \
    --size 1280x720 \
    --do throw_hold:600@0 \
    --at 100,300,550,700

bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/mine" \
    --suit light \
    --grenade ground_mine:explosive \
    --camera first \
    --size 1280x720 \
    --do throw_hold:600@0 \
    --at 100,300,550,700
