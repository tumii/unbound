# PLAN-slice-ground-volume: the 2D slice draws the ground you stand on

Status: ready
Pair: low
Backlog source: docs/backlog/PRIO1-tutorial-major-overhaul.md (tutorial playtest finding, developer 2026-10-27): "Initial Slice is out of plane (ego hovers visibly above terrain)". Diagnosed with the developer: the ego stays visibly above the drawn ground the whole time, not just at spawn.
Concept sources: docs/TARGET.md "the original 2D slice view (permanent -- the movement/gunplay/netcode test bench ...)". No CSV row; no deviation.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

In the 2D slice view the drawn ground is the solid volume the sim collides with. On the tutorial map the ego stands on layer 2. The view draws layer 0, which lies 0.5 m below layer 2 everywhere outside the tunnel (5.5 m near the tunnel ends), so the ego floats above the drawn ground. Caves and stacked maps have the same defect (ceilings and upper floors are invisible in 2D). The 2D view is the permanent test bench (TARGET.md); it must show the world the sim uses.

## Scope

- In: `render/renderer.cpp` `drawGround` draws, at each of its samples, every solid z-interval of the column (`world/volume_sample.hpp` `solidIntervals`): rock and slabs. It no longer draws one layer-0 curtain. Its outline joins matching interval faces of neighbouring samples. A pure, tested helper builds the columns.
- Out: the bird's-eye overview (`drawBirdsEyeView`, still layer 0: the other half of ISSUE 26-07-31-01 (a)); StructureStyle/LayerStyle colours in 2D (26-07-31-01 (b)); structures (already drawn separately); the 3D renderer; any map change.

## Current state

- `render/renderer.hpp` `drawGround(renderer, camera, map, slice, w, h)`; `renderer.cpp` ~672: 160 samples across the window around the camera centre, `sampleGround` (layer 0, `world/map_data.hpp`) per sample, a vertical line per sample from that height down to the window bottom in (70, 60, 55), then the polyline of the heights in (150, 140, 130).
- `world/volume_sample.hpp` `solidIntervals(map, x_mm, y_mm)`: the column's solid intervals, ascending, disjoint, merged. Each has `lower` (ceiling, nullopt = down to -infinity) and `upper` (standable top, nullopt = up to +infinity), from layer parity then regions.
- Tutorial map (`maps/tutorial_source/gen_tutorial.py` `layer_m`): layers 0 and 1 at surface - 0.5 m outside the tunnel, so the column there is one interval (-inf, layer 2]: the merge drops the zero-thickness gap.
- ISSUE 26-07-31-01 item (a) names this defect for both 2D views.

## Design

- New pure target `//src/unbound/render:slice_ground` (`render/slice_ground.hpp/.cpp`), deps `//src/unbound/world` only. Add the rules lines `render:slice_ground -> world` and `render:backend_2d -> render:slice_ground` to `scripts/dependency_rules.txt` (render is checked per target).
- `drawGround` keeps its signature, its sample count (160), its sample range and its two colours. Per column, per span, it draws a vertical line from the span's top on screen (window top 0 when the top is unbounded) to its bottom (window bottom when unbounded), clamped to the window. Then, for each pair of neighbouring columns with the same span count, it draws line segments between span k's tops (both bounded) and between span k's bottoms (both bounded), in the outline colour. On a single-layer map this draws exactly what it draws today (one span (-inf, ground]).
- No sim, wire or format change; the 3D path is untouched.

### Public API sketch

