#!/usr/bin/env bash
# PLAN-anatomy-mesh: the high-detail anatomy undersuit without armour (`--mesh-armor off`) -- light
# (agent 1, 2.5 m to the suits' left), medium (the ego, centre) and heavy (agent 2, 2.5 m to the
# suits' right), standing, facing +x, no gun (the strapped melee weapon only), shot from the front,
# the side and the back (the side shot offsets them along x), at 1280x720. Output:
# <out>/<camera>_1280x720/. Correct: a dark undersuit with visible pectorals, lats, abdominals,
# glutes, biceps, triceps, forearm, thigh and calf muscles; the light reads lean, the medium
# clearly V-shaped, the heavy massive; a neck that narrows under the heavy's helmet; no trunks
# under the pelvis; gloved hands of seven boxes. Wrong: bodybuilder bulges, muscles floating off
# the limbs. Extra arguments after the output directory go to the scene viewer. Run `bazel build
# //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/anatomy/anatomy_a_undersuit}"
shift || true
for camera in front side back; do
    light_at="y=2500"
    heavy_at="y=-2500"
    if [ "$camera" = side ]; then
        light_at="x=2500"
        heavy_at="x=-2500"
    fi
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/${camera}_1280x720" \
        --suit medium \
        --agent "suit=light,$light_at" \
        --agent "suit=heavy,$heavy_at" \
        --weapons melee,none,none,none,none,none \
        --camera "$camera" \
        --distance 9000 \
        --size 1280x720 \
        --at 100 \
        --suit-model mesh \
        --mesh-armor off \
        "$@"
done
