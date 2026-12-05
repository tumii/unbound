/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/speed_lance.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "src/unbound/physics/melee_line.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/armor_hit.hpp"
#include "unbound/game/speed_lance.hpp"
#include "unbound/kinematics/left_hand.hpp"
#include "unbound/kinematics/speed_lance.hpp"
#include "unbound/kinematics/volume.hpp"

namespace unbound {

namespace {

struct LanceStrike {
    std::size_t attacker = 0;
    std::size_t target = 0;
    Speed closing;
    Vec3<double> direction;
};

Vec3<Length> toLengthVec(Vec3Point<ExactLength> const& p) { return {p.x, p.y, p.z}; }

Vec3<ExactSpeed> toExactSpeedVec(Vec3<Speed> const& v) {
    return {static_cast<std::int64_t>(std::llround(v.x.numerical_value_in(mm / s))) * (mm / s),
            static_cast<std::int64_t>(std::llround(v.y.numerical_value_in(mm / s))) * (mm / s),
            static_cast<std::int64_t>(std::llround(v.z.numerical_value_in(mm / s))) * (mm / s)};
}

Vec3<Length> capsuleCentre(PlayerState const& agent) {
    Capsule const volume = suitCapsule(agent.spawn.suit_type);
    return toLengthVec(agent.live.body.position) +
           Vec3<Length>{0.0 * mm, 0.0 * mm, volume.heightMm() * 0.5};
}

std::optional<LanceStrike> findStrike(GameMap const& map, std::vector<PlayerState> const& agents,
                                      std::size_t a, bool friendly_fire) {
    PlayerState const& attacker = agents[a];
    SpeedLanceAxis const axis = speedLanceAxis(attacker);
    std::optional<std::size_t> best;
    Length best_along = 0.0 * mm;
    for (std::size_t t = 0; t < agents.size(); ++t) {
        if (t == a) continue;
        PlayerState const& target = agents[t];
        if (target.live.vitals.armor <= 0) continue;
        if (!damageLands(attacker.spawn.agent_id, attacker.spawn.team_id, target, friendly_fire)) {
            continue;
        }
        if (!speedLanceTouches(axis, target)) continue;
        if (!meleeLineClear(map, attacker, target)) continue;
        Length const along = dot(capsuleCentre(target) - axis.butt, axis.direction);
        if (!best || along < best_along) {
            best = t;
            best_along = along;
        }
    }
    if (!best) return std::nullopt;
    return LanceStrike{a, *best,
                       speedLanceClosingSpeed(attacker.live.body.velocity,
                                              agents[*best].live.body.velocity, axis.direction),
                       axis.direction};
}

}  // namespace

void resolveSpeedLanceHits(GameMap const& map, std::vector<PlayerState>* agents, TickPoint now,
                           std::vector<DamageEvent>* damage_out, bool friendly_fire) {
    std::vector<LanceStrike> strikes;
    for (std::size_t a = 0; a < agents->size(); ++a) {
        if (!speedLanceOut((*agents)[a])) continue;
        if (std::optional<LanceStrike> const strike = findStrike(map, *agents, a, friendly_fire)) {
            strikes.push_back(*strike);
        }
    }

    for (LanceStrike const& strike : strikes) {
        PlayerState& attacker = (*agents)[strike.attacker];
        PlayerState& target = (*agents)[strike.target];
        attacker.live.melee.deployed = false;
        if (target.live.vitals.armor <= 0) continue;
        suit::SuitDescription const& row = suit::describe(target.spawn.suit_type);
        std::int32_t const armor_demand =
            reducedArmorDamage(speedLanceHitpoints(strike.closing), row.armor_damage_reduction);
        std::int32_t const removed = applyArmorDamage(target, armor_demand, now);
        Speed const knockback{meleeOf(weapon::WeaponType::k_speed_lance).hit_impulse / row.mass};
        Vec3<ExactSpeed> const push = toExactSpeedVec(strike.direction * knockback);
        target.live.body.velocity = target.live.body.velocity + push;
        if (damage_out != nullptr && removed > 0) {
            Vec3<Length> const toward =
                toLengthVec(attacker.live.body.position) - toLengthVec(target.live.body.position);
            DamageEvent event{attacker.spawn.agent_id,
                              target.spawn.agent_id,
                              removed,
                              target.live.body.position,
                              push,
                              DamageSource::k_melee,
                              weapon::WeaponType::k_speed_lance};
            event.source_yaw = damageYawToward(Vec3<double>{toward.x.numerical_value_in(mm),
                                                            toward.y.numerical_value_in(mm), 0.0});
            damage_out->push_back(event);
        }
    }
}

}  // namespace unbound
