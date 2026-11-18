# PLAN-half-pipe-exit: ramped lane ends for the tutorial tunnel's half pipe

Status: ready
Pair: normal
Backlog source: docs/backlog/finish-tutorial-for-v0.md (part 4 of 4; absorbs issue 26-10-28-00)
Concept sources: none (tutorial tunnel geometry)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Skiing a half-pipe lane into either tunnel end today turns the rider vertical. The light suit loses 98 % of its horizontal speed in one tick and lands back on the end line. That is the high-severity issue 26-10-28-00, on the finale's path to the volcano. Each lane end becomes a straight ramp at 15°, which every suit rides up and over onto the floor beyond with most of its speed.

## Scope

- In:
  - Both lane ends: the groove runs to the tunnel's end line, and a box ramp fills its last 9.38 m.
  - The bowl ends and their floor boxes go.
  - Close issue 26-10-28-00.
- Out:
  - The sim discontinuity at the 60° contour that the issue names as a second cause: `resolve_against_face` splits at `k_structure_wall_max_normal_z` 0.5. That is a physics change (kernel hash, every map). When this lands, the orchestrator files it as its own issue with the code link in `physics_world.cpp`.
  - `bowlEndsFor` and the bake's `bowl_ends` support in `world/map_compile_lib` stay; other maps may use them, and that header has 148 dependents.
  - Any other tunnel or crater change.

## Current state

