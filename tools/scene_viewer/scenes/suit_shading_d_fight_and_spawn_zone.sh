#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# What must not change: at 1280x720 and 1920x1080, once with `--suit-model mesh` and once with
# `--suit-model body`.
# - fight: the heavy ego (team 1, medium disc launcher) and a light suit (agent 1, team 2, small
#   chaingun) 8 m ahead at x = 8 m fire at each other -- the ego a disc at 600 ms, the light a
#   chaingun burst from 300 ms -- shot every 50 ms from 600 to 1600 ms from the side at 12 m:
#   tracers, the disc in flight, its explosion, the thruster outlets, the shield shells.
#   Output: <out>/fight_<model>_<size>/.
# - spawn_zone: the join screen over testbed (bird's-eye camera, the map's spawn zones), shot at
#   0 ms. Output: <out>/spawn_zone_<model>_<size>/.
# Correct: every projectile, tracer, explosion, trail, shell, the thruster glow and flames, the
# spawn zones look the same in both models; with mesh only the suits themselves (and the dark disc
# under their feet) differ. Wrong: a projectile, an explosion or a spawn zone that changed
# brightness or colour, a spawn zone missing or collapsed. Extra arguments after the output
# directory go to the scene viewer. Run `bazel build //tools/scene_viewer //maps:all` first; this
# only runs the already-built binaries.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/suit_shading_d_fight_and_spawn_zone"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer
shots="$(seq -s, 600 50 1600)"

for model in mesh body; do
    for size in 1280x720 1920x1080; do
        "$V" \
            --out "$out/fight_${model}_${size}" \
            --suit heavy \
            --ego-team 1 \
            --weapons "sword,shotgun,chaingun_s,disc_launcher_m,mortar,none" \
            --agent "suit=light,team=2,x=8000,yaw=180,weapons=sword;pistol;chaingun_s;none;none;none" \
            --do "0:aim_at:1@0,0:switch:3@0,0:fire_hold:100@600,1:aim_at:0@0,1:switch:2@0,1:fire_hold:1300@300" \
            --camera side \
            --distance 12000 \
            --size "$size" \
            --suit-model "$model" \
            --at "$shots" \
            "$@"
        "$V" \
            --out "$out/spawn_zone_${model}_${size}" \
            --map ubdev_testbed \
            --menu map-select \
            --size "$size" \
            --suit-model "$model" \
            --at 0 \
            "$@"
    done
done
