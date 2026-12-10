#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Bench scenario: the knowledge layout (150 m apart, strafing) plus lasers: the ego holds its wrist
# laser (--laser); agents 1, 2, 3, 9, 10, 11 aim at their opposite and hold the laser for the
# whole run; the heavies 6, 7, 14, 15 switch to the mortar on the large carrier (laser always on,
# ballistic tilt) and aim at their opposite. Exercises the ego and agent laser casts, laser
# tracking, tracked tubes and the ballistic tilt. Look at main.previews and main.ballistic_tilt;
# the world's overlays and tilts are overlays.parts and overlays.tilts on thread overlays; the
# per-step knowledge cost (laser tracking included) is knowledge.step on thread knowledge.
# All 16 agents end alive.
# usage: tools/bench/scenarios/skatepark_laser.sh [out_dir] [extra scene flags...]
# Env: MAP (ubd_skatepark), UNTIL_MS (10000, at least 1000), BENCH_WRAP (a command prefix).
# Run `bazel build //tools/bench` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
name=skatepark_laser
out="${1:-generated/bench/${name}}"
shift || true
MAP="${MAP:-ubd_skatepark}"
UNTIL_MS="${UNTIL_MS:-10000}"
# shellcheck source=tools/bench/scenarios/layout.sh
source tools/bench/scenarios/layout.sh
bench_args=()
bench_do=()
layout 75000
switch_all 1 0 1 2 3 4 5 8 9 10 11 12 13
strafe_all
lasers
run_scenario "$name" "$out" "$@"