- `maps/tutorial_source/gen_tutorial.py`:
  - `half_pipe()` (line 1092): the south lane `groove_straight(TUNNEL_X + HALF_PIPE_LANE_DX, TUNNEL_Y0 + R_OUT, Y_MID - BEND_R)`, then two bends, then the north lane `groove_straight(TUNNEL_X - HALF_PIPE_LANE_DX, Y_MID + BEND_R, Y_END - R_OUT)`. The south lane's first arc gets `{"bowl_ends": "start", "sweep_start_deg": -90.0}` and the north lane's last arc `"end"` (lines 1106-1108, with the ISSUE link).
  - `bowl_floor()` (1125) fills the corners around each bowl, called twice from `tunnel_floor()` (1180-1181).
  - Constants: `TUNNEL_X -254`, `TUNNEL_Y0 -18`, `Y_END 208`, `TUNNEL_HALF_W 5`, `HALF_PIPE_R 2`, `HALF_PIPE_T 0.3`, `R_OUT 2.3`, `HALF_PIPE_LANE_DX 3`, `HALF_PIPE_DROP 0.01`, `PIPE_DEPTH 2.5`, `TUNNEL_FLOOR_Z = LOWLAND_Z = 1`.
  - Beyond the end lines: the sill (south, onto the SW building's floor) and the cap (north, onto the crater floor), both at floor height.
- A box's `top_inset_mm` is `[neg_x, pos_x, neg_y, pos_y]` (`src/unbound/world/map_compile_lib.cpp:704`). The pipe's catch ramp already uses it to make a sloped face (`pipe_catch_ramp`, line 1242).
- Tests that pin the bowls (the tester rewrites them):
  - `map_test.cc`:
    - `EachHalfPipeLaneEndsInABowlAtItsTunnelEnd` (2047);
    - `TheFloorIsClosedAroundTheBowlsAndOpenAboveThem` (2063);
    - `EverySuitSkisUpEachLaneEndBowlWithoutLosingItsSpeed` (2125, with the ISSUE link at 2124).
  - `gen_tutorial_test.py`:
    - `test_half_pipe_is_two_lanes_joined_by_two_quarter_bends` (478);
    - `test_tunnel_floor_boxes_span_pipe_depth_up_to_the_floor` (521).
- Probe `generated/probe/half-pipe-exit-1/` (BASE 6fe1f83263b864a07322d52417778c86cb33c838). The rider is placed on the lane's centre line 20 m before the end line, feet 5 cm over the groove floor, at 15 m/s toward the end, holding forward + ski for 3 s. Both ends, every suit:
  - Today (sanity): the worst one-tick horizontal-speed ratio before the feet rise above the floor is 0.016-0.021, at y 206.99-207.39 (north). No run crosses the end line. The issue measured 7.2 -> 1.7 m/s at y ~207.2.
  - Ramps at α, worst over ends and suits:

| α | worst per-tick h ratio | worst h at end line / h 8 m before | crosses and lands beyond, moving forward |
|---|---|---|---|
| 15° | 0.929 | 0.827 | all |
| 20° | 0.876 | 0.775 | all |
| 25° | 0.811 | 0.713 | all |
| 30° | 0.735 | 0.643 | all |

  - The decision rule, fixed before the run, took the largest α with ratio >= 0.90 and h at the end line >= 0.5 of h 8 m before: 15°.
  - At 15° the light lands right at the end line (tick 142, y 208.01). The medium and heavy land about 7 m beyond (y 214.9-215.0). The north and south ends match to rounding.
  - The probe's generator patch is the design below.

## Design

Files:
- `maps/tutorial_source/gen_tutorial.py`, plus the regenerated `tutorial.json` (the PNGs do not change);
- `src/unbound/tutorial/map_test.cc` (only the ISSUE comment line at 2124; the tests are the tester's).

No C++ API change.

- Constants after `HALF_PIPE_DROP`: `HALF_PIPE_RAMP_DEG = 15.0` (probe half-pipe-exit-1) and `HALF_PIPE_RAMP_TOP = 0.05` (engineering choice, the catch ramp's top length).
- `half_pipe()`: the south lane from `TUNNEL_Y0` (not `+ R_OUT`), the north lane to `Y_END` (not `- R_OUT`). No `bowl_ends` and no sweep rewrite. Docstring: replace the bowl sentences with "Each lane runs to its tunnel end (TUNNEL_Y0, Y_END), where lane_end_ramps() fills its last metres."
- New, after `half_pipe()` (verbatim from the probe):
  ```python
  def lane_end_ramps():
      """Per lane end a box ramp filling the groove: x the lane's centre line +- R_OUT clipped to
      the tunnel's inner faces, PIPE_DEPTH / tan(HALF_PIPE_RAMP_DEG) + HALF_PIPE_RAMP_TOP long and
      ending at the tunnel's end (TUNNEL_Y0 for the south lane, Y_END for the north lane), z
      TUNNEL_FLOOR_Z - PIPE_DEPTH to TUNNEL_FLOOR_Z, its top inset from the side away from the end
      so its face rises at HALF_PIPE_RAMP_DEG toward the end and meets the floor there."""
      run = PIPE_DEPTH / math.tan(math.radians(HALF_PIPE_RAMP_DEG))
      length = run + HALF_PIPE_RAMP_TOP
      lo, hi = TUNNEL_FLOOR_Z - PIPE_DEPTH, TUNNEL_FLOOR_Z
      x_min, x_max = TUNNEL_X - TUNNEL_HALF_W, TUNNEL_X + TUNNEL_HALF_W
      out = []
      for lane_x, end_y, toward in ((TUNNEL_X + HALF_PIPE_LANE_DX, TUNNEL_Y0, -1.0),
                                    (TUNNEL_X - HALF_PIPE_LANE_DX, Y_END, 1.0)):
          x0, x1 = max(lane_x - R_OUT, x_min), min(lane_x + R_OUT, x_max)
          y0, y1 = (end_y - length, end_y) if toward > 0 else (end_y, end_y + length)
          record = box(x0, x1, y0, y1, lo, hi)
          record["top_inset_mm"] = [0, 0, mm(run), 0] if toward > 0 else [0, 0, 0, mm(run)]
          out.append(record)
      return tunnel_styled(out)
  ```
  The run is 2.5 / tan 15° = 9.33 m, so a ramp is 9.38 m long. Its face starts below the groove floor (z -1.01) and meets the floor (z 1) at the end line, flush with the sill's and cap's tops.
- `tunnel_floor()`: delete the two `bowl_floor` calls and remove the `bowl_floor` sentence from its docstring. Delete `bowl_floor()` (no other caller).
- `structures()`: `... + half_pipe() + lane_end_ramps() + tunnel_floor())`. Its docstring names "the half pipe, its lane-end ramps and its walkways".
- Remove the ISSUE links at `gen_tutorial.py:1106` and `map_test.cc:2124`. Delete `docs/issues/high-26-10-28-00-half-pipe-bowl-exit.md`.

### Public API sketch

No C++ declarations change. The contract the tester pins is on the baked map and the generator:

```text
lane_end_ramps(): two box records, styled TUNNEL_STYLE; each ends at its tunnel end line, spans
  the lane +- R_OUT clipped to |x - TUNNEL_X| <= TUNNEL_HALF_W, z TUNNEL_FLOOR_Z - PIPE_DEPTH ..
  TUNNEL_FLOOR_Z, top inset by PIPE_DEPTH / tan(HALF_PIPE_RAMP_DEG) on the side away from the end
half_pipe(): no record carries "bowl_ends"; the lanes' outer ends lie on TUNNEL_Y0 and Y_END
baked map: no bowl primitive in the tunnel; on each lane's centre line the top surface rises
  monotonically from the groove floor to TUNNEL_FLOOR_Z over the ramp and equals TUNNEL_FLOOR_Z
  at the end line
ride (every suit, each end; 20 m before the end line on the lane centre, 15 m/s toward it,
  forward + ski, 3 s): until the feet first rise above TUNNEL_FLOOR_Z no tick keeps less than
  0.8 of the previous tick's horizontal speed (measured worst 0.929); the feet cross the end line
  with horizontal speed >= 0.5 of the speed 8 m before it (measured worst 0.827); the rider is
  grounded beyond the end line at some tick with forward velocity > 0
```

### Blast radius

| Changed file | Target | rdeps |
|---|---|---|
| `maps/tutorial_source/*` | `//maps:tutorial_fpsmap` | consumers of the baked map (tutorial map, director and course tests, smoke) |
| `map_test.cc` (comment) | `//src/unbound/tutorial:tutorial_map_test` | 0 |

Size: 3 files and 1 issue file. 1 module (maps) plus a test comment. About 30 coder turns.

### Derived data

- `maps/tutorial_source/tutorial.json` is regenerated (`--check` passes). `tutorial.fpsmap` is rebaked by `bazel build //maps:all`.
- Relations touched: the tunnel's floor closure around the lane ends. The ramps fill the groove from the ramp foot to the end line; `bowl_floor`'s corner boxes are replaced by ramp width clipped to the tunnel faces. The walkways are unchanged.
- No wire, snapshot or kernel change.

## Acceptance criteria

1. `gen_tutorial.py` defines `HALF_PIPE_RAMP_DEG = 15.0`, `HALF_PIPE_RAMP_TOP = 0.05` and `lane_end_ramps()` as above. `half_pipe()` emits no `bowl_ends`. `bowl_floor` is gone. `structures()` includes the ramps.
2. `python3 maps/tutorial_source/gen_tutorial.py --check` exits 0.
3. The issue file is deleted, and `grep -rn 'ISSUE 26-10-28-00' src maps tools` is empty.
4. `tools/run_tests.sh` and the merge-gate scripts pass.

## Test contract

- Generator (`gen_tutorial_test.py`):
  - `half_pipe()`: two lanes joined by two quarter bends, outer ends on TUNNEL_Y0 and Y_END, no `bowl_ends`.
  - `lane_end_ramps()`: two boxes as in the sketch, the inset on the side away from the end.
  - `tunnel_floor()`: every box spans PIPE_DEPTH up to the floor (existing relation) and holds no bowl-floor boxes.
- Map (`map_test.cc`); replace the three bowl tests:
  - Each lane ends in a ramp at its tunnel end: the sampled surface on the lane's centre line rises monotonically to TUNNEL_FLOOR_Z, reaching it within 0.05 m of the end line.
  - The floor is closed at the lane ends: no hole below the groove floor across the tunnel's width from 3 m before the ramp's foot to the end line.
  - The ride relation of the sketch, for each suit and each end, with the bounds named there.
- Do not test: the literal 15°, the ramp length, landing positions or exact speeds.

## Playtest steps

- P-MAP-61 Half-pipe exit (`cp -f bazel-bin/maps/tutorial.fpsmap maps/`, `/dev_test_map tutorial`, roam, 3D; light, then heavy):
  - Ski north along the half pipe into its north end: the groove rises into a straight ramp, and you ride up and out over the end onto the floor toward the crater with most of your speed. Then south into the south end, out onto the armory floor.
  - Wrong: a near-vertical turn, a stop at the ramp's foot, a bump at the ramp's top edge or where the groove meets the ramp. Over-corrected: a launch that hits the tunnel ceiling.
  - Walk into the tunnel from the armory: the south ramp leads down into the groove without a step.
  - Replaces P-MAP-30's tunnel bullet ("Known: the bowl turns you vertical").

## Sequencing

1. `gen_tutorial.py` (constants, `half_pipe`, `lane_end_ramps`, `tunnel_floor`, `structures`, docstrings, link removal). Regenerate `tutorial.json` and check. Builds alone; the three bowl tests fail until the tester replaces them in this branch.
2. Remove the `map_test.cc:2124` comment; delete the issue file.

Do not run in parallel with PLAN-tutorial-map-v0 (both regenerate `tutorial.json`). It can run in parallel with PLAN-tutorial-session-gates and PLAN-tutorial-course-v0.

## Out of scope / follow-ups

- The 60° contour discontinuity in `resolve_against_face` (the pop on re-lock and on leaving a lock downward): a physics plan of its own. The orchestrator files the issue when this lands.
- Other parts of the backlog: PLAN-tutorial-session-gates, PLAN-tutorial-course-v0, PLAN-tutorial-map-v0.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (no C++ API change).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (half-pipe-exit-1, BASE 6fe1f83, sanity passed); derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
