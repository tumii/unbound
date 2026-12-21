# PLAN-cave-revamp-cleanup: the cave branch's leftovers before the merge into `main`

Status: ready
Branch: feature/cave-revamp
Pair: low
Backlog source: the runway's "Leftovers for the cleanup plan" (docs/plans/PLAN-RUNWAY-cave-revamp.md, as of 9792ab839) and the developer's decisions of 2026-12-21. Piece CR-8, always last.
Concept sources: none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Close the branch's loose ends before it merges into `main`:
- two issues the developer closed;
- stale comments that name the wrong generator;
- two generator numbers that live outside `Layout`;
- a guard the wedge contract relies on;
- `-0.0` in the manifest;
- small test-file nits.

No map shape changes. The regenerated JSON differs only in `-0.0` becoming `0.0`.

## Developer decisions (2026-12-21)

- ISSUE 26-12-20-06 (openings do not read as openings) is closed entirely; nothing replaces it.
- ISSUE 26-12-21-09 (the orb renders light grey) is closed: good enough, and a later graphics feature will handle it.
- The art critic's taste calls are accepted as they are, and nothing is filed for them:
  - the arches fade into the ceiling before the middle hole's rim;
  - the rocks read as pills and the bowl reads flat.

## Scope

- In: the items below.
- Out, dropped as accepted (no change, nothing filed):
  - test literals that pin `Layout` numbers (CR-5, CR-10, CR-11, CR-13, CR-14 nits);
  - stale texts in already deleted plans (CR-3, CR-4, CR-5);
  - CR-15's single-ring pin and its pointer-identity smoke;
  - `arch()`'s first-sector choice (equivalent as it is);
  - every unconfirmed low-confidence art-critic note (dotted lip, bowl-rim band, tunnel-top shape, arch-foot notch, wedge flank silhouette, grid kinks, minimap ring weight);
  - the "no slit" clause in the Wedges bullet (the seal it describes still exists).
  - `MiddleHoleIsOpen...`'s "only the last interval" nit: the column's intervals ascend, so the last interval ending at the floor means nothing solid stands above it.
- Out, stays open: ISSUE 26-12-21-12 (the 2D bird's-eye draws a bend's bounding quad), 26-12-21-08, 26-12-21-01, 26-12-21-02, nit-26-12-21-03, 26-12-20-05.
- Not covered: CR-6's own leftovers. CR-6 was in test while this plan was written; the orchestrator sends `BLOCKED` if CR-6's merge leaves any, and the planner folds them in.

## Current state

Cited from the branch at 9792ab839.

- `src/unbound/testing/map_fixtures.hpp`:
  - line 369: "/// \detail gen_cave.py's actual tall-wall shape.";
  - line 407: "/// \detail gen_cave.py's actual half-height-divider shape.".
  - The frozen fixture's generator is `maps/ubdev_cave_fixture_source/gen_cave_fixture.py`.
- `src/unbound/render/structure_renderer.hpp:42`: `/// \todo ISSUE 26-12-20-06 Doors, windows and hatches in structures do not read as openings`. The lines after it link 26-12-21-01 and -03 and stay.
- `maps/ubd_cave_source/gen_cave.py`:
  - the Orb bullet of the docstring Contract carries a line `  # ISSUE 26-12-21-09 The cave's white orb renders light grey` inside the docstring;
  - the Contract's first bullet reads "a 2 `half_extent_m` square";
  - the Walls bullet reads "2 `wall_half_thickness_m` thick";
  - the doctrine paragraph above "Contract" says "The minimap's levels are the floor (layer 2; layer 0 is closed and folds into it) and the crater top (layer 4).", which the map test pins;
  - `class Layout:` (line 129) has no docstring, and `bulge_outer_m`, `pock_edge_margin_m` (163) and `hole_grid_alpha` (151) have no comment;
  - `mm(v)` (line 422) returns `round(v * 1000.0, 3)`, which yields `-0.0` for tiny negatives (8 occurrences in `ubd_cave.json`);
  - `wedge_seal(lay, deg)` divides by `int(lay.wedge_seal_deg)`;
  - `walls_and_highway`: `cut_half_y = lay.wall_half_thickness_m + 1.0`;
  - `guard_failure` refuses a wedge foot at or inside `spawn_r_out_m`;
  - docstring lines longer than 105 characters: in the Wedges bullet ("the floor rises as (1 - d / run)^`wedge_power` ..."), in `floor_height`'s docstring, and in `walls_and_highway`'s docstring.
