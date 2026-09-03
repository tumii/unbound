#!/usr/bin/env bash
# PLAN-jetpack-blast Phase B, playtest step 4 shot B: jet straight up -- back,
# boots AND shoulders fire (reviewer-confirmed round-1 finding: thrusterFires's
# off-rule is `dot(axis, t) > 0`, strictly greater, so a pure +z thrust with a
# world-horizontal axis gives dot == 0 on both shoulders -- neither counts as
# "the travel side", so neither turns off. The plan's own playtest prose said
# "shoulders idle" for this shot; the literal off-rule contract (and its test
# contract, t = ẑ -> k_left/k_right both true) says otherwise, and the code
# follows the contract). Run `bazel build //tools/scene_viewer` first.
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
