#pragma once

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>

#include "unbound/modelling/suit/suit_geometry.hpp"

// Data leaf: the per-pod table of clear exhaust directions over a cube-face grid of directions
// (PLAN-plate-redesign-second-pass). Built by `buildThrusterClearance` and read by `thrusterAim`
// (animation/thruster_firing.hpp); named here so render can hold the tables without the rule.
namespace unbound {

/// \brief Cells per cube-face edge of the exhaust-direction grid (odd, so a face's axis is a cell
///   centre and the grid is mirror-symmetric in every axis plane), and the grid's cell count (6
///   faces).
inline constexpr std::size_t k_thruster_clearance_cells_per_edge = 13;
inline constexpr std::size_t k_thruster_clearance_cells =
    6 * k_thruster_clearance_cells_per_edge * k_thruster_clearance_cells_per_edge;
static_assert(k_thruster_clearance_cells_per_edge % 2 == 1);

/// \brief `ThrusterClearance::nearest`'s value for a pod with no clear cell at all.
inline constexpr std::uint16_t k_thruster_no_clear_cell =
    static_cast<std::uint16_t>(k_thruster_clearance_cells);

/// \brief Which exhaust directions each pod of one suit may fire along, by cell of
///   `thrusterClearanceCell` (animation/thruster_firing.hpp). `clear[i]` bit `c` set: pod `i` of
///   `suitThrusters(suit)` may fire along the directions of cell `c`. `nearest[i][c]`: the clear
///   cell of pod `i` closest to cell `c` (itself when `c` is clear), or `k_thruster_no_clear_cell`
///   when pod `i` has none. `pods` is the suit's pod count; entries at or past `pods` have no bit
///   set and every `nearest` value `k_thruster_no_clear_cell`.
struct ThrusterClearance {
    std::array<std::bitset<k_thruster_clearance_cells>, k_max_thrusters> clear{};
    std::array<std::array<std::uint16_t, k_thruster_clearance_cells>, k_max_thrusters> nearest{};
    std::size_t pods = 0;
};

}  // namespace unbound
