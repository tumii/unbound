# PLAN-flag-physics: the flag as a carried, thrown and shot body

Status: ready
Backlog source: docs/backlog/ctf-stuff.md (lines 1–4; lines 5–27 are PLAN-ctf-hud)
Concept sources: csvs/unbound - gametypes.csv rows "capture the flag (ctf)" ("first things first: the bread-and-butter mode in unbound"), "passing & flag-drag" (the flag is a thrown, passed object); csvs/unbound - gameplay.csv row "game-mode dependent" ("in objective-based ctf ... dying means nothing")
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The flag (PLAN-flag, landed `ba2ba9a`) is carried as a fixed screen ornament, is thrown from nowhere, and reacts to hits by *replacing* its velocity with half the impactor's — so a chaingun round launches it at hundreds of m/s and the first hit on a flying flag stops it dead. This plan makes the flag a body: it hangs from the carrier's arm (pitch-independent, pulled back while the throw charges), has a mass, air drag, a top-heavy centre of mass, and a friction→stiction slide once it lands; hits add momentum instead of overwriting velocity; the unheld return time becomes 60 s. TARGET.md's ctf needs a flag that reads as a physical object in play, not a HUD sprite.

Draft lines this plan delivers, quoted:

> while holding: flag is in approx. right position, but not attached to pole -> attach pole and decouple from view port (so if we look down left it may not be visible and if we look up right it may be more visible); while charging the trow, flag should move back (charging the throw) and then it is thrown in the view direction.
> flag hitting mid air is buggy (first hits stops velocity, tiny bullets shoot the flag REALLY fast away)
> flag respawn time shall be raised to 60s, add hud hint
> flag shall behave physically (weight (e.g. 10kg, center of mass top heavy, so shooting the ground can lift it and move it so it can go the usual friction->stiction route, once it lands), drag (has a "large" surface. if carried))

