#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A medium suit draws chaingun S (switch:2, the small carrier), then switches to the pistol on the
# side-arm carrier (switch:1) at 300ms, seen from the side.
# Correct: the pistol is in the right hand from about 320ms on; the right hand passes the chaingun
# to the left hand in front of the chest by 320ms, the left hand carries it to the left hip by
# 400ms, where the left tube takes it by the barrel and swings it back onto its stow by 450ms.
# Wrong: the chaingun snapping onto the back; the chaingun hovering with no hand or tube on it; the
# chaingun through the body or a thruster. Run `bazel build //tools/scene_viewer` first; this only
# runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/readiness_a_sidearm_draw}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit medium \
    --weapons sword,pistol,chaingun_s,disc_launcher_m,none,none \
    --camera side \
    --size 1280x720 \
    --do "switch:2@0,switch:1@300" \
    --at 300,305,320,350,400,450
