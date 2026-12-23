#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Bench scenario: 16 agents with the grapple on both sides of the skatepark's central half-pipe
# channel, 18.5 m from its middle. Twelve hook the far side low, back off until the rope bends over
# the near lip and strafe on the rope for the whole run; agents 3, 7, 11 and 15 cast over the
# channel every 3 s. Exercises the rope sweeps of attached, bent and flying ropes: look at
# sim.step_world on thread sim. All 16 agents end alive.
# usage: tools/bench/scenarios/skatepark_rope.sh [out_dir] [extra scene flags...]
# Env: MAP (ubd_skatepark), UNTIL_MS (10000, at least 2700: the ropes' step back ends there),
# BENCH_WRAP (a command prefix).
# Run `bazel build //tools/bench` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
name=skatepark_rope
out="${1:-generated/bench/${name}}"
shift || true
MAP="${MAP:-ubd_skatepark}"
UNTIL_MS="${UNTIL_MS:-10000}"
# shellcheck source=tools/bench/scenarios/layout.sh
source tools/bench/scenarios/layout.sh
bench_args=()
bench_do=()
bench_arm=grapple
layout 18500
ropes
run_scenario "$name" "$out" "$@"
