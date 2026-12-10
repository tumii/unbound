#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Bench scenario: 16 agents on skatepark, two lines 150 m apart (inside the 250 m vision range,
# outside the 25 m spheres), every agent on slot 1 and strafing in 2500 ms segments alternating
# left and right. Exercises the vision rays of stepKnowledge (every 100 ms). The per-step cost is
# knowledge.step on thread knowledge (one frame per step); main.knowledge on thread main is the
# frame's share (collect, due check, world build, submit) and should stay small every frame.
# All 16 agents end alive.
# usage: tools/bench/scenarios/skatepark_knowledge.sh [out_dir] [extra scene flags...]
# Env: MAP (ubd_skatepark), UNTIL_MS (10000, at least 1000), BENCH_WRAP (a command prefix).
# Run `bazel build //tools/bench` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
name=skatepark_knowledge
out="${1:-generated/bench/${name}}"
shift || true
MAP="${MAP:-ubd_skatepark}"
UNTIL_MS="${UNTIL_MS:-10000}"
# shellcheck source=tools/bench/scenarios/layout.sh
source tools/bench/scenarios/layout.sh
bench_args=()
bench_do=()
layout 75000
switch_all 1 $(seq 0 15)
strafe_all
run_scenario "$name" "$out" "$@"
