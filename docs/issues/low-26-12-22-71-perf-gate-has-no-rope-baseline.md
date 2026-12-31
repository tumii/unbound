# The CPU perf gate has no baseline for the rope scenario

Area: tools
Where: `tools/bench/perf_gate.py` (`skatepark_rope`), `tools/bench/baselines/dev/`

`skatepark_rope` is in the gate's scenario list but has no recorded `dev` baseline, so `perf_gate.py check dev` stops with exit 2 before it judges any scenario. All `dev` baselines also predate the exact contact queries, whose costs were meant to move.
Needs a quiet machine (no build and no other agent beside it):

- Build `//tools/bench`, then `perf_gate.py record dev --no-build`; a plain `record` rewrites all six scenarios. To add only the rope one, record with `--baselines <scratch>` and copy `dev/skatepark_rope/summary.json`.
- `skatepark_laser` was not settled on a loaded machine for the leaner step (5854cf7bd against fe229215a): mean 98 % over 72 runs a side, single sets 75 to 114 %, limit 105 %. `skatepark_baseline` at 41 % (limit 60) and `skatepark_firefight` at 77 % (limit 80) hold.
- The rope cost before the exact query can still be measured at 6a4da8237, for comparison.
- One set of three runs is too few beside a busy desktop: with one thread at 100 % `record` refused `skatepark_firefight` as too noisy. A set of all six scenarios takes about 43 s, so more runs cost little. Medians of 10 runs per scenario, `sim` mean per step: baseline 75.5 µs, firefight 200.0, laser 113.4, rope 564.1; of 40 runs on one core: debris 27.6, knowledge 27.4. By the gate's own rule all but the rope pass against the stored baselines.

Done when `perf_gate.py check dev` runs to a verdict on every scenario and `skatepark_laser` is measured within its limit.
