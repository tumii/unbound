# PLAN-physical-damage: impacts with the world and between suits damage armor

Status: ready
High pair: no
Backlog source: docs/backlog/add-physical-damage.md
Concept sources: csvs/unbound - numbers - armors.csv rows "mass [kg],100,300,700", "armor [hitpoints],500,1500,3500", "relative air drag,1,2,4"; csvs/unbound - movement.csv rows "general,everything modeled in terms of forces, impulses, friction etc. no bandaids/artificial limits", "achivable speeds?,on good routes in ctf >300[kp/h] are achievable (at cost of health and hard to keep, ofc)"; csvs/unbound - gameplay.csv row "middle ground,players will have a (small amount of) regenerating shield as well as hitpoints, which do not regenerate"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Movement energy that the simulation already throws away on an impact becomes armor damage: slamming into flat ground from high up, skiing head-on into a wall at speed, or two suits crashing mid-air hurts, while landing along a slope, grabbing a wall, jumping and casual bumps stay free. This makes the movement CSV's "at cost of health" true and keeps the "no bandaids" rule: the damage is read off the existing impact physics (energy dissipated), not a separate fall timer.

Draft (quoted): "suits shall be damaged (hitpoints, not shield) if large impulses hit them ... when hitting the ground/a structure, the non-converted part of the movement energy ... when hitting another player, a physically correct collision (elastischer stoss ohne drall) shall happen, damaging both parties dependent on their mass and velocity".

## Scope

- In:
  1. Surface impact damage: every `resolveImpactVelocity` / `resolveWallImpact` call inside `step()` (terrain ground and ceiling, region boundaries, structures and deployables including a ski grab, the pinch clip, the map-edge walls) contributes the kinetic energy it removes; the tick's sum becomes armor damage for that agent.
  2. Crash damage between two agents: `resolveAgentCollisions` computes the energy the pair exchange dissipates, splits it between the two (centre-of-mass rule, with an equal-halves alternative behind one constant) and damages each side's armor, credited to the other agent, subject to the friendly-fire rule.
  3. Swept agent-vs-agent detection so a 100 m/s ram cannot tunnel through the other capsule in one tick.
  4. Events and feed: `DamageSource::k_collision`, a `k_kill_detail_collision` kill detail, the kill-feed line "[killer] rammed [victim]". Surface-impact deaths read as today's environmental "k-ed out".
  5. The hurt ring direction (`recordDamageDirection`) for both kinds.
- Out (non-goals and follow-ups; do not add):
  - Crediting a wall/fall death to whoever knocked the victim into it (last-attacker credit window). Follow-up.
  - Any per-suit impact knob (restitution, damage scale, stiffness). Decided: none yet; suits differ through CSV mass, drag and the split rule only.
  - Changing restitution or any movement feel. `k_impact_bounce_fraction` stays 0.05 and is still the agents' crash restitution.
  - Damage to deployables, flags or projectiles from impacts; agent-vs-deployable crash damage.
  - Impact sounds, screen shake, HUD indicators beyond the existing hurt ring / armor bar.
  - De-duplicating the four file-local `massForSuitType` copies (`physics_world.cpp`, `explosion.cpp`, `projectile.cpp`, `grapple_step.cpp`). Use the one in `physics_world.cpp`; list the dedupe as a follow-up.
  - A runtime/config switch for the crash split. It is a `constexpr` constant (developer: "easy tuning flag"); flipping it is a rebuild.

## Current state

- `physics/physics_world.cpp`:
  - `resolveImpactVelocity(v, n, bounce)` (l.169) splits the into-surface component into a bounce `b = bounce·σ·v_n`, a redirect of `(v_n² − b²)(1 − σ)` into tangential energy, and loses the rest; σ = `v_n/|v|` (sine of the angle between velocity and surface). The kinetic energy it removes per kg is therefore `½(v_n² − b²)·σ ≈ ½|v|²σ³`.
  - `resolveWallImpact` (l.303) does the same on the horizontal part only.
  - `step()` calls them at: map-edge clamps (l.1050–1062), `resolve_against_face` lambda (l.1080–1102, all three branches incl. the grab), the pinch clip (l.1206), the ceiling (l.1231) and the ground (l.1236).
  - `resolveAgentCollisions(std::vector<PlayerState>*)` (l.344): end-of-tick `capsuleCapsuleOverlap` only, push-apart by inverse mass, `resolveBodyCollision(..., k_impact_bounce_fraction)`. No damage, no sweep. 5 uses in `physics_world_test.cc`, one call in `world_step.cpp:414`.
  - `applyArmorDamage` (armor only, no-op under spawn hold), `recordDamageDirection`, `damageLands` (friendly-fire rule) all exist in `physics_world.hpp`.
