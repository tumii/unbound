/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <bitset>
#include <cstddef>

#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"

// Data leaf: the per-orb table of clear exhaust directions over a cube-face grid of directions.
// Built by `buildThrusterClearance` and read
// by `thrusterFiring` (animation/thruster_firing.hpp); named here so render can hold the tables
// without the rule.
namespace unbound {

/// \brief Cells per cube-face edge of the exhaust-direction grid (odd, so a face's axis is a cell
///   centre and the grid is mirror-symmetric in every axis plane), and the grid's cell count (6
///   faces).
inline constexpr std::size_t k_thruster_clearance_cells_per_edge = 13;
inline constexpr std::size_t k_thruster_clearance_cells =
    6 * k_thruster_clearance_cells_per_edge * k_thruster_clearance_cells_per_edge;
static_assert(k_thruster_clearance_cells_per_edge % 2 == 1);

/// \brief `clear[i]` bit `c` set: pod `i` of `suitThrusters(suit)` clears the body along cell
///   `c`'s representative direction (`thrusterClearanceCellRepresentative`,
///   animation/thruster_firing.hpp). `pods` is the suit's pod count; entries at or past `pods` have
///   no bit set.
/// \todo ISSUE 26-09-28-05 Jet flames pass through the suit own limbs and weapons
struct ThrusterClearance {
    std::array<std::bitset<k_thruster_clearance_cells>, k_max_thrusters> clear{};
    std::size_t pods = 0;
};

}  // namespace unbound
