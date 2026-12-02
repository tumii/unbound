#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# First person at 1280x720 and 1920x1080, a medium suit holding its small gun (switch:2) at 400 ms,
# then the same with the wrist laser on (held from 300 ms) at 800 ms. Correct: both forearms end in
# a wrist ball and a hand; the right hand closed on the grip under the gun, thumb on top; the left
# palm flat under the gun's left edge; with the laser, the left fist points along the view, the
# laser box on the back of the hand, the beam leaving its front without crossing the fingers. Wrong:
# hands covering much more of the view than balls would; a hand above or inside the gun; the beam
# through the fingers. Run `bazel build //tools/scene_viewer` first; this only runs the
# already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/human_hands_c_first_person}"
weapons=sword,pistol,chaingun_s,chaingun_m,none,none
for size in 1280x720 1920x1080; do
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/$size/small_gun" \
        --suit medium --weapons "$weapons" --camera first --size "$size" \
        --do "switch:2@0" \
        --at 400
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/$size/laser" \
        --suit medium --weapons "$weapons" --camera first --size "$size" \
        --do "switch:2@0,laser:1000@300" \
        --at 800
done
