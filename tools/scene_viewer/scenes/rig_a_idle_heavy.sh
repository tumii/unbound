#!/usr/bin/env bash
# PLAN-utility-arm-rig, playtest step 1 (heavy, default loadout; it spawns with the mortar drawn,
# so the shotgun is drawn at 0; back and side views at 300ms). Correct: the utility arm rises from
# the pack top, runs back and hangs its long segment down and back behind the guns; the guns stand
# upright and central behind the pack (two guns, tops almost touching); short 5-segment pairs hug
# the pack's sides. The mortar hangs down-back from a short two-segment arm on the pack's top left.
# Wrong: any arm or gun through another gun or the body; pair joints wider than the pack by more
# than a joint. Over-corrected: the arm's tail sticking out a metre behind the suit.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/rig_a_idle_heavy}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/back" \
    --suit heavy \
    --camera back \
    --size 1280x720 \
    --do switch:1@0 \
    --at 300

bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/side" \
    --suit heavy \
    --camera side \
    --size 1280x720 \
    --do switch:1@0 \
    --at 300
