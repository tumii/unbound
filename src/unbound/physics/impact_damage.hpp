#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"

// Impact damage (PLAN-physical-damage): the kinetic energy an impact resolution or a crash between
// two agents dissipates becomes armor damage. A data and formula leaf depending on core only, like
// shock.hpp; the restitution is a parameter so constants.hpp is not needed here.

namespace unbound {

/// \brief How a crash between two agents shares the kinetic energy it dissipates.
/// \detail `k_center_of_mass`: each body loses its own normal kinetic energy in the pair's
///   centre-of-mass frame (the lighter body takes more, per kg by the square of the mass ratio).
///   `k_equal_halves`: the pair's total loss is halved between them (per kg the lighter body
///   takes more by the plain mass ratio).
enum class CrashEnergySplit : std::uint8_t { k_center_of_mass, k_equal_halves };

/// \brief Head-on impact speed at and below which an impact removes no armor, every suit.
inline constexpr Speed k_impact_safe_speed = 15.0 * m / s;
/// \brief Head-on impact speed whose specific energy removes a suit's full armor, every suit.
inline constexpr Speed k_impact_lethal_speed = 45.0 * m / s;
/// \brief The split `resolveAgentCollisions` uses (developer tuning flag).
inline constexpr CrashEnergySplit k_crash_energy_split = CrashEnergySplit::k_center_of_mass;

/// \brief Kinetic energy per kg an impact resolution removed: `½(|before|² − |after|²)`, floored
///   at 0 (a resolution that left the body as fast or faster removed nothing).
/// \detail Depends only on the two magnitudes. Fed with `before` and
///   `resolveImpactVelocity(before, n)` it is ≈ `½|before|²·σ³` (σ = sine of the angle between
///   `before` and the surface): all of `½|before|²` minus the bounce for a head-on hit, 0 for
///   motion along the surface or away from it. Zero vectors give 0. Pure.
[[nodiscard]] constexpr SquareMeterPerSecondSquaredF64 surfaceImpactEnergy(
    Vec3<Speed> const& before, Vec3<Speed> const& after) {
    SquareMeterPerSecondSquaredF64 const lost = 0.5 * (dot(before, before) - dot(after, after));
    return std::max(lost, SquareMeterPerSecondSquaredF64{});
}

/// \brief Armor hitpoints an impact of specific energy `dissipated` removes from a suit whose full
///   armor is `armor_max`.
/// \pre `armor_max >= 0`.
/// \detail With `e_safe = ½·k_impact_safe_speed²` and `e_lethal = ½·k_impact_lethal_speed²`:
///   0 for `dissipated <= e_safe` (including negative); `armor_max` for `dissipated >= e_lethal`;
///   in between `floor(armor_max · (dissipated − e_safe) / (e_lethal − e_safe))`. Never above
///   `armor_max`, never negative, non-decreasing in `dissipated` and in `armor_max`; 0 for
///   `armor_max == 0`. The result is a demand, not what is removed: `applyArmorDamage` applies it.
[[nodiscard]] inline std::int32_t impactHitpoints(std::int32_t armor_max,
                                                  SquareMeterPerSecondSquaredF64 dissipated) {
    SquareMeterPerSecondSquaredF64 const e_safe = 0.5 * k_impact_safe_speed * k_impact_safe_speed;
    SquareMeterPerSecondSquaredF64 const e_lethal =
        0.5 * k_impact_lethal_speed * k_impact_lethal_speed;
    if (armor_max <= 0 || dissipated <= e_safe) return 0;
    if (dissipated >= e_lethal) return armor_max;
    double const fraction =
        ((dissipated - e_safe) / (e_lethal - e_safe)).numerical_value_in(mp_units::one);
    auto const hp =
        static_cast<std::int32_t>(std::floor(static_cast<double>(armor_max) * fraction));
    return std::clamp(hp, 0, armor_max);
}

/// \brief Specific energy each body of a crashing pair dissipates.
struct CrashEnergies {
    SquareMeterPerSecondSquaredF64 a{};
    SquareMeterPerSecondSquaredF64 b{};
};

/// \brief The specific energy bodies a and b each dissipate when their velocities are exchanged
///   along `normal` (pointing from b toward a) with `restitution`, shared by `split`.
/// \pre `mass_a > 0`, `mass_b > 0`; `normal` is a unit vector; `0 <= restitution <= 1`.
/// \detail With closing speed `w = −dot(velocity_a − velocity_b, normal)`: `{0, 0}` when
///   `w <= 0` (separating or at rest relative to each other). Otherwise, `M = mass_a + mass_b`:
///   `k_center_of_mass` gives `a = ½(1 − r²)(w·mass_b/M)²`, `b = ½(1 − r²)(w·mass_a/M)²`;
///   `k_equal_halves` gives `a = E/(2·mass_a)`, `b = E/(2·mass_b)` with
///   `E = ½(mass_a·mass_b/M)(1 − r²)w²`. Either way `mass_a·a + mass_b·b == E` (the total the
///   exchange dissipates), both are 0 at `restitution == 1`, the tangential relative velocity
///   plays no part, and adding the same velocity to both bodies changes nothing. Equal masses give
///   `a == b` under either split. Pure.
[[nodiscard]] constexpr CrashEnergies crashEnergies(Vec3<Speed> const& velocity_a,
                                                    KilogramF64 mass_a,
                                                    Vec3<Speed> const& velocity_b,
                                                    KilogramF64 mass_b, Vec3<double> const& normal,
                                                    double restitution, CrashEnergySplit split) {
    Speed const w = -dot(velocity_a - velocity_b, normal);
    if (w <= Speed{}) return {};
    double const ma = mass_a.numerical_value_in(kg);
    double const mb = mass_b.numerical_value_in(kg);
    double const total = ma + mb;
    double const loss = 1.0 - restitution * restitution;
    SquareMeterPerSecondSquaredF64 const w2 = w * w;
    if (split == CrashEnergySplit::k_equal_halves) {
        SquareMeterPerSecondSquaredF64 const pair_energy_kg = 0.5 * (ma * mb / total) * loss * w2;
        return CrashEnergies{pair_energy_kg / (2.0 * ma), pair_energy_kg / (2.0 * mb)};
    }
    double const share_a = mb / total;
    double const share_b = ma / total;
    return CrashEnergies{0.5 * loss * share_a * share_a * w2, 0.5 * loss * share_b * share_b * w2};
}

}  // namespace unbound