- `physics/world_step.cpp`: agents are stepped in `prev.agents` order into `next.agents` (l.148–160, same index, nothing added or removed until the death prune at l.634); damage events collect in `local_damage`; deaths are attributed to the last `amount > 0` event, default `k_environment`.
- `physics/events.hpp`: `DamageSource { k_projectile, k_explosion, k_melee, k_environment }`; no emitter of `k_environment` exists today.
- `server/game_server.cpp:704–717` maps `DeathEvent::cause` to `MatchEventData::detail` (`k_kill_detail_melee` 250, `k_kill_detail_environment` 251, in `world/match_event.hpp`); `ui/event_log.hpp` `eventLogLineFor` renders the kill line.
- `physics/entity.cpp` `airDragAccel`: `a = −c·|v|·v` in 3D, c = 2e-6, 4e-6, 8e-6 /mm → terminal fall speeds L 70.0, M 49.5, H 35.0 m/s.
- `physics/state.hpp` precedent for a per-tick transient that never rides the wire: `melee_requested_this_tick` (l.343–346).
- `physics/collision.hpp`: `chooseSweepSubstepCount`, `sweptSphereCapsuleOverlap`, `capsuleCapsuleOverlap` exist; no swept capsule-vs-capsule.
- ISSUES/STATUS: nothing on fall or crash damage (searched "fall damage", "impact damage", "ram", "collision damage").

## Design

### Model

Specific energy `e` is energy per kg (J/kg = m²/s²).

- **Surface:** `e_surface = ½(|v_before|² − |v_after|²)` per `resolve*` call, floored at 0, summed over the tick. With today's model this is `≈ ½|v|²σ³`: head-on loses everything, a landing along the slope almost nothing.
- **Crash between agents a, b** along contact normal `n` (b → a), closing speed `w = −dot(v_a − v_b, n)` (> 0 when approaching), restitution `r = k_impact_bounce_fraction`, total mass `M = m_a + m_b`:
  - `k_center_of_mass` (default): each body dissipates its own normal kinetic energy in the centre-of-mass frame: `e_a = ½(1 − r²)(w·m_b/M)²`, `e_b = ½(1 − r²)(w·m_a/M)²`. The rigid ground is the `m_b → ∞` limit, so a crash into a standing Heavy approaches a wall hit for a Light.
  - `k_equal_halves` (alternative, one-constant flip): the pair's total `E = ½·(m_a m_b/M)(1 − r²)w²` split in halves: `e_a = E/(2 m_a)`, `e_b = E/(2 m_b)`.
  - Both conserve the total: `m_a e_a + m_b e_b = ½·(m_a m_b/M)(1 − r²)w²`.
- **Damage (armor only, never shield):** `hp = min(armor_max, floor(armor_max · max(0, e − e_safe) / (e_lethal − e_safe)))` with `e_safe = ½·k_impact_safe_speed²`, `e_lethal = ½·k_impact_lethal_speed²`. Because the CSV gives every suit 5 hp/kg (500/100, 1500/300, 3500/700), this equals `k · m · (e − e_safe)` with one `k = 1/180 hp/J` for all suits, i.e. it is energy-proportional. Written in the armor-fraction form so "a head-on hit at the lethal speed removes the full armor" holds by construction.

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `k_impact_safe_speed` | 15 m/s | developer decision 2026-09-23. Above the 12 m/s fresh-grab cap (`k_attach_grab_max_normal_speed`), so a wall grab never hurts; a 10 m drop (≤ 14 m/s) is free | `physics/impact_damage.hpp` |
| `k_impact_lethal_speed` | 45 m/s | developer decision 2026-09-23 | `physics/impact_damage.hpp` |
| `k_crash_energy_split` | `CrashEnergySplit::k_center_of_mass` | developer decision 2026-09-23 ("use com ke, but keep the equal halves as easy tuning flag") | `physics/impact_damage.hpp` |
| crash restitution | `k_impact_bounce_fraction` (0.05), unchanged | existing, `constants.hpp` | unchanged |
| masses, armor | CSV via `suit.hpp` | armors CSV | unchanged |

Expected outcomes, hand-computed from the closed forms above (the playtest reference; **tests must not pin these**). Armor % lost, Light / Medium / Heavy; fall speeds include drag:

