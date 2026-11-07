# PLAN-damage-model-4b3-ski-approach-field: the ski field turns a hard approach before it lands

Status: ready (runs after `PLAN-damage-model-4b1-surface-contacts.md` has landed; independent of 4b2, but not beside it, because both edit `physics_world.cpp`)
Pair: normal
Backlog source: the damage model series (`PLAN-damage-model-handover.md`, part 4). Measured on the probe branch `worktree-agent-a64e02b4157daf43d`: rounds 4-7 in `tools/course_dims/probe_results/part4.txt`; this plan is round 7's R8′ + R9 at head `4bf2951`.
Concept sources: none. Developer rulings (2026-11-07):
- "if the player skis, the antigrav field TURNS the speed vector shortly before impact";
- "I do not like the tick dependency/discreteness of the 30 deg";
- "probing … ahead and starting to turn on a probable ground/terrain hit";
- "the ski field should only work in the lower hemisphere (or where the feet point …) => a straight on hit into a wall should not be deflected";
- "the faster you go, the more precise your landings must be to preserve the speed";
- chose the fixed 2 m field at 400°/s (30° at 20 m/s closing), scaled by facing.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

After 4b1, every landing pays the contact rule. Skiing then gives no protection, although the setting's antigrav ski field is exactly what should soften a skilled landing.

This plan adds the ski approach field. While ski is held, a body heading hard into a surface it will really hit, and that faces its feet, is turned toward that surface's plane between 2 m and 0.5 m from it, keeping its speed. It is turned down to at most the safe closing speed.
- A precise landing at speed keeps its momentum.
- A steep or very fast one still bleeds speed and armor.
- A head-on wall hit is not deflected.

The field is computed in continuous time, so the tick phase does not change the result. It holds no state, so it needs no snapshot change. Inside 0.5 m the existing ski layer alone holds the body, as today.

## Scope

- In:
  1. New leaf `src/unbound/physics/ski_approach.hpp/.cpp` (in the target that holds `ski_field.hpp`) with:
     - `skiTurnVelocity`, the speed-keeping turn toward a plane;
     - `skiApproachVelocity`, the field: query, hit prediction, band time, facing, safe-speed cap, turn.
  2. Three constants in `src/unbound/physics/constants.hpp`: `k_ski_field_depth`, `k_ski_approach_turn_rate`, `k_ski_hit_normal_cos`.
  3. `step()` calls `skiApproachVelocity` right after `new_v = ski_hold.velocity;` when `input.controls.ski_held && !jetting`:
     - `feet_up` = `ski.surface.normal` while `ski.lock`, else `skiUp(prev)`;
     - `heading` = `ski.heading`;
     - `view_forward` = `keys.view_forward`.
  4. The `step()` Doxygen gains the approach-field sentence.
  5. Re-pin the kernel hash if it moves.
- Out:
  - Any change to the ski layer, edge, lock, heading or the 8 m/s ski gate.
  - The contact rule (4b1) and the deletions (4b2).
  - The probe branch's switches, debug record and `pipe_trace` tool (not ported).
  - A true swept capsule query. The ballistic contact-point check (R9) passed every measured case.

## Current state

To be re-read on main after 4b1 lands; the planner re-checks the line numbers then.

- `src/unbound/physics/physics_world.cpp` `step()`:
  - `SkiStart const ski = skiTickStart(...)` gives `engaged`, `lock`, `surface` (normal, distance), `heading`;
  - `MoveKeys const keys` has `view_forward`, a horizontal unit;
  - `jetting`;
  - `new_v = ski_hold.velocity;` (about line 631 on `fc451ff`), then jumps, dashes and flag load, then `resolveBodyContacts`.
- `src/unbound/physics/ski_field.hpp`:
  - `skiUp(state)` is world +z;
  - `skiSurfaceWithin(map, solids, feet, volume, up, range)` returns the nearest surface within `range` whose normal satisfies `dot(normal, up) >= -k_ski_overhang_slack`, with its capsule distance and outward normal (lines 58-72).
- `src/unbound/physics/constants.hpp`: `k_ski_range` 500 mm (48), `k_ski_overhang_slack` (42). `k_gravity` 9810 mm/s² (`unbound/kinematics/tuning.hpp:27`). `k_physics_tick` 10 ms.
- `unbound/game/contact.hpp`: `k_contact_safe_speed` 15 m/s.

**Probe facts.** Round 7 is the same rule as this plan. Light, floor, ski held:

