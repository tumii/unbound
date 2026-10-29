#pragma once

#include <array>    // for array, to_array
#include <cstddef>  // for size_t
#include <cstdint>  // for uint8_t

#include "unbound/common/extension.hpp"          // for ExtensionEntry, ExtensionTable
#include "unbound/common/fundamental_types.hpp"  // for I32
#include "unbound/common/units.hpp"              // for MilliMeterF64, MomentumF64
#include "unbound/common/weapon/pellet_mix.hpp"  // for ShotgunPelletMix
#include "unbound/common/weapon/weapons.hpp"     // for WeaponType, k_weapons

namespace unbound {
inline namespace common {
namespace weapon {

/// \brief The push wave of a shockwave weapon: each of its parts (one round per pellet) grows
///   linearly from `start_radius` at the muzzle to `end_radius` at `range` of nominal flight; a
///   part's push of a target it reaches at nominal distance `d` is `peak_impulse / pellets *
///   (1 - d / range)` and deals `damage_percent` % of that push's blunt hitpoints; the shooter
///   gets `recoil_impulse` backward along the aim once per shot; a shot costs `energy_cost` of
///   the shooter's energy.
/// \todo ISSUE 26-09-28-15 Remaining floats in //unbound/common
struct Shockwave {
    MilliMeterF64 start_radius = 0.0 * mm;
    MilliMeterF64 end_radius = 0.0 * mm;
    MilliMeterF64 range = 0.0 * mm;
    MomentumF64 peak_impulse = 0.0 * kg * mm / s;
    MomentumF64 recoil_impulse = 0.0 * kg * mm / s;
    I32 energy_cost = 0;
    /// \brief Share (0..100) of `bluntHitpoints(push impulse)` each push deals; 0 = push only.
    std::uint8_t damage_percent = 0;
};

/// \brief \ref Shockwave of every weapon whose body is \ref ProjectileType::k_shockwave: the boom
///   blaster
/// \detail Mostly push: each push deals the row's `damage_percent` of its blunt hitpoints; the
///   wave grows fast with the distance flown.
inline constexpr std::array k_shockwave_extensions =
    std::to_array<ExtensionEntry<WeaponType, Shockwave>>(  //
        {
            {//
             .key = WeaponType::k_boom_blaster,
             .value = {.start_radius = 150.0 * mm,
                       .end_radius = 2'250.0 * mm,
                       .range = 35'000.0 * mm,
                       .peak_impulse = 8'000'000.0 * kg * mm / s,
                       .recoil_impulse = 2'000'000.0 * kg * mm / s,
                       .energy_cost = 800,
                       .damage_percent = 10}},
        });

/// \brief The tangent of the ring parts' angle off the aim (the hexagon's neighbour spacing per
///   distance flown).
inline constexpr double k_shockwave_ring_tan = 0.1;

/// \brief The seven parts' directions as right/up mixes of the launch basis: index 0 the centre
///   {0, 0}; index k = 1..6 `k_shockwave_ring_tan * (cos a, sin a)` with a = 15 + (k - 1) * 60
///   degrees (a hexagon turned so every `up_mix` is distinct, so a clamped (2D) session still
///   sees seven distinct parts).
inline constexpr std::array<ShotgunPelletMix, 7> k_shockwave_pattern = {{
    {0.0, 0.0},
    {0.09659258262890684, 0.025881904510252074},
    {0.025881904510252074, 0.09659258262890684},
    {-0.07071067811865475, 0.07071067811865477},
    {-0.09659258262890684, -0.02588190451025208},
    {-0.025881904510252064, -0.09659258262890684},
    {0.07071067811865474, -0.07071067811865477},
}};

/// \brief How many agents one part pushes at most; later ones are not pushed by it.
inline constexpr std::size_t k_shockwave_max_pushes = 16;

/// \brief The smallest ratio of a part's radius to the ring spacing `d * k_shockwave_ring_tan`
///   at nominal distance `d` (gap-free needs more than 1/sqrt(3); the margin covers the ring's lag
///   behind the centre).
inline constexpr double k_shockwave_gap_free_factor = 0.64;

}  // namespace weapon

/// \brief registers \ref weapon::k_shockwave_extensions
template <>
struct ExtensionTable<weapon::Shockwave> {
    static constexpr auto const& k_entries = weapon::k_shockwave_extensions;
};

namespace weapon {

/// \brief The energy a shot of `w` costs: its `Shockwave` row's `energy_cost`, 0 without a row.
///   Pure, constexpr.
/// \pre `w` valid.
[[nodiscard]] constexpr I32 fireEnergyCost(WeaponType w) {
    Shockwave const* const wave = extension<Shockwave>(w);
    return wave != nullptr ? wave->energy_cost : 0;
}

namespace detail {
consteval bool exactlyShockwaveBodiesHaveShockwave() {
    for (auto const& w : k_weapons) {
        bool const body = w.projectile == ProjectileType::k_shockwave;
        if (hasExtension<Shockwave>(w.type) != body) return false;
        if (body && w.firing.pellets != k_shockwave_pattern.size()) return false;
    }
    return true;
}

consteval double absolute(double v) { return v < 0.0 ? -v : v; }

consteval bool everyShockwaveRowIsConsistent() {
    for (auto const& e : k_shockwave_extensions) {
        Shockwave const& w = e.value;
        double const range = w.range.numerical_value_in(mm);
        double const flown =
            static_cast<double>(describe(e.key).launch_speed.numerical_value_in(mm / s)) *
            static_cast<double>(describe(e.key).lifetime.numerical_value_in(ns)) / 1e9;
        if (!(w.start_radius > 0.0 * mm && w.start_radius < w.end_radius && range > 0.0 &&
              w.peak_impulse > 0.0 * kg * mm / s && w.recoil_impulse >= 0.0 * kg * mm / s &&
              w.energy_cost >= 0 && w.damage_percent <= 100)) {
            return false;
        }
        if (absolute(flown - range) >= 1.0) return false;
        if (w.end_radius.numerical_value_in(mm) <
            k_shockwave_gap_free_factor * range * k_shockwave_ring_tan) {
            return false;
        }
    }
    return true;
}

consteval bool shockwavePatternIsATurnedHexagon() {
    if (k_shockwave_pattern[0].right_mix != 0.0 || k_shockwave_pattern[0].up_mix != 0.0) {
        return false;
    }
    for (std::size_t i = 1; i < k_shockwave_pattern.size(); ++i) {
        ShotgunPelletMix const m = k_shockwave_pattern[i];
        double const squared = m.right_mix * m.right_mix + m.up_mix * m.up_mix;
        if (absolute(squared - k_shockwave_ring_tan * k_shockwave_ring_tan) > 1e-12) return false;
    }
    for (std::size_t i = 0; i < k_shockwave_pattern.size(); ++i) {
        for (std::size_t j = i + 1; j < k_shockwave_pattern.size(); ++j) {
            if (k_shockwave_pattern[i].up_mix == k_shockwave_pattern[j].up_mix) return false;
        }
    }
    return true;
}
}  // namespace detail

static_assert(detail::exactlyShockwaveBodiesHaveShockwave(),
              "exactly the shockwave-body weapons have a Shockwave row, each with 7 pellets");
static_assert(detail::everyShockwaveRowIsConsistent(),
              "Shockwave rows: positive growing radius, damage share <= 100, range = launch speed "
              "x lifetime, gap-free");
static_assert(detail::shockwavePatternIsATurnedHexagon(),
              "k_shockwave_pattern: a centre and six ring entries on k_shockwave_ring_tan, "
              "distinct up_mix");

}  // namespace weapon
}  // namespace common
}  // namespace unbound
