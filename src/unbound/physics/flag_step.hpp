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

/// \brief Advances every flag of `*next` by one tick: a carried flag follows its holder (looked
///   up by id in `next->agents`) and drops where it is when the holder is missing or has
///   `armor <= 0` (the holder's arm is restored when present); a flying flag falls under
///   `k_gravity` with no drag, x/y clamped into `effectivePlayBounds(map)` (a clamped axis's
///   velocity is zeroed), and settles to `k_dropped` at the first tick its pole base is at or below
///   the ground found by `clearanceAlong` from `k_flag_ground_probe_up_mm` above it (no ground
///   within `k_flag_ground_probe_range_mm` below keeps it flying); a flying or dropped flag's
///   `return_remaining_ns` decays by `dt` and reaching 0 returns it home (`position = stand`,
///   `k_home`, a `k_returned` event with `agent == 0`). A home flag is untouched.
/// \pre `dt > 0`; `next->flag_return_ns >= 0`.
/// \detail A drop sets `return_remaining_ns = next->flag_return_ns` and phase `k_flying` with
///   zero velocity (so it settles to the ground through the ordinary flight rule). `events_out`
///   may be null. Pure over its inputs; called by stepWorld before the death prune.
void advanceFlags(WorldState* next, GameMap const& map, NanosecondI64 dt,
                  WorldStepEvents* events_out);

/// \brief Resolves this tick's flag touches, agents then flags in vector order, at most one action
///   per agent per tick, first match wins; only agents with `armor > 0` and
///   `spawn_hold_remaining_ns == 0` act: (1) CAPTURE -- an agent with `arm_item == k_flag` touching
///   (`flagTouches`) the first flag of ITS OWN team while that flag is `k_home` returns the flag it
///   carries and releases the arm (`k_captured`); an agent on team 0 has no own flag and never
///   captures; (2) GRAB -- an agent with `armCanHandleFlag(arm_item)` touching a `k_home` or
///   `k_dropped` flag of another team (team 0 is another team to every flag) carries it:
///   `k_carried`, `holder`, the arm becomes `k_flag` with `stowed_arm_item` remembering the old
///   item, `grenades_ready = 1`, charge/cooldown/refill zeroed (`k_grabbed`); (3) RETURN -- an
///   agent with `armCanHandleFlag(arm_item)` touching a `k_dropped` flag of its own team returns it
///   (`k_returned` with `agent` set). A `k_flying` flag is never touched; a carried flag only
///   changes hands through its holder's throw or death.
/// \detail Arm release = `arm_item = stowed_arm_item; grenades_ready = 0;
///   grenade_reload_remaining_ns = 0` (CSV "on flag pickup, grenades are lost"). `events_out` may
///   be null. Pure over its inputs.
void resolveFlagTouches(WorldState* next, WorldStepEvents* events_out);

/// \brief The throw of a carried flag by `agent` (called by stepWorld from the throw loop when
///   `agent.arm_item == k_flag && agent.throw_requested_this_tick`): the flag `agent` holds leaves
///   from `throwOrigin(agent, aimDirFromViewAngles(agent))` toward `input.aim_target` (the view
///   direction when the target is within 1 mm of the origin) at
///   `weaponSpec(k_arm_throw).launch_speed_mm_per_second` plus `agent.velocity`, phase `k_flying`,
///   `return_remaining_ns = flag_return_ns`, holder 0; the arm is released (`k_thrown`).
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
///   earliest in-cylinder sample, `velocity` the projectile's own velocity at that sample --
///   which `applyFlagHits` below already knows how to consume. A `k_home`/`k_carried` flag is
///   never a target (a flag in someone's hand or sitting on its own stand cannot be shot off it).
///   Each projectile is consumed by at most the flag its path touches earliest (ties toward the
///   lower `flags` index); a flag can be hit by more than one projectile in the same tick (only
///   the first such `DamageEvent`, in `damage_out`'s own order, actually moves it --
///   `applyFlagHits`'s own rule).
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

/// \brief Physics reaction to a shot flag (developer finding 2026-09-13, "it can be shot and thus
///   moved if, and only if, it is not in someone's hand and obviously not when it is on the flag
///   stand"): for every `k_flying`/`k_dropped` flag of `next->flags` (a `k_home`/`k_carried` flag
///   is never touched), the first element of `damage_events` whose `position` lands within
///   `flagTouches` of the flag gives it `event.velocity * k_flag_hit_velocity_scale` and sets
///   `k_flying`; failing that, the first element of `explosion_events` whose blast reaches the
///   flag's own pole base -- `distance(flag, explosion) <=
///   yieldPropertiesForProjectile(explosion.kind).explosion_radius_mm`, the SAME reach an agent's
///   own splash damage/impulse uses, deliberately wider than `flagTouches` (a grenade going off
///   4 m from a dropped flag still kicks it, unlike a direct hit, which must actually land on the
///   flag) -- instead gives it straight up `k_flag_hit_up_mm_s`, scaled by `max(0, 1 -
///   distance(flag, explosion) / explosion_radius_mm)` (a zero-radius kind's explosion never moves
///   a flag), and sets `k_flying`. Either way `return_remaining_ns` is left exactly as
///   `advanceFlags` set it earlier this same tick (never reset, never re-seeded) -- the timer
///   keeps counting down through the hit. At most one impact moves a given flag this tick (the
///   first match in each vector's own order; a `DamageEvent` match takes priority over an
///   explosion match).
/// \detail `damage_events`/`explosion_events` are the SAME `DamageEvent`/`ExplosionEvent` records
///   `stepWorld` collects internally this tick regardless of whether its own caller asked for
///   `WorldStepEvents` back (events are otherwise a side channel that never feeds back into
///   `WorldState` -- this is the one exception, so the caller-visible `events_out` argument being
///   null must never change what this function does; `stepWorld` always builds these two vectors
///   before calling it). `damage_events` now includes both an ordinary agent hit that happens to
///   land within a dropped/flying flag's own grab cylinder AND, since this fix, a direct hit
///   `resolveProjectileFlagHits` recorded on the flag itself -- both take the same
///   `flagTouches`-gated branch above, indistinguishably. Pure over its inputs; a map with no
///   flags leaves `next->flags` empty and this a no-op.
void applyFlagHits(WorldState* next, std::vector<DamageEvent> const& damage_events,
                   std::vector<ExplosionEvent> const& explosion_events);

}  // namespace unbound
