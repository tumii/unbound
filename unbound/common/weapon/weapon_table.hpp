#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "unbound/common/enum.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/damage_profile.hpp"
#include "unbound/common/weapon/magazine.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/spinup.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {
inline namespace common {

/// \brief `t`'s launch speed in mm/s, as the double the projectile spawn math works in.
[[nodiscard]] constexpr double launchSpeedMmPerSecond(weapon::WeaponType t) {
    return static_cast<double>(weapon::describe(t).launch_speed.numerical_value_in(mm / s));
}

/// \brief `t`'s damage scale in percent (`weapon::WeaponDescription::Firing::damage`), as the
///   byte a projectile/deployable state carries.
[[nodiscard]] constexpr std::uint8_t damagePercent(weapon::WeaponType t) {
    return static_cast<std::uint8_t>(weapon::describe(t).firing.damage.numerical_value_in(percent));
}

/// \brief Rounds a fresh magazine of `t` holds, 0 for a weapon without magazine.
[[nodiscard]] constexpr std::uint8_t magazineRounds(weapon::WeaponType t) {
    weapon::Magazine const* const magazine = extension<weapon::Magazine>(t);
    return magazine != nullptr ? static_cast<std::uint8_t>(magazine->rounds) : 0;
}

/// \brief Time a fully spent magazine of `t` takes to refill, 0 for a weapon without magazine.
[[nodiscard]] constexpr NanosecondI64 magazineReload(weapon::WeaponType t) {
    weapon::Magazine const* const magazine = extension<weapon::Magazine>(t);
    return magazine != nullptr ? magazine->reload : NanosecondI64{0 * ns};
}

/// \brief Time `t` needs at full fire level before its first round: the `weapon::Spinup`
///   extension's `time`, 0 for a weapon without one (every weapon but the three chainguns).
/// \detail For the chainguns: strictly increasing from S to M to L, and each a whole multiple of
///   10 ms (the physics tick), so "spun up" falls on an exact tick. Pure, constexpr.
[[nodiscard]] constexpr NanosecondI64 weaponSpinup(weapon::WeaponType t) {
    weapon::Spinup const* const spinup = extension<weapon::Spinup>(t);
    return spinup != nullptr ? spinup->time : NanosecondI64{0 * ns};
}

/// \brief Whether `t` is a magazine weapon -- see `physics/physics_world.hpp`'s `stepMagazine`
///   for the per-tick rule this gates.
[[nodiscard]] constexpr bool hasMagazine(weapon::WeaponType t) {
    return hasExtension<weapon::Magazine>(t);
}

/// \brief One shotgun pellet's aim offset, as mixes of the fire direction's right/up basis
///   (see `spawnFiredProjectile`'s `pellet_index`) -- baked as small `tan`-like fractions rather
///   than an angle, so pellet spawning stays trig-free.
struct ShotgunPelletMix {
    double right_mix = 0.0;
    double up_mix = 0.0;
};

/// \brief The shotgun's fixed 6-pellet spread pattern (an engineering choice, ~2 degree cones):
///   one centred pellet plus five offset around it. Indexed by `spawnFiredProjectile`'s
///   `pellet_index`.
/// \detail Every row's `up_mix` is distinct on purpose: in a clamped (2D) session,
///   `physics_world.cpp`'s `projectOntoSlice` collapses a projectile's velocity onto the slice
///   line, which zeroes exactly the `right_mix` axis (perpendicular to the slice) -- only
///   `up_mix` (vertical) survives. Two rows sharing an `up_mix` would land on the literal same
///   post-projection trajectory in that mode; keeping all six unique means the fan stays visibly
///   six-wide in both movement modes.
inline constexpr std::array<ShotgunPelletMix, 6> k_shotgun_pattern = {{
    {0.000, 0.000},
    {0.030, 0.010},
    {-0.030, -0.010},
    {0.010, 0.030},
    {-0.010, -0.025},
    {0.020, 0.020},
}};

}  // namespace common
}  // namespace unbound
