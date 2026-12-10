#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Bench scenario: the laser scenario plus a firefight: agents 0, 2, 8 and 10 carry sword, pistol
# and the small chaingun, switch to the chaingun and hold fire from 500 ms to the end. Exercises
# the projectile load on top of the lasers. Look at sim.projectiles and sim.collisions, and at
# render-free main costs against skatepark_laser (agents may die here).
# usage: tools/bench/scenarios/skatepark_firefight.sh [out_dir] [extra scene flags...]
# Env: MAP (ubd_skatepark), UNTIL_MS (10000, at least 1000), BENCH_WRAP (a command prefix).
# Run `bazel build //tools/bench` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
name=skatepark_firefight
out="${1:-generated/bench/${name}}"
shift || true
MAP="${MAP:-ubd_skatepark}"
UNTIL_MS="${UNTIL_MS:-10000}"
# shellcheck source=tools/bench/scenarios/layout.sh
source tools/bench/scenarios/layout.sh
bench_args=()
bench_do=()
gunners=(0 2 8 10)
layout 75000 "0=sword;pistol;chaingun_s" "2=sword;pistol;chaingun_s" "8=sword;pistol;chaingun_s" \
    "10=sword;pistol;chaingun_s"
switch_all 1 1 3 4 5 9 11 12 13
strafe_all
lasers
for k in "${gunners[@]}"; do
    bench_do+=("${k}:switch:2@0" "${k}:fire_hold:$((UNTIL_MS - 500))@500")
done
run_scenario "$name" "$out" "$@"
