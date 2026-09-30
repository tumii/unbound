# PLAN-mortar-arming: 1 s bounce window, no blast before 0.5 s, a quarter less bounce

Status: ready
High pair: no
Backlog source: the developer's request of 2026-10-01 in the planning conversation: "Balance: set mortar bounce window from 2 to 1 s and never explode before .5s, also the bounce factor (how much it jumps up after it hits the ground) could be reduced by 25%".
Developer decision 2026-10-01 (planning): a shell younger than 0.5 s that touches an agent deals its kinetic direct-hit damage and bounces off the capsule with no blast.
Concept sources: `csvs/unbound - gunplay.csv` row `,mortar,l,high-arced non-aerodynamic,250,slow-,high (huge burst),huge,none,"heavy armor only, explodes on impact after min 2[s]",,`.
This plan deliberately departs from its "min 2[s]" on the developer's word of 2026-10-01. The CSV is human-owned; the orchestrator reminds the developer to update that row.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

The mortar shell bounces for 1 s instead of 2 s, so it detonates sooner where it lands. It can never blow up in the shooter's face or on a point-blank enemy in its first half second. It hops a quarter lower after a ground contact.

## Scope

- In:
  - `weapon::Fuse` gains `arm_delay`; the mortar row: `bounce_window` 1 s, `arm_delay` 0.5 s.
  - `ContactRule::armed`; an unarmed round never triggers: no proximity, no hard fuse, and an agent contact bounces it off (kinetic damage, no blast).
  - Mortar shell restitution 0.2 → 0.15.
- Out:
  - No other weapon gets an `arm_delay` (the table test below keeps it mortar-only by data, not by code).
  - No change to mortar damage, blast, speed, hard fuse (20 s) or proximity radius.
  - No change to projectile-projectile contact: an unarmed shell is inside its bounce window, and `triggersOnProjectileContact` is already false there.

## Current state

- `unbound/common/weapon/fuse.hpp`: `Fuse {bounce_window, fuse_after_impact, hard_fuse, proximity_radius}`; mortar row `{bounce_window = 2 s, hard_fuse = 20 s, proximity_radius = 900 mm}`.
- `unbound/common/weapon/projectiles.hpp`: `k_mortar_shell` row `.restitution = 0.2`, mass 10 kg, radius 150 mm.
- `src/unbound/physics/projectile.hpp` `ContactRule` / `contactRule(p, now)`: `k_bouncy` bounces while `age < bounce_window`, then has `proximity_radius`; `hard_fuse_due` once `age >= hard_fuse`.
- `src/unbound/physics/projectile.cpp` `resolveProjectileCollisions` (l. ~740-925):
  - proximity pass, then the direct-hit pass;
  - direct-hit damage applies to every kind;
  - then `k_ball` bounces off the agent through `resolveBodyCollision(... restitution)` and `continue`s;
  - every other non-sticking round sets `should_despawn` (the blast).
- STATUS: the fuse and contact rule are described under the projectile/weapons sections (search "bounce_window").

## Design

- `Fuse::arm_delay : NanosecondI64` (default 0 = armed from launch). Doc: "no trigger of any kind before this age: surface contacts bounce, agent contacts bounce off with the direct-hit damage, no proximity or hard fuse".
- Mortar row:
  - `bounce_window = 1'000'000'000 ns` (developer 2026-10-01);
  - `arm_delay = 500'000'000 ns` (developer 2026-10-01);
  - `hard_fuse` and `proximity_radius` unchanged.
- `ContactRule::armed : bool` (default true). `contactRule` sets `armed = f == nullptr || age >= f->arm_delay`. While `!armed`: `proximity_radius = 0`, `hard_fuse_due = false`, and for `k_bouncy` `bounces = true`. Every other field as today.
- `resolveProjectileCollisions`, direct-hit pass: the existing `k_ball` branch (damage already applied, then `resolveBodyCollision`, push out along the normal, `continue`) also runs when `!rule.armed`. So an unarmed shell bounces off the capsule with its own restitution and moves the agent by the mass-aware exchange, like a ball.
- `k_mortar_shell` restitution: `0.15` (0.2 × 0.75, developer 2026-10-01). One number, read by both the ground/wall bounce (`resolveWallImpact`) and the agent bounce.

### Public API sketch

