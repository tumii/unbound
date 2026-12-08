# PLAN-blast-cover-rest: map cover for free rounds, flags and ropes

Status: ready
Pair: normal
Backlog source: docs/issues/low-26-12-08-11-free-rounds-flags-ropes-ignore-blast-cover.md (a follow-up of the landed blast cover; no backlog draft)
Concept sources: guidance/unbound - weapons - public summary.csv row "control, ... pure damage/knockback to deny areas (knockback radius is a bit bigger than damage splash radius)": knockback is area denial, and a wall bounds the area. No deviation file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Map cover already reduces blast splash on agents and deployables. Free rounds, flags and ropes still take blasts through walls: a grenade behind a wall is shoved, a planted flag behind a flag-stand wall jumps, a rope wrapped behind a wall is cut.
This plan gives all three the cover rule agents use, so a wall stops a blast for everything it hits.

## Scope

- In:
  - Free rounds (`k_free`, unarmed, not `k_shockwave`, not `k_flag`): pushed only when the one line from the blast centre to the round is clear (`blastLineClear`).
  - Free (flying) flags: the blast push is scaled by `blastCoverage` over the flag's cover column (`flagCoverColumn`).
  - Planted flags: each blast's contribution to the unearth sum is scaled by the same coverage. An event with coverage 0 contributes nothing: no push, and it does not become the launch owner.
  - Ropes: a blast cuts a rope only through a leg whose point nearest the centre lies within the radius and has a clear line to the centre.
  - Closes issue 26-12-08-11: the coder deletes its file and its `\todo` link in `src/unbound/physics/explosion.hpp`.
- Out (non-goals):
  - Issue 26-12-08-13 (agent falloff at the feet) stays open. Its probe showed it reshapes disc jumping, so it gets its own plan (see "Out of scope / follow-ups"). The agent rule in `applyExplosionForce` is not touched.
  - Shockwave parts' pushes on planted flags (`PlantedFlagPush`, physics/shockwave.hpp) and rounds cutting ropes by touch (the round pass of `cutRopesByDamage`): unchanged.
  - Issue 26-12-08-10 (a seated centre blocks shallow lines) and issue 26-12-08-12 (sampled line tests): untouched.
  - No change to `explosionFalloff`, `k_cover_min_solid_mm`, the agent or deployable rules, or any tuning value.

## Current state

- `applyExplosionForce` (src/unbound/physics/explosion.hpp:99, explosion.cpp:78), target `//src/unbound/physics:sim`, projectile pass at explosion.cpp:136:
  - A `k_free` round with `armed_remaining_ns == 0` whose body is not `k_shockwave` gets `explosionVelocityDelta(explosion, peak_impulse, position, roundMass, 1.0)`: the open falloff times `peak_impulse / mass`, outward, with coverage hard-wired to 1.
  - A `k_flag` body gets `flagBlastVelocityDelta(explosion, peak_impulse, toLengthVec(flagPoleBaseOf(p.live.position)))`.
  - A zero delta is skipped.
  - The doc says "Free projectiles (flags included) ignore cover." (explosion.hpp:96) and carries `\todo ISSUE 26-12-08-11` (:97). `cover_map` is `&map` from both `stepWorld` callers (world_step.cpp:664, 719).
- `src/unbound/physics/explosion_cover.hpp`, target `:explosion_cover`:
  - `k_cover_min_solid_mm = 10`, `CoverColumn{bottom_mm, top_mm, half_width_mm}`, `agentCoverColumn` and `deployableCoverColumn`.
  - `blastCoverage` (explosion_cover.cpp:35): 9 points; a line counts as clear iff `segmentSolidLength(map, centre, point, k_cover_min_solid_mm) < k_cover_min_solid_mm`.
- `unearthPlantedFlags(WorldState*, std::vector<ExplosionEvent> const&, std::span<PlantedFlagPush const> = {})` (flag_step.hpp:211, flag_step.cpp:426):
  - Per `k_dropped` flag it sums `plantedFlagBlastVelocityDelta` over events whose centre lies strictly within the radius of `nearestFlagPoint(base, centre)`. The first contributing event names the owner.
  - It has no map. Called at world_step.cpp:792. Tests call it 19 times with 2 or 3 arguments.
- `cutRopesByDamage(WorldState*, GameMap const&)` (grapple_step.hpp:222, grapple_step.cpp:835):
  - An explosion with `spawn_timestamp == next->tick` and payload `k_explosive|k_impulse|k_shock` cuts when `touchesPath(path, centre, centre, radius)`, i.e. the centre lies strictly within the radius of a leg.
  - File-local helpers: `segmentDistance` (:209), `pointSegmentDistance` (:244), `touchesPath`. Called at world_step.cpp:734.
