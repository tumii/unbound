# PLAN-void-span-walls: a void z-span or layer-offset region is a wall only where rock stands outside it

Status: ready
Pair: high
Backlog source: docs/backlog/MAJOR2-structure-terrain-carve.md ("What already works" claims the sim composes "carve, then add inside"; probe terrain-carve-1 shows it does not for lateral contact); plan 1 of 4 (2: `PLAN-void-span-render.md`, 3: `PLAN-structure-carve-key.md`, 4: `PLAN-tutorial-sw-carve.md`)
Concept sources: none (no guidance CSV row covers map collision; no deviation or under-playtest file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A `k_void` region with extent `k_z_span` or `k_layer_offset` (an "open void" below) removes rock from a column, but its plan boundary acts as a wall over its whole z span, also in open air: a body inside cannot leave, and a body arriving from outside is shoved in.
After this plan such a boundary blocks only where rock stands outside it at the body's height. That is the precondition for a building that carves its site up to the open sky (plan 3).

## Scope

- In:
  - `nearestBoundaries` and `sweepBoundaries` (`world/volume_sample.cpp`): the open-void rule below.
  - Their Doxygen in `world/volume_sample.hpp` and `boundaryPushOuts`' in `physics/volume_contact.hpp`.
- Out (non-goals and follow-ups):
  - `k_layer_gap` voids (shafts) and every `k_solid` region: unchanged, bit for bit.
  - `solidIntervals`, `pointInSolidColumn`, `bearingFace`: unchanged.
  - Stepping up a lip: rock more than 2 mm above the feet at the boundary still blocks. A door needs terrain that meets its floor or lies below it.
  - The tolerant handling of a body on the outside rim of a shaft (`k_layer_gap`), which is also pulled in today: not touched.

## Current state

Read at `43dc807`.

- `world/volume_sample.cpp` `nearestBoundaries` (814): for every candidate region, a contact when the region's span at the nearest boundary point overlaps the cylinder's z range (closed). No test for rock.
- `sweepBoundaries` (1382): a region is in play when its span at the boundary points nearest the sweep's start, middle or end overlaps the cylinder's z range (1397-1402); then `signed0 = (solid == inside) ? distance : -distance` (1423), so a body outside a void counts as inside its rock.
- `physics/volume_contact.cpp` `boundaryPushOuts` (173) turns every `nearestBoundaries` contact nearer than the radius into a push along the contact normal; `physics/body_contacts.cpp:132` and `physics/projectile.cpp:423` call `sweepBoundaries`. These are the only callers (`grep -n 'nearestBoundaries\|sweepBoundaries' src/unbound/physics/*.cpp`).
- `solidWorkIntervals(map, x, y, samples, intervals)` (572) builds a column's merged intervals: layer parity, then every region containing the point in stored order.
- No shipped map has an open void: every `z_span` region is solid (tutorial, 37) and every `layer_offset` region is solid (`cave`, `cave_stress`, `testbed`: one each). So no shipped map changes behaviour.
- Probe terrain-carve-1 (`generated/probe/terrain-carve-1/`, BASE `43dc807`, sanity passed, no fixes), a flat floor at z = 0 with an 8 m x 8 m void z-span rectangle, light suit, through `GameServer::tick()`:

  | Span | Run | `x_end` | Without the region |
  |---|---|---|---|
  | 0 to 20 m (removes nothing) | walk in from x = -10 m | 3700 mm (shoved 668 mm in one tick, then held) | 39041 mm |
  | 0 to 20 m | walk out from the centre | 3700 mm | 49041 mm |
  | 0 to 20 m | fly out at 5 m, 8 m/s | 3462 mm | 9704 mm |
  | -3 to 20 m | fly over at 20 m/s | 2974 mm, in the pit | 14311 mm |

## Design

One module: `world` (`:volume_sample`), plus one Doxygen edit in `physics` (`:types`, `volume_contact.hpp`). No new target or dependency edge, no thread, config, wire or map-format change.

The rule, for a region with `sign == k_void` and `extent != k_layer_gap`:

1. A query whose plan centre is outside the region's footprint gets nothing from it: no contact in `nearestBoundaries`, not in play in `sweepBoundaries` (centre = the sweep's start).
2. At a boundary point, the region's wall is its span intersected with the column's solid intervals there computed WITHOUT this region (layer parity, then every other region in stored order). It acts on a cylinder only when one of those intervals overlaps both the span and the cylinder's z range over more than `k_wall_rock_overlap_mm`.
3. `nearestBoundaries` applies 2 at the nearest boundary point; `sweepBoundaries` at each of its three probe points (in play when any holds).