```cpp
// unbound/common/weapon/fuse.hpp
struct Fuse {
    /// k_bouncy: bounces freely this long; a k_bouncy weapon without a Fuse bounces for its
    /// whole lifetime
    NanosecondI64 bounce_window = 0 * ns;
    /// no trigger of any kind before this age: surface contacts bounce, an agent contact deals
    /// the direct-hit damage and bounces off, no proximity, no hard fuse; 0 = armed at launch.
    /// Never longer than bounce_window (pinned by fuse_test).
    NanosecondI64 arm_delay = 0 * ns;
    ...
};

// src/unbound/physics/projectile.hpp
struct ContactRule {
    ...
    bool armed = true;  ///< false before the weapon's Fuse::arm_delay: nothing triggers it
};

/// contactRule \detail gains: "`armed` is true iff `f` is absent or `age >= f->arm_delay`.
///   While not armed: `proximity_radius` is 0, `hard_fuse_due` is false and a `k_bouncy` round
///   bounces, whatever the other rules say."

/// resolveProjectileCollisions \detail gains: "A round whose contactRule is not `armed` that
///   touches an agent deals its direct-hit damage exactly as an armed one would, then bounces off
///   the capsule like a `k_ball` (resolveBodyCollision with its own restitution, pushed out along
///   the contact normal) and keeps flying; it is not despawned and makes no explosion."
```

## Acceptance criteria

1. A mortar shell that touches a surface before 1 s bounces. The first surface contact from 1 s on explodes it.
2. A mortar shell that touches an agent before 0.5 s damages that agent, bounces off and does not explode. From 0.5 s on, an agent contact explodes it as today.
3. No proximity detonation and no hard-fuse detonation before 0.5 s (proximity starts at the 1 s bounce window anyway).
4. The mortar row's restitution is 0.75× its previous value, so the same shell dropped on flat ground rebounds lower than with the previous value (`resolveWallImpact` is not linear in the fraction, so only "lower" is promised).
5. Every other fused weapon behaves exactly as before (their `arm_delay` is 0).

## Test contract

- `contactRule`:
  - classes: mortar at age 0, just below `arm_delay`, at `arm_delay`, just below `bounce_window`, at `bounce_window`, at `hard_fuse`;
  - a grenade launcher row (no `arm_delay`) at age 0.
  - Assert `armed`, `bounces`, `proximity_radius > 0`, `hard_fuse_due` per class.
  - Read the boundaries from `extension<weapon::Fuse>(k_mortar)`, never literals.
- `fuse` table test (`unbound/common/weapon/` test next to the table): for every row, `arm_delay <= bounce_window`; `arm_delay > 0` only on rows whose behavior is `k_bouncy`.
- `resolveProjectileCollisions` / `stepWorld`:
  - (a) a mortar shell fired at an agent 3 m away (arrives well before `arm_delay`): the agent's armor drops, no `ExplosionEvent`, the shell still exists after the tick and moves away from the agent;
  - (b) the same at a range reached after `arm_delay` but inside `bounce_window`: an explosion;
  - (c) a shell resting on flat ground before 1 s bounces.
- Restitution: `projectile(k_mortar_shell).restitution` equals 0.75 × the value it replaces. State it as a relation in the test name/comment; the test may not assert `0.15`.
- Smoke: scene trace (`tools/scene_viewer:scene_trace`) or a `stepWorld` loop. A heavy fires the mortar at the ground 2 m ahead: no explosion before 0.5 s after launch; one explosion by the first ground contact after 1 s.
- Do not test: blast sizes, damage numbers, the mortar's muzzle speed.

## Playtest steps

1. Local, `testbed`, heavy with mortar.
   - Fire straight down at your feet. Correct: no blast on you; the shell hops away and goes off after it has bounced for about a second. Wrong: it explodes at once.
   - Fire at a wall 3 m away. Correct: it bounces back and explodes on the next contact after 1 s.
2. Fire at a bot standing 3 m away. Correct: the bot is hit and nudged, the shell bounces off and explodes a moment later where it lands.
3. Long lob onto flat ground. Correct: it hops noticeably lower than before and goes off within about a second of landing. Over-corrected: it barely leaves the ground and rolls.

## Sequencing

1. `Fuse::arm_delay` plus the mortar row plus the table test (builds alone; nothing reads it yet).
2. `ContactRule::armed` in `contactRule` plus its tests.
3. The direct-hit branch in `resolveProjectileCollisions` plus the `stepWorld` tests.
4. Restitution 0.15 plus the relation test; smoke.

Runs in parallel with PLAN-marker-turret-fixes (disjoint files) and every UI plan of 2026-10-01.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (contactRule's own `\pre` unchanged).
- [x] Every number has a source (developer 2026-10-01; CSV departure named).
- [x] No new dependency edge.
- [x] Simulation invariants hold.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