| Drop (impact speed m/s) | straight, flat | straight, 30° slope | 45°, flat | 45° down a 30° slope | 45° into a 30° upslope |
|---|---|---|---|---|---|
| 10 m (13.9/13.7/13.5) | 0 | 0 | 0 | 0 | 0 |
| 20 m (19.4/19.0/18.3) | 8/8/6 | 1/1/0 | 0 | 0 | 6/6/4 |
| 50 m (29.8/28.4/26.0) | 37/32/25 | 20/17/12 | 5/3/1 | 0 | 32/28/21 |
| 100 m (40.2/36.8/31.3) | 77/63/42 | 46/36/23 | 19/14/7 | 0 | 69/55/37 |
| 200 m (52.0/44.2/34.3) | dead/96/53 | 85/58/30 | 41/26/11 | 0 | dead/86/46 |

The Heavy cannot die from free fall (terminal 35 m/s ≈ 56 %). Skiing into a wall, every suit: 30 m/s head-on 38 %, 45° 5 %; 50 m/s head-on dead, 45° 37 %; 83 m/s (300 km/h) 20° glancing 3 %. Crashes (centre-of-mass): any pair closing at ≤ 20 m/s: 0, except Light vs Heavy at 20 m/s: Light 4 %; Heavy 40 m/s into a standing Light: Light 55 %, Heavy 0; Light 100 m/s into a standing Heavy: Light dead, Heavy 0; Light 100 m/s vs Heavy intercepting at 20 m/s: Light dead, Heavy 0. With `k_equal_halves` the last two give the Heavy 22 % and 37 %. A Heavy dashing straight down into flat ground (32 m/s dash) loses about 45 %.

### Modules and files