| Landing | Closing at 0.6 m | Armor lost | Speed after |
|---|---|---|---|
| 30° at 60 m/s | 15.000 m/s | 0 | 56.2 m/s |
| 45° at 40 m/s | 15.000 m/s | 0 | 36.8 m/s |
| 45° at 60 m/s | 30.8 m/s | 87 (17 %) | 51.6 m/s |
| 60° at 60 m/s | 47.3 m/s | 193 (39 %) | 39.7 m/s |
| 90° at 60 m/s | 59.4 m/s | 290 (58 %) | 10.4 m/s along the view |

Without ski the same rows cost 103 / 93 / 183 / 245 / 297.

Round 7's full suite failed only on 4b1's retargets. The tutorial map (all pipe courses, the heavy dash included), the volume caverns, the ski tests and `HeadOnSkiIntoAWallAtThirtyCostsPartOfTheArmor` pass.

## Design

**`skiTurnVelocity(v, n, fallback, max_turn)`**
- With s = |v| and w = −v·n: unchanged when w ≤ 0, s = 0 or max_turn ≤ 0.
- Otherwise:
  - α = asin(min(1, w/s));
  - α′ = max(0, α − max_turn);
  - t̂ = the unit of v's in-plane part (v + w·n), or, when that is shorter than 1e-9·s, the unit of `fallback`'s in-plane part. If that is also shorter than 1e-9·|fallback|, v is unchanged.
  - The result is s·(cos α′·t̂ − sin α′·n).

**`skiApproachVelocity(map, solids, feet, volume, v, feet_up, heading, view_forward)`**, all lengths in mm and speeds in mm/s internally:
1. `a = skiSurfaceWithin(map, solids, feet, volume, feet_up, k_ski_field_depth + |v|·k_physics_tick)`. Unchanged if not found. d = a.distance, n = a.normal, w = −v·n.
2. Unchanged unless w > `k_contact_safe_speed` and d > `k_ski_range`.
3. Hit prediction:
   - t_c = d/w;
   - p_c = feet + v·t_c + ½·(0, 0, −k_gravity)·t_c²;
   - `h = skiSurfaceWithin(map, solids, p_c, volume, feet_up, k_ski_range)`;
   - unchanged unless h.found and dot(h.normal, n) ≥ `k_ski_hit_normal_cos`.
4. Band time this tick:
   - t0 = max(0, (d − k_ski_field_depth)/w);
   - t1 = min(k_physics_tick, (d − k_ski_range)/w);
   - τ = max(0, t1 − t0).
5. Facing f = max(0, dot(n, feet_up)).
6. Turn Δ = min(k_ski_approach_turn_rate·f·τ, max(0, asin(min(1, w/s)) − asin(min(1, k_contact_safe_speed/s)))).
7. Fallback = `heading` when its part in the plane of n is at least 1e-9 long, else `view_forward`. The result is `skiTurnVelocity(v, n, fallback, Δ)`.

**Constants** (`physics/constants.hpp`, engineering choices fixed by the developer):

| Constant | Value | Meaning |
|---|---|---|
| `k_ski_field_depth` | 2000 mm | outer edge of the field |
| `k_ski_approach_turn_rate` | 400°/s, in rad/s | 30° for a 20 m/s closing across the 1.5 m band |
| `k_ski_hit_normal_cos` | cos 30° | the face at the predicted contact must be the approached one |

**Placement in `step()`**: right after `new_v = ski_hold.velocity;`, so jumps and dashes of the same tick come after it, as the measured branch does.

### Public API sketch

