# PLAN-projectile-pair-contacts: projectiles meet like surfaces, and never freeze

Status: ready
High pair: yes (collision kernel; the freeze was already mis-fixed once, run log 2026-09-25 D9)
Backlog source: docs/backlog/NEXT--0--misc-findings-housekeeping.md
Concept sources: csvs/unbound - numbers - weapons.csv row "impact,explode on impact"; docs/GUIDELINES.md "Simulation invariants".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

The backlog lines this plan answers, quoted:

> * projectiles that are hit sometimes get stuck in place (easily reproducible with ball launcher and protector, but happened online with mortar getting stuck mid-air when hit by ex-tip projectile)
> => the bug with the projectile being stuck mid-air also now happens to the flag, we need to fix this in the projectile collision code
> => also: I had discs ricochet from the flag rather than exploding? should not happen

## Precondition: runs after PLAN-client-actions

PLAN-client-actions (in flight on 2026-09-26) regroups `PlayerState` and touches `world_step.cpp` and `sync/serialization.*`. This plan starts on the `main` that has it merged. It changes no `PlayerState` field. **Step 0:** re-read `physics/projectile.hpp` and `physics/world_step.cpp` on that `main` and map every name used below. If a name moved, record the mapping in the first commit message.

## Goal

When two projectiles touch, each one does what its weapon does at a surface: an impact or sticky round triggers (a disc explodes on the flag, an ex-tip bolt explodes on a mortar shell), and a bouncing round bounces. A round that keeps flying is never moved back along its path, so a ball under protector fire, a mortar clipped by a bolt or a flag in the air can no longer stop in mid-air. This keeps the sim honest: identity and contact behaviour come from the weapon row, as the last series established for surfaces and agents.

## Scope

- In:
  1. The ball-vs-ball pass of `resolveProjectileCollisions` decides per round whether it **triggers** (ends at the contact) or **continues**, from the round's own `contactRule(p, now)`.
  2. A continuing round keeps the end-of-tick position `stepProjectile` gave it. It is never rewound to `prev_position` or to the contact point. Its velocity changes, and an end-of-tick overlap is separated by a push.
  3. A continuing round hit by a triggering round receives the perfectly inelastic share of that round's momentum along the contact normal.
  4. The coincident-centre case separates along a fixed, deterministic fallback normal.
  5. New public predicate `triggersOnProjectileContact`.
- Out (non-goals; do not add):
  - The flag's hit volume, mass and impulse scale (PLAN-flag-hit-volume-and-mass, which runs after this one).
  - Rounds leaving the map (PLAN-projectile-map-edge).
  - Contacts with `k_stuck`/`k_attached`/`k_hover` rounds or with loose rounds (`k_free`, `armed_remaining_ns > 0`). Those pairs keep today's rule: only "small detonates explosive" applies, nothing else.
  - Rounds stuck on a destroyed deployable (ISSUES "Weapon-behavior-everywhere leftovers" (e)).
  - Any change to blast push, the agent pass, or small-vs-small pass-through.

## Current state

- `src/unbound/physics/projectile.hpp`: `ContactRule`, `contactRule(p, now)` (`bounces` is true for `k_bouncy` inside its bounce window, `k_hover` and `k_landing`; false for `k_impact`, `k_sticky`, a `k_bouncy` round past its window, `k_placed`, `k_none`), `resolveProjectileCollisions` (Doxygen "Ball-vs-ball pair rule addition"), `isSmall`.
- `src/unbound/physics/projectile.cpp` ~lines 815–880, the pair loop: broad phase `sweptAabbOverlapPairs`, narrow phase `sweptSphereSphereOverlap` (`hit_t`, `normal`, `penetration`). Then: small + explosive both despawn at the hit point. Otherwise, if both are `k_free` without a countdown, **both are moved to their positions at `hit_t`**, exchange velocity (`resolveBodyCollision`, lesser restitution) and are pushed apart by half the penetration.
- **The freeze:** a pair that overlaps at tick start has `hit_t == 0`, so both go back to `prev_position` every tick. With coincident centres the push normal is degenerate, and nothing moves while gravity keeps adding velocity (D9 saw a later launch ~250 m up). A ball under a protector's stream is set back to its contact point by every bullet, so it hangs. Two large explosive rounds (disc and flag, bolt and mortar) always take the bounce branch, which is the ricochet.
- `src/unbound/physics/collision.hpp`: `resolveBodyCollision(va, ma, vb, mb, normal, restitution)` returns early when separating.
- ISSUES "Weapon-behavior-everywhere leftovers" (f) (the coincident freeze) is closed by this plan.

## Design

Only `physics/projectile.{hpp,cpp}` (`:sim`) change. No new dependency edge, no wire change, no new state.

### Pair outcome (both rounds `k_free`, neither loose, neither already `should_despawn`)

