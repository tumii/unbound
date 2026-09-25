#pragma once

#include <array>  // for array, to_array

#include "unbound/common/extension.hpp"          // for ExtensionEntry, ExtensionTable, extension
#include "unbound/common/fundamental_types.hpp"  // for I32
#include "unbound/common/units.hpp"              // for units
#include "unbound/common/weapon/weapons.hpp"     // for WeaponType, k_weapons

namespace unbound {
inline namespace common {
namespace weapon {

/// @brief Splash of an exploding payload
struct Explosion {
    MilliMeterF64 radius = 0.0 * mm;
    MomentumF64 peak_impulse = 0.0 * kg * mm / s;
    double peak_damage = 0.0;         ///< hitpoints at the center
    PercentI32 push = 100 * percent;  ///< scales the impulse (impulse payload 200, shock 50)
};

/// @brief \ref Explosion of every weapon whose payload explodes
/// @details numbers mirrored from src/unbound/physics/projectile_properties.hpp; mines explode
///          like grenades
inline constexpr std::array k_explosion_extensions =
    std::to_array<ExtensionEntry<WeaponType, Explosion>>(  //
        {
            {//
             .key = WeaponType::k_thumper,
             .value = {.radius = 6'000.0 * mm,
                       .peak_impulse = 800'000.0 * kg * mm / s,
                       .peak_damage = 300.0,
                       .push = 200 * percent}},
            {//
             .key = WeaponType::k_disc_launcher_s,
             .value = {.radius = 4'500.0 * mm,
                       .peak_impulse = 4'000'000.0 * kg * mm / s,
                       .peak_damage = 500.0}},
            {//
             .key = WeaponType::k_disc_launcher_m,
             .value = {.radius = 4'500.0 * mm,
                       .peak_impulse = 4'000'000.0 * kg * mm / s,
                       .peak_damage = 500.0}},
            {//
             .key = WeaponType::k_disc_launcher_l,
             .value = {.radius = 4'500.0 * mm,
                       .peak_impulse = 4'000'000.0 * kg * mm / s,
                       .peak_damage = 500.0}},
            {//
             .key = WeaponType::k_impaler_ex_s,
             .value = {.radius = 3'000.0 * mm,
                       .peak_impulse = 500'000.0 * kg * mm / s,
                       .peak_damage = 400.0}},
            {//
             .key = WeaponType::k_impaler_ex_m,
             .value = {.radius = 3'000.0 * mm,
                       .peak_impulse = 500'000.0 * kg * mm / s,
                       .peak_damage = 400.0}},
            {//
             .key = WeaponType::k_impaler_ex_l,
             .value = {.radius = 3'000.0 * mm,
                       .peak_impulse = 500'000.0 * kg * mm / s,
                       .peak_damage = 400.0}},
            {//
             .key = WeaponType::k_grenade_launcher_s,
             .value = {.radius = 6'000.0 * mm,
                       .peak_impulse = 800'000.0 * kg * mm / s,
                       .peak_damage = 300.0,
                       .push = 200 * percent}},
            {//
             .key = WeaponType::k_grenade_launcher_m,
             .value = {.radius = 6'000.0 * mm,
                       .peak_impulse = 800'000.0 * kg * mm / s,
                       .peak_damage = 300.0,
                       .push = 200 * percent}},
            {//
             .key = WeaponType::k_grenade_launcher_l,
             .value = {.radius = 6'000.0 * mm,
                       .peak_impulse = 800'000.0 * kg * mm / s,
                       .peak_damage = 300.0,
                       .push = 200 * percent}},
            {//
             .key = WeaponType::k_mortar,
             .value = {.radius = 12'000.0 * mm,
                       .peak_impulse = 12'000'000.0 * kg * mm / s,
                       .peak_damage = 1200.0}},
            {//
             .key = WeaponType::k_grenade_impact_explosive,
             .value = {.radius = 6'000.0 * mm,
                       .peak_impulse = 800'000.0 * kg * mm / s,
                       .peak_damage = 300.0,
                       .push = 100 * percent}},
            {//
             .key = WeaponType::k_grenade_impact_impulse,
             .value = {.radius = 6'000.0 * mm,
                       .peak_impulse = 800'000.0 * kg * mm / s,
                       .peak_damage = 300.0,
                       .push = 200 * percent}},
            {//
             .key = WeaponType::k_grenade_impact_shock,
             .value = {.radius = 6'000.0 * mm,
                       .peak_impulse = 800'000.0 * kg * mm / s,
                       .peak_damage = 300.0,
                       .push = 50 * percent}},
            {//
             .key = WeaponType::k_grenade_bouncy_explosive,
             .value = {.radius = 6'000.0 * mm,
                       .peak_impulse = 800'000.0 * kg * mm / s,
                       .peak_damage = 300.0,
                       .push = 100 * percent}},
            {//
             .key = WeaponType::k_grenade_bouncy_impulse,
             .value = {.radius = 6'000.0 * mm,
                       .peak_impulse = 800'000.0 * kg * mm / s,
                       .peak_damage = 300.0,
                       .push = 200 * percent}},
            {//
             .key = WeaponType::k_grenade_bouncy_shock,
             .value = {.radius = 6'000.0 * mm,
                       .peak_impulse = 800'000.0 * kg * mm / s,
                       .peak_damage = 300.0,
                       .push = 50 * percent}},
            {//
             .key = WeaponType::k_grenade_sticky_explosive,
             .value = {.radius = 6'000.0 * mm,
                       .peak_impulse = 800'000.0 * kg * mm / s,
                       .peak_damage = 300.0,
                       .push = 100 * percent}},
            {//
             .key = WeaponType::k_grenade_sticky_impulse,
             .value = {.radius = 6'000.0 * mm,
                       .peak_impulse = 800'000.0 * kg * mm / s,
                       .peak_damage = 300.0,
                       .push = 200 * percent}},
            {//
             .key = WeaponType::k_grenade_sticky_shock,
             .value = {.radius = 6'000.0 * mm,
                       .peak_impulse = 800'000.0 * kg * mm / s,
                       .peak_damage = 300.0,
                       .push = 50 * percent}},
            {//
             .key = WeaponType::k_mine_explosive,
             .value = {.radius = 6'000.0 * mm,
                       .peak_impulse = 800'000.0 * kg * mm / s,
                       .peak_damage = 300.0,
                       .push = 100 * percent}},
            {//
             .key = WeaponType::k_mine_impulse,
             .value = {.radius = 6'000.0 * mm,
                       .peak_impulse = 800'000.0 * kg * mm / s,
                       .peak_damage = 300.0,
                       .push = 200 * percent}},
            {//
             .key = WeaponType::k_mine_shock,
             .value = {.radius = 6'000.0 * mm,
                       .peak_impulse = 800'000.0 * kg * mm / s,
                       .peak_damage = 300.0,
                       .push = 50 * percent}},
            {//
             .key = WeaponType::k_ground_mine_explosive,
             .value = {.radius = 6'000.0 * mm,
                       .peak_impulse = 800'000.0 * kg * mm / s,
                       .peak_damage = 300.0,
                       .push = 100 * percent}},
            {//
             .key = WeaponType::k_ground_mine_impulse,
             .value = {.radius = 6'000.0 * mm,
                       .peak_impulse = 800'000.0 * kg * mm / s,
                       .peak_damage = 300.0,
                       .push = 200 * percent}},
            {//
             .key = WeaponType::k_ground_mine_shock,
             .value = {.radius = 6'000.0 * mm,
                       .peak_impulse = 800'000.0 * kg * mm / s,
                       .peak_damage = 300.0,
                       .push = 50 * percent}},
        });

}  // namespace weapon

/// @brief registers \ref weapon::k_explosion_extensions
template <>
struct ExtensionTable<weapon::Explosion> {
    static constexpr auto const& k_entries = weapon::k_explosion_extensions;
};

namespace weapon {

namespace detail {
/// @brief explosive and impulse payloads always explode, shock only when something flies or is
///        placed (not the shock lance)
consteval bool payloadExplodes(WeaponDescription const& w) {
    switch (w.payload) {
        case PayloadType::k_explosive:
        case PayloadType::k_impulse:
            return true;
        case PayloadType::k_shock:
            return w.category != WeaponCategoryType::k_melee;
        default:
            return false;
    }
}

consteval bool exactlyExplodingWeaponsHaveExplosion() {
    for (auto const& w : k_weapons) {
        if (hasExtension<Explosion>(w.type) != payloadExplodes(w)) {
            return false;
        }
    }
    return true;
}
}  // namespace detail
static_assert(detail::exactlyExplodingWeaponsHaveExplosion(),
              "exactly the weapons with an exploding payload have an Explosion");

namespace detail {
consteval bool everyPushFitsAByte() {
    for (auto const& e : k_explosion_extensions) {
        auto const p = e.value.push.numerical_value_in(percent);
        if (p < 0 || p > 255) {
            return false;
        }
    }
    return true;
}
}  // namespace detail
static_assert(detail::everyPushFitsAByte(), "every Explosion::push fits the wire's uint8 percent");

}  // namespace weapon
}  // namespace common
}  // namespace unbound
