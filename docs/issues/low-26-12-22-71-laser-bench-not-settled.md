# The laser scenario's cost is not settled against its limit

Area: tools
Where: `tools/bench/perf_gate.py` (`skatepark_laser`), `tools/bench/baselines/dev/`

- `skatepark_laser` was not settled on a loaded machine for the leaner step (5854cf7bd against fe229215a): mean 98 % over 72 runs a side, single sets 75 to 114 %, limit 105 %. Needs a quiet machine and both commits built. A set of all six scenarios takes well under a minute, so more than three runs cost little.
- The rope cost before the exact query can still be measured at 6a4da8237, for comparison; with it `sim` takes about 565 µs a step.

Done when `skatepark_laser` is measured within its limit on a quiet machine, or the limit is dropped.