```cpp
// src/unbound/physics/ski_approach.hpp
namespace unbound {

/// \brief `velocity` turned toward the plane with unit normal `normal` by at most `max_turn_rad`,
///   keeping its magnitude, when it moves into the plane; unchanged otherwise.
/// \pre `normal` is a unit vector; `max_turn_rad >= 0`.
/// \detail With s = |velocity| and w = −dot(velocity, normal): unchanged when w <= 0, s == 0 or
///   max_turn_rad == 0. Else α = asin(min(1, w / s)), α' = max(0, α − max_turn_rad), t̂ = the unit
///   of velocity's in-plane part or, when that part is shorter than 1e-9·s, of `fallback`'s
///   in-plane part (unchanged when that is shorter than 1e-9·|fallback| as well); result =
///   s·(cos α'·t̂ − sin α'·normal). So |result| == |velocity| (1e-9 relative), the result never
///   points out of the plane's side it came from (−dot(result, normal) >= 0), and the in-plane
///   direction is kept whenever there is one. Pure.
[[nodiscard]] Vec3<Speed> skiTurnVelocity(Vec3<Speed> const& velocity, Vec3<double> const& normal,
                                          Vec3<double> const& fallback, double max_turn_rad);

/// \brief The ski approach field's velocity for a body with feet at `feet` (tick start), capsule
///   `volume` and velocity `velocity`, while ski is held and the body is not jetting.
/// \pre `feet_up`, `view_forward` unit; `volume` the body's capsule.
/// \detail Steps (k_physics_tick = dt):
///   1. a = skiSurfaceWithin(map, solids, feet, volume, feet_up, k_ski_field_depth + |velocity|·dt);
///      d = a.distance, n = a.normal, w = −dot(velocity, n).
///   2. Unchanged unless a.found, w > k_contact_safe_speed and d > k_ski_range.
///   3. Unchanged unless the body would hit that face: with t_c = d / w and
///      p_c = feet + velocity·t_c + ½·(0, 0, −k_gravity)·t_c², h = skiSurfaceWithin(map, solids,
///      p_c, volume, feet_up, k_ski_range) is found and dot(h.normal, n) >= k_ski_hit_normal_cos.
///   4. τ = max(0, min(dt, (d − k_ski_range) / w) − max(0, (d − k_ski_field_depth) / w)): the time
///      of this tick the body spends between k_ski_field_depth and k_ski_range from the face.
///   5. Δ = min(k_ski_approach_turn_rate · max(0, dot(n, feet_up)) · τ,
///      max(0, asin(min(1, w/|v|)) − asin(min(1, k_contact_safe_speed/|v|)))).
///   6. Result: skiTurnVelocity(velocity, n, fallback, Δ), fallback = `heading` when its part in
///      the plane of n is at least 1e-9 long, else `view_forward`.
///   Consequences: |result| == |velocity|; the closing speed against n never drops below
///   k_contact_safe_speed through the field; a face with dot(n, feet_up) <= 0 (a wall in front for
///   an upright body) never turns it; nothing happens within k_ski_range of the face (the ski
///   layer's zone) or for an approach at or below k_contact_safe_speed. Across a whole approach
///   the turn is about k_ski_approach_turn_rate·f·(k_ski_field_depth − k_ski_range)/w (less when
///   capped): a faster approach is turned less. Pure, deterministic.
[[nodiscard]] Vec3<Speed> skiApproachVelocity(GameMap const& map,
                                              std::span<StructurePrimitive const> solids,
                                              Vec3<Length> const& feet, Capsule const& volume,
                                              Vec3<Speed> const& velocity,
                                              Vec3<double> const& feet_up,
                                              Vec3<double> const& heading,
                                              Vec3<double> const& view_forward);

}  // namespace unbound
```

`step()` Doxygen, new sentence after the ski hold: "While `input.controls.ski_held` and not jetting, the velocity becomes `skiApproachVelocity(map, solids, prev feet, capsule, velocity, feet_up, ski heading, view forward)` with `feet_up` = the locked face's normal while locked, else `skiUp(prev)`; jumps and dashes of the tick come after it."

### Blast radius

| Header | Target | Dependents (of 1217) |
|---|---|---|
| `src/unbound/physics/ski_approach.hpp` (new) | the target holding `ski_field.hpp` (`//src/unbound/physics:sim`) | 230 (a new header in it; only `physics_world.cpp` includes it) |
| `src/unbound/physics/constants.hpp` (3 constants) | `//src/unbound/physics:types` | 238 |
| `src/unbound/physics/physics_world.hpp` (Doxygen sentence) | `//src/unbound/physics:types` | 238 |

Expected size:
- 6 files: `ski_approach.hpp/.cpp`, `constants.hpp`, `physics_world.hpp/.cpp`, `BUILD.bazel`;
- one module, plus the kernel hash test;
- about 50 coder turns.

### Derived data

- **Kernel hash**: re-pin if the scenario holds ski into a surface at more than 15 m/s; say so in the commit message.
- **Snapshot**: no new state.
- **Tutorial map / `course_dims` tests**: pass (round 7).
- **STATUS.md** movement/damage bullets: the orchestrator adds the field on landing.
- **Margins**: `HeadOnSkiIntoAWallAtThirtyCostsPartOfTheArmor` keeps its damage (f = 0 for walls); the pipe catch, left-wall and dash courses keep their grounding (the field never acts at ≤ 15 m/s closing or inside 0.5 m).

## Acceptance criteria