The order is unchanged: broad phase, then pairs in ascending `(i, j)`. Small-vs-small still `continue`s. For a hitting pair (`sweptSphereSphereOverlap` true):

1. **Small detonates explosive** (unchanged): exactly one is `isSmall` and the other's weapon has a `weapon::Explosion`. Both despawn at their `hit_t` positions and nothing else happens.
2. Otherwise, per round `X`: `X` **triggers** iff `triggersOnProjectileContact(X, now)`, else it **continues**.
   - A triggering round moves to its `hit_t` position (`prev + (pos - prev) * hit_t`) and gets `should_despawn = true`. The existing despawn pass in `stepWorld` turns an explosive one into its blast. A sticky round does **not** stick to a projectile: it despawns like an impact round.
   - **Both trigger:** no velocity change.
   - **Exactly one triggers** (`T`, the other continues `C`): run `resolveBodyCollision` on copies with restitution 0 and write back only `C`'s new velocity. `T`'s velocity is irrelevant (it despawns).
   - **Neither triggers:** `resolveBodyCollision` on both with the lesser restitution, as today.
3. **No rewind for continuing rounds.** A continuing round keeps the position it entered the pass with. After the velocity step, if two continuing rounds overlap at their end positions (`|pi - pj| < ri + rj`), each moves `(ri + rj - |pi - pj|) / 2` apart along `n_end = (pi - pj) / |pi - pj|`. When `|pi - pj| < 1e-6 mm`, `n_end = +z`: `i` (the lower index) goes up, `j` down.
4. The velocity-exchange normal stays the swept contact normal from `sweptSphereSphereOverlap`. When that normal has zero length (coincident start centres), use `+z` for `i` as in 3.

Pairs where either round is not `k_free` or is loose keep today's behaviour exactly (rule 1 only).

### Why this cannot freeze

A continuing round's position is `stepProjectile`'s end position plus at most a separation push. Its own integration therefore advances it every tick, whatever the pair pass does. The separation push has a fixed direction even for coincident centres.

### Numbers

None new. `1e-6 mm` is the degenerate-direction guard already used in `unearthPlantedFlags`.

### Public API sketch

```cpp
/// \brief Whether `p` ends at a contact with another projectile (true) or keeps flying (false):
///   `!contactRule(p, now).bounces`.
/// \pre `p.weapon != k_none`; `now >= p.spawn_timestamp` (contactRule's own).
/// \detail True for every `k_impact` and `k_sticky` weapon, for a `k_bouncy` weapon from its
///   `weapon::Fuse::bounce_window` on, and for `k_placed`/`k_none`. False for `k_hover`,
///   `k_landing` (the flag) and a `k_bouncy` weapon inside its bounce window or without a Fuse.
///   Pure.
[[nodiscard]] bool triggersOnProjectileContact(ProjectileState const& p, TickPoint now);
```

`resolveProjectileCollisions`: signature unchanged. Its "Ball-vs-ball pair rule addition" `\detail` is **replaced** by:

```cpp
/// \detail Ball-vs-ball pass. Pairs come from the swept broad phase in ascending (i, j) order;
///   two `isSmall` rounds never interact, and a round already `should_despawn` is skipped. For a
///   hitting pair (swept sphere-sphere overlap, contact parameter `hit_t` along both segments):
///   (1) exactly one `isSmall` and the other's weapon has a `weapon::Explosion`: both despawn at
///   their `hit_t` positions. (2) Else, if either round is not `k_free` or has
///   `armed_remaining_ns > 0`: nothing happens. (3) Else each round with
///   `triggersOnProjectileContact(round, now)` moves to its `hit_t` position and despawns (a
///   sticky round despawns, it never sticks to a projectile). If exactly one triggers, the other
///   round's velocity becomes the perfectly inelastic outcome of the two along the contact
///   normal (`resolveBodyCollision`, restitution 0, masses from the bodies). If neither triggers,
///   both exchange velocity at the lesser restitution of the two. A round that does not trigger
///   is NEVER moved back along its path: it keeps its position from `stepProjectile`. After the
///   velocity step, two non-triggering rounds whose end positions overlap are pushed apart by
///   half the overlap each along the line between their centres, `+z` for the lower index (and
///   `-z` for the other) when the centres coincide within 1e-6 mm. A zero-length contact normal
///   uses the same `+z` rule.
```

## Acceptance criteria

1. `triggersOnProjectileContact` exists with the Doxygen above and equals `!contactRule(p, now).bounces` for every weapon row with a projectile.
2. In `resolveProjectileCollisions`, for every pair class in the Test contract, the outcome matches the replaced `\detail` exactly.
3. No code path in the pair pass assigns a continuing round's position from `prev_position` or from a `hit_t` interpolation (reviewer checks the diff).
4. Two `k_free` non-triggering rounds with coincident centres are separated after one call, and each advances under `stepWorld` on every later tick.
5. A ball under protector fire advances every tick it is `k_free` and airborne (smoke below).
6. A disc hitting a flying flag round despawns at the contact and produces an `ExplosionEvent` through `stepWorld`.
7. `bazel test //...` green after every sequencing step; `scripts/dependency-graph.sh --check` unchanged.

