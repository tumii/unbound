# PLAN-roof-walk: a body walks onto a tunnel roof from the ground beside it

Status: ready
Pair: normal
Backlog source: docs/backlog/bugreports.md, line 9: "tutorial map broken: invisible wall here (where the crosshair points) screenshot_20261110_222311.png and screenshot_20261110_222317.png"
Concept sources: none (a simulation defect; the world model is STATUS "Simulation core and determinism", the bullet on the solid volume and `pinchDepth`)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

On the tutorial map nobody can cross the hill above the tunnel: a suit walking on the surface stops dead at x = -262 m coming from the west and at x = -246 m coming from the east, for the tunnel's whole length. The cave pinch rule mistakes a body that walks onto the roof slab for one that walks into the closing void under it. The rule gets one more exemption, so a bounded tunnel under a hill is walkable ground on top, here and on every later map.

## Scope

- In: `pinchDepth` returns 0 where the body's lowest point is on the upper side of the slab that closes the void, so bodies and rolling rounds pass over it.
- Out: any map change. Any change to `clipPinch`, `bearingFace`, `classifyVolumeContact` or the region sweeps.
- Out: rabbit_hole. The backlog's "dark patches ... BLOCKING physically" was not reproduced on the current bake (see "Probe"); it stays with the developer until a position is known.
- Out: the gap beside the SW building (`PLAN-tutorial-belt`).

## Current state

