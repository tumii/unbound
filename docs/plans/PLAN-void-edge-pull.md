# PLAN-void-edge-pull: a void region never pulls in a body standing outside it

Status: ready
Pair: normal
Backlog source: docs/backlog/rabbit-hole-iteration-3.md item 2: "fix stepping here (screenshot_20261118_194836.png) (at the edge of the entry) unnaturally pulling you down on the lower floor". The developer placed it in planning: on the grass beside a main-tunnel mouth, at its side edge.
Concept sources: none (collision rule; no guidance row)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A suit standing or walking on the ground beside a tunnel mouth (a `k_void` `k_layer_gap` region) is pulled sideways into the mouth and drops to its floor while its centre is still on the grass. It should behave like any ledge: it stays up until its centre crosses the edge. Open voids (`k_z_span`, `k_layer_offset`, the skate pits) already follow this rule. This plan extends it to every void region.

## Scope

- In: `nearestBoundaries` yields no contact for any `k_void` region whose footprint does not contain the cylinder's axis. This covers mouths, shafts and every other `k_layer_gap` void on every map. The Doxygen of `nearestBoundaries` and `boundaryPushOuts` says so.
- Out: the geometry of the Rabbit Hole mouths (their side drop stays; PLAN-rabbit-hole-iteration-3 owns the map). `sweepBoundaries`, the open-void rock test, and solid regions all stay unchanged.

## Current state

- `src/unbound/world/volume_sample.cpp` `nearestBoundaries` (line ~843): `isOpenVoid(r)` (line ~812, true for a `k_void` region whose extent is not `k_layer_gap`) skips a boundary when `!boundary.inside` or when `voidWallActsOn` fails. A `k_layer_gap` void has neither skip. A body outside it whose cylinder reaches the span `[L1, L2]` at the closest boundary point therefore gets a contact with `sign_factor = -1`: the normal points into the void and the signed distance is positive (a penetration). `boundaryPushOuts` (`src/unbound/physics/volume_contact.hpp`, doc line ~125) turns it into a push into the void.
- On Rabbit Hole's main-mouth bank the grass (layer 2) rises toward the edge (about 9 cm per metre at x = 85 m: layer 2 is 2410 mm at y = 5.1 m and 2392 mm at y = 5.3 m, probe rabbit-edge-1). A body whose footprint overhangs the edge therefore always reaches the span.
- Probe rabbit-edge-1 (`generated/probe/rabbit-edge-1/`, BASE 309690f): every suit stood still for 3 s, and walked along the edge toward the hood, on the bank beside the main +x mouth at x = 80 to 95 m.
  - Light (radius 300 mm): fell from y0 = 5.1 m.
  - Medium (500 mm): fell from y0 = 5.3 m at x = 85, 90, 95 m.
  - Heavy (700 mm): fell from y0 = 5.5 m. It held at 6.0 m.
  - Each fall ended on the mouth floor (layer 0) about 1 to 1.7 m inside the edge. Walks at y0 = 5.3 m (medium, heavy) and 5.5 m (heavy) fell at x of about 96.7 m.
  - Bodies 10 m from the edge never moved (sanity).
- `src/unbound/world/volume_sample.hpp` `nearestBoundaries` Doxygen (line ~204) states the axis rule for `k_z_span` / `k_layer_offset` voids only and ends "k_layer_gap voids and k_solid regions are not affected by this paragraph".
- `src/unbound/world/volume_sample_test.cc` `VolumeSampleBoundary.OutsideShaftNormalPointsOutwardAndPenetrationIsPositive` (line ~429) pins today's behaviour: a cylinder in the slab rock 200 mm outside a shaft's rim gets one contact with an inward normal and a positive distance. This plan reverses that contract.

## Design

- One rule change in `nearestBoundaries`, measured in probe rabbit-edge-2 (`generated/probe/rabbit-edge-2/`, BASE 309690f, cumulative patch on rabbit-edge-1):

  ```cpp
  if (r.sign == RegionSign::k_void && !boundary.inside) continue;
  if (isOpenVoid(r) && !voidWallActsOn(map, region_id, boundary.x_mm, boundary.y_mm, span,
                                       z_bottom, z_top)) {
      continue;
  }
  ```

  The two lines replace the single `isOpenVoid(r) && (!boundary.inside || !voidWallActsOn(...))` test. For open voids the result is the same as today.
- Why it is right: a void region's boundary is the face its rock shows toward the void. A body on the rock side has no face between itself and the rock, so a push toward the void never separates it from anything. A body embedded in the rock is lifted by `bearingFace` (least penetration), as the `boundaryPushOuts` doc already says for embedded bodies.
- A body inside a `k_layer_gap` void's footprint (inside a mouth or shaft) that overlaps the slab outside still gets the inward push, as today.
- Sim behaviour changes. The rabbit-edge-2 run of the whole world and physics suites (149 targets) passed `kernel_identity_test` unchanged. If it fails after merging with newer `main`, the coder updates `k_kernel_identity_hash` as the test's message says. No serialized field, snapshot or replay version changes.

### Public API sketch

