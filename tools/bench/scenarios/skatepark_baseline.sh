#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Bench scenario: 16 agents on skatepark, two lines 264 m apart (outside the 250 m vision range)
# on the straight course pipes' floor, every agent on slot 1, nobody moving. Exercises the map
# cost of 16 agents: the sim's volume queries and the knowledge gates without vision rays. Look at the sim frame mean/p99 and its
# sim.* split, and main.knowledge (which should stay cheap here). All 16 agents end alive.
# usage: tools/bench/scenarios/skatepark_baseline.sh [out_dir] [extra scene flags...]
# Env: MAP (ubd_skatepark), UNTIL_MS (10000), BENCH_WRAP (a command prefix, e.g. from tools/profile.sh).
# Run `bazel build //tools/bench` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
name=skatepark_baseline
out="${1:-generated/bench/${name}}"
shift || true
MAP="${MAP:-ubd_skatepark}"
UNTIL_MS="${UNTIL_MS:-10000}"
# shellcheck source=tools/bench/scenarios/layout.sh
source tools/bench/scenarios/layout.sh
bench_args=()
bench_do=()
layout 132000
switch_all 1 $(seq 0 15)
run_scenario "$name" "$out" "$@"
