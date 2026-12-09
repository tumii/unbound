# Bench: sim rows flag regressions after the main frame idles in settle

Area: tools/bench
Where: `tools/bench/bench_runner.cpp` (`mainFrame`, `work.settle()`), `tools/bench/scenarios/skatepark_firefight.sh`

- [ ] In `skatepark_firefight.sh`, `sim.agents` p99 compares REGRESSED (+13-18 % against a bench whose main frame computed the tilts itself) when the bench runs unpinned, in 3 of 3 alternating runs; pinned to one core (`BENCH_WRAP="taskset -c 3 ..."`) it matches within 0.2 %. `stepWorld` is unchanged. The overlays job never overlaps `stepWorld` (`settle` waits for both workers before the next sim frame), so the likely cause is the bench thread idling about 47 ms in `settle` and then stepping on a cold or down-clocked core. Make the sim rows comparable: pin the bench thread by default, or compare sim rows only from pinned runs. Done when an unchanged sim gives no REGRESSED sim row between two builds that differ only in client work.

The timings above were taken on the older, larger skatepark layout; rebench before comparing.

Decided: `bench_runner` pins the bench thread by default, with an environment variable to opt out.
