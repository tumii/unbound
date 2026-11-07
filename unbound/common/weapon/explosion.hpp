#pragma once

#include <array>  // for array, to_array

#include "unbound/common/extension.hpp"          // for ExtensionEntry, ExtensionTable, extension
#include "unbound/common/fundamental_types.hpp"  // for I32
#include "unbound/common/units.hpp"              // for units
#include "unbound/common/weapon/weapons.hpp"     // for WeaponType, k_weapons

namespace unbound {
inline namespace common {
namespace weapon {

/// @brief Splash of an exploding payload: a push part and a yield
struct Explosion {
    MilliMeterF64 radius = 0.0 * mm;
    /// @brief Push at the centre; full out to half the radius, then linear to 0 at the radius. Its
    ///        damage (the push part) is `bluntHitpoints(peak_impulse)` (unbound/game/damage.hpp)
    MomentumF64 peak_impulse = 0.0 * kg * mm / s;
    /// @brief The yield: hitpoints at the centre on top of the push part (same falloff); > 0 only
    ///        for the explosive payload
    double explosive_damage = 0.0;
};

/// @brief \ref Explosion of every weapon whose payload explodes
/// @details A row's centre damage is its push part plus its yield. The impulse payload (arm
///          impulse rows, grenade launchers, thumper) is pure push (yield 0); the arm impulse
///          rows and the grenade launcher S push alike, the launcher M and L push 1.24 and 1.5
///          times the S, the thumper as the L. The disc rows push in proportion to their centre
///          damage and split it half push, half yield. The arm shock rows push half the arm
///          explosive rows of the same chassis, and the arm explosive rows keep the ex-tip
///          rows' centre damage. Mines explode like grenades. The rubber rows neither push nor
///          damage; their radius is the rubber patch's.
inline constexpr std::array k_explosion_extensions =
    std::to_array<ExtensionEntry<WeaponType, Explosion>>(  //
        {
            {//
             .key = WeaponType::k_thumper,
             .value = {.radius = 6'000.0 * mm, .peak_impulse = 3'000'000.0 * kg * mm / s}},
            {//
             .key = WeaponType::k_disc_launcher_s,
             .value = {.radius = 4'500.0 * mm,
                       .peak_impulse = 4'000'000.0 * kg * mm / s,
                       .explosive_damage = 250.0}},
            {//
             .key = WeaponType::k_disc_launcher_m,
             .value = {.radius = 4'500.0 * mm,
                       .peak_impulse = 5'000'000.0 * kg * mm / s,
                       .explosive_damage = 312.5}},
            {//
             .key = WeaponType::k_disc_launcher_l,
             .value = {.radius = 4'500.0 * mm,
                       .peak_impulse = 6'000'000.0 * kg * mm / s,
                       .explosive_damage = 375.0}},
            {//
             .key = WeaponType::k_wrist_crossbow_ex,
             .value = {.radius = 3'000.0 * mm,
                       .peak_impulse = 500'000.0 * kg * mm / s,
                       .explosive_damage = 268.75}},
            {//
             .key = WeaponType::k_impaler_ex_s,
             .value = {.radius = 3'000.0 * mm,
                       .peak_impulse = 500'000.0 * kg * mm / s,
                       .explosive_damage = 268.75}},
            {//
             .key = WeaponType::k_impaler_ex_m,
             .value = {.radius = 3'000.0 * mm,
                       .peak_impulse = 500'000.0 * kg * mm / s,
                       .explosive_damage = 268.75}},
            {//
             .key = WeaponType::k_impaler_ex_l,
             .value = {.radius = 3'000.0 * mm,
                       .peak_impulse = 500'000.0 * kg * mm / s,
                       .explosive_damage = 268.75}},
            {//
             .key = WeaponType::k_grenade_launcher_s,
             .value = {.radius = 6'000.0 * mm, .peak_impulse = 2'000'000.0 * kg * mm / s}},
            {//
             .key = WeaponType::k_grenade_launcher_m,
             .value = {.radius = 6'000.0 * mm, .peak_impulse = 2'480'000.0 * kg * mm / s}},
            {//
             .key = WeaponType::k_grenade_launcher_l,
             .value = {.radius = 6'000.0 * mm, .peak_impulse = 3'000'000.0 * kg * mm / s}},
            {//
             .key = WeaponType::k_mortar,
             .value = {.radius = 12'000.0 * mm,
                       .peak_impulse = 9'600'000.0 * kg * mm / s,
                       .explosive_damage = 600.0}},
            {//
             .key = WeaponType::k_grenade_impact_explosive,
             .value = {.radius = 6'000.0 * mm,
                       .peak_impulse = 1'000'000.0 * kg * mm / s,
                       .explosive_damage = 237.5}},
            {//
             .key = WeaponType::k_grenade_impact_impulse,
             .value = {.radius = 6'000.0 * mm, .peak_impulse = 2'000'000.0 * kg * mm / s}},
            {//
             .key = WeaponType::k_grenade_impact_shock,
             .value = {.radius = 6'000.0 * mm, .peak_impulse = 500'000.0 * kg * mm / s}},
            {//
             .key = WeaponType::k_grenade_impact_rubber,
             .value = {.radius = 2'000.0 * mm}},
            {//
             .key = WeaponType::k_grenade_bouncy_explosive,
             .value = {.radius = 6'000.0 * mm,
                       .peak_impulse = 1'000'000.0 * kg * mm / s,
                       .explosive_damage = 237.5}},
            {//
             .key = WeaponType::k_grenade_bouncy_impulse,
             .value = {.radius = 6'000.0 * mm, .peak_impulse = 2'000'000.0 * kg * mm / s}},
            {//
             .key = WeaponType::k_grenade_bouncy_shock,
             .value = {.radius = 6'000.0 * mm, .peak_impulse = 500'000.0 * kg * mm / s}},
            {//
             .key = WeaponType::k_grenade_bouncy_rubber,
             .value = {.radius = 2'000.0 * mm}},
            {//
             .key = WeaponType::k_grenade_sticky_explosive,
             .value = {.radius = 6'000.0 * mm,
                       .peak_impulse = 1'000'000.0 * kg * mm / s,
                       .explosive_damage = 237.5}},
            {//
             .key = WeaponType::k_grenade_sticky_impulse,
             .value = {.radius = 6'000.0 * mm, .peak_impulse = 2'000'000.0 * kg * mm / s}},
            {//
             .key = WeaponType::k_grenade_sticky_shock,
             .value = {.radius = 6'000.0 * mm, .peak_impulse = 500'000.0 * kg * mm / s}},
            {//
             .key = WeaponType::k_grenade_sticky_rubber,
             .value = {.radius = 2'000.0 * mm}},
            {//
             .key = WeaponType::k_mine_explosive,
             .value = {.radius = 6'000.0 * mm,
                       .peak_impulse = 1'000'000.0 * kg * mm / s,
                       .explosive_damage = 237.5}},
            {//
             .key = WeaponType::k_mine_impulse,
             .value = {.radius = 6'000.0 * mm, .peak_impulse = 2'000'000.0 * kg * mm / s}},
            {//
             .key = WeaponType::k_mine_shock,
             .value = {.radius = 6'000.0 * mm, .peak_impulse = 500'000.0 * kg * mm / s}},
            {//
             .key = WeaponType::k_mine_rubber,
             .value = {.radius = 2'000.0 * mm}},
            {//
             .key = WeaponType::k_ground_mine_explosive,
             .value = {.radius = 6'000.0 * mm,
                       .peak_impulse = 1'000'000.0 * kg * mm / s,
                       .explosive_damage = 237.5}},
            {//
             .key = WeaponType::k_ground_mine_impulse,
             .value = {.radius = 6'000.0 * mm, .peak_impulse = 2'000'000.0 * kg * mm / s}},
            {//
             .key = WeaponType::k_ground_mine_shock,
             .value = {.radius = 6'000.0 * mm, .peak_impulse = 500'000.0 * kg * mm / s}},
            {//
             .key = WeaponType::k_ground_mine_rubber,
             .value = {.radius = 2'000.0 * mm}},
        });

}  // namespace weapon

/// @brief registers \ref weapon::k_explosion_extensions
template <>
struct ExtensionTable<weapon::Explosion> {
    static constexpr auto const& k_entries = weapon::k_explosion_extensions;
};

namespace weapon {

namespace detail {
/// @brief explosive, impulse and rubber payloads always explode, shock only when something flies
///        or is placed (not the shock baton)
consteval bool payloadExplodes(WeaponDescription const& w) {
    switch (w.payload) {
        case PayloadType::k_explosive:
        case PayloadType::k_impulse:
        case PayloadType::k_rubber:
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
consteval bool everyExplosionPushesAndDamagesNonNegatively() {
    for (auto const& e : k_explosion_extensions) {
        bool const rubber = payload(e.key) == PayloadType::k_rubber;
        if (rubber &&
            (e.value.peak_impulse != 0.0 * kg * mm / s || e.value.explosive_damage != 0.0)) {
            return false;
        }
        if (!rubber && e.value.peak_impulse <= 0.0 * kg * mm / s) return false;
        if (e.value.explosive_damage < 0.0) return false;
    }
    return true;
}

consteval bool onlyExplosivePayloadsCarryExplosiveDamage() {
    for (auto const& e : k_explosion_extensions) {
        if (e.value.explosive_damage > 0.0 && payload(e.key) != PayloadType::k_explosive) {
            return false;
        }
    }
    return true;
}
}  // namespace detail
static_assert(detail::everyExplosionPushesAndDamagesNonNegatively(),
              "every non-rubber Explosion has peak_impulse > 0 and explosive_damage >= 0; "
              "every rubber Explosion pushes and damages 0");
static_assert(detail::onlyExplosivePayloadsCarryExplosiveDamage(),
              "explosive_damage > 0 only on rows whose payload is k_explosive");

namespace detail {
/// \brief True when, among the rows that have an Explosion, `firing.hit_yield > 0` exactly on the
///   ex-tip crossbows (`k_wrist_crossbow_ex`, `k_impaler_ex_s/m/l`) and `hit_yield == 0` on every
///   other exploding row.
consteval bool onlyTheExTipCrossbowsExplodeAndHitDirectly() {
    for (auto const& e : k_explosion_extensions) {
        bool const ex_tip =
            e.key == WeaponType::k_wrist_crossbow_ex || e.key == WeaponType::k_impaler_ex_s ||
            e.key == WeaponType::k_impaler_ex_m || e.key == WeaponType::k_impaler_ex_l;
        if (ex_tip != (describe(e.key).firing.hit_yield > 0.0)) return false;
    }
    return true;
}
}  // namespace detail
static_assert(
    detail::onlyTheExTipCrossbowsExplodeAndHitDirectly(),
    "among exploding rows, hit_yield > 0 exactly on the ex-tip crossbows and hit_yield == 0 on "
    "every other exploding row");

}  // namespace weapon
}  // namespace common
}  // namespace unbound
