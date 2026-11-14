# PLAN-terrain-refine-multi-layer: multi-layer maps are baked at 1 m cells

Status: ready
Requires: `PLAN-terrain-refine-single-layer` merged (it adds `world/terrain_refine.hpp`, the manifest key `refine` and its use in `bakeMap`).
Pair: normal
Backlog source: docs/backlog/improve-visual-fidelity.md "terrain" (runway pieces VF-22 and VF-23 of `PLAN-RUNWAY-visual-fidelity.md`, second of two plans)
Concept sources: none in `guidance/`.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

After the single-layer plan a map with more than one layer cannot be refined: refining each layer on its own makes layers that touch come apart or cross, which opens slits and buries tunnels.
This plan refines every layer and then restores contact and order between neighbouring layers, so caves and stacked maps get the same smooth 1 m ground.

## Scope

- In:
  - `restoreLayerOrder` in `world/terrain_refine.hpp`.
  - `bakeMap` refines every layer of a multi-layer map and applies it bottom up; the "single-layer" bake error is removed.
  - `refine` 4 on `cave`, `cave_stress` and `skatepark` (to 1 m); `refine` 2 on `testbed` and `tutorial` (to 1 m) and on `rabbit_hole` (authored at 1 m, to 0.5 m: the developer wants its interior finer).
  - `maps/tutorial_source/gen_tutorial.py` writes the tutorial's `refine`.