The implementation is this function of probe terrain-carve-2 (it passed there as written):

```cpp
constexpr double k_wall_rock_overlap_mm = 2.0;

bool isOpenVoid(Region const& r) {
    return r.sign == RegionSign::k_void && r.extent != RegionExtent::k_layer_gap;
}

bool voidWallActsOn(GameMap const& map, std::uint32_t region_id, double bx, double by,
                    ResolvedSpan const& span, double z_bottom, double z_top) {
    double const lo = std::max(z_bottom, span.z0_mm);
    double const hi = std::min(z_top, span.z1_mm);
    if (hi < lo) return false;
    thread_local std::vector<LayerSample> samples;
    thread_local std::vector<WorkInterval> intervals;
    solidWorkIntervals(map, bx, by, samples, intervals, region_id);
    for (WorkInterval const& iv : intervals) {
        if (std::min(hi, iv.hi_mm) - std::max(lo, iv.lo_mm) > k_wall_rock_overlap_mm) return true;
    }
    return false;
}
```

- `solidWorkIntervals` gains a last parameter `std::optional<std::uint32_t> skip_region = std::nullopt`; its region loop skips that id. Every existing caller keeps the default.
- `nearestBoundaries`, after the span-overlap test: `if (isOpenVoid(r) && (!boundary.inside || !voidWallActsOn(map, region_id, boundary.x_mm, boundary.y_mm, span, z_bottom, z_top))) continue;`
- `sweepBoundaries`: the probe loop's condition gains `&& (!isOpenVoid(r) || voidWallActsOn(map, region_id, near.x_mm, near.y_mm, span, z_bottom, z_top))`, and after `inside` is known: `if (isOpenVoid(r) && !inside) continue;`.

Numbers: `k_wall_rock_overlap_mm` = 2.0, an engineering choice, in `volume_sample.cpp`: authoritative z is a whole millimetre while a surface height is continuous, so a body standing on the ground beside the boundary overlaps the rock under it by a rounded fraction of a millimetre; 2 mm is the same margin `bearingFace` defaults to (`rest_tolerance_mm`).

Simulation invariants: the functions stay pure functions of (map, query); the `thread_local` scratch vectors hold no state between calls (cleared by `solidWorkIntervals`), as `pointInSolidColumn` already does.

### Public API sketch

`world/volume_sample.hpp`, appended to `nearestBoundaries`' `\detail`:

```cpp
///   A k_void region whose extent is k_z_span or k_layer_offset is a wall only where rock stands
///   outside it: it yields no contact for a cylinder whose axis lies outside its footprint, and
///   for one inside only when, at the closest boundary point, a solid interval of the column
///   built without this region (layer parity, then every other region in stored order) overlaps
///   both the region's span there and [z_bottom_mm, z_top_mm] over more than 2 mm of height. So
///   such a region whose span reaches far above the terrain has no face in open air, and a rim
///   of rock at most 2 mm above a body's feet does not hold it. k_layer_gap voids and k_solid
///   regions are not affected by this paragraph.
```

Appended to `sweepBoundaries`' `\detail`:

```cpp
///   A k_void region whose extent is k_z_span or k_layer_offset is skipped when the sweep's
///   start lies outside its footprint, and is in play only when at one of the three boundary
///   points the rock test of nearestBoundaries holds for the cylinder's z span (rock of the
///   column without this region overlapping the region's span and the cylinder by more than
///   2 mm). A body inside such a region therefore leaves it freely wherever no rock stands
///   outside at its height, and is stopped by the rock where there is some.
```

`physics/volume_contact.hpp`, appended to `boundaryPushOuts`' `\detail`:

```cpp
///   A void z-span or layer-offset region pushes only a body whose axis is inside its footprint
///   and only where rock stands outside it at the body's height (see nearestBoundaries); a body
///   standing outside it on the terrain is never pushed by it.
```

### Blast radius

| Header | Target | Dependents (of 1316) |
|---|---|---|
| `world/volume_sample.hpp` (Doxygen only) | `//src/unbound/world:volume_sample` | 357 |
| `physics/volume_contact.hpp` (Doxygen only) | `//src/unbound/physics:types` | 256 |

Both header edits are comments only and go into one commit, step 2, after the `.cpp` change. Expected size: 3 files, 2 modules, about 40 coder turns. `Pair: high` because it changes what the simulation does at a map boundary.

### Derived data

