#!/usr/bin/env bash
# ISSUE 26-09-16-07 Weapon scene scripts: re-aim, retime and add shots
# The shuriken L round in flight, from a fixed side profile (--camera side, not the top-down the
# disc's own weapons_d_disc_l_flight.sh used) -- unlike the disc, what matters here is the STRAIGHT,
# level trajectory (no gravity drop, no bounce), which a side view shows directly (the flat
# disc-normal body itself reads edge-on from the side when flying level, the same way the disc's own
# would -- see render/disc_pose.hpp's axis rule); the streak/tracer path is what carries the shot
# here. 120ms: 20ms after the fire@100 shot, ~2.8m out, close to the muzzle. 300ms: 200ms out,
# ~27.8m away. 600ms: 500ms out, ~69.4m away -- likely outside this camera's own FOV at --distance
# 8000 (see arm_c_railgun_fire_side.sh's own precedent: a far frame is still useful for confirming
# the shot fired and the near frames read correctly, even once the round itself has left the
# picture).
# Wrong: any blast/knockback marker, a visible arc (height drop) between frames, the body reading
# as a sphere instead of a disc silhouette. Run `bazel build //tools/scene_viewer` first; this only
# runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_g_shuriken_l_flight}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --weapons melee,pistol,chaingun_s,disc_launcher_m,shuriken_launcher_l \
    --camera side \
    --distance 8000 \
    --size 1280x720 \
    --do "switch:4@0,fire@100" \
    --at 120,300,600
