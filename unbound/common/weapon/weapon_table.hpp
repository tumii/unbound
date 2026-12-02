/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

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
#include "unbound/common/weapon/pellet_mix.hpp"
#include "unbound/common/weapon/shockwave.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/spinup.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {
inline namespace common {

/// \brief `t`'s launch speed in mm/s, as the double the projectile spawn math works in.
[[nodiscard]] constexpr double launchSpeedMmPerSecond(weapon::WeaponType t) {
    return static_cast<double>(weapon::describe(t).launch_speed.numerical_value_in(mm / s));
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

/// \brief Whether `t` is a magazine weapon.
[[nodiscard]] constexpr bool hasMagazine(weapon::WeaponType t) {
    return hasExtension<weapon::Magazine>(t);
}

/// \brief The tangent of the shotgun's ring pellets' angle off the aim (about 1.7 degrees).
inline constexpr double k_shotgun_ring_tan = 0.03;

/// \brief The shotgun's fixed 8-pellet spread pattern: index 0 the centre {0, 0}; index k = 1..7
///   `k_shotgun_ring_tan * (cos a, sin a)` with a = 9 + (k - 1) * 360 / 7 degrees, baked to 6
///   decimals (a regular heptagon around the centre). Indexed by the pellet number of a shot.
/// \detail A regular ring around a centre averages to zero, so the shot's mean direction is the
///   aim. The 9-degree turn keeps every row's `up_mix` distinct and none of the ring's at 0: in a
///   clamped (2D) session, projecting a projectile's velocity onto the slice line zeroes exactly
///   the `right_mix` axis -- only `up_mix` (vertical) survives -- so the fan stays visibly wide in
///   both movement modes.
inline constexpr std::array<ShotgunPelletMix, 8> k_shotgun_pattern = {{
    {0.000000, 0.000000},
    {0.029631, 0.004693},
    {0.014805, 0.026092},
    {-0.011169, 0.027843},
    {-0.028733, 0.008628},
    {-0.024660, -0.017085},
    {-0.002018, -0.029932},
    {0.022144, -0.020240},
}};

namespace pellet_detail {
consteval double absoluteMix(double v) { return v < 0.0 ? -v : v; }

consteval bool shotgunPatternIsAnEvenRing() {
    if (k_shotgun_pattern[0].right_mix != 0.0 || k_shotgun_pattern[0].up_mix != 0.0) return false;
    double right_sum = 0.0;
    double up_sum = 0.0;
    for (std::size_t i = 0; i < k_shotgun_pattern.size(); ++i) {
        ShotgunPelletMix const m = k_shotgun_pattern[i];
        right_sum += m.right_mix;
        up_sum += m.up_mix;
        if (i > 0 && absoluteMix(m.right_mix * m.right_mix + m.up_mix * m.up_mix -
                                 k_shotgun_ring_tan * k_shotgun_ring_tan) > 1e-6) {
            return false;
        }
        for (std::size_t j = i + 1; j < k_shotgun_pattern.size(); ++j) {
            if (m.up_mix == k_shotgun_pattern[j].up_mix) return false;
        }
    }
    double const count = static_cast<double>(k_shotgun_pattern.size());
    return absoluteMix(right_sum / count) <= 1e-6 && absoluteMix(up_sum / count) <= 1e-6;
}
}  // namespace pellet_detail

static_assert(weapon::describe(weapon::WeaponType::k_shotgun).firing.pellets ==
                  k_shotgun_pattern.size(),
              "one shotgun pattern row per pellet");
static_assert(
    pellet_detail::shotgunPatternIsAnEvenRing(),
    "k_shotgun_pattern: a centre and an even ring on k_shotgun_ring_tan, mean on the aim, "
    "distinct up_mix");

/// \brief The direction mix of pellet `pellet_index` of `w`: `k_shotgun_pattern[i]` for the
///   shotgun, `weapon::k_shockwave_pattern[i]` for a weapon with a `weapon::Shockwave` row,
///   `{0, 0}` for every other weapon and for an index past its pattern. Pure, constexpr.
[[nodiscard]] constexpr ShotgunPelletMix pelletMix(weapon::WeaponType w, std::size_t pellet_index) {
    if (w == weapon::WeaponType::k_shotgun && pellet_index < k_shotgun_pattern.size()) {
        return k_shotgun_pattern[pellet_index];
    }
    if (hasExtension<weapon::Shockwave>(w) && pellet_index < weapon::k_shockwave_pattern.size()) {
        return weapon::k_shockwave_pattern[pellet_index];
    }
    return {};
}

}  // namespace common
}  // namespace unbound
