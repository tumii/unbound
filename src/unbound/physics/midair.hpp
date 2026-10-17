#pragma once

#include <cstdint>

#include "src/unbound/physics/state.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {

/// \brief How a hit reached its target, as the midair rule tells hits apart (only
///   the hit's own cause).
enum class HitDelivery : std::uint8_t {
    k_direct,             ///< the round's own contact with the target (resolveProjectileCollisions)
    k_own_contact_blast,  ///< the blast of a round whose contact with this same target ended it
                          ///< this tick (ProjectileScratch::struck_agent), dealt to that target
    k_other,              ///< any other blast (surface, terrain, structure, deployable, fuse,
                          ///< lifetime, proximity, round-round, mine, a sticky timer, a bystander
                          ///< of a contact blast), melee, environment, collision
};

/// \brief Whether `body` is in flight for the midair rule: none of `body.grounded`,
///   `body.skiing`, `body.ski_locked` is set.
/// \detail Read on the body step() produced this tick. `grounded` already covers bearing terrain
///   within k_ground_epsilon_mm, a walkable structure or deployable top (`structure_supported`)
///   and a ski layer within k_ski_layer + k_ski_layer_ramp; `skiing` covers the ski field engaged
///   anywhere within k_ski_range; `ski_locked` is the wall lock (the draft's "clamped"). Each flag
///   alone makes the result false. No other field is read: jetting, velocity and
///   `structure_supported` on their own play no part. Pure.
[[nodiscard]] constexpr bool isAirborne(AgentBody const& body) {
    return !body.grounded && !body.skiing && !body.ski_locked;
}

/// \brief Whether a hit delivered as `delivery` by a round of `weapon`, owned by agent
///   `source_agent` on team `source_team`, on `target` is a midair.
/// \detail True iff all of: `delivery != HitDelivery::k_other`; `weapon::countsMidair(weapon)`;
///   `source_agent != target.agent_id`; the two are not team-mates (`source_team == 0 ||
///   target.team_id == 0 || source_team != target.team_id`, the friendly-fire-off rule of
///   damageLands, applied whatever the session's friendly_fire); `isAirborne(target.body)`.
///   Only target.agent_id, target.team_id and target.body are read (a grapple cord, the spawn
///   hold and the suit play no part). The hit's amount is not an input (the emitters gate on it,
///   see DamageEvent::midair). Defined for every input. Pure.
[[nodiscard]] constexpr bool isMidairHit(HitDelivery delivery, weapon::WeaponType weapon,
                                         std::uint64_t source_agent, std::uint8_t source_team,
                                         PlayerState const& target) {
    bool const hostile =
        source_team == 0 || target.spawn.team_id == 0 || source_team != target.spawn.team_id;
    return delivery != HitDelivery::k_other && weapon::countsMidair(weapon) &&
           source_agent != target.spawn.agent_id && hostile && isAirborne(target.live.body);
}

}  // namespace unbound
