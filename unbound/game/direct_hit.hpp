/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/round_mass.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/contact.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/shield.hpp"

// What a round demands of and does to what it hits directly: the contact rule (contact.hpp) plus
// the row's yield. Shared by the simulation kernel (projectile.cpp, world_step.cpp), the weapon
// rating and the time-to-kill model.
namespace unbound {
inline namespace game {

/// \brief The suit the nominal direct-hit figures assume as target: the light suit, at rest, struck
///   head on at the row's launch speed.
inline constexpr suit::SuitType k_nominal_target_suit = suit::SuitType::k_light;

/// \brief Unrounded hitpoints a round of `w` demands, before any suit reduction, when it ends its
///   flight on a target (it despawns, sticks or explodes there):
///   `contactHitpoints(μ, 0, closing_speed) + weapon::describe(w).firing.hit_yield`, with
///   μ = `reducedMass(weapon::roundMass(w), *target_mass)`, or `weapon::roundMass(w)` for an
///   immovable target (`target_mass` empty: a deployable).
/// \pre `w` is a valid `weapon::WeaponType`; `*target_mass > 0` when present. Violated: undefined.
/// \detail `closing_speed` is the normal closing speed for an agent, the round's speed for a
///   deployable. The push part is 0 up to `k_contact_safe_speed` and for `closing_speed <= 0`; the
///   yield always applies, so a direct hit that does not approach still deals it. 0 for a row
///   without round mass and yield. Non-decreasing in `closing_speed`; for a movable target,
///   non-decreasing in `*target_mass`. Pure, constexpr.
[[nodiscard]] constexpr double directHitDemand(weapon::WeaponType w,
                                               std::optional<KilogramF64> target_mass,
                                               Speed closing_speed) {
    KilogramF64 const round = weapon::roundMass(w);
    KilogramF64 const mu = target_mass ? reducedMass(round, *target_mass) : round;
    return contactHitpoints(mu, 0.0, closing_speed) + weapon::describe(w).firing.hit_yield;
}

/// \brief `llround(directHitDemand(w, target_mass, closing_speed))`.
/// \pre as `directHitDemand`.
[[nodiscard]] inline std::int32_t directImpactHitpoints(weapon::WeaponType w,
                                                        std::optional<KilogramF64> target_mass,
                                                        Speed closing_speed) {
    return static_cast<std::int32_t>(std::llround(directHitDemand(w, target_mass, closing_speed)));
}

/// \brief Momentum a round of `w` that ends its flight on a target of `target_mass` gives it, along
///   the contact normal away from the round: `contactImpulse(reducedMass(weapon::roundMass(w),
///   target_mass), 0, closing_speed)`; 0 for `closing_speed <= 0`. No dead zone, no yield.
/// \pre `w` valid; `target_mass > 0`. Violated: undefined.
/// \detail The round's own momentum change is the opposite; it despawns, sticks or explodes, so the
///   simulation does not apply it. 0 for a row whose round has no mass. Pure, constexpr.
[[nodiscard]] constexpr MomentumF64 directImpactImpulse(weapon::WeaponType w,
                                                        KilogramF64 target_mass,
                                                        Speed closing_speed) {
    return contactImpulse(reducedMass(weapon::roundMass(w), target_mass), 0.0, closing_speed);
}

/// \brief Whether every contact of a round of `w` with an agent is a bounce, armed or not: true
///   exactly for rows whose body is `weapon::ProjectileType::k_ball`. Any other round bounces
///   only while unarmed (`contactRule(p, now).armed` false, physics/projectile.hpp).
/// \pre `w` valid. Pure, constexpr.
/// \detail The one place this rule lives: `resolveProjectileCollisions` and the nominal figures
///   below both read it.
[[nodiscard]] constexpr bool alwaysBouncesOffAgents(weapon::WeaponType w) {
    return weapon::projectile(w) == weapon::ProjectileType::k_ball;
}

/// \brief Unrounded hitpoints a round of `w` that bounces off a target of `target_mass` demands:
///   `contactHitpoints(reducedMass(weapon::roundMass(w), target_mass), e, closing_speed)`,
///   e = `weapon::describe(weapon::projectile(w)).restitution`. No yield.
/// \pre `w` valid; `target_mass > 0`. Violated: undefined.
/// \detail 0 up to `k_contact_safe_speed`. The push is `resolveBodyCollision`'s, which equals
///   `contactImpulse` with the same μ, e and closing speed. Pure, constexpr.
[[nodiscard]] constexpr double bounceContactDemand(weapon::WeaponType w, KilogramF64 target_mass,
                                                   Speed closing_speed) {
    double const restitution = weapon::describe(weapon::projectile(w)).restitution;
    return contactHitpoints(reducedMass(weapon::roundMass(w), target_mass), restitution,
                            closing_speed);
}

/// \brief `llround(bounceContactDemand(w, target_mass, closing_speed))`.
/// \pre as `bounceContactDemand`.
[[nodiscard]] inline std::int32_t bounceContactHitpoints(weapon::WeaponType w,
                                                         KilogramF64 target_mass,
                                                         Speed closing_speed) {
    return static_cast<std::int32_t>(
        std::llround(bounceContactDemand(w, target_mass, closing_speed)));
}

/// \brief The nominal contact of one round of `w` with the nominal target (the suit
///   `k_nominal_target_suit`) at rest, head on, at the row's launch speed:
///   `bounceContactDemand(w, light mass, launch speed)` when `alwaysBouncesOffAgents(w)`, else
///   `directHitDemand(w, light mass, launch speed)`. 0 for a row that launches nothing and has no
///   yield.
/// \pre `w` valid. Pure, constexpr.
[[nodiscard]] constexpr double nominalDirectHitDemand(weapon::WeaponType w) {
    KilogramF64 const mass = suit::describe(k_nominal_target_suit).mass;
    Speed const launch{weapon::describe(w).launch_speed};
    return alwaysBouncesOffAgents(w) ? bounceContactDemand(w, mass, launch)
                                     : directHitDemand(w, mass, launch);
}

/// \brief The nominal push of one round of `w` on the same contact: `contactImpulse(μ, e, launch
///   speed)` with the body's restitution e when `alwaysBouncesOffAgents(w)`, else
///   `directImpactImpulse(w, light mass, launch speed)`; μ = `reducedMass(roundMass(w), light
///   mass)`. 0 for a row that launches nothing.
/// \pre `w` valid. Pure, constexpr.
[[nodiscard]] constexpr MomentumF64 nominalDirectHitImpulse(weapon::WeaponType w) {
    KilogramF64 const mass = suit::describe(k_nominal_target_suit).mass;
    Speed const launch{weapon::describe(w).launch_speed};
    if (alwaysBouncesOffAgents(w)) {
        double const restitution = weapon::describe(weapon::projectile(w)).restitution;
        return contactImpulse(reducedMass(weapon::roundMass(w), mass), restitution, launch);
    }
    return directImpactImpulse(w, mass, launch);
}

/// \brief Normal closing speed up to which no single round of any row kills a fresh light suit
///   with its contact: 150 m/s.
/// \detail Balance contract (developer decision): for every `weapon::WeaponType` `w`, the demand
///   of the contact its round makes (`bounceContactDemand` for a row that
///   `alwaysBouncesOffAgents`, `directHitDemand` for every other row) at
///   `k_no_one_shot_closing_speed` on a light is `< k_shield_max_hitpoints + light armor`
///   (`suit::describe(suit::SuitType::k_light)`). The `static_assert` below checks it. A faster
///   closing speed may one-shot (rounds inherit the shooter's velocity). A blast is not a direct
///   hit; its own one-shot rules are the TTK model's.
inline constexpr Speed k_no_one_shot_closing_speed = 150.0 * m / s;

}  // namespace game

namespace detail {
/// \brief Whether every row's contact at `k_no_one_shot_closing_speed` on a fresh light stays
///   below its shield plus armor.
consteval bool noDirectHitOneShotsAFreshLightUpToTheContractSpeed() {
    suit::SuitDescription const& light = suit::describe(suit::SuitType::k_light);
    double const pool =
        static_cast<double>(k_shield_max_hitpoints) + static_cast<double>(light.armor);
    for (std::size_t i = 0; i < weapon::k_weapons.size(); ++i) {
        weapon::WeaponType const w = weapon::k_weapons[i].type;
        double const demand = alwaysBouncesOffAgents(w)
                                  ? bounceContactDemand(w, light.mass, k_no_one_shot_closing_speed)
                                  : directHitDemand(w, light.mass, k_no_one_shot_closing_speed);
        if (demand >= pool) {
            return false;
        }
    }
    return true;
}
}  // namespace detail
static_assert(detail::noDirectHitOneShotsAFreshLightUpToTheContractSpeed(),
              "a contact at k_no_one_shot_closing_speed never one-shots a fresh light");

}  // namespace unbound