```cpp
// render/slice_ground.hpp
namespace unbound::render {

/// \brief One solid run of a slice column, world z in mm; nullopt = unbounded that way.
struct SliceSpan {
    std::optional<double> bottom_mm;  ///< the run's ceiling face (lower bound), nullopt = -inf
    std::optional<double> top_mm;     ///< the run's standable top (upper bound), nullopt = +inf
};

/// \brief One sample of the slice: its slice coordinate and its solid runs, ascending in z.
struct SliceColumn {
    double s_mm = 0.0;
    std::vector<SliceSpan> spans;
};

/// \brief The solid runs along `slice` from slice coordinate `s_begin_mm` to `s_end_mm` at
///   `samples + 1` evenly spaced columns (both ends included).
/// \detail Column i has s = s_begin_mm + (s_end_mm - s_begin_mm) * i / samples and samples the
///   world point slice.origin + slice.direction * s (x, y only). Its spans are
///   world/volume_sample.hpp's solidIntervals there, in that order: bottom_mm = the interval's
///   `lower` height, top_mm = its `upper` height (nullopt where the bound is absent). So a plain
///   heightfield column is one span {nullopt, layer-0 height}, and a column whose lower layers lie
///   buried under the top layer (merged by solidIntervals) is one span up to the top layer. Pure.
/// \pre samples >= 1; s_end_mm > s_begin_mm; slice.direction is a horizontal unit vector.
[[nodiscard]] std::vector<SliceColumn> sliceGroundColumns(GameMap const& map, Slice const& slice,
                                                          double s_begin_mm, double s_end_mm,
                                                          int samples);

}  // namespace unbound::render
```

`drawGround`'s Doxygen becomes: "\brief Draws the map's solid volume along `slice` as seen by `camera`: every run of sliceGroundColumns over the window's slice range at 160 samples as a vertical fill line (an unbounded end reaching the window edge), and each matching run face of neighbouring samples (same run count) joined in the outline colour."

## Acceptance criteria

1. Tutorial map, 2D phases: the ego's feet touch the drawn ground at every point of the strip, when standing, skiing and landing (no visible gap at 1280x720 zoom default).
2. Flat and single-layer maps (testbed, rolling_hills) look as before.
3. A cave map (`cave`) in 2D shows the cave's ceiling and floor as separate solid runs, with the air between them undrawn.
4. No change in 3D.

## Test contract

- `sliceGroundColumns` (`render/slice_ground_test.cc`):
  - Column count = samples + 1; s values evenly spaced from s_begin to s_end inclusive.
  - `testing/map_fixtures.hpp` `flatFloor()`: every column one span, bottom nullopt, top = `sampleGround` there.
  - `flatSlabWithShaft()` (floor + slab): a column off the shaft has the floor run and the slab run in ascending order. A column in the shaft lacks the slab run. The relation is "matches solidIntervals at that point", not literal heights.
  - Tutorial map (loaded like `src/unbound/tutorial/map_test.cc`'s `tutorialMap()`, on the slice y = 0 direction +x) at x = -190 m: the top span's top equals the layer-2 surface (`spawnSurfaceHeight` there, the start anchor), not layer 0.
  - Preconditions violated (samples < 1, s_end <= s_begin): undefined, not tested.
- `drawGround`: not unit-tested (SDL); screenshot via playtest.
- Must not be tested: colours, the sample count, pixel positions.
- Smoke: the tutorial-map case above is the smoke.

## Playtest steps

`./play` -> the tutorial (first start or menu), 2D phases, default zoom, at 1280x720 and 1920x1080:
1. Stand at the start: the feet touch the drawn ground. Wrong: a gap of about half a metre (old) or the body sunk into the ground (over-corrected).
2. Ski the bowl and land on the house: contact everywhere.
3. `./play` on `cave` with `--//src/unbound/render:backend=2d`: the cave ceiling draws above you.

## Sequencing

1. `render/slice_ground.hpp/.cpp` + BUILD target + test + the two rules lines. Builds alone.
2. `drawGround` uses it (`render:backend_2d`, the target that owns renderer.cpp, gains the dep).
3. Tell the orchestrator: ISSUE 26-07-31-01 (a) is done for the slice view and remains for the bird's-eye view.
Not in parallel with PLAN-spawn-zone-readability (both edit `render/renderer.cpp`/`.hpp`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (160 samples and colours unchanged).
- [x] No new dependency edge violates MAP.md (render -> world is allowed; the per-target lines are added).
- [x] Simulation invariants hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
