# PLAN-flag-as-projectile: the free flag flies through the projectile kernel

Status: ready
High pair: yes (step kernel, flag pass, wire layout, feel changes)
Backlog source: none (developer, session 2026-09-25: "flag and ball entity normalization to projectile is desired"; decisions the same day, see Design "Decisions")
Concept sources: `csvs/unbound - numbers - weapons.csv` ",\"like in most modern shooter, grenades have their own slot and key. … On flag pickup, grenades are lost, throw key …\"" (the flag is thrown with the arm); `csvs/unbound - gametypes.csv` ",general,core mechanics as usual. …" (ctf); PLAN-flag-physics-2's developer decisions quoted in `physics/flag.hpp` (landing sticks, "flag should not have any bounce", same arm energy for the throw).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Today a thrown, dropped or unearthed flag has its own flight code in `physics/flag_step.cpp` (point mass, gravity, drag, a downward ground probe, no walls) and its own hit rules (a 1.5 m hit cylinder, 10 % push scales, a 20 m/s cap), parallel to the projectile kernel. This plan makes a free flag a projectile of a new weapon `k_flag_throw`. It flies, collides with walls and structures, is pushed by blasts and knocked by rounds through the same kernel as every other body. Only holding, planting, returning and capturing stay flag-specific. Last of the weapon chain; requires PLAN-weapon-behavior-everywhere merged.

## Scope

- In:
  1. **Table** (`unbound/common/weapon/`):
     - `impact_behavior.hpp`: new `ImpactBehavior::k_landing` (appended before `k_count`): bounces off walls and ceilings, comes to rest on its first floor-facing contact.
     - `weapon_type.hpp` / `weapons.hpp`: new `WeaponType::k_flag_throw` (appended before `k_count`): name `"flag_throw"`, display `"Flag"`, family `"flag"`, category `k_arm`, projectile `k_flag`, behavior `k_landing`, payload `k_none`, cooldown = the arm throwables' 300 ms (today's `armFireCooldownNs(k_flag)`), `launch_speed` 0 (the throw speed is derived, `flagThrowSpeed`), lifetime `k_infinite_lifetime`, firing `{.pellets = 0, .damage = 0 %}`.
     - `projectiles.hpp` row `k_flag`: mass 10 kg → 20 kg, air drag 1e-5/mm → 2e-5/mm, restitution 0 written explicitly (developer 2026-09-25). Radius stays 40 mm (the pole radius).
  2. **Kernel**: `ContactRule` gains `lands`. For `k_landing`, `bounces` and `lands` are both true. On a surface contact whose normal has `z >= k_walk_support_cos` a landing round comes to rest (`k_stuck`, velocity 0), and a `k_stuck` landing round never despawns by countdown. Any other contact bounces it with the body's restitution (0: the normal component is removed, it slides). Landing rounds take no part in the agent-hit and proximity passes (a flying flag passes through bodies, as today). The projectile-pair pass and the blast push treat the flag like any free projectile, with no scale and no cap.
  3. **Flag pass** (`physics/flag_step.*`): every way a flag becomes free (throw, carrier death or disappearance, forced conc/in-place drop, overcharge drop, unearthing) launches a flag projectile through one function. While `k_flying`, `FlagState::position`/`velocity` mirror that projectile each tick. When the projectile has come to rest the flag becomes `k_dropped` at that point and the projectile is removed; when the return timer runs out mid-flight the projectile is removed and the flag goes home. A planted (`k_dropped`) flag stays `FlagState`-only.
  4. **Unearthing** (developer 2026-09-25): a blast unearths a planted flag when its push on the flag, computed like the push on any projectile of the flag's body (same falloff, the weapon's push percent, the flag's 20 kg, no scale), meets today's `k_flag_unearth_min_delta_mm_s` and `k_flag_unearth_min_lift_mm_s`, with today's accumulation over the tick's blasts. The flag launches with that velocity. Direct hits never move a planted flag (as today).
  5. **One mass**: `flagThrowSpeed` and `flagCarryVelocityCorrection` read the `k_flag` body's mass and drag (developer 2026-09-25: 20 kg everywhere). A standing 45° throw now lands about half as far as today (roughly 8 m instead of about 16 m); the carrier is slowed nearly twice as hard (the flag's share `m_flag / (m_suit + m_flag)` of the pair's mass roughly doubles on every suit).
  6. **Deleted**: `stepFlyingFlag`, `flagSweptTouches`, `resolveProjectileFlagHits` and its zero-amount sentinel `DamageEvent`, the direct-hit half of `applyFlagHits` (the rest becomes `unearthPlantedFlags`), `k_flag_mass_kg`, `k_flag_air_drag_coeff`, `k_flag_hit_max_delta_mm_s`, `k_flag_explosion_impulse_scale`, `k_flag_direct_hit_scale`, and `k_flag_ground_probe_up_mm`/`_range_mm`/`_step_mm` if landing was their only reader.
  7. **Loadouts never hold `k_flag_throw`**: `fitsArmSlot` is false for it, so it appears in no loadout-screen option, config choice list or validated loadout, and `sanitizeLoadout` empties it.
  8. **Presentation**: a `k_flag`-body projectile is not drawn as a projectile, not given a trail, not shown as a minimap/browser shot and not sounded. The flag is drawn from `FlagState` as today.
  9. Wire: `FlagState` gains `launches`; `k_snapshot_format_version` +1.
