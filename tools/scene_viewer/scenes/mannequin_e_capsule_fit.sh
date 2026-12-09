#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The drawn body against the simulation's capsule -- mannequin_a_lineup.sh once with `--suit-model
# capsule` and once with `--suit-model body`, so the two lineups can be compared frame for frame.
# Output: <out>/capsule/ and <out>/body/, each as mannequin_a_lineup.sh lays it out. Correct: the
# drawn helmet top at the capsule's top and the soles at its bottom (the inflated mannequin is
# exactly 1.8, 2.0 and 2.2 m tall); the body inside the capsule's width but for the forearms and
# hands. Wrong: the body visibly taller or shorter than its capsule, or wider at the shoulders. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/mannequin/mannequin_e_capsule_fit"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
for model in capsule body; do
    tools/scene_viewer/scenes/mannequin_a_lineup.sh "$out/$model" --suit-model "$model" "$@"
done