```cpp
// src/unbound/world/volume_sample.hpp, nearestBoundaries: the paragraph on voids replaced by
/// A k_void region (any extent) yields no contact for a cylinder whose axis lies outside its
/// footprint: a body standing or embedded on the rock side of a void's boundary is never pushed
/// toward the void (an embedded one is lifted by bearingFace). A k_void region whose extent is
/// k_z_span or k_layer_offset is, besides, a wall for a cylinder inside only where rock stands
/// outside it: (the existing rock-test text from "There, a face is a solid interval ..." to
/// "... has no face in open air." unchanged). k_solid regions are not affected by this paragraph.
std::vector<BoundaryContact> nearestBoundaries(GameMap const& map,
                                               FootprintCylinder const& cylinder);

// src/unbound/physics/volume_contact.hpp, boundaryPushOuts: the last sentence becomes
///   A void region pushes only a body whose axis is inside its footprint; a void z-span or
///   layer-offset region pushes it only where rock stands outside it at the body's height (see
///   nearestBoundaries). A body standing outside a void region is never pushed by it.
std::vector<BoundaryPush> boundaryPushOuts(GameMap const& map, FootprintCylinder const& cylinder);
```

### Blast radius

| Header (doc only) | Target | rdeps |
|---|---|---|
| `src/unbound/world/volume_sample.hpp` | `//src/unbound/world:volume_sample` | 492 |
| `src/unbound/physics/volume_contact.hpp` | `//src/unbound/physics:types` | 288 |

The code change is in `volume_sample.cpp`. The headers get Doxygen only, but that still invalidates their dependents, so the whole plan is one small commit. Size: 3 files, 2 modules, about 20 coder turns.

### Derived data

- Kernel identity hash: unchanged in rabbit-edge-2. It is updated only if `kernel_identity_test` says so after the merge.
- Snapshot, replay and map formats: none.
- STATUS "The world is a solid volume" line (the void rule): the orchestrator rewrites it when the plan lands.

## Acceptance criteria

- `nearestBoundaries` holds the two-line rule above. The doc paragraphs read as in the sketch.
- On `maps/rabbit_hole.fpsmap`, beside the main +x mouth (x in {80, 85, 90, 95} m), a body of every suit standing still 3 s with its centre 100 mm or more outside the mouth's edge (y0 >= 5.1 m) ends where it started (|dy| <= 50 mm, z on layer 2 within 100 mm). Probe rabbit-edge-2 measured dy = 0 for all 72 cases.
- A body walking along that edge toward the hood (facing -x, from x = 99 m to 72 m) at y0 in {5.3, 5.5, 6.0, 7.0} m never goes below y = 5.0 m, for every suit (rabbit-edge-2: min_y = y0 in all 12 runs).
- The existing walks into the mouths still pass: `EverySuitEntersTheMainTrenchMouthNearItsCorners`, `EverySuitEntersACrossTrenchMouthNearItsCorner`, the shaft drop (`//src/unbound/physics:rabbit_hole_map_test`).
- `tools/run_tests.sh` is green, and the three merge-gate scripts pass.

## Test contract

- `nearestBoundaries` on the `flatSlabWithShaft` fixture of `volume_sample_test.cc`:
  - axis outside the shaft, cylinder reaching the rim, z in the slab: no contact. This replaces `OutsideShaftNormalPointsOutwardAndPenetrationIsPositive`; the tester renames it to say so.
  - axis inside the shaft, cylinder overlapping the rim at slab height: one contact, normal toward the axis, positive penetration (unchanged).
  - axis exactly on the rim (`boundary.inside` true on the boundary per the shape test): unchanged behaviour. Pin it only if the existing tests already do.
- `k_z_span` voids: the existing open-void tests stay as they are (the contract is unchanged).
- `k_solid` regions: a body outside a solid region overlapping it is still pushed out (existing tests).
- Real map: the rabbit_hole stand and walk cases of the acceptance criteria, for all three suits. Use relations (stays within 50 mm of its start, never below the edge line y = 5 m), not the probe's exact heights.
- Smoke: a medium suit walking along the main mouth's edge through `stepWorld` (as `SmokeMediumSuitWalksTheMainTunnelThroughStepWorld` does) ends on layer 2 beside the mouth.
- Do not test: the probe's exact layer heights, or tick counts.

## Playtest steps

P-MOV-32 (rabbit_hole, any suit, default settings):
1. Walk along the grass beside the brown main-tunnel mouth (x of about 80 to 100 m), close to its side edge, then stand still with the feet half over the edge.
2. Correct: you stay on the grass until your centre is over the edge, then drop.
3. Wrong: you slide sideways and drop while clearly still standing on the grass.
4. Over-corrected: you hover over the opening, or you can't walk off the edge into the mouth.

## Sequencing

1. `volume_sample.cpp`, the rule, plus both Doxygen paragraphs, in one commit (the tree stays green: only the reversed shaft test changes, and the tester owns it).

It can run in parallel with PLAN-terrain-height-fade (disjoint files). PLAN-rabbit-hole-iteration-3 does not depend on it.

## Out of scope / follow-ups

- The mouth's side drop (0.5 m to 2.7 m from the bank to the mouth floor along x = 80 to 95 m) is the geometry ISSUE 26-11-18-04 (a) describes. It stays.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (unchanged).
- [x] Every number has a source (rabbit-edge-1 and rabbit-edge-2, BASE 309690f).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] The manoeuvre premise carries a probe result with passed sanity lines (rabbit-edge-2: stand rows at 10 m unchanged, z0 3442 mm as in round 1).
- [x] P-MOV-32 is the next free ID; no issue IDs named except 26-11-18-04 (exists); no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; one small commit; under the size limit.
- [x] Simulation invariants hold (pure, deterministic; fixed point untouched).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
