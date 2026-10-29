#pragma once

#include <array>        // for array, to_array
#include <cstddef>      // for size_t
#include <optional>     // for optional, nullopt
#include <string_view>  // for string_view

#include "unbound/common/enum.hpp"                   // for toUnderlying, isKeyedByIndex
#include "unbound/common/fundamental_types.hpp"      // for U8
#include "unbound/common/suit/suit_description.hpp"  // for SuitDescription, WeaponCapacity
#include "unbound/common/suit/suit_type.hpp"         // for SuitType
#include "unbound/common/units.hpp"                  // for kg, mm

namespace unbound {
inline namespace common {
namespace suit {

/// \brief Every suit, indexed by \ref SuitType, ordered light, medium, heavy.
/// \detail Invariants checked by static_assert next to the table: one entry per SuitType, keyed by
///   index. For every row: mass, radius, energy, energy_regen_per_second, air_drag and
///   relative_air_drag > 0;
///   height > 2 * radius (a valid capsule); 0 < dash_energy_cost <= energy (a full pool affords a
///   dash); thruster_count >= 1; slot_switch_duration > 0. The dash's share of the pool rises
///   strictly from light to medium to heavy (`a.dash_energy_cost * b.energy <
///   b.dash_energy_cost * a.energy` for each lighter a before heavier b), so the light affords
///   more, weaker dashes per full pool than the heavy.
inline constexpr std::array k_suits = std::to_array<SuitDescription>(  //
    {
        {//
         // radius is an engineering choice
         .type = SuitType::k_light,
         .name = "light",
         .display_name = "Light",
         .mass = 100.0 * kg,
         .height = 1800 * mm,
         .radius = 300 * mm,
         .armor = 500,
         .energy = 1000,
         .energy_regen_per_second = 500,
         // 50 % of the pool
         .dash_energy_cost = 500,
         .thruster_count = 2,
         // relative air drag 1x the 2e-6/mm base
         .air_drag = 2e-6 / mm,
         .relative_air_drag = 1,
         // no additional slot
         .capacity = {.sidearm = 1, .small = 1, .medium = 0, .large = 0},
         .grenades = 3,
         // weapon switching is almost instantaneous: 15 ticks of 10 ms
         .slot_switch_duration = 150'000'000 * ns},
        {//
         // radius is an engineering choice
         .type = SuitType::k_medium,
         .name = "medium",
         .display_name = "Medium",
         .mass = 300.0 * kg,
         .height = 2000 * mm,
         .radius = 500 * mm,
         .armor = 1500,
         .energy = 2000,
         .energy_regen_per_second = 750,
         // 65 % of the pool
         .dash_energy_cost = 1300,
         .thruster_count = 4,
         // relative air drag 2x the 2e-6/mm base
         .air_drag = 4e-6 / mm,
         .relative_air_drag = 2,
         // an additional medium slot
         .capacity = {.sidearm = 1, .small = 1, .medium = 1, .large = 0},
         .grenades = 4,
         // weapon switching is almost instantaneous: 15 ticks of 10 ms
         .slot_switch_duration = 150'000'000 * ns},
        {//
         // radius is an engineering choice
         .type = SuitType::k_heavy,
         .name = "heavy",
         .display_name = "Heavy",
         .mass = 700.0 * kg,
         .height = 2200 * mm,
         .radius = 700 * mm,
         .armor = 3500,
         .energy = 4000,
         .energy_regen_per_second = 1000,
         // 80 % of the pool
         .dash_energy_cost = 3200,
         .thruster_count = 8,
         // relative air drag 4x the 2e-6/mm base
         .air_drag = 8e-6 / mm,
         .relative_air_drag = 4,
         // a medium and a large slot
         .capacity = {.sidearm = 1, .small = 1, .medium = 1, .large = 1},
         .grenades = 5,
         // weapon switching is almost instantaneous: 15 ticks of 10 ms
         .slot_switch_duration = 150'000'000 * ns},
    });

static_assert(k_suits.size() == toUnderlying(SuitType::k_count), "one entry per SuitType");
static_assert(isKeyedByIndex(k_suits), "k_suits must be ordered like SuitType");
static_assert(
    [] {
        for (SuitDescription const& d : k_suits) {
            if (d.mass <= 0.0 * kg || d.radius <= 0 * mm || d.energy <= 0 ||
                d.energy_regen_per_second <= 0 || d.air_drag <= 0.0 / mm ||
                d.relative_air_drag == 0) {
                return false;
            }
            if (d.height <= 2 * d.radius) return false;
            if (d.dash_energy_cost <= 0 || d.dash_energy_cost > d.energy) return false;
            if (d.thruster_count < 1) return false;
            if (d.slot_switch_duration <= 0 * ns) return false;
        }
        return true;
    }(),
    "every suit row keeps the documented invariants");
static_assert(
    [] {
        for (std::size_t i = 1; i < k_suits.size(); ++i) {
            SuitDescription const& a = k_suits[i - 1];
            SuitDescription const& b = k_suits[i];
            if (a.dash_energy_cost * b.energy >= b.dash_energy_cost * a.energy) return false;
        }
        return true;
    }(),
    "a heavier suit's dash takes a larger share of its pool");

/// \brief The drag deceleration coefficient of relative drag 1 at `k_air_drag_reference_mass`:
///   times speed times velocity it gives the drag deceleration.
inline constexpr PerMilliMeterF64 k_air_drag_per_relative = 1.5e-6 / mm;

/// \brief The mass at which relative drag 1 decelerates by exactly `k_air_drag_per_relative`
///   (the light suit's mass).
inline constexpr KilogramF64 k_air_drag_reference_mass = 100.0 * kg;

/// \brief The drag deceleration coefficient of `row`:
///   `k_air_drag_per_relative * (row.relative_air_drag * (k_air_drag_reference_mass / row.mass))`;
///   `airDragAccel(airDrag(row), v)` (physics/entity.hpp) is the drag deceleration at `v`.
/// \pre `row.mass > 0` and `row.relative_air_drag > 0` (table invariants).
/// \detail `relative_air_drag` scales the drag *force* (area times drag coefficient); the
///   deceleration is that force over the mass. So:
///   - it is proportional to `relative_air_drag` at a fixed mass;
///   - it is inversely proportional to `mass` at a fixed relative drag;
///   - `airDrag(row) * row.mass / row.relative_air_drag` is the same for every row
///     (`k_air_drag_per_relative * k_air_drag_reference_mass`);
///   - a row of relative drag 1 at the reference mass gets exactly `k_air_drag_per_relative`
///     (bit for bit).
///   Always > 0. Pure, constexpr.
[[nodiscard]] constexpr PerMilliMeterF64 airDrag(SuitDescription const& row) {
    return k_air_drag_per_relative *
           (static_cast<double>(row.relative_air_drag) *
            (k_air_drag_reference_mass / row.mass).numerical_value_in(mp_units::one));
}

/// \brief All static properties of `t`.
/// \pre `t` is `k_light`, `k_medium` or `k_heavy`; `k_count` or any other byte is undefined
///   behavior (callers that read untrusted bytes range-check against `k_count` first, as the wire
///   decoder does).
[[nodiscard]] constexpr SuitDescription const& describe(SuitType t) {
    return k_suits[toUnderlying(t)];
}

/// \brief `describe(t).name`.
/// \pre as `describe`.
[[nodiscard]] constexpr std::string_view name(SuitType t) { return describe(t).name; }

/// \brief `describe(t).display_name`.
/// \pre as `describe`.
[[nodiscard]] constexpr std::string_view displayName(SuitType t) {
    return describe(t).display_name;
}

/// \brief The suit whose `name` equals `s` exactly (case-sensitive), `std::nullopt` for any other
///   string, including "", a display name such as "Light", and surrounding whitespace.
[[nodiscard]] constexpr std::optional<SuitType> suitFromName(std::string_view s) {
    for (SuitDescription const& d : k_suits) {
        if (d.name == s) return d.type;
    }
    return std::nullopt;
}

/// \brief How many numbered weapon positions `t` exposes: the sum of `describe(t).capacity`'s four
///   counts. Strictly increasing from light to medium to heavy.
/// \pre as `describe`.
[[nodiscard]] constexpr U8 weaponPositionCount(SuitType t) {
    WeaponCapacity const& c = describe(t).capacity;
    return static_cast<U8>(c.sidearm + c.small + c.medium + c.large);
}

static_assert(weaponPositionCount(SuitType::k_light) < weaponPositionCount(SuitType::k_medium) &&
                  weaponPositionCount(SuitType::k_medium) < weaponPositionCount(SuitType::k_heavy),
              "weapon positions strictly increase from light to medium to heavy");

}  // namespace suit
}  // namespace common
}  // namespace unbound
