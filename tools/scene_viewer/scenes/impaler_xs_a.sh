#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Each suit with a impaler XS, third person at 720p. `held`: drawn at 300 ms, the bar open
# across the top of the pistol-sized body. `rest`: a small chaingun drawn, the crossbow on the right
# forearm with the bar folded back along the spine.
# Correct: one thin horizontal bar; the gun no longer or thicker than the pistol. Wrong: two bars, a
# bar through the fist, or a folded bar sticking out of the arm or through the torso.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/impaler_xs_a}"
for suit in light medium heavy; do
    bazel-bin/tools/scene_viewer/scene_viewer --out "$out/$suit/held" --suit "$suit" \
        --weapons sword,impaler_xs --camera third --do "switch:1@0" --at 300 --size 1280x720
    bazel-bin/tools/scene_viewer/scene_viewer --out "$out/$suit/rest" --suit "$suit" \
        --weapons sword,impaler_xs,chaingun_s --camera third --do "switch:2@0" --at 500 \
        --size 1280x720
done