- `src/unbound/physics/cave_sim_test.cc` lines 3-6: the header comment ends "these are the shipped map's own confirmation that the two meet", but the file runs against the frozen fixture.
- `src/unbound/world/map_flag_modes_test.cc:294`: `MapFlagModesBakedMaps.ShippedMapsDeclareTheirModes` lists `maps/ubdev_cave_fixture.map.ubd`, an internal fixture, among shipped maps.
- `src/unbound/world/ubd_cave_map_test.cc`:
  - line 198 `// --- crater, holes, cliffs ---` (the cliffs are gone);
  - line 687 `EXPECT_NEAR(k_outer_tunnel_axis_z - k_outer_tunnel_r, k_outer, 1e-9)` compares constants only;
  - `standZ()` (line 970) duplicates the inline stand lookup in `TheOrbIsOneFloatingRunAtTheOriginWhoseTopCarriesTheStand` (lines 936-940);
  - `EachHouseIsOutlinedInItsQuadrantsColour` (line 1078) skips every `k_sphere`, not only the orb;
  - the comment above `forEachGridColumn` (line 1298) says it yields feet heights, but it yields columns;
  - helpers `caveMap`, `rad`, `layerAt`, `column`, `hi`, `lo`, `expectFloorBand`, `inCraterOrHole` and `vertexAverage` carry no comment;
  - `BehindEachHoleTheFloorRisesAsAWedgeIntoTheCeiling` skips the never-falls check on the sample where the floor meets the ceiling.
  - `OuterFloorIsOneAndAHalfMetresAboveThePlazaPastTheOuterLip` checks its band to 123 m, and `TheWedgeFootStaysOutsideTheSpawnZonesAtEveryBearing` samples 122 m. Both rest on the measured foot (123.69 m), not on a Contract promise.
- `src/unbound/render/layer_clip.hpp:129` `drawnAt` walks every clip of a layer across gaps. A shaft on base L listed after a refill on base L−1 would cut a floor; no shipped map does this (CR-9 review). No issue file exists for it.

## Design

### Coder: `map_fixtures.hpp` (245 dependents; its own commit)

- Line 369 becomes `/// \detail The tall-wall shape of maps/ubdev_cave_fixture_source/gen_cave_fixture.py.`.
- Line 407 becomes `/// \detail The half-height-divider shape of maps/ubdev_cave_fixture_source/gen_cave_fixture.py.`.
- The sentences after each stay. Comment-only.

### Coder: `gen_cave.py`

1. Delete the `# ISSUE 26-12-21-09 ...` line inside the Orb bullet.
2. Contract first bullet: "a 2 `half_extent_m` square" becomes "a square `half_extent_m` from the origin to each side". Append the doctrine paragraph's level sentence to the same bullet: "; the minimap's levels are the floor (layer 2; layer 0 is closed and folds into it) and the crater top (layer 4)". Delete that sentence from the doctrine paragraph.
3. Walls bullet: "2 `wall_half_thickness_m` thick" becomes "`wall_half_thickness_m` to each side of its axis".
4. `Layout` gets a docstring: `"""Every number of the map, frozen; the builders only combine these fields (metres and degrees unless the name says otherwise)."""`. Each of `bulge_outer_m`, `pock_edge_margin_m` and `hole_grid_alpha` gets a one-line `#` comment above it saying what it does. The coder reads each one's use in the file.
5. New `Layout` field `wall_cut_margin_m: float = 1.0`, next to `wall_half_thickness_m`, commented "how far each wall cut reaches past the wall's faces". `walls_and_highway` uses `cut_half_y = lay.wall_half_thickness_m + lay.wall_cut_margin_m`.
6. New `Layout` field `wedge_spawn_margin_m: float = 2.0`, after `wedge_arc_deg`. `guard_failure`:
   - The foot check becomes `if min(wedge_line_m(lay, 0.1 * i) for i in range(451)) - lay.wedge_run_m < lay.spawn_r_out_m + lay.wedge_spawn_margin_m:` (same message).
   - Add first: `if lay.wedge_seal_deg < 1.0: return "wedge_seal_deg below one degree"`.
   - The Wedges bullet's foot sentence becomes "The wedge's foot, the line minus `wedge_run_m`, lies at least `wedge_spawn_margin_m` outside `spawn_r_out_m` at every bearing, so the outer floor is flat out to `spawn_r_out_m` + `wedge_spawn_margin_m` and every spawn zone stays on it; the generator refuses to write otherwise."
   - The measured smallest foot is 123.69 m (probe `cave-revamp-13`, the merged CR-16 values), 3.69 m outside 120 m, so `--check` passes.
7. `mm(v)` returns `round(v * 1000.0, 3) + 0.0`, so the manifest never writes `-0.0`. Docstring: "Metres to millimetres, rounded to a micrometre, never negative zero."
8. Wrap the three over-long docstring lines at 105 characters, without changing their words.

Regenerate. `ubd_cave.json` changes only where `-0.0` became `0.0`. The PNGs do not change.

### Coder: issues

