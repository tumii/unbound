# PLAN-launch-clearance: a round never starts inside the wall its shooter is pressed against

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-18.md ("you can shoot through between-level walls (reproduced at skatepark colored wholes, ego at the walls (attached or not) and shoot at the wall for boost -> disc goes through and hits the floor below ...)")
Concept sources: guidance/unbound - movement.csv has no row on wall shots; the disc jump off a wall is Tribes practice (the draft's "shoot at the wall for boost"). No deviation file touches projectiles.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A light or medium suit pressed against a wall holds its gun inside the rock. Its round starts in the solid and the step teleports it onto the next face of the column, so a disc fired at the skatepark entrance wall explodes 24 m lower on the cave ceiling instead of boosting the shooter off the wall. After this plan every fired or thrown round whose path from the shooter's body to the muzzle is blocked starts on the body instead, so it meets the wall in its first tick and explodes or ends there.

## Scope

- In: fired rounds (`k_fire`, every pellet) and projectile arm throws (`k_arm_throw` that spawn a round) in `stepWorld`, in-time and late (back-dated) alike. One shared function decides "blocked" with the round's own collision rules and moves the start onto the shooter's capsule axis.
- Out: flag throws (`launchFlag`), grapple casts, placements (their own origins; follow-up below). Rounds that are already in flight. The stepProjectile behaviour for a round that starts inside rock (the 24 m teleport; with this plan no fired round starts there; follow-up below). Muzzle poses and the hold table (no geometry change).

## Current state

- Rounds spawn in `stepWorld` (src/unbound/physics/world_step.cpp:306-321 for fires, 398-411 for projectile throws). Each goes through `spawnFromBasis(agent, action, pellet, constraint.plane)` (physics/action_gate.hpp:209, `position = basis.origin`), then a `FireEvent` carrying `fired.live.position`, then `catchUpLateRound(...)` (world_step.cpp:86; steps a late round up to the current tick), then `next.projectiles`. `solids = worldSolids(map, next.deployables)` (world_step.cpp:192) and `next.rubber_patches` are in scope there.
- `basis.origin` is `tickStartLaunchBasis(author, fireLaunchBasis(...))` / `throwLaunchBasis(...)` (action_gate.hpp:108-165): the drawn muzzle or throw origin at the tick's start pose, with no check against the map.
- `stepProjectile` (physics/projectile.hpp:450/470): the region sweep catches only crossings into a solid (projectile.cpp:416-444). A round already inside rock is classified against the column's faces and clamped onto the nearest bearing face (projectile.cpp:446-535). The containment backstop (projectile.cpp:538-553) catches only a round still inside rock after those clamps.
- `k_owner_collision_grace` = 100 ms (projectile.hpp:83): a round passes through its own shooter for its first 10 ticks.
- ISSUE 26-09-29-08 (throw origin inside capsule or solid), item (a): a throw origin under a low ceiling may sit inside solid, and what `stepProjectile` does then is untested. This plan resolves (a) for projectile throws; item (b) (steep downward self-hits) stays open.

Probe launch-wall-1 (`generated/probe/launch-wall-1/`, BASE `5e07499fec3413c42f6a729c2a02eb3ef4b0a328`, both sanity lines passed, no fixes):
- Muzzle ahead of the capsule surface (`fireLaunchBasis` origin forward minus capsule radius, level view):
  - light (r 300): +253 to +273 mm for disc_s, chaingun_s, pistol and shotgun, up to +357 at -20 degrees pitch;
  - medium (r 500): +54 to +107 mm (up to +151 at -45 degrees);
  - heavy (r 700): -57 to -119 mm at pitch 0, never positive at 0, -20, -45 or +20 degrees.
  So pressed against a wall, light and medium launch inside it.
- Disc_m started 100, 300 and 600 mm inside the skatepark entrance wall (entrance at (120, 200) m, radius 17 m, mid-slab z 63.8 m; slab layer 3 = 39.6 m to layer 4 = 88.0 m there): despawned at tick 1 at z 39469 to 40013, the ceiling of the cave 24 m below. Chaingun_s from 300 mm inside: the same (z 39569). Started 600 and 1000 mm before the wall in the void: despawned at tick 1 on the wall face (x 136840 = wall minus the disc radius).
- One-tick sweep from a safe point to the origin with the round's own `stepProjectile` (velocity = (origin - safe) / tick): every clear case ended within 1.2 mm of the origin (disc_m 0.4, chaingun_s 0.6, bouncy grenade 1.2). Every blocked case ended 260 to 460 mm short. The blocked bouncy grenade does not despawn, so position, not `should_despawn`, decides.

## Design

- New leaf in physics, in `//src/unbound/physics:sim`: `src/unbound/physics/launch_clearance.hpp` and `launch_clearance.cpp`, included only by `world_step.cpp`. Dependencies: `projectile.hpp` (stepProjectile), `unbound/kinematics/suit.hpp` (suitCapsule), state types. No new package edge.
- Safe point: `author`'s capsule axis at the tick's start, at the origin's height clamped into the axis segment. With feet `f = author.live.body.prev_position` (the tick-start feet `tickStartLaunchBasis` uses), `r = suitCapsule(suit).radius_mm` and `h = suitCapsule(suit).heightMm()`, the point is `(f.x, f.y, clamp(origin.z, f.z + r, f.z + h - r))`, whole mm. The capsule's axis is free space wherever the body stands.
- Blocked test: a copy of the round at the safe point (`position` and `prev_position`) with velocity `round((origin - safe) / k_physics_tick)` per axis in whole mm/s, everything else as the round, stepped once by `stepProjectile(copy, map, round.spawn.spawn_timestamp, constraint, solids)` (no rubber patches). Clear iff the copy ends within `k_launch_clear_tolerance_mm` = 5 mm of `origin`. Engineering choice from the probe: gravity and drag move a clear sweep at most 1.2 mm, a blocked one stops at least 260 mm short. Safe point equal to the origin: clear, no step.
- Blocked: the round's `position` and `prev_position` become the safe point. Its velocity, id, owner and every other field stay. So it flies parallel to its intended line from the body, meets the wall within its first ticks and explodes or ends there by the ordinary contact rules. The shooter's own capsule does not stop it (owner grace, 100 ms).
- In `stepWorld`, both spawn sites apply `clearLaunchStart` right after `spawnFromBasis` and before the `FireEvent`, `applyShotRecoil` and `catchUpLateRound`. The `FireEvent` therefore carries the start the round really has. The client predicts with the same `stepWorld`, so there is one rule for server and client and no mirror.
- The server judge compares `basis.origin` (unchanged); `spawnFromBasis` is unchanged.
- Numbers: `k_launch_clear_tolerance_mm = 5` in `launch_clearance.hpp` (engineering choice above). No other constant.

### Public API sketch

```cpp
// src/unbound/physics/launch_clearance.hpp
// A round whose straight path from its shooter's body to its launch point is blocked starts on the
// body instead, so a gun held through a wall cannot launch past or inside it.
namespace unbound {

/// \brief How far (mm) the one-tick launch sweep may end from the launch point and still count as
///   clear: 5. Gravity and drag move a clear sweep by about 1 mm; a blocked one stops at the
///   blocking face, hundreds of mm short.
inline constexpr double k_launch_clear_tolerance_mm = 5.0;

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

/// \brief `round` as it enters the world: unchanged when the straight path from
///   `launchSafePoint(author, round.live.position)` to `round.live.position` is clear for it,
///   else with `live.position` and `live.prev_position` both set to that safe point and every
///   other field unchanged.
/// \pre `round` is fresh from `spawnFromBasis` (`position == prev_position`, motion `k_free`);
///   `author` is the state step() produced this tick for `round.spawn.owner`.
/// \detail Clear means: a copy of `round` placed at the safe point, with velocity
///   `(origin - safe) / k_physics_tick` rounded per axis to whole mm/s, stepped once by
///   `stepProjectile(copy, map, round.spawn.spawn_timestamp, constraint, solids)` (no rubber
///   patches), ends with its `live.position` within `k_launch_clear_tolerance_mm` of the origin.
///   So whatever stops a round of this weapon in flight (terrain and layer faces, region walls,
///   pinches, map structures, deployables in `solids`) blocks the launch. The map edge does not.
///   A safe point equal to the origin is clear without a step. The copy's despawn, bounce or
///   stick flags never reach the result. Pure; deterministic.
[[nodiscard]] ProjectileState clearLaunchStart(ProjectileState round, PlayerState const& author,
                                               GameMap const& map,
                                               std::span<StructurePrimitive const> solids,
                                               MovementConstraint const& constraint);

}  // namespace unbound
```

`stepWorld`'s Doxygen (physics/world_state.hpp, the fire/throw paragraph near line 135): add one sentence. "Each spawned round passes `clearLaunchStart` against this tick's `worldSolids` before its `FireEvent`, recoil and late catch-up, so a round whose path from the shooter's capsule axis to its origin is blocked starts on that axis."

### Blast radius

- New `physics/launch_clearance.hpp/.cpp` added to `//src/unbound/physics:sim` (280 dependents; adding a source relinks them, but only `world_step.cpp` includes the header). `world_step.cpp` (same target). `world_state.hpp` Doxygen sentence (same target).
- Size: 4 changed or new files plus the BUILD entry, 1 module, about 40 coder turns.

### Derived data

- Kernel identity hash: the change is sim behaviour only where a launch is blocked. If `physics/kernel_identity_test` keeps `0x8577bc4177652e33`, nothing to do. If it changes, the coder states in the commit message which scenario shot is blocked (a test print is enough) and updates `k_kernel_identity_hash` (and `k_ski_lock_identity_hash` if it moves) in the test. The orchestrator updates STATUS's version block.
- Snapshot format, replay format, maps, hold tables: untouched (no new state).

## Acceptance criteria

- `launchSafePoint` and `clearLaunchStart` exist in `physics/launch_clearance.hpp` with the Doxygen above; both spawn sites in `world_step.cpp` call `clearLaunchStart` before the `FireEvent` push.
- On skatepark, a light suit with disc_s whose capsule touches the entrance wall: feet 17 000 - 300 - 1 mm from the entrance centre (120, 200) m, on +x, at a height where the muzzle is mid-slab. It fires level at the wall (yaw toward +x). The disc's `ExplosionEvent` lies within 500 mm of the wall face horizontally and within 500 mm of the muzzle height vertically, never 20 m below. The same holds for a medium suit with disc_m (feet 17 000 - 500 - 1 mm).
- A clear launch (the same shooters 3 m from the wall) is byte-identical to today: `FireEvent.position` equals `fireLaunchBasis` origin (as `tick_start_launch_test` already asserts).
- `kernel_identity_test` passes (with an updated hash only as described under Derived data).
- ISSUE 26-09-29-08: item (a) deleted from the file (projectile throws covered), item (b) kept; the coder edits the issue file in the same commit as the wiring.

## Test contract

`launchSafePoint`:
- Origin z inside the axis span: the result keeps origin z, with feet x/y.
- Origin z 1 mm above `f.z + h - r`: clamped to `f.z + h - r`. 1 mm below `f.z + r`: clamped to `f.z + r`.
- `prev_position != position` (a moving author): uses `prev_position`, not `position`.
- Each suit: the clamp bounds follow that suit's capsule (relation: heavier suit's top bound is higher, from `suitCapsule`; no literals).

