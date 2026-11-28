# PLAN-deploy-drop: a mine or turret placed in flight lands on the floor below

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-11-25.md ("mines (and I think also turrets) hover when placed in flight (should fall to the ground), here's a land mine: screenshot_20261126_000038")
Concept sources: none (`guidance/` has no deployable placement row).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A ground mine, protector turret or marker turret placed while the placer flies more than about 3 m above the ground now sits on the floor below the placement spot, not in the air at the placer's feet height. The finding is a correctness bug: a hanging mine is out of reach of anyone walking, and a hanging turret is not what the arm item promises.

## Scope

- In:
  - `deployPlacement`: when the existing 4 m downward cast finds no ground, the centre goes to the highest floor below the spot instead: terrain, regions and structures, found analytically.
- Out:
  - A visible fall (the deployable moving down over time). That needs a live centre and velocity in `DeployableState`, a snapshot bump and both renderers; it is a follow-up for the developer (see "For the orchestrator").
  - Thrown hover mines (`mineFromProjectile`): they hover by design.
  - Placement reach, aim and the blocked rule (`placementBlocked`): unchanged.
  - Every placement whose 4 m cast hits: bit-identical to today.

## Current state (code at `250348b`)

- `src/unbound/physics/deployable_step.cpp:152` `deployPlacement`:
  - Horizontal spot = feet + aim direction x reach, reach clamped to [suit radius + half extent + `k_deploy_clearance_mm`, `k_deploy_reach_max_mm`].
  - `clearanceAlong(map, {spot, feet_z + k_deploy_probe_up_mm}, -z, k_deploy_probe_range_mm, k_deploy_probe_step_mm, 0)` with up 1000 mm, range 4000 mm, step 50 mm (`physics/constants.hpp:105-114`).
  - `ground_z = hit && distance > 0 ? start_z - distance : feet_z`, and the centre z is `ground_z + half_extents.z`.
  - So a placer whose feet are more than 3000 mm above the floor under the spot (4000 cast - 1000 start offset) gets a centre at its own feet height plus half the kind's height. That is the hovering land mine.
- The only caller is `placementLaunchBasis` (`physics/action_gate.cpp:264`). Mines, protector and marker turrets all go through it; boxes don't.
- `src/unbound/world/floor_under.hpp` `floorUnder(map, x, y, z)`: the upper bound of the highest solid run of the column that begins at or below z (terrain layers and regions; no structures). Already a dependency of `//src/unbound/physics:sim` (`ski_field.cpp:59`).
- `src/unbound/world/structure_section.hpp` `structureColumnSpan(s, x, y)`: the z interval where the vertical line lies inside a structure, nullopt when it misses. `//src/unbound/world:structure_section` is not yet a direct dep of `physics:sim`. The edge physics -> world is allowed (`scripts/dependency_rules.txt:72`).
- `GameMap::structures` (`world/map_data.hpp:112`).

## Design

In `deployable_step.cpp`, a file-local helper in the anonymous namespace:

```cpp
std::optional<double> floorBelowMm(GameMap const& map, double x_mm, double y_mm, double z_mm);
```

It returns the highest of:
- `floorUnder(map, x, y, z)->height_mm`, when that has a value;
- every `structureColumnSpan(s, x, y)->top_mm` with `bottom_mm <= z_mm` and `top_mm <= z_mm`, over `map.structures`. A span that reaches above `z_mm` is skipped: an overhang over the spot, or a probe start inside a structure, which the cast already handles.

It returns nullopt when neither gives a value.

`deployPlacement`:

```
hit.hit && hit.distance_mm > 0  -> start_z - distance           (today)
hit.hit && hit.distance_mm == 0 -> feet_z                        (today: start inside solid)
!hit.hit                        -> floorBelowMm(map, spot_x, spot_y, start_z).value_or(feet_z)
```

- Add `//src/unbound/world:structure_section` to `physics:sim`'s deps. That is a new direct edge inside the allowed physics -> world direction; confirm with `scripts/dependency-graph.sh --check`.
- Rewrite `deployPlacement`'s Doxygen as below.
- Determinism: the helper is pure double arithmetic over map data and runs inside `stepWorld` like the cast it extends (`-ffp-contract=off` holds). No state, wire or snapshot change.
- Cost: one `floorUnder` column read plus one span test per structure, once per placement. That is cheaper than the 80-sample cast it follows.

### Public API sketch

```cpp
/// \brief Where the arm puts a placed deployable of `kind`: along the horizontal aim from the
///   placer's capsule centre (`aim_target`, else `view_yaw` when the aim has no horizontal
///   part), at a reach clamped to [suit radius + half extent + k_deploy_clearance_mm,
///   k_deploy_reach_max_mm], on the ground below that spot; the returned centre sits half the
///   kind's height above that ground.
/// \detail The ground is found by a downward clearanceAlong cast from k_deploy_probe_up_mm above
///   the placer's feet (range k_deploy_probe_range_mm, step k_deploy_probe_step_mm): its first
///   solid sample is the ground. A start sample that is already solid (the spot is inside a wall
///   or structure) places it at the placer's own feet height. When the cast meets nothing (the
///   placer flies higher above the floor than the cast reaches), the ground is the highest floor
///   below the cast's start at the spot: the top of the highest solid run of the column that
///   begins at or below the start height (floorUnder: terrain layers and regions), or the top of
///   a structure the vertical line through the spot passes, whose whole span at that line lies
///   at or below the start height, whichever is higher. Nothing below either (no layer, no
///   structure under the spot) places it at the placer's own feet height. Deployables are not
///   ground (map solids only). Pure; int-mm result.
[[nodiscard]] Vec3Point<ExactLength> deployPlacement(PlayerState const& placer,
                                                     Vec3Point<ExactLength> aim_target,
                                                     std::uint16_t view_yaw, GameMap const& map,
                                                     DeployableKind kind);
```

