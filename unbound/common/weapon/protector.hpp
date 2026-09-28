#pragma once

#include <array>    // for array, to_array
#include <numbers>  // for pi

#include "unbound/common/extension.hpp"          // for ExtensionEntry, ExtensionTable, extension
#include "unbound/common/fundamental_types.hpp"  // for U8, I32
#include "unbound/common/units.hpp"              // for units
#include "unbound/common/weapon/weapons.hpp"     // for WeaponType, k_weapons

namespace unbound {
inline namespace common {
namespace weapon {

/// @brief The protector turret (see src physics/deployable_step.hpp stepProtector)
struct Protector {
    /// refill of the pouch: 5 x the 10 s grenade reload (50 s), one refill per grenade slot it
    /// occupies (CSV "alternative to grenades ... takes up all grenade slots")
    NanosecondI64 pouch_reload = 0 * ns;
    /// grenade slots one protector takes; each unit costs this many, so a suit carries grenades /
    /// this protectors, rounded down (CSV "needs at least 5 gren slots"; developer 2026-09-28
    /// "apply logic to protector"), so only the heavy suit may
    U8 grenade_slots_per_unit = 0;
    /// tower and hemisphere radius (CSV "50cm radius ... tower")
    MilliMeterF64 radius = 0.0 * mm;
    /// tower height; the hemisphere on top adds another \ref radius, so the solid is a 1 m cube
    /// (CSV "50cm height tower")
    MilliMeterF64 tower_height = 0.0 * mm;
    /// tracks hostile large projectiles this close (draft "within 10m radius")
    MilliMeterF64 track_radius = 0.0 * mm;
    /// muzzle distance from the turret centre: outside the 1 m cube's 866 mm half-diagonal plus
    /// the chaingun round's 60 mm radius, so a round never spawns inside its own turret
    /// (engineering choice)
    MilliMeterF64 muzzle = 0.0 * mm;
    /// maximum yaw turn rate, 4 pi rad/s = 720 deg/s; educated choice from the 2026-09-07
    /// developer playtest ("still hits all projectiles fired from the same side by one player but
    /// starts to struggle when besieged from multiple directions"), worked out against the disc
    /// launcher's ~0.667 s cooldown and a 10 m/s strafe at 8 m (~40 deg per shot window)
    double turn_rate_max_rad_per_s = 0.0;
    /// maximum yaw turn acceleration, 8 pi rad/s^2 = 1440 deg/s^2; reaches the full turn rate in
    /// 0.5 s (same reasoning as \ref turn_rate_max_rad_per_s)
    double turn_accel_max_rad_per_s2 = 0.0;
    /// fires as soon as the lead solution is within this half angle of the current aim yaw
    /// (2026-09-07 developer playtest: "fire as soon as a projectile is within a pi/4 cone")
    double fire_cone_rad = 0.0;
    /// extra rounds fired at the last hittable point once the target is lost (2026-09-07
    /// developer playtest: "keep it firing even once the projectile is destroyed for like 3 shots")
    U8 burst_shots_after_target_lost = 0;
    /// the medium suit's armor number (engineering choice, armors CSV "armor [hitpoints]
    /// 500/1500/3500")
    I32 hitpoints = 0;
    /// the medium suit's shield number (engineering choice, armors CSV "shield [hitpoints]
    /// 500/500/500")
    I32 shield = 0;
    /// the weapon row its rounds are fired as (chaingun S)
    WeaponType gun = WeaponType::k_none;
};

/// @brief \ref Protector of the protector (one row, \ref WeaponType::k_protector)
inline constexpr std::array k_protector_extensions =
    std::to_array<ExtensionEntry<WeaponType, Protector>>(  //
        {
            {//
             .key = WeaponType::k_protector,
             .value = {.pouch_reload = 50'000'000'000 * ns,
                       .grenade_slots_per_unit = 5,
                       .radius = 500.0 * mm,
                       .tower_height = 500.0 * mm,
                       .track_radius = 10'000.0 * mm,
                       .muzzle = 1100.0 * mm,
                       .turn_rate_max_rad_per_s = 4.0 * std::numbers::pi,
                       .turn_accel_max_rad_per_s2 = 8.0 * std::numbers::pi,
                       .fire_cone_rad = std::numbers::pi / 4.0,
                       .burst_shots_after_target_lost = 3,
                       .hitpoints = 1500,
                       .shield = 500,
                       .gun = WeaponType::k_chaingun_s}},
        });

}  // namespace weapon

/// @brief registers \ref weapon::k_protector_extensions
template <>
struct ExtensionTable<weapon::Protector> {
    static constexpr auto const& k_entries = weapon::k_protector_extensions;
};

namespace weapon {

namespace detail {
consteval bool exactlyTheProtectorHasProtector() {
    for (auto const& w : k_weapons) {
        if (hasExtension<Protector>(w.type) != (w.type == WeaponType::k_protector)) {
            return false;
        }
    }
    return true;
}
}  // namespace detail
static_assert(detail::exactlyTheProtectorHasProtector(), "exactly k_protector has Protector");

}  // namespace weapon
}  // namespace common
}  // namespace unbound
