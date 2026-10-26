# PLAN-tutorial-terrain: the valley as the bowl, a natural volcano, an embedded pillar B

Status: ready (runs after PLAN-tutorial-legs, which has landed; in parallel with PLAN-tutorial-redo)
Pair: normal
Backlog source: docs/backlog/PRIO1-tutorial-major-overhaul.md:
- Leg C: "the terrain between MUST form a bowl in N-S direction that can be used to ski down and jet up. It should be the same valley that the 2d trial is using (where we learn to fly over)";
- "NW corner holds the largest mountain/volcano ... The steep slope gradually becomes less steep ...".

The developer's review of the map-east screenshots:
- "the volcano ridge is not connected to the hill: there should be a smooth but very steep transition from the top to the outer slope";
- "the B column base should be naturally embedded into the terrain (initial slope does not need to perfectly mirror the C side)";
- "Rest of the eastwards slope of the volcano can run out gently ... the typical lazy sloping hills".

The developer's decision on issue 26-10-26-19: "use the valley as bowl floor (that was the initial idea)"; only if that proves implausible, "do the kicker".

Concept sources: guidance/unbound - movement.csv row `remark,"jets are powerful but not overly economic, meaning you have to use terrain for good speeds/heights"` (leg C's lesson). Series: plan 6b of 9, a map-only side plan.
Owner of the plan: planner + developer.

## Goal

Leg C becomes the lesson the draft asked for: the bowl between B and C is the 2D course's valley itself, about 75 m deep. A skier drops off B's hill, carries the speed up the far side and keeps the jet for the last climb to C. The 6 m trench slot that swallowed every ski run (issue 26-10-26-19) is gone; the 2D lesson at y = 0 keeps its cliffs and floor.

In the same pass the volcano becomes one mountain whose very steep top eases into the belt and, to the east, into the lowland. Pillar B stands on a natural knoll.

## Scope

- In:
  - the heightmap's z step;
  - the valley bowl replacing the trench void and the old bowl; leg C's message and hint; the "bowl" zone's span;
  - a committed leg C ski test;
  - the volcano profile and its east runout; the summit sectors removed; the crater as a round pit;
  - the knoll under B;
  - map tests;
  - issue 26-10-26-19 closed; issue 26-10-26-17 items (b), (d), (e), (f) and part of (g) resolved.
- Out (follow-ups, do not add):
  - the start belt's south bank and C's flanks (issue 26-10-26-17 (a) keeps those);
  - pillar C's mesa;
  - stopper seams;
  - the room and roof taste items;
  - the region render bug itself (issue 26-10-26-16);
  - the crater's depth and the tunnel (finale);
  - any structure, other zone or spawn change;
  - the 2D strip's profile up to the kicker;
  - per-suit leg C tests (redo plan).

## Current state

`maps/tutorial_source/gen_tutorial.py` bakes `maps/tutorial` (`--check` py_test; pinned by `src/unbound/tutorial/map_test.cc`). As of the legs merge 5f108fe:
- Heightmap: `Z_ZERO_MM -60000`, `Z_STEP_MM 2`. The top is about 71 m, which is why the summit (to `RIM_Z` 130) is a solid region (`summit_sectors()`, an annulus of 10-degree polygons, 15..40 m) over a terrace at `TERRACE_Z` 50.
- The crater is a void circle of radius 15, z 48..50.5 (using `TRENCH_CUT_CLEARANCE`).
- `volcano_z`: the terrace inside `TERRACE_R` 50, a smoothstep down to `BELT_Z` 20 at `foot_distance` (`VOLCANO_FOOT` polygon), then a fall to `LOWLAND_Z` over `VOLCANO_FOOT_FALL` 25 m. East of the foot line x = 12 this fall meets the bowl blend at x 20..28 and leaves a V-groove.
- The trench:
  - a void region x `TRENCH_X` 24..58, |y| <= `TRENCH_HALF_Y` 3, z `TRENCH_FLOOR_Z` -49 up to `trench_cut_top()`;
  - the strip (`STRIP_PROFILE_M`, x -270..24) carries the 2D profile, ending in the old cliff knots x 18..24 down to -49, extruded |y| <= 6 and blended out to 14 (the funnel, issue 26-10-26-17 (b));
  - the void's walls push a body at the edge in (17 (d));
  - the trench draws covered in 3D (issue 26-10-26-16).
- The bowl: `bowl_z` = `HILL_Z * smoothstep((|y| - 6) / 54)` + ripple, lerped in for |x - 40| <= 20. Its floor is at about 0 m, so a skier crosses the 6 m slot level and hits the far wall (issue 26-10-26-19: every run of the legs search ended on the trench floor).
- `hill_z` builds identical mesas under B and C.
- Zones:
  - "valley": the trench footprint, z -50..-40, used for k_gap's stuck hint;
  - "bowl": `BOWL_ZONE` x 24..56, |y| <= 56, z -40..30, used for k_leg_c's energy hint.
- Tutorial texts: `k_leg_c` says "... jump the trench at the bottom ..." (steps.hpp).
- map_test:
  - `k_quantum = 0.002`;
  - `VolcanoTerraceCliffAndCrater`, `NoSuitClimbsTheVolcanoFromTheTerrace`, `TrenchFloorSitsFiftyMetresDownWithTheStripShouldersBesideIt`, `BowlRisesFromTheValleyToTheHills`, `NoSuitClimbsOutOfTheTrench`;
  - the legs tests, all green: the walls, the orbs, the bowl zone, the roof-edge spawn, the wall lock, light and medium disc jumps to B, the grapple from D.

## Design

All changes are in `gen_tutorial.py` and its regenerated outputs, `map_test.cc`, two strings in `src/unbound/tutorial/steps.hpp`, and the issue files. No other C++, and no format change (the step is a layer field).

1. Heightmap step:
   - `Z_STEP_MM = 3`: -60 m to 136.6 m, which holds the 130 m rim.
   - map_test's `k_quantum` becomes 0.003, with the tolerances that derive from it.
   - Strip knots move by at most 1.5 mm.
2. The valley is the bowl (the primary design):
   - Delete the trench void region, `trench_cut_top` and `TRENCH_CUT_CLEARANCE`. Rename `TRENCH_*` to `VALLEY_*`:
     - `VALLEY_X = (18.0, 56.0)`: the full-depth sample columns;
     - `VALLEY_FLOOR_Z = -49.0`;
     - `VALLEY_FLAT_Y = 3.0`: the flat floor's half-width, the old slot.
   - `STRIP_X_MAX = 16.0`; drop the four cliff knots for x 18..24 (the profile ends at the kicker lip, i 0..143; fix its comment).
   - `valley_z(x, y)` for |y| <= `HILL_Y[0]`: `VALLEY_FLOOR_Z + (HILL_Z - VALLEY_FLOOR_Z) * smoothstep((|y| - VALLEY_FLAT_Y) / (HILL_Y[0] - VALLEY_FLAT_Y))`, plus `BOWL_RIPPLE` × the old ripple × `smoothstep((|y| - VALLEY_FLAT_Y) / 10)`, so the floor at y = 0 stays flat for the 2D slice.
   - In `terrain_m`:
     - for x in `VALLEY_X`, |y| <= `HILL_Y[0]`, the terrain is `valley_z`;
     - outside x, it blends into the surroundings over `w(y) = 12 * smoothstep((|y| - 4) / 8)` metres;
     - w = 0 for |y| <= 4: the 2D cliffs at the valley's x ends stay sheer, one 2 m cell, like the old cliff knots;
     - beyond |y| 12 the ends ease out for the 3D look;
     - this replaces `bowl_z` and its lerp, and it is computed before the strip lerp and the site overrides, so the strip core and the sites stay exact.
   - In 2D (y = 0, clamped) the course is unchanged in kind: the kicker lip at x = 16 (2.566 m), the floor at -49 from x 18 to 56, the east wall under the slab's ledge at x 58 (7 m). Both walls stay above the light suit's 43.8 m jet climb (51.6 m and 56 m). In 3D the valley is open to the north and south.
   - Zones:
     - "valley" footprint x `VALLEY_X`, |y| <= `VALLEY_FLAT_Y`, z unchanged (-50..-40);
     - `BOWL_ZONE["z"] = (-52.0, 30.0)`, so the floor counts for the energy hint.
   - Texts (steps.hpp, `k_leg_c` only):
     - message: "Pillar C stands south across the valley. Ski down into it with {down}, let your speed carry you up the far side, and save your jet for the last climb to C.";
     - hint: "Out of energy in the valley? Ski downhill without jetting and keep the jet for the climb. Press {respawn} to go back to pillar B."
   - Fallback (the kicker; only under the fail-stop in the test contract):
     - keep the trench void, with `TRENCH_X = (16.5, 58.0)` after the same strip trim, and the bowl as on main;
     - add one wedge structure: x 35..45, its top rising from the bowl surface at y = 12 to 1.5 m above it at y = 4;
     - message "... ski down with {down}, take the ramp over the trench and save your jet for the climb up to C.";
     - report in the hand-off that the fallback was taken.
3. Volcano (heightmap only):
   - Delete `summit_sectors`, `SUMMIT_R`, `SUMMIT_SECTOR_DEG`, `TERRACE_R` and `TERRACE_Z`, and `clip_to_map` if it is then unused.
   - New constants:
     - `RIM_W = 4.0`, `R_TOP = CRATER_R + RIM_W`;
     - `CRATER_FLOOR_Z = 48.0` (today's floor; the finale deepens it);
     - `VOLCANO_POWER = 4.0`, `VOLCANO_RUNOUT = 120.0`;
     - `CRATER_CUT_CLEARANCE = 0.5` (issue 26-10-26-17 (f)).
   - `volcano_z`, with d the distance to `CRATER_C`, f = `foot_distance` and `u = (d - R_TOP) / (f - R_TOP)`:
     - d < `CRATER_R - 1.5 * CELL_M` (12 m): `CRATER_FLOOR_Z`. A heightmap triangle spans at most 2.83 m, so every triangle reaching d >= 15 has all its samples at the rim;
     - d <= `R_TOP`: `RIM_Z`;
     - `R_TOP` < d <= f: `BELT_Z + (RIM_Z - BELT_Z) * (1 - u) ** VOLCANO_POWER + undulation(x, y) * smoothstep((d - R_TOP) / FLANK_UNDULATION_RAMP)`, very steep at the rim (slope about 2.2 toward the south) and flat at the foot;
     - d > f: `lerp(BELT_Z, base_z(x, y), smoothstep((d - f) / runout(y)))`, with `runout(y) = lerp(VOLCANO_FOOT_FALL, VOLCANO_RUNOUT, smoothstep((y - BELT_HALF_Y) / 16.0))`: today's 25 m fall around the strip; a 120 m lazy runout from y = 30 north. That removes the V-groove.
   - Crater void region:
     - a circle of radius `CRATER_R`, z `CRATER_FLOOR_Z` .. `RIM_Z + CRATER_CUT_CLEARANCE`;
     - it cuts the 12..15 m ring to a round vertical wall;
     - it is the only region left on the map.
4. Knoll under B. `hill_z` splits:
   - y < 0 (C) keeps the mesa;
   - y > 0 (B): `lerp(base_z, HILL_Z, 1 - smoothstep((r - KNOLL_TOP_R) / KNOLL_FALL))`, with r the distance to (X_B, Y_N), `KNOLL_TOP_R = COLUMN_R + 2.0` and `KNOLL_FALL = 45.0`;
   - the valley overrides it for |y| <= 60.
5. Tuning knobs. Only these, within these bounds:
   - `VALLEY_FLAT_Y` 1..3;
   - `VOLCANO_POWER` 3..6;
   - `RIM_W` 2..8;
   - `VOLCANO_RUNOUT` 80..160;
   - `KNOLL_FALL` 30..60;
   - `KNOLL_TOP_R` `COLUMN_R + 1`..`COLUMN_R + 4`.
   Nothing else moves: the pillars, `LEG_B_GAP`, the strip knots up to x = 16, the sites, the C–D band, the structures, `VALLEY_FLOOR_Z` and `HILL_Z`.

Issue files:
- delete issue 26-10-26-19 and its code links;
- issue 26-10-26-17 drops (b), (d), (e) and (f); (g) keeps the room, roof and C-mesa remarks; (a) keeps the belt south bank and C's flanks;
- issue 26-10-26-16: rewrite its example to the crater ring (the one remaining z-span void near the terrain); the trench example is gone.

## Acceptance criteria

1. `gen_tutorial.py --check` passes. The layer's `z_step_mm` is 3. The map holds exactly one region, the crater void circle (with the fallback: also the trench void).
2. 2D slice (y = 0):
   - the surface matches `STRIP_PROFILE_M` for x <= 16 within the quantum;
   - the floor is `VALLEY_FLOOR_Z` for x in 18..56;
   - the walls rise more than 50 m above the floor at both ends (x = 16 and x = 58, the slab ledge counting as the east top).
3. The valley rises: at x in {30, 40, 50}, the surface is non-decreasing in |y| from `VALLEY_FLAT_Y` to 60 (within 1 m for the ripple), and at |y| = 60 it is within 1 m of `HILL_Z`.
4. A light suit skis from the valley's north slope to C (committed map test, below). Issue 26-10-26-19 is deleted.
5. A light suit standing on the valley floor (52, 0) and jetting straight up stays below `LOWLAND_Z`. This is `NoSuitClimbsOutOfTheTrench`, renamed `NoSuitJetsOutOfTheValley`: the 2D lesson's fact.
6. The volcano's rim:
   - every rim sample inside the map, at d = `CRATER_R + RIM_W / 2` in 10-degree steps, is at least `RIM_Z - 1`;
   - inside d < `CRATER_R - 1` the surface is `CRATER_FLOOR_Z`;
   - at d = `CRATER_R + 0.2` the surface is at the rim, and at `CRATER_R - 0.2` at the floor (10-degree steps, inside the map).
7. Volcano profile, along the rays from `CRATER_C` at -90, -67.5, -45, -22.5 and 0 degrees, sampled every 2 m from `R_TOP` to `R_TOP` + 150 m (inside the map):
   - no 2 m step rises by more than 1 m;
   - no 2 m step drops by more than 6 m;
   - the drop over the first 30 m is at least 40 m.
8. No V-groove: for y in {20, 30, 40, 50}, along x from 0 to 16 (2 m steps), no sample lies more than 1 m below both the highest sample west of it and the highest sample east of it on that line.
9. B's knoll:
   - at r = `COLUMN_R + 1` around (X_B, Y_N) in 8 directions, the terrain is within [`HILL_Z - 2`, `HILL_Z + 0.5`];
   - along the 5 directions that point away from the valley (north, north-east, east, west, north-west), from r = 6 to 50 m in 2 m steps, no step drops by more than 2 m;
   - B's column bottom lies below every one of those r = `COLUMN_R + 1` samples.
10. Every legs test stays green:
    - the walls, their lock, the orbs and the hook from D;
    - the light and medium disc jumps to B;
    - the bowl zone and the roof-edge spawn.
   `TheBakedMapCarriesACompleteCourse` and the course tests stay green.
11. `VolcanoTerraceCliffAndCrater`, `TrenchFloorSitsFiftyMetresDown...` and `BowlRisesFromTheValleyToTheHills` are replaced by criteria 2, 3, 6 and 7. `NoSuitClimbsTheVolcanoFromTheTerrace` is deleted: the developer allows a climbable volcano.
12. Issue edits as listed in Design; `scripts/check_docs_refs.py --check` and `tools/run_tests.sh` pass.

## Test contract

Geometry criteria: assertions on the baked map through `map_test.cc`'s `surface` and `layer0` helpers, with the generator's constants restated as the file does today.

Do not pin:
- the knob values;
- any height not named in a criterion.

Leg C ski test (light, `course_dims::runScripted`):
- start settled on the terrain at (40, 50), yaw south (-pi/2);
- controller: forward and `ski_held` every tick; the jet (thrust_z +1, forward) held from the first tick the feet's y is below -jet_start until the end;
- search jet_start in {10, 20, 30, 40, 50} m, plus a run with no jet;
- some run has a grounded sample within C's cap radius of (X_B, -Y_N), at most 1 m below `TOP_Z`;
- max 2000 ticks.

The legs tests are the regression guard; do not loosen them.

Fail-stop:
- if no run of the ski search lands for any `VALLEY_FLAT_Y` in its bounds, implement the fallback kicker of Design 2. Its test: the same controller plus one jump on the first tick the feet's y is below 3 m + lead (lead {4, 8, 12} m).
- if that also fails, stop and report.
- if a legs test or a geometry criterion fails, retune within the knobs first; if no setting passes, stop and report.

Smoke: `:tutorial_map_test`, `course_test` and `director_test` green on the regenerated map.

## Playtest steps

P-MAP-25, rewritten in place of its trench, volcano and pillar sentences (`./play`, chat `/map tutorial`, roam, light suit, 3D):
1. From B's knoll, ski south into the valley without jetting: you drop about 75 m, shoot across the floor and climb most of the far side on speed. A short jet puts you on C.
   - wrong: stuck on the floor without energy after a clean run; a lip or ledge on either slope.
   - over-corrected: you reach C without any jet.
2. In 2D (the k_gap lesson): the kicker, the jump and the ledge read as before. Undershoot on purpose: you land on the valley floor and cannot jet out; the valley hint appears.
3. From the start belt the volcano rises as one mountain: a very steep upper part over a slope flattening into the belt; no cylinder, no terrace ledge, no facet seam.
4. On the rim, the crater is a round open pit about 80 m deep.
   - wrong: the ring drawn covered (issue 26-10-26-16).
5. Fly along the volcano's north-east side: long lazy slopes into the lowland, and no groove where it meets the valley.
6. B's column grows out of a rounded knoll; there is no cliff bank around it.

P-MOD-15 (legs), leg C sentence: "ski into the valley, carry the speed up the far side, jet the last metres onto C".

Art critic shots (scene viewer, free camera):
- the valley from B's cap looking south;
- the valley's west end from (0, 30, 30) looking south-east;
- the volcano from the start belt;
- the volcano from (20, 120, 40) looking west;
- B from (40, 20, 10) looking north;
- the rim from above.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own.

1. `Z_STEP_MM = 3`, regenerate, `k_quantum`.
2. Valley:
   - `VALLEY_*`, the strip trim, `valley_z` and its end blends; the trench void, `bowl_z` and its lerp deleted;
   - the zones; the `k_leg_c` strings; regenerate;
   - criteria 2-5 and the leg C test;
   - the issue 19 deletion and the 17 (b)/(d) and 16 edits.
   - This is the step that may switch to the fallback.
3. Volcano: the profile, runout, crater pit and void, sectors deleted, `CRATER_CUT_CLEARANCE`; regenerate; criteria 6-8 and 11; the 17 (e)/(f)/(g) edits.
4. B knoll; regenerate; criterion 9.

It runs in parallel with PLAN-tutorial-redo. The two share only `src/unbound/tutorial/steps.hpp`: this plan edits the two `k_leg_c` strings, and redo adds an unlock and gates elsewhere in the file, so the orchestrator merges them one after the other. It must merge before the armory (which builds the SW site next to the strip) and the finale (which cuts the tunnel into this crater).

## Open questions

None.

## Ready checklist (planner)

- [x] No new public API; two table strings change.
- [x] Every number has a source:
  - the draft (bowl = valley, crater 30 m, round);
  - the developer's review and his issue 19 decision;
  - map-east's constants (rim 130 m, belt 20 m, hill 26 m, floor -49 m);
  - measured jet climb 43.8 m (`course_dims`);
  - engineering choices named, with tuning bounds.
- [x] No dependency change.
- [x] No simulation change (map data only).
- [x] Acceptance criteria cover every "In" line.
- [x] Open questions empty.
