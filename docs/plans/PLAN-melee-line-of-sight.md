# PLAN-melee-line-of-sight: melee does not hit through walls

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-11.md ("nit: melee works trough walls/wall-corners, investigate if there is a quick fix for that"). Developer, 2026-11-14: "March from own weapon origin to hit point on capsule -> I guess we can take the lance origin for all swung weapons, too, since all are held left."
Concept sources: guidance/unbound - weapons - public summary.csv row "melee weapons are mounted to left arm, always ready"; guidance/unbound - numbers - weapons.csv melee row "Melee ignores shield" (unchanged). No deviation touches melee reach.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A sword, shock baton or speed lance hit lands today whenever the target is within reach and arc, even through a wall, a rock face or the corner of a structure. After this plan a hit needs a clear line from the weapon's origin at the left hand to the nearest point of the target's capsule. Melee then obeys the same cover a gun does.

## Scope

- In: one pure, shared predicate `meleeLineClear(map, attacker, target)`. `resolveMeleeHits` (sword, shock baton) and `resolveSpeedLanceHits` take the map and drop a candidate the predicate refuses. The kernel hash is updated if the scenario's wall now blocks a hit.
- Out: deployables as cover (a protector's shield or a turret never blocks melee; follow-up if wanted); the swing's arc and thickness tests (unchanged); a precise blade sweep; the thin-wall behaviour of other rays (ISSUE 26-09-28-20, 26-09-28-14).

## Current state (code at `ca9018e`)

- `src/unbound/physics/physics_world.hpp:425-487` (target `//src/unbound/physics:types`, 268 rdeps): `resolveMeleeHits(agents, outputs, now, damage_out, friendly_fire)`. Tests reach, arc and thickness from capsule centre to capsule centre, then `damageLands`. No map parameter, no solid test. Implementation `physics_world.cpp:292`. It skips hold-to-deploy weapons (lance, buckler).
- `src/unbound/physics/speed_lance.hpp:13-40` (target `//src/unbound/physics:sim`, 260 rdeps): `resolveSpeedLanceHits(agents, now, damage_out, friendly_fire)`. Candidates are `speedLanceTouches(axis, t)`, `damageLands` and `armor > 0`; the doc says "No line-of-sight test (as the blade)". Implementation `speed_lance.cpp:74`.
- Caller: `src/unbound/physics/world_step.cpp:551-552` inside `stepWorld`, which has `GameMap const& map` in scope.
- `unbound/kinematics/speed_lance.hpp:28-62` `speedLanceAxis(state)`: `butt = tip - direction * k_speed_lance_length`, `tip = eye + f * k_speed_lance_tip_distance` (both 3000 mm, `unbound/modelling/weapon/speed_lance.hpp:16,19`). The shaft passes the tuck point under the left arm, so the butt sits at the left shoulder, beside the eye. It reads only suit, position and the committed look; on a swing's commit tick the committed look is the latched swing look.
- `src/unbound/world/jet_clearance.hpp:34` `clearanceAlong(map, start, direction, range, step, probe)`: samples `start + direction * k * step`, solid iff `pointInSolidColumn` or `structureContainsPoint` (terrain, regions, structures; not deployables). Pure, thread-safe, and already in the sim (`physics/laser_ray.hpp` `castLaserRay`, used by `physics/ballistic_aim.hpp` in `stepWorld`). Target `//src/unbound/world:jet_clearance`, already a dep of `//src/unbound/physics` (BUILD line 131).
- Capsules: `suitCapsule(suit)` (`unbound/kinematics/suit.hpp`): upright, feet at the body position, `radius_mm`, `segment_length_mm`, `heightMm()`.
- Thinnest map structure in the shipped sources: a tutorial box 28 mm thick (`maps/tutorial_source/tutorial.json:6711-6714`, `half_mm` [14, 2121, 1250]). The next thinnest are 300 mm arcs (`thickness_mm` 300, rabbit_hole) and 500 mm boxes (arx_novena, dangerous_crossing).
- Kernel scenario (`src/unbound/physics/kernel_identity_test.cc:205-225`): a 0.6 m x 4 m x 3 m wall at x = -4500 mm, agents at x = -6000 and -2500 among others, and a slot cycle through melee that swings (line 291). The hash `k_kernel_identity_hash` (line 62) may move.
- Direct test callers: `physics_world_test.cc` (38 calls), `speed_lance_test.cc` (16 calls).
- Issues: ISSUE 26-09-20-10 (a downward hit pushes into the floor) sits on `resolveMeleeHits` and stays open.

## Design

New leaf `src/unbound/physics/melee_line.hpp/.cpp`, target `//src/unbound/physics:melee_line`. Deps: `//src/unbound/world:jet_clearance`, `//src/unbound/world:map_data`, `//unbound/kinematics:speed_lance`, `//unbound/kinematics:suit`, `//unbound/common:vec3`, `//unbound/common:units`, `//unbound/state:agent`. `:sim` and `:types` (whichever holds `physics_world.cpp` and `speed_lance.cpp`) depend on it. All edges already exist from `//src/unbound/physics`; no MAP change.

The rule, in double millimetres:
1. Origin `o = speedLanceAxis(attacker).butt`, the lance's origin at the left shoulder, used for every melee weapon (developer). Clamp it into the attacker's capsule: with `a` the point of the attacker's core segment (feet + radius to feet + radius + segment length, on the vertical) nearest `o` and `r_a` its radius, if `|o - a| > r_a - 1` then `o = a + (o - a) * (r_a - 1) / |o - a|`. A body pressed against a wall then never starts its line inside the wall.
2. Target point: `q` is the point of the target's core segment nearest `o`, `r_t` its radius, `d = |o - q|`. If `d <= r_t`, the origin is inside the target: clear. Otherwise the line runs along `u = (q - o) / d` for length `L = d - r_t` and ends on the target's surface point nearest `o`.
3. Clear iff `!clearanceAlong(map, o, u, L, k_melee_line_step_mm, 0).hit`. When `L < k_melee_line_step_mm`, only `o` itself is sampled (p_0).

`k_melee_line_step_mm = 25` (engineering choice). It is below the thinnest shipped structure (28 mm), so a perpendicular crossing of any shipped wall has a sample inside it. Cost: at most `(2500 + 700) / 25 + 1 = 129` samples per candidate (blade reach 2500 mm, `unbound/common/weapon/melee.hpp:32`, plus the heavy's 700 mm radius). It runs only for a candidate that passed every other test. The lance is `k_speed_lance_tip_distance` 3000 mm from the eye plus the target radius, so at most `(3000 + 700 + butt offset) / 25 + 1`, about 150 samples, once per touching candidate.

Application:
- `resolveMeleeHits(map, agents, outputs, now, damage_out, friendly_fire)`: after test 3 (thickness) and `damageLands`, a target with `!meleeLineClear(map, a, t)` is skipped: no damage, no push, no event, no overcharge. Read on the agents as passed in (tick-start of this call), like the other tests.
- `resolveSpeedLanceHits(map, agents, now, damage_out, friendly_fire)`: a candidate must also pass `meleeLineClear(map, a, t)` before the nearest-along-the-lance choice. A refused candidate is not struck and the lance stays out.
- `world_step.cpp` passes its `map`.

Simulation invariants: pure, deterministic, no RNG or clock; doubles inside a pure function as `castLaserRay` already does in `stepWorld`; agent state stays integer. No wire, snapshot, replay format or config change. The client predicts with the same `stepWorld`, so no client mirror is needed.

### Public API sketch

```cpp
// src/unbound/physics/melee_line.hpp
namespace unbound {

/// \brief Spacing of the solid samples along a melee line (25 mm; below the thinnest shipped
///   map structure, 28 mm).
inline constexpr double k_melee_line_step_mm = 25.0;

/// \brief Whether `attacker`'s melee reaches `target` without terrain, a region solid or a map
///   structure in between.
/// \pre Both suits valid; `attacker` and `target` are different agents.
/// \detail In double millimetres. The origin `o` is `speedLanceAxis(attacker).butt`
///   (kinematics/speed_lance.hpp, the committed look), pulled onto the attacker's capsule when it
///   lies outside it: with `a` the nearest point of the attacker's core segment (the vertical
///   from feet + radius to feet + radius + segment length) and `r_a` its capsule radius, `o`
///   moves to `a + (o - a) * (r_a - 1) / |o - a|` whenever `|o - a| > r_a - 1`. With `q` the
///   nearest point of `target`'s core segment to `o`, `r_t` its radius and `d = |o - q|`:
///   `d <= r_t` (the origin inside the target) is clear; otherwise the result is
///   `!clearanceAlong(map, o, (q - o) / d, d - r_t, k_melee_line_step_mm, 0).hit`
///   (world/jet_clearance.hpp): solid columns and map structures block, deployables, agents,
///   flags and rounds never do. A solid thinner than the step can be missed; none is shipped.
///   Pure; safe from several threads.
[[nodiscard]] bool meleeLineClear(GameMap const& map, PlayerState const& attacker,
                                  PlayerState const& target);

}  // namespace unbound
```

```cpp
// src/unbound/physics/physics_world.hpp (changed signature; the existing \detail gains, after
// the four tests and damageLands: "5. Line: meleeLineClear(map, a, t) (physics/melee_line.hpp);
// a target that fails it takes nothing, as a target outside the arc.")
void resolveMeleeHits(GameMap const& map, std::vector<PlayerState>* agents,
                      std::span<AgentStepOutput const> outputs, TickPoint now,
                      std::vector<DamageEvent>* damage_out, bool friendly_fire);

// src/unbound/physics/speed_lance.hpp (changed signature; "No line-of-sight test (as the blade)"
// becomes: "a candidate also needs meleeLineClear(map, a, t) (physics/melee_line.hpp); a
// refused one is not a candidate, so the lance stays out unless another candidate is struck.")
void resolveSpeedLanceHits(GameMap const& map, std::vector<PlayerState>* agents, TickPoint now,
                           std::vector<DamageEvent>* damage_out, bool friendly_fire);
```

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `physics/melee_line.hpp` (new) | `//src/unbound/physics:melee_line` | 0 today |
| `physics/physics_world.hpp` (one signature) | `//src/unbound/physics:types` | 268 |
| `physics/speed_lance.hpp` (one signature) | `//src/unbound/physics:sim` | 260 |

Both signature changes land in one step with their only production caller (`world_step.cpp`) and the 54 test call sites (pass `flatFloor()` from `src/unbound/testing/map_fixtures.hpp`; already a dep of both tests, or add it). Size: 9 files (new header/cpp, BUILD, two headers, two cpps, world_step.cpp, two tests, kernel test hash), one module (physics), about 60 coder turns.

### Derived data

- Kernel hash `k_kernel_identity_hash` (`kernel_identity_test.cc:62`): in scope. If it fails, update it in the commit that changes behaviour and state in the message that the scenario's wall at x = -4500 mm now blocks melee. `k_ski_lock_identity_hash` must not move (no melee near solids there); if it does, stop and report.
- Replays: old replays may re-simulate differently where a hit went through a wall (dev, unversioned; accepted).
- No snapshot, map, hold table or STATUS version block change.

## Acceptance criteria

- `meleeLineClear` follows its `\detail` for every class in the test contract, for each suit as attacker and as target.
- `resolveMeleeHits` and `resolveSpeedLanceHits` take `GameMap const&` first and refuse a target that fails `meleeLineClear`; their docs say so; `world_step.cpp` passes the step's map.
- On a flat map with no structures every existing melee and lance test passes unchanged except for the added argument.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` pass.

## Test contract

`meleeLineClear` (hand-built `GameMap`s: `flatFloor()` plus `StructurePrimitive` boxes, as `kernel_identity_test.cc:208` builds one):
- open ground, target in reach in front: clear;
- a box wall between them (attacker and target on opposite sides, 1 m from it): blocked; the same wall moved beside the line (not crossing it): clear;
- a thin wall 30 mm thick across the line (one unit above the step): blocked;
- a wall corner: the line from `o` to the nearest point passes the box's corner inside it: blocked; past the corner outside it by 50 mm: clear;
- the attacker pressed against a wall on its left (capsule touching the wall, butt projected into or past the wall): a target in front in the open is clear (the clamp);
- origin inside the target (overlapping capsules): clear, also with a wall elsewhere;
- a solid column: the target standing behind a terrain ridge whose crest is above the line: blocked; the line crossing the ridge 100 mm above the crest: clear;
- every suit pair (3 x 3) for the open-ground and the wall cases.
`resolveMeleeHits` / `resolveSpeedLanceHits`: one case each with a box between attacker and target (no damage event, target velocity unchanged, the lance stays deployed) and the same case without the box (the hit lands as before).
Smoke: `stepWorld` on a flat map with a box wall: a sword swing across the wall deals nothing; after the target steps round the wall, the next swing lands.
Must not test: the 25 mm step value, sample counts, or exact damage numbers.

## Playtest steps

- P-WPN-78 Melee and walls (`./play --host`, `/force bot spawn 0 1`, `rabbit_hole` and `skatepark`, sword, then shock baton, then speed lance).
  - Correct: a bot on the other side of a wall or around a structure corner takes no hit and is not pushed; in the open, at a wall's end or over a low edge where the line from your left shoulder to its body is free, hits land as before.
  - Wrong: hits through a wall or a pipe; no hits when you stand with your left side against a wall and the bot is in front of you.
  - Over-corrected: hits refused on open ground or uphill on a smooth slope; the lance retracting on a refused target.

## Sequencing

1. New `melee_line.hpp/.cpp` and its BUILD target. Builds alone.
2. `resolveMeleeHits` and `resolveSpeedLanceHits` take the map, apply the predicate; their docs; `world_step.cpp`; the 54 test call sites (mechanical); the BUILD deps. Then run `kernel_identity_test` and update its hash if needed, in the same commit.

Disjoint from `PLAN-melee-crosshair`, `PLAN-buckler-capsule-shell` and `PLAN-host-map-load-box`. It conflicts with `PLAN-boom-blaster-push` only on the kernel hash line; the orchestrator runs them one after the other.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, `\pre` where real.
- [x] Every number has a source (step: engineering choice under the 28 mm structure; reach 2500 mm and lance 3000 mm from the tables).
- [x] Every "Current state" claim cited from code at `ca9018e`.
- [x] Geometric premise: the origin clamp makes the line start inside the attacker's own capsule by construction, so no measurement is needed for "the butt is inside the body". The thinnest-structure figure comes from the map sources, not a probe. Derived data listed.
- [x] P-WPN-78 free (P-WPN-77 is claimed by `PLAN-boom-blaster-push`); ISSUE 26-09-20-10 exists.
- [x] No new edge kind; no cycle (`melee_line` depends on world and kinematics only).
- [x] Blast radius filled; the two header signature edits are one step with their callers.
- [x] Simulation invariants hold (pure, deterministic, no state type change).
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.

Not established: whether a shipped map has a region wall (a solid column face) thinner than 25 mm along the line. Regions are cell-based (1 m cells on the shipped maps), so a column is at least a cell wide.