- Flag geometry (unbound/game/flag.hpp): `k_flag_pole_height_mm` 3000, `k_flag_pole_radius_mm` 40. `flagPoleBaseOf`, `flagHitVolume`, `nearestFlagPoint`, `flagBlastVelocityDelta` and `plantedFlagBlastVelocityDelta` live in src/unbound/physics/flag_hit_volume.hpp (`:sim`, which already depends on `:explosion_cover`).
- docs/status/combat.md line 20 ends "...free rounds, flags and ropes ignore cover." The orchestrator rewrites it.

## Design

One module (`src/unbound/physics`). No new dependency edge: `:sim` already depends on `:explosion_cover`, and that target already depends on `//src/unbound/world:segment_solid`. No wire, snapshot, map-format, config or key change. Everything runs inside `stepWorld`, pure and deterministic, and velocities are still rounded to whole mm/s when written.

### Rules

1. **Clear line.** `blastLineClear(map, c, p)` ≡ `segmentSolidLength(map, c, p, k_cover_min_solid_mm) < k_cover_min_solid_mm`. `blastCoverage` counts its 9 lines through it, with the same results as today.
2. **Free rounds.** For a pushable non-flag round whose open push is non-zero, and with `cover_map` set, the round gets the open push iff `blastLineClear(*cover_map, centre, round position)`; otherwise it is untouched. The line is tested only after the open push is known to be non-zero, so rounds outside the radius cost nothing. `cover_map == nullptr` counts as clear.
3. **Flag cover column.** `flagCoverColumn(base)`: bottom = base + (0, 0, `k_flag_pole_radius_mm`), top = base + (0, 0, `k_flag_pole_height_mm`), half_width = `k_flag_pole_radius_mm`.
   - Engineering choice: the half width is the pole's, not the cloth's. The side points at the bottom row sit 40 mm above and 40 mm beside the base, so they stay above ground sloping up to 45° sideways. Half the cloth (500 mm) would put them inside a 5° slope and read an open flag as partly covered.
4. **Free flags.** delta = `flagBlastVelocityDelta(...) * c` with c = `blastCoverage(*cover_map, centre, flagCoverColumn(base))`, base = `flagPoleBaseOf(position)`. c is computed only when the open delta is non-zero and `cover_map` is set; otherwise c = 1.
5. **Planted flags.** `unearthPlantedFlags` gets a new trailing parameter `GameMap const* cover_map = nullptr`. For each event that passes today's radius gate, c = `blastCoverage(*cover_map, event centre, flagCoverColumn(base))`, or 1 without a map.
   - If c == 0, the event is skipped.
   - Otherwise it adds `c * plantedFlagBlastVelocityDelta(...)` to the sum, and the first such event names the owner.
   - Shockwave pushes and the launch rule (`plantedFlagLaunchVelocity`) stay as they are. `stepWorld` passes `&map`.
6. **Ropes.** For each leg a→b of the rope path, q = the point of the segment nearest the centre (a file-local helper beside `segmentDistance`). The blast cuts the rope iff, for some leg, `|q - centre| < explosionRadius(explosion)` and `blastLineClear(map, centre, q)`. Payload and tick gates stay as they are.

Known interaction: issue 26-12-08-10 already makes a floor-seated centre count far, low lines as blocked. Rules 2–5 inherit it. A round resting on the floor a few metres from a seated burst, or a planted flag's bottom row, can read as covered in the open. That is the issue-10 fix's job, not this plan's (playtest P-WPN-99 watches for it).

### Public API sketch

`src/unbound/physics/explosion_cover.hpp`:

```cpp
/// \brief Whether the line from a blast centre to `point_mm` is clear of map cover:
///   segmentSolidLength(map, centre_mm, point_mm, k_cover_min_solid_mm) < k_cover_min_solid_mm
///   (world/segment_solid.hpp).
/// \pre Every coordinate finite; the map as segmentSolidLength.
/// \detail True with no map solid on the line, and while the solid on it totals less than
///   k_cover_min_solid_mm (a slab thinner than that crossed square-on, a short stretch at either
///   end). False once the line crosses k_cover_min_solid_mm or more of terrain, region solid or
///   structure in total. Deployables are not map solid and never block. centre == point is clear.
///   Symmetric in its two points. blastCoverage counts its lines with this predicate. Pure; safe
///   from several threads.
[[nodiscard]] bool blastLineClear(GameMap const& map, Vec3<double> const& centre_mm,
                                  Vec3<double> const& point_mm);
```