1. `skiTurnVelocity` and `skiApproachVelocity` exist in `ski_approach.hpp` as sketched. The three constants are in `constants.hpp` with their sources in Doxygen.
2. `step()` calls `skiApproachVelocity` only under `ski_held && !jetting`, right after the ski hold.
3. `bazel run -c opt //tools/course_dims:contact_probe` output is in the behaviour commit's message. Its light/floor/ski rows match round 7 (the table in Current state), within 1 hp and 100 mm/s. Every row without ski is unchanged from 4b1's output.
4. `//src/unbound/tutorial:tutorial_map_test`, `volume_contact_test`, `surface_impact_test`, `ski_step_test`, `ski_terminal_test` and `//src/unbound/app:ski_board_smoke_test` pass unchanged.
5. `tools/run_tests.sh` and the three gate scripts are green.

## Test contract

**`skiTurnVelocity`**
- Classes:
  - away or parallel: unchanged;
  - zero speed: unchanged;
  - max_turn 0: unchanged;
  - into the plane with a turn smaller than α: the angle below the plane drops by exactly max_turn (1e-9), and the speed and in-plane direction are kept;
  - turn ≥ α: the result lies in the plane;
  - straight into the plane: turns toward the fallback's in-plane direction;
  - fallback with no in-plane part: unchanged.
- Bounds: max_turn at α ± 1e-6 rad.

**`skiApproachVelocity`** (flat probe floor, plus one structure box for the lip case)
- No surface within the depth: unchanged.
- d ≤ `k_ski_range`: unchanged.
- w ≤ 15 m/s (15 m/s − 1 mm/s): unchanged; at 15 m/s + 1 mm/s a whole-tick band turns it.
- A floor approach wholly in the band for the tick (d − w·dt > `k_ski_range` and d < `k_ski_field_depth`): the angle drops by min(rate·dt, α − α_safe), and |v| is kept.
- Entering the band mid-tick: the turn is rate × the documented τ.
- Facing: a 60° face turns half as much as the floor (uncapped case). A vertical wall in front of an upright body never turns. With `feet_up` = the wall's normal (attached), the same wall turns like a floor.
- Cap: a long approach never leaves w below 15 m/s.
- Hit prediction: a body flying past the end of a short raised box face (its predicted contact point is beyond the box) is unchanged; the same body aimed at the face's middle is turned.
- Fallback: a straight-down approach turns toward `heading`, and toward `view_forward` when `heading` is zero or normal to the floor.
- Purity: the same inputs give an equal result.

**`step()` / smoke** through `PhysicsWorld` or `course_dims`, light, flat floor, start 3 m up, ski held:
- At 30° and 60 m/s it arrives within 0.6 m at 15 m/s closing (±0.1 m/s), loses ≤ 1 hp, and keeps more than 90 % of its speed.
- At 90° and 60 m/s it loses about as much as without ski (within 2 %).
- Tick-phase independence: four start heights spaced a quarter of one tick's travel apart give arrival closing speeds within 1 m/s of each other.
- Control: the same 30° approach without ski loses armor.

**Must not be tested**: the constants' values; any armor figure as a literal; the probe table's exact rows (the reviewer compares those in the commit).

## Playtest steps

P-MOV-26 Ski approach field (`./play --host`, map `skatepark`, then `testbed`; light, then heavy; HUD `speed_unit kmh`):
- Jump off a ramp at about 150 km/h and land at a shallow angle with ski held: you land with almost all of your speed and no armor loss.
  - Without ski: a clear armor loss and a speed drop.
  - Wrong: ski makes no difference.
  - Over-corrected: you float above the ground or skim off it.
- Same at a steep angle (about 60°): ski softens the hit but it still hurts. The faster you come in, the less ski helps.
- Ski straight into a wall at speed: it hurts like without ski (the field does not deflect walls).
- Ride the tutorial pipe: the dash across the hole and the ski-around still work for every suit.
- Report:
  - whether 400°/s feels right (too forgiving, too strict);
  - whether the field's start at 2 m is felt as a visible swerve.

## Sequencing

1. `ski_approach.hpp/.cpp` with both functions and the constants. Nothing calls them yet. Run `tools/run_tests.sh`. Commit "physics: the ski approach field's turn and query".
2. `step()` call and Doxygen; the kernel hash if needed. Run `tools/run_tests.sh`, the gates and the probe binary. Commit "physics: the ski field turns a hard approach before it lands", with the probe output in the body.

## Open questions

None.

## Out of scope / follow-ups

- Tuning `k_ski_approach_turn_rate` and `k_ski_field_depth` after P-MOV-26.
- A swept capsule query for the field, if play shows the ballistic point check missing a surface.
- Delete the probe branch `worktree-agent-a64e02b4157daf43d` once this plan lands (orchestrator).