- Delete `docs/issues/high-26-12-20-06-openings-in-structures-do-not-read.md` and its link line at `structure_renderer.hpp:42`.
- Delete `docs/issues/low-26-12-21-09-cave-orb-renders-grey.md`; its only link is item 1 above.
- `grep -rn 'ISSUE 26-12-20-06\|ISSUE 26-12-21-09'` outside `docs/` returns nothing.
- File a low issue `docs/issues/low-<YY-MM-DD>-<NN>-layer-clip-shaft-after-refill.md`, taking today's date and the next free NN from `ls docs/issues`, in the format of `docs/ORCHESTRATION.md`:
  - Area: render (terrain clips).
  - Where: `src/unbound/render/layer_clip.hpp` `drawnAt`.
  - Body: "`drawnAt` walks every clip of a layer across gaps, so a shaft on base L listed after a refill on base L−1 would cut that floor. No shipped map does this. Done when a shaft only cuts the layers its own base opens."
  - Link it with `/// \todo ISSUE <id> A shaft listed after a lower refill would cut that floor` directly above `drawnAt`'s declaration.

### Tester: test files

- `cave_sim_test.cc` header: the last clause becomes "and these confirm on the frozen cave fixture that the two meet".
- `map_flag_modes_test.cc`: move the `ubdev_cave_fixture` row out of `ShippedMapsDeclareTheirModes` into a new case, `MapFlagModesBakedMaps.TheCaveFixtureDeclaresNoFlagMode`.
- `ubd_cave_map_test.cc`:
  - the marker becomes `// --- crater, holes, wedges ---`;
  - delete the constants-only `EXPECT_NEAR` at line 687;
  - `TheOrbIsOneFloatingRun...` uses `standZ()`;
  - `EachHouseIsOutlinedInItsQuadrantsColour` skips only the sphere centred on the origin (the orb);
  - fix the `forEachGridColumn` comment ("yields the grid's columns");
  - one `//` comment per helper named in Current state;
  - `BehindEachHole...` checks never-falls on the meeting sample too;
  - `OuterFloor...`'s band ends at 122 m, and the two cases cite the Contract's `spawn_r_out_m + wedge_spawn_margin_m` (120 + 2 m) in a comment.

### Blast radius

- `//src/unbound/testing:map_fixtures`: 245 dependents, comment-only (step 1).
- `//src/unbound/render:structure_renderer`: 20 dependents, comment-only.
- `layer_clip.hpp`: one comment line.
- `//maps:ubd_cave`: 70 dependents; the bake changes only in `-0.0` → `0.0`.
- About 9 files. No simulation, wire or kernel change.

### Derived data

`ubd_cave.json` (regenerated: `-0.0` → `0.0` only). No snapshot, version or kernel change.

## Acceptance criteria

- `python3 maps/ubd_cave_source/gen_cave.py --check` exits 0, and the committed JSON equals a fresh run.
- `grep -c -- '-0\.0' maps/ubd_cave_source/ubd_cave.json` prints 0.
- With `wedge_spawn_margin_m` set to 4.0 in a scratch run (not committed), `gen_cave.py` refuses with "wedge foot inside spawn_r_out_m". The coder states this in the step's commit message.
- Both issue files are gone and no link to them remains. The new low issue exists, linked from `layer_clip.hpp`.
- `map_fixtures.hpp` and `cave_sim_test.cc` no longer name `gen_cave.py` or "the shipped map" for the fixture.
- Every test and `tools/merge_gate.sh` (including `check_docs_refs.py --check`) pass.

## Test contract

Covered by the tester items above; no new behaviour. The refusal at a larger margin is the coder's scratch check, not a committed test. Not tested: the `Layout` comments and the new field's default.

## Playtest steps

None new.
- No held step becomes a test: the orchestrator's reconciliation marked none as machine-checkable.
- The held CR-4 MOD step's "a grey stand and the MERC flag sit on the top of the sphere" becomes "on the top of the white sphere" (CR-12 nit; the orchestrator edits the held step).

## Sequencing

After CR-6 merges.

1. Coder: `map_fixtures.hpp`'s two comments (one commit; 245 dependents rebuild once).
2. Coder: `gen_cave.py` items 1-8, regenerate, `--check`; the two issue deletions and their links; the new low issue and its link. The tree builds, and every test passes.
3. Tester: the test-file items.

## Out of scope / follow-ups

The issues listed under Scope stay open. The orchestrator updates `docs/status/maps.md` at merge: it drops the two closed issue references from the cave line.

## Open questions

None.

## Ready checklist (planner)

- [x] Every runway leftover is either in scope or listed as dropped or staying open.
- [x] Developer decisions recorded (two issues closed; taste calls accepted).
- [x] Code loci cited at 9792ab839; the margin rechecked against the measured foot (123.69 ≥ 122).
- [x] Blast radius counted (245, 20, 70); the 245-dependent header is its own step.
- [x] Derived data named.
- [x] Not established: CR-6's leftovers (in test while this plan was written).
