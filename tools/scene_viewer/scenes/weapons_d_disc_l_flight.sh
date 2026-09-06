#!/usr/bin/env bash
# PLAN-visual-fidelity-weapons-arm, playtest step 4: the round in flight is a flat disc, 160mm
# radius. Top-down so the disc reads as a full circle, shot soon after firing (disc_launcher_l's
# muzzle speed is ~139mm/ms, so by 50ms out it has only travelled ~7m) so it stays near the
# character instead of drifting to the frame edge (round-1 art-critic finding: the previous side
# view at 200-500ms out showed only a distant blue blob). Three ticks (15/30/50ms after the
# fire@100 action) to pick the best-centered one from. See weapons_e_disc_l_first_person.sh for
# the edge-on first-person view. Run `bazel build //tools/scene_viewer` first; this only runs the
# already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_d_disc_l_flight}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --weapons melee,pistol,disc_launcher_s,disc_launcher_m,disc_launcher_l \
    --camera top \
    --distance 3000 \
    --size 1280x720 \
    --do "switch:4@0,fire@100" \
    --at 115,130,150
