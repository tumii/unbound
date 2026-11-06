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

/// \brief Hitpoints a non-bouncing direct hit by a round of `w` demands at `relative_speed`, before
///   any suit reduction.
/// \pre `w` is a valid `weapon::WeaponType`; `relative_speed >= 0`.
/// \detail A row with `firing.hit_impulse > 0` and `launch_speed > 0` is penetrating:
///   `llround(penetratingHitpoints(hit_impulse * relative_speed / launch_speed))`. Every other row
///   is blunt: `llround(bluntHitpoints(weapon::roundMass(w) * relative_speed))`. 0 at
///   `relative_speed == 0`, and 0 for a row whose round has no mass. There is no minimum.
///   Non-decreasing in `relative_speed`. Pure.
/// \todo ISSUE 26-11-03-02 Decide: shuriken L one-shots a fresh light at almost any closing speed
[[nodiscard]] inline std::int32_t directImpactHitpoints(weapon::WeaponType w,
                                                        Speed relative_speed) {
    weapon::WeaponDescription const& description = weapon::describe(w);
    double const launch_mm_s =
        static_cast<double>(description.launch_speed.numerical_value_in(mm / s));
    bool const penetrating = description.firing.hit_impulse > MomentumF64{} && launch_mm_s > 0.0;
    double const hitpoints =
        penetrating
            ? penetratingHitpoints(description.firing.hit_impulse *
                                   (relative_speed.numerical_value_in(mm / s) / launch_mm_s))
            : bluntHitpoints(MomentumF64{weapon::roundMass(w) * relative_speed});
    return static_cast<std::int32_t>(std::llround(hitpoints));
}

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

/// \brief Hitpoints a round of `w` that bounces off a target of `target_mass` (a `k_ball` body, an
///   unarmed round) demands: `llround(contactHitpoints(reducedMass(weapon::roundMass(w),
///   target_mass), e, closing_speed))`, e = `weapon::describe(weapon::projectile(w)).restitution`.
///   No yield.
/// \pre `w` valid; `target_mass > 0`. Violated: undefined.
/// \detail 0 up to `k_contact_safe_speed`. The push is `resolveBodyCollision`'s, which equals
///   `contactImpulse` with the same μ, e and closing speed. Pure.
[[nodiscard]] inline std::int32_t bounceContactHitpoints(weapon::WeaponType w,
                                                         KilogramF64 target_mass,
                                                         Speed closing_speed) {
    double const restitution = weapon::describe(weapon::projectile(w)).restitution;
    return static_cast<std::int32_t>(std::llround(contactHitpoints(
        reducedMass(weapon::roundMass(w), target_mass), restitution, closing_speed)));
}

/// \brief The nominal direct hit of one round of `w`: `directHitDemand(w,
///   suit::describe(k_nominal_target_suit).mass, launch speed of w)`. 0 for a row that launches
///   nothing and has no yield.
/// \pre `w` valid. Pure, constexpr.
[[nodiscard]] constexpr double nominalDirectHitDemand(weapon::WeaponType w) {
    return directHitDemand(w, suit::describe(k_nominal_target_suit).mass,
                           Speed{weapon::describe(w).launch_speed});
}

/// \brief The nominal push of one round of `w`: `directImpactImpulse(w,
///   suit::describe(k_nominal_target_suit).mass, launch speed of w)`; 0 for a row that launches
///   nothing.
/// \pre `w` valid. Pure, constexpr.
[[nodiscard]] constexpr MomentumF64 nominalDirectHitImpulse(weapon::WeaponType w) {
    return directImpactImpulse(w, suit::describe(k_nominal_target_suit).mass,
                               Speed{weapon::describe(w).launch_speed});
}

/// \brief Normal closing speed up to which no single round of any row kills a fresh light suit
///   with its direct hit: 150 m/s.
/// \detail Balance contract (developer decision): for every `weapon::WeaponType` `w`,
///   `directHitDemand(w, light mass, k_no_one_shot_closing_speed) < k_shield_max_hitpoints +
///   light armor` (`suit::describe(suit::SuitType::k_light)`). The `static_assert` below checks
///   it. A faster closing speed may one-shot (rounds inherit the shooter's velocity). A blast is
///   not a direct hit; its own one-shot rules are the TTK model's.
inline constexpr Speed k_no_one_shot_closing_speed = 150.0 * m / s;

}  // namespace game

namespace detail {
/// \brief Whether every row's direct hit at `k_no_one_shot_closing_speed` on a fresh light stays
///   below its shield plus armor.
consteval bool noDirectHitOneShotsAFreshLightUpToTheContractSpeed() {
    suit::SuitDescription const& light = suit::describe(suit::SuitType::k_light);
    double const pool =
        static_cast<double>(k_shield_max_hitpoints) + static_cast<double>(light.armor);
    for (std::size_t i = 0; i < weapon::k_weapons.size(); ++i) {
        weapon::WeaponType const w = weapon::k_weapons[i].type;
        if (directHitDemand(w, light.mass, k_no_one_shot_closing_speed) >= pool) {
            return false;
        }
    }
    return true;
}
}  // namespace detail
static_assert(detail::noDirectHitOneShotsAFreshLightUpToTheContractSpeed(),
              "a direct hit at k_no_one_shot_closing_speed never one-shots a fresh light");

}  // namespace unbound
