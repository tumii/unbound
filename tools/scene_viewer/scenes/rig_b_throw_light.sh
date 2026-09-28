#!/usr/bin/env bash
# PLAN-utility-arm-rig, playtest step 2: a light throws a grenade held 600ms. Correct: it pulls
# back up-and-behind the right shoulder; at 610 the arm is straight up-right with the forearm
# pointing ahead above the head, and the grenade leaves from its tip; by 660 the forearm has swung
# 30 degrees down; by 900 it is back at idle. In first person the forearm shows at the top right
# during the follow-through. Wrong: the grenade appearing away from the tip; the arm through the
# head.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/rig_b_throw_light}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/side" \
    --suit light \
    --camera side \
    --size 1280x720 \
    --do throw_hold:600@0 \
    --at 100,300,590,610,640,700,900

bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/first" \
    --suit light \
    --camera first \
    --size 1280x720 \
    --do throw_hold:600@0 \
    --at 590,610,640