The two `\todo ISSUE` lines on it stay.

### Blast radius

| Header | Target | rdeps (of 1645) |
|---|---|---|
| `src/unbound/physics/deployable_step.hpp` (Doxygen only) | `//src/unbound/physics:sim` | 298 |

2 files plus one BUILD line, 1 module. About 20 coder turns.

### Derived data

- Kernel identity hash (`physics/kernel_identity_test.cc`): changes only if its scenario places a deployable with no ground within the cast. Run it. If it fails, the step rewrites `k_kernel_identity_hash` (and `k_ski_lock_identity_hash` if that one fails) in the same commit. STATUS's version block is the orchestrator's.
- Snapshot version, replay format, baked maps: unchanged.

## Acceptance criteria

1. On a flat map, a mine placed with the placer's feet 20 m above the ground has its centre z = ground height + the mine's half height, to the mm (test). The same holds for a protector and a marker turret (each with its own half height).
2. A placement with the feet 1 m above the ground (inside the cast) gives the same centre as before this plan (test against the cast rule).
3. With a structure (box) under the spot and the placer above its top, out of cast range, the centre sits on the box top. With the box overhead (its span above the start), the centre sits on the terrain below (test).
4. A start inside solid still gives feet height (existing behaviour, test kept).
5. `scripts/dependency-graph.sh --check` and the other merge gates pass.

## Test contract

`deployPlacement`:
- Classes:
  - ground within the cast (unchanged);
  - ground beyond the cast on terrain (flat, and a sloped layer: the floor at the spot, not under the feet);
  - a structure top below the start;
  - a structure overhead only;
  - a structure and terrain both below (the higher wins);
  - a region slab below (floorUnder's region top);
  - a cave: the start inside a cave under a slab (the cave floor, not the slab top);
  - start inside solid;
  - no layer and no structure (feet height).
- Boundary: feet exactly at the cast's reach (`k_deploy_probe_range_mm - k_deploy_probe_up_mm` above the floor) and 1 mm and one step beyond. Name the result by the rule, not by literals: the centre is on the floor in all three.
- Every kind except `k_box` (precondition of `placedDeployable`); compare to each kind's `deployableHalfExtents(kind).z`.
- Smoke: through `stepWorld`, an agent in flight (feet high above `flatGroundMap`) uses a ground-mine arm item. The new deployable's centre z = ground + half height, and after `k_mine_arm_delay_ns` a walking agent entering the capture radius sets it off.
- Do not test: the probe constants' values, cast step counts.

## Playtest steps

P-MOD-84:
- `./play` local, any map, a suit with land mines. Jet 10 m or more up and place a mine. Repeat with a marker turret; repeat with a protector on the heavy.
- Correct: each appears on the ground straight below the placement point at once.
- Wrong: it hangs in the air at your height.
- Also place one while flying over a structure: it sits on the structure's top.

## Sequencing

1. BUILD dep, helper, `deployPlacement` branch, Doxygen; kernel hash only if its test fails. One commit; green.

The plan touches only `physics/` files. It can run beside `PLAN-match-winner-ego`, `PLAN-go-live-reset` and `PLAN-spot-points` (disjoint files), but not beside another plan that edits `physics/deployable_step.*` or the `physics:sim` BUILD block.

## For the orchestrator

- Decided without the developer: the deployable appears on the floor at once; it does not visibly fall. If Benjamin wants a visible fall ("should fall to the ground"), that is a separate draft: a live centre and vertical velocity on `DeployableState`, a step under gravity until it rests, a snapshot bump and both renderers.
- P-MOD-84 assumes P-MOD-81 to 83 went to the three 11-25 scoring plans.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch Doxygen complete; no new precondition.
- [x] Numbers from `physics/constants.hpp` (1000 up, 4000 range: 3000 mm reach below the feet).
- [x] Current-state claims cited from code at `250348b`.
- [x] Geometric premise: the floor rule rests on `floorUnder` and `structureColumnSpan`, whose own tests pin them; the 3000 mm reach is derived from the constants, and the tests pin the boundary. No probe run; see hand-over note.
- [x] P-MOD-84 free.
- [x] One new direct edge physics:sim -> world:structure_section, inside the allowed physics -> world direction.
- [x] Blast radius filled in; 1 module.
- [x] `stepWorld` stays pure and deterministic.
- [x] Criteria and test contract cover every In line.
- [x] Open questions empty.
