# PLAN-pinch-coincident-layers: a layer pair that encloses nothing does not pinch

Status: ready
Pair: normal
Backlog source: docs/backlog/new-map-rabbit-hole.md (tunnel entrances "gently sloping down from the central hill sides"); closes ISSUE 26-10-27-02
Concept sources: none (engine rule; no guidance row covers layer contact)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A tunnel that opens onto a hillside needs its floor (layer k) to rise to the surface through a trench whose slab a void region carves away, and then to meet ground where layers k and k+1 lie merged. Today `pinchDepth` reads only the raw gap between layer k and layer k+1, so the merged pair reads as a zero-height void and blocks every body and round at the mouth (ISSUE 26-10-27-02). This plan keeps the pinch exactly where a converging cavern really encloses a body and drops it where the pair encloses nothing. It is part 2 of three for the Rabbit Hole map; part 3 builds six such mouths.

## Scope

- In: `pinchDepth` takes the body's lowest point (`bottom_z_mm`) and returns 0 at a column where layer k+1 bounds no void from below (a region carved it, or it merged into the rock under it) and the solid run holding layer k's height tops out within one body height above that bottom point ("rule Z").
- In: both callers pass that bottom point: agents their start-of-tick feet z, rounds their start-of-tick centre z minus radius.
- In: ISSUE 26-10-27-02 closed (file deleted, the code link at `body_contacts.cpp:222` removed).
- Out: the tutorial map's existing workaround (`near_hole` pocket and hole rows in `maps/tutorial_source/gen_tutorial.py`) stays as it is. `clipPinch`, the classification, the ceiling and ground clamps and every other contact step are unchanged.

## Current state

- `src/unbound/physics/volume_contact.hpp:64` declares `pinchDepth(map, floor_layer, x_mm, y_mm, body_height)`. `volume_contact.cpp:60-70` returns `body_height - (h[k+1] - h[k])` from `layerSurfaceAt`, or 0 when there is no layer k+1 or a height is non-finite. `clipPinch` (`:72-79`) blocks when the end depth exceeds `max(start_depth, 0)`.
- Callers: `src/unbound/physics/body_contacts.cpp:221-227` (agents, `start_feet`, `volume.heightMm()`, only while the start face is a layer face, carrying the `ISSUE 26-10-27-02` link) and `src/unbound/physics/projectile.cpp:455-459` (rounds, `prev_pos`, `body_height = radius * 2.0`).
- `solidIntervals` (`src/unbound/world/volume_sample.hpp`) merges touching runs and drops their interior bounds. Each `IntervalBound` carries a `FaceId` with `origin` (`k_layer` or `k_region`) and `index`. A void region subtracts its span, so a carved slab leaves no lower bound from layer k+1 there.
- Existing pins: `volume_contact_test.cc` `VolumeContactPinch.DepthIsBodyHeightLessTheVoidAndZeroWhereNothingClosesIt` (five `pinchDepth` calls), `VolumeContactProperty.AConvergingCavernEnclosesAndNeverLiftsAtAnySpeed`, `ABodyAlreadyInATooTightColumnIsHeldNotFlung`, `EveryProjectileKindIsEnclosedByAConvergingCavern` (fixture `convergingGap`, two layers).
- ISSUE file: `docs/issues/low-26-10-27-02-pinch-depth-coincident-layers.md`. Its "Done when" reads: "a coincident upper layer does not block a body or round above it, with a test."

## Design

All changes are in `//src/unbound/physics` (no new file, no new dependency edge; `physics:types` already depends on `//src/unbound/world`).

The rule is the probe's function `pinchDepth` plus a private helper in `volume_contact.cpp`'s anonymous namespace (`generated/probe/pinch-mouth-1/probe.patch`, BASE `d9ba48a4`):

