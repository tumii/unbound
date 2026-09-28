#!/usr/bin/env bash
# PLAN-folding-weapons: a light suit draws its sword (switch:0 at 0 ms) and swings it at 300 ms.
# At 250 ms the sword is still strapped: a 200 mm stub (k_melee_folded_length) along the left
# forearm. The 250 ms swing extends the blade over its first 20 % (300..350 ms): 310 and 325 ms
# show it growing, 350 ms at full reach, 500 ms after the swing.
# Correct: a short stub strapped to the forearm; the blade growing to full length early in the
# swing, its tip then at the same reach as before. Wrong: the full-length sword strapped on; the
# blade growing through the whole swing.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/fold_b_melee}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light \
    --camera side \
    --size 1280x720 \
    --do "switch:0@0,fire@300" \
    --at 250,310,325,350,500
