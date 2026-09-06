#!/usr/bin/env bash
# PLAN-visual-fidelity-weapons-arm, playtest step 1: the held shotgun shows two separate
# blocks (side by side), and the back stack (chaingun_s, disc_launcher_m, mortar -- the heavy's
# default loadout) sits above the back thruster sphere with visible daylight between. Wrong: a
# single box for the shotgun; back-stack boxes overlapping the thruster sphere. Over-corrected:
# back-stack boxes above the capsule top. Run `bazel build //tools/scene_viewer` first; this only
# runs the already-built binary (never builds it itself -- see STATUS.md "Scene viewer" for why it
# must run outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_a_heavy_default}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --camera side \
    --distance 3000 \
    --size 1280x720 \
    --do switch:1@0 \
    --at 300
