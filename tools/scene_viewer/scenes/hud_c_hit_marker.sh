#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The hit marker over the crosshair, each look at 1280x720 and 1920x1080, in 3D (first person) and
# 2D, on `ubd_tutorial` with the shipped HUD: confirmed (red X), blocked (the X in the buckler's
# blue), predicted (the thin white X alone) and both (the predicted X under the confirmed one).
# Correct: each X centred on the crosshair, the same size in both sizes relative to the screen;
# blocked clearly blue and told apart from red at a glance; predicted thinner and white; both
# looks the same as confirmed (the confirmed X covers the predicted one; a hit that turns
# confirmed replaces the white X). Wrong: an X away from the crosshair or in a corner, a
# blocked X that reads red or purple, a predicted X as thick as the confirmed one.
# Over-corrected: a marker large enough to hide the target behind the crosshair.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/hud_c_hit_marker}"
V=bazel-bin/tools/scene_viewer/scene_viewer
mkdir -p "$out"
for size in 1280x720 1920x1080; do
    for kind in confirmed blocked predicted both; do
        "$V" --out "$out/3d_${kind}_${size}" --map ubd_tutorial --hud configs/default.hud.cfg \
            --camera first --size "$size" --hit-marker "$kind" --at 100
        "$V" --out "$out/2d_${kind}_${size}" --map ubd_tutorial --hud configs/default.hud.cfg \
            --backend 2d --size "$size" --hit-marker "$kind" --at 100
    done
done
