#!/usr/bin/env bash
# PLAN-jetpack-blast Phase B, playtest step 4 shot F: jet up from the ground
# -- a backfire sphere near the feet while the agent is still close to the
# ground (~1 m up gives ~1.3 m radius, quadratic falloff to 3 m). Three
# candidate times are captured (150/250/350 ms) since the exact tick a heavy
# suit passes 1 m depends on the ground-effect gain's own decay and was not
# run/measured by the coder -- pick whichever frame reads closest to 1 m.
# Run `bazel build //tools/scene_viewer` first.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/thruster_f_backfire}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --camera side \
    --distance 3000 \
    --size 1280x720 \
    --do "jet:1000@0,thrust_z:u:1000@0" \
    --at 150,250,350
