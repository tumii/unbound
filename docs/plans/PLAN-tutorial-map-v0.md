# PLAN-tutorial-map-v0: leg A wall on the east, closed pipe floor before the hole, generator docs

Status: ready
Pair: normal
Backlog source: docs/backlog/finish-tutorial-for-v0.md (part 3 of 4)
Concept sources: none (tutorial course geometry; no guidance row covers it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

This plan changes the tutorial map for v0:
- **Leg A wall:** the developer asked for it on the east side of the roof -> pillar A route instead of the west.
- **Leaky pipe:** a light rider skiing straight from the pipe's mouth falls out at segment 4, before the dash lesson's hole (issue 26-10-27-12 (b)). The early segments' gaps must keep the floor closed, so the hole is the first floor opening and reads as its own thing.
- **Closures:** the generator-side issues are closed as the developer triaged them: docstring fixes done, the rest accepted for v0.

## Scope

- In:
  1. The leg A wall moves to x 168.0..168.5 (same y 36.5..68 and z). It is ridden on its west face.
  2. Pipe segments 1-5 draw their gap hour from {9, 10, 11, 12, 1, 2, 3} (floor closed). Segment 6 and segments 9-14 keep today's hours; the hole segments 7, 8 stay at 6.
  3. Generator docs:
     - docstrings for `clock_deg`, `pillars` and `top_radius`;
     - no line of `gen_tutorial.py` over 100 characters;
     - `pipe_gap_clocks`' docstring states the new rule.
  4. Tutorial docs:
     - `techniqueUsed`'s k_in_zone_after_dash sentence (`course.hpp`) states the fringe-shock case;
     - `CompletionRule::k_in_zone_after_dash`'s doc (`steps.hpp`) names the K respawn as a director respawn.
  5. Close issues 26-10-29-05, 26-10-28-01, 26-10-26-17, 26-10-26-22, 26-10-27-01, 26-10-27-11 and 26-10-27-12: delete their files and links, per the table in Current state.
- Out:
  - Pillar A's stopper clocks (kept at 10 -> 4; see Design).
  - Lowering letter A (it was raised to clear the old wall's sight line; it still clears).
  - The terrain steps, rim, stoppers, pipe-opening sky gaps, moire and other visual items (accepted for v0).
  - The half pipe (PLAN-half-pipe-exit).
  - Booth tag legibility (visual follow-up; see PLAN-tutorial-course-v0).

## Current state

- `maps/tutorial_source/gen_tutorial.py`:
  - Leg A: `WALLS = [{"x": (147.5, 148.0), "y": (36.5, 68.0)}]` (line 301) and `WALL_Z = (TOP_Z + 3.0, TOP_Z + 13.0)` (z 39..49). `leg_a_walls()` (line 902) emits one box per entry.
  - Pillar A: centre (158, 70) (`X_A = X_B + R_CAP + LEG_B_GAP + R_A` = 40 + 10 + 103 + 5), top radius `R_A` 5, stopper `from_clock 10, to_clock 4`, 5 m tall (line 261).
  - The roof spans x 70..156.5, |y| <= 15 at TOP_Z 36.
  - So today's wall is 5 m west of pillar A's footprint (x 153), left of the roof -> A line, and ridden on its east face.
- Pipe: `pipe_gap_clocks()` (line 1185). Hours are 12 for segment 0, then `1 + ((s >> 16) % 12)` from the LCG seeded `PIPE_GAP_SEED`. `PIPE_HOLE_SEGMENTS` (7, 8) are 6, and the sequence advances for them too.
  - Today's clocks: [12, 1, 8, 3, 7, 1, 10, 6, 6, 3, 9, 3, 9, 11, 11].
  - Segment 4's quarter centred at 7 o'clock spans 5:30-8:30, so the floor is open.
  - `leaky_pipe()` turns each hour into the arc's open quarter.
- Lines over 100 characters in `gen_tutorial.py` today: 603, 1361, 1435, 1439, 1486, 1492, 1557. `clock_deg` (line 1395), `top_radius` (1399) and `pillars` (1409) have no docstring.
- `src/unbound/tutorial/course.hpp:153` `techniqueUsed` doc says "and `damage` holds no event with target_agent == ego.spawn.agent_id (a shock hit raises it too)". A shock blast that removes 0 hitpoints raises overcharge without a DamageEvent, so it counts as a dash (issue 26-10-27-12 (c)). `client/game_client.cpp` uses the same heuristic.
- `src/unbound/tutorial/steps.hpp:138` (k_in_zone_after_dash) says "since the step's entry or the last director (re)spawn" without saying that K and death respawns are director respawns.
- Tests that pin today's placement (the tester rewrites them as relations):
  - in `src/unbound/tutorial/map_test.cc`:
    - `OneFlyingWallWestOfPillarAReachingAlongsideIt` (line 769: east face west of pillar A);
    - `TheLegAWallLocksARiderOfEverySuitDriftingAlongAndTowardItsEastFace` (938);
    - `restingRiderLocks` with the two lock tests (996, 1006), which use the east face;
  - `maps/tutorial_source/gen_tutorial_test.py` `test_pipe_gap_clocks_open_the_hole_segments_at_six_and_keep_the_lcg_for_the_rest` (line 293).
  - `legAWalls()` (map_test.cc:751) finds the wall by height and y only, so it still finds the moved wall.
- Probe results (BASE 6fe1f83263b864a07322d52417778c86cb33c838):
  - `generated/probe/tutorial-v0-map-2/` (cumulative over `tutorial-v0-map-1`), wall at x 168..168.5 and the segments 1-5 rule:
    - Every suit locks at rest beside the west face, feet at the lower edge and 0.2 m below the top. The same holds today on the east face of the old wall (sanity).
    - Gap from the wall to pillar A's footprint: 5.00 m, the same as today. The highest other solid within 6 m of the wall is pillar A's own stopper top, 41.0 m at (162.5, 68).
    - A scripted jet from the roof's north-east corner reaches the face's lock range for every suit, 19, 18 and 17 ticks later than today's route to the old face (light, medium, heavy).
    - The scripted end-to-end route (roof -> lock -> pillar A) never locked on the old wall either, so it measures the controller, not the map. That premise stays the P-MAP-59 playtest, as it is today (P-MAP-33).
    - Pipe, from the mouth at 3 m/s holding forward + ski, no dash: today the light rider falls out at segment 4.90 and the medium and heavy at 8.00 and 8.01 (the hole). With the rule all three fall at 8.21-8.22, i.e. into the hole.
    - Left-wall route around the hole: unchanged by the rule. Without steering back the light and medium reach the top floor and the heavy does not; steering back, every suit does.
    - The five committed pipe tests pass on both trees.
    - Generated clocks: [12, 9, 10, 2, 12, 11, 10, 6, 6, 3, 9, 3, 9, 11, 11].
  - `generated/probe/tutorial-v0-map-1/`: changing segment 6 and segments 9-14 too (to {11, 12, 1}) stops every suit's unsteered left-wall ride short of the top floor. Hence the rule leaves them alone.
- Issues closed by this plan:

| Issue | Fixed here | Accepted (reason) |
|---|---|---|
| 26-10-29-05 crater flicker on NVIDIA (link `gen_tutorial.py:37`) | none | not reproduced; no coplanar pair identified |
| 26-10-28-01 river, canyon (link `:599`) | none | (a) the river head reads as a 6 m fall; (b) a 3-60 mm bilinear miss; (c), (d) test gaps |
| 26-10-26-17 map (links `:259`, `:482`) | none | (a) terrain steps off the ski line; (c) stopper seams; (g) taste |
| 26-10-26-22 SW building, pipe (link `:1199`) | (g) the `zones()` docstring line | (a), (d), (f) legibility and taste; (b) 0.667 mm joint ledge; (c) test gap; (e) sky gap at the opening; (g) test restatements |
| 26-10-27-01 tunnel, crater (link `:812`) | none | (a), (b), (d) look; (e) test sampling |
| 26-10-27-11 course geometry (link `:1394`) | (a) docstrings; (d) long lines | (b), (c) test gaps; (e) taste |
| 26-10-27-12 pipe dash (links `gen_tutorial.py:1241`, `course.cpp:326`) | (a) the hole is the first floor opening; (b) early gaps; (c) doc; (e) doc and long line | (d) a dash just after the hole counts; (e) the ramp's look |

## Design

Files:
- `maps/tutorial_source/gen_tutorial.py`, plus the regenerated `maps/tutorial_source/tutorial.json` (the PNGs do not change: probe 2's `git status`);
- `src/unbound/tutorial/course.hpp` and `steps.hpp` (doc sentences only);
- `src/unbound/tutorial/course.cpp` (link removal).

No new dependency edge.

- `WALLS = [{"x": (168.0, 168.5), "y": (36.5, 68.0)}]`. This mirrors today's wall about pillar A's x 158 (west face 168 = 158 + 10; today's east face 148 = 158 - 10), so the gap to A's footprint stays 5 m. `leg_a_walls()`' docstring gains: "east of pillar A, ridden on its west face".
- Pillar A's stopper stays 10 -> 4 (NW over N to SE). Its west side faces leg B's departure (9 o'clock); a ring there could stop the disc jump to B, and no probe measured that. The ring's top (41 m) lies 2 m above the wall's lower edge, so a rider leaving the wall low jets over it. P-MAP-59 asks whether it is in the way. If it is, re-clocking it is a follow-up.
- `PIPE_GAP_HOURS_EARLY = (9, 10, 11, 12, 1, 2, 3)` after `PIPE_HOLE_SEGMENTS`. In `pipe_gap_clocks()`:
  ```python
          if i in PIPE_HOLE_SEGMENTS:
              out.append(6)
          elif i < PIPE_HOLE_SEGMENTS[0] - 1:
              out.append(PIPE_GAP_HOURS_EARLY[(seed >> 16) % len(PIPE_GAP_HOURS_EARLY)])
          else:
              out.append(1 + ((seed >> 16) % 12))
  ```
  (the LCG still advances once per segment). New docstring: "The clock hour of each pipe segment's open quarter: 12 for segment 0; for segment i >= 1 with s_1 = PIPE_GAP_SEED and s_{i+1} = (LCG_MUL * s_i + LCG_ADD) mod LCG_MOD: 6 for the segments in PIPE_HOLE_SEGMENTS (open at the bottom), PIPE_GAP_HOURS_EARLY[(s_i >> 16) % 7] for the segments before the one ahead of the hole (their open quarter never reaches the floor, so the hole is the first floor opening), 1 + ((s_i >> 16) % 12) for the rest." Expected result: [12, 9, 10, 2, 12, 11, 10, 6, 6, 3, 9, 3, 9, 11, 11].
- Docstrings:
  - `clock_deg(hour)`: "The direction of clock hour `hour` in plan, degrees counter-clockwise from +x: 12 is north (90), 3 east (0), 6 south, 9 west."
  - `top_radius(pillar)`: "The pillar's top radius: R_CAP for a capped pillar, else R_A."
  - `pillars()`: one line naming its records and the stopper rule: "the column, then the stopper: STOPPER_SEGMENTS boxes sweeping STOPPER_SWEEP_DEG clockwise from `from_clock` on the top's rim, stopper_h tall".
  - Wrap every line over 100 characters (the seven listed).
- `course.hpp` techniqueUsed, replace "(a shock hit raises it too)" with "(a shock hit raises it too and comes with a DamageEvent on the ego, unless it removes no hitpoints: such a fringe shock counts as a dash)".
- `steps.hpp` k_in_zone_after_dash: replace "since the step's entry or the last director (re)spawn" with "since the step's entry or the last director (re)spawn (every K respawn and death respawn is one)".

### Public API sketch

No C++ API changes. The changed doc sentences are quoted in Design. The generator's contract is the baked map. These relations hold on it (the tester pins them):

```text
leg A wall (legAWalls() == 1 box):
  min_x > pillar_a footprint max_x                       (east of A; gap 5 m today)
  max_y > pillar_a footprint min_y - 5 m                 (reaches alongside A)
  lower edge - TOP_Z > tallest suit height; height > lower edge - TOP_Z
  a resting rider of every suit beside the west face (radius + 150 mm off, looking north,
    forward + ski + attach) locks within 60 ticks with feet at the lower edge and 0.2 m below
    the top
pipe_gap_clocks():
  [0] == 12; hole segments == 6; segments 1..PIPE_HOLE_SEGMENTS[0]-2 in PIPE_GAP_HOURS_EARLY;
  the others == 1 + ((s_i >> 16) % 12) of the LCG
```

### Blast radius

| Changed file | Target | rdeps |
|---|---|---|
| `maps/tutorial_source/*` | `//maps:tutorial_fpsmap` | consumers of the baked map (map, director and course tests, smoke) |
| `tutorial/course.hpp` (doc) | `//src/unbound/tutorial:course` | 20 |
| `tutorial/steps.hpp` (doc) | `//src/unbound/tutorial:steps` | 21 |

Size: 5 files (generator, json, two headers' docs, one link removal) and 7 issue files deleted. 2 modules. About 40 coder turns.

### Derived data

- `maps/tutorial_source/tutorial.json` is regenerated (`python3 maps/tutorial_source/gen_tutorial.py`); `--check` must pass. `bazel build //maps:all` rebakes `tutorial.fpsmap`. Players copy it with `cp -f bazel-bin/maps/tutorial.fpsmap maps/` (as P-MOD-70 says).
- Relation tests the move touches, with today's margins:
  - gap wall -> A footprint 5.00 m (unchanged);
  - lower edge 3 m over TOP_Z against the tallest suit (unchanged);
  - reach alongside A, wall max_y 68 against A min_y 65 (unchanged).
- Letter A sight line: the wall leaves the line, so it can only gain clearance. No snapshot, wire or kernel change.

## Acceptance criteria

1. `gen_tutorial.py` has `WALLS = [{"x": (168.0, 168.5), "y": (36.5, 68.0)}]` and `PIPE_GAP_HOURS_EARLY = (9, 10, 11, 12, 1, 2, 3)`. `pipe_gap_clocks()` returns [12, 9, 10, 2, 12, 11, 10, 6, 6, 3, 9, 3, 9, 11, 11].
2. `python3 maps/tutorial_source/gen_tutorial.py --check` exits 0 on the committed outputs.
3. `grep -c '.\{101,\}' maps/tutorial_source/gen_tutorial.py` prints 0. `clock_deg`, `top_radius` and `pillars` have docstrings.
4. The two doc sentences in `course.hpp` and `steps.hpp` read as in Design.
5. The seven issue files in Current state are deleted, and `grep -rn` for their ids in `src maps tools` is empty.
6. Merge gate scripts and `tools/run_tests.sh` pass.

## Test contract

- Generator (`maps/tutorial_source/gen_tutorial_test.py`), `pipe_gap_clocks()`:
  - segment 0 is 12;
  - every hole segment is 6;
  - every segment before `PIPE_HOLE_SEGMENTS[0] - 1` is in `PIPE_GAP_HOURS_EARLY`, and its open quarter (hour ± 1.5 h) excludes 6 o'clock;
  - every other segment equals the LCG hour;
  - deterministic.
  - Do not pin the literal list.
- Map (`src/unbound/tutorial/map_test.cc`):
  - Rewrite the leg A placement test as "one flying wall east of pillar A reaching alongside it" (the relations in the API sketch).
  - Rewrite the drifting-lock and resting-lock tests against the ride face, the face toward pillar A (the west face for a wall east of A). Derive the face from the wall's side of A, not from a literal.
  - Add: no solid other than pillar A within 1.5 m of the ride face over the wall's y and z span.
  - Pipe: "a rider of every suit holding forward + ski from the mouth (ridePipe from 0.5 segment at 3 m/s, no dash) first leaves the pipe at or past the hole's first segment" (today's light rider fails it at segment 4.90).
  - The existing pipe tests stay green.
- Smoke: `tools/run_tests.sh` (`//:smoke`) unchanged.
- Do not test: the literal wall x, the clock list, exact fall positions, or entry speeds.

## Playtest steps

- P-MAP-59 Leg A wall east (`cp -f bazel-bin/maps/tutorial.fpsmap maps/`, `./play --tutorial` to leg A, 3D; light, then medium and heavy via M on the roof spot):
  - From the roof's north-east corner, one wall floats north-east, right of the direct line to pillar A. Jump, jet to it, hold ski + forward and the side key toward it (right): the lock holds along the wall. Near its north end, turn left and jet onto A: the step completes.
  - Correct: every suit with full energy reaches the wall and A. Wrong: a suit cannot reach the wall from the roof, or cannot clear A's stopper ring from the wall. Over-corrected: the wall touches A or blocks the view of A from the roof.
  - Judge: does A's stopper ring on its east rim get in the way of the arrival from the wall (if so, re-clock it in a follow-up)?
- P-MAP-60 Pipe floor before the hole (tutorial from k_pipe, 3D; light, medium, heavy): ride from the mouth holding W + ski, no dash. Correct: no fall-out before the hole; the hole is the first opening in the floor and can be seen coming; you drop into it. Wrong: a fall through a gap before the hole. The ski-around and the dash routes work as in P-MOD-25.
- Superseded: the orchestrator rewrites P-MOD-15's, P-MOD-23's and P-MAP-33's leg A bullets and P-MOD-70 for the east wall.

## Sequencing

1. `gen_tutorial.py`: the wall, the pipe rule and its docstring, the other docstrings and line wraps, the issue-link comment removals (`:37`, `:259`, `:482`, `:599`, `:812`, `:1199`, `:1241`, `:1394`). Regenerate `tutorial.json` and check. Builds alone; the map-test cases that pin the old face fail until the tester rewrites them in this branch.
2. `tutorial/course.hpp`, `steps.hpp` doc sentences; remove the `course.cpp:326` link.
3. Delete the seven issue files.

Do not run in parallel with PLAN-half-pipe-exit: both edit `gen_tutorial.py` and regenerate `tutorial.json`. It can run in parallel with PLAN-tutorial-session-gates and PLAN-tutorial-course-v0 (that one edits `course.hpp` elsewhere).

## Out of scope / follow-ups

- Pillar A's stopper side, if P-MAP-59 finds the ring in the way.
- Letter A could come down now that the wall left its sight line.
- Visual items accepted for v0: terrain steps, rim sawtooth, stopper seams, pipe-opening sky gaps, moire, the pad colour.
- Remaining parts of the backlog: PLAN-tutorial-session-gates, PLAN-tutorial-course-v0, PLAN-half-pipe-exit.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (no new C++ functions).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (tutorial-v0-map-1/-2, BASE 6fe1f83); the unmeasured end-to-end route is named and left to P-MAP-59; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
