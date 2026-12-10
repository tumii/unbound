#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A heavy suit switches to the mortar (switch:4, the large carrier, fired from the left shoulder)
# and looks 30 degrees up, seen from the side. Correct: the mortar on the left shoulder; the left
# arm stretched along the aim (the wrist laser) at both samples, rising with the look; the right arm
# in the ready pose. 250ms: level, after the switch; 550ms: 30 degrees up. Wrong: the mortar held in
# the hands; the left arm hanging; the left arm pointing somewhere other than along the aim. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
# ISSUE 26-10-30-02 Scene viewer leftovers: (e) expects the laser on without a tap
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/hands_d_mortar_laser}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --weapons sword,shotgun,chaingun_s,disc_launcher_m,mortar,none \
    --camera side \
    --size 1280x720 \
    --do "switch:4@0,look:0,30@300" \
    --at 250,550
