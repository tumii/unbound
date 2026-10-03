#pragma once

#include <array>        // for array, to_array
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
///   index. For every row: mass, radius, energy, energy_regen_per_second and air_drag > 0;
///   height > 2 * radius (a valid capsule); 0 < dash_energy_cost <= energy (a full pool affords a
///   dash); thruster_count >= 1; slot_switch_duration > 0. Every suit's dash costs 4/5 of its
///   energy pool, `dash_energy_cost * 5 == energy * 4` (PLAN-landing-and-dash-balance, developer
///   2026-10-03: one strong dash per full pool; the faster regen of the lighter suits gives them
///   more dashes per minute).
inline constexpr std::array k_suits = std::to_array<SuitDescription>(  //
    {
        {//
         // armors CSV light column; radius is an engineering choice, not in the CSV
         .type = SuitType::k_light,
         .name = "light",
         .display_name = "Light",
         .mass = 100.0 * kg,
         .height = 1800 * mm,
         .radius = 300 * mm,
         .armor = 500,
         .energy = 1000,
         .energy_regen_per_second = 500,
         // armors CSV energy/dash, developer 2026-10-03: 80 % of the pool for every suit
         .dash_energy_cost = 800,
         .thruster_count = 2,
         // CSV relative air drag 1x the 2e-6/mm base
         .air_drag = 2e-6 / mm,
         // CSV weaponslots cc--sa--s; loadout CSV: no additional slot
         .capacity = {.sidearm = 1, .small = 1, .medium = 0, .large = 0},
         .grenades = 3,
         // gunplay CSV "time-to-switch-weapons, really short"; weapons CSV "Weapon switching will
         // be almost instantaneously": 15 ticks of 10 ms
         .slot_switch_duration = 150'000'000 * ns},
        {//
         // armors CSV medium column; radius is an engineering choice, not in the CSV
         .type = SuitType::k_medium,
         .name = "medium",
         .display_name = "Medium",
         .mass = 300.0 * kg,
         .height = 2000 * mm,
         .radius = 500 * mm,
         .armor = 1500,
         .energy = 2000,
         .energy_regen_per_second = 750,
         // armors CSV energy/dash, developer 2026-10-03: 80 % of the pool for every suit
         .dash_energy_cost = 1600,
         .thruster_count = 4,
         // CSV relative air drag 2x the 2e-6/mm base
         .air_drag = 4e-6 / mm,
         // CSV weaponslots cc--sa--s--m; loadout CSV: an additional medium slot
         .capacity = {.sidearm = 1, .small = 1, .medium = 1, .large = 0},
         .grenades = 4,
         // gunplay CSV "time-to-switch-weapons, really short"; weapons CSV "Weapon switching will
         // be almost instantaneously": 15 ticks of 10 ms
         .slot_switch_duration = 150'000'000 * ns},
        {//
         // armors CSV heavy column; radius is an engineering choice, not in the CSV
         .type = SuitType::k_heavy,
         .name = "heavy",
         .display_name = "Heavy",
         .mass = 700.0 * kg,
         .height = 2200 * mm,
         .radius = 700 * mm,
         .armor = 3500,
         .energy = 4000,
         .energy_regen_per_second = 1000,
         // armors CSV energy/dash, developer 2026-10-03: 80 % of the pool for every suit
         .dash_energy_cost = 3200,
         .thruster_count = 8,
         // CSV relative air drag 4x the 2e-6/mm base
         .air_drag = 8e-6 / mm,
         // CSV weaponslots cc--sa--s--m--l; loadout CSV: a medium and a large slot
         .capacity = {.sidearm = 1, .small = 1, .medium = 1, .large = 1},
         .grenades = 5,
         // gunplay CSV "time-to-switch-weapons, really short"; weapons CSV "Weapon switching will
         // be almost instantaneously": 15 ticks of 10 ms
         .slot_switch_duration = 150'000'000 * ns},
    });

static_assert(k_suits.size() == toUnderlying(SuitType::k_count), "one entry per SuitType");
static_assert(isKeyedByIndex(k_suits), "k_suits must be ordered like SuitType");
static_assert(
    [] {
        for (SuitDescription const& d : k_suits) {
            if (d.mass <= 0.0 * kg || d.radius <= 0 * mm || d.energy <= 0 ||
                d.energy_regen_per_second <= 0 || d.air_drag <= 0.0 / mm) {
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
        for (SuitDescription const& d : k_suits) {
            if (d.dash_energy_cost * 5 != d.energy * 4) return false;
        }
        return true;
    }(),
    "every suit's dash costs 4/5 of its energy pool");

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
