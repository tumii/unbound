#!/usr/bin/env bash
# PLAN-weapon-carrier-arms, playtest step 2: a heavy switches to the chaingun S (switch:2, the
# small carrier) and holds fire, seen from the side at 50, 100 and 300ms. Correct: the small pair
# carries the gun from behind the back to the hands (50, 100ms mid-switch; the box may pass through
# the torso, the path around it is a follow-up), then lets go and lies folded flat against the pack
# while the human arms fire it (300ms). Wrong: the arms still reaching for the gun at 300ms, or
# folded arms hanging below the pack or poking into the torso. Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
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