- Out:
  - Finer cells in parts of a map only (rabbit_hole's interior finer than its outside): the grid is uniform, so the whole map goes to 0.5 m here.

## Current state

- From the single-layer plan: `refineHeights(heights, width, height, factor)`, `refinedGridSize`, `k_max_refine`; `ManifestSpec::refine`; `bakeMap` refines the layer's mirror-expanded heights before normals and fails `bake: refine needs a single-layer map` for more than one layer.
- `src/unbound/world/map_compile_lib.cpp` `bakeMap`: one loop per layer decodes, reflects and at once bakes that layer's normals, pushing its heights (mm) to `all_heights_mm`; layer order is validated later ("the upper may lie at most 1e-4 m under the lower").
- `src/unbound/render/terrain_mesh.hpp`: "two layers have met when at all four corners both have a finite surface sample and the heights differ by at most 0.1 mm"; a met cell draws one face or none. `world/volume_sample` builds solids from layer parity.
- `world/layer_pair.hpp`: `pairSampleInUse`: a bounded pair's samples count within two grid cells of a footprint; farther away they are unconstrained.
- Layers alternate ground, ceiling, ground; every layer shares one grid.

## Design

One module, `world`, plus three manifests.

**Rule** (the probe's `restoreLayerOrder`), for a lower layer and the layer directly above it, per refined sample that is not an authored one, with `d_c` the authored upper-minus-lower difference at each of the four corners of the sample's coarse cell and `e = k_layer_contact_mm` (0.1 mm):

| Corners | Upper's refined height becomes |
|---|---|
| all `|d_c| <= e` (the layers touch over the whole cell) | the lower's refined height |
| otherwise all `d_c >= -e` (upper above lower) | `max(upper, lower)` |
| otherwise all `d_c <= e` (upper below lower) | `min(upper, lower)` |
| mixed | unchanged |

- Applied bottom up, pair `(0, 1)`, then `(1, 2)` and so on, each against the already corrected lower layer.
- Every case keeps the upper's value inside its own coarse cell's corner range: in the second case the lower's refined value is at most the lower's largest corner, which is at most the upper's largest corner plus `e` (cornerwise order), and symmetrically in the third; in the first both ranges agree within `e`. So the no-overshoot guarantee of `refineHeights` holds after it, within `e`.
- Authored samples are never changed.
- In `bakeMap` all layers are refined first, then restored, then normals are baked: the per-layer loop is split so that normals read the corrected heights.

**Numbers.** `k_layer_contact_mm = 0.1`: the contact tolerance `terrain_mesh` and the bake's layer-order check already use.

**Probe results** (`generated/probe/terrain-refine-2/`, BASE `f381436`; sanity: its uncorrected rows equal round 1's; no fixes). Factor to 1 m:

| Map | Before the rule: contacts broken / crossings (largest) | Rule changed: joined / raised | After the rule | Largest change | Solid-or-void flips not at a moved surface |
|---|---|---|---|---|---|
| cave (x4) | 2966 / 4397 (16.2 mm) | 4053 / 1457 | 0 / 0 | 16.2 mm | 0 of 200,000 points |
| skatepark (x4) | 0 / 0 | 0 / 0 | 0 / 0 | 0 | 0 |
| testbed (x2) | 160 / 235 (19.0 mm) | 171 / 75 | 0 / 0 | 19.0 mm | 0 |
| tutorial (x2) | 442 / 442 (937.1 mm) | 448 / 0 | 0 / 0 | 937.1 mm | 0 |
| rabbit_hole (x2, to 0.5 m) | 1404 / 1492 (414.5 mm) | 1412 / 88 | 0 / 0 | 414.5 mm | 0 |

- `cave_stress` gives cave's numbers.
- Overshoot after the rule: 0.000 mm on every map; no sample with the upper layer under the lower anywhere.
- The probe ran on baked maps (after regions were placed), with plain central-difference normals; the bounded-pair normal rules and `pairSampleInUse` on the finer grid are unprobed (see test contract).
- Size: rabbit_hole at 0.5 m is 2,563,201 samples in each of 3 layers, 123 MB of samples (its probe file is 140 MB).

**The tutorial's own test on the refined map** (`generated/probe/terrain-refine-3/`, BASE `616e648`; `//src/unbound/tutorial:tutorial_map_test` with its map path pointed at the round-2 refined file; sanity: the shipped map passes all 115 tests): 111 of 115 pass. The four failures:
- `TutorialMapTest.TheVolcanoFallsSteeplyFromItsRimThenEasesOut`: one step of -6.21 against a bound of -6.0. Geometric: the curve is steeper mid-cell than the authored ramp.
- `TutorialMapNorthWallTest.TheHallFloorBearsEverySuitLevelUpToTheInnerNorthWall`, `TheTopLayerOnTheBeltOutsideTheNorthWallLeansLittle`, `EverySuitSkiingDiagonallyIntoTheInnerNorthWallRunsAlongItsFace`: all read surface normals beside the north wall, "where the outside ground's carve cuts the rise". The probe's file carries plain central-difference normals, not the bake's span-cut rule (a sample beside a cut takes its normal from the side still there). Inside the bake that rule runs on the refined grid, so these three are expected to hold; that is not proven.

### Public API sketch

`src/unbound/world/terrain_refine.hpp`:

```cpp
/// \brief Two layers closer than this (mm) at a sample touch there.
inline constexpr double k_layer_contact_mm = 0.1;

/// \brief Restores contact and order of a refined layer against the refined layer below it.
/// \pre `width >= 2`, `height >= 2`; `lower_authored` and `upper_authored` hold `width * height`
///   finite heights (mm, row-major, y outer); `lower_refined` and `*upper_refined` hold
///   `refinedGridSize(width, factor) * refinedGridSize(height, factor)`, each within its own
///   layer's coarse-cell corner range (as `refineHeights` returns); `1 <= factor <=
///   k_max_refine`; `upper_refined` non-null.
/// \detail For every refined sample `(ix, iy)` that is not an authored one (not both indices
///   multiples of `factor`), in its coarse cell as `refineHeights` defines it, with `d_c` the
///   authored `upper - lower` at the cell's four corners and `e = k_layer_contact_mm`: all `|d_c|
///   <= e`: the upper becomes the lower's refined height; else all `d_c >= -e`: `max(upper,
///   lower)`; else all `d_c <= e`: `min(upper, lower)`; else unchanged. Authored samples and
///   `lower_refined` are never changed. Afterwards: in a cell whose corners all touch the two
///   refined layers are equal; in a cell whose corners are ordered one way the refined layers
///   are ordered that way (never crossing); every upper value lies within its coarse cell's
///   corner range grown by `e`. With `factor == 1` nothing changes. Deterministic.
void restoreLayerOrder(std::vector<double> const& lower_authored,
                       std::vector<double> const& upper_authored, std::uint32_t width,
                       std::uint32_t height, int factor, std::vector<double> const& lower_refined,
                       std::vector<double>* upper_refined);
```

`bakeMap`'s "Refine" paragraph changes: the single-layer condition and its error go; it gains "With more than one layer every layer is refined, then `restoreLayerOrder` runs for each pair of neighbouring layers bottom up (layer `i + 1` against the corrected layer `i`), all before any normal is baked. So layers that touch over a whole authored cell touch over that whole cell after refinement, and layers ordered at an authored cell's four corners do not cross inside it."

### Blast radius

`map_compile_lib.hpp` (142 dependents, Doxygen only) and `terrain_refine.hpp` (new in the previous plan, used by the bake only). Expected size: 3 changed source files, 5 manifests, the tutorial generator and its manifest, one module plus map data, about 50 coder turns.

### Derived data

- The six `.fpsmap` files rebake; `./play`'s copies need refreshing.
- Tests pinning these maps' grid or geometry (`src/unbound/world/cave_map_test.cc`, `rabbit_hole_map_test.cc`, `src/unbound/tutorial/map_test.cc`, the skatepark and testbed users among the map and render tests) change with steps 3 and 4; adjusting them is the tester's.
- `maps/tutorial_source/tutorial.json` is generated: it changes only through `gen_tutorial.py` (its `--check` test compares the two).
- Bench baselines on skatepark (`tools/bench/scenarios/`) and stress reports on `cave_stress` (`tests/stress`) are not comparable across this change.
- Package size: rabbit_hole grows by about 92 MB of samples, cave and cave_stress to about 7.7 MB each, skatepark to about 28.6 MB, tutorial to about 12.5 MB.
- Kernel hash, snapshot: untouched. Replays on the six maps stop matching.

## Acceptance criteria

1. `restoreLayerOrder` and `k_layer_contact_mm` exist as sketched.
2. `bakeMap` refines every layer, applies `restoreLayerOrder` bottom up before baking normals, and no longer has the single-layer error; its Doxygen says so.
3. A map without `refine`, and every single-layer map with it, bakes to the same `GameMap` as before this plan.
4. `cave`, `cave_stress` and `skatepark` carry `refine` 4, `testbed` and `rabbit_hole` `refine` 2; each bakes (the bake's own layer-order validation passes) with unchanged extent, to `cell_size_m` 1.0, and rabbit_hole to 0.5.
5. Either `gen_tutorial.py` writes `"refine": 2`, `tutorial.json` carries it, `gen_tutorial.py --check` passes and `tutorial` bakes to `cell_size_m` 1.0; or the tutorial is left as it was and the commit message of step 4 names every `tutorial_map_test` test that failed other than `TheVolcanoFallsSteeplyFromItsRimThenEasesOut` (see step 4's rule).
6. `tools/run_tests.sh` passes.

## Test contract

`restoreLayerOrder`:
- Classes per cell: all corners touching (upper equals lower afterwards, wherever the two refinements differed); upper above at all corners with the refined upper dipping under the lower somewhere (raised to it there, untouched elsewhere); upper below at all corners (lowered likewise); mixed corners (unchanged); corners touching at some and apart at others (ordered case: no crossing).
- Boundaries of the tolerance: a corner difference just inside and just outside `k_layer_contact_mm` (0.09 and 0.11 mm) switches a cell between touching and ordered.
- Authored samples and the lower layer are bit-for-bit unchanged; `factor` 1 changes nothing.
- Property over random layer pairs built ordered at every authored sample (with patches where they coincide, cliffs and spikes): after `refineHeights` on both and the rule, no refined sample has the upper under the lower by more than the tolerance, coincident cells coincide exactly, and every upper value is within its coarse cell's corner range grown by the tolerance.
- Three layers bottom up: the same properties hold for both neighbouring pairs.

`bakeMap` on small in-test specs with three layers: `refine` 2 and 4 bake; the baked layers satisfy the properties above; normals are those of the corrected heights; a bounded pair with a footprint bakes, its slab's solid inside the footprint and absent outside as before (`pointInSolidColumn` at points well inside and outside), and layers touching outside the footprint still touch.

Shipped maps: `cave`, `cave_stress`, `skatepark`, `testbed` (and `tutorial` when step 4 was kept) have `cell_size_m` 1.0 and `rabbit_hole` 0.5; authored grid points keep their decoded heights; on `cave`, sampled solid-or-void answers (`pointInSolidColumn`) at points more than 2 m vertically from every layer surface equal those of the same map baked without `refine` (bake both in the test from the source).

Smoke: `stepWorld` with an agent walking through a tunnel mouth of the refined `cave` (a place where layers part): it neither falls through nor is pushed out for a few hundred ticks.

Must not be tested: the probe's counts and millimetres; the tolerance's value beyond its two-sided boundary; which shipped map has which factor beyond the baked cell.

## Playtest steps

- P-MAP-56 Refined multi-layer terrain. After `bazel build //...` and `cp -f bazel-bin/maps/*.fpsmap maps/`: play `cave`, `skatepark`, `testbed` and `rabbit_hole` in 3D and run the tutorial once from start to finish; walk and ski through every tunnel mouth and along the rims where ground and ceiling meet; ride the skatepark pipes; go through rabbit_hole's interior.
  - Correct: tunnel floors, ceilings and mouths are smooth and closed; pipes feel like continuous curves; no slit of sky or void where two layers meet.
  - Wrong: a thin gap or a sliver of rock along a layer contact; a tunnel mouth that is lower or narrower than before so a suit no longer fits; a bump where a pipe meets the flat; getting stuck or pushed at a rim.

## Sequencing

Each step builds on its own.

1. `terrain_refine.hpp` / `.cpp`: `k_layer_contact_mm`, `restoreLayerOrder`.
2. `map_compile_lib.cpp` / `.hpp`: split `bakeMap`'s per-layer loop into decode-and-reflect for all layers, refine all, restore bottom up, then the existing height-and-normal bake per layer; drop the single-layer check and its error; update the Doxygen. No manifest changes yet: every map bakes as before.
3. `cave.json`, `cave_stress.json` and `skatepark.json` gain `"refine": 4`, `testbed.json` and `rabbit_hole.json` `"refine": 2` (each in its `maps/<name>_source/`, after `cell_size_mm`). Existing tests pinning these maps are adjusted only as far as the tree needs to stay green.
4. The tutorial, last and on its own. In `maps/tutorial_source/gen_tutorial.py` add `"refine": 2` to the manifest it builds (beside `"cell_size_mm"`), regenerate `tutorial.json` with it, and run `bazel test //src/unbound/tutorial:tutorial_map_test`.
   - Expected to fail: at most `TutorialMapTest.TheVolcanoFallsSteeplyFromItsRimThenEasesOut` (the refined slope is steeper mid-cell; restating its bound is the tester's). Keep the change.
   - If any other test of that suite fails: revert this step (generator and manifest), keep steps 1 to 3, and name the failing tests in the commit message that records the revert. The tutorial then stays at 2 m until its geometry rules are revisited with the developer.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan or from `PLAN-terrain-refine-single-layer`, which must have landed first; the coder checks its names against the merged code.
- [x] Geometric premises carry a probe result (`generated/probe/terrain-refine-2/`, sanity passed, no fixes). Unprobed: the rule inside the bake (before regions and with the bounded-pair and span-cut normal rules), which is why the tutorial is its own last step with a keep-or-revert rule (`generated/probe/terrain-refine-3/`), and tunnel fit for a suit after refinement (smoke and P-MAP-56).
- [x] Playtest and issue IDs are free or exist; no scene script; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (map data only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