- `src/unbound/physics/volume_contact.cpp:88-102` `pinchDepth(map, floor_layer, x, y, body_height, bottom_z)`: raw depth `body_height - (h[floor_layer+1] - h[floor_layer])`; non-positive is returned as is; a positive depth becomes 0 only through `pairOpenOver` (line 30-52: no solid run at the column has layer `floor_layer + 1` as its lower bound, and the run holding the floor height tops out at or below `bottom_z + body_height`). Contract in `volume_contact.hpp:55-77`.
- Callers: `physics/body_contacts.cpp:224-246` (the bearing layer of the tick's start, start and end column, `start_feet.z` as bottom; `clipPinch` then stops the lateral motion) and `physics/projectile.cpp:458-460` (rounds on the ground).
- The tutorial map (`maps/tutorial_source/gen_tutorial.py` `layer_m`, `tunnel_roof`): layers 1 and 2 are a bounded pair inside the rectangle x -262..-246 m, y -18..206 m (region 37 of `tutorial.json`). On the border lines all three layers equal the terrain; one sample inside (x = -260 and -248) layer 0 is the tunnel floor (-1.5 m), layer 1 the ceiling (6 m), layer 2 the hill (about 33 m at y = 134 m).
- So in the 2 m cell inside each border, layer 0 dives from the hill surface to the floor and layer 1 to the ceiling, while layer 2 carries on as the surface. A body arriving from outside bears on layer 0. At its end column the pair (0, 1) is under 2 m apart, the slab between layer 1 and layer 2 exists, `pairOpenOver` is false, and the positive depth blocks it, although its feet are on layer 2, above the slab.
- Tests that pin the rule: `src/unbound/physics/volume_contact_test.cc` (`VolumeContactPinch.*`, line 464-600, and `VolumeContactProperty.ARoundIsPinchedByItsOwnExtentNotTheCapsules`), `src/unbound/physics/layer_pair_bounded_test.cc` (`LayerPairBoundedPinch.*`, `LayerPairBoundedSmoke.*`).
- Issues: none covers this. `docs/issues/nit-26-11-10-00-layer-pair-bounded-leftovers.md` is linked at `volume_sample.cpp:359` and is not touched.

## Probe

`generated/probe/roof-walk-1/` (`output.txt`, `probe.patch`), BASE `81ab2ed8b91c7c4c5baad9c6c2018419ed3b445a`. The rule of "Design" was applied verbatim (no compile fixes) and walks were run with `scene_trace` through the real `stepWorld`.

- Sanity, unpatched main binary: a medium suit from (-268, 135) m walking east stands at x = -262.000 m after 6 s (the reported wall); a control walk far from the tunnel ends at (-119.059, 102.510, 21.934) m after 10 s. Patched: the control walk is identical to the millimetre.
- Tutorial, patched: 12 crossings of the roof (west to east and east to west at y = 150, 135, 120, 110, 100, 60 m) with the medium suit, and 3 each with light and heavy, all pass; none stalls except at the map edge x = -270 m.
- Tests, patched: `bazel test` over `//src/unbound/physics/...`, `//src/unbound/world/...`, `//src/unbound/tutorial/...`, `//tools/course_dims/...`, `//tests/render_sim/...`: 154 of 154 pass. `kernel_identity_test` passes, so both kernel hashes are unchanged.
- rabbit_hole: eight walks over the central hill, cavern and tunnel roofs give identical tracks with and without the patch and none stalls. The suit climbs the steep hill slowly and slides sideways, which is terrain, not a wall. The backlog's rabbit_hole block is therefore not explained by this defect.

## Design

- One module, `src/unbound/physics`: `volume_contact.cpp` and the Doxygen of `pinchDepth` in `volume_contact.hpp`. No new file, no dependency edge, no thread, config, wire or map-format change.
- New zero case of `pinchDepth`, checked after `pairOpenOver` and only for a positive raw depth: at this column the solid run whose lower bound is layer `floor_layer + 1` has a finite top, and `bottom_z_mm` is at or above the middle of that run. The middle is the line `bearingFace` already uses (`world/volume_sample.hpp`, "least-penetration direction"): from there up a body is resolved onto the run's top, below it into the void. So the pinch blocks exactly the bodies the vertical resolve would put into the void.
- The implementation is the probe's function, in the anonymous namespace after `pairOpenOver`:

```cpp
bool bodyOverSlab(GameMap const& map, std::size_t floor_layer, MilliMeterF64 x_mm,
                  MilliMeterF64 y_mm, double bottom_mm) {
    auto const ceiling_index = static_cast<std::uint32_t>(floor_layer + 1);
    for (SolidInterval const& interval : solidIntervals(map, x_mm, y_mm)) {
        if (!interval.lower.has_value() || interval.lower->face.origin != FaceOrigin::k_layer ||
            interval.lower->face.index != ceiling_index) {
            continue;
        }
        if (!interval.upper.has_value()) return false;
        double const slab_bottom_mm = interval.lower->height_mm.numerical_value_in(mm);
        double const slab_top_mm = interval.upper->height_mm.numerical_value_in(mm);
        return bottom_mm >= 0.5 * (slab_bottom_mm + slab_top_mm);
    }
    return false;
}
```

  and in `pinchDepth`, after the `pairOpenOver` line: `if (bodyOverSlab(map, floor_layer, x_mm, y_mm, bottom_z_mm.numerical_value_in(mm))) return 0.0 * mm;`. Give it a Doxygen `\brief` (GUIDELINES: no inline comments).
- Numbers: the factor 0.5 is `bearingFace`'s own nearer-bound rule, not a tuning value.
- Determinism: a pure function of (map, query), like the rest of `pinchDepth`.

### Public API sketch

`src/unbound/physics/volume_contact.hpp`, `pinchDepth`: signature unchanged. Add to the `\detail` list of zero cases, after case (3):

```cpp
///   (4) the raw depth is positive, the solid interval of `solidIntervals` at this column whose
///   lower bound is layer `floor_layer + 1` has a finite top, and `bottom_z_mm` is at or above the
///   middle of that interval (`(lower + upper) / 2`): the body's lowest point is on the upper side
///   of the slab that closes the void, where bearingFace resolves it onto the slab's top, so it
///   passes over the void, not into it. Below the middle the positive depth is returned.
```

### Blast radius

- `volume_contact.hpp` is in `//src/unbound/physics:types`: 258 dependent targets; `volume_contact.cpp` in `//src/unbound/physics:sim`: 250 (`bazel query 'rdeps(//..., <target>)' | wc -l`). The header edit is comment-only and is step 1 on its own.
- Expected size: 2 files, 1 module, about 30 coder turns.

### Derived data

- Kernel identity hashes: unchanged in the probe; the coder confirms with `kernel_identity_test` and edits nothing there. If a hash does change (another plan landed in between), stop and report instead of re-pinning.
- Snapshot version, replays, baked maps, hold tables: untouched.
- STATUS "Simulation core and determinism", the `pinchDepth` sentence: the orchestrator adds the new exemption when the plan lands.

## Acceptance criteria

- `pinchDepth` returns 0 for a positive raw depth at a column where the slab above the void has a finite top and `bottom_z_mm` is at or above the slab's middle, and the unchanged positive depth where `bottom_z_mm` is below it.
- Every existing test of `//src/unbound/physics:volume_contact_test` and `:layer_pair_bounded_test` passes unchanged.
- `//src/unbound/physics:kernel_identity_test` passes with both constants unchanged.
- On the baked tutorial map a light, a medium and a heavy suit walking on the surface from x = -268 m to x = -240 m and back at y = 135 m cross the roof without their horizontal speed dropping under 1 m/s between the two border lines.
- `tools/run_tests.sh` passes.

## Test contract

`pinchDepth` (from the header's `\detail`; build maps with `testing/map_fixtures.hpp`):
- Classes for case (4), at a column with a positive raw depth and a slab `[b, t]` above the void: `bottom_z` at `t`; above `t`; inside the slab above its middle; inside the slab below its middle; under the slab in the void; a slab with no finite top (unbounded rock above).
- Boundaries: `bottom_z` one millimetre above and one below `(b + t) / 2` (heights in a fixture are whole millimetres; choose `b + t` even): 0 above and at the middle, the positive raw depth below.
- Unchanged cases stay as documented: no upper layer gives 0; a void taller than the body gives the negative raw depth; a merged or carved pair is free only within the body's reach; inside a bounded footprint a low ceiling pinches a body standing in the void.
- Smoke, through `stepWorld` on a fixture with a bounded pair whose floor layer dives inside the footprint under a slab that continues the outside surface (the tutorial's shape): a body walking from outside across the footprint and out the other side keeps moving and ends beyond it, for each suit; a body walking inside the void toward the closing wedge is still stopped (the existing `LayerPairBoundedSmoke` and `VolumeContactPinch.ClipLandsOnTheCrossing...` behaviour).
- Do not test: the factor as a named constant, `bodyOverSlab` (internal), exact stop positions, the tutorial map's coordinates.

## Playtest steps

P-MOV-27, tutorial map, each suit:
1. From the volcano's west flank at about (-266, 135) m walk and then ski east over the hill above the tunnel to x = -240 m, and back. Correct: no stop, no stutter at the two lines 8 m either side of the tunnel's axis. Wrong: a dead stop on open ground.
2. Inside the tunnel walk into both side walls and jump at the ceiling. Correct: walls and ceiling hold as before; nobody ends up inside the roof.
3. rabbit_hole: walk and ski over the central hill, across the cavern roof and the tunnel roofs, uphill and downhill. Report any spot that blocks with the minimap in the screenshot and the direction of travel (this is the open rabbit_hole report, not a regression check of this plan).

## Sequencing

1. `volume_contact.hpp`: case (4) in the Doxygen (comment-only, builds on its own).
2. `volume_contact.cpp`: `bodyOverSlab` and its call. `bazel test //src/unbound/physics:volume_contact_test //src/unbound/physics:layer_pair_bounded_test //src/unbound/physics:kernel_identity_test`.
3. `tools/run_tests.sh`.

Do not run in parallel with `PLAN-flag-team-zero` (it re-pins the kernel hashes; this plan must see them unchanged against whatever `main` holds). Independent of `PLAN-tutorial-belt`.

## Out of scope / follow-ups

- rabbit_hole dark patches (visual): after this lands, a scene-viewer shot of the hill decides whether a render plan is needed; `docs/issues/low-26-11-10-08-rabbit-hole-buried-layer-ghosts.md` is the nearest issue.
- rabbit_hole physical block: not reproduced; needs a position from the developer (playtest step 3).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
