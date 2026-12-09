#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The mid model's optics row matches the high one -- anatomy_b_heads.sh run once with `--suit-model
# body` and once with `--suit-model mesh`, same cameras. Output: <out>/body/... and <out>/mesh/....
# Correct: the same number of optics (6 light, 8 medium and heavy) in the same arrangement in both
# modes, each half sunk in its own helmet. Wrong: optics sunk into the mid helmet or floating off
# it; a different count or arrangement. Extra arguments after the output directory go to the scene
# viewer. Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/anatomy/anatomy_e_mid_eyes"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
for model in body mesh; do
    tools/scene_viewer/scenes/anatomy_b_heads.sh "$out/$model" --suit-model "$model" "$@"
done
