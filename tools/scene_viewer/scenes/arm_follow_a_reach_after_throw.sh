#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The drawn utility arm turning from where it is when its animation changes, on every suit, seen
# from the side in third person with an enemy flag standing 2000mm ahead (inside the reach lead,
# outside the grab radius, so the idle arm reaches over the helmet toward it and nothing is
# grabbed). Two changes are staged by one grenade throw at 100ms: the windup starts from the idle
# pose while the arm stands in the reach (100-300ms), and when the throw's return ends (between
# 840 and 850ms) the arm goes from the idle back into the reach (830-1150ms). Shots every 10ms over
# the windup and up to 950ms, every 20ms after.
# Correct: from frame to frame the arm turns by a small step from where it was toward the new pose,
# and after the throw it rises behind the head (via the carry pose when the direct turn would cross
# it) into the reach; on the light a slight graze of the helmet is known. Wrong: the hand jumping
# half a metre or more between two shots; an arm segment sweeping through the head; the arm still
# off its pose 500ms after a change. Run `bazel build //tools/scene_viewer` first; this only runs
# the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/sv/arm-pose-continuity}"
windup=$(seq -s, 100 10 300)
reach=$(seq -s, 830 10 950),$(seq -s, 970 20 1150)
for suit in light medium heavy; do
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/$suit" \
        --suit "$suit" \
        --flag-ahead 2000 \
        --camera side \
        --distance 3500 \
        --size 1280x720 \
        --do throw@100 \
        --at "$windup,$reach"
done
