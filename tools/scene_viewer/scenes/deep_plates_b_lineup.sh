#!/usr/bin/env bash
# PLAN-deep-plates, criteria 7 and 10 (side by side): the three suits standing side by side --
# light (agent 1, 2.5 m to the suits' left), medium (the ego, centre) and heavy (agent 2, 2.5 m to
# the suits' right), all facing +x -- shot from the front at 5 m and at 50 m, at 1280x720 and
# 1920x1080, with the default suit model (mesh). Then the 5 m front shot once more with
# `--suit-model body` and `--suit-model capsule` (criterion 7: they look exactly as before the
# plan, thrusters as balls). Output: <out>/<model>_<size>_<distance>/.
# Correct: at 50 m the three classes are told apart by silhouette alone (the light slim with few
# plates, the medium plated, the heavy the medium's kit on a bulkier body); at 5 m the chevrons
# read as overlapping plates, not as stripes. Wrong: the three indistinguishable at 50 m; the
# plating reading as noise at 5 m; any difference in the body or capsule shots from main.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/deep_plates_b_lineup}"
shift || true
V=bazel-bin/tools/scene_viewer/scene_viewer

shot() {
    local model="$1" size="$2" distance="$3"
    shift 3
    "$V" \
        --out "$out/${model}_${size}_${distance}" \
        --suit medium \
        --agent "suit=light,y=2500" \
        --agent "suit=heavy,y=-2500" \
        --camera front \
        --distance "$distance" \
        --size "$size" \
        --suit-model "$model" \
        --at 100 \
        "$@"
}

for size in 1280x720 1920x1080; do
    for distance in 5000 50000; do
        shot mesh "$size" "$distance" "$@"
    done
done
for model in body capsule; do
    shot "$model" 1280x720 5000 "$@"
done
