#!/usr/bin/env bash
# PLAN-weapon-carrier-arms, playtest step 3: a heavy switches to the mortar (switch:4, the large
# carrier), seen from the front at 50 and 300ms. Correct: the short sturdy arm brings the mortar
# from lying back over the left shoulder forward onto the shoulder; at 300ms the left human arm
# points along the aim. Wrong: the large arm detached from the mortar's rear, or bent through the
# head. Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/carriers_c_large_forward}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --weapons melee,shotgun,chaingun_s,disc_launcher_m,mortar,none \
    --camera front \
    --size 1280x720 \
    --do "switch:4@0" \
    --at 50,300
