# PLAN-shock-payload-flag-drop: the shock grenade payload and forced flag drops

Status: ready
High pair: no
Sequence: 5 of 8 from `misc-loadouts-weapons.md` (after PLAN-impaler).
Backlog source: docs/backlog/misc-loadouts-weapons.md ("add shock payload to grenade, check if forced flag drop mechanic is implemented for kinetic, make sure shock and kinetic drop the flag on enemies, both differently, as described in the csv")
Concept sources: csvs/unbound - weapons - public summary.csv payload rows "(kinetic): half damage, same knockback; can force flagdrop on direct hit (flies away (conced..))", "(shock): overcharge enemy (see melee); can force flagdrop on direct hit (drop without extra impuls)", melee "shock~: at cost of energy overcharges enemy (prohibits armor's generator to work for short time + damage proportional to enemies current energy)"; csvs/unbound - numbers - weapons.csv payload rows "kinetic: half damage, double knockback, cause flagdrop", "emp: drains energy, cause flagdrop".
Developer decision (2026-09-15): shock = energy-proportional damage + energy-regen block (~2 s); direct hit on a carrier drops the flag in place; kinetic direct hit "concs" it away.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Grenades get their third payload and the flag game gets its counter-play: a kinetic grenade's direct hit knocks the flag out of a carrier's arm and sends it flying, a shock grenade's direct hit makes the carrier drop it where they stand and overcharges their suit (damage scaled by their energy, generator off for two seconds). Today no hit of any kind forces a drop (only death does), which ISSUES "Flag leftovers" lists as open ("forced drop on kinetic/emp hits").

## Scope

- In: `GrenadePayload::k_shock` (tokens, config choices, loadout screen combo, validation ranges); `physics/shock.hpp` constants + `shockHitpoints`; shock handling in direct hits (`resolveProjectileCollisions`) and splash (`applyExplosionForce`, `Explosion::payload`) and for shock mines (deployable payload); `PlayerState::overcharge_remaining_ns` blocking energy regen; `DamageEvent::flag_drop`; `applyForcedFlagDrops` in `flag_step.hpp` and its call in `stepWorld`; energy bar "OC" reading; wire bump; tests; one trace scene.
- Out: `emp`/`rubber` payloads (ISSUES "Weapons-balance follow-ups" (b)); a shock melee weapon; a visual overcharge effect on the suit (follow-up in ISSUES); splash-forced drops (CSV: direct hit only); knockback tuning of the kinetic blast.

## Current state

- `physics/grenade.hpp`: `GrenadePayload {k_explosive, k_kinetic}`, `k_grenade_payload_count = 2`, tokens; `config/game_config.hpp` field comment lists the literal choice set "explosive|kinetic" (`game_config_fields.cpp` fills it); `app/loadout_screen.cpp` `drawGrenadePayloadCombo`.
- `physics/projectile.cpp` `spawnThrownProjectile`: `k_kinetic` halves `damage_percent`; `world_step.cpp` L466-471: `impulse_percent = kinetic ? 200 : 100` when the explosion spawns; `deployable_step.cpp` L256 / `world_step.cpp` L509: the same for mines.
- `physics/explosion.hpp` `Explosion{position, radius_mm, source_projectile_kind, spawn_timestamp, damage_percent, impulse_percent}`; `applyExplosionForce(explosion, peak_impulse, peak_damage, owner, owner_team, agents*, projectiles*, damage_out, friendly_fire, deployables*, deployable_damage_out)` -- linear falloff, damage scaled by `damage_percent`, impulse by `impulse_percent`.
- `physics/projectile.hpp` `resolveProjectileCollisions(agents*, now, projectiles*, damage_out, friendly_fire)`, `projectileImpactDamage`.
- `physics/events.hpp` `DamageEvent{source_owner, target_agent, amount, position, velocity, impactor_mass, source, kind}`.
- `physics/physics_world.cpp` L1250: `new_energy += energyRegenPerSecond * dt` in the not-jetting branch.
- `physics/flag_step.hpp`: `advanceFlags` drops a dead holder's flag (`k_flying`, zero velocity, `releaseFlagArm`, `FlagEvent k_dropped`); `launchFlag`; `resolveProjectileFlagHits`; `applyFlagHits`. `physics/flag.hpp` `k_flag_hit_max_delta_mm_s` (20 m/s cap), `armCanHandleFlag`.
- `render/hud_bar_values.hpp` `hudBarValueText(k_energy)` = "<energy>/<max>".
- Snapshot format 28 after PLAN-impaler.