## Test contract

Rules: test relations, never literal tuning values. Names the tester may use: `contactRule`, `triggersOnProjectileContact`, `isSmall`, `weapon::describe`, `weapon::Fuse` fields by name. Build rounds with `ProjectileState` fields directly. Pick weapons by property (the table's rows with `behavior == k_impact`, `k_bouncy` with a Fuse, and so on), not by a hardcoded name list, wherever a class quantifies over weapons.

- `triggersOnProjectileContact`: over every weapon row with a projectile, it equals `!contactRule(p, now).bounces` at `now == spawn` and at `now == spawn + bounce_window` (bouncy rows with a Fuse flip there). Classes: impact → true; sticky → true; bouncy inside window → false; bouncy at window → true; hover → false; landing (`k_flag_throw`) → false.
- `resolveProjectileCollisions` pair classes (two rounds placed so their swept spheres meet mid-tick, `agents` empty):
  - impact large + impact large (for example two discs): both `should_despawn`, each at its `hit_t` position.
  - impact large + bouncy-in-window large: the impact one despawns at its hit point; the bouncy one keeps its input position and its velocity changes along the contact normal toward the impactor's direction; its speed along the normal equals the inelastic outcome (relation: the post-contact normal velocities of an imagined inelastic pair are equal).
  - bouncy + bouncy (both in window): neither despawns, both keep their input positions, and velocities are exchanged (the relative normal velocity flips sign and is scaled by the lesser restitution).
  - bouncy past its window + bouncy in window: the first despawns, the second continues.
  - sticky (ex-tip bolt row) + bouncy (mortar row): the bolt despawns and is not `k_stuck`; the mortar continues with a changed velocity.
  - landing (`k_flag_throw`) + impact explosive (disc row): the disc despawns; the flag continues.
  - small non-explosive-hitting: small (bullet row) + non-explosive large (ball row): the bullet despawns; the ball continues with a velocity change toward the bullet's direction; the ball's position is its input position.
  - small + explosive large (unchanged rule 1): both despawn at their hit points.
  - small + small: nothing changes.
  - either round `k_stuck`, `k_attached` or loose (`armed_remaining_ns > 0`), non-small pair: nothing changes (positions, velocities, flags).
- Overlap and freeze: two ball rounds with identical `position` and `prev_position` (coincident), equal velocities: after one call their positions differ; the lower index has the larger z. Two balls overlapping at tick start, not coincident: after one call they no longer overlap, and neither position equals its `prev_position`.
- Smoke (through `stepWorld`, the app's entry point): an empty-solids map with a hostile protector deployable in range and a ball launched upward at it. For the ticks in which the ball is `k_free` and has not touched the ground, the ball's position differs from its position on the previous tick. Run at least until the protector has fired `Protector::burst_shots_after_target_lost` rounds or 300 ticks.
- Smoke 2: a disc fired at a flying flag round (built with `launchFlagProjectile`): within the ticks until contact, an `ExplosionEvent` whose weapon is the disc's appears, and the flag round is still present and `k_free` on that tick.
- Do not test: exact velocities beyond the stated relations, restitution values, the broad phase, substep counts.

## Playtest steps

1. Local CTF on `rolling_hills`, a protector placed by a bot or by you from a second loadout. Fire the ball launcher over the protector. Correct: every ball keeps flying and falls in an arc, nudged by the bullets. Wrong: a ball hangs in the air.
2. Fire a mortar and hit it with an ex-tip impaler bolt. Correct: the bolt explodes on the shell, and the shell flies on (pushed) and explodes by its own fuse or contact. Wrong: the shell stops mid-air.
3. Throw the flag and hit it in flight with a disc. Correct: the disc explodes on the flag. Wrong: the disc bounces off.
4. Two grenades thrown into each other still bounce apart (inside their bounce window).

## Sequencing

1. Add `triggersOnProjectileContact` (declaration, definition, Doxygen) and its unit test. Builds alone.
2. Rewrite the pair loop per Design, replace the `\detail`, and update or delete existing tests that pinned the rewind (`hit_t`-position) behaviour for continuing rounds. Report each deleted test in the commit message.
3. Smoke tests and the freeze tests.

Runs serially after PLAN-client-actions. PLAN-flag-hit-volume-and-mass must wait for this one (same loop). Parallel-safe with PLAN-hud-findings, PLAN-client-session-fixes, PLAN-loadout-weapon-cards and PLAN-server-view-policy (disjoint files). Not parallel with PLAN-projectile-map-edge (`projectile.cpp`).

## Open questions

None. Decided with the developer 2026-09-26: the rule applies to every projectile pair, not only the flag.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
