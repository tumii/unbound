/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/projectile.hpp"

// A read-only mirror of the agent gates of resolveProjectileCollisions (physics/projectile.hpp):
// whether the kernel would end or stick one round on an agent at one tick. Pure.
namespace unbound {

/// \brief One agent as a target of round contacts at one tick: what resolveProjectileCollisions
///   (physics/projectile.hpp) precomputes per agent. Build with contactTargetOf.
struct ContactTarget {
    std::uint64_t agent_id = 0;
    /// Capsule axis end points at tick start (from body.prev_position) and end (body.position),
    /// each centre lifted by half suitCapsule(suit).heightMm(), as capsuleAxisEndpoints gives.
    Vec3<Length> bottom_prev, top_prev, bottom_now, top_now;
    /// The suit capsule's radius.
    Length radius;
    /// bucklerBlocking(agent, tick); the dome fields below are meaningful only when set.
    bool dome_up = false;
    /// The dome centre (the capsule centre) at tick start and end.
    Vec3<Length> dome_centre_prev, dome_centre_now;
    /// bucklerDomeRadius(suit).
    Length dome_radius;
    /// aimDirFromViewAngles(agent): the direction the dome faces.
    Vec3<double> dome_pole;
};

/// \brief `agent` as a contact target at `tick`: its suit's capsule swept from
///   body.prev_position to body.position, and its buckler dome when bucklerBlocking(agent, tick)
///   (radius bucklerDomeRadius(suit), pole aimDirFromViewAngles(agent), centres the capsule
///   centres). Pure.
/// \pre `agent.spawn.suit_type` is a valid suit (suitCapsule's own); not checked.
[[nodiscard]] ContactTarget contactTargetOf(PlayerState const& agent, TickPoint tick);

/// \brief How a round met an agent.
enum class RoundContactKind : std::uint8_t {
    k_hit,        ///< it touched the capsule or dome and despawns or sticks there
    k_proximity,  ///< its live proximity fuse triggered on the agent
};

/// \brief Where and on whom a round ended or stuck on an agent.
struct RoundContact {
    std::uint64_t agent_id = 0;
    /// k_hit: the first touch, prev_position + (position - prev_position) * t rounded to whole mm;
    /// k_proximity: the round's position (the kernel does not move a proximity-triggered round).
    Vec3Point<ExactLength> point;
    RoundContactKind kind = RoundContactKind::k_hit;
    /// k_hit only: the kernel attaches the round to the agent instead of ending it
    /// (contactRule(round, tick).sticks and its weapon's weapon::Fuse::fuse_after_impact > 0).
    /// Always false for k_proximity.
    bool attaches = false;
};

/// \brief Whether the kernel would end or stick `round` on an agent of `targets` at `tick`,
///   without changing anything: the agent rules of resolveProjectileCollisions for one round.
/// \pre `round` is the round's state right after its stepProjectile at `tick` (its
///   prev_position -> position is that tick's path); `round.spawn.weapon != k_none`;
///   `tick >= round.spawn.spawn_timestamp` (contactRule's own). Not checked; a violation gives an
///   unspecified result.
/// \detail Never a contact (nullopt): a `k_shockwave` body or `k_landing` behaviour; a round with
///   `left_map_at` set to another tick than `tick`; a round whose motion is not `k_free` unless
///   it is `k_stuck` with `scratch.stuck_this_tick`; empty `targets`.
/// \detail Proximity first: when the round is not `should_despawn`, not freshly stuck, did not
///   leave the map at `tick`, and `r = contactRule(round, tick).proximity_radius > 0`, the first
///   target in order whose swept capsule, grown by `r`, meets the round's swept centre (radius 0)
///   gives {that agent, round.live.position, k_proximity}. The owner counts, with no grace.
/// \detail Then a sticky round that came loose (`contactRule(...).sticks`, not freshly stuck,
///   `armed_remaining_ns > 0`) has no contact. Otherwise the earliest touch along the round's path
///   of its sphere (radius `weapon::describe(projectileBody(round)).radius`) with any target's
///   swept capsule or, when `dome_up`, its dome's front cap (sweptSphereDomeEntry) wins; a dome
///   wins a tie with a capsule, a lower index any other tie. The target whose agent_id is
///   `round.spawn.owner` is skipped while `tick - spawn_timestamp < k_owner_collision_grace`,
///   unless the body is `k_ball`. When the winning touch is a bouncing contact
///   (`alwaysBouncesOffAgents(weapon)` or `!contactRule(round, tick).armed`) the result is nullopt
///   (the round keeps flying); otherwise {that agent, touch point, k_hit, attaches as documented
///   on RoundContact}. No team or friendly-fire test: the kernel stops a round on a teammate too.
///   Pure.
[[nodiscard]] std::optional<RoundContact> firstAgentContact(ProjectileState const& round,
                                                            TickPoint tick,
                                                            std::span<ContactTarget const> targets);

}  // namespace unbound
