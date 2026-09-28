#!/usr/bin/env bash
# PLAN-utility-arm-rig, playtest step 5 (medium): the pistol is drawn at 100, then the pair-carried
# gun at 400. Correct: the gun leaves its rest carried by the pair, reaches the right flank at 470-480
# where the right hand takes it, then rises to the firing position while the pair folds against the
# pack. Wrong: the hand closing on air at 470-480; the pair still attached at 550; a pair through the
# torso.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/rig_e_handover_medium}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/side" \
    --suit medium \
    --camera side \
    --size 1280x720 \
    --do "switch:1@100,switch:3@400" \
    --at 350,440,470,480,510,550

bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/front" \
    --suit medium \
    --camera front \
    --size 1280x720 \
    --do "switch:1@100,switch:3@400" \
    --at 350,440,470,480,510,550
