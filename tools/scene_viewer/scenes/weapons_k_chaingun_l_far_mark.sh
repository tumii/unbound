#!/usr/bin/env bash
# ISSUE 26-10-30-04 Decide: a visible dot at the wrist laser's end?
# The chaingun L's laser mark beyond 500 m (P-WPN-13): the mark is the wrist laser's end. A heavy
# stands still on a 90 m tall box on `rolling_hills_1600x1600` (feet at exact z 90 m, x -200 m) with
# the laser nearly level at the terrain and fires a 2 s burst. Checked with `scene_trace`: the ego
# stays at z 90000 and the rounds end at about (548, 0, 53) m, about 750 m out. far/: a world camera
# close to that point.
# control/: the same weapon from the ground; rounds end on the pipe's inner surface at x 81.5 m, to
# tell a mark missing at range from one not drawn at all.
# Correct: the beam reaches the terrain and the tracers converge on the dot. Wrong: the beam ends in
# the air at 500 m.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_k_chaingun_l_far_mark}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/far" \
    --map rolling_hills_1600x1600 \
    --suit heavy \
    --weapons melee,pistol,chaingun_s,disc_launcher_m,chaingun_l \
    --structure box:-200000,0,45000,3000,3000,45000 \
    --spawn-xy -200000,0,90000 \
    --camera free \
    --camera-frame world \
    --camera-at 530000,-30000,70000 \
    --look-at 548000,0,53000 \
    --size 1280x720 \
    --do "look:0,-3@0,switch:4@0,fire_hold:2000@400" \
    --at 1600,2000,2400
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