`blastCoverage`'s `\detail`: "The line to P(i, j) is clear iff blastLineClear(map, centre_mm, P(i, j))". Nothing else changes.

`src/unbound/physics/flag_hit_volume.hpp` (adds `#include "src/unbound/physics/explosion_cover.hpp"`):

```cpp
/// \brief The cover column of a flag, free or planted, standing at pole base `base`: its pole.
/// \detail bottom = base + (0, 0, k_flag_pole_radius_mm), top = base + (0, 0,
///   k_flag_pole_height_mm), half_width = k_flag_pole_radius_mm (unbound/game/flag.hpp). Bottom
///   and top share base's x and y. Translation invariant in `base`. Pure.
[[nodiscard]] CoverColumn flagCoverColumn(Vec3<Length> const& base);
```

`src/unbound/physics/explosion.hpp`, `applyExplosionForce`: same signature. The "Free projectiles" paragraph gets this sentence after the flag sentence:

```cpp
///   With `cover_map` set: a non-flag round whose push is non-zero is pushed only when
///   blastLineClear(*cover_map, explosion.position, its position) (physics/explosion_cover.hpp),
///   and is otherwise untouched; a `k_flag` round's push is multiplied by c =
///   blastCoverage(*cover_map, explosion.position, flagCoverColumn(flagPoleBaseOf(position)))
///   (physics/flag_hit_volume.hpp), so a fully covered flag (c = 0) is untouched and a partly
///   covered one keeps the open push's direction at c times its magnitude. With `cover_map ==
///   nullptr` both get the open push.
```

In the "Cover" paragraph, "Free projectiles (flags included) ignore cover." becomes "Free projectiles: see above." and the line `\todo ISSUE 26-12-08-11 ...` is deleted. The `\todo ISSUE 26-12-08-13` line stays.

`src/unbound/physics/flag_step.hpp`:

```cpp
/// \brief [unchanged opening] ... each such event adds c · plantedFlagBlastVelocityDelta(
///   explosion, peak_impulse, base), with c = blastCoverage(*cover_map, the event's position,
///   flagCoverColumn(base)) (physics/explosion_cover.hpp, physics/flag_hit_volume.hpp), c = 1
///   when `cover_map` is nullptr. An event with c == 0 contributes nothing: no push, and it does
///   not name the owner. [shockwave pushes unchanged] ... owner the first event with c > 0
///   (a shockwave push's `owner` when no blast contributed) ... [rest unchanged]
/// \detail [unchanged] ... - A blast behind map cover that blocks every line to the pole
///   contributes nothing; partly covered, its push keeps its direction at c times its size.
void unearthPlantedFlags(WorldState* next, std::vector<ExplosionEvent> const& explosions,
                         std::span<PlantedFlagPush const> shockwave_pushes = {},
                         GameMap const* cover_map = nullptr);
```

`src/unbound/physics/grapple_step.hpp`, the explosion bullet of `cutRopesByDamage`:

```cpp
///   - An explosion in `next->explosions` with `spawn_timestamp == next->tick` and
///     `explosionPayload` in {`k_explosive`, `k_impulse`, `k_shock`} touches it when, for some
///     leg, the leg's point q nearest the centre lies strictly within `explosionRadius` of the
///     centre and blastLineClear(map, centre, q) (physics/explosion_cover.hpp). A wall between
///     the blast and that point keeps the rope even when another, covered part of the leg is
///     nearer than the radius.
```

### Blast radius

| Header | Target | rdeps (`bazel query 'rdeps(//..., T)' \| wc -l`) |
|---|---|---|
| `explosion_cover.hpp` | `//src/unbound/physics:explosion_cover` | 354 |
| `explosion.hpp`, `flag_hit_volume.hpp`, `flag_step.hpp`, `grapple_step.hpp` | `//src/unbound/physics:sim` | 353 |

Both targets sit under nearly the whole tree, and the code this plan changes lives there, so it cannot be contained further. To pay for one full rebuild only, step 1 makes every header edit (declarations and Doxygen); later steps touch `.cpp` files only.
Size: 10 changed files (5 headers, 4 `.cpp`, `world_step.cpp`), possibly `kernel_identity_test.cc`'s constant, plus one deleted issue file. One module, about 50–70 coder turns.

### Derived data

- Kernel identity hash (`src/unbound/physics/kernel_identity_test.cc:64`): its map has a box structure and fires discs and grenades, so covered rounds may change it. If `kernel_identity_test` fails after the rule steps, the coder sets the constant to the printed value in that step's commit. The orchestrator updates the STATUS.md version block.
- Snapshot version, wire, maps, routes, hold tables, tutorial geometry: unchanged. Agent pushes don't change, so disc jumps don't either.