## Design

Modules: `physics` (`grenade.hpp`, new `shock.hpp` data leaf, `explosion.hpp/.cpp`, `projectile.cpp`, `events.hpp`, `flag_step.hpp/.cpp`, `world_step.cpp`, `physics_world.cpp`, `state.hpp`, `deployable_step.cpp`), `sync`, `config` (choice literal), `app/loadout_screen.cpp`, `render/hud_bar_values`, tools scene. No new dependency edge.

Numbers:
- `k_shock_damage_percent_of_energy = 25` (engineering: a full light (1000 energy) takes 250 hp, a full heavy (4000) takes 1000 -- "proportional to current energy"; the heavier the suit, the more it hurts, which is the CSV's intent).
- `k_shock_overcharge_ns = 2'000'000'000` (developer: "~2 s").
- `k_shock_impulse_percent = 50` (CSV shock "drop without extra impulse": half of an explosive grenade's push, never the kinetic's double).
- `k_flag_conc_speed_mm_s = 8000` (engineering: 8 m/s, under `k_flag_hit_max_delta_mm_s` 20 m/s, so a conced flag lands a few metres away, "flies away").
- Shock direct hit damage = `shockHitpoints(target.energy, 1.0)`; shock splash damage at falloff fraction `f` (the same linear fraction `applyExplosionForce` already computes for damage) = `shockHitpoints(target.energy, f)`; the payload's own `damage_percent` is NOT applied to shock (energy-proportional replaces the blast figure). Both set `overcharge_remaining_ns = k_shock_overcharge_ns` on the target (max with the current value) when the damage lands (`damageLands`), even when the computed damage rounds to 0 (an empty-energy target is still overcharged).
- Overcharge in `step()`: while `prev.overcharge_remaining_ns > 0`, the regen line adds nothing (jet drain unchanged); the field decays by `dt` to 0.

### Forced drops

`DamageEvent` gains `FlagDropKind flag_drop = k_none` (`enum class FlagDropKind : uint8_t {k_none, k_conc, k_in_place}`) set ONLY by `resolveProjectileCollisions` for a direct hit by a `k_grenade` projectile with `payload == k_kinetic` (`k_conc`) or `k_shock` (`k_in_place`) that lands (`damageLands`), and NOT for a self-hit (`source_owner == target_agent`). `applyForcedFlagDrops(next, damage_events, events_out)` runs in `stepWorld` right after `resolveProjectileCollisions` (before `advanceFlags`): for every event with `flag_drop != k_none` whose `target_agent` is a live agent with `arm_item == k_flag` holding a `k_carried` flag: `releaseFlagArm(holder)`, flag `k_flying`, `holder = 0`, `return_remaining_ns = flag_return_ns`, velocity = for `k_conc` `normalize(event.velocity) * k_flag_conc_speed_mm_s + holder.velocity` (event.velocity is the projectile's own velocity; zero vector -> straight up), for `k_in_place` the zero vector; `FlagEvent{k_dropped, holder_id, flag_team, 0}`. One drop per carrier per tick (a second event on the same agent finds no carried flag and does nothing).

### Public API sketch

```cpp
// physics/grenade.hpp
enum class GrenadePayload : std::uint8_t { k_explosive, k_kinetic, k_shock };
inline constexpr std::size_t k_grenade_payload_count = 3;
// grenadePayloadToken(k_shock) == "shock"; grenadePayloadFromToken("shock") == k_shock.

// physics/shock.hpp (new, :types; deps core only)
/// \brief Percent of a target's CURRENT energy a full-strength shock hit removes as hitpoints.
inline constexpr int k_shock_damage_percent_of_energy = 25;
/// \brief How long a shock hit blocks the target's energy regeneration.
inline constexpr NanosecondI64 k_shock_overcharge_ns = 2'000'000'000 * ns;
/// \brief A shock blast's knockback as a percent of an explosive blast's (`Explosion::impulse_percent`).
inline constexpr int k_shock_impulse_percent = 50;
/// \brief Hitpoints a shock hit at falloff `fraction` (1 = direct/centre, 0 = edge) removes from
///   a target with `energy`: `llround(energy * k_shock_damage_percent_of_energy / 100 *
///   fraction)`, never negative; 0 for `energy <= 0`.
/// \pre `0 <= fraction <= 1`.
[[nodiscard]] constexpr std::int32_t shockHitpoints(std::int32_t energy, double fraction);

// physics/state.hpp: PlayerState gains
//   /// Energy regeneration is suspended while > 0 (shock hit); decays by dt each tick.
//   NanosecondI64 overcharge_remaining_ns = 0 * ns;

// physics/explosion.hpp: Explosion gains
//   GrenadePayload payload = GrenadePayload::k_explosive;   // k_shock switches the damage rule
// applyExplosionForce doc gains: "`explosion.payload == k_shock`: per target, damage =
//   shockHitpoints(target.energy, fraction) instead of peak_damage * fraction *
//   damage_percent/100, and the target's overcharge_remaining_ns is raised to
//   k_shock_overcharge_ns whenever the hit lands (damageLands), even at 0 damage."

// physics/events.hpp
/// \brief Whether a direct hit forces a carried flag out of the target's arm: `k_conc` (kinetic
///   payload -- the flag flies off along the hit), `k_in_place` (shock payload -- dropped at the
///   carrier), `k_none` otherwise (every non-grenade kind, explosive payload, splash, self-hit).
enum class FlagDropKind : std::uint8_t { k_none, k_conc, k_in_place };
// DamageEvent gains `FlagDropKind flag_drop = FlagDropKind::k_none;`

// physics/flag_step.hpp
/// \brief Forces the flag out of every carrier named by a `damage_events` entry with `flag_drop
///   != k_none` (see FlagDropKind): the carrier's arm is released, the flag becomes `k_flying`
///   from the carrier's position with velocity `normalize(event.velocity) *
///   k_flag_conc_speed_mm_s + carrier.velocity` for `k_conc` (straight up when `event.velocity`
///   is zero) or zero for `k_in_place`, `return_remaining_ns = next->flag_return_ns`, and a
///   `FlagEvent{k_dropped, carrier, flag_team, 0}` is emitted. Events naming an agent that holds
///   no flag, is dead, or is missing do nothing. Called by stepWorld after
///   resolveProjectileCollisions and before advanceFlags.
/// \pre None. `events_out` may be null. Pure over its inputs.
void applyForcedFlagDrops(WorldState* next, std::vector<DamageEvent> const& damage_events,
                          WorldStepEvents* events_out);

// physics/flag.hpp
/// \brief Speed a kinetic ("conc") direct hit gives a carried flag -- engineering value under
///   `k_flag_hit_max_delta_mm_s`.
inline constexpr std::int64_t k_flag_conc_speed_mm_s = 8000;

// render/hud_bar_values.hpp: hudBarValueText(k_energy) doc: "`<energy>/<max>`, suffixed
//   ` OC` while `snap.overcharge_remaining_ns > 0`".
```

`resolveProjectileCollisions` doc gains the shock and `flag_drop` sentences (direct hit by `k_grenade`/`k_shock`: damage `shockHitpoints(target.energy, 1.0)`, overcharge set; the DamageEvent carries `flag_drop`). `spawnThrownProjectile`/`spawnFiredProjectile`: a `k_shock` payload leaves `damage_percent` unscaled (documented). `world_step.cpp` explosion spawn: `explosion.payload = p.payload` for grenades, `impulse_percent` 200 kinetic / `k_shock_impulse_percent` shock / 100 else; mine blasts the same from `mine.payload`. Loadout screen combo lists "Shock"; config choice literal "explosive|kinetic|shock" (field comment + `game_config_fields.cpp`); `validateLoadout`/`sanitizeLoadout` accept byte 2 through the count. Wire: `k_snapshot_format_version = 29` (`overcharge_remaining_ns`, `Explosion::payload`, payload range 3).

## Acceptance criteria

- `grenadePayloadFromToken("shock") == k_shock`; loadout screen and browser panel offer it; `validateLoadout` accepts it.
- Shock direct hit on an agent with 1000 energy removes 250 hp and sets `overcharge_remaining_ns == k_shock_overcharge_ns`; with 0 energy removes 0 hp and still overcharges.
- Shock splash at half falloff removes 125 hp from that agent; the explosion's impulse is 50 % of an explosive grenade's at the same distance.
- While overcharged an agent standing still gains no energy for 2.0 s and regenerates afterwards; jetting still drains.
- A kinetic grenade's direct hit on a flag carrier (enemy, `damageLands`) releases the arm, the flag leaves at `k_flag_conc_speed_mm_s` (+ carrier velocity) along the hit direction, `FlagEvent k_dropped` with the carrier's id; a shock direct hit drops it with zero velocity; an explosive grenade, a disc, a chaingun round, a splash of either payload, a self-hit and a friendly hit with friendly fire off force nothing.
- Shock mines (mine deployable with `payload == k_shock`) blast with the shock rule.
- The energy bar reads "… OC" while overcharged.
- Wire 29 round-trips the new fields; `replay_test` unchanged for existing scenarios (no explosive/kinetic behaviour changed).
- Trace scene `trace_d_kinetic_conc.sh`: agent 1 (light, team 2, `flag=1`) at x=4000; agent 0 (light, team 1, `grenade=impact:kinetic`) `aim_at:1@0 throw_hold:600@0 --until 300 --trace -`: the trace has `event flag dropped 1 1 0` and afterwards a `flag` line with `phase flying` and non-zero velocity is not in the format -- so assert the flag's x moves by `> 1000` mm within 50 ticks of the drop. `trace_e_shock_drop.sh` (same with `impact:shock`): `event flag dropped` and the flag's x stays within 500 mm over the following 50 ticks.

## Test contract

- `shockHitpoints`: 1000/1.0 -> 250; 1000/0.5 -> 125; 0 -> 0; negative energy -> 0; rounding half away from zero (`llround`).
- `grenade_test`: token round trip; `k_grenade_payload_count == 3`; unknown token -> `k_explosive`.
- `explosion_test`: shock damage per energy and fraction; overcharge raised (and not lowered when already higher); impulse percent applied; explosive/kinetic paths unchanged (existing tests).
- `projectile_test`: shock direct hit damage and overcharge; `flag_drop` on the DamageEvent: kinetic -> `k_conc`, shock -> `k_in_place`, explosive/other kinds -> `k_none`, self-hit -> `k_none`, friendly with FF off -> `k_none`.
- `physics_world_test`: regen blocked while overcharged, decays, resumes; jet drain unaffected.
- `flag_step_test` (`applyForcedFlagDrops`): conc drop velocity direction/magnitude (`|v - carrier.v| == k_flag_conc_speed_mm_s` within 1 mm/s), zero event velocity -> straight up; in-place -> zero; non-carrier target -> no change; dead target -> no change; missing agent -> no change; two events on one carrier -> one drop, one event; `k_none` -> nothing.
- `deployable_step_test`/`world_step`: a shock mine's blast uses the shock rule (one integration case through `stepWorld`).
- `hud_bar_values_test`: energy text with/without " OC".
- `serialization_test`: round trip; payload byte 3 rejected.
- `loadout_test`: `validateLoadout` with `k_shock`; `sanitizeLoadout` keeps it.
- Smoke: both trace scenes in `scene_trace_test`.
- Must NOT be tested: the 25 %/2 s/50 %/8 m/s literals as such (relations only), knockback magnitudes of explosive/kinetic.

## Playtest steps

PLAYTEST "Shock and conc": two humans or one human + a bot carrying the flag on `dangerous_crossing_t2`, ctf. (1) Kinetic impact grenade, direct hit on the enemy carrier: the flag flies several metres in the hit direction and the carrier's arm row returns to grenades. (2) Shock impact grenade, direct hit: the flag drops at the carrier's feet; the carrier's energy bar reads "OC" and does not refill for ~2 s; the damage number scales with their energy (hit a heavy at full energy vs. an empty one). (3) A near miss (splash only) with either payload never drops the flag. Wrong: any drop from splash or from a disc; over-corrected: a shock hit doing more than a quarter of the energy in hitpoints.

## Sequencing

1. `grenade.hpp` (+count/tokens), `shock.hpp`, config choice literal, loadout screen combo, `loadout_test`/`grenade_test`. Green.
2. `PlayerState::overcharge_remaining_ns` + regen block + `Explosion::payload` + shock in `applyExplosionForce` + world_step/deployable_step impulse/payload plumbing + serialization (format 29) + tests.
3. `FlagDropKind` on `DamageEvent`, shock direct hit + `flag_drop` in `resolveProjectileCollisions`, `k_flag_conc_speed_mm_s`, `applyForcedFlagDrops` + `stepWorld` call + tests.
4. HUD "OC" text + test; scenes + `scene_trace_test`; ISSUES: "overcharge has no visual on the suit", "emp/rubber still open"; MAP.md `shock.hpp` mention.

## Open questions

None.

## Ready checklist (planner)

- [x] `\brief`/`\pre` on every new declaration.
- [x] Numbers sourced (CSV payload rows; developer decision; engineering values named as such).
- [x] No new dependency edge (`shock.hpp` depends on `core` only).
- [x] `stepWorld` pure; new state is tick-driven; the call order of `applyForcedFlagDrops` is fixed.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
