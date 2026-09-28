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

/// @brief The marker turret (see src physics/deployable_step.hpp stepMarker)
struct Marker {
    /// grenade slots one marker takes; each unit costs this many, so a suit carries grenades / this
    /// markers, rounded down (developer 2026-09-28: "needs equivalent of 2 grenades, round down")
    U8 grenade_slots_per_unit = 0;
    /// refill of one marker: 2 x the 10 s grenade reload (20 s), one refill per grenade slot it
    /// occupies (the protector's rule)
    NanosecondI64 pouch_reload = 0 * ns;
    /// marks hostile agents this close to its emitter (draft "range 100m")
    MilliMeterF64 range = 0.0 * mm;
    /// maximum yaw turn rate, 4 pi rad/s; the protector's tower (draft "physical tower limits
    /// apply for turning")
    double turn_rate_max_rad_per_s = 0.0;
    /// maximum yaw turn acceleration, 8 pi rad/s^2; the protector's tower (same source as
    /// \ref turn_rate_max_rad_per_s)
    double turn_accel_max_rad_per_s2 = 0.0;
    /// developer 2026-09-28 ("fragile")
    I32 hitpoints = 0;
    /// developer 2026-09-28 ("fragile")
    I32 shield = 0;
};

/// @brief \ref Marker of the marker (one row, \ref WeaponType::k_marker)
inline constexpr std::array k_marker_extensions =
    std::to_array<ExtensionEntry<WeaponType, Marker>>(  //
        {
            {//
             .key = WeaponType::k_marker,
             .value = {.grenade_slots_per_unit = 2,
                       .pouch_reload = 20'000'000'000 * ns,
                       .range = 100'000.0 * mm,
                       .turn_rate_max_rad_per_s = 4.0 * std::numbers::pi,
                       .turn_accel_max_rad_per_s2 = 8.0 * std::numbers::pi,
                       .hitpoints = 100,
                       .shield = 500}},
        });

}  // namespace weapon

/// @brief registers \ref weapon::k_marker_extensions
template <>
struct ExtensionTable<weapon::Marker> {
    static constexpr auto const& k_entries = weapon::k_marker_extensions;
};

namespace weapon {

namespace detail {
consteval bool exactlyTheMarkerHasMarker() {
    for (auto const& w : k_weapons) {
        if (hasExtension<Marker>(w.type) != (w.type == WeaponType::k_marker)) return false;
    }
    return true;
}
}  // namespace detail
static_assert(detail::exactlyTheMarkerHasMarker(), "exactly k_marker has Marker");

}  // namespace weapon
}  // namespace common
}  // namespace unbound
