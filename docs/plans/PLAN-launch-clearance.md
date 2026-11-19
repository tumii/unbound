# PLAN-launch-clearance: a round never starts inside the wall its shooter is pressed against

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-18.md ("you can shoot through between-level walls (reproduced at skatepark colored wholes, ego at the walls (attached or not) and shoot at the wall for boost -> disc goes through and hits the floor below ...)")
Concept sources: guidance/unbound - movement.csv has no row on wall shots; the disc jump off a wall is Tribes practice (the draft's "shoot at the wall for boost"). No deviation file touches projectiles.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A light or medium suit pressed against a wall holds its gun inside the rock, so its round starts in solid. Since the projectile path rule, `stepProjectile` holds such a round where it starts, so a disc fired at the skatepark entrance wall explodes up to a quarter metre inside the rock instead of on the face. Before the path rule it exploded 24 m lower. After this plan, every fired or thrown round whose path from the shooter's body to the muzzle is blocked starts on the body instead. It meets the wall face in its first tick and explodes or ends there, on the side the shooter stands on.

## Scope

- In: fired rounds (`k_fire`, every pellet) and projectile arm throws (`k_arm_throw` that spawn a round, thrown mines included) in `stepWorld`, in time and late (back-dated) alike. One shared function decides "blocked" with the round's own collision rules and moves the start onto the shooter's capsule axis.
- Out: flag throws (`launchFlag`), grapple casts and placements, which have their own origins (follow-up below). Rounds already in flight. `stepProjectile` itself (no change). Muzzle poses and the hold table (no geometry change).

## Current state

- Rounds spawn in `stepWorld` at two sites: src/unbound/physics/world_step.cpp:306-321 for fires and 396-411 for projectile throws. Each goes through `spawnFromBasis(agent, action, pellet, constraint.plane)` (physics/action_gate.hpp:209, `position = basis.origin`), then a `FireEvent` carrying `fired.live.position`, then `catchUpLateRound(...)`, then `next.projectiles`. `map` and `solids = worldSolids(map, next.deployables)` (near world_step.cpp:192) are in scope at both sites.
- `basis.origin` is `tickStartLaunchBasis(author, fireLaunchBasis(...))` / `throwLaunchBasis(...)` (action_gate.hpp:108-165). It is the drawn muzzle or throw origin at the tick's start pose, with no check against the map.
- `stepProjectile` (physics/projectile.hpp:477/496) reads `constraint` in exactly two places: the slice projection at the end of a free step (projectile.cpp:730) and in `flownOutOfMap` (projectile.cpp:189). Contacts never depend on it.
- A `k_free` round with `left_map_at` set takes the contact-free branch. Its contract is projectile.hpp:420-428: "flies under its body's gravity and drag only … no contact of any kind". Its code is projectile.cpp:316-325: the same integrator as an ordinary step, returned before any contact test.
- Path rule (projectile.hpp:432-451): a free round whose start centre is inside solid is held there. So today a round launched inside rock ends its first tick inside the rock.
- `k_owner_collision_grace` = 100 ms (projectile.hpp:83): a round passes through its own shooter for its first 10 ticks.
- ISSUE 26-09-29-08 (throw origin inside capsule or solid), item (a): a throw origin under a low ceiling may sit inside solid, and what `stepProjectile` does then is untested. This plan resolves (a). Item (b), steep downward self-hits, stays open.

Probe launch-wall-1 (`generated/probe/launch-wall-1/`, BASE `5e07499`, sanity passed, no fixes; ran before the path rule, so geometry only):
- How far the muzzle sits ahead of the capsule surface at level view:
  - light (r 300): +253 to +273 mm (up to +357 at -20 degrees pitch);
  - medium (r 500): +54 to +107 mm;
  - heavy (r 700): never positive at 0, -20, -45 or +20 degrees.

  So pressed against a wall, light and medium launch inside it, and heavy launches from inside its own capsule.
- Skatepark entrance: centre (120, 200) m, radius 17 m, mid-slab z 63.8 m, slab layers 39.6 to 88.0 m there. A disc_m started 600 or 1000 mm before the wall, in the void, ends at tick 1 on the face: x 136 840 mm, which is the wall minus the disc radius.

Probes launch-clear-1 and launch-clear-2 (`generated/probe/launch-clear-1/`, `generated/probe/launch-clear-2/`, both on BASE `feb56c7`, no fixes, sanity passed) wired this plan's rule into `stepWorld`. Each logged every launch of the test suite: 20 409 launches in the whole tree for -1, 10 585 in the physics tests for -2.
- The swept copy against the contact-free reference copy, on clear launches: 0.0 mm in every case, clamped sessions and every weapon included.
- The earlier rule compared against the origin instead. It missed by up to 7.5 mm for `k_mortar` (drag at the copy's speed) and by about 430 mm for the four thrown mines (hover body, heavy drag). In clamped sessions it also missed by 89 to 599 mm, from the slice projection.
- Hops needed to come within 5 mm of the origin: 1 for every weapon except `k_mortar` (1 to 2) and `k_mine_explosive`, `k_mine_impulse`, `k_mine_shock` and `k_mine_rubber` (3 to 4). No launch reached the cap of 8. The largest remaining distance on a clear launch was 4.7 mm.
- Blocked launches: 11, all light suit with `k_chaingun_s` or `k_thumper`, all on the first hop, each a real contact (copy despawned). The shortest stopped 46.8 mm short of its reference.
- Tests red with the wiring: only `//src/unbound/physics:kernel_identity_test`, computed hash `0x1335b2af8fe7ef6` on BASE `feb56c7`. Every other test was green, `tick_start_launch_test`, `ballistic_aim_test` and `hold_fire_smoke_test` included.

## Design

- New leaf in physics, in `//src/unbound/physics:sim`: `src/unbound/physics/launch_clearance.hpp` and `launch_clearance.cpp`, included only by `world_step.cpp`.
  - Dependencies: `projectile.hpp` (`stepProjectile`), `unbound/kinematics/suit.hpp` (`suitCapsule`), `unbound/state/rules.hpp` (`freeHeading`), state types. No new package edge.
- Safe point: `author`'s capsule axis at the tick's start, at the origin's height clamped into the axis segment.
  - With feet `f = author.live.body.prev_position`, `r = suitCapsule(suit).radius_mm` and `h = suitCapsule(suit).heightMm()`, the point is `(f.x, f.y, clamp(origin.z, f.z + r, f.z + h - r))`, whole mm.
  - The capsule's axis is free space wherever the body stands.
- Blocked test: hops from the safe point toward the origin, at most `k_launch_clear_max_hops` = 8.
  - Each hop places a copy of the round at the current point `p` (position and prev_position), with `left_map_at` empty and velocity `round((origin - p) / k_physics_tick)` per axis in whole mm/s.
  - The copy is stepped once by `stepProjectile(copy, map, round.spawn.spawn_timestamp, freeHeading(), solids)`, giving the swept end.
  - The same copy with `left_map_at = spawn_timestamp` is stepped the same way, giving the reference end: the contact-free flight.
  - The hop is blocked iff the two ends lie more than `k_launch_clear_tolerance_mm` = 5 mm apart. Otherwise `p` becomes the swept end.
  - The launch is clear once `p` lies within the tolerance of the origin, or after the cap.

  Why this shape:
  - `freeHeading()`: contacts do not depend on the constraint, and a clamped copy would be projected off its own path.
  - The reference: gravity and drag cancel out for every weapon.
  - The hops: a mine's drag stops even the contact-free copy about 430 mm short, so one hop would leave that stretch unchecked.
- Blocked launch: the round's `position` and `prev_position` become the safe point. Its velocity, id, owner and every other field stay. It flies parallel to its intended line from the body and meets the wall within its first ticks, so it explodes or ends there by the ordinary contact rules. The shooter's own capsule does not stop it (owner grace, 100 ms).
- In `stepWorld`, both spawn sites apply `clearLaunchStart` right after `spawnFromBasis` and before the `FireEvent`, the recoil push and `catchUpLateRound`, so the `FireEvent` carries the start the round really has. The client predicts with the same `stepWorld`, so server and client share one rule and nothing needs mirroring.
- The server judge still compares `basis.origin` (unchanged). `spawnFromBasis` is unchanged.
- Numbers, both in `launch_clearance.hpp`:
  - `k_launch_clear_tolerance_mm = 5`: clear hops match their reference to 0.0 mm, and blocked ones stop at least 46.8 mm short (launch-clear-1).
  - `k_launch_clear_max_hops = 8`: at most 4 are ever needed (launch-clear-2).

  Both are engineering choices.

### Public API sketch

```cpp
// src/unbound/physics/launch_clearance.hpp
// A round whose straight path from its shooter's body to its launch point is blocked starts on the
// body instead, so a gun held through a wall cannot launch inside or past it.
namespace unbound {

/// \brief How far (mm) a launch hop's swept end may lie from its contact-free reference end and
///   still count as clear, and how close to the launch point the hops must come: 5.
inline constexpr double k_launch_clear_tolerance_mm = 5.0;

/// \brief The most hops `clearLaunchStart` takes toward a launch point: 8. A heavy-drag round
///   (a thrown mine) needs several, because its contact-free flight stops short of the point.
inline constexpr int k_launch_clear_max_hops = 8;

/// \brief The point on `author`'s capsule axis a launch from `origin` is checked from: with
///   `f = author.live.body.prev_position` (the tick-start feet), `r` and `h` the radius and height
///   of `suitCapsule(author.spawn.suit_type)`: `(f.x, f.y, clamp(origin.z, f.z + r, f.z + h - r))`,
///   rounded to whole mm.
/// \pre `author.spawn.suit_type` valid.
/// \detail Reads only the tick-start feet and the suit. An origin above the capsule's axis top
///   (a throw origin over the head) gives the axis top; one below the axis bottom gives the axis
///   bottom. Pure.
[[nodiscard]] Vec3Point<ExactLength> launchSafePoint(PlayerState const& author,
                                                     Vec3Point<ExactLength> origin);

/// \brief `round` as it enters the world: unchanged when its straight path from
///   `launchSafePoint(author, round.live.position)` to `round.live.position` is clear for it,
///   else with `live.position` and `live.prev_position` both set to that safe point and every
///   other field unchanged.
/// \pre `round` is fresh from `spawnFromBasis` (`position == prev_position`, motion `k_free`,
///   no `left_map_at`); `author` is the state step() produced this tick for `round.spawn.owner`.
/// \detail Clear is decided by hops from `p = safe point` toward `origin = round.live.position`,
///   at most `k_launch_clear_max_hops`. Before each hop: `p` within
///   `k_launch_clear_tolerance_mm` of `origin` means clear. A hop takes a copy of `round` at `p`
///   (`position` and `prev_position`), `left_map_at` empty, velocity `(origin - p) /
///   k_physics_tick` rounded per axis to whole mm/s, and steps it once with
///   `stepProjectile(copy, map, round.spawn.spawn_timestamp, freeHeading(), solids)` (swept end);
///   the same copy with `left_map_at = round.spawn.spawn_timestamp`, stepped the same way, is the
///   contact-free reference end (gravity and drag only). Swept and reference ends farther apart
///   than `k_launch_clear_tolerance_mm`: blocked. Else `p` = swept end and the next hop follows.
///   After the last hop without reaching `origin`: clear.
///   So whatever stops a round of this weapon in flight (terrain and layer faces, region walls,
///   pinches, map structures, deployables in `solids`) blocks the launch, for every weapon's
///   gravity and drag; the map edge does not. The session's movement constraint plays no part
///   (the check is in full 3D, a clamped session's off-slice muzzle included). The copy's
///   despawn, bounce or stick flags never reach the result. Pure; deterministic.
[[nodiscard]] ProjectileState clearLaunchStart(ProjectileState round, PlayerState const& author,
                                               GameMap const& map,
                                               std::span<StructurePrimitive const> solids);

}  // namespace unbound
```

`stepWorld`'s Doxygen (physics/world_state.hpp, the fire/throw paragraph, after "`projectiles_spawned = low32(first_projectile_id) + rounds spawned`."): add "Each spawned round (fire or projectile throw, in time or late) passes `clearLaunchStart` (physics/launch_clearance.hpp) against this tick's `worldSolids` before its `FireEvent`, recoil and late catch-up, so a round whose path from the shooter's capsule axis to its origin is blocked starts on that axis."

### Blast radius

- New `physics/launch_clearance.hpp/.cpp` go into `//src/unbound/physics:sim`, which has 280 dependents. Adding a source relinks them, but only `world_step.cpp` includes the header. `world_step.cpp` and the `world_state.hpp` Doxygen sentence are in the same target.
- Size: 4 changed or new files plus the BUILD entry and the issue file, 1 module, about 40 coder turns.

### Derived data

- Kernel identity hash: moves. The `kernel_identity_test` scenario has light-suit chaingun_s and thumper shots that are really blocked (launch-clear-1). On BASE `feb56c7` the new `k_kernel_identity_hash` is `0x1335b2af8fe7ef6`; the coder takes the value the test prints on its own base. `k_ski_lock_identity_hash` did not move. The commit message names the blocked shooters (weapon, suit). The orchestrator updates STATUS's version block.
- Snapshot format, replay format, maps, hold tables: untouched (no new state).

## Acceptance criteria

- `launchSafePoint`, `clearLaunchStart` and both constants exist in `physics/launch_clearance.hpp` with the Doxygen above. Both spawn sites in `world_step.cpp` call `clearLaunchStart` before the `FireEvent` push.
- Skatepark entrance wall, light suit with disc_s:
  - Setup: the capsule touches the entrance wall, feet 17 000 - 300 - 1 mm from the entrance centre (120, 200) m on +x, at a height where the muzzle is mid-slab. It fires level at the wall (yaw toward +x).
  - Result: the disc's `ExplosionEvent` lies at a horizontal distance from the entrance centre between 16 500 mm and 17 000 mm, on the void side of the face and not inside the rock, and within 500 mm of the muzzle height.
  - The same holds for a medium suit with disc_m (feet 17 000 - 500 - 1 mm) and a heavy suit with disc_l (feet 17 000 - 700 - 1 mm).
  - The heavy muzzle lies 57 to 119 mm inside its own capsule, but a disc's sphere (disc_m's is 160 mm, launch-wall-1: face 137 000 minus 136 840) can still overlap the wall. So the heavy launch may or may not count as blocked; only its explosion position is asserted.