- Out:
  - Capture, grab, return rules, the return timer, flag rendering beyond the mirrored position.
  - The ball: already a projectile (`k_ball_launcher` fires `ProjectileType::k_ball`); nothing to do. A carried game-mode ball (roughball) is a future plan.
  - Any cap, clamp or scale on the flag's velocity beyond what is listed here. Developer rule 2026-09-25: "always check with the developer before bandaids like upper limits are imposed". A coder who finds one necessary stops and reports instead of adding it.
  - Flag drop carrying the flag's own momentum into the carrier (unchanged: today's carry-load formula, with the new mass).

## Current state

(As left by PLAN-weapon-behavior-everywhere; re-read the headers first.)
- `src/unbound/physics/flag.hpp`: `FlagPhase {k_home, k_carried, k_flying, k_dropped}`, `FlagState {team_id, phase, stand, position (pole base), velocity, holder, return_remaining_ns}`, geometry (`k_flag_pole_height_mm` 3 m, `k_flag_pole_radius_mm` 40 mm, patch, stand, grab cylinder `k_flag_grab_radius_mm` 1.5 m / `k_flag_grab_half_height_mm` 3 m), `k_flag_mass_kg` 10 kg, `k_flag_com_height_mm`, `k_flag_air_drag_coeff` 1e-5/mm, `k_flag_hit_max_delta_mm_s` 20 m/s, `k_flag_explosion_impulse_scale` 0.1, `k_flag_direct_hit_scale` 0.1, `k_flag_unearth_min_delta_mm_s` 3 m/s, `k_flag_unearth_min_lift_mm_s` 2 m/s, `flagThrowSpeed()` (`launchSpeed(arm throw) * sqrt(grenade mass / k_flag_mass_kg)`), `flagCarryVelocityCorrection`, `k_flag_conc_speed_mm_s` 8 m/s, `k_flag_ground_probe_*`.
- `src/unbound/physics/flag_step.hpp/.cpp`: `advanceFlags` (carry, carrier-death drop as `k_flying` with zero velocity, `stepFlyingFlag`, return timer), `resolveFlagTouches` (capture/grab/return; a `k_flying` flag is never touched), `launchFlag` (throw from `throwOrigin` at `flagThrowSpeed()` + carrier velocity), `resolveProjectileFlagHits`, `applyFlagHits(next, damage_events, explosions)` (direct hits on flying flags, blasts on flying and planted flags, unearthing), `applyForcedFlagDrops` (conc: 8 m/s along the hit plus carrier velocity; in-place), `dropFlagsOfOverchargedCarriers`, `releaseFlagArm`.
- `src/unbound/physics/world_step.cpp` order: … throw loop (`launchFlag`) → `stepProjectile` loop → `carryAttachedProjectiles` → … `resolveProjectileCollisions` → `applyForcedFlagDrops` → `resolveProjectileFlagHits` → … explosions (`applyExplosionForce`, pushes free projectiles) → `dropFlagsOfOverchargedCarriers` → `advanceFlags` → `applyFlagHits` → `resolveFlagTouches` → death prune.
- `src/unbound/physics/projectile.hpp`: `ContactRule`/`contactRule`, `stepProjectile`, `resolveProjectileCollisions`; projectile ids `(agent_id << 32) | n`, deployable rounds `k_deployable_projectile_id_flag (1 << 63) | (id << 32) | n` (physics/deployable.hpp).
- `src/unbound/physics/constants.hpp` `k_walk_support_cos` = 0.5 (walkable cutoff, ~60°).
- `src/unbound/physics/loadout.hpp` `fitsArmSlot` (accepts every `isArmItemWeapon`).
- Renderers draw projectiles in `render/renderer.cpp` and `render/renderer3d_impl.cpp`; trails via `render/visuals.hpp` `TrailEntry`; overview shots `overview/overview.cpp`; projectile sounds `audio/sound.cpp`.
- ISSUES "Flag-physics-2 leftovers" (doc wording of the push scales): closed by deleting the scales.

