# PLAN-rope-bench: a bench scenario for ropes

Status: ready
Branch: feature/physics-exact
Pair: low
Backlog source: none; `docs/reports/2026-12-22-physics-review.md` R1 and ISSUE 26-10-25-07, piece PX-4 of `PLAN-RUNWAY-physics-exact.md`
Concept sources: none
Owner of the plan: planner + developer.

## Goal

Ropes are the most expensive thing in the simulation, and no bench scenario has one.
This adds `skatepark_rope`, so the perf gate sees the cost before and after PX-7.

## Scope

- In: the scenario script, a `ropes` function and an arm-item option in `layout.sh`, its entry in `perf_gate.py`.
- Out: recording the baseline (the orchestrator, on a quiet machine); any change to the simulation; closing ISSUE 26-10-25-07 (PX-7 does that).

## Current state

- `tools/bench/scenarios/layout.sh` places 16 agents; `layout` can override weapons, not the arm item. The scene grammar has `--arm-item grapple` for the ego and `arm=grapple` in `--agent`.
- `tools/bench/perf_gate.py` `SCENARIOS` lists the five CPU scenarios; `--compare` needs a baseline directory for each.
- `skatepark_laser.sh` is the shape to follow.
- `ubd_skatepark`'s central channel runs along x: ground at z 20000, lips at y = +-16500, the far side near y = 0.

## Design

1. `layout.sh`, `layout`: with a non-empty global `bench_arm`, append `--arm-item "$bench_arm"` to `bench_args` for the ego (before the ego's `look`) and `,arm=${bench_arm}` to every agent's spec. Unset, the output is what it is today. Its comment gains: "With `bench_arm` set (an --arm-item value) every agent carries that arm item."
2. `layout.sh`, new function after `lasers`, verbatim:

```bash
# ropes: the rope scenario's actions on top of `layout 18500` with bench_arm=grapple. Agents with
# k mod 4 = 3 cast over the channel every 3000 ms (the hook flies its full range and retracts); the
# others hook the far side of the channel, step back until the rope bends over the near lip, then
# strafe with a step back between the turns.
ropes() {
    local k yaw at i len
    local dirs=(l b r b)
    for k in $(seq 0 15); do
        yaw=90
        if ((k >= 8)); then yaw=270; fi
        if ((k % 4 == 3)); then
            bench_do+=("${k}:look:${yaw},10@0")
            for at in $(seq $((100 + k / 4 * 750)) 3000 $((UNTIL_MS - 700))); do
                bench_do+=("${k}:throw_hold:600@${at}")
            done
            continue
        fi
        bench_do+=("${k}:look:${yaw},-30@0" "${k}:throw_hold:600@100" "${k}:move:b:1500@1200")
        at=2700 i=0
        while ((at < UNTIL_MS)); do
            len=$((UNTIL_MS - at < 600 ? UNTIL_MS - at : 600))
            bench_do+=("${k}:move:${dirs[i % 4]}:${len}@${at}")
            at=$((at + 600)) i=$((i + 1))
        done
    done
}
```

3. `tools/bench/scenarios/skatepark_rope.sh`, executable, verbatim:

```bash
#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Bench scenario: 16 agents with the grapple on both sides of the skatepark's central half-pipe
# channel, 18.5 m from its middle. Twelve hook the far side low, back off until the rope bends over
# the near lip and strafe on the rope for the whole run; agents 3, 7, 11 and 15 cast over the
# channel every 3 s. Exercises the rope sweeps of attached, bent and flying ropes: look at
# sim.step_world on thread sim. All 16 agents end alive.
# usage: tools/bench/scenarios/skatepark_rope.sh [out_dir] [extra scene flags...]
# Env: MAP (ubd_skatepark), UNTIL_MS (10000, at least 1000), BENCH_WRAP (a command prefix).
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
```

4. `perf_gate.py`: `"skatepark_rope"` is the last entry of `SCENARIOS`.

Numbers are engineering choices, found by trying them on the built bench: 18.5 m and pitch -30 put the hook low on the far side so that stepping back bends the rope over the near lip; 600 ms segments with a step back keep it bent.

### Evidence

Run on the merged branch (`5a7271aa7`), 30 s, scripts exactly as above; probe `probes/rope-bench-1`:
- All 12 hooks attach once and hold to the end; 8.9 bends on average over the 12 ropes, at most 2 on one; the four casters have a hook in flight for 200 to 250 ticks each; all 16 agents end alive.
- `sim.step_world` mean 3.5 ms, p99 5.5 ms; `sim.tethers_mines` is 95 % of it. The machine was not idle, so these are not a baseline.

### Blast radius

No header. Three files under `tools/bench`, one new; roughly 10 coder turns.

### Derived data

A new baseline directory `tools/bench/baselines/dev/skatepark_rope`: recorded by the orchestrator with `perf_gate.py` when the plan merges. Until then `--compare` has no baseline for it.

## Acceptance criteria

- `skatepark_rope.sh` and `ropes` are as printed above.
- With `bench_arm` unset, `layout` appends exactly what it appended before; the five existing scenario scripts are unchanged.
- `UNTIL_MS=30000 tools/bench/scenarios/skatepark_rope.sh` exits 0, prints `agents first=16 last=16`, and `sim.tethers_mines` is the largest scope under `sim.step_world`.
- `SCENARIOS` ends with `"skatepark_rope"` and `//tools/bench:perf_gate_test` passes.

## Test contract

`perf_gate_test` already runs over `SCENARIOS`; it must pass with the new entry. No new test.
Do not test: any time, the number of bends.

## Playtest steps

None.

## Sequencing

One commit. Can run beside PX-5 (disjoint files).

## Open questions

None.
