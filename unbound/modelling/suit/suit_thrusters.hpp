/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"

// The per-suit thruster orb table and the stow floor a thruster layout implies. Presentation
// code reads it; the simulation never does. Constexpr data and lookups only.
namespace unbound {
inline namespace modelling {

/// \brief The stow floor a thruster layout implies (mm, body frame `up`): `max(bodyLandmarks(body)
///   .backpack_bottom, max over twins q < layout.pair_count with a main role (`k_main_lower`,
///   `k_main_upper`, `k_main_lower_outer`, `k_main_rear`) of right[q].center.up +
///   layout.pod_radius)`, capped at `bodyLandmarks(body).backpack_top - 1 mm`: every main orb lies
///   below it unless the main cluster reaches past the pack's top. The shoulder, waist and heel
///   twins never raise it. On every shipped row it equals `suitGeometry(t).stow_floor_up`
///   (static_asserted). Pure, constexpr.
/// \pre `layout.pair_count <= k_max_thruster_pairs`.
[[nodiscard]] constexpr MilliMeterI32 derivedStowFloor(BodyProportions const& body,
                                                       ThrusterLayout const& layout) {
    MilliMeterI32 floor = bodyLandmarks(body).backpack_bottom;
    for (std::size_t q = 0; q < layout.pair_count; ++q) {
        ThrusterRole const role = layout.right[q].role;
        if (role != ThrusterRole::k_main_lower && role != ThrusterRole::k_main_upper &&
            role != ThrusterRole::k_main_lower_outer && role != ThrusterRole::k_main_rear) {
            continue;
        }
        floor = std::max(floor, layout.right[q].center.up + layout.pod_radius);
    }
    return std::min(floor, bodyLandmarks(body).backpack_top - (1 * mm));
}

/// \brief The orb tables of the three suits, indexed by `suit::SuitType`: row `t` is
///   `derivedThrusters(derivedThrusterLayout(t, suitGeometry(t).body_proportions))`; the entries
///   from `thrusterEntries(...)` on are `ThrusterGeometry{}`.
inline constexpr std::array<std::array<ThrusterGeometry, k_max_thrusters>, 3>
    k_suit_thruster_tables = [] {
        std::array<std::array<ThrusterGeometry, k_max_thrusters>, 3> rows{};
        for (std::size_t i = 0; i < rows.size(); ++i) {
            auto const t = static_cast<suit::SuitType>(i);
            rows[i] = derivedThrusters(derivedThrusterLayout(t, suitGeometry(t).body_proportions));
        }
        return rows;
    }();

/// \brief The orb counts of the three suits, indexed by `suit::SuitType`: entry `t` is
///   `thrusterEntries(derivedThrusterLayout(t, suitGeometry(t).body_proportions))`, the number of
///   leading entries of `k_suit_thruster_tables[t]` that are orbs.
inline constexpr std::array<std::size_t, 3> k_suit_thruster_counts = [] {
    std::array<std::size_t, 3> counts{};
    for (std::size_t i = 0; i < counts.size(); ++i) {
        auto const t = static_cast<suit::SuitType>(i);
        counts[i] = thrusterEntries(derivedThrusterLayout(t, suitGeometry(t).body_proportions));
    }
    return counts;
}();

/// \brief The orbs of `t`: the first `2 * describe(t).thruster_count` entries of
///   `k_suit_thruster_tables[t]` (light 4, medium 8, heavy 16), roles in `thrusterRoles(t)` order;
///   each role a mirror pair, left first, every radius `k_thruster_pod_radius`. The count is read
///   from `k_suit_thruster_counts`, so the call does no layout derivation.
/// \pre `t` is `k_light`, `k_medium` or `k_heavy`.
[[nodiscard]] constexpr std::span<ThrusterGeometry const> suitThrusters(suit::SuitType t) {
    auto const i = static_cast<std::size_t>(t);
    return std::span<ThrusterGeometry const>(k_suit_thruster_tables[i].data(),
                                             k_suit_thruster_counts[i]);
}

}  // namespace modelling

namespace detail {

/// \brief Whether the orbs of suit `t` keep their rows: `2 * describe(t).thruster_count` equals
///   `thrusterEntries` of its layout and is at most `k_max_thrusters`, every right twin has
///   `right > 0` and `right + pod_radius <= describe(t).radius`, and `derivedStowFloor` of its
///   body and layout equals `suitGeometry(t).stow_floor_up`.
[[nodiscard]] constexpr bool thrusterRowHolds(suit::SuitType t) {
    BodyProportions const& p = suitGeometry(t).body_proportions;
    ThrusterLayout const layout = derivedThrusterLayout(t, p);
    std::size_t const entries = thrusterEntries(layout);
    if (entries > k_max_thrusters ||
        entries != 2 * static_cast<std::size_t>(suit::describe(t).thruster_count)) {
        return false;
    }
    for (std::size_t q = 0; q < layout.pair_count; ++q) {
        MilliMeterI32 const right = layout.right[q].center.right;
        if (!(right > 0 * mm) || right + layout.pod_radius > suit::describe(t).radius) {
            return false;
        }
    }
    return derivedStowFloor(p, layout) == suitGeometry(t).stow_floor_up;
}

}  // namespace detail

static_assert(detail::thrusterRowHolds(suit::SuitType::k_light),
              "the light suit's orbs fit its radius and its stow floor is derivedStowFloor");
static_assert(detail::thrusterRowHolds(suit::SuitType::k_medium),
              "the medium suit's orbs fit its radius and its stow floor is derivedStowFloor");
static_assert(detail::thrusterRowHolds(suit::SuitType::k_heavy),
              "the heavy suit's orbs fit its radius and its stow floor is derivedStowFloor");

}  // namespace unbound