## Design

### Decisions (developer, 2026-09-25)

Walls bounce the flag, floors plant it. A landed flag converts back to a `FlagState`-only `k_dropped`. Hits and blasts on a flying flag are the generic kernel's, with no scale and no cap. The flag body is 20 kg with double air drag, used everywhere (flight, blasts, throw speed, carry load). Blasts unearth a planted flag at today's thresholds. A new `k_flag_throw` weapon launches it. No caps without asking.

### Identity and ids

- The flag projectile: `weapon = k_flag_throw`, `owner` = the agent that last held or threw it (the carrier for a throw or drop, the blast's owner for an unearthing), `owner_team = 0`, `damage_percent = 0`.
- Id: `flagProjectileId(flag_index, launch)` = `k_flag_projectile_id_flag (1 << 62) | (flag_index << 32) | launch`, disjoint from agent-minted ids (agent ids `< 2^31`) and deployable ids (bit 63). `FlagState::launches` counts launches of that flag; the flying flag's projectile is `flagProjectileId(i, launches)`.
- Position convention: the projectile's centre is the pole base plus `(0, 0, r)` with `r = weapon::describe(ProjectileType::k_flag).radius`, so a landed flag's pole base sits on the floor. `k_flag_pole_radius_mm` stays (geometry); `physics/flag.hpp` `static_assert`s it equals the body radius.

### Flag pass

- `launchFlagProjectile(next, i, pole_base, velocity, owner)`: `phase = k_flying`, `holder = 0`, `return_remaining_ns = next->flag_return_ns` for every launch except an unearthing (which keeps the running timer, as today), `launches += 1`, `position`/`velocity` set, one `ProjectileState` appended to `next->projectiles` (spawn tick `next->tick`, `prev_position == position`). It emits no `FireEvent`.
- Callers: `launchFlag` (throw, in the throw loop, so the projectile takes its first step this tick); `advanceFlags` carrier death/disappearance (zero velocity plus nothing, as today: velocity zero at the holder's pole base); `applyForcedFlagDrops` (conc and in-place velocities as today); `dropFlagsOfOverchargedCarriers` (as today's velocity); `unearthPlantedFlags`. Launches after the projectile step take their first step next tick (a one-tick delay against today's same-tick flight; accepted).
- `advanceFlags`, `k_flying` flag `i`: find `flagProjectileId(i, launches)` in `next->projectiles`. Found and `k_free`: clamp its x/y into `effectivePlayBounds(map)` (zero that axis's velocity; today's rule, kept), mirror position (minus `r` in z) and velocity into the flag. Found and `k_stuck`: `phase = k_dropped`, position = its pole base, velocity 0, erase the projectile. Not found: `phase = k_dropped` at the mirrored position (defensive; not expected). Then the return timer decays as today; reaching 0 while `k_flying` erases the projectile before going home.
- `unearthPlantedFlags(next, explosions)`: today's unearth half of `applyFlagHits`, with the contribution `explosionVelocityDelta`-style: the event's weapon's `Explosion::peak_impulse` × push percent, linear falloff to the radius, at the flag's projectile-centre point, divided by the body mass, with no `k_flag_explosion_impulse_scale` and no `k_flag_hit_max_delta_mm_s`. Sum per flag over the tick's events; unearth when the sum's magnitude `>= k_flag_unearth_min_delta_mm_s` and its z `>= k_flag_unearth_min_lift_mm_s`; launch with the sum.

### Kernel additions

- `contactRule`: `k_landing` → `bounces = true`, `lands = true`.
- `stepProjectile`, surface contact with `lands`: the contact normal (terrain normal at the crossing, a structure/deployable/region face normal, a map edge's inward normal) with `z >= k_walk_support_cos` → `motion = k_stuck`, velocity 0, `armed_remaining_ns = 0`; otherwise bounce with the body's restitution. The `k_stuck` countdown branch despawns only rounds whose behavior is not `k_landing`.
- `resolveProjectileCollisions`: `k_landing` rounds are skipped by the agent-hit and proximity passes.
- The pair pass and `applyExplosionForce` are unchanged: a free flag is a projectile.

### Loadout and presentation

- `fitsArmSlot(k_flag_throw) == false`; every arm option list goes through it (loadout screen, `installLoadoutChoices`, `validateLoadout`, `sanitizeLoadout`).
- Renderers (2D, 3D), trail building, `buildOverviewFrame` shots, projectile sounds: skip rounds with `projectileBody(p) == k_flag`.

### Files, dependencies, numbers

- Touched: `unbound/common/weapon/{impact_behavior,weapon_type,weapons,projectiles}.hpp`, `impact_behaviors.hpp` (the `k_landing` description row: name `"landing"`), `physics/{flag.hpp, flag_step.hpp, flag_step.cpp, projectile.hpp, projectile.cpp, world_step.cpp, loadout.hpp, weapon.hpp}`, `sync/serialization.cpp`, the presentation files above, tests.
- No new dependency edge (flag_step is `:sim` and already includes projectile headers).
- Numbers: 20 kg, 2e-5/mm (developer decisions); restitution 0 (PLAN-flag-physics-2 "flag should not have any bounce"); 300 ms cooldown (the arm throwables' row value, today's flag throw cooldown); `1 << 62` id bit (engineering choice, next free high bit); thresholds, conc speed, `k_walk_support_cos` unchanged.

### Public API sketch

`src/unbound/physics/flag.hpp`:

```cpp
/// \brief High bit of a flag projectile's id, disjoint from agent-minted `(agent_id << 32) | n`
///   ids (agent ids < 2^31) and from `k_deployable_projectile_id_flag` (bit 63).
inline constexpr std::uint64_t k_flag_projectile_id_flag = 1ull << 62;

/// \brief The id of the `launch`-th projectile of flag `flag_index`:
///   `k_flag_projectile_id_flag | (flag_index << 32) | launch`.
/// \pre `flag_index < 2^30`.
[[nodiscard]] constexpr std::uint64_t flagProjectileId(std::size_t flag_index,
                                                       std::uint32_t launch);

struct FlagState {
    // ... as today ...
    /// Launches of this flag so far; while `k_flying` its projectile is
    /// `flagProjectileId(index, launches)`. Only `launchFlagProjectile` changes it. Rides the wire.
    std::uint32_t launches = 0;
};

/// \brief Launch speed of a thrown flag: the arm's throw energy on the flag body,
///   `launchSpeedMmPerSecond(k_default_arm_throw) * sqrt(grenade body mass / flag body mass)`,
///   both masses from `weapon::describe(ProjectileType)`. Pure.
[[nodiscard]] inline Speed flagThrowSpeed();
```

`src/unbound/physics/flag_step.hpp`:

```cpp
/// \brief Makes flag `flag_index` of `*next` free: phase `k_flying`, holder 0, `launches + 1`,
///   pole base `pole_base`, velocity `velocity`, and appends its projectile (weapon
///   `k_flag_throw`, id `flagProjectileId(flag_index, launches)`, centre `pole_base + (0,0,r)`
///   with `r` the flag body radius, `owner`, `owner_team` 0, `damage_percent` 0, spawn tick
///   `next->tick`) to `next->projectiles`. `return_remaining_ns` becomes `next->flag_return_ns`
///   unless `keep_return_timer` (an unearthing keeps the running timer).
/// \pre `flag_index < next->flags.size()`; the flag is not `k_flying`.
/// \detail Emits no event (callers emit their own `FlagEvent`). Pure over its inputs.
void launchFlagProjectile(WorldState* next, std::size_t flag_index,
                          Vec3Point<ExactLength> pole_base, Vec3<ExactSpeed> velocity,
                          std::uint64_t owner, bool keep_return_timer = false);

/// \brief (rewritten) `k_carried`: follows its holder; a missing or dead holder drops it through
///   `launchFlagProjectile` with zero velocity at the holder's pole base (arm restored,
///   `k_dropped` event). `k_flying`: mirrors its projectile `flagProjectileId(i, launches)`: a free projectile
///   is clamped into `effectivePlayBounds(map)` (a clamped axis's velocity zeroed on the
///   projectile) and copied into `position` (pole base) and `velocity`; a `k_stuck` one plants
///   the flag (`k_dropped` at its pole base, velocity 0) and is erased; a missing one plants it
///   at its last mirrored position. `k_flying`/`k_dropped` then decay `return_remaining_ns`;
///   reaching 0 erases a flying flag's projectile and returns the flag home (`k_returned`,
///   agent 0). `k_home`: untouched.
/// \pre `dt > 0`; `next->flag_return_ns >= 0`.
void advanceFlags(WorldState* next, GameMap const& map, NanosecondI64 dt,
                  WorldStepEvents* events_out);

/// \brief Unearths planted (`k_dropped`) flags hit by this tick's blasts: per flag, the sum over
///   `explosions` of `peak_impulse * push / 100 * max(0, 1 - d / radius) / m` along the
///   blast-to-flag direction (`d` the distance from the blast centre to the flag's projectile
///   centre point, `peak_impulse`/`push`/`radius` the event weapon's `weapon::Explosion`, `m` the
///   flag body mass); a sum with magnitude `>= k_flag_unearth_min_delta_mm_s` and z component
///   `>= k_flag_unearth_min_lift_mm_s` launches the flag with that velocity
///   (`launchFlagProjectile`, owner = the first contributing event's owner, keeping the return
///   timer). Every other flag is untouched.
/// \detail Pure over its inputs; no flags or no explosions is a no-op.
void unearthPlantedFlags(WorldState* next, std::vector<ExplosionEvent> const& explosions);
```

`src/unbound/physics/projectile.hpp`:

```cpp
struct ContactRule {
    // ... as after PLAN-weapon-behavior-everywhere ...
    bool lands = false;  ///< a floor-facing contact (normal z >= k_walk_support_cos) brings it to
                         ///< rest (k_stuck, never despawned by countdown); other contacts bounce
};
/// \brief (extended) `k_landing`: `bounces` and `lands`.
[[nodiscard]] ContactRule contactRule(ProjectileState const& p, TickPoint now);
```

`src/unbound/physics/loadout.hpp`: `fitsArmSlot` Doxygen gains "never `k_flag_throw` (the flag is picked up, never equipped)".

## Acceptance criteria

1. `stepFlyingFlag`, `flagSweptTouches`, `resolveProjectileFlagHits`, `applyFlagHits`, `k_flag_mass_kg`, `k_flag_air_drag_coeff`, `k_flag_hit_max_delta_mm_s`, `k_flag_explosion_impulse_scale`, `k_flag_direct_hit_scale` do not exist; no flag code integrates gravity or drag.
2. While a flag is `k_flying`, exactly one projectile with weapon `k_flag_throw` and id `flagProjectileId(i, launches)` exists for it; in every other phase none does.
3. A flag thrown at a wall does not pass through it; it drops down the wall and plants on the floor below. A flag thrown onto open ground plants where it first touches down, pole base on the ground.
4. A disc blast next to a flying flag throws it much further than today (no cap); a chaingun stream visibly moves a flying flag.
5. A blast close enough to a planted flag unearths it; a distant blast or a direct hit does not.
6. Every drop kind (throw, death, conc, in-place, overcharge) and every unearthing produces a flying flag through `launchFlagProjectile`.
7. `k_flag_throw` never appears in a loadout, a loadout-screen option or a config choice; a config naming it in the arm slot loads as an empty arm slot.
8. No projectile of the `k_flag` body is drawn as a projectile, trailed, shown as a minimap/browser shot or sounded; the flag model is drawn at the mirrored position.
9. `k_snapshot_format_version` bumped; `bazel test //...` and `scripts/dependency-graph.sh --check` pass.

## Test contract

- `flagProjectileId`: distinct for distinct `(index, launch)`; never equal to any `(agent_id << 32) | n` with `agent_id < 2^31` or any `deployableProjectileId`; the tester checks bit 62 set and bit 63 clear.
- `contactRule` for `k_flag_throw`: `bounces` and `lands`; no proximity, no hard fuse.
- `stepProjectile` with a `k_flag_throw` round: falling onto a flat floor → `k_stuck`, velocity zero, never `should_despawn` on the following ticks; hitting a vertical wall (map fixture) → not `k_stuck`, its velocity component into the wall removed, still `k_free`; after sliding it reaches the floor and becomes `k_stuck`.
- `resolveProjectileCollisions`: a flag round crossing an agent produces no damage event and is not despawned; a free bullet crossing a free flag round changes the flag round's velocity (pair pass).
- `launchFlagProjectile`: phase `k_flying`, `launches` incremented by one, exactly one new projectile with the documented id, weapon, centre, velocity and owner; the return timer reset unless `keep_return_timer`.
- `advanceFlags`: a flying flag mirrors its projectile (pole base = centre − r); a stuck projectile converts the flag to `k_dropped` at its pole base and removes the projectile; the return timer reaching 0 mid-flight removes the projectile and sends the flag home with a `k_returned` event; a carried flag whose holder is gone becomes flying with zero velocity at the holder's pole base.
- `unearthPlantedFlags`: a blast at the flag's point unearths it; the same blast beyond its radius does not; a blast whose summed push has less lift than the threshold does not; two sub-threshold blasts in one tick that sum above both thresholds do; the launch velocity equals the sum. Compare to the thresholds and the weapon rows, never literals.
- `flagThrowSpeed`: equals `launchSpeedMmPerSecond(k_default_arm_throw) * sqrt(grenade body mass / flag body mass)` computed from the tables; lower than the arm throw speed.
- Loadout: `fitsArmSlot(k_flag_throw)` false; `sanitizeLoadout` of a loadout with `k_flag_throw` in the arm slot empties it; the arm option list contains no `k_flag_throw`.
- Serialization: a world with a flying flag and its projectile round-trips; `launches` round-trips.
- Must not test: throw distance in metres, masses, drag, the thresholds' values.
- Smoke (`stepWorld`, ctf test map fixture with two stands): agent A grabs the enemy flag, throws it toward a wall; the flag flies, never enters the wall's solid, plants on the floor, and A (or a teammate) can grab it again after it planted.

## Playtest steps

Settings: `./play --host`, ctf map `katabatic_t2`, one bot per team, flag return 60 s.
1. Grab the enemy flag, throw it standing at 45°: it lands about half as far as before (roughly 8 m, was about 16 m) and plants upright. Throw it at a base wall from 5 m: it hits, drops along the wall and plants at the foot. Wrong: it passes through the wall, sticks to the wall in mid-air, or keeps bouncing.
2. Carry the flag and jet, once as light and once as heavy: the carrier feels noticeably heavier than before (nearly twice the load) on both suits.
3. Throw the flag and hit it in flight with a disc: it is thrown far (tens of metres). Chaingun it in flight: it drifts along the stream. Wrong: nothing happens, or the flag disappears.
4. Let a flag plant, then fire a disc at the ground right next to it: it pops out and flies. A disc 6 m away does nothing. A direct shot at the planted pole does nothing.
5. Kill a carrier with a shock grenade and with a kinetic grenade: the flag drops in place / flies off a few metres as before.
6. On the joined client: the thrown flag flies, bounces off walls and plants in the same places as on the host.
Correct overall: the flag behaves like a heavy, dead-bouncing object in the world. Over-corrected: it behaves like a grenade (bounces off floors, explodes, damages players).

## Sequencing

Every step builds and passes `bazel test //...` on its own.

1. Table: `k_landing` (+ its description row), `k_flag_throw` row, flag body 20 kg / 2e-5 / restitution 0; `flagThrowSpeed` and `flagCarryVelocityCorrection` read the body; delete `k_flag_mass_kg`, `k_flag_air_drag_coeff`; `fitsArmSlot` excludes `k_flag_throw`. (Feel change lands here: throw range, carry load. Tests that pin today's throw distance or carry load become relations to `flagThrowSpeed()` / the body mass.)
2. Kernel: `ContactRule::lands`, floor/wall rule in `stepProjectile`, the stuck-landing never-despawn rule, agent/proximity skip for `k_landing`.
3. Flag pass: `k_flag_projectile_id_flag`, `flagProjectileId`, `FlagState::launches`, `launchFlagProjectile` at every launch site, `advanceFlags` mirror/plant/return, `unearthPlantedFlags` replacing `applyFlagHits`; delete `stepFlyingFlag`, `flagSweptTouches`, `resolveProjectileFlagHits` and the scale/cap constants; presentation skips of `k_flag` bodies; serialization and version bump.

Runs after PLAN-weapon-behavior-everywhere. Must not run in parallel with PLAN-client-actions (`world_step.cpp`, `sync/serialization.*`, `app/session.*`).

Docs (orchestrator, on landing): STATUS "Flag" rewritten (flight through the kernel, one mass, unearth rule); PLAYTEST from the steps above; ISSUES "Flag-physics-2 leftovers" item about the scale docs closed (scales deleted); the developer's "no caps without asking" rule into GUIDELINES.md (Simulation invariants) or the orchestrator's memory, on the developer's word.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
