#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A light charges and throws a grenade (throw_hold 600ms), third person, at 300, 640 and 700ms.
# Correct: the utility arm (250/250/500 mm) pulls back over the right shoulder while charging, and
# the grenade leaves from the tip of its forearm, above and ahead of the head on the right. Wrong:
# the grenade spawning away from the arm's tip or inside the body. Run `bazel build
# //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/carriers_d_throw_light}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light \
    --weapons sword,pistol,disc_launcher_s,none,none,none \
    --camera third \
    --size 1280x720 \
    --do "throw_hold:600@0" \
    --at 300,640,700
