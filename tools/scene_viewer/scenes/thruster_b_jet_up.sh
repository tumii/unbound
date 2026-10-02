#!/usr/bin/env bash
# PLAN-jetpack-blast Phase B, playtest step 4 shot B: jet straight up. Since PLAN-thruster-pods
# each pod aims its exhaust within its role's range (thrusterAim): the mains, the light and medium
# shoulder pods, the heavy's flank pods and the ankle pods fire straight down, the shin pods down
# and slightly back; the heavy's top pods never exhaust downward, so they stay dark.
# Run `bazel build //tools/scene_viewer` first.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/thruster_b_jet_up}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --camera side \
    --distance 3000 \
    --size 1280x720 \
    --do "jet:800@0,thrust_z:u:800@0" \
    --at 300