- Kernel identity hashes: unchanged. Probe terrain-carve-2 ran `//src/unbound/physics:kernel_identity_test` and `:replay_test` with the rule applied: both passed (their maps have no open void). If either hash moves in the coder's tree, something other than this rule changed; stop and report.
- Snapshot version, replays, baked maps, STATUS version block: untouched.
- Existing test pinning the old behaviour (probe terrain-carve-2, the only failure of `//src/unbound/world/... //src/unbound/physics/... //src/unbound/tutorial/... //tools/course_dims/...`, 139 of 140 passed): `VolumeSampleRegion.ZeroRadiusCircleOnlyCarvesItsExactCenter` (`world/volume_sample_test.cc:1034`) expects one `nearestBoundaries` contact for a cylinder beside a zero-radius void circle. Under the rule the cylinder's axis is outside the footprint, so there is none. The tester changes that expectation; the coder names the case in the hand-off and leaves it failing.

Probe terrain-carve-2 (`generated/probe/terrain-carve-2/`, BASE `43dc807`, sanity passed, no fixes), same floor and rectangle, the rule applied:

| Case | Run | Light | Heavy | Reference |
|---|---|---|---|---|
| span 0 to 20 m | walk in, walk out, fly out, fly over | equal to no region in `x_end`, `z_end`, grounded, largest step | equal | no region |
| pit -3 to 20 m | fly out at 5 m, fly over at 9 m | equal to no region | equal | no region |
| pit -3 to 20 m and -3 to 0 m | walk in | ends in the pit at x 3700, largest step 87 mm | x 3300, largest step 487 mm | pit wall minus the radius |
| ramp 0.25 rising to +x, span 0 to 20 m | walk in from downhill | stops at x 3700, z 0 (the buried uphill wall) | x 3300 | |
| ramp, same | fly over at 9 m | equal to the ramp without the region | equal | ramp without region |

## Acceptance criteria

- On a flat floor with an open void whose span starts at the floor's height and ends far above it, a body walking through the footprint, starting inside it and walking out, and crossing its boundary in the air moves exactly as on the floor without the region (every tick's position equal), for the light, medium and heavy suit.
- A body inside a pit cut by an open void is stopped at the pit's wall minus its radius whatever the void's top height (0 m and 20 m above the rim give the same end position), for each suit.
- A body flying out of or over such a pit above the rim lands where it lands without the region, for each suit.
- `nearestBoundaries` and `sweepBoundaries` return the same results as before for every `k_layer_gap` and every `k_solid` region (all existing tests on those pass unchanged).
- `//src/unbound/physics:kernel_identity_test` and `:replay_test` pass with the hashes in `docs/STATUS.md` unchanged.
- `tools/run_tests.sh` passes except the one case named under Derived data until the tester has adapted it; the merge gate scripts pass.

## Test contract

- `nearestBoundaries`, open void (z-span and layer-offset, circle, wall and polygon shapes):
  - axis outside the footprint: no contact, at any height;
  - axis inside, rock outside overlapping the cylinder by more than 2 mm: one contact with the documented sign and normal (as for a shaft);
  - axis inside, cylinder entirely above the rock outside: none;
  - boundary: rock top 1 mm above the cylinder's bottom (none), 3 mm above (contact); these are double heights, one unit either side of 2 mm;
  - rock outside provided by a `k_solid` region listed after the void, and removed by another void: the test uses the column without the tested region only.
- `sweepBoundaries`: the same classes for a sweep starting inside and ending outside; a sweep starting outside is never hit by an open void; a sweep along a boundary whose outside rock varies (rock only near the end) is hit.
- Unchanged classes, asserted against the pre-existing expectations: a `k_layer_gap` void, a `k_solid` z-span and layer-offset region.
- Smoke: the acceptance scenarios through `tools/course_dims` `runScripted` (real `GameServer::tick()`), comparing against the run on the map without the region, for each suit.
- Must not be tested: the 2 mm constant beyond the two boundary cases above, per-tick positions other than equality with the reference run, the number of solid-interval evaluations, the scratch buffers.

## Playtest steps

None here; a human sees this first on `carve_slope` (plan 3, its walk-in step).

## Sequencing

1. `world/volume_sample.cpp`: `skip_region`, `isOpenVoid`, `voidWallActsOn`, the two call sites. Builds; one named test case fails by design.
2. `world/volume_sample.hpp` and `physics/volume_contact.hpp`: the Doxygen above. Comment-only, one commit.

Cannot run in parallel with `PLAN-void-span-render.md` (same `.cpp` and hub header); that plan follows this one.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief` (existing), and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] The manoeuvre premise carries probe results (terrain-carve-1 and -2, paths and BASE above) with passed sanity lines; derived data is listed.
- [x] No playtest step; issue IDs: none named; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants hold (pure, fixed-point state untouched, no time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established: the medium suit was not in the probes (light and heavy were; the rule has no suit-dependent term other than the radius and height the caller passes).