#!/usr/bin/env bash
# PLAN-chaingun-tracer's own smoke check (Test contract): chaingun M firing continuously, side
# camera at 15m so the tapered cone tracer (ui::buildTracerCones, replacing the old bead-chain
# sphere streak) reads as a continuous line of fire rather than dots with gaps. 500/600ms are both
# well past the 150ms slot-switch animation and fire_hold's own start, deep into sustained fire, so
# several rounds' own cone chains are laid down at once. Wrong: dots/beads instead of a solid
# tapered line, or a gap at every shot boundary. Compare against a prior /tmp/unbound_sv/ capture
# of this same scene (sphere streak) for the before/after. Run `bazel build //tools/scene_viewer`
# first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_i_chaingun_m_tracer_side}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --weapons melee,pistol,chaingun_s,chaingun_m,chaingun_l \
    --camera side \
    --distance 15000 \
    --size 1280x720 \
    --do "switch:3@0,fire_hold:1000@100" \
    --at 500,600