## Acceptance criteria

1. `blastLineClear` and `flagCoverColumn` exist with the Doxygen above, and `blastCoverage` decides each of its 9 lines with `blastLineClear`.
2. With `cover_map` set, a free non-flag round whose line to the centre crosses a wall keeps its velocity. The same round on the same map with a clear line gets exactly the velocity it gets with `cover_map == nullptr`.
3. With `cover_map` set, a flying flag whose whole cover column is behind a wall keeps its velocity. In the open, its push equals the `cover_map == nullptr` push.
4. `unearthPlantedFlags` with `cover_map` set and a blast whose every line to the pole column is blocked leaves the flag planted. With `cover_map == nullptr`, or in the open, the result equals today's.
5. `cutRopesByDamage` keeps a rope whose nearest leg point lies behind a wall from the blast centre, and cuts the same rope when the wall is absent.
6. `stepWorld` passes `&map` to `unearthPlantedFlags` (src/unbound/physics/world_step.cpp).
7. `docs/issues/low-26-12-08-11-free-rounds-flags-ropes-ignore-blast-cover.md` is deleted, and `grep -rn "26-12-08-11" src unbound` finds nothing.
8. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Relations only. Compare against the same call without a map or without the wall. Pin no radius, impulse, mass, speed or `k_cover_min_solid_mm` value.

- `blastLineClear` (map fixtures as in `explosion_cover_test.cc`):
  - classes, each with its expected answer:
    - open line: clear;
    - a box wall thicker than `k_cover_min_solid_mm` across the line: blocked;
    - a slab `k_cover_min_solid_mm − 1` mm thick crossed square-on: clear;
    - the same at `+ 1` mm: blocked;
    - a centre 2 mm inside a floor face with the line rising straight up: clear;
    - centre == point: clear;
    - a deployable between the points: clear (deployables are not map solid).
  - Swapping the two points gives the same answer.
  - For a column with some lines blocked, `blastCoverage` equals the count of `blastLineClear` over its 9 points, divided by 9.
- `flagCoverColumn`: bottom and top have base's x and y; bottom.z − base.z = `k_flag_pole_radius_mm`; top.z − base.z = `k_flag_pole_height_mm`; half width = `k_flag_pole_radius_mm`; translation invariant.
- `applyExplosionForce`, projectiles (flat-floor map with a box wall standing between the centre and the target):
  - round behind the wall:
    - with `cover_map`: velocity unchanged;
    - with `nullptr`: pushed;
  - round in the open on the same map: identical velocity with and without `cover_map`;
  - armed, `k_shockwave` and non-`k_free` rounds: unchanged, as today;
  - flying flag:
    - behind a wall taller than the pole: unchanged;
    - in the open: equal to the `nullptr` push;
    - behind a wall that covers only the column's lower part: push magnitude strictly between 0 and the open push, same direction (positive dot product, cross product ≈ 0).
  - Agent and deployable results with and without the change are untouched; the existing cover tests stay green.
- `unearthPlantedFlags`:
  - a launching blast in the open: same flag state with `cover_map` as without;
  - the same blast behind a wall taller than the pole: flag stays `k_dropped`;
  - two events in one tick, the first fully covered and the second open, different owners: the launched flag's owner is the second event's;
  - existing 2- and 3-argument calls compile and pass unchanged.
- `cutRopesByDamage`, with an attached rope and a damaging blast spawned this tick:
  - open, within the radius of a leg: cut;
  - a wall between the centre and the leg's nearest point: kept;
  - farther than the radius from every leg: kept;
  - a `k_rubber` payload: kept, as today.
- Smoke, new `src/unbound/physics/blast_cover_rest_smoke_test.cc` through `stepWorld`, built on the box-wall floor of `blast_cover_smoke_test.cc`: a disc driven into the floor on the firer's side bursts.
  - A planted flag and a resting grenade on the far side, both within the blast radius, are untouched.
  - The same tick on the same floor without the wall launches the flag and moves the grenade.
- Do not test: tuning values, `k_cover_min_solid_mm`'s value, exact speeds, internal helpers (the nearest-point-on-leg helper is file-local).

## Playtest steps

Next free IDs: P-WPN-98 and P-WPN-99 (docs/PLAYTEST.md ends at P-WPN-97).

- P-WPN-98 Flags behind walls: `./play` local, `raindance_t1`, any suit, grenade launcher. Carry the enemy flag behind a flag-stand pillar or wall, drop it there, step round to the other side of the wall and burst a grenade against it.
  - Correct: the flag stays planted.
  - Wrong: it jumps as before.
  - Over-corrected: a grenade bursting on open ground 2–3 m from a planted flag, with nothing between them, no longer moves it.