```cpp
// Whether layer floor_layer + 1 bounds no void from below at this column (carved or merged), and
// the solid run holding floor_mm tops out at or below reach_mm.
bool pairOpenOver(GameMap const& map, std::size_t floor_layer, MilliMeterF64 x_mm,
                  MilliMeterF64 y_mm, double floor_mm, double reach_mm) {
    auto const ceiling_index = static_cast<std::uint32_t>(floor_layer + 1);
    std::vector<SolidInterval> const intervals = solidIntervals(map, x_mm, y_mm);
    for (SolidInterval const& interval : intervals) {
        if (interval.lower.has_value() && interval.lower->face.origin == FaceOrigin::k_layer &&
            interval.lower->face.index == ceiling_index) {
            return false;
        }
    }
    for (SolidInterval const& interval : intervals) {
        double const bottom = interval.lower.has_value()
                                  ? interval.lower->height_mm.numerical_value_in(mm)
                                  : -std::numeric_limits<double>::infinity();
        double const top = interval.upper.has_value()
                               ? interval.upper->height_mm.numerical_value_in(mm)
                               : std::numeric_limits<double>::infinity();
        if (floor_mm >= bottom - k_ground_epsilon_mm && floor_mm <= top + k_ground_epsilon_mm) {
            return top <= reach_mm;
        }
    }
    return false;
}

MilliMeterF64 pinchDepth(GameMap const& map, std::size_t floor_layer, MilliMeterF64 x_mm,
                         MilliMeterF64 y_mm, MilliMeterF64 body_height, MilliMeterF64 bottom_z_mm) {
    std::size_t const ceiling_layer = floor_layer + 1;
    if (ceiling_layer >= map.layers.size()) return 0.0 * mm;
    double const floor_mm =
        layerSurfaceAt(map, floor_layer, x_mm, y_mm).height_mm.numerical_value_in(mm);
    double const ceiling_mm =
        layerSurfaceAt(map, ceiling_layer, x_mm, y_mm).height_mm.numerical_value_in(mm);
    if (!std::isfinite(floor_mm) || !std::isfinite(ceiling_mm)) return 0.0 * mm;
    MilliMeterF64 const depth = body_height - (ceiling_mm - floor_mm) * mm;
    if (depth <= 0.0 * mm) return depth;
    double const reach_mm = (bottom_z_mm + body_height).numerical_value_in(mm);
    if (pairOpenOver(map, floor_layer, x_mm, y_mm, floor_mm, reach_mm)) return 0.0 * mm;
    return depth;
}
```

Why each case comes out right:
- A converging cavern (`convergingGap`, the cave rim): layer k+1 still bounds the void above the body. Past the crossing the run holding layer k is rock that rises far above the body, or is unbounded. Not exempt, unchanged.
- Tunnel side walls built from converging layers: the ceiling layer bounds the void. Unchanged.
- Under a shaft, or in a trench that a `k_layer_gap` void region (`base_layer` k+1) carves: no lower bound from k+1, and the run holding k is `(-inf, h_k]`. Exempt.
- Ground where k and k+1 are merged (coincident, or buried under layer k+2 by less than one body height): no lower bound from k+1, and the merged run tops out at layer k+2 within reach. Exempt.
- `solidIntervals` runs only when the raw depth is positive, so open columns pay nothing extra. Pure function of (map, query); determinism holds.

Callers:
- `body_contacts.cpp`: `pinchDepth(map, start_face->index, start_feet.x, start_feet.y, volume.heightMm(), start_feet.z)` and the same with `new_pos.x, new_pos.y` (the start-of-tick feet z for both, the z the classification below also uses). Delete the `// ISSUE 26-10-27-02 ...` line.
- `projectile.cpp`: the last argument of both calls is `prev_pos.z - radius`.
- Rewrite the comment block above the agent call (`body_contacts.cpp:209-219`) so it says what the pinch skips: a pair whose upper layer is carved by a region or merged into the rock under it, with that rock topping out within the body's height. Do not add history.

### Public API sketch

```cpp
/// \brief How much taller a body of `body_height`, whose lowest point is at `bottom_z_mm`, is than
///   the void between layer `floor_layer` and the layer directly above it at one column. Positive
///   means the body does not fit there and the column blocks it laterally.
/// \detail Read from the two layers' own heights (`body_height - (h[k+1] - h[k])`), so it stays
///   continuous past the column where the two faces cross. Exactly zero in each of three cases:
///   (1) there is no layer `floor_layer + 1`, or either height is non-finite (a hole);
///   (2) the raw depth is not positive (the body fits; the negative raw depth is returned, not 0);
///   (3) the raw depth is positive, but at this column `solidIntervals` holds no interval whose
///   lower bound is layer `floor_layer + 1` (a void region carved it, or it merged into the rock
///   below), AND the solid interval holding layer `floor_layer`'s height (within
///   `k_ground_epsilon_mm`) has a finite top at or below `bottom_z_mm + body_height`. Such a pair
///   encloses nothing the body could be in.
///   Otherwise the positive raw depth. Pure.
/// \pre `body_height > 0`.
[[nodiscard]] MilliMeterF64 pinchDepth(GameMap const& map, std::size_t floor_layer,
                                       MilliMeterF64 x_mm, MilliMeterF64 y_mm,
                                       MilliMeterF64 body_height, MilliMeterF64 bottom_z_mm);
```

`resolveBodyContacts` and `stepProjectile` keep their signatures; their Doxygen keeps listing "the pinch" as a step.

### Blast radius

- `src/unbound/physics/volume_contact.hpp` is in `//src/unbound/physics:types`: 249 of 1263 targets depend on it (`bazel query 'rdeps(//..., //src/unbound/physics:types)' | wc -l`). It is a signature change with two callers, both inside the package, so it is one step.
- Size: 4 changed source files (`volume_contact.hpp`, `volume_contact.cpp`, `body_contacts.cpp`, `projectile.cpp`), one issue file deleted, one module, about 25 coder turns.

