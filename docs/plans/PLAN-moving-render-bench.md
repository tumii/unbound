# PLAN-moving-render-bench: scene_viewer times one frame per simulated tick, and the render gate judges a moving 16-heavy fight

Status: ready
Pair: low
Backlog source: docs/plans/PLAN-RUNWAY-perf.md, piece P2c (the developer's 12-13 target decision; no backlog file)
Concept sources: none (tooling). Developer decision recorded in `PLAN-RUNWAY-perf.md` "Developer decisions, 12-13": targets on the iGPU at 1920x1080 are 2.78 ms (medium detail, body suits) and 6.94 ms (high detail, mesh suits), "if that scene is not static but suits are moving and bullets/explosions/shields/skii effects are in play".
Owner of the plan: planner + developer.

## Goal

The render perf gate measures only frozen scenes today: `--bench-frames` redraws the last tick. The developer's frame targets are judged on 16 heavies about 10 m away that run, ski, jet and fire, with bullets, explosions and shield hits on screen.

This plan adds that measurement:
- scene_viewer's `--bench-from <ms>` times one frame per simulated tick from `<ms>` to the run's last tick;
- `tools/bench/perf_gate.py --render` gains two such scenes: mesh suits for the high-detail target, body suits for the medium one.

## Scope

- In:
  - `--bench-from <ms>` in the scene script grammar, with its parse errors;
  - scene_viewer's per-tick timed frames, its capture, and its exit 2 when the window is empty;
  - the two moving render scenes `core16_moving` and `core16_moving_body` in `perf_gate.py`, judged like the other render scenes;
  - adapting the one existing gate test that builds a fake render baseline from the scene list.
- Out:
  - ISSUE 26-12-13-02 (`--bench-frames` view direction) and ISSUE 26-12-13-03 (an empty free-camera bench); this plan neither fixes nor closes them;
  - any change to the nine static render scenes, the thresholds, `RENDER_FRAMES` or the CPU suite;
  - a test that guards the moving scene's sim properties (see "Out of scope / follow-ups");
  - a 720p moving scene (the developer set no 720p target);
  - recording baselines; the orchestrator does that after the merge (Sequencing step 4).

## Current state

**Scene script.** `tools/scene_viewer/scene_script.hpp`, target `//tools/scene_viewer:scene_script`:
- `SceneScript::bench_frames` (`std::optional<int>`, `--bench-frames <N>`, N in [1, 100000], else `"invalid --bench-frames '<v>'"`; the last one wins);
- `k_scene_bench_warmup_frames = 30` (:42) and `k_scene_tick_ms` (:39, 10 ms).

`parseSceneArgs` (`scene_script.cpp`):
- parses `--bench-frames` at :905 and `--until` at :1125;
- runs its "after the whole argv" checks at :1134-1194;
- sorts and deduplicates `shots_ms` at :1252.

`scene_trace` and `bench` parse and ignore `bench_frames`.

**scene_viewer.** `tools/scene_viewer/scene_viewer.cpp`:
- The file comment (:94-103) lists the exit codes: 0, 2 bad argument and others, 3 GPU or window, 5 trace or capture write.
- `last_tick = lastSceneTick(script)` is computed at :616, before the renderer boots at :627.
- `UNBOUND_GPU_SYNC` is set when `bench_frames` is present (:623-625).
- The tick loop (:1098-1127) steps `stepWorld`, the presentation fold, the knowledge tracker and the trace, then calls `render_tick` once per tick: untimed, or once per shot with a screenshot.
- The `--bench-frames` block (:1129-1159):
  - renders 30 untimed warm-up frames, then N frames of the last tick, each inside `bench_profile.beginFrame/endFrame` with a `ThreadProfile` named `main` installed;
  - writes `profile::writeCapture(<out>/bench, "scene_viewer", ...)`;
  - prints `[bench] wrote <dir> (<N> frames)` and exits 5 on a write failure.

`lastSceneTick` (`scene_runner.cpp:736`) = max(until, last shot, max over actions of at + duration) / 10.

**Render gate.** `tools/bench/perf_gate.py`:
- `render_scenarios()` (:229-261) returns nine static scenes;
- `render_suite(gpu, ...)` (:302-360): `run_once` always passes `--bench-frames RENDER_FRAMES` (300) plus the scene's arguments, and `drew_every_frame` refuses a run whose `main` thread `render.world` `frames_with` differs from `frames`;
- `command_check` exits 2 when a baseline lacks a `summary.json` for any suite name (:419-423).

Baselines `tools/bench/baselines/dev-igpu/` and `dev-dgpu/` (7fe9cc8) hold the nine static scenes. The GPU run rule is in `docs/ORCHESTRATION.md` :69. The test `tools/bench/perf_gate_test.py` `test_render_check_against_other_cpu_exits_3` (about :422-434) writes a fake baseline for `render_scenarios()` only.

**Detail presets.** `src/unbound/serve/first_start.hpp:73-77`:
- medium: body suits, `glow_percent` and `local_lights` at their `GameConfig` defaults;
- high: the same with mesh suits.

scene_viewer draws with `glow_percent = 100` (`SceneScript`) and `FrameScene::local_lights = 32` (`renderer_api.hpp:378`). Both equal the `GameConfig` defaults (`game_config.hpp:106, 111`). So `--suit-model body` is the medium preset and `--suit-model mesh` is the high one.

**Scene probes.** `probes/moving-scene-{1..5}/`, all on BASE `1913ceb`, CPU only, through `parseSceneArgs`, `buildSceneSetup` and `stepScene` on `--map flat`. Five rounds; the last one, `probes/moving-scene-5/`, variant V16, passes every check over ticks 100..399:

| Check | V16 |
|---|---|
| Deaths | 0 |
| Heavies alive | 16 at every tick |
| Heavy feet, x | 6886..16693 mm |
| Heavy feet, y | -3857..4228 mm |
| Feet z | 0..63 mm |
| Rounds in flight | in 300 of 300 ticks (mean 4.7) |
| Live explosion | in 300 of 300 ticks; the nearest blast stays 7755 mm from any heavy |
| Shield blocks | 159, on 12 heavies |
| Skiing agent-ticks | 900 of 4800 |

The sanity lines passed: 17 agents, last tick 399, spawn shield 500. Two variants from earlier rounds replayed bit-identically.

What the earlier rounds ruled out:
- `fire_hold` on a disc launcher fires once (it is not automatic, `weapons.hpp`), so the discs fire as taps 700 ms apart;
- disc blasts within the 4.5 m radius scatter heavies by 20 m, so the discs aim 25 m out along their own lane;
- chainguns started together fire in lockstep, so their starts are staggered;
- a strafing skier only skis at 8 m/s or more (`ski_step.cpp:41-43`, `k_ski_min_speed`), so skiers hold ski and alternate short runs with glides that have no walk input.

## Design

Three files change, all under `tools/`. There is no new dependency edge.

### 1. Scene script (`tools/scene_viewer/scene_script.{hpp,cpp}`)

New field after `bench_frames`:

```cpp
    /// `--bench-from <ms>`: from the tick at `<ms>` (tick `<ms>` / k_scene_tick_ms) through the
    ///   run's last tick (`lastSceneTick`), scene_viewer renders each stepped tick once as one
    ///   frame of a "main" thread profile. The frame contains that tick's render_tick only: the
    ///   sim step, the presentation fold, the knowledge tracker and the trace stay outside every
    ///   frame. The GPU frames are synchronous (UNBOUND_GPU_SYNC=1 is set for its own process
    ///   before the renderer boots). The profile is written with profile::writeCapture to
    ///   `<out>/bench/` (summary.json, trace.json; source "scene_viewer"), as for
    ///   `--bench-frames`. The ticks before `<ms>` are rendered untimed and serve as the warm-up.
    ///   `<ms>` is an integer that is a multiple of k_scene_tick_ms and at least
    ///   k_scene_bench_warmup_frames * k_scene_tick_ms, else the parse error
    ///   `"invalid --bench-from '<v>'"`. Repeated: the last one wins. Checked after the whole argv,
    ///   in this order:
    ///   - together with `--bench-frames`: `"--bench-from and --bench-frames both given"`;
    ///   - when any `--at` time is >= `<ms>`: `"--at <m> is inside the --bench-from window"`, with
    ///     `<m>` the smallest such time.
    ///   nullopt (absent): no per-tick bench. scene_trace and bench parse and ignore it.
    ///   scene_viewer exits 2 with `scene_viewer: --bench-from <ms> is past the last tick (<t> ms)`,
    ///   `<t>` = lastSceneTick * k_scene_tick_ms, when `<ms>` / k_scene_tick_ms > lastSceneTick.
    ///   It does so before the renderer boots. A capture that cannot be written exits 5.
    std::optional<std::int64_t> bench_from_ms;
```

- `parseSceneArgs`'s grammar list (`scene_script.hpp` :773) names `--bench-from <ms>` (see `SceneScript::bench_from_ms`) next to `--bench-frames`.
- In `scene_script.cpp`, `--bench-from` parses with `parseI64`, like `--bench-frames`.
- The two cross-flag checks go after the shots are sorted (after :1252), so the smallest offending `--at` is `shots_ms`' first value >= `<ms>`. They run in the documented order: the `--bench-frames` conflict first.

### 2. scene_viewer (`tools/scene_viewer/scene_viewer.cpp`)

- **GPU sync.** `UNBOUND_GPU_SYNC` is set when `bench_frames` or `bench_from_ms` is present.
- **Past the last tick.** Right after `last_tick` is computed (:616), and before `OffscreenRenderer::create`: when `bench_from_ms` is set and `*bench_from_ms / k_scene_tick_ms > last_tick`, print the documented line to stderr and return 2.
- **Timed ticks.** Ticks `tick >= bench_from_tick` (`bench_from_tick = *bench_from_ms / k_scene_tick_ms`) in the tick loop:
  - One `ThreadProfile` named `main` serves the whole run.
  - It is installed with `profile::install` only around the timed tick's `render_tick` call: `install`, `beginFrame(nowNs())`, `render_tick(tick, ego_input, false, tick * k_scene_tick_ms)`, `endFrame(nowNs())`, then restore the previous profile.
  - The parse rule guarantees such a tick has no shots, so the `shots.empty()` branch is the one taken.
- **Capture.** After the loop, write the capture exactly as the `--bench-frames` block does. Print `[bench] wrote <dir> (<n> frames)` with `n = last_tick - bench_from_tick + 1`, and fail with exit 5 on a write failure. The capture write and its two messages are factored into one local helper used by both bench paths; the `--bench-frames` output stays byte-identical.
- **File comment.** The exit-code comment (:101) names exit 2 for a `--bench-from` past the last tick, and exit 5 for the `--bench-from` capture.

### 3. Render gate (`tools/bench/perf_gate.py`)

New constants next to `RENDER_FRAMES`:

```python
MOVING_FROM_MS = 1000   # first timed tick 100; ticks 0..99 are the warm-up
MOVING_UNTIL_MS = 3990  # last tick 399: (MOVING_UNTIL_MS - MOVING_FROM_MS) // 10 + 1 == RENDER_FRAMES
```

New function. Copy it verbatim: it is probe `moving-scene-5` V16, and every number in it is the probe's.

```python
def moving_scene_arguments():
    """The 16 --agent values and the one --do value shared by the moving render scenes.

    Agents 1..8 are team 1 and 9..16 team 2, all heavies, two rows of four per team facing the
    other team across y. Every non-skier strafes in 400 ms segments (200 ms first), the whole block
    moving the same world-x way; agents with (k - 1) % 8 in {0, 1, 5} hold ski throughout and
    alternate 200 ms runs (100 ms first) with 200 ms glides; agents with (k - 1) % 8 in {2, 4} jet
    at each segment start (100 ms first, then 200 ms); the column nearest the far end taps discs
    every 700 ms at ground 25 m out along its own lane; every other agent holds a chaingun from a
    staggered start. Every action time is a multiple of 10 ms and every action ends by
    MOVING_UNTIL_MS (probe moving-scene-5, variant V16)."""
    until = MOVING_UNTIL_MS
    flip = {"l": "r", "r": "l"}
    starts = [0] + list(range(200, until, 400))
    agents, actions = [], []
    for k in range(1, 17):
        i = (k - 1) % 8
        team1 = k <= 8
        back = i < 4
        col = i % 4
        x = 9000 + 1500 * col + (0 if back else 750)
        y = (-1 if team1 else 1) * (3500 if back else 2000)
        agents += ["--agent",
                   f"suit=heavy,team={1 if team1 else 2},x={x},y={y},yaw={90 if team1 else 270}"]
        p = f"{k}:"
        direction = "r" if team1 else "l"
        if i in (0, 1, 5):
            actions.append(f"{p}move:{direction}:100@0")
            direction = flip[direction]
            for at in range(300, until, 400):
                actions.append(f"{p}move:{direction}:{min(200, until - at)}@{at}")
                direction = flip[direction]
            actions.append(f"{p}ski:{until}@0")
        else:
            for s, at in enumerate(starts):
                end = starts[s + 1] if s + 1 < len(starts) else until
                actions.append(f"{p}move:{direction}:{end - at}@{at}")
                direction = flip[direction]
        if i in (2, 4):
            for s, at in enumerate(starts):
                length = 100 if s == 0 else 200
                if at + length <= until:
                    actions.append(f"{p}jet:{length}@{at}")
        if col == 3:
            actions += [f"{p}switch:3@0", f"{p}aim_point:25000,{y},0@0"]
            offset = (0 if team1 else 350) + (0 if back else 175)
            actions += [f"{p}fire@{at}" for at in range(500 + offset, until + 1, 700)]
        else:
            start = 500 + 10 * (k % 7)
            actions += [f"{p}switch:2@0", f"{p}fire_hold:{until - start}@{start}"]
    return agents + ["--do", ",".join(actions)]


def moving_scenarios():
    """Scene name -> scene_viewer arguments (without --out) of the moving render scenes, in run
    order: core16_moving (--suit-model mesh, the high-detail target), core16_moving_body
    (--suit-model body, the medium-detail target). The two lists are equal except for the
    --suit-model value. Each holds exactly one --size 1920x1080, one --until MOVING_UNTIL_MS, one
    --bench-from MOVING_FROM_MS, the flat map with the free camera of the static flat scenes, and
    moving_scene_arguments(); none holds --out, --bench-frames or --at."""
    def moving(model):
        return ["--size", "1920x1080", "--suit-model", model, "--map", "flat", "--suit", "light",
                "--spawn-xy", "-1500,0", "--camera", "free", "--camera-frame", "world",
                "--camera-at", "0,0,1700", "--look-at", "11000,0,1000",
                "--until", str(MOVING_UNTIL_MS), "--bench-from", str(MOVING_FROM_MS)] \
            + moving_scene_arguments()
    return {"core16_moving": moving("mesh"), "core16_moving_body": moving("body")}
```

`render_suite`:
- `scenes = dict(render_scenarios(), **moving_scenarios())`, so the suite's names are the nine static scenes in their order, then `core16_moving` and `core16_moving_body`.
- `run_once` passes `--bench-frames RENDER_FRAMES` only for a scene whose arguments do not contain `--bench-from`. Everything else is unchanged: the device checks, `drew_every_frame`, the log and the summary path.
- The `render_suite` and `render_scenarios` docstrings say so; `render_scenarios()` itself is unchanged.
- `machine_fields` keeps `"frames": RENDER_FRAMES`. That stays true for the moving scenes by the `MOVING_*` relation.

Existing test: in `perf_gate_test.py` `test_render_check_against_other_cpu_exits_3`, write the fake baseline for every name of `perf_gate.render_suite("igpu").names` instead of `perf_gate.render_scenarios()`. Otherwise `command_check` exits 2 on the missing moving scenes before it reaches the CPU check. This is the only existing test whose expectation the change touches.

### Public API sketch

The new public declarations are:
- the `SceneScript::bench_from_ms` field with its Doxygen above;
- the `parseSceneArgs` grammar line;
- scene_viewer's command-line contract (the exit 2 line and the exit 5 case in the file comment);
- `perf_gate.py`'s `MOVING_FROM_MS`, `MOVING_UNTIL_MS`, `moving_scene_arguments()` and `moving_scenarios()` with the docstrings above;
- the `render_suite` docstring additions: the suite's name order, and `--bench-frames` passed only to scenes without `--bench-from`.

### Blast radius

| Changed file | Target | Dependent targets (`rdeps`) |
|---|---|---|
| `tools/scene_viewer/scene_script.hpp` | `//tools/scene_viewer:scene_script` | 54, all under `//tools/scene_viewer`, `//tools/scene_replay`, `//tools/bench`, `//tests/loopback` and `//:` |
| `tools/scene_viewer/scene_viewer.cpp` | `//tools/scene_viewer:scene_viewer` | 2 |
| `tools/bench/perf_gate.py` | src of `//tools/bench:perf_gate_test` | 1 |

No header under `src/` or `unbound/` changes. The expected size is 4 files (3 code, 1 test line), one module subtree (`tools/`), about 40-60 coder turns.

### Derived data

- `tools/bench/baselines/dev-igpu/` and `dev-dgpu/` lack the two new scenes. `check --render` exits 2 against them until they are re-recorded. That is in scope, as Sequencing step 4 (orchestrator).
- `docs/status/maps.md` (the profiling line, :28) gains `--bench-from` and the two moving scenes (orchestrator, with step 4).
- Kernel hash, snapshot version, maps, layouts: none (no sim, wire or asset change).

## Acceptance criteria

- `parseSceneArgs` accepts `--bench-from 1000` (`bench_from_ms == 1000`) and rejects these with the documented errors:
  - `--bench-from 290` (below 30 × 10);
  - `--bench-from 1005` (not a multiple of 10);
  - `--bench-from x`;
  - `--bench-from 1000 --bench-frames 300`;
  - `--bench-from 1000 --at 500,1000`, which names `--at 1000`.
- `bazel-bin/tools/scene_viewer/scene_viewer --out <d> --map flat --until 500 --bench-from 1000` exits 2 with `scene_viewer: --bench-from 1000 is past the last tick (500 ms)`, without a GPU (the sandbox reaches this before the renderer boots).
- `perf_gate.render_suite("igpu").names` is the nine static names in their order followed by `core16_moving`, `core16_moving_body`. `run_once` passes `--bench-frames` to the static scenes only.
- `python3 -m unittest` over `tools/bench/perf_gate_test.py` (via `bazel test //tools/bench:perf_gate_test`) passes, and `tools/run_tests.sh` is green.
- After the merge, run outside the sandbox (Sequencing step 4):
  - `python3 tools/bench/perf_gate.py record dev --render igpu` exits 0 and prints `recorded 11 scenes`; the same holds with `--render dgpu`;
  - `tools/bench/baselines/dev-igpu/core16_moving/summary.json` has a `main` thread with `frames` 300 and a `render.world` scope with `frames_with` 300.

## Test contract

`parseSceneArgs`, `--bench-from` (`scene_script_test.cc`):

| Class | Cases |
|---|---|
| Valid values | the warm-up bound 300 (the smallest valid); a typical 1000; a large multiple of 10 |
| Invalid values | 290 (one tick below the bound); 305 and 1001 (not multiples of 10); negative; non-numeric; empty, each with `"invalid --bench-from '<v>'"` |
| Repetition | the last value wins |
| Absent | `bench_from_ms` is nullopt |
| Cross-flag | with `--bench-frames` in either flag order: the "both given" error. With an `--at` below the value: accepted. With an `--at` equal to the value: the error naming it. With two `--at` values above it: the error names the smaller one. When both conflicts are present: the `--bench-frames` one is reported. |

Name the bound by relation in the tests (`k_scene_bench_warmup_frames * k_scene_tick_ms`), not by literal.

scene_viewer (`scene_viewer_smoke_test.cc`, runs without a GPU):
- `--bench-from` past the last tick exits 2 with the documented stderr line;
- a `--bench-from` equal to the last tick's time is not refused for that reason: without a GPU it exits 3 and the test skips as the others do.

`perf_gate.py` (`perf_gate_test.py`):
- `moving_scenarios()`:
  - names and order;
  - one `--size 1920x1080` each;
  - `--suit-model` mesh, then body;
  - the two lists equal apart from `--suit-model`;
  - 16 `--agent` values, all `suit=heavy`, the first 8 team 1 and the last 8 team 2;
  - exactly one `--until` equal to `MOVING_UNTIL_MS` and one `--bench-from` equal to `MOVING_FROM_MS`;
  - no `--out`, `--bench-frames` or `--at`;
  - every `--do` element's time after `@` is a multiple of 10 and at most `MOVING_UNTIL_MS`, and every held action's `at + duration` is at most `MOVING_UNTIL_MS`;
  - `(MOVING_UNTIL_MS - MOVING_FROM_MS) // 10 + 1 == RENDER_FRAMES`.
- `render_suite`:
  - the name order;
  - with a stub `scene_viewer`, like the existing render tests' stub (`perf_gate_test.py` about :261-271, patched in through `perf_gate.SCENE_VIEWER`) but extended to write its argv to a file, the command of a static scene holds `--bench-frames` with `RENDER_FRAMES` and the command of a moving scene holds no `--bench-frames`.
- `check --render` against a baseline that lacks one moving scene exits 2 and names the missing file.

Smoke scenario: the orchestrator's `record dev --render igpu` run in Sequencing step 4 is the end-to-end run. It drives scene_viewer through the gate on the real iGPU, for both moving scenes.

Do not test:
- agent positions or action timings beyond the relations above;
- frame times;
- the scene's sim outcome (deaths, drift, explosion counts); that is the probe's evidence, not a contract of these functions;
- the warm-up count's value.

## Playtest steps

- P-PERF-16 Moving render scene, what the gate judges (fresh checkout, a machine with a GPU):

  ```
  bazel build //tools/scene_viewer:scene_viewer && python3 -c "import sys,subprocess; sys.path.insert(0,'tools/bench'); import perf_gate as g; a=g.moving_scenarios()['core16_moving']; i=a.index('--bench-from'); del a[i:i+2]; subprocess.run(['bazel-bin/tools/scene_viewer/scene_viewer','--out','generated/moving','--at','1000,1500,2000,2500,3000,3500']+a)"
  ```

  Open `generated/moving/{1000,...,3500}.png`.
  - Correct: every shot shows all 16 heavies in frame, two lines facing each other, in mid-stride or gliding. Chaingun tracers cross between the lines. One or two disc explosions burn beyond the far end. Shield flashes show on hit suits, and ski effects show under the gliding skiers.
  - Wrong: a suit cut off at the frame edge or missing; a shot without any tracer or explosion; suits standing still.
  - Over-corrected: explosions among the suits, or suits thrown into the air.

No existing step is superseded.

## Sequencing

1. `scene_script.{hpp,cpp}`: the field, the flag, the two after-argv checks and the grammar line. Builds alone; scene_viewer ignores the field until step 2.
2. `scene_viewer.cpp`:
   - the GPU sync condition;
   - the past-the-last-tick exit;
   - the timed ticks;
   - the shared capture writer;
   - the file comment.
3. `perf_gate.py`:
   - the constants, `moving_scene_arguments()`, `moving_scenarios()`;
   - the `render_suite` scene dict and `run_once`'s `--bench-frames` rule, with the docstrings;
   - in `perf_gate_test.py`, the one fake-baseline line of `test_render_check_against_other_cpu_exits_3`.

   Steps 1-3 touch files disjoint from every other open plan in `docs/plans/`.
4. Orchestrator, after the merge, outside the sandbox, with nothing else building:
   - `python3 tools/bench/perf_gate.py record dev --render igpu`, then `--render dgpu`;
   - commit `tools/bench/baselines/dev-igpu/` and `dev-dgpu/`;
   - update `docs/status/maps.md`'s profiling line;
   - add P-PERF-16 to `docs/PLAYTEST.md`;
   - mark P2c done in `PLAN-RUNWAY-perf.md` and ping `planner-12-12-perf` with the two moving scenes' iGPU means. These are the numbers the developer's targets are judged on.

## Out of scope / follow-ups

- A test that steps `moving_scenarios()`'s arguments through `stepScene` and asserts the probe's checks (16 alive, in the view box, rounds and explosions present). Without it, a later physics change can silently turn the moving scene into a sparser one. It needs the scene arguments in one place that both Python and C++ read (for example an args file under `tools/bench/`), so it is a plan of its own. The planner raises it as a backlog item for the developer.
- A 720p moving scene, if the developer later sets a 720p target.

## Open questions

None.

## Ready checklist (planner)

- [x] Every changed public declaration has its contract written down (Doxygen field, docstrings, exit codes).
- [x] Every number has a source:
  - 1000 and 3990 come from the `RENDER_FRAMES` relation;
  - the scene numbers come from probe `moving-scene-5` V16;
  - the warm-up bound comes from `k_scene_bench_warmup_frames`.
- [x] "Current state" is cited from the code read for this plan (`scene_viewer.cpp`, `scene_script.{hpp,cpp}`, `scene_runner.cpp`, `perf_gate.py`, `first_start.hpp`, `game_config.hpp`, `renderer_api.hpp`, `weapons.hpp`, `ski_step.cpp`).
- [x] The scene premise carries a probe: `probes/moving-scene-5/`, BASE `1913ceb`, sanity passed, two replays bit-identical.
- [x] The playtest step holds only what a human must see; P-PERF-16 is free (P-PERF-15 is the last); every shot time is a multiple of 10 ms.
- [x] No new dependency edge.
- [x] Blast radius is filled in. No shared header under `src/` or `unbound/` changes; 4 files.
- [x] Simulation invariants are untouched (tools only).
- [x] The acceptance criteria and test contract cover every "In" line.
- [x] Open questions are empty.
