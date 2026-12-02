/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>

// Data leaf: the engineering sizes of the mesh-mode chest-and-pack fillet, the arm sockets and the
// pack shell. The model over this data (stalks, sockets, the chest-and-pack solid) is
// animation/thruster_mount.hpp; the pack shell is animation/pack_shell.hpp.
namespace unbound {
inline namespace modelling {

/// \brief The fillet depth between the chest undersuit and the integrated pack as a share of the
///   chest's `drawnInflation` (engineering knob, within [1/2, 1]).
inline constexpr double k_pack_blend_share = 1.0;

/// \brief The arm socket's profile under an arm root, as shares of the arm's joint radius `j`:
///   circle `k` lies `k_socket_depth_share[k] * j` below the root with radius
///   `k_socket_radius_share[k] * j + k_socket_radius_extra_mm[k]` (bottom first).
inline constexpr std::array<double, 3> k_socket_depth_share{1.1, 0.65, 0.3};
inline constexpr std::array<double, 3> k_socket_radius_share{0.6, 0.85, 0.954};
inline constexpr std::array<double, 3> k_socket_radius_extra_mm{0.0, 0.0, 3.0};

/// \brief How far (mm) an arm socket's axis lies forward of its arm root, toward the body
///   (engineering knob): the root rests on the drawn yoke.
inline constexpr double k_socket_sink_mm = 2.0;

/// \brief The pack shell's wall (mm): cowl thickness over an orb's cavity, boss margin round a
///   socket cup, the overlap into neighbouring solids and the smooth-union width of the pack body
///   (animation/pack_shell.hpp). Engineering.
inline constexpr double k_pack_shell_mm = 8.0;

/// \brief The gap (mm) between a chest orb's ball and its cavity in the pack body. Engineering.
inline constexpr double k_pack_orb_gap_mm = 3.0;

/// \brief How much wider (mm) than the exhaust column (pack body) or the drawn flame (brackets)
///   every cut through the pack is. Engineering.
inline constexpr double k_pack_carve_extra_mm = 1.0;

/// \brief The clearance (mm) a shoulder bracket keeps from its orb's silhouette and from an arm
///   segment beside it. Engineering.
inline constexpr double k_pack_clear_mm = 5.0;

}  // namespace modelling
}  // namespace unbound
