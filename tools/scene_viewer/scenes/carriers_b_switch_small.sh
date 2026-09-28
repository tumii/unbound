#!/usr/bin/env bash
# PLAN-utility-arm-rig: a heavy switches to the chaingun S (switch:2, the small pair) and holds
# fire, seen from the side at 50, 100 and 300ms. Correct: in the first half of the switch the small
# pair carries the gun from its rest to the hand-over pose upright beside the right flank at waist
# height, where the right hand catches it; in the second half the hand brings it to the firing
# position while the pair folds flat against the pack (300ms: folded, the human arms fire it).
# Wrong: the pair still reaching for the gun at 300ms, the hand closing on air at half the switch,
# folded arms poking into the torso. Run `bazel build //tools/scene_viewer` first; this only runs
# the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/carriers_b_switch_small}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --weapons melee,shotgun,chaingun_s,disc_launcher_m,mortar,none \
    --camera side \
    --size 1280x720 \
    --do "switch:2@0,fire_hold:500@200" \
    --at 50,100,300
