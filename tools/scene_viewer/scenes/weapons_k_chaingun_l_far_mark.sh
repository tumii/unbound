#!/usr/bin/env bash
# The chaingun L mark beyond 500 m: a heavy high over `rolling_hills_1600x1600` fires a near-level
# burst (`look:0,-3`) at the slope about 670 m ahead. The heavy free-falls, so the impacts walk back
# from x 475 m at about 1970 ms to x 433 m at about 3360 ms; a world camera looks back over that band.
# control/: the same weapon from the ground at the slope about 82 m ahead (`scene_trace`: rounds end
# at x 81.5 m), to tell a mark missing at range from a mark not drawn at all.
# Correct: marks in both. Wrong: marks in control/ only (lost at range), or in neither (not drawn).
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_k_chaingun_l_far_mark}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/far" \
    --map rolling_hills_1600x1600 \
    --suit heavy \
    --weapons melee,pistol,chaingun_s,disc_launcher_m,chaingun_l \
    --spawn-xy -200000,0,90000 \
    --camera free \
    --camera-frame world \
    --camera-at 440000,-40000,70000 \
    --look-at 455000,0,42000 \
    --size 1280x720 \
    --do "look:0,-3@0,switch:4@0,fire_hold:3000@400" \
    --at 2000,2500,3000,3400
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/control" \
    --map rolling_hills_1600x1600 \
    --suit heavy \
    --weapons melee,pistol,chaingun_s,disc_launcher_m,chaingun_l \
    --camera free \
    --camera-frame world \
    --camera-at 60000,-20000,25000 \
    --look-at 81000,0,19000 \
    --size 1280x720 \
    --do "look:0,1@0,switch:4@0,fire_hold:1500@400" \
    --at 1500,2000
