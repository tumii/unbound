#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# hands_b_two_handed_front.sh in first person. The ego's own elbows, forearms and hands draw (body
# suit model): both forearms rise from below the view toward the medium chaingun, the right hand
# under its rear, the left hand under its left edge further forward. Correct: two forearms and hands
# visible holding the gun. Wrong: no arms at all; hands floating below the gun; forearms slicing
# through the camera. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/hands_c_two_handed_first}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit medium \
    --weapons sword,pistol,chaingun_s,chaingun_m,none,none \
    --camera first \
    --size 1280x720 \
    --do "switch:3@0" \
    --at 300
