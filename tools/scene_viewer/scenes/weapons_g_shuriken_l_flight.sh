#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The shuriken L round in flight, from a fixed side profile: what matters is the STRAIGHT, level
# trajectory (no gravity drop, no bounce), which a side view shows directly (the flat disc-normal body
# reads edge-on from the side when flying level, see render/disc_pose.hpp's axis rule). `look:0,0@0`
# aims level, so the round leaves at about 139 m/s and holds its height. 120ms: 20ms after the
# fire@100 shot, about 3 m out. 300ms: 200ms out, about 28 m away. 600ms: 500ms out, about 69 m away,
# outside this camera's FOV at --distance 8000: a far frame still confirms the shot fired.
# Wrong: any blast/knockback marker, a visible arc (height drop) between frames, the body reading as a
# sphere instead of a disc silhouette.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_g_shuriken_l_flight}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --map flat \
    --weapons sword,pistol,chaingun_s,disc_launcher_m,shuriken_launcher_l \
    --camera side \
    --distance 8000 \
    --size 1280x720 \
    --do "look:0,0@0,switch:4@0,fire@100" \
    --at 120,300,600
