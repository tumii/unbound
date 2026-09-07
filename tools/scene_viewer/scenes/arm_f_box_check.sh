#!/usr/bin/env bash
# PLAN-arm-alternatives, fix round 2 (art-critic finding 2): an isolated sanity check that
# `--box` actually renders a cube -- decoupled from arm_c/arm_d's own longer box_ahead_mm
# distances, which put the box outside a --distance 8000 side camera's horizontal FOV (~44 degrees
# half-angle at 16:9: a 40m or 10m box_ahead needs 78.7/51.3 degrees, well past it, so it was
# never a wiring gap -- the box has been a genuine `GameMap::structures` entry, read by both
# `worldSolids` (collision) and `StructureRenderer`/`buildStructureMesh` (render), since the
# --box flag was added). A 5m box_ahead at this same 8m camera distance needs only ~32 degrees,
# comfortably inside frame. 100ms: idle (no --do at all), the box should be a plainly visible
# solid-colored cube sitting on the ground ahead-and-to-the-side of the suit. Wrong: no cube
# anywhere in frame (a genuine render/wiring regression, unlike arm_c/arm_d's own framing).
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/arm_f_box_check}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light \
    --box 5000 \
    --camera side \
    --distance 8000 \
    --size 1280x720 \
    --at 100