- P-WPN-99 Ropes and rounds behind walls: `./play --host` with a bot or second client, `raindance_t1`.
  - Grapple a structure so the rope runs behind a wall, and have a grenade burst on the far side within 2–3 m of the rope. Correct: the rope holds. Wrong: it is cut. Over-corrected: a burst on the rope's own side, 2 m from it, no longer cuts it.
  - Lob a grenade so it rests behind a wall, then burst a disc on the other side. Correct: the grenade does not move. Wrong: it jumps.
  - In the open, burst a disc 2–4 m from a resting grenade. Correct: it is shoved. If it does not move, note it under ISSUE 26-12-08-10.

## Sequencing

1. Headers and stubs, one rebuild:
   - Declarations and Doxygen in `explosion_cover.hpp` (`blastLineClear`), `flag_hit_volume.hpp` (`flagCoverColumn` plus the include), `flag_step.hpp` (the trailing `cover_map` parameter), `grapple_step.hpp` (doc), and `explosion.hpp` (doc; drop the 26-12-08-11 `\todo`).
   - Define `blastLineClear` and `flagCoverColumn` in their `.cpp` files.
   - Add the `cover_map` parameter to `unearthPlantedFlags`'s definition, unused for now: mark it `[[maybe_unused]]` in this step and drop the attribute in step 4.
   - The tree builds; commit.
2. `explosion_cover.cpp`: `blastCoverage` decides its lines through `blastLineClear`. Commit.
3. `explosion.cpp`: rules 2 and 4 in the projectile pass. Commit, with the kernel hash update if its test fails.
4. `flag_step.cpp` rule 5, and `world_step.cpp` passes `&map` as the fourth argument at :792. Commit, with the kernel hash if needed.
5. `grapple_step.cpp` rule 6: a file-local nearest-point-on-segment helper beside `segmentDistance`, used in the explosion pass. Commit, with the kernel hash if needed.
6. Delete the issue file 26-12-08-11. Commit.

Each step builds on its own, and steps 2–5 touch disjoint `.cpp` files.
Parallel plans: the files are disjoint from any plan that leaves `src/unbound/physics/{explosion,explosion_cover,flag_step,flag_hit_volume,grapple_step,world_step}.*` alone, but with 353 rdeps every other plan's build is invalidated by step 1.

## Out of scope / follow-ups

- **Issue 26-12-08-13 (agent falloff at the feet): its own plan, after a playtest of the direction.** Probe `generated/probe/blast-cover-rest-1/` (BASE fed58c9) measured the developer's chosen rule: falloff at the capsule surface, push toward the capsule centre (Tribes 2). It reshapes disc jumping:
  - Disc S (radius 4500 mm), ground burst 1 m beside a light: 40 m/s at 42° up instead of about 0°. At 300 mm: 72° up.
  - Mid-range pushes grow (light at 3 m: 26.7 → 31.7 m/s). A heavy is pushed (0.4 m/s) at 5 m, beyond the radius.
  - These fail under it: `tutorial_map_test` (light disc jump A→B; pillar B's stopper and tube are sized from the light disc-jump apex), `director_test` (the real disc jump A→B), `scene_replay_route_smoke_test` (manual tag; `routes/raindance_t1.json` flicks two disc jumps), 7 `explosion_test` cases and 2 `physics_world_test` cases that pin feet-based numbers, `buckler_block_smoke_test` (its disc now breaks the shield) and the kernel hash.
  - So that plan has to include the tutorial pillar-B geometry and a raindance route re-search, or pick another direction first. The other directions (nearest axis point; feet) were not measured.
- Issue 26-12-08-10 (seated centre blocks shallow lines) now also affects rounds and flags (see "Known interaction"); it is the natural next cover fix.
- Issue 26-12-08-12 stays open: four small plans, one per sampled site (melee line, flag touch line, laser, rail slug structure test).
- Shockwave parts still push planted flags through walls (not filed; the orchestrator may file it).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (flag.hpp constants, `k_cover_min_solid_mm`), and the 45° slope claim is recomputed from 40 mm / 40 mm.
- [x] Current state cited from code read for this plan (line numbers at fed58c9).
- [x] The geometric premise (flag column on slopes) is analytic. The probe covered the issue-13 rule that was split off; issue 11's rules change no agent push and carry no reach or manoeuvre premise.
- [x] P-WPN-98/99 free; issue IDs exist; no scene shots; no "with tests".
- [x] No new dependency edge.
- [x] Blast radius filled in; header edits are step 1; 10 files, one module.
- [x] Simulation invariants hold.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