- A clear launch (the same shooters 3 m from the wall) is byte-identical to today: `FireEvent.position` equals the `fireLaunchBasis` origin (as `tick_start_launch_test` already asserts). The same holds in a clamped session, and for a mortar shot and a mine throw in open air.
- `kernel_identity_test` passes, with the updated hash as described under Derived data. `tools/run_tests.sh` is green.
- ISSUE 26-09-29-08: item (a) is deleted from the file (projectile throws covered) and item (b) kept. The coder edits the issue file in the same commit as the wiring.

## Test contract

`launchSafePoint`:
- Origin z inside the axis span: the result keeps origin z, with the feet's x/y.
- Origin z 1 mm above `f.z + h - r`: clamped to `f.z + h - r`. 1 mm below `f.z + r`: clamped to `f.z + r`.
- `prev_position != position` (a moving author): uses `prev_position`, not `position`.
- Each suit: the clamp bounds follow that suit's capsule. Assert the relation from `suitCapsule` (a heavier suit's top bound is higher), no literals.

`clearLaunchStart` (map fixtures from `//src/unbound/testing:map_fixtures`, plus `maps/skatepark.fpsmap` for the region-wall class):
- Clear (open air between axis and origin): the returned state equals the input field for field.
- Blocked by a map structure box between axis and origin: position and prev_position equal `launchSafePoint`; velocity, id, owner, weapon and spawn_timestamp unchanged.
- Blocked by a region wall (skatepark entrance, origin 300 mm into the rock): position = safe point.
- Origin inside a deployable box in `solids`: blocked. The same box absent from `solids`: clear.
- Bouncy weapon (`k_grenade_bouncy_explosive`) blocked: still moved to the safe point (the copy does not despawn; the test goes by position).
- Heavy drag and gravity:
  - A `k_mortar` round and a `k_mine_explosive` round, each with its origin about 1 m from the axis in open air: unchanged.
  - The same mine with a structure face between axis and origin, about 0.8 m from the axis (beyond the first hop's reach): blocked.
- Clamped-session origin: an origin off the session's slice line, in open air: unchanged. The function takes no constraint.
- Safe point within the tolerance of the origin (an origin on the axis): unchanged.
- Boundary, against a structure face, as a relation and not a literal distance: an origin whose sphere overlaps the face by 10 mm is blocked; one whose sphere is clear of it by 10 mm is clear.
- Precondition violations (`position != prev_position`, non-`k_free`, `left_map_at` set): undefined, not tested.

Smoke (stepWorld, the path the game runs):
- On `maps/skatepark.fpsmap`, run the light-suit disc_s shot of the acceptance criteria through `stepWorld` until the round despawns (at most 5 ticks).
- Its `ExplosionEvent` is on the void side of the face at muzzle height (bounds as in the criteria), and `FireEvent.position` equals the shooter's safe point.
- The disc's blast pushes the shooter away from the wall: its horizontal velocity after the blast tick points away from the wall (toward the entrance centre).

Do not test: the constants' values, the hop count, the exact tick of the explosion, damage numbers.

## Playtest steps

- P-WPN-81 Disc off a wall (`./play --host`, map `skatepark`, light suit with disc launcher S, then medium with disc launcher M, then heavy with disc launcher L). Hang on a round entrance's wall (attach, hold ski at the wall) or stand pressed against a wall-run wall, look at the wall and fire.
  - Correct: the disc explodes on the wall face at your height and throws you off it.
  - Wrong: the explosion is hidden inside the wall, appears below you on the cave ceiling or floor, or nothing explodes.
  - Over-corrected: a disc fired along the wall at a shallow angle (30 degrees off it) explodes at your feet instead of flying on.
  - Also fire chaingun at the wall and throw a mine at the wall from arm's length: impacts sit on the wall face, and the mine stays on your side of the wall.

## Sequencing

1. `physics/launch_clearance.hpp/.cpp` exactly as sketched (no constraint parameter), and the BUILD entry in `//src/unbound/physics:sim`. Commit: `physics: clearLaunchStart, a blocked launch starts on the shooter's axis`. Nothing calls it yet, so the tree stays green. An earlier version of these two files with a `constraint` parameter and a comparison against the origin is replaced entirely.
2. Wire both spawn sites in `world_step.cpp`, add the `world_state.hpp` sentence, remove item (a) from ISSUE 26-09-29-08, and update the kernel hash. Commit: `physics: rounds launched through a wall start on the shooter`.

Parallel with any plan outside `physics/world_step.cpp` and the projectile kernel. A plan that also moves the kernel hash: whichever lands later re-runs `kernel_identity_test` after the merge and updates the hash.

## Open questions

None.

## Out of scope / follow-ups

- Flag throws (`launchFlag`, `throwOrigin`), grapple casts and placements can start inside solid the same way. A follow-up can route them through `launchSafePoint` and the same hops.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry probe results (launch-wall-1, launch-clear-1, launch-clear-2; sanity passed, no fixes).
- [x] Playtest and issue IDs are free or exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure, deterministic; positions whole mm).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