- `core/units.hpp`: add `using SquareMeterPerSecondSquaredF64 = mp_units::quantity<mp_units::square(mp_units::si::metre) / mp_units::square(mp_units::si::second), double>;` (specific energy; `Speed * Speed` converts to it implicitly). If mp-units spells the reference differently, use whatever reference `Speed{} * Speed{}` yields and keep the alias name.
- **New** `physics/impact_damage.hpp` (`:types` hdrs, header-only, deps `core` only, like `shock.hpp`): `CrashEnergySplit`, the three constants, `surfaceImpactEnergy`, `impactHitpoints`, `CrashEnergies`, `crashEnergies`. Data and formula leaf; no `constants.hpp` include (the restitution is a parameter).
- `physics/suit.hpp`: add `suitArmorMax(SuitType)`, same shape as `suitRadiusMm`.
- `physics/collision.hpp/.cpp`: add `sweptCapsuleCapsuleOverlap`.
- `physics/events.hpp`: `DamageSource::k_collision` appended (after `k_environment`); update the `DamageEvent`/`DeathEvent` docs (see API).
- `physics/state.hpp`: transient `std::int32_t impact_hitpoints_this_tick = 0;` after `melee_requested_this_tick`, doc "Transient ... Never rides the wire". Grep every mention of `melee_requested_this_tick` in `sync/` and tests and treat the new field the same way (not encoded, not decoded).
- `physics/physics_world.cpp` `step()`: a local `SquareMeterPerSecondSquaredF64 impact_energy{}`; wrap every call listed in Current state as `Vec3<Speed> const before = new_v; new_v = resolve...(...); impact_energy += surfaceImpactEnergy(before, new_v);`. At the end: `out.impact_hitpoints_this_tick = impactHitpoints(Suit::armorMax(), impact_energy);`. No other call contributes (`rotateVelocityOntoFace`, `applyGripBrake`, friction, drag, carve bleed are not impacts). Every early-return path of `step()` leaves the field 0.
- `physics/world_step.cpp`, inside the agent loop right after `stepped.timestamp = next.tick;`: if `stepped.impact_hitpoints_this_tick > 0`, `removed = applyArmorDamage(stepped, hp, next.tick)`; if `removed > 0`: `recordDamageDirection(stepped, prev_velocity_mm_s − stepped_velocity_mm_s)` (the tick's velocity change reversed points at the surface) and push `DamageEvent{id, id, removed, stepped.position, stepped.velocity, 0 kg, DamageSource::k_environment}` into `damage_out`. `impactor_mass = 0` keeps `applyFlagHits` from kicking a flag (it skips mass ≤ 0).
- `physics/physics_world.hpp/.cpp` `resolveAgentCollisions`: new signature (API below). Call site `world_step.cpp:414` becomes `resolveAgentCollisions(&next.agents, prev.agents, next.tick, damage_out, next.friendly_fire);`. Update the 5 uses in `physics_world_test.cc` to the new signature (pass the agents themselves as `tick_start` to keep their meaning).
- `world/match_event.hpp`: `inline constexpr std::uint8_t k_kill_detail_collision = 252;`.
- `server/game_server.cpp` `advanceMatchPhase`: `case DamageSource::k_collision: detail = k_kill_detail_collision;`.
- `ui/event_log.hpp` `eventLogLineFor`: a `k_kill` with `detail == k_kill_detail_collision` and `subject != other` renders segments `[other][" rammed "][subject]`, tone exactly as the ordinary kill line. `killWeaponName` unchanged.

Dependency edges: none new at package level (`physics:types` → `core` already exists; `ui` → `world` exists). `impact_damage.hpp` is added to the `:types` `hdrs` list in `physics/BUILD.bazel`.

Threads: all changes run inside `stepWorld` on the physics thread (server, host, local, and the predicting client, which also runs `stepWorld`). No wire change: the transient never rides; `MatchEventData::detail` is already a byte; `DamageEvent` is not on the wire (hit confirmations read `source_owner`/`target_agent`/`amount` server-side, so a ram also confirms a hit to the rammer, which is intended).

### Public API sketch

```cpp
// core/units.hpp
/// \brief Specific energy (energy per unit mass, J/kg == m^2/s^2); `Speed * Speed` converts to it.
using SquareMeterPerSecondSquaredF64 = /* see Modules */;

// physics/impact_damage.hpp
/// \brief How a crash between two agents shares the kinetic energy it dissipates.
/// \detail `k_center_of_mass`: each body loses its own normal kinetic energy in the pair's
///   centre-of-mass frame (the lighter body takes more, per kg by the square of the mass ratio).
///   `k_equal_halves`: the pair's total loss is halved between them (per kg the lighter body
///   takes more by the plain mass ratio).
enum class CrashEnergySplit : std::uint8_t { k_center_of_mass, k_equal_halves };

/// \brief Head-on impact speed at and below which an impact removes no armor, every suit.
inline constexpr Speed k_impact_safe_speed = 15.0 * m / s;
/// \brief Head-on impact speed whose specific energy removes a suit's full armor, every suit.
inline constexpr Speed k_impact_lethal_speed = 45.0 * m / s;
/// \brief The split `resolveAgentCollisions` uses (developer tuning flag).
inline constexpr CrashEnergySplit k_crash_energy_split = CrashEnergySplit::k_center_of_mass;

/// \brief Kinetic energy per kg an impact resolution removed: `½(|before|² − |after|²)`, floored
///   at 0 (a resolution that left the body as fast or faster removed nothing).
/// \detail Depends only on the two magnitudes. Fed with `before` and
///   `resolveImpactVelocity(before, n)` it is ≈ `½|before|²·σ³` (σ = sine of the angle between
///   `before` and the surface): all of `½|before|²` minus the bounce for a head-on hit, 0 for motion
///   along the surface or away from it. Pure.
[[nodiscard]] SquareMeterPerSecondSquaredF64 surfaceImpactEnergy(Vec3<Speed> const& before,
                                                                 Vec3<Speed> const& after);

/// \brief Armor hitpoints an impact of specific energy `dissipated` removes from a suit whose full
///   armor is `armor_max`.
/// \pre `armor_max >= 0`.
/// \detail With `e_safe = ½·k_impact_safe_speed²` and `e_lethal = ½·k_impact_lethal_speed²`:
///   0 for `dissipated <= e_safe` (including negative); `armor_max` for `dissipated >= e_lethal`;
///   in between `floor(armor_max · (dissipated − e_safe) / (e_lethal − e_safe))`. Never above
///   `armor_max`, never negative, non-decreasing in `dissipated` and in `armor_max`; 0 for
///   `armor_max == 0`. The result is a demand, not what is removed: `applyArmorDamage` applies it.
[[nodiscard]] std::int32_t impactHitpoints(std::int32_t armor_max,
                                           SquareMeterPerSecondSquaredF64 dissipated);

/// \brief Specific energy each body of a crashing pair dissipates.
struct CrashEnergies {
    SquareMeterPerSecondSquaredF64 a{};
    SquareMeterPerSecondSquaredF64 b{};
};

/// \brief The specific energy bodies a and b each dissipate when their velocities are exchanged
///   along `normal` (pointing from b toward a) with `restitution`, shared by `split`.
/// \pre `mass_a > 0`, `mass_b > 0`; `normal` is a unit vector; `0 <= restitution <= 1`.
/// \detail With closing speed `w = −dot(velocity_a − velocity_b, normal)`: `{0, 0}` when
///   `w <= 0` (separating or at rest relative to each other). Otherwise, `M = mass_a + mass_b`:
///   `k_center_of_mass` gives `a = ½(1 − r²)(w·mass_b/M)²`, `b = ½(1 − r²)(w·mass_a/M)²`;
///   `k_equal_halves` gives `a = E/(2·mass_a)`, `b = E/(2·mass_b)` with
///   `E = ½(mass_a·mass_b/M)(1 − r²)w²`. Either way `mass_a·a + mass_b·b == E` (the total the
///   exchange dissipates), both are 0 at `restitution == 1`, the tangential relative velocity
///   plays no part, and adding the same velocity to both bodies changes nothing. Equal masses give
///   `a == b` under either split. Pure.
[[nodiscard]] CrashEnergies crashEnergies(Vec3<Speed> const& velocity_a, KilogramF64 mass_a,
                                          Vec3<Speed> const& velocity_b, KilogramF64 mass_b,
                                          Vec3<double> const& normal, double restitution,
                                          CrashEnergySplit split);

// physics/suit.hpp
/// \brief `suit`'s own `armorMax()` -- the runtime-SuitType twin of `suitRadiusMm`.
[[nodiscard]] constexpr std::int32_t suitArmorMax(SuitType suit);

// physics/collision.hpp
/// \brief Sweeps two capsules, each axis endpoint translating linearly from its start to its end
///   pose over the tick, and reports the first substep at which they overlap.
/// \detail Substep count from `chooseSweepSubstepCount(|relative displacement of the centres|,
///   radius_a + radius_b)`; samples t = 0, 1/N, ..., 1 in order and stops at the first overlap by
///   `capsuleCapsuleOverlap`. `hit_t` (0 if already overlapping at the start), `normal` (from b's
///   axis toward a's) and `penetration` are filled only on a true return and equal what
///   `capsuleCapsuleOverlap` reports for the two poses at `hit_t`. Catches two capsules that pass
///   through each other within the tick while overlapping at neither end. False, outputs
///   untouched, when no sample overlaps.
bool sweptCapsuleCapsuleOverlap(Vec3<Length> const& bottom_a_start, Vec3<Length> const& bottom_a_end,
                                Vec3<Length> const& top_a_start, Vec3<Length> const& top_a_end,
                                Length radius_a, Vec3<Length> const& bottom_b_start,
                                Vec3<Length> const& bottom_b_end, Vec3<Length> const& top_b_start,
                                Vec3<Length> const& top_b_end, Length radius_b, double* hit_t,
                                Vec3<double>* normal, Length* penetration);

// physics/physics_world.hpp
/// \brief Resolves contact between the agents on the field, pairwise, and damages both sides of
///   every crash.
/// \pre `agents` and `damage_out` non-null.
/// \detail Pairs (i < j) in `*agents` order. Each agent's tick-start pose is the `position` of the
///   element of `tick_start` with the same `agent_id` (its own current position when none
///   matches, i.e. no sweep for it). A pair already overlapping at its end poses is handled as
///   before: pushed apart along the contact normal by inverse mass. Otherwise, if
///   `sweptCapsuleCapsuleOverlap` finds a contact during the tick, both are moved to their poses
///   at `hit_t` and then pushed apart the same way, so two agents never pass through each other.
///   For a contacted pair, `crashEnergies(v_a, m_a, v_b, m_b, n, k_impact_bounce_fraction,
///   k_crash_energy_split)` is taken from the pre-exchange velocities, then the velocities are
///   exchanged by `resolveBodyCollision` (restitution `k_impact_bounce_fraction`) exactly as
///   before. Each side X hit by the other side O then, only when `damageLands(O.agent_id,
///   O.team_id, X, friendly_fire)`, takes `applyArmorDamage(X, impactHitpoints(
///   suitArmorMax(X.suit_type), e_X), now)`; when that removed > 0 hitpoints, X's hurt direction
///   is recorded toward O's capsule centre (`recordDamageDirection`) and
///   `DamageEvent{O.agent_id, X.agent_id, removed, X.position, X.velocity (after the exchange),
///   0 kg, DamageSource::k_collision}` is appended to `*damage_out`. The physical exchange happens
///   whether or not damage lands (friendly fire off between teammates: they bounce, unhurt).
///   Shield is never touched; a spawn-held agent takes nothing (`applyArmorDamage`'s rule).
///   Closing speed at or below `k_impact_safe_speed` damages neither side under either split.
///   Pure over its arguments.
void resolveAgentCollisions(std::vector<PlayerState>* agents,
                            std::vector<PlayerState> const& tick_start, TickPoint now,
                            std::vector<DamageEvent>* damage_out, bool friendly_fire);

// physics/state.hpp (PlayerState)
/// Transient, recomputed fresh every tick (same spirit as melee_requested_this_tick): the armor
/// hitpoints this tick's step() demands for the surface impacts it resolved,
/// `impactHitpoints(armorMax, sum of surfaceImpactEnergy over every impact resolution this
/// tick)`; 0 when none. Applied (and turned into a DamageEvent) by stepWorld. Never rides the wire.
std::int32_t impact_hitpoints_this_tick = 0;

// physics/events.hpp
/// ... k_environment: a surface impact (fall, wall, ceiling, structure, map edge); the
///   DamageEvent has `source_owner == target_agent`, `position` the agent's post-step position,
///   `velocity` its post-impact velocity, `impactor_mass` 0.
///   k_collision: a crash with another agent; `source_owner` is the other agent, `position` the
///   damaged agent's position, `velocity` its velocity after the exchange, `impactor_mass` 0.
enum class DamageSource : std::uint8_t { k_projectile, k_explosion, k_melee, k_environment, k_collision };

// world/match_event.hpp
/// \brief `MatchEventData::detail` for a k_kill whose fatal damage was a crash with another agent
///   (`DamageSource::k_collision`); a self-kill still reads k_kill_detail_environment.
inline constexpr std::uint8_t k_kill_detail_collision = 252;

// ui/event_log.hpp eventLogLineFor, added bullet in its \detail:
///   - k_kill, subject_agent != other_agent and detail == k_kill_detail_collision: segments
///     [other][" rammed "][subject] (name segments carry their ids, no weapon segment); tone as
///     the ordinary kill line.
```

`stepWorld`'s own doc (`physics/physics_world.hpp` / `world_state.hpp` wherever it is documented) gains one sentence: after stepping each agent, a positive `impact_hitpoints_this_tick` is applied with `applyArmorDamage` at the world tick and, when it removed hitpoints, reported as a `k_environment` DamageEvent with the agent as its own source; an agent brought to 0 armor this way dies this tick with `DeathEvent{victim, victim, k_environment}` (unless a later damage event this tick is attributed).

## Acceptance criteria

1. For every suit, a body moving straight down onto flat terrain at `0.9 × k_impact_safe_speed` or slower loses no armor and no shield (the margin covers the gravity the impact tick itself adds before the ground clamp); faster than `k_impact_lethal_speed / sqrt(1 − 0.05²)` (use 47 m/s) it dies that tick with a `DeathEvent` whose `killer == victim` and `cause == k_environment`.
2. For every suit, the same impact speed straight down onto flat ground removes at least as much armor fraction as arriving at 45° to the ground, and arriving tangent to a slope removes none.
3. Shield is never reduced by an impact of either kind.
4. Walking, running, jumping (incl. repeated jumps) and a ski grab at or below `k_attach_grab_max_normal_speed` for 10 s on flat terrain and against a structure wall remove no armor, every suit.
5. A skiing body hitting a structure wall head-on at 30 m/s loses armor (> 0, < full) and emits a `k_environment` DamageEvent; the same speed at 20° to the wall loses none.
6. Two agents closing at `k_impact_safe_speed` or less take no damage, every suit pair.
7. In any damaging crash between different suits, the lighter one loses at least as large a fraction of its armor as the heavier one.
8. A Light at 100 m/s into a standing Heavy: the Light dies with `DeathEvent{killer = Heavy's id, cause = k_collision}`; the Heavy is not pushed through or past the Light's start-of-tick side (no tunnelling).
9. Two Lights approaching head-on at 100 m/s each, placed so they would swap sides within one tick with no overlap at either end pose, do not pass through each other.
10. Friendly fire off, same numbered team: a damaging-speed crash exchanges velocities as before and removes no armor from either; friendly fire on, or FFA team 0: it does.
11. A spawn-held agent takes no impact damage of either kind.
12. The kill feed shows "[killer] rammed [victim]" for a crash kill and "[victim] k-ed out" for a fall/wall death.
13. `k_crash_energy_split` flipped to `k_equal_halves` builds and passes the whole suite unchanged (no test depends on which split is active).
14. `replay_test` (determinism) passes; `scripts/dependency-graph.sh --check` passes.

## Test contract

The tester works from the headers. Relations, not literals; never assert the table values in Design, `k_impact_*` values, or the exact hitpoints of a mid-range hit.

**`surfaceImpactEnergy(before, after)`**
- Classes: `after == before` → 0; `|after| > |before|` → 0 (floored); `after = resolveImpactVelocity(before, n)` for head-on `before` → within 1 % of `½|before|²`; `before` tangent to or leaving the surface → 0; grazing at angle θ removes less than head-on at the same speed, strictly decreasing as θ shrinks (e.g. 90°, 45°, 20°).
- Boundaries: zero vectors → 0.
- Result depends only on magnitudes: rotating both vectors changes nothing.

**`impactHitpoints(armor_max, e)`**
- Classes: `e < 0`, `0`, `e_safe` → 0; `e_lethal` → exactly `armor_max`; above `e_lethal` → `armor_max`; strictly between → in `(0, armor_max)` once above `e_safe` by more than one hitpoint's worth.
- Monotonic non-decreasing in `e` and in `armor_max`; `armor_max == 0` → 0; for every suit's `suitArmorMax`, the result never exceeds it.
- Precondition violation `armor_max < 0`: undefined, not tested.

**`crashEnergies(...)`** (test both splits explicitly)
- Separating (`w < 0`) and `w == 0` → `{0, 0}`.
- `restitution == 1` → `{0, 0}`.
- Conservation: `mass_a·a + mass_b·b == ½(mass_a mass_b/(mass_a+mass_b))(1 − r²)w²` (relative tolerance 1e-9), both splits.
- Equal masses → `a == b`, both splits.
- `k_center_of_mass`: `a/b == (mass_b/mass_a)²`; `k_equal_halves`: `mass_a·a == mass_b·b`.
- Galilean invariance: adding the same velocity to both → identical result; tangential relative velocity (perpendicular to `normal`) → no change.
- Symmetry: swapping a and b and negating `normal` swaps the outputs.
- Preconditions (non-positive mass, non-unit normal, restitution outside [0, 1]): undefined, not tested.

**`suitArmorMax`**: equals `LightSuit::armorMax()` etc. for each enumerator (relation to the class, not the CSV literal).

**`sweptCapsuleCapsuleOverlap`**
- Overlapping at the start → true, `hit_t == 0`.
- Pass-through within one tick, overlapping at neither end → true, `0 < hit_t < 1`.
- Parallel motion never closer than the radii sum → false, outputs untouched.
- At the returned `hit_t`, `capsuleCapsuleOverlap` on the interpolated poses returns true with the same normal (b → a) and penetration.
- Stationary pair (start == end) agrees with `capsuleCapsuleOverlap`.

**`resolveAgentCollisions`**
- Non-contacting agents: unchanged, no events.
- Every suit pair closing at ≤ `k_impact_safe_speed`: no events, armor unchanged (velocities still exchange as before).
- Damaging crash: each damaged side gets exactly one `k_collision` event with `source_owner` = the other agent and `amount` = its armor drop; shield unchanged; the lighter side's armor fraction lost ≥ the heavier's.
- Tunnelling (acceptance 9, and a Light-vs-Heavy variant): ordering along the approach axis is preserved after the call.
- Friendly fire: same numbered team with `friendly_fire == false` → velocities exchanged, no events; with `true` → events; team 0 → events.
- Spawn-held target → no armor change, no event for it.
- `tick_start` with no matching id → behaves as the pre-plan end-pose check.
- Momentum along the normal is conserved by the call (existing property, keep it pinned).

**`step()` / `stepWorld` (through `testing/map_fixtures.hpp` flat, slope and box builders; `testing/net_test_util.hpp` factories)**
- Acceptance 1, 2, 4, 5, 11 as written, for each of the three suits.
- The surface-impact DamageEvent has `source_owner == target_agent`, `source == k_environment`, `amount` == the armor drop, `impactor_mass == 0`.
- `impact_hitpoints_this_tick` is 0 on a tick with no impact.
- A flag lying next to a body that takes surface-impact damage is not kicked (no velocity change on the flag).

**Server / UI**
- `GameServer`: a crash kill produces `MatchEventData{k_kill, detail = k_kill_detail_collision}` with the other agent as killer and a kill credited in stats; a fall death produces `detail = k_kill_detail_environment`, no kill credited.
- `eventLogLineFor`: the collision kill line concatenates to "[killer name] rammed [victim name]" with id-carrying name segments; the environment line is unchanged.

**Smoke (end to end):** a `GameServer` on a flat fixture map with a Light and a Heavy; the Light is given 100 m/s toward the standing Heavy one tick from contact; tick until contact. Expect: the Light is gone from `world().agents`, one `k_kill` match event with `detail == k_kill_detail_collision` and the Heavy as killer, the Heavy's armor fraction lost ≤ the Light's, and the Heavy still on the field.

Do not test: the constant values, the Design tables, which split is active, hitpoint amounts for mid-range impacts, the exact hurt-ring yaw.

## Playtest steps

Local play (`./play`, then local game), map `testbed` unless stated, HUD speed readout on.

1. Light, Medium, Heavy each: run, jump repeatedly, ski-grab a wall, bump into a bot at walking speed for 30 s. Correct: armor bar never moves. Wrong: any armor loss.
2. Each suit: jet up as high as the energy allows and drop onto flat ground without jetting. Correct: no or a sliver of armor loss (≤ 10 %). Over-corrected: nothing ever hurts even from the highest reachable point on a big map (step 3).
3. `katabatic_t2` (or the map with the highest reachable terrain): from the highest point, fall onto flat ground straight, then again landing along a downslope. Correct: straight hurts clearly (Light more than Heavy per bar); along the slope costs nothing. Wrong: a slope landing hurts, or a straight landing at 35+ m/s shown speed is free.
4. Ski at 30+ m/s shown speed head-on into a structure wall, then at a shallow angle. Correct: head-on costs a large chunk (roughly a third at 30 m/s), shallow costs nothing. Also ski along bumpy terrain at top speed for 30 s: no chipping. If bumpy terrain chips armor, note map and speed.
5. Map edge: ski into the play-area boundary at 30+ m/s. It is a solid wall and hurts like one; judge whether that feels fair given the boundary grid is visible.
6. Host + one joined client (or bots): as a Light, dash/jet into a standing Heavy at the highest speed you can reach. Correct (centre-of-mass split): the Light suffers badly, the Heavy barely or not at all; feed reads "X rammed Y" on a kill. Then flip `k_crash_energy_split` to `k_equal_halves` in `physics/impact_damage.hpp`, rebuild, repeat, and report which split feels right.
7. Same team with friendly fire off: crash hard into a teammate. Correct: both bounce, neither loses armor.
8. Heavy: dash straight down near the ground. Expected ~45 % loss; report whether that is acceptable or the Heavy dash should be exempted (follow-up, not in this plan).

## Sequencing

Each step builds and passes `bazel test //...` on its own.

1. `core/units.hpp` alias; new `physics/impact_damage.hpp` + its `:types` `hdrs` entry; `suitArmorMax` in `suit.hpp`; `impact_damage_test.cc` (new `cc_test` in `physics/BUILD.bazel`). Nothing calls it yet.
2. `sweptCapsuleCapsuleOverlap` in `collision.hpp/.cpp` + tests in `collision_test.cc`.
3. `DamageSource::k_collision` (events.hpp docs), `k_kill_detail_collision` (match_event.hpp), the `game_server.cpp` switch arm, the `event_log.hpp` line + tests. Must be one step: the enum value breaks the exhaustive switch otherwise.
4. `PlayerState::impact_hitpoints_this_tick`, `step()` accumulation, `stepWorld` application + surface tests. Run the full suite: an existing test that asserts unchanged armor after a body lands faster than `k_impact_safe_speed` is now wrong by design. Change that test's expectation (or its drop height, if the drop is incidental to what it tests), never the constants, and list each such test in the report.
5. `resolveAgentCollisions` new signature, sweep and damage; `world_step.cpp` call site; the 5 existing test uses; crash tests; server smoke test.
6. Docs are the orchestrator's (STATUS "Physics" section, PLAYTEST from the steps above, ISSUES follow-ups below).

Parallel: disjoint from plans that do not touch `physics_world.cpp`, `world_step.cpp`, `state.hpp`, `events.hpp`, `event_log.hpp` or `game_server.cpp`'s `advanceMatchPhase`. Not parallel with any movement or damage plan.

Follow-ups for ISSUES when this lands: last-attacker credit for a knocked-into-wall death; per-suit impact knob after playtest; de-duplicate `massForSuitType` (4 copies) behind `suit.hpp`; Heavy-dash self-damage verdict (playtest 8); map-edge wall damage verdict (playtest 5); crash split verdict (playtest 6).

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
