# PLAN-pa7a-perf-gate: a CPU perf gate over the bench scenarios, with stored per-machine baselines

Status: ready
Pair: low
Backlog source: `docs/plans/PLAN-RUNWAY-playtest-automation.md`, piece PA-7 ("A `tools/perf_gate.sh <machine>` that runs the bench scenarios a fixed number of times, compares against stored baselines with `compare.py`, and fails on a regression beyond a threshold per scope"). This plan is the CPU half (PA-7a); the GPU half is PA-7b (follow-ups).
Concept sources: none (tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

`tools/bench` and `compare.py` exist, but every perf plan runs them by hand and adds its own before/after playtest step.
This plan adds one command that answers "did the CPU work of the sim and client frame get slower than this machine's stored baseline?" with an exit code. The command is `python3 tools/bench/perf_gate.py check <machine>`.
It refuses to answer when the answer would be noise:
- on another machine;
- on a busy machine;
- when recording a baseline from runs that disagree with each other.

The orchestrator and the performance planner can then cite one gate run instead of a human measurement.

## Scope

- In:
  - `tools/bench/compare.py`: a `--stats` option. `p99+mean` (default) is today's behaviour; `mean` judges the mean only. The docstring is updated to match.
  - `tools/bench/perf_gate.py`: the gate, with `check` and `record` subcommands and the pure helpers below.
  - `tools/bench/BUILD.bazel`: a `py_test` for the gate's helpers.
  - The baseline layout under `tools/bench/baselines/<machine>/`, written by `record`. The plan ships no baseline (see Sequencing).
- Out:
  - GPU and render measurement: the scene viewer frame profile, the iGPU and discrete-GPU baselines, the F3 `render.*` figures. That is PA-7b.
  - `tools/profile.sh` perf and valgrind smoke checks (follow-up).
  - Any change to the bench binary, the scenarios or `unbound/profile`.
  - When the orchestrator runs the gate. That is an orchestration rule, written by the orchestrator at merge.

## Current state

- **Scenarios.** `tools/bench/scenarios/` holds five canned scenarios: `skatepark_baseline`, `skatepark_debris`, `skatepark_firefight`, `skatepark_knowledge`, `skatepark_laser`.
  - Each is a shell script that runs the already-built `bazel-bin/tools/bench/bench`, with its output directory as `$1` and the env `UNTIL_MS` (default 10000, sim ms).
  - Each writes `<out>/summary.json` (`run_scenario` in `scenarios/layout.sh:83-94`).
- **Build.** `//tools/bench:bench` is a `cc_binary`, `testonly`, with `data = ["//maps:all"]` (`tools/bench/BUILD.bazel:133-152`). The default build is `-O2` (`.bazelrc:12`). The bench runs in the sandbox (`docs/status/maps.md`, "Profiling ... and bench").
- **Summary format** (`unbound/profile/capture_json.cpp:25-27, 90, 100`): `{"threads": [{"name", "frames", "budget_us", "over_budget", "slow_frames", "frame_us": S, "scopes": [{"name", "depth", "calls", "frames_with", "total_us", "share", "per_frame_us": S}]}]}`.
  - `S` is `{"mean", "p50", "p95", "p99", "max"}` in µs.
  - The bench's threads are `sim`, `main`, `knowledge` and `overlays` (probe `pa7-bench-1`).
- **`compare.py`** (`tools/bench/compare.py`): `compare.py BASE NEW [--threshold-percent P] [--floor-us F]`.
  - A row is REGRESSED when `new > base * (1 + P/100)` and `new - base >= F`, on p99 or on mean (`regressed`, lines 58-64).
  - Exit 0 with no REGRESSED row, 1 with at least one, 2 on a missing or bad file or bad arguments.
  - BASE and NEW are a directory holding `summary.json`, or the file itself.
  - Tested by `//tools/bench:compare_test` (`py_test`, `data = ["compare.py"]`, runs the script as a subprocess).

## Design

### Probe results (`probes/pa7-bench-1/`, BASE 8cd8f1a; `probes/pa7-bench-2/`, BASE 8cd8f1a, cumulative)

Machine: 16 CPUs, load average 2 to 5 during the runs (other Bazel servers up). Sanity lines passed: `compare.py` of a summary against itself exits 0, and baseline wall time matched between rounds (0.32 and 0.33 s).

**Gate simulation.** Medians of runs 1..K against medians of runs K+1..2K, both directions, every scenario. A variant passes at (P, F) when it gives 0 REGRESSED rows:

| UNTIL_MS | K | Judged | Smallest passing (P, F) |
|---|---|---|---|
| 10000 | 3 | p99 + mean | (30, 300) |
| 30000 | 3 | p99 + mean | (25, 200) |
| 30000 | 5 | p99 + mean | (15, 100) |
| 30000 | 3 | mean only | (5, 25), and every larger pair |
| 30000 | 5 | mean only | (5, 25), and every larger pair |

**Noise.** Over 10 runs at 30000 ms:
- p99 rows range up to 262 % of their median (laser `main/frame`), because a few frames decide a p99.
- Mean rows range at most 23 % (baseline `sim/frame`), and their medians of 3 agree within 5 %.

**Wall time** per run at UNTIL_MS = 30000: baseline 0.9 s, debris 0.5 s, firefight 7.6 s, knowledge 0.4 s, laser 3.1 s. That is 12.5 s per round.

### Decisions

| Setting | Value | Source |
|---|---|---|
| Judged statistic | mean only; p99 printed, not judged | probes: p99 is noise at any affordable K |
| Runs per scenario `K` | 3 | probe: mean-only clean at K = 3 |
| `UNTIL_MS` | 30000 | the value the mean-only result was measured at |
| Threshold | P = 10 %, F = 50 µs | engineering choice: twice the smallest clean pair (5, 25), because that pair is one draw; also `compare.py`'s defaults |
| Busy | refuse when the 1-minute load average exceeds half the CPU count | engineering choice: the probes ran clean at load 2 to 5 on 16 CPUs |
| Run time | `check` about 40 s (3 rounds), `record` about 75 s (6 rounds), plus the build | 12.5 s per round |

### `compare.py` change

- New option `--stats {p99+mean,mean}`, default `p99+mean`. `regressed` takes the statistics to judge.
- The printed table is unchanged: both columns are still shown, and only the REGRESSED mark follows `--stats`.
- The docstring's REGRESSED paragraph names the option.
- A bad `--stats` value exits 2, like every other bad argument.

### `perf_gate.py`

A script in `tools/bench/`, run from the repo root as `python3 tools/bench/perf_gate.py <command> <machine> [options]`. It calls `compare.py` as a subprocess, by its path next to itself.

**Baselines.** `tools/bench/baselines/<machine>/` holds:
- `machine.json`: `{"cpu": <model name>, "nproc": <int>, "until_ms": 30000, "runs": <K>}`;
- one directory per scenario: `<scenario>/summary.json`, a median summary.

`<machine>` matches `[a-z0-9][a-z0-9-]*`. The developer's machine is named `dev`, recorded by the orchestrator after merge.

**`check <machine>`**, in this order:
1. A bad machine name exits 2. A missing `machine.json`, or a scenario without a baseline summary, exits 2 and names the missing path.
2. When `machine_identity()` of this machine differs from `machine.json` in `cpu` or `nproc`, it exits 3: `perf_gate: baseline <machine> was recorded on <cpu> (<n> CPUs), this is <cpu> (<n> CPUs)`.
3. When `busy()`, it exits 3: `perf_gate: machine busy (load <l> on <n> CPUs), not measuring`.
4. Unless `--no-build`, it runs `bazel build //tools/bench`. A failure exits 4.
5. It runs each scenario K times, `UNTIL_MS=30000` in the env, into `<work>/<scenario>/run<i>`. `<work>` is a fresh temporary directory, or `--keep DIR`, which must not exist yet (exit 2 if it does). A scenario script that exits non-zero, or leaves no `summary.json`, exits 4 and names it.
6. It writes `median_summary` of the K runs to `<work>/<scenario>/median/summary.json`. Then it runs `compare.py <baseline dir> <median dir> --stats mean --threshold-percent 10 --floor-us 50` and prints `=== <scenario>` followed by compare's output.
7. The last line is `perf_gate: PASS (<s> scenarios on <machine>)` with exit 0, or `perf_gate: REGRESSED in <scenario>, ...` with exit 1. A compare exit of 2 exits 2.

**`record <machine>`** does steps 1 (only the name check), 3 and 4, then:
- runs each scenario 2K times;
- compares the median of runs 1..K against the median of runs K+1..2K, in both directions, with the gate's rule;
- on any REGRESSED row, writes nothing and exits 3: `perf_gate: too noisy to record: <scenario>, ...`;
- otherwise writes `machine.json` and, per scenario, the median of all 2K runs as the baseline, replacing an existing baseline, and exits 0 with `perf_gate: recorded <s> scenarios for <machine>`.

`--baselines DIR` replaces `tools/bench/baselines` (default: that directory, relative to the repo root, which is two levels above the script). `--help` prints the usage. Unknown arguments exit 2.

The scenario scripts `cd` to the git top level themselves (`scenarios/*.sh`), so `perf_gate.py` runs them by path from the repo root.

### Public API sketch (`tools/bench/perf_gate.py`)

```python
"""The CPU perf gate: the bench scenarios, K runs each, judged on the mean against a stored
per-machine baseline with compare.py --stats mean. `check` answers pass or regressed; `record`
stores a baseline only when its own runs agree. Exit codes: 0 pass or recorded, 1 regressed, 2 usage
or missing baseline, 3 environment refused (other machine, busy, too noisy to record), 4 build or
scenario failure."""

SCENARIOS = ("skatepark_baseline", "skatepark_debris", "skatepark_firefight",
             "skatepark_knowledge", "skatepark_laser")
RUNS = 3                   # K
UNTIL_MS = 30000
THRESHOLD_PERCENT = 10.0
FLOOR_US = 50.0


def median_summary(summaries: list[dict]) -> dict:
    """The element-wise median of profile summaries, in the first summary's shape.

    Threads and scopes are those of summaries[0], in its order. A scope is matched across summaries
    by (thread name, scope name, occurrence index of that name in the thread). Each of mean, p50,
    p95, p99 and max of `frame_us` and of every `per_frame_us` is the median (statistics.median)
    over the summaries that hold the row. Every other field is copied from summaries[0]. The
    inputs are not modified.
    Pre: `summaries` is non-empty and each has the summary shape; otherwise ValueError.
    """


def machine_identity(cpuinfo_text: str, nproc: int) -> dict:
    """{"cpu": the value of the first `model name` line of /proc/cpuinfo text, stripped, or
    "unknown" when there is none; "nproc": nproc}."""


def busy(load_1min: float, nproc: int) -> bool:
    """True when load_1min > nproc / 2. Pre: nproc >= 1."""


def main(argv: list[str]) -> int:
    """The command line above; returns the exit status."""
```

### Blast radius

`tools/bench` only:
- `compare.py` (its only users are its test and humans);
- `perf_gate.py` (new);
- `BUILD.bazel` (one `py_test`).

No C++ header changes, so 0 dependents rebuild. Size: 3 changed or new files plus tests, 1 module, about 40 to 60 coder turns.

### Derived data

None. Baselines are data the gate writes on a machine, not build products. A change that slows a scenario on purpose is followed by a `record`, with the developer's go (runway decision).

## Acceptance criteria

1. `compare.py A B` without `--stats` behaves exactly as today. `compare_test` passes unchanged.
2. `compare.py A B --stats mean` marks a row REGRESSED only on its mean, and `--stats bogus` exits 2.
3. `perf_gate.py check <machine>` on a machine without that baseline exits 2 and names the missing path, without building or running anything.
4. `perf_gate.py record x` followed by `perf_gate.py check x` on a quiet machine exits 0 both times. The reviewer runs these two commands in the coder's worktree with `--keep` and reads the output. They run in the sandbox.
5. `check` against a baseline whose `machine.json` names another CPU exits 3 with the message above.
6. Nothing is written under `tools/bench/baselines/` by `check`. The coder's branch commits no baseline.

## Test contract

**`compare_test` additions** (tester):
- `--stats mean`:
  - a p99-only rise past P and F is not REGRESSED (exit 0);
  - a mean rise past P and F is REGRESSED (exit 1);
  - a mean rise past P but under F is not.
- `--stats p99+mean` equals the default on the same inputs.
- `--stats` with an unknown value exits 2.

**`perf_gate_test.py`** (new `py_test`, `srcs = ["perf_gate_test.py", "perf_gate.py"]`, `data = ["compare.py"]`; imports `perf_gate`):
- `median_summary`:
  - one summary returns an equal copy;
  - three summaries give the per-field median of each of the five statistics, for `frame_us` and a scope;
  - a scope missing from one summary takes the median of the two that hold it;
  - a thread or scope absent from the first summary is absent from the result;
  - the same scope name twice in a thread is matched by occurrence;
  - an empty list raises ValueError;
  - the inputs are unchanged afterwards.
- `machine_identity`:
  - text with two `model name` lines gives the first, stripped;
  - text without one gives `"unknown"`;
  - `nproc` passes through.
- `busy`: at load `nproc / 2` exactly it is False; `nproc / 2 + 0.01` is True; 0 is False.
- `main`:
  - `check` with a bad machine name (`Dev`, `a/b`, empty) exits 2;
  - `check <m> --baselines <empty temp dir>` exits 2, naming `<temp dir>/<m>/machine.json`. Step 1 runs before any build, so this needs no Bazel;
  - `check <m> --baselines <dir>` where `<dir>/<m>/machine.json` names another CPU exits 3;
  - `--keep` on an existing directory exits 2;
  - an unknown subcommand exits 2.

Smoke scenario: acceptance criterion 4, run by the reviewer. It is not a suite test: it takes over a minute and measures the machine.

Must not be tested: the threshold values, the run count, `UNTIL_MS`, timing of real bench runs, the scenario list's contents.

## Playtest steps

None added, none superseded. The PERF steps are GPU or F3 measurements; they are PA-7b's.

## Sequencing

1. `compare.py --stats` and its docstring.
2. `perf_gate.py` helpers (`median_summary`, `machine_identity`, `busy`) and the `py_test` target in `tools/bench/BUILD.bazel`.
3. `perf_gate.py` `main` with `check` and `record`.

Each step builds and passes on its own. The plan shares no file with PA-8 (`tests/two_process/`), so the two can run in parallel.

After merge (orchestrator, not the coder): run `python3 tools/bench/perf_gate.py record dev` on a quiet machine and commit `tools/bench/baselines/dev/`. If it answers "too noisy", retry when no coder builds. Then write the gate's run rule into `docs/ORCHESTRATION.md` and `docs/status/maps.md`.

## Out of scope / follow-ups

- PA-7b, GPU half:
  - a scene viewer flag that renders N frames of a staged scene in the hidden window and writes `summary.json` with the `render.*` scopes;
  - GPU scenes for P-PERF-09 to -13 (16 CORE heavies facing and back-turned, local lights);
  - baselines `dev-dgpu` and `dev-igpu`, the iGPU selected with `MESA_VK_DEVICE_SELECT=1002:164e MESA_VK_DEVICE_SELECT_FORCE_DEFAULT_DEVICE=1`;
  - it runs outside the sandbox, and its noise needs a measurement on the developer's machine.
- `tools/profile.sh` smoke (perf symbols, callgrind total Ir agreement, P-PERF-04/-05) as a `perf_gate.py` subcommand.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has its contract; preconditions stated.
- [x] Every number has a source (probes or engineering choice) and was recomputed (12.5 s per round x 3 and x 6).
- [x] Current-state claims cited from code read for this plan.
- [x] The threshold premise carries probe results (`pa7-bench-1`, `-2`, sanity passed); derived data: none.
- [x] No playtest steps; none superseded.
- [x] No IDs used; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius: one tool directory.
- [x] No simulation change.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