`clearLaunchStart` (map fixtures from `//src/unbound/testing:map_fixtures`, plus `maps/skatepark.fpsmap` for the region-wall class):
- Clear (open air between axis and origin): returned state equals the input field for field.
- Blocked by a map structure box between axis and origin: position and prev_position equal `launchSafePoint`; velocity, id, owner, weapon, spawn_timestamp unchanged.
- Blocked by a region wall (skatepark entrance, origin 300 mm into the rock): position = safe point.
- Origin inside a deployable box in `solids`: blocked. The same box absent from `solids`: clear.
- Bouncy weapon (`k_grenade_bouncy_explosive`) blocked: still moved to the safe point (the copy does not despawn, the test is by position).
- Safe point equal to the origin: unchanged.
- Boundary: an origin 1 mm in front of a structure face is clear only when the round's radius fits (the copy touches the face). Assert the relation "an origin whose sphere overlaps the face is blocked, one whose sphere is clear of it by 10 mm is clear", not a literal distance.
- Precondition violations (`position != prev_position`, non-`k_free`): undefined, not tested.

Smoke (stepWorld, the path the game runs): on `maps/skatepark.fpsmap`, the light-suit disc_s shot of the acceptance criteria through `stepWorld` until the round despawns (at most 5 ticks). Its `ExplosionEvent` is near the wall at muzzle height (bounds as in the criteria). The `FireEvent.position` equals the shooter's safe point. The disc's blast pushes the shooter away from the wall: its horizontal velocity after the blast tick points away from the wall.

