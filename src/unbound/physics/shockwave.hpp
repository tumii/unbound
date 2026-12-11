/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/physics/late_action.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"

// The push pass of shockwave parts (the boom blaster's growing spheres): who a part reaches this
// tick, how hard and in which direction it pushes, and the damage each push deals.
namespace unbound {

/// \brief One shockwave push on a planted (`k_dropped`) flag this tick: the flag's index in
///   `WorldState::flags`, the velocity change (mm/s) the push gives it, and the pushing part's
///   owner. `unearthPlantedFlags` adds it to the flag's unearth sum like a blast's push.
/// \todo ISSUE 26-12-08-14 Shockwave pushes on planted flags ignore map cover
struct PlantedFlagPush {
    std::size_t flag_index = 0;
    Vec3d velocity_delta{};
    std::uint64_t owner = 0;
};

/// \brief The direction a shockwave part moving along `velocity` pushes a target whose reference
///   point is `target` while the part's centre is at `centre`: `unit(unit(velocity) + unit(target
///   - centre))`, or `unit(velocity)` when `target == centre` or that sum is shorter than 1e-6.
///   The zero vector when `velocity` is zero and `target == centre`. Pure.
[[nodiscard]] Vec3d shockwavePushDirection(Vec3d const& velocity, Vec3d const& centre,
                                           Vec3d const& target);

/// \brief One tick of a late shockwave part's catch-up flight, recorded by stepWorld: part
///   `round_id` moved from `from` to `to` in the step clocked `tick` (before the tick being
///   produced) and had bounced `bounces` times after it. Recorded only for steps after which the
///   part was `k_free`, not `should_despawn` and inside the map.
struct LateShockwaveSweep {
    std::uint64_t round_id = 0;
    TickPoint tick = tickFromNanos(0);
    Vec3Point<ExactLength> from;
    Vec3Point<ExactLength> to;
    std::uint8_t bounces = 0;
};

/// \brief One shot recoil stepWorld applied this tick: agent `agent_id`'s velocity changed by
///   `velocity_delta` (whole mm/s).
/// \detail An element whose `agent_id` names no agent passed to `applyShockwavePushes` is ignored.
struct ShotRecoil {
    std::uint64_t agent_id = 0;
    Vec3<ExactSpeed> velocity_delta{};
};

/// \brief Every shockwave part's pushes this tick, its catch-up flight included.
/// \detail Order and late sweeps: for each round with a `k_shockwave` body, in ascending
///   `spawn.id` order, first every element of `late_sweeps` with its `round_id`, in ascending
///   `tick` order (stable for equal ticks), then its in-time sweep (`prev_position` to `position`
///   at `now`, described below) when it is `k_free`, not `should_despawn` and without
///   `left_map_at`. A round with late sweeps runs them whatever its state at the call (a part
///   that left the map or despawned still gets them). A late sweep at tick `τ` is judged as the
///   in-time sweep would have been at `τ`, by the same three target rules below with these
///   substitutions: segment `from` to `to`, `R = projectileRadius(p, τ)`, `J = shockwavePush(p,
///   τ)`, the owner eligible iff the sweep's `bounces >= 1`, `w = to` (the part's velocity `v` is
///   still its velocity at the call). Agents and free flag rounds are tested, and pushed, as if
///   each stood moved back by `velocity * (now - τ)` (its velocity before this tick's shot
///   recoil: its velocity on entry to this call, before any push of this call, minus every
///   `velocity_delta` of `shot_recoils` naming its `agent_id`; a free flag round's velocity on
///   entry; in mm/s times seconds; `shot_recoils` is read for nothing else), both ends of its swept
///   volume and its push reference point (capsule centre, flag centre of mass) alike. Planted flags
///   are tested where they are. Every push, late or in time, changes velocities now; its damage is
///   applied, and its `DamageEvent` built, at `now` with the agent's current position. All sweeps
///   of a part share `p.live.shockwave_hits`, so a target is pushed at most once per part, by the
///   first sweep in this order that reaches it. An element whose `round_id` names no `k_shockwave`
///   round in `projectiles` is ignored. With empty `late_sweeps` the result is exactly the in-time
///   pass alone.
/// \detail The in-time sweep: for each round with a `k_shockwave` body that is `k_free`, not
///   `should_despawn` and without `left_map_at`, in ascending `spawn.id` order, with `R =
///   projectileRadius(p, now)`, `J = shockwavePush(p, now)` (unbound/kinematics/projectile.hpp), `w
///   = p.live.position` and `v` its velocity; its hit list is `p.live.shockwave_hits`:
///   - Agents, in ascending `agent_id` order while the list holds fewer than
///     `weapon::k_shockwave_max_pushes` agents: every agent with `armor > 0`, not spawn-held
///     (`spawn_hold_remaining_ns == 0`), not yet in the list, other than `p.spawn.owner` unless
///     `bounces >= 1` (a boom jump), whose capsule (swept from its `prev_position` to its
///     `position`, as `resolveProjectileCollisions` builds it) the sphere of radius `R` swept from
///     `prev_position` to `position` touches (`sweptSphereCapsuleOverlap`). Its velocity gains `J /
///     suit mass` along `shockwavePushDirection(v, w, c)`, `c` the capsule's centre at `position`
///     (feet + half its height), rounded to whole mm/s, and its id is recorded. The push
///     also deals `llround(bluntHitpoints(J))` hitpoints through `applyFrontalDamage`
///     (physics/buckler_block.hpp: a blocking buckler facing the part first, then the shield; at
///     `now`, `toward_source` = the part's centre minus the swept capsule centre) where
///     `damageLands(p.spawn.owner, p.spawn.owner_team, agent, rules.friendly_fire)` (self always
///     lands); when hitpoints are removed `damage_out` gets a `DamageEvent` {owner, the agent, the
///     amount, the agent's position, the part's velocity, `k_projectile`, `p.spawn.weapon`, no flag
///     drop, not midair, shield blocked, yaw toward the part}. At 0 no hitpoints, no `DamageEvent`;
///     a hit a blocking buckler absorbs whole removes no hitpoints, so it raises none either,
///     while the push applies as without the buckler. A push never forces a flag drop.
///     `block_out` (optional) receives one `BucklerBlockEvent` (state/events.hpp) per hit whose
///     `applyFrontalDamage` absorbed > 0, appended in the same order as its `DamageEvent`s; nullptr
///     skips it. Never changes the agents.
///   - Free flag rounds (body `k_flag`, `k_free`, not `should_despawn`), in ascending `spawn.id`
///     order while the list holds fewer than `k_max_teams` flags: one whose hit volume (pole base
///     swept from `prev_position` to `position`, each lowered by the flag body radius) the swept
///     sphere touches (`sweptSphereFlagHit`), not yet in the list, gains `J * k_flag_impulse_scale
///     / flag body mass` along `shockwavePushDirection(v, w, base + (0, 0, k_flag_com_height_mm))`
///     (base at its `position`), rounded to whole mm/s; its id is recorded.
///   - Planted flags (`flags` with phase `k_dropped`), in index order while the list has room: one
///     whose hit volume at `position` the swept sphere touches, keyed `flagProjectileId(index,
///     launches)` and not yet in the list, adds a `PlantedFlagPush` of `J *
///     k_planted_flag_impulse_scale / flag body mass` along the same direction rule (centre of mass
///     at its `position`) to `planted_out`; the key is recorded.
///   A part that is not `k_shockwave` is untouched, and every other round is untouched. A target
///   in a part's list is never pushed by that part again, so one shot pushes a target at most
///   once per part. Deterministic, pure in its arguments.
/// \detail Boom jumping: parts bounce as points (stepProjectile), so a rebound reaches its own
///   shooter only on a steep shot at the floor beside the feet (about 85 degrees down on flat
///   ground); at shallower aims (60 degrees) the rebound leaves forward and the shooter feels the
///   recoil alone.
/// \detail Late frames (`late_frames`, default none): a late sweep at τ tests and pushes an agent
///   for which `frameAgent(late_frames, τ, now, agent_id)` (physics/late_judge.hpp) gives an entry
///   at that entry's capsule (swept from its `body.prev_position` to its `body.position`) with that
///   entry's capsule centre at `body.position` as its push reference point, instead of moving the
///   agent back; every other agent is moved back as above. Its push and damage still land at `now`
///   on the agent in `agents`. Empty `late_frames` gives exactly the result without it.
/// \detail `late_owner_pushes` (optional): receives one `LateImpulse{p.spawn.owner, τ, the
///   velocity change, k_after_step}` per push a late sweep at τ gives the part's own owner, in
///   push order; nullptr skips it. Never affects the result.
/// \pre every agent's suit mass > 0; `now` the tick being stepped (`>=` every part's
///   `spawn_timestamp`); every element of `late_sweeps` has its round's `spawn_timestamp <= tick
///   < now`.
void applyShockwavePushes(std::vector<ProjectileState>& projectiles,
                          std::vector<PlayerState>& agents, std::span<FlagState const> flags,
                          SessionRules const& rules, TickPoint now,
                          std::span<LateShockwaveSweep const> late_sweeps,
                          std::span<ShotRecoil const> shot_recoils,
                          std::vector<DamageEvent>& damage_out,
                          std::vector<PlantedFlagPush>& planted_out,
                          std::vector<BucklerBlockEvent>* block_out = nullptr,
                          std::span<LateJudgeFrame const> late_frames = {},
                          std::vector<LateImpulse>* late_owner_pushes = nullptr);

}  // namespace unbound
