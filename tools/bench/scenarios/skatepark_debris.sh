#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Bench scenario: the shared skatepark layout (16 agents on two lines 150 m apart, every agent on
# slot 1 and strafing) with the death-debris mirror on. From 1 s on every agent except the viewer
# is left out of the debris suits, so by 1 s all 15 of them have fallen apart once (15 x 30 parts)
# and the field reaches the cap of 448 pieces. The pieces live 5 s, so they fall onto skatepark's
# structures and come to rest. The per-frame cost is main.debris on thread main.
# usage: tools/bench/scenarios/skatepark_debris.sh [out_dir] [extra scene flags...]
# Env: MAP (ubd_skatepark), UNTIL_MS (10000, at least 1000), BENCH_WRAP (a command prefix).
# Run `bazel build //tools/bench` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
name=skatepark_debris
out="${1:-generated/bench/${name}}"
shift || true
MAP="${MAP:-ubd_skatepark}"
UNTIL_MS="${UNTIL_MS:-10000}"
# shellcheck source=tools/bench/scenarios/layout.sh
source tools/bench/scenarios/layout.sh
bench_args=()
bench_do=()
bench_flags=(--debris --debris-vanish 1000)
layout 75000
switch_all 1 $(seq 0 15)
strafe_all
run_scenario "$name" "$out" "$@"
