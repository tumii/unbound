#pragma once

#include <array>  // for array, to_array

#include "unbound/common/extension.hpp"       // for ExtensionEntry, ExtensionTable, extension
#include "unbound/common/units.hpp"           // for units
#include "unbound/common/weapon/weapons.hpp"  // for WeaponType, k_weapons

namespace unbound {
inline namespace common {
namespace weapon {

/// @brief The grapple's hook and rope; its cast cooldown is \ref WeaponDescription::cooldown, the
///        hook's launch speed \ref WeaponDescription::launch_speed (engineering choice: 40 m in
///        the 0.5 s spin-up), its flight time limit \ref WeaponDescription::lifetime, the hook
///        radius \ref ProjectileType::k_grapple_hook's radius
struct Grapple {
    /// refill of one pouch shot, as the railgun (30 s)
    NanosecondI64 pouch_reload = 0 * ns;
    /// cast reach; engineering choice: a miss still draws the line to its full 40 m
    /// range
    MilliMeterF64 range = 0.0 * mm;
    /// a ground cast's hook runs back to the hand this long; engineering
    /// choice: readable, shorter than the 1.5 s cast cooldown
    NanosecondI64 retract = 0 * ns;
    /// a missed cord flies off this fast; engineering choice: leaves the 40 m
    /// range in ~1.3 s
    MilliMeterPerSecondI32 flyoff_speed = 0 * mm / s;
    /// marching step of the cast's ground-clearance check; engineering choice
    /// matching the jet ground-effect cast's step
    MilliMeterF64 ground_step = 0.0 * mm;
    /// stretch allowance as a fraction of the rest length: +20 %,
    /// at least +1 m
    double stretch_ratio = 0.0;
    /// the stretch allowance is at least this long; see \ref stretch_ratio
    MilliMeterF64 min_stretch = 0.0 * mm;
    /// band pull at full stretch: 3g on a light suit, 1g on a
    /// medium, 0.43g on a heavy
    NewtonF64 full_stretch_force = 0.0 * N;
    /// Baumgarte fraction of the over-length removed per tick at the hard stop; engineering
    /// choice (10 cm over corrects at 2 m/s)
    double constraint_bias = 0.0;
    /// rest length of the band as a fraction of the attach length; the band is pre-tensioned from
    /// the first tick
    double rest_ratio = 0.0;
    /// closing acceleration of the two rope ends at the attach length (3 g), whatever their masses:
    /// the force scales with the reduced mass
    Acceleration full_stretch_accel = 0.0 * mm / (s * s);
    /// radius of the cord; engineering choice: a 30 mm cord, pivots sit this far off a surface
    MilliMeterF64 rope_radius = 0.0 * mm;
    /// rope length at each end the terrain check skips; engineering choice: an anchor at a
    /// structure's foot and the owner's feet do not read as terrain contact
    MilliMeterF64 end_skip = 0.0 * mm;
    /// radius swept against a flag's pole capsule; engineering choice: half the 1 m patch, so
    /// pole and patch are hookable without the 1.5 m grab cylinder's generosity
    MilliMeterF64 flag_hit_radius = 0.0 * mm;
};

/// @brief \ref Grapple of the grapple (one row, \ref WeaponType::k_grapple)
inline constexpr std::array k_grapple_extensions =
    std::to_array<ExtensionEntry<WeaponType, Grapple>>(  //
        {
            {//
             .key = WeaponType::k_grapple,
             .value = {.pouch_reload = 30'000'000'000 * ns,
                       .range = 40'000.0 * mm,
                       .retract = 400'000'000 * ns,
                       .flyoff_speed = 30'000 * mm / s,
                       .ground_step = 250.0 * mm,
                       .stretch_ratio = 0.2,
                       .min_stretch = 1000.0 * mm,
                       .full_stretch_force = 3000.0 * N,
                       .constraint_bias = 0.2,
                       .rest_ratio = 0.5,
                       .full_stretch_accel = 29'430.0 * mm / (s * s),
                       .rope_radius = 15.0 * mm,
                       .end_skip = 500.0 * mm,
                       .flag_hit_radius = 500.0 * mm}},
        });

}  // namespace weapon

/// @brief registers \ref weapon::k_grapple_extensions
template <>
struct ExtensionTable<weapon::Grapple> {
    static constexpr auto const& k_entries = weapon::k_grapple_extensions;
};

namespace weapon {

namespace detail {
consteval bool exactlyTheGrappleHasGrapple() {
    for (auto const& w : k_weapons) {
        if (hasExtension<Grapple>(w.type) != (w.type == WeaponType::k_grapple)) {
            return false;
        }
    }
    return true;
}
}  // namespace detail
static_assert(detail::exactlyTheGrappleHasGrapple(), "exactly k_grapple has Grapple");

}  // namespace weapon
}  // namespace common
}  // namespace unbound
