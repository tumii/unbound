#pragma once

#include <vector>

#include "src/unbound/physics/events.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/world/map_data.hpp"

// The flag's own per-tick algorithm (PLAN-flag): carry, flight, grounding, timed return, and the
// grab/return/capture touches -- called from world_step.cpp's stepWorld, after the mine chain
// reaction / deployable regen and before the death-attribution block. Lives in :sim (like
// deployable_step.hpp) because advanceFlags calls the ground-clearance kernel
// (world/jet_clearance.hpp).

namespace unbound {

/// \brief Advances every flag of `*next` by one tick. `k_carried`: follows its holder (looked up
///   by id in `next->agents`) and drops where it is when the holder is missing or has `armor <=
///   0` (the holder's arm is restored when present; `k_dropped` event; the drop is `k_flying`
///   with zero velocity and `return_remaining_ns = next->flag_return_ns`). `k_flying`: velocity
///   gains `-k_gravity` and quadratic air drag `-c * |v| * v` (`c` the `k_flag` body's air drag)
///   over `dt` (semi-implicit Euler: velocity first, then position), x/y clamped into
///   `effectivePlayBounds(map)` (a clamped axis's velocity zeroed); the first tick the pole base
///   is at or below the ground found by `clearanceAlong` from `k_flag_ground_probe_up_mm` above
///   it lands and STICKS (PLAN-flag-physics-2, "flag ... should stick the landing"): `z = ground`,
///   velocity `(0, 0, 0)` on every axis, phase `k_dropped` (no ground within
///   `k_flag_ground_probe_range_mm` keeps it flying). `k_dropped`: a planted flag -- position and
///   velocity are never touched here (no slide, no ground re-probe; only an `ExplosionEvent` via
///   `applyFlagHits` can move it again, becoming `k_flying`). `k_flying`/`k_dropped` then decay
///   `return_remaining_ns` by `dt`; reaching 0 returns the flag home (`position = stand`, velocity
///   zero, `k_home`, a `k_returned` event with `agent == 0`). `k_home`: untouched.
/// \pre `dt > 0`; `next->flag_return_ns >= 0`.
/// \detail `events_out` may be null. Pure over its inputs; called by stepWorld before the death
///   prune.
void advanceFlags(WorldState* next, GameMap const& map, NanosecondI64 dt,
                  WorldStepEvents* events_out);

/// \brief Resolves this tick's flag touches, agents then flags in vector order, at most one action
///   per agent per tick, first match wins; only agents with `armor > 0`,
///   `spawn_hold_remaining_ns == 0` AND `!isOvercharged(agent)` (PLAN-overcharge-state: an
///   overcharged agent's arm is inert, so it can neither grab nor return -- and it never has a
///   flag to capture with, since `dropFlagsOfOverchargedCarriers` already took it away the tick
///   it became overcharged) act -- `agent` here is `*next`'s own POST-`step()` state (this
///   function runs after `stepWorld`'s agent loop, not before it), so an agent whose `step()` just
///   raised `overcharge_remaining_ns` above 0 THIS tick (a dash, or a shock hit landed earlier
///   this same tick) is already excluded here, one tick sooner than `step()`'s own arm gates
///   (which read `prev` and so only bite from the NEXT tick): (1) CAPTURE -- an agent with
///   `arm_item == k_flag` touching
///   (`flagTouches`) the first flag of ITS OWN team while that flag is `k_home` returns the flag it
///   carries and releases the arm (`k_captured`); an agent on team 0 has no own flag and never
///   captures; (2) GRAB -- an agent with `armCanHandleFlag(arm_item)` touching a `k_home` or
///   `k_dropped` flag of another team (team 0 is another team to every flag) carries it:
///   `k_carried`, `holder`, the arm becomes `k_flag` (`arm_weapon` is untouched and still names
///   the loadout's arm), `grenades_ready = 1`, charge/cooldown/refill zeroed (`k_grabbed`); (3)
///   RETURN -- an agent with `armCanHandleFlag(arm_item)` touching a `k_dropped` flag of its own
///   team returns it
///   (`k_returned` with `agent` set). A `k_flying` flag is never touched; a carried flag only
///   changes hands through its holder's throw or death.
/// \detail Arm release = `arm_item = armItemForWeapon(arm_weapon); grenades_ready = 0;
///   grenade_reload_remaining_ns = 0` (CSV "on flag pickup, grenades are lost"). `events_out` may
///   be null. Pure over its inputs.
void resolveFlagTouches(WorldState* next, WorldStepEvents* events_out);

/// \brief The throw of a carried flag by `agent` (called by stepWorld from the throw loop when
///   `agent.arm_item == k_flag && agent.throw_requested_this_tick`): the flag `agent` holds leaves
///   from `throwOrigin(agent, aimDirFromViewAngles(agent))` toward `input.aim_target` (the view
///   direction when the target is within 1 mm of the origin) at `flagThrowSpeed()` (PLAN-flag-
///   physics-2: the arm's own throw energy, not the grenade's launch speed) plus `agent.velocity`,
///   phase `k_flying`, `return_remaining_ns = flag_return_ns`, holder 0; the arm is released
///   (`k_thrown`).
/// \pre `agent` is an element of `next->agents`.
/// \detail When `agent` holds no flag (inconsistent state) only the arm is released and no event
///   is emitted. `events_out` may be null.
void launchFlag(WorldState* next, PlayerState& agent, PlayerInputState const& input,
                WorldStepEvents* events_out);

/// \brief Direct hits on a live flag (developer finding 2026-09-13, "flag is still not shootable
///   when off-stand"): a live (not already `should_despawn`) projectile whose swept path this
///   tick (`prev_position` -> `position`, substep-sampled the same way
///   `sweptSphereCapsuleOverlap` avoids tunneling, via `chooseSweepSubstepCount`) enters any
///   `k_flying`/`k_dropped` flag's grab cylinder (`flagTouches`'s own thresholds --
///   `k_flag_grab_radius_mm` horizontal, `k_flag_grab_half_height_mm` vertical, both about
///   `FlagState::position`) is consumed exactly like a terrain hit: `should_despawn` is set (so
///   its own explosion, if its kind has one, still fires from `stepWorld`'s ordinary despawn
///   pipeline), and `damage_out` (optional) receives one `DamageEvent` -- `position` the segment's
///   earliest in-cylinder sample, `velocity` the projectile's own velocity at that sample,
///   `impactor_mass` the projectile's own `weapon::describe(kind).mass` -- which
///   `applyFlagHits` below already knows how to consume. A `k_home`/`k_carried` flag is never a
///   target (a flag in someone's hand or sitting on its own stand cannot be shot off it). Each
///   projectile is consumed by at most the flag its path touches earliest (ties toward the lower
///   `flags` index); a flag can be hit by more than one projectile in the same tick (every such
///   `DamageEvent` contributes -- `applyFlagHits`'s own accumulation rule). A projectile whose
///   `motion` is not `k_free` (a sticky round stuck to a surface or attached to an agent) is never
///   consumed: it ends by its countdown only.
/// \detail `source_owner == target_agent == ` the projectile's own `owner` and `amount == 0`: no
///   agent is actually hit, and every other consumer of `WorldStepEvents::damage`
///   (`GameServer`'s stats, the local/host hit-confirm ding, `stepWorld`'s own death-attribution
///   pass) either reads `target_agent` only to compare it against `source_owner` (a flag hit
///   trivially satisfies neither "someone else was hit" branch, so it changes no stat and rings
///   no hit-confirm) or only matters when the NAMED agent (here, the shooter) is itself the one
///   dying this tick, where it resolves to the shooter's own default self-attribution anyway --
///   this sentinel is deliberately inert to every consumer but `applyFlagHits`, which never reads
///   either field. Pure over its inputs; a map with no flags, or a tick with no live projectiles,
///   is a no-op -- byte-identical to before this fix for a flag-less world (`replay_test`).
///   `damage_out` may be null.
void resolveProjectileFlagHits(std::vector<ProjectileState>* projectiles,
                               std::vector<FlagState> const& flags,
                               std::vector<DamageEvent>* damage_out);

/// \brief Momentum a shot or blast hands a free flag. Only `k_flying`/`k_dropped` flags of
///   `next->flags` are ever touched (a `k_home`/`k_carried` flag never is). (a) DIRECT HITS: each
///   `DamageEvent` whose `position` passes `flagTouches` and whose `impactor_mass > 0` adds
///   `event.velocity * (m / (m + m_flag)) * k_flag_direct_hit_scale` (`m_flag` the `k_flag` body's
///   mass) (the round is absorbed: a perfectly inelastic collision, scaled down --
///   PLAN-flag-physics-2, "should not have any bounce ... easy to shoot it very far away with chain
///   gun even") to a `k_flying` flag ONLY; a `k_dropped` (planted) flag gains nothing at all from a
///   direct hit -- the round is still consumed upstream by `resolveProjectileFlagHits`, only its
///   momentum is discarded here. (b) EXPLOSIONS: each `ExplosionEvent` whose `weapon` has a
///   `weapon::Explosion` with `radius > 0` and whose centre is within that radius of the flag's own
///   centre of mass `com = position + (0, 0, k_flag_com_height_mm)` has a contribution
///   `normalize(com - centre) * (peak_impulse * k_flag_explosion_impulse_scale * (1 - distance /
///   radius) * (push / 100) / m_flag)` (`ẑ` when `com == centre`), `radius`, `peak_impulse` and
///   `push` being that weapon's `weapon::Explosion` -- PLAN-shock-payload-flag-drop fix round 1:
///   `push` (100 = unscaled) gives the flag the SAME payload-scaled blast discount every
///   agent/deployable already gets from `applyExplosionForce`, rather than always assuming a
///   full-strength blast. An event whose weapon has no `weapon::Explosion` (never emitted by
///   `stepWorld`) is skipped. That contribution is added to a `k_flying` flag unconditionally, but
///   to a `k_dropped` (planted) flag ONLY when its own magnitude (before the
///   `k_flag_hit_max_delta_mm_s` clamp below) is `>= k_flag_unearth_min_delta_mm_s`
///   (PLAN-flag-physics-2, "an explosion can unearth it, lift it and move it") -- a sub-threshold
///   blast leaves a planted flag exactly as it was, and several sub-threshold blasts in the same
///   tick never accumulate toward the threshold (each is evaluated alone). An unearthing blast
///   additionally raises the flag's own resulting `velocity.z` to at least
///   `k_flag_unearth_min_lift_mm_s` (so a blast level with the flag's own centre of mass still
///   clears the ground instead of `advanceFlags` re-planting it the very next tick) and the flag
///   becomes `k_flying`. EXCEPT: an `ExplosionEvent` skips a flag entirely (before either of the
///   above) when `damage_events` shows that exact detonation (matched by
///   `(owner, position)`, bit- identical for the same grenade's contact-then-blast) is what
///   `applyForcedFlagDrops` used to drop THIS flag `k_in_place` this same tick -- a shock hit's
///   "drop without extra impulse" must hold in the full tick, not just in `applyForcedFlagDrops`'s
///   own zero-velocity assignment, which the co-located detonation would otherwise immediately
///   override; a DIFFERENT flag within the same blast radius (not the one that detonation dropped)
///   is never exempted. Each single APPLIED contribution (direct hit, or explosion once the
///   `k_dropped` threshold check above has passed) is clamped to `k_flag_hit_max_delta_mm_s` before
///   it is added; contributions accumulate (two qualifying hits/blasts in one tick add twice).
///   `return_remaining_ns` is never changed here.
/// \detail `damage_events`/`explosion_events` are the records `stepWorld` collects this tick
///   regardless of whether its own caller asked for `WorldStepEvents` back (events are otherwise
///   a side channel that never feeds back into `WorldState` -- this is the one exception, so the
///   caller-visible `events_out` argument being null must never change what this function does).
///   A zero-mass `DamageEvent` (melee, splash) contributes nothing. Pure; empty `next->flags` is a
///   no-op.
void applyFlagHits(WorldState* next, std::vector<DamageEvent> const& damage_events,
                   std::vector<ExplosionEvent> const& explosion_events);

/// \brief Forces the flag out of every carrier named by a `damage_events` entry with `flag_drop
///   != k_none` (see `FlagDropKind`, physics/events.hpp): the carrier's arm is released (as a
///   capture/throw/death does), the flag becomes `k_flying` from the carrier's position with
///   velocity `normalize(event.velocity) * k_flag_conc_speed_mm_s + carrier.velocity` for
///   `k_conc` (straight up, i.e. `(0, 0, 1) * k_flag_conc_speed_mm_s + carrier.velocity`, when
///   `event.velocity` is the zero vector) or the zero vector for `k_in_place`,
///   `return_remaining_ns = next->flag_return_ns`, and a `FlagEvent{k_dropped, carrier_id,
///   flag_team, 0}` is emitted. An event naming an agent that is missing, has `armor <= 0`, does
///   not have `arm_item == k_flag`, or is not the CURRENT holder of a `k_carried` flag (e.g. a
///   second event on the same carrier this same tick, after the first has already dropped it)
///   does nothing.
/// \pre None. `events_out` may be null. Pure over its inputs. Called by stepWorld right after
///   `resolveProjectileCollisions` and before `advanceFlags` -- so the newly `k_flying` flag is
///   already carried-forward by the time `advanceFlags` steps every flag's flight/ground physics
///   for this same tick, rather than waiting a full tick behind the drop.
/// \detail A `k_in_place` drop's own zero velocity assignment here is not the end of the story:
///   the SAME grenade almost always also detonates this same tick (every chassis explodes on an
///   agent contact, regardless of payload), and `applyFlagHits` (called later this tick) would
///   otherwise immediately push the newly `k_flying` flag from that co-located blast. That
///   exemption -- "this flag is exempt from the push of the explosion that dropped it" -- lives in
///   `applyFlagHits` itself (matched against the very `DamageEvent{..., flag_drop = k_in_place}`
///   this function consumed, by `(source_owner, position)`), not here: this function only ever
///   sets the flag's velocity once, from `damage_events` alone, and has no `ExplosionEvent` to
///   reason about.
void applyForcedFlagDrops(WorldState* next, std::vector<DamageEvent> const& damage_events,
                          WorldStepEvents* events_out);

/// \brief Every living (`armor > 0`), NOT currently spawn-held (`spawn_hold_remaining_ns == 0`)
///   agent of `*next` with `arm_item == k_flag` and `isOvercharged(agent)` (PLAN-overcharge-state:
///   overcharge, whether from a dash or a shock blast, drops a carried flag the very tick it
///   starts) lets its flag go: the arm is released (as a throw does, `releaseFlagArm`), and, when
///   it is the CURRENT holder of a `k_carried` flag, that flag becomes `k_flying` at its carried
///   position (== the agent's own position) with velocity = the agent's own velocity (let go, not
///   pushed -- unlike `applyForcedFlagDrops`'s `k_conc`, no extra speed is added),
///   `return_remaining_ns = next->flag_return_ns`, `holder = 0`, and a `FlagEvent{k_dropped,
///   agent.agent_id, flag_team, 0}` is appended to `events_out`. A spawn-held agent is skipped
///   entirely, arm included -- the same invulnerability every other flag rule
///   (`applyForcedFlagDrops`, `resolveFlagTouches`) already grants a materialising body, needed
///   here because a direct shock hit still raises `overcharge_remaining_ns` on a spawn-held target
///   (`resolveProjectileCollisions`'s own `damageLands`-only gate) even though its OWN flag_drop is
///   suppressed. An overcharged agent with `arm_item == k_flag` but holding no flag (inconsistent
///   state) only has its arm released -- no event. An overcharged agent NOT holding
///   `arm_item == k_flag` is untouched. A dead (`armor <= 0`) agent is left to `advanceFlags`' own
///   drop-on-death path.
/// \pre None. `events_out` may be null. Pure over its inputs. Called by stepWorld immediately
///   before `advanceFlags`, after `applyForcedFlagDrops` -- so a shock hit's own forced drop (a
///   direct hit, `k_in_place`) and this overcharge drop can never both fire for the same carrier
///   on the same tick (the direct hit already took the flag and cleared `arm_item` before this
///   runs), and a splash-only overcharge (no direct hit, `applyForcedFlagDrops` never named this
///   carrier) is caught here instead.
void dropFlagsOfOverchargedCarriers(WorldState* next, WorldStepEvents* events_out);

}  // namespace unbound
