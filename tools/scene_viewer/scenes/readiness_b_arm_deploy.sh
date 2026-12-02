#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A medium suit draws chaingun S (switch:2), then switches to the railgun in the arm slot (switch:5)
# at 300ms, seen from the side with the default HUD. Correct: the chaingun is on the back by 450ms
# (the 150ms stow, handed back as before); the utility arm swings the railgun from its hang to the
# firing pose over 500ms (part way at 450 and 550ms, at the firing pose at 800ms); the arm row is
# grey from the right and clears left to right over the same 500ms (mostly grey at 450ms, gone at
# 800ms); the current chaingun's row shows no grey after the switch. Wrong: the chaingun lingering
# in the hands until 800ms; the railgun at the firing pose before 800ms; a white bar instead of the
# grey veil. Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/readiness_b_arm_deploy}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit medium \
    --weapons sword,pistol,chaingun_s,disc_launcher_m,none,railgun \
    --arm-item weapon \
    --camera side \
    --size 1280x720 \
    --hud default \
    --do "switch:2@0,switch:5@300" \
    --at 300,450,550,800
