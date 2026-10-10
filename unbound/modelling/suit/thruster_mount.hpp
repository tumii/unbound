#pragma once

#include <array>

// Data leaf: the engineering sizes of the mesh-mode chest-and-pack fillet and the arm sockets. The
// model over this data (stalks, sockets, the chest-and-pack solid) is
// animation/thruster_mount.hpp.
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
///   (engineering knob): the root rests on the drawn yoke, and the cup's bottom lies inside the
///   drawn yoke or the integrated pack.
inline constexpr double k_socket_sink_mm = 2.0;

}  // namespace modelling
}  // namespace unbound