Do not test: the tolerance's value, gravity's millimetre on the copy, the exact tick of the explosion, damage numbers.

## Playtest steps

- P-WPN-81 Disc off a wall (`./play --host`, map `skatepark`, light suit with disc launcher S, then medium with disc launcher M, then heavy). Hang on a round entrance's wall (attach, hold ski at the wall) or stand pressed against a wall-run wall, look at the wall and fire. Correct: the disc explodes on the wall at your height and throws you off it. Wrong: the explosion appears below you on the cave ceiling or floor, or nothing explodes. Over-corrected: a disc fired along the wall at a shallow angle (30 degrees off it) explodes at your feet instead of flying on. Also chaingun at the wall: impacts sit on the wall face.

## Sequencing

1. `physics/launch_clearance.hpp/.cpp` and the BUILD entry in `//src/unbound/physics:sim` (`physics: clearLaunchStart, a blocked launch starts on the shooter's axis`). Nothing calls it yet; green.
2. Wire both spawn sites in `world_step.cpp`, the `world_state.hpp` sentence, the ISSUE 26-09-29-08 item (a) removal, and any kernel hash update (`physics: rounds launched through a wall start on the shooter`).

Parallel with PLAN-flag-drop-on-respawn and the funnel plans (disjoint files). PLAN-round-impact-on-path and PLAN-buckler-dome-hit may also move the kernel hash: whichever lands later re-runs `kernel_identity_test` after the merge and updates the hash.

## Open questions

None.

## Out of scope / follow-ups

- Flag throws (`launchFlag`, `throwOrigin`), grapple casts and placements can start inside solid the same way; a follow-up can route them through `launchSafePoint` and the same sweep.
- `stepProjectile` clamps a round that starts inside rock onto a face up to tens of metres away (probe B_ROCK: 24 m). PLAN-round-impact-on-path fixes that in the step itself. That plan is independent of this one, and both are wanted: with the path rule alone, a blocked disc would explode inside the rock at the muzzle, not on the wall face.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry a probe result (launch-wall-1, BASE 5e07499, sanity passed).
- [x] Playtest and issue IDs are free or exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure, deterministic; positions whole mm).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
