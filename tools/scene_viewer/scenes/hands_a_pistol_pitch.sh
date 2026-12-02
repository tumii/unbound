#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A light suit draws its pistol (switch:1, the sidearm carrier) and looks fully down, then fully up,
# seen from the side. The pistol sits in the right hand, the right arm nearly straight forward, and
# the arm and pistol swing together about the shoulder line; the left arm stays in the ready pose
# (upper arm hanging, forearm forward). 250ms: level aim just after the 150ms switch; 550ms: looking
# 45 degrees down; 850ms: looking 45 degrees up. Correct: the hand is on the pistol's grip at every
# sample, the elbow bends slightly outward and down, and the pistol never enters the body. Wrong:
# the pistol floats away from the hand; the elbow bends backward or up; the pistol dips into the
# chest or helmet. Run `bazel build //tools/scene_viewer` first; this only runs the already-built
# binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/hands_a_pistol_pitch}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light \
    --weapons sword,pistol,disc_launcher_s,none,none,none \
    --camera side \
    --distance 3500 \
    --size 1280x720 \
    --do "switch:1@0,look:0,-45@300,look:0,45@600" \
    --at 250,550,850
