# PLAN-perf-gate: PA-7b, the render half of the perf gate (per-GPU baselines), and the `profile.sh` perf fix

Status: ready (both dependencies, PA-7a's `perf_gate.py` and scene_viewer's `--bench-frames`, are on `main`)

Pair: low
Backlog source:
- `PLAN-RUNWAY-playtest-automation.md` PA-7 ("discrete GPU and iGPU, selected through Mesa");
- `PLAN-pa7a-perf-gate.md` "Out of scope / follow-ups", PA-7b;
- `PLAN-RUNWAY-perf.md` piece P2b.

Concept sources: none (measurement tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

PA-7a gates the CPU work of the bench scenarios, judging each against the stored baseline of the machine it runs on.
This plan adds the same gate for the GPU frame:
- the nine staged scenes of probe `render-bench-1`, rendered by `scene_viewer --bench-frames 300` on a chosen GPU of the developer's machine;
- judged on means against baselines `dev-dgpu` and `dev-igpu`.

It also fixes `tools/profile.sh perf`, which fails on this machine.

## Scope

- In:
  - `tools/bench/perf_gate.py`:
    - a `--render dgpu|igpu` option for `check` and `record`;
    - the GPU table, the render scenes, and the helpers `render_scenarios`, `device_from_log`, `gpu_matches`.
  - `tools/bench/perf_gate_test.py`: the tester adds cases.
  - `tools/profile.sh`: the `perf record` event.
- Out:
  - Baseline files: the orchestrator records them after merge.
  - Any change to PA-7a's CPU behaviour, to `compare.py`, or to scene_viewer.
  - Other machines.
  - libm debug symbols for perf (a developer install).

## Current state

- **`tools/bench/perf_gate.py`** (PA-7a, on `main`; baseline `tools/bench/baselines/dev/` committed):
  - `main(argv)`: argparse `command` in (`check`, `record`), `machine`, `--no-build`, `--keep`, `--baselines` (default `DEFAULT_BASELINES` = `tools/bench/baselines`).
    - argparse failures return their code (2);
    - a name outside `MACHINE_PATTERN` (`[a-z0-9][a-z0-9-]*`) returns 2;
    - an existing `--keep` directory returns 2.
  - `command_check(args)` (:189), in this order:
    1. the baseline files (`machine.json`, every `<scenario>/summary.json`) must exist and parse, else 2;
    2. `machine.json`'s `cpu`/`nproc` must equal `this_machine()`, else 3;
    3. `environment_refusal()` (`busy`) gives 3;
    4. `build_bench()` (`bazel build //tools/bench`) failing gives 4;
    5. `prepare_work`, then `run_check`.
  - `run_check` (:243): `run_all(work, RUNS)` → `median_summary` per scenario → `run_compare(baseline dir, median dir, False)` → `PASS (<n> scenarios on <machine>)` or `REGRESSED in ...`.
  - `command_record` / `run_record` (:266, :283):
    - busy → 3; build failure → 4;
    - `run_all(work, 2 * RUNS)`, then the halves compared both ways; any REGRESSED → 3 `too noisy to record`;
    - writes the median of all runs per scenario, then `machine.json` = `{"cpu", "nproc", "until_ms", "runs"}`.
  - These functions read the module constants directly:
    - `run_all` loops over `SCENARIOS` and calls `run_scenario_once(scenario, out_dir)` (the bench script with `UNTIL_MS`);
    - `run_compare` passes `THRESHOLD_PERCENT` and `FLOOR_US`;
    - the check, PASS line and record loops use `SCENARIOS`.
  - Helpers: `median_summary`, `machine_identity`, `busy`, `this_machine`, `read_json`, `write_json`, `prepare_work`, `environment_refusal`. `RUNS` = 3.
- **scene_viewer** (on `main`):
  - `--bench-frames N` (`SceneScript::bench_frames`) renders `k_scene_bench_warmup_frames` (30), then N frames with synchronous GPU frames, and writes `<out>/bench/summary.json` (thread `main`, scopes `render.*` with `render.world` and `render.gpu_wait`). It prints `[bench] wrote <dir> (<N> frames)`;
  - `GpuContext` prints `[render] GPU device: <name> (<driver>)` to stderr at every 3D start (`gpu_context.cpp:36`);
  - without a GPU (the sandbox hides `/dev/dri`) it exits 3.
  - The orchestrator's check after merge: RX 7700 XT, flat map, 300 frames, 447 µs mean, `render.gpu_wait` present.
  - Two open issues on bench frames:
    - ISSUE 26-12-13-02: bench frames draw with `PlayerInputState{}`, so `--camera first|third` views use yaw and pitch 0. This affects `drydock_third` below. Its baseline is still consistent from run to run, and probe `render-bench-1` measured it that way. When that issue is fixed, the drydock baselines are re-recorded.
    - ISSUE 26-12-13-03: a free-camera bench without a pose at the last tick records N empty frames and exits 0. The gate refuses such a run (`drew_every_frame` below).
- **Probe `render-bench-1`** (`probes/render-bench-1/`, BASE `4028e3c`, sanity S1-S4 passed; 56 runs outside the sandbox):
  - `MESA_VK_DEVICE_SELECT=<vendor:device>` with `MESA_VK_DEVICE_SELECT_FORCE_DEFAULT_DEVICE=1` put every run on the intended GPU.
  - Device names: `AMD Radeon RX 7700 XT (RADV NAVI32)` for `1002:747e`; `AMD Ryzen 7 7800X3D 8-Core Processor (RADV RAPHAEL_MENDOCINO)` for `1002:164e`.
  - A run takes 23-58 s: map load, mesh build, 30 + 300 frames.
  - Repeat spread (max−min)/median of the frame mean over 3 runs:
    - iGPU 0.2-6.6 %;
    - dGPU 1-6 % between runs 2 and 3, but run 1 was up to +52 % slower on three scenes. One slow run out of three is what the median removes, and a slow first run is what the warm-up run removes.
  - Frame means, iGPU / dGPU:
    - empty flat: 4.09 / 0.59 ms;
    - 16 CORE heavies facing: 10.09 / 3.86 ms;
    - `ta_drydock` top view: 27.7 / 1.31 ms.
- `tools/profile.sh` runs `perf record -F 999 --call-graph fp`. At `perf_event_paranoid` 2 (this machine) it fails with "Failure to open any events for recording". Probe `projectile-profile-1` recorded fine with `-e cycles:u --user-callchains`.

## Design

### Suite parameter (refactor first, no behaviour change)

The CPU path keeps its exact behaviour and output. Add a small immutable `Suite` value (a `collections.namedtuple` or frozen dataclass) and pass it through the measuring functions instead of reading the module constants:
- fields: `names` (tuple of scenario names), `run_once(name, out_dir) -> summary | None`, `build() -> bool`, `threshold_percent`, `floor_us`, `label` (the PASS line's noun: `scenarios` or `scenes`);
- `CPU_SUITE` is built from `SCENARIOS`, `run_scenario_once`, `build_bench`, `THRESHOLD_PERCENT`, `FLOOR_US`, `"scenarios"`;
- `run_all(work, runs, suite)`, `run_compare(base, new, capture, suite)`, and `command_check`, `run_check`, `command_record`, `run_record` take the suite.

PA-7a's tests must pass unchanged after this step. Where they call these functions without a suite, give the suite parameter the default `CPU_SUITE`.

### Command line (additions to PA-7a's)

```
python3 tools/bench/perf_gate.py check  <machine> --render (dgpu|igpu) [PA-7a's options]
python3 tools/bench/perf_gate.py record <machine> --render (dgpu|igpu) [PA-7a's options]
```

Without `--render`, nothing changes.
With `--render G`:
- The baseline directory is `<baselines>/<machine>-<G>/`: `machine.json` plus one `<scene>/summary.json` per scene. The developer's are `dev-dgpu` and `dev-igpu`.
- `machine.json` is `{"cpu", "nproc"}` as PA-7a, plus `"gpu": <device name from the log>`, `"frames": 300`, `"runs": RUNS`.
- The scenarios are `render_scenarios()` instead of the bench scripts, and the build target is `//tools/scene_viewer:scene_viewer`.
- Judging uses the same `compare.py --stats mean` with `RENDER_THRESHOLD_PERCENT = 20.0` and `RENDER_FLOOR_US = 200.0`. These come from 3 × the largest single-run spread (6.6 %), rounded up. The floor covers the dGPU's sub-millisecond scenes, where 20 % of 0.59 ms is under it.

`check <machine> --render G`, in this order (PA-7a's order, with the GPU steps inserted):
1. Name check; a bad `G` exits 2. Then the baseline presence check: `machine.json` and every scene's summary under `<machine>-<G>`, exit 2 naming the missing path.
2. `machine.json`'s `cpu` or `nproc` differs from this machine: exit 3, as PA-7a.
3. `/dev/dri` missing: exit 3 with `perf_gate: no /dev/dri; run outside the sandbox`.
4. `busy()`: exit 3, as PA-7a.
5. Build unless `--no-build`; a failure exits 4.
6. One warm-up run of the first scene into `<work>/warmup/`, discarded. Then each scene `RUNS` times into `<work>/<scene>/run<i>/`:
   - command: `bazel-bin/tools/scene_viewer/scene_viewer --out <run dir> --bench-frames 300 <scene args>`;
   - environment: the current one plus `MESA_VK_DEVICE_SELECT=<GPUS[G][0]>` and `MESA_VK_DEVICE_SELECT_FORCE_DEFAULT_DEVICE=1`;
   - stderr is saved to `<run dir>/log.txt`;
   - a non-zero exit, or no `<run dir>/bench/summary.json`, exits 4, naming the scene and the log;
   - a summary for which `drew_every_frame` is false exits 4 with `perf_gate: scene <scene> drew nothing (ISSUE 26-12-13-03)`.
   - After the warm-up run and after every run:
     - `gpu_matches(G, device_from_log(log))` false: exit 3, `perf_gate: ran on '<device>', expected <G>`;
     - for `check`, the device not equal to `machine.json`'s `gpu`: exit 3, `perf_gate: baseline <machine>-<G> was recorded on <gpu>, this is <device>`.
7. Medians and compare per scene, as PA-7a. The last line is `perf_gate: PASS (9 scenes on <machine>-<G>)` or `perf_gate: REGRESSED in <scene>, ...`.

`record <machine> --render G` is PA-7a's `record`:
- with the GPU steps 3, 4 and 6 above;
- 2×`RUNS` runs per scene and the halves' self-check at the render threshold;
- it writes `machine.json` with the device name the warm-up run printed.

GPU table (machine facts of the developer's box; a module constant with that comment):

| G | `MESA_VK_DEVICE_SELECT` | device name must contain |
|---|---|---|
| `dgpu` | `1002:747e` | `RX 7700 XT` |
| `igpu` | `1002:164e` | `RAPHAEL_MENDOCINO` |

Render scenes (a module constant; the arguments exactly as probe `render-bench-1` ran them):

```python
FLAT = ["--map", "flat", "--suit", "light", "--spawn-xy", "-1500,0", "--camera", "free",
        "--camera-frame", "world", "--camera-at", "0,0,1700", "--look-at", "11000,0,1000",
        "--at", "100"]
```

`grid(x0, team, sign)` gives 16 `--agent` pairs `suit=heavy,team=<team>,x=<sign*(x0+dx)>,y=<y>,yaw=180`, for dx in 0, 1500, 3000, 4500 and y in −2250, −750, 750, 2250. Team 1 draws CORE and team 2 DEEP (`render/faction_style.hpp` `factionOfTeam`).

| scene | args |
|---|---|
| `empty` | `--size 1920x1080 --suit-model mesh` + FLAT |
| `core16_face` | `--size 1920x1080 --suit-model mesh` + FLAT + grid(9000, 1, 1) |
| `core16_back` | `--size 1920x1080 --suit-model mesh` + FLAT + grid(9000, 1, −1) (the heavies stand behind the camera) |
| `core16_body` | `--size 1920x1080 --suit-model body` + FLAT + grid(9000, 1, 1) |
| `core16_far` | `--size 1920x1080 --suit-model mesh` + FLAT + grid(40000, 1, 1) |
| `deep16_face` | `--size 1920x1080 --suit-model mesh` + FLAT + grid(9000, 2, 1) |
| `core16_face_720` | `--size 1280x720 --suit-model mesh` + FLAT + grid(9000, 1, 1) |
| `drydock_third` | `--size 1920x1080 --map ta_drydock --camera third --at 100` |
| `drydock_top` | `--size 1920x1080 --map ta_drydock --camera top --distance 80000 --at 100` |

Wall time per GPU, at 23-58 s per run (probe):
- `check`: 1 + 9 × 3 = 28 runs, 11-27 min;
- `record`: 1 + 9 × 6 = 55 runs, 21-53 min.

### Public API sketch (additions to `tools/bench/perf_gate.py`)

```python
GPUS: dict[str, tuple[str, str]]
"""G -> (MESA_VK_DEVICE_SELECT value, substring the device name must contain), for the developer's
machine: "dgpu" -> ("1002:747e", "RX 7700 XT"), "igpu" -> ("1002:164e", "RAPHAEL_MENDOCINO")."""

RENDER_FRAMES = 300
RENDER_THRESHOLD_PERCENT = 20.0
RENDER_FLOOR_US = 200.0

def render_scenarios() -> dict[str, list[str]]:
    """Scene name -> scene_viewer arguments (without --out and --bench-frames), in run order:
    empty, core16_face, core16_back, core16_body, core16_far, deep16_face, core16_face_720,
    drydock_third, drydock_top. Every list holds exactly one --size: 1280x720 for
    core16_face_720, 1920x1080 for the others. The six grid scenes (the names containing "16")
    hold 16 --agent values each, `empty` and the two drydock scenes none. Every grid agent's x
    is negative in core16_back and positive in the other grid scenes; its team is 2 in
    deep16_face and 1 in the others. The flat scenes carry --suit-model body in core16_body and
    --suit-model mesh in the others."""

def device_from_log(text: str) -> str | None:
    """The rest of the first line containing "[render] GPU device: " after that marker, stripped;
    None when no line has it."""

def gpu_matches(gpu: str, device: str | None) -> bool:
    """Whether `device` contains GPUS[gpu][1]; False for None. Pre: gpu is a key of GPUS."""

def drew_every_frame(summary: dict) -> bool:
    """Whether the summary's `main` thread has a scope named `render.world` whose `frames_with`
    equals the thread's `frames` and is above 0. False when the thread or the scope is missing.
    (A free-camera bench without a pose returns before drawing, ISSUE 26-12-13-03.)"""
```

`main` (PA-7a's) takes `--render` as above; its docstring gains the render exit reasons:
- 3 for no `/dev/dri`, the wrong GPU, or a GPU other than the baseline's;
- 4 for a scene_viewer failure.

### `tools/profile.sh`

- The perf prefix becomes `perf record -e cycles:u --user-callchains -F 999 --call-graph fp -o $out/perf.data --`.
- The usage comment for `perf` names the two flags and why: user-space events only, which `perf_event_paranoid` 2 allows.
- Nothing else changes.

### Blast radius

- Changed:
  - `tools/bench/perf_gate.py` (additions);
  - `tools/bench/perf_gate_test.py` (tester);
  - `tools/profile.sh`.
- No C++, so 0 dependents rebuild.
- Size: 3 files, 1 module, about 40-60 coder turns (the suite refactor touches six functions of `perf_gate.py`).

### Derived data

- Baselines `tools/bench/baselines/dev-dgpu/` and `dev-igpu/`: the orchestrator records them after merge (Sequencing). A later merge that changes rendering cost on purpose re-records with the developer's go, the runway's rule.
- `docs/PLAYTEST.md`: after the first baselines, the orchestrator retires P-PERF-09, -10 and -11 and cuts P-PERF-12 to its visual criteria (Playtest steps).
- `docs/ORCHESTRATION.md` and `docs/status/maps.md` get the render gate's run rule (Sequencing).

## Acceptance criteria

1. Without `--render`, PA-7a's behaviour is unchanged; its tests pass unchanged.
2. Run in the sandbox, `check dev --render igpu --baselines <dir holding a valid dev-igpu machine.json for this CPU and every scene summary>` exits 3 with `no /dev/dri`, before building. The reviewer runs it with a hand-made directory.
3. Usage errors exit 2 without building: `--render tpu`; `--render` without a value.
4. `check m --render igpu --baselines <empty dir>` exits 2 and names `<dir>/m-igpu/machine.json`.
5. `render_scenarios()` equals the table: nine names in order, with FLAT and grid as defined.
6. `tools/profile.sh` holds `-e cycles:u --user-callchains` in its perf prefix, and nothing else in it changed.
7. Merge run by the orchestrator, outside the sandbox, with no build or test running:
   - `record dev --render igpu` and `record dev --render dgpu` each exit 0;
   - `tools/bench/baselines/dev-igpu/` and `dev-dgpu/` are committed with nine scene summaries each;
   - an immediate `check dev --render igpu` exits 0.

## Test contract

Additions to `tools/bench/perf_gate_test.py`:
- `device_from_log`:
  - a log with `[render] GPU device: AMD Radeon RX 7700 XT (RADV NAVI32) (radv)` among other lines gives `AMD Radeon RX 7700 XT (RADV NAVI32) (radv)`;
  - two device lines give the first;
  - none gives None;
  - empty text gives None.
- `gpu_matches`:
  - `dgpu` with the RX name is True;
  - `igpu` with `AMD Ryzen 7 7800X3D 8-Core Processor (RADV RAPHAEL_MENDOCINO) (radv)` is True;
  - crossed is False;
  - None is False.
- `render_scenarios`: every clause of its docstring:
  - the order;
  - one `--size` each, with the 720p exception;
  - 16 agents in the six grid scenes and none in the other three;
  - the sign of x;
  - the team;
  - the suit model.
- `drew_every_frame`:
  - `main` with 300 frames and `render.world` `frames_with` 300 is True;
  - `frames_with` 299 is False;
  - `render.world` missing is False;
  - `main` missing is False;
  - 0 frames with `frames_with` 0 is False.
- PA-7a's existing cases pass unchanged (the suite refactor keeps the CPU behaviour).
- `main`:
  - `--render tpu` gives 2;
  - `check m --render igpu --baselines <empty temp dir>` gives 2, naming `<dir>/m-igpu/machine.json`;
  - the same with a `machine.json` naming another CPU gives 3.
  - None of these builds anything.
- Do not test:
  - running scene_viewer (GPU, minutes);
  - the threshold values, `RENDER_FRAMES`, or `GPUS`' ids beyond the cases above;
  - wall times;
  - the `/dev/dri` path. It depends on the machine, and the reviewer checks it by acceptance criterion 2.

## Playtest steps

None new.
Superseded once the orchestrator has committed the first render baselines:
- P-PERF-09: mesh against body, facing and back-turned, CORE and DEEP. Covered by `core16_face`, `core16_back`, `core16_body` and `deep16_face`, on both GPUs.
- P-PERF-10: off-screen agents. Covered by `core16_back` against `core16_face`.
- P-PERF-11: tube skins at distance. Covered by `core16_face` and `core16_far`.
- P-PERF-12: cut to its visual criteria (suit parts in colour in all views, spawn zones on map select). Its "Report the four figures" goes.

## Sequencing

1. `tools/profile.sh`: perf prefix and comment.
2. `perf_gate.py`: the `Suite` refactor and `CPU_SUITE`. Check: PA-7a's `perf_gate_test` passes unchanged, and `check dev --no-build --baselines <empty dir>` still exits 2 naming `machine.json`.
3. `GPUS`, the render constants, `render_scenarios`, `device_from_log`, `gpu_matches`, `drew_every_frame`.
4. A render suite per G (its `run_once` runs scene_viewer with the Mesa environment, saves the log, and applies the device and `drew_every_frame` checks; its `build` builds `//tools/scene_viewer:scene_viewer`). Then `main`'s `--render`, the baseline directory `<machine>-<G>`, the `/dev/dri` refusal, the warm-up run, and render `machine.json`'s `gpu` field and its check.
5. `tools/run_tests.sh`, `python3 scripts/check_docs_refs.py --check`.
6. After merge, by the orchestrator, outside the sandbox, with no coder building or testing:
   - `python3 tools/bench/perf_gate.py record dev --render igpu`;
   - then `record dev --render dgpu`. A "too noisy" answer means retry when the machine is quiet;
   - commit `tools/bench/baselines/dev-igpu/` and `dev-dgpu/`;
   - the PLAYTEST changes above;
   - a run rule in `docs/ORCHESTRATION.md`, next to the CPU perf gate rule: `check dev --render igpu`, then `--render dgpu`, after merges that touch `src/unbound/render/`, `src/unbound/app/offscreen_renderer.*`, `tools/scene_viewer/` or `maps/`. Meshes are built in code under `src/unbound/render/`, so the first path covers them;
   - ping the planner (`PLAN-RUNWAY-perf.md`).

Each step builds on its own.

## Open questions

None.

## Ready checklist (planner)

- [x] Every addition in the API sketch has its contract; preconditions stated.
- [x] Every number has a source: probe `render-bench-1` for the spread, run time, device names and Mesa selection; the threshold recomputed as 3 × 6.6 %.
- [x] Current-state claims cited from code, PA-7a's plan and probe output read for this plan.
- [x] Derived data listed; baselines by the orchestrator.
- [x] Playtest: none new; superseded steps named, and the IDs exist.
- [x] No dependency edges; no scene shot times beyond `--at 100`.
- [x] Blast radius: one tool directory, 3 files.
- [x] Simulation invariants untouched.
- [x] Open questions empty.
