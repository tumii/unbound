#!/usr/bin/env bash
# PLAN-jetpack-blast Phase B, playtest step 4 shot F: jet up near the ground
# -- a backfire sphere near the feet while the agent is close to a surface
# (~1 m up gives ~1.3 m radius, quadratic falloff to 3 m).
#
# Round-1 reviewer finding: scene_viewer used to spawn 10 m above the terrain
# (app/session.cpp's k_spawn_height_above_ground_mm), so this cut's original
# `jet:...@0` kept the ground-effect clearance cast in open air the entire
# scripted window -- clearance.hit is always false, so no backfire sphere
# ever drew. `--spawn ground` (ISSUES.md "scene_viewer: what the first
# pictures showed" (i)/(l)) now starts the agent standing on the slab
# instead, so the old free-fall-then-land timing hack is no longer the
# honest form -- jetting starts at t = 0 directly. Timing (kinematics
# estimate only, no air drag, not run/measured by the coder -- pick whichever
# --at frame reads closest to 1 m at the feet):
#   heavy suit thrustAccel = 8 * 975 N / 700 kg = 11142.857 mm/s^2;
#     jetGroundEffectGain (physics/jet_ground_effect.hpp) is 2 at the ground
#     and 1 + (1 - 1000/3000)^2 = 1.444 at 1 m up; averaging those two
#     endpoints gives ~9378 mm/s^2 net upward accel over the first metre, so
#     z = 0.5*a*t^2 puts the agent ~1 m up ~460 ms after the jet starts (now
#     also ~460 ms of scene time, since the jet starts at t = 0). Three
#     candidate frames (300/400/500 ms) are captured around that estimate.
# --distance widened to 7000 mm (from this cut's original 3000) so both the
# feet and the slab stay in frame across the jet.
# Run `bazel build //tools/scene_viewer` first.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/thruster_f_backfire}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --camera side \
    --spawn ground \
    --distance 7000 \
    --size 1280x720 \
    --do "jet:700@0,thrust_z:u:700@0" \
    --at 300,400,500
