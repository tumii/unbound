/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/client/round_contact.hpp"

#include <cmath>

#include "src/unbound/physics/buckler_dome_hit.hpp"
#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/fuse.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/direct_hit.hpp"
#include "unbound/kinematics/buckler.hpp"
#include "unbound/kinematics/buckler_dome.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/weapon_pose.hpp"

namespace unbound {

namespace {

/// \brief `p` as a typed length vector.
Vec3<Length> lengthVec(Vec3Point<ExactLength> const& p) { return {p.x, p.y, p.z}; }

/// \brief `v` rounded to whole mm, as the kernel stores positions.
Vec3Point<ExactLength> wholeMmPoint(Vec3<Length> const& v) {
    return {std::llround(v.x.numerical_value_in(mm)) * mm,
            std::llround(v.y.numerical_value_in(mm)) * mm,
            std::llround(v.z.numerical_value_in(mm)) * mm};
}

/// \brief The swept box of `target`'s capsule.
Aabb capsuleBox(ContactTarget const& target) {
    return sweptCapsuleAabb(target.bottom_prev, target.bottom_now, target.top_prev, target.top_now,
                            target.radius);
}

}  // namespace

ContactTarget contactTargetOf(PlayerState const& agent, TickPoint tick) {
    Capsule const volume = suitCapsule(agent.spawn.suit_type);
    Vec3<Length> const center_offset{0.0 * mm, 0.0 * mm, volume.heightMm() * 0.5};
    ContactTarget target;
    target.agent_id = agent.spawn.agent_id;
    target.dome_centre_prev = lengthVec(agent.live.body.prev_position) + center_offset;
    target.dome_centre_now = lengthVec(agent.live.body.position) + center_offset;
    capsuleAxisEndpoints(target.dome_centre_prev, volume, target.bottom_prev, target.top_prev);
    capsuleAxisEndpoints(target.dome_centre_now, volume, target.bottom_now, target.top_now);
    target.radius = volume.radius_mm;
    target.dome_up = bucklerBlocking(agent, tick);
    target.dome_radius = bucklerDomeRadius(agent.spawn.suit_type);
    target.dome_pole = aimDirFromViewAngles(agent);
    return target;
}

std::optional<RoundContact> firstAgentContact(ProjectileState const& round, TickPoint tick,
                                              std::span<ContactTarget const> targets) {
    if (targets.empty()) return std::nullopt;
    if (projectileBehavior(round) == weapon::ImpactBehavior::k_landing) return std::nullopt;
    weapon::ProjectileType const kind = projectileBody(round);
    if (kind == weapon::ProjectileType::k_shockwave) return std::nullopt;
    bool const left_this_tick =
        round.live.left_map_at.has_value() && *round.live.left_map_at == tick;
    if (round.live.left_map_at.has_value() && !left_this_tick) return std::nullopt;
    bool const fresh_stick =
        round.live.motion == ProjectileMotion::k_stuck && round.scratch.stuck_this_tick;
    if (round.live.motion != ProjectileMotion::k_free && !fresh_stick) return std::nullopt;

    Vec3<Length> const prev = lengthVec(round.live.prev_position);
    Vec3<Length> const now = lengthVec(round.live.position);
    ContactRule const rule = contactRule(round, tick);

    if (!round.live.should_despawn && !fresh_stick && !left_this_tick &&
        rule.proximity_radius > 0.0 * mm) {
        Length const proximity_radius = rule.proximity_radius;
        Aabb const proximity_box =
            sweptSphereAabb(prev, now, proximity_radius + k_sweep_box_pad_mm * mm);
        for (ContactTarget const& target : targets) {
            if (!aabbsMeet(proximity_box, capsuleBox(target))) continue;
            double hit_t = 0.0;
            Vec3<double> normal{};
            Length penetration{};
            if (sweptSphereCapsuleOverlap(prev, now, 0.0 * mm, target.bottom_prev,
                                          target.bottom_now, target.top_prev, target.top_now,
                                          target.radius + proximity_radius, &hit_t, &normal,
                                          &penetration)) {
                return RoundContact{.agent_id = target.agent_id,
                                    .point = round.live.position,
                                    .kind = RoundContactKind::k_proximity,
                                    .attaches = false};
            }
        }
    }

    bool const came_loose = !fresh_stick && rule.sticks && round.live.armed_remaining_ns > 0 * ns;
    if (came_loose) return std::nullopt;

    Length const radius = weapon::describe(kind).radius;
    NanosecondI64 const age = tick - round.spawn.spawn_timestamp;
    Aabb const round_box = sweptSphereAabb(prev, now, radius + k_sweep_box_pad_mm * mm);
    ContactTarget const* best = nullptr;
    double best_t = 0.0;
    bool best_is_dome = false;
    for (ContactTarget const& target : targets) {
        bool const is_owner = round.spawn.owner == target.agent_id;
        if (kind != weapon::ProjectileType::k_ball && is_owner && age < k_owner_collision_grace) {
            continue;
        }
        double hit_t = 0.0;
        Vec3<double> normal{};
        Length penetration{};
        if (aabbsMeet(round_box, capsuleBox(target)) &&
            sweptSphereCapsuleOverlap(prev, now, radius, target.bottom_prev, target.bottom_now,
                                      target.top_prev, target.top_now, target.radius, &hit_t,
                                      &normal, &penetration) &&
            (best == nullptr || hit_t < best_t)) {
            best = &target;
            best_t = hit_t;
            best_is_dome = false;
        }
        if (!target.dome_up) continue;
        std::optional<DomeEntry> const dome =
            sweptSphereDomeEntry(prev, now, radius, target.dome_centre_prev, target.dome_centre_now,
                                 target.dome_radius, target.dome_pole);
        if (dome.has_value() &&
            (best == nullptr || dome->t < best_t || (dome->t == best_t && !best_is_dome))) {
            best = &target;
            best_t = dome->t;
            best_is_dome = true;
        }
    }
    if (best == nullptr) return std::nullopt;
    if (alwaysBouncesOffAgents(round.spawn.weapon) || !rule.armed) return std::nullopt;

    weapon::Fuse const* const fuse = extension<weapon::Fuse>(round.spawn.weapon);
    bool const attaches = rule.sticks && fuse != nullptr && fuse->fuse_after_impact > 0 * ns;
    return RoundContact{.agent_id = best->agent_id,
                        .point = wholeMmPoint(prev + (now - prev) * best_t),
                        .kind = RoundContactKind::k_hit,
                        .attaches = attaches};
}

}  // namespace unbound
