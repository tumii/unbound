#!/usr/bin/env bash
# PLAN-visual-fidelity-weapons-arm, playtest step 1 (round-1 addition): the shotgun's two
# side-by-side blocks, held, in first person. Companion to weapons_a_heavy_default.sh's
# third-person back-stack view. Run `bazel build //tools/scene_viewer` first; this only runs the
# already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_f_shotgun_first_person}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --camera first \
    --size 1280x720 \
    --do switch:1@0 \
    --at 300