### Derived data

- No serialized field, snapshot version, replay format or baked map changes. Replays store states, so none are invalidated.
- Behaviour changes only at columns where the raw pair depth is positive and case (3) holds. Among the shipped maps that means the cave and testbed shaft columns (already open to the sky above) and the tutorial's buried pair (its bodies bear layer 2 there and never reach the pinch). Probe pinch-mouth-1 ran the physics, world and tutorial suites: 124 of 124 pass.

## Acceptance criteria

- `pinchDepth` has the six-parameter signature and Doxygen above; `volume_contact.cpp` implements cases (1) to (3) as specified.
- `body_contacts.cpp` passes `start_feet.z`, and `projectile.cpp` passes `prev_pos.z - radius`, to both of their calls.
- `docs/issues/low-26-10-27-02-pinch-depth-coincident-layers.md` is deleted, and `grep -rn '26-10-27-02' src` finds nothing.
- The existing `VolumeContactProperty` enclosure tests on `convergingGap` pass unchanged (bodies and every round kind are still enclosed).
- `tools/run_tests.sh` passes.

## Test contract

`pinchDepth(map, k, x, y, body_height, bottom_z)` (header `src/unbound/physics/volume_contact.hpp`):
- No layer k+1, or a single-layer map: exactly 0 for any bottom_z.
- A void column (raw gap greater than body_height): negative, equal to `body_height - gap`.
- A converging pair whose upper layer bounds the void (the `convergingGap` fixture east of the fit column): positive, unchanged by bottom_z.
- Merged pair under a top layer, where layers k and k+1 are coincident and layer k+2 lies d above them: 0 when `bottom_z + body_height >= h[k+2]` (bottom_z at h[k+2], one unit inside); `body_height` when bottom_z lies more than body_height below h[k+2] (one unit outside the reach). This is the probe's sanity relation: the raw apron depth equals the body height.
- A pair whose slab k+1..k+2 a `k_void`, `k_layer_gap` region with `base_layer` k+1 carves, with raw depth positive (raw layer k+1 below body height above layer k inside the footprint): 0 for bottom_z at layer k's height.
- Precondition violation `body_height <= 0`: undefined; do not test.

Behaviour through `step()` (the agent path) and `stepProjectile` (the round path), on a hand-built fixture shaped like the probe's `trenchMouth` (described here, not quoted): a tunnel whose floor ramps up into a trench cut by a `k_layer_gap` void region (`base_layer` 1), its floor meeting the outside surface at the mouth, where layers 0 and 1 lie merged a little under layer 2. Build the region polygon on grid lines.
- Each suit (light, medium, heavy) walking forward from inside the tunnel crosses the mouth and ends standing on the outside surface (z within tens of mm of it), never inside solid (`insideSolid` on the capsule centre).
- The same for each suit skiing out at speed.
- A round rolling or flying out of the trench along the floor is not stopped at the mouth.
- On `convergingGap` the existing enclosure properties still hold (they are the regression net).

Smoke: one agent walks out of the trench fixture through `step()` with `move_forward`, the path `stepWorld` runs every tick.

Do not test: `k_ground_epsilon_mm`'s value, the fixture's exact coordinates, travel fractions.

## Playtest steps

None of its own. The map plan's mouths (part 3) are where a human sees it. The tutorial's tunnel exits stay as they are: re-run its existing tunnel steps in `docs/PLAYTEST.md` if they are still open.

## Sequencing

1. `volume_contact.hpp/.cpp` (new signature, helper, rule) together with both call sites and the five existing test calls in `volume_contact_test.cc` (append `, 0.0 * mm`, the fixture floor), so the tree builds. Delete the issue file and its code link in the same commit. Shares no file with PLAN-merc-spawn-zones; may run in parallel with it.

## Out of scope / follow-ups

- Part 3: `PLAN-rabbit-hole-map` depends on this plan for its six tunnel mouths.
- Follow-up candidate (not filed): simplify the tutorial tunnel ends (the `near_hole` pocket) now that a merged pair no longer pinches; also see ISSUE 26-10-11-14.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Probe pinch-mouth-1 (`generated/probe/pinch-mouth-1/`, BASE d9ba48a4), no compile fixes. Sanity passed: unpatched, light walk-out stops at x = 500 mm, short of the 2000 mm mouth; patched, the raw apron depth equals the body height (1800/2000/2200 mm). Patched, every suit walks and skis out to x = 8000 mm with 0 buried ticks; 124/124 physics, world and tutorial tests pass.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure function of map and query; no state, no time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