("add hud hint" is PLAN-ctf-hud's return timer in the score bar; the 60 s default itself is here.)

## Scope

- In:
  - `heldFlagPose` re-anchored to the throwing arm's hand (`physics/arm_pose.hpp`'s `armPose`), the pole's lean in the **yaw-only** frame (independent of view pitch), pulled straight back while the arm winds up (`armMotion(...).phase == k_windup`).
  - Flying flag: gravity + quadratic air drag; no drag while carried (it is not simulated while carried — the draft's "if carried" is satisfied by the pose alone).
  - Landing keeps the horizontal velocity; a `k_dropped` flag slides with Coulomb friction plus the agents' stiction rule until it stops; it follows the ground probe while sliding.
  - Direct hits add an inelastic-collision velocity change from the projectile's own mass (`projectile_properties.hpp`), capped; explosions add an impulse along blast-centre → flag centre of mass (top-heavy: 2 m up the pole), so a blast on the ground under a flag lifts it.
  - `k_flag_mass_kg` becomes 10 kg (one source for the grapple tether and the hit response).
  - Unheld return default 60 s: `k_flag_return_default_ns`, `ModeRules::flag_return_s`, `GameConfig::flag_return_s`, `configs/default.server.cfg`.
  - Both renderers draw the new held pose (3D: unchanged call; 2D: `drawFlagSlices` must draw the pole between its two endpoints — closes ISSUES "Flag leftovers (2)" first item).
- Out (non-goals and follow-ups):
  - No HUD work (PLAN-ctf-hud).
  - No sliding downhill on slopes (a dropped flag decelerates on any ground; the ground probe only sets its height). Follow-up if the developer wants it.
  - No bounce on landing, no tumbling/orientation state (the flag has no rotation state; `flagPoseAt` keeps it upright).
  - No wire-format change: `FlagState` gains no field (velocity is already carried; it merely becomes meaningful while `k_dropped`). Snapshot format stays 25.
  - No change to grab/return/capture rules, `flagTouches`, or the throw's launch speed/direction (`launchFlag` already throws toward `aim_target`, i.e. the view direction).
  - No arm animation beyond what `armPose` already gives.

## Current state

- `src/unbound/physics/flag.hpp` (`:types` leaf): `FlagState` (team, phase, stand, position, velocity, holder, return_remaining_ns), the size constants, `k_flag_return_default_ns` (30 s), `k_flag_mass_kg` (20 kg, read only by `grapple_step.cpp:175`), `k_flag_hit_velocity_scale` (0.5), `k_flag_hit_up_mm_s` (2000), the ground-probe constants, the held-anchor constants `k_flag_held_anchor_{behind,right,down}_mm` and lean weights `k_flag_held_lean_{forward,right,up}_weight`.
- `src/unbound/physics/flag_pose.hpp` (`:types`, header-only): `FlagPose`, `flagPoseAt(base_mm)`, `heldFlagPose(holder, aim_dir)` — anchored to `eyePoint` in the full (pitched) aim frame, so the patch is glued to the viewport.
- `src/unbound/physics/flag_step.{hpp,cpp}` (`:sim`): `advanceFlags` (carried follows holder; `stepFlyingFlag`: gravity, no drag, play-bounds clamp, `clearanceAlong` ground probe, settles to `k_dropped` with velocity zeroed; `decayReturnTimer`), `resolveFlagTouches`, `launchFlag`, `resolveProjectileFlagHits` (swept cylinder test, sentinel `DamageEvent`), `applyFlagHits` (direct hit: `velocity = event.velocity * 0.5`; explosion: `velocity = (0,0,2000 * falloff)`; both overwrite and set `k_flying`). Called from `world_step.cpp` L546ff in the order advance → hits → touches.
- `src/unbound/physics/arm_pose.hpp`: `armMotion(state)` (k_idle/k_windup/k_throw/k_return + progress) and `armPose(state, aim_dir)` → `{root, elbow, hand, segment_radius}`; the hand moves from the idle fold to the windup keyframe as `arm_charge_ns` grows and to `throwOrigin` at release.
- `src/unbound/physics/weapon_pose.hpp`: `aimDirFromYawPitch`, `aimDirFromViewAngles`, `detail::aimBasis`, `throwOrigin`.
- `src/unbound/physics/projectile_properties.hpp`: `physicsPropertiesForProjectile(kind).mass` (chaingun 0.25 kg, disc 6 kg, grenade 1.2 kg, mortar 10 kg, rail 0.1 kg), `yieldPropertiesForProjectile(kind).explosion_radius_mm/explosion_peak_impulse`.
- `src/unbound/physics/constants.hpp`: `k_stiction_speed` (3 m/s), `k_stiction_max_decel` (20 m/s²) — the agents' stiction rule this plan reuses. `sim_constants.hpp`: `k_gravity`.
- Renderers: `render/renderer3d_impl.cpp` L963–1003 (pole cylinder from `pole_bottom`/`pole_top`, T-bar, patch), `render/renderer.cpp` `drawFlagSlices` L976ff (pole as an axis-aligned box at `pole_bottom.x/y` — wrong for a leaning pole).
- Config/rules: `world/game_mode.hpp` `ModeRules::flag_return_s = 30`; `config/game_config.hpp` `flag_return_s = 30`; `config/game_config_fields.cpp` L233 `IntField{..., 0, 3600}`; `configs/default.server.cfg` L16 `flag_return_s = 30`; `WorldState::flag_return_ns` doc says "(30s)".
- STATUS.md "The flag — first pick-up-able object"; ISSUES.md "Flag leftovers", "Flag leftovers (2)", "Flag: developer findings 2026-09-13" (closed), "Grapple leftovers" (flag mass mention).
- `physics/grapple_step.hpp` L70 and `.cpp` L175 read `k_flag_mass_kg` as the tethered flag's mass.

## Design

Modules touched: `physics` (`flag.hpp`, `flag_pose.hpp`, `flag_step.{hpp,cpp}`, `world_state.hpp` doc), `world` (`game_mode.hpp` default), `config` (`game_config.hpp` default), `configs/default.server.cfg`, `render` (`renderer.cpp` 2D pole), tests. No new package, no new dependency edge: `flag_pose.hpp` already includes `weapon_pose.hpp`; it adds `arm_pose.hpp` (same `:types` target, header-only, no cycle — `arm_pose.hpp` does not include `flag_pose.hpp`). `flag_step.cpp` already includes `projectile_properties.hpp` and `sim_constants.hpp`; it adds `constants.hpp` for the stiction pair.

Threads: sim only (`stepWorld` stays pure; every new rule is a function of `WorldState` + this tick's events). Render reads poses from snapshots as before.

### Numbers (all in `physics/flag.hpp` unless noted)

| Constant | Value | Source |
|---|---|---|
| `k_flag_return_default_ns` | 60 s | draft "flag respawn time shall be raised to 60s" |
| `ModeRules::flag_return_s`, `GameConfig::flag_return_s`, `default.server.cfg` | 60 | same |
| `k_flag_mass_kg` | 10 kg | draft "weight (e.g. 10kg)"; replaces 20 kg (developer's grapple placeholder) |
| `k_flag_com_height_mm` (new) | 2000 mm above the pole base | draft "center of mass top heavy"; engineering: the patch + T-bar sit in the top metre of a 3 m pole |
| `k_flag_air_drag_coeff` (new, `PerMilliMeterF64`) | 3e-6 / mm | draft "drag (has a 'large' surface)"; engineering: 3× the grenade's 1e-6/mm, terminal speed √(g/c) ≈ 57 m/s |
| `k_flag_ground_friction_decel` (new, `Acceleration`) | 5000 mm/s² | engineering: μ ≈ 0.5 on `k_gravity`; "usual friction" |
| stiction | `k_stiction_speed`, `k_stiction_max_decel` from `constants.hpp` | draft "usual friction->stiction route"; reuse, never duplicate |
| `k_flag_hit_max_delta_mm_s` (new, `Speed`) | 20000 mm/s | engineering cap so a mortar shell cannot launch the flag across the map |
| `k_flag_explosion_impulse_scale` (new) | 0.1 | engineering: a disc's 4e6 kg·mm/s on 10 kg would be 400 m/s; ×0.1 and the cap give ≈ 20 m/s at the blast centre, a grenade ≈ 8 m/s |
| `k_flag_charge_pullback_mm` (new) | 600 mm | draft "while charging the throw, flag should move back"; engineering |
| `k_flag_held_lean_{forward,right,up}_weight` | unchanged (0.77, 0.29, 0.568) | now applied in the yaw-only frame |
| removed | `k_flag_hit_velocity_scale`, `k_flag_hit_up_mm_s`, `k_flag_held_anchor_{behind,right,down}_mm` | replaced by the rules below |

### Held pose (flag_pose.hpp)

`heldFlagPose(holder, aim_dir)`:
1. `hand = armPose(holder, aim_dir).hand` — the throwing arm's hand for the same `aim_dir` the renderer draws the arm with, so the pole visibly starts where the hand is (idle fold, windup, throw, return all included).
2. `yaw_forward = aimDirFromYawPitch(yawFromQuantum(holder.view_yaw), 0.0)`; `basis = detail::aimBasis(yaw_forward)` — the horizontal frame; pitch never enters the lean.
3. `pole_bottom = hand - basis.forward * (k_flag_charge_pullback_mm * pullback)` where `pullback = armMotion(holder).phase == k_windup ? armMotion(holder).progress : 0`.
4. `pole_top = pole_bottom + k_flag_pole_height_mm * normalize(basis.forward * k_flag_held_lean_forward_weight + basis.right * k_flag_held_lean_right_weight + basis.up * k_flag_held_lean_up_weight)`.
5. `tbar_axis = basis.right`, `patch_center = pole_top - up * k_flag_patch_mm / 2`, `patch_normal = cross(up, tbar_axis)` — as today.

Consequence (the draft's intent): at level pitch the patch sits up-right of the shoulder as before; looking down-left it leaves the frame, looking up-right more of it enters. Nothing else reads the removed anchor constants (grep before deleting; `flag_pose.hpp` is the only reader).

### Flight (flag_step.cpp `stepFlyingFlag`)

Per tick, doubles in mm/s: `a = -k_gravity ẑ - c * |v| * v` with `c = k_flag_air_drag_coeff`; semi-implicit Euler (velocity first, then position), same as today's gravity step. Play-bounds clamp unchanged. Ground probe unchanged; on landing (`z <= ground_z`): `z = ground_z`, `vz = 0`, **`vx`/`vy` kept**, phase `k_dropped`.

### Ground slide (new `stepDroppedFlag`, called from `advanceFlags` `k_dropped` before `decayReturnTimer`)

`speed = |(vx, vy)|`. If `speed == 0`: nothing. Else `decel = k_flag_ground_friction_decel + (speed < k_stiction_speed ? k_stiction_max_decel * (1 - speed / k_stiction_speed) : 0)`; `new_speed = max(0, speed - decel * dt)`; scale the horizontal velocity to `new_speed`; move `x/y` by `v * dt`, clamp into play bounds (zeroing a clamped axis like flight does); re-probe the ground at the new `x/y` and set `z` to it (no ground within range: leave `z`). `vz` stays 0. The flag stays `k_dropped` throughout (a slide never re-enters `k_flying`).

### Hits (`applyFlagHits`)

For every `k_flying`/`k_dropped` flag, **every** matching event this tick contributes (no "first match wins" any more — that rule is what made the second hit look like a stop):
- Direct hit (a `DamageEvent` whose `position` passes `flagTouches`): the impacting projectile's mass is not on the event today, so `DamageEvent` gains `KilogramF64 impactor_mass` (0 for melee and splash hits; the projectile's `physicsPropertiesForProjectile(kind).mass` for a direct projectile hit, set in `resolveProjectileCollisions` and `resolveProjectileFlagHits`). A zero-mass event contributes nothing.
  `Δv = event.velocity * (m / (m + k_flag_mass_kg))` (perfectly inelastic, the round is consumed), clamped to `|Δv| <= k_flag_hit_max_delta_mm_s`; `flag.velocity += Δv`.
- Explosion (`ExplosionEvent` with `radius > 0` and `distance <= radius`, distance measured from the blast centre to `com = position + (0,0,k_flag_com_height_mm)`): `falloff = 1 - distance / radius`; `Δv = dir(com - centre) * (explosion_peak_impulse * k_flag_explosion_impulse_scale * falloff / k_flag_mass_kg)`, clamped to the same cap; `flag.velocity += Δv`. A blast centred exactly on `com` (zero-length dir) uses `ẑ`.
- After summing: if `|flag.velocity| > 0` and phase was `k_dropped`, phase becomes `k_flying` (a lifted or pushed flag re-enters flight; `stepFlyingFlag` re-grounds it next tick if it stays on the ground — a purely horizontal push therefore lands immediately and slides). `return_remaining_ns` untouched (as today).

`resolveProjectileFlagHits` is unchanged except for filling `impactor_mass`.

### 2D pole

`render/renderer.cpp` `drawFlagSlices`: draw the pole as the segment `pole_bottom → pole_top` (the 2D backend's existing line/oriented-box helper for a segment in the slice — use the same primitive the grapple cord or melee slab uses), not an axis-aligned box at `pole_bottom.x/y`.

### Docs to touch in the same diff

`FlagState` doc (`velocity` meaningful while `k_flying` **and** `k_dropped`), `WorldState::flag_return_ns` ("60s"), `advanceFlags`/`applyFlagHits`/`heldFlagPose` Doxygen (below), `DamageEvent` doc (new field), `grapple_step.hpp` L70 stays correct (it names the constant, not the value).

### Public API sketch

```cpp
// physics/flag.hpp
/// \brief The default unheld-return timer, 60 seconds -- draft ctf-stuff "flag respawn time shall
///   be raised to 60s".
inline constexpr NanosecondI64 k_flag_return_default_ns = 60'000'000'000 * ns;
/// \brief The flag's mass -- draft ctf-stuff "weight (e.g. 10kg)". Read by the grapple tether
///   (grapple_step.cpp) and by applyFlagHits' momentum exchange; the one source.
inline constexpr KilogramF64 k_flag_mass_kg = 10.0 * kg;
/// \brief Height of the flag's centre of mass above the pole base -- draft "center of mass top
///   heavy": explosions push along blast-centre -> this point, so a blast on the ground under the
///   flag lifts it. Engineering value (patch and T-bar sit in the top metre of the 3 m pole).
inline constexpr MilliMeterF64 k_flag_com_height_mm = 2000.0 * mm;
/// \brief Quadratic air-drag coefficient of a flying flag (`a = -c |v| v`) -- draft "drag (has a
///   'large' surface)"; 3x the grenade's, terminal speed ~57 m/s. Engineering value.
inline constexpr PerMilliMeterF64 k_flag_air_drag_coeff = 3e-6 / mm;
/// \brief Coulomb deceleration of a sliding dropped flag (mu ~0.5 on k_gravity); the agents'
///   stiction rule (`k_stiction_speed`/`k_stiction_max_decel`, constants.hpp) is added below
///   `k_stiction_speed` -- draft "the usual friction->stiction route". Engineering value.
inline constexpr Acceleration k_flag_ground_friction_decel = 5000.0 * mm / (s * s);
/// \brief Cap on the velocity change one hit or blast may add to a flag. Engineering value.
inline constexpr Speed k_flag_hit_max_delta_mm_s = 20000.0 * mm / s;
/// \brief Fraction of a projectile's `explosion_peak_impulse` a flag receives at the blast centre
///   (falloff-scaled to 0 at the radius). Engineering value: a disc gives ~20 m/s, a grenade ~8.
inline constexpr double k_flag_explosion_impulse_scale = 0.1;
/// \brief How far straight back (horizontal, against the holder's yaw) the held pole's foot is
///   pulled at full windup -- draft "while charging the throw, flag should move back".
inline constexpr MilliMeterF64 k_flag_charge_pullback_mm = 600.0 * mm;

// physics/events.hpp
struct DamageEvent {
    std::uint64_t source_owner = 0;
    std::uint64_t target_agent = 0;
    std::int32_t amount = 0;
    Vec3Point<ExactLength> position;
    Vec3<ExactSpeed> velocity;
    /// \brief The impacting projectile's own mass (`physicsPropertiesForProjectile(kind).mass`)
    ///   for a direct projectile hit (on an agent, a deployable or a flag); 0 for a splash hit
    ///   (the ExplosionEvent carries the push) and for a melee hit. Read by
    ///   physics/flag_step.hpp's applyFlagHits for the momentum a hit hands a free flag.
    KilogramF64 impactor_mass = 0.0 * kg;
};

// physics/flag_pose.hpp
/// \brief The pose of the flag `holder` carries: the pole's foot is the throwing arm's hand
///   (`armPose(holder, aim_dir).hand`, physics/arm_pose.hpp -- so the pole starts where the
///   drawn arm ends, through idle, windup, throw and return), pulled straight back against the
///   holder's horizontal heading by `k_flag_charge_pullback_mm * progress` while
///   `armMotion(holder).phase == ArmPhase::k_windup` (`progress` its 0..1 windup progress; 0 in
///   every other phase); the pole leans from there along
///   `normalize(forward * k_flag_held_lean_forward_weight + right * k_flag_held_lean_right_weight
///   + up * k_flag_held_lean_up_weight)` in the YAW-ONLY frame (`detail::aimBasis(
///   aimDirFromYawPitch(yawFromQuantum(holder.view_yaw), 0))`) -- the lean never follows view
///   pitch, so looking down-left takes the patch out of the first-person frame and looking
///   up-right brings more of it in (draft ctf-stuff: "decouple from view port"); `tbar_axis` is
///   that frame's `right`, `patch_center` hangs `k_flag_patch_mm / 2` below `pole_top`,
///   `patch_normal = cross(up, tbar_axis)`.
/// \pre `aim_dir` is a unit vector (armPose's own precondition).
/// \detail Pure. `|pole_top - pole_bottom| == k_flag_pole_height_mm` always. With
///   `arm_charge_ns == 0` and `arm_cooldown_remaining == 0` the foot is the idle hand exactly.
[[nodiscard]] inline FlagPose heldFlagPose(PlayerState const& holder, Vec3<double> const& aim_dir);

// physics/flag_step.hpp
/// \brief Advances every flag of `*next` by one tick. `k_carried`: follows its holder (looked up
///   by id in `next->agents`) and drops where it is when the holder is missing or has `armor <=
///   0` (the holder's arm restored when present; `k_dropped` event; the drop is `k_flying` with
///   zero velocity and `return_remaining_ns = next->flag_return_ns`). `k_flying`: velocity gains
///   `-k_gravity` and quadratic air drag `-k_flag_air_drag_coeff * |v| * v` over `dt`
///   (semi-implicit Euler: velocity first, then position), x/y clamped into
///   `effectivePlayBounds(map)` (a clamped axis's velocity zeroed); the first tick the pole base
///   is at or below the ground found by `clearanceAlong` from `k_flag_ground_probe_up_mm` above
///   it lands: `z = ground`, `vz = 0`, `vx`/`vy` KEPT, phase `k_dropped` (no ground within
///   `k_flag_ground_probe_range_mm` keeps it flying). `k_dropped`: slides -- horizontal speed
///   decreases by `k_flag_ground_friction_decel * dt`, plus `k_stiction_max_decel * (1 - speed /
///   k_stiction_speed) * dt` while `speed < k_stiction_speed`, never below 0; position moves by
///   the (reduced) velocity, x/y clamped as in flight, z re-probed onto the ground (unchanged when
///   no ground is within range); the phase stays `k_dropped`. `k_flying`/`k_dropped` then decay
///   `return_remaining_ns` by `dt`; reaching 0 returns the flag home (`position = stand`,
///   velocity zero, `k_home`, a `k_returned` event with `agent == 0`). `k_home`: untouched.
/// \pre `dt > 0`; `next->flag_return_ns >= 0`.
/// \detail `events_out` may be null. Pure over its inputs; called by stepWorld before the death
///   prune.
void advanceFlags(WorldState* next, GameMap const& map, NanosecondI64 dt,
                  WorldStepEvents* events_out);

/// \brief Momentum a shot or blast hands a free flag. For every `k_flying`/`k_dropped` flag of
///   `next->flags` (a `k_home`/`k_carried` flag is never touched), EVERY matching event this tick
///   adds to `flag.velocity`: (a) each `DamageEvent` whose `position` passes `flagTouches` and
///   whose `impactor_mass > 0` adds `event.velocity * (m / (m + k_flag_mass_kg))` (the round is
///   absorbed: a perfectly inelastic collision); (b) each `ExplosionEvent` whose kind has
///   `explosion_radius_mm > 0` and whose centre is within that radius of the flag's centre of mass
///   `com = position + (0, 0, k_flag_com_height_mm)` adds `normalize(com - centre) *
///   (explosion_peak_impulse * k_flag_explosion_impulse_scale * (1 - distance / radius) /
///   k_flag_mass_kg)` (`ẑ` when `com == centre`). Each single contribution is clamped to
///   `k_flag_hit_max_delta_mm_s` before it is added; contributions accumulate (two hits in one
///   tick add twice). A flag whose velocity is non-zero afterwards and was `k_dropped` becomes
///   `k_flying` (advanceFlags re-lands it next tick if it is still on the ground, then it slides).
///   `return_remaining_ns` is never changed here.
/// \detail `damage_events`/`explosion_events` are the records stepWorld collects this tick
///   regardless of whether its caller asked for events back (the one place events feed back into
///   state). A zero-mass DamageEvent (melee, splash) contributes nothing. Pure; empty
///   `next->flags` is a no-op.
void applyFlagHits(WorldState* next, std::vector<DamageEvent> const& damage_events,
                   std::vector<ExplosionEvent> const& explosion_events);
```

`resolveFlagTouches`, `launchFlag`, `resolveProjectileFlagHits` keep their signatures; `resolveProjectileFlagHits`'s `\detail` gains "the DamageEvent's `impactor_mass` is the projectile's own mass".

## Acceptance criteria

- `heldFlagPose`'s foot equals `armPose(holder, aim_dir).hand` when the arm is idle; equals that minus `k_flag_charge_pullback_mm * progress` along the horizontal heading during windup.
- The lean direction of the held pole is identical for two holders that differ only in `view_pitch`.
- A flying flag with initial horizontal speed loses speed over ticks (drag); with zero velocity it falls exactly as before minus nothing (drag of a zero velocity is zero).
- A flag that lands with horizontal velocity keeps it, is `k_dropped`, and comes to rest within a finite number of ticks; its final position differs from the landing point in the direction of that velocity.
- A `DamageEvent` with `impactor_mass == 0` does not move a flag; one with a chaingun round's mass at its velocity changes the velocity by `< 3 %` of the round's velocity (0.25/(10.25)); any single contribution's magnitude is `<= 20000 mm/s`.
- Two direct hits in one tick add both contributions (velocity is never overwritten).
- An explosion centred 1 m below the pole base of a dropped flag gives it a positive `vz` and phase `k_flying`.
- `k_flag_mass_kg == 10 kg`; the grapple tether test suite still passes (its relations, not its numbers, are pinned — if `grapple_step_test` pins a value derived from 20 kg, update that pin in the same commit and say so).
- Default return time is 60 s in `flag.hpp`, `game_mode.hpp`, `game_config.hpp`, `default.server.cfg`; `config` tests that pin the default are updated.
- Snapshot format version unchanged (25); `replay_test` unchanged for a flag-less map.
- 2D backend draws the pole between `pole_bottom` and `pole_top`.
- `DamageEvent::impactor_mass` is set for direct projectile hits on agents, deployables and flags; 0 for melee and splash.

## Test contract

Tests live beside the code (`physics/flag_step_test.cc`, `physics/flag_pose_test.cc`, `physics/flag_test.cc`). Use `testing/map_fixtures.hpp`'s flat map; build a `WorldState` with one flag via `initialFlags` or by hand.

`heldFlagPose(holder, aim_dir)`:
- Idle holder, level aim: `pole_bottom == armPose(holder, aim_dir).hand` (1e-6 relative); `|pole_top - pole_bottom| == k_flag_pole_height_mm`; `tbar_axis` horizontal unit.
- Pitch independence: holders A and B identical except `view_pitch` (0 vs +8000 quanta); `normalize(pole_top - pole_bottom)` equal within 1e-9; `aim_dir` for each is its own `aimDirFromViewAngles`.
- Windup: `arm_charge_ns = k_arm_spinup_ns / 2` → the foot is `k_flag_charge_pullback_mm * 0.5` behind the hand along `-yaw_forward` (within 1 mm); `arm_charge_ns = 0` → no pullback; `arm_cooldown_remaining > 0` (throw/return phases) → no pullback.
- Precondition: `aim_dir` non-unit is undefined — do not test.

`advanceFlags`:
- Drag: flag `k_flying` at (0,0,50 m) with `velocity = (30000, 0, 0)` mm/s, 10 ticks of 10 ms → `vx` strictly decreasing every tick and `> 0`; same start with velocity 0 → `vx == 0` all ticks and `vz` decreases by `k_gravity * dt` per tick (exact to 1 mm/s rounding).
- Landing keeps horizontal velocity: flag at 0.1 m above flat ground, `velocity = (5000, 0, 0)`: after the tick it lands, `phase == k_dropped`, `vz == 0`, `vx > 0`.
- Slide to rest: from the state above, step until `velocity == 0` (assert it happens within 500 ticks); the final `x` is greater than the landing `x`; the phase stayed `k_dropped` throughout; `z` equals ground height.
- Stiction boundary: two dropped flags at speeds `k_stiction_speed + 1 mm/s` and `k_stiction_speed - 1 mm/s`; after one tick the slower one lost strictly more speed than `k_flag_ground_friction_decel * dt` and the faster one lost exactly that (±1 mm/s rounding).
- Bounds: a sliding flag reaching the play bounds stops on that axis (x clamped, `vx == 0`).
- Return timer still decays while sliding and returns home at 0 (existing test stays green with the 60 s default: seed `flag_return_ns` explicitly, do not depend on the default).
- Precondition `dt > 0`: undefined, not tested.

`applyFlagHits`:
- Zero mass ignored: dropped flag, a `DamageEvent` at its position with velocity (100000,0,0) and `impactor_mass = 0` → velocity unchanged, phase unchanged.
- Inelastic share: `impactor_mass = 0.25 kg`, velocity (100000, 0, 0) → `vx == round(100000 * 0.25 / 10.25)` (±1), phase `k_flying`.
- Cap: `impactor_mass = 10 kg`, velocity (1e6, 0, 0) → `|Δv| == 20000` (±1).
- Accumulation: two such chaingun events in one call → `vx` is twice the single-hit value (±2).
- Explosion lifts from below: `ExplosionEvent{kind = k_grenade, position = base - (0,0,1000)}` on a dropped flag → `vz > 0`, `vx == vy == 0` (dir is exactly up), phase `k_flying`; at `position = base + (0,0,k_flag_com_height_mm)` (centre on the COM) → `vz > 0` (the ẑ fallback).
- Explosion beyond radius: centre at `radius + 1 mm` from the COM → no change. Note the distance is to the COM, not the base: a blast `radius - 500 mm` from the base but `> radius` from the COM does nothing.
- Direct + explosion in one tick both add.
- Home/carried never move: unchanged from the existing tests.
- Do NOT test: the exact drag coefficient, friction decel, impulse scale, pull-back distance, COM height — only the relations above.

`resolveProjectileCollisions` / `resolveProjectileFlagHits` (events.hpp field): a chaingun round hitting a flag produces a `DamageEvent` with `impactor_mass == physicsPropertiesForProjectile(k_chaingun_round).mass`; a melee hit's event has `impactor_mass == 0`.

Smoke (through `stepWorld`): flat map with one team-2 flag; a team-1 agent grabs it (walk into it with `arm_item == k_grenade`), throws it (`throw_requested_this_tick` path via input), the flag flies, lands, slides, stops; a chaingun round fired at the resting flag moves it and it comes to rest again; the return timer (seeded to 2 s) returns it home. Assert the phase sequence carried → flying → dropped → flying → dropped → home and that `replay_test`'s flag-less signature is unchanged.

Config: `config` tests that assert `flag_return_s`'s default read 60.

## Playtest steps

3D backend, `--host` on `dangerous_crossing_t2`, team 1, grenade arm:
1. Grab the enemy flag. Level view: the patch is up-right; the pole visibly starts at the arm's hand. Look 45° down-left: the patch leaves the frame. Look up-right: more of it is in view. Wrong: the patch stays glued to the same screen spot regardless of pitch.
2. Hold F: the pole moves back over ~0.5 s; release: the flag flies in the view direction. Wrong: no motion while holding, or the flag leaves from a point unrelated to the hand.
3. Throw the flag down a slope; it falls, lands and slides a metre or two before stopping (not an instant stop). Over-corrected: it slides for more than ~5 s on flat ground.
4. Shoot the resting flag with the chaingun (5–10 rounds): it scoots a few metres per burst; it does not fly across the bridge. Shoot it with a disc: it flies visibly but lands within ~20 m. Wrong: one round launches it out of sight; a second hit mid-air freezes it.
5. Fire a grenade so it lands beside a dropped flag: the flag lifts and lands nearby. Wrong: no reaction, or a straight-up kick with no sideways component when the blast was to the side.
6. Leave a flag dropped: it returns after 60 s (count with the PLAN-ctf-hud timer once that lands; until then, a stopwatch).
7. 2D backend (`--//src/unbound/render:backend=2d`): the carried pole draws as a leaning segment from the hand, not as a vertical box beside it.

## Sequencing

1. `events.hpp`: add `DamageEvent::impactor_mass`; set it in `projectile.cpp`'s agent/deployable direct-hit paths and in `resolveProjectileFlagHits`; melee/splash leave 0. Build + `physics` tests green (no behaviour change yet).
2. `flag.hpp`: new constants, `k_flag_mass_kg = 10`, `k_flag_return_default_ns = 60 s`; delete `k_flag_hit_velocity_scale`, `k_flag_hit_up_mm_s`, the three held-anchor constants (step 3 removes their reader in the same commit as this step or the tree breaks — do steps 2 and 3 in one commit). `game_mode.hpp`, `game_config.hpp`, `default.server.cfg`, `world_state.hpp` doc → 60. Fix pinned defaults in `config` tests; check `grapple_step_test` for a 20 kg-derived pin.
3. `flag_pose.hpp`: new `heldFlagPose` (include `arm_pose.hpp`); `flag_pose_test`.
4. `flag_step.cpp`: drag in `stepFlyingFlag`, landing keeps vx/vy, new `stepDroppedFlag`, new `applyFlagHits`; update the three Doxygen blocks; `flag_step_test`.
5. `renderer.cpp` `drawFlagSlices`: pole as a segment. Screenshot with `tools/scene_viewer --flags` (both backends) for the art critic.
6. Smoke test; run `scripts/dependency-graph.sh --check`, `bazel test //...`.

Parallel with PLAN-ctf-hud: yes — disjoint files (ctf-hud touches no `physics/` file except reading `flag.hpp`; it does not edit `flag.hpp`). Step 2's 60 s default is what ctf-hud's timer will show; neither plan depends on the other landing first.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`flag_pose.hpp` → `arm_pose.hpp`, both `physics:types`; `arm_pose.hpp` does not include `flag_pose.hpp` — verified by reading its include list).
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time; all new rules are functions of state + this tick's events, rounded at the mm/mm-s boundary as today).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not checked by the planner: whether `grapple_step_test` pins a value that depends on the 20 kg mass (the coder greps `20` / `k_flag_mass_kg` in that test at step 2); whether the 2D backend has a ready segment primitive in the slice view (the coder picks the one the grapple cord uses).
