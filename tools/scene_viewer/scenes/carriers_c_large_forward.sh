#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A heavy switches to the mortar (switch:4, the large arm), seen from the front at 50 and 300ms.
# Correct: the short two-segment arm on the pack's top left swings the mortar up from hanging
# down-back to the left-shoulder firing position, the arm staying on the mortar's underside (it may
# stretch straight toward a grip out of its reach); at 300ms the left human arm points along the
# aim. Wrong: the large arm detached from the mortar while it hangs, or bent through the head. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/carriers_c_large_forward}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --weapons sword,shotgun,chaingun_s,disc_launcher_m,mortar,none \
    --camera front \
    --size 1280x720 \
    --do "switch:4@0" \
    --at 50,300
