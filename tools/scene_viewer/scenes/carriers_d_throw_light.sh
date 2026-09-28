#!/usr/bin/env bash
# PLAN-weapon-carrier-arms, playtest step 4: a light charges and throws a grenade (throw_hold
# 600ms), third person, at 300, 640 and 700ms. Correct: the utility arm is roughly as long as the
# suit's own arm, and the grenade leaves beside the head, 100 mm outside the capsule, not from
# 60 cm to the right. Wrong: the arm longer than the human arm, the grenade spawning far out to the
# right or inside the body. Run `bazel build //tools/scene_viewer` first; this only runs the
# already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/carriers_d_throw_light}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light \
    --weapons melee,pistol,disc_launcher_s,none,none,none \
    --camera third \
    --size 1280x720 \
    --do "throw_hold:600@0" \
    --at 300,640,700
