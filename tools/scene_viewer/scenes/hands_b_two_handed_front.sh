#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A medium suit holds the medium chaingun (switch:3, the medium carrier) two-handed, seen from the
# front at 300ms (after the 150ms switch). Correct: the right hand under the rear third of the gun,
# the left hand further forward under the gun's left edge, both elbows bent outward and down. Wrong:
# hands floating below or beside the gun; both arms still hanging in the ready pose; an elbow bent
# inward through the chest. Companion: hands_c_two_handed_first.sh (the same hold in first person).
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/hands_b_two_handed_front}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit medium \
    --weapons sword,pistol,chaingun_s,chaingun_m,none,none \
    --camera front \
    --size 1280x720 \
    --do "switch:3@0" \
    --at 300
