#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "src/unbound/render/tube_path.hpp"
#include "unbound/common/vec3.hpp"

// The stalk that takes a thruster orb's place on the CORE and DEEP suits: pure geometry from a pod
// pose. The stalk stays inside the orb's ball and its nozzle sits on the orb's outlet, so a flame
// starts where an orb's flame starts. World millimetres throughout.
namespace unbound::render {

/// \brief A stalk's radius (mm): 1.25 times the flame's base radius of 20 mm.
inline constexpr double k_thruster_stalk_radius_mm = 25.0;
/// \brief Pieces of a stalk's sampled path (engineering).
inline constexpr std::size_t k_thruster_stalk_samples = 6;
/// \brief Sleeves of a DEEP antenna (engineering).
inline constexpr std::size_t k_thruster_antenna_sleeves = 2;
/// \brief The most of a DEEP antenna's arc spacing a ring's half width may take: every band stays
///   at least 65% of the spacing clear of both path ends, so sleeve shows beside it on a folded
///   stalk (engineering).
inline constexpr double k_thruster_ring_max_spacing_share = 0.35;
/// \brief How far (mm) a CORE trunk's last ball stops short of touching the nozzle disc along the
///   path, so the disc shows on a straight or mildly bent trunk (engineering).
inline constexpr double k_thruster_tentacle_end_clearance_mm = 3.0;
/// \brief The nozzle bell's length (mm) (engineering).
inline constexpr double k_thruster_nozzle_length_mm = 12.0;
/// \brief The nozzle bell's mouth radius as a share of the stalk radius (engineering).
inline constexpr double k_thruster_nozzle_mouth_share = 1.2;

/// \brief A thruster stalk: its curve from the socket to the nozzle, the socket's and the nozzle's
///   centres (world mm), its unit exhaust axis and the stalk radius.
struct ThrusterStalk {
    CubicSpan curve;
    Vec3<double> socket_mm{};
    Vec3<double> nozzle_mm{};
    Vec3<double> axis{};
    double radius_mm = 0.0;
};

/// \brief The stalk that replaces an orb of radius `orb_radius_mm` centred at `center_mm`, whose
///   rest exhaust direction is `idle_axis` and current exhaust axis `axis`.
/// \pre `idle_axis` and `axis` unit; `orb_radius_mm > 0`; `0 <= outlet_depth_mm < orb_radius_mm`;
///   `radius_mm > 0`; every input finite.
/// \detail With `c = center_mm`, `r = orb_radius_mm`, `s = idle_axis`, `e = axis`, `z_o =
///   outlet_depth_mm` (the caller passes the orb's `thrusterPodOutlet(r)` depth along the axis,
///   render/suit_mesh.hpp): `socket_mm = c - r s`, `nozzle_mm = c + z_o e` (the orb's flame outlet
///   for that axis), `L = |nozzle_mm - socket_mm|`, `curve = (socket_mm, socket_mm + s L / 3,
///   nozzle_mm - e L / 3, nozzle_mm)`, `axis = e`, `radius_mm = radius_mm`. Consequences: every
///   control point, hence every point of the curve, lies within `r` of `c`; the curve leaves the
///   socket along `s` and arrives at the nozzle along `e`; with `e == s` the curve is the straight
///   segment from `c - r s` to `c + z_o s`; the nozzle moves continuously with `e` on the sphere of
///   radius `z_o` about `c`. Pure, deterministic.
[[nodiscard]] ThrusterStalk thrusterStalk(Vec3<double> const& center_mm,
                                          Vec3<double> const& idle_axis, Vec3<double> const& axis,
                                          double orb_radius_mm, double outlet_depth_mm,
                                          double radius_mm);

/// \brief `path` as a DEEP antenna: `telescopeTube(path, k_thruster_antenna_sleeves)` with every
///   ring's half width capped so bands never swallow the sleeves on a folded stalk.
/// \pre `path` as `sampleTube` makes it.
/// \detail With `L` the last sample's `arc_mm` and `N = k_thruster_antenna_sleeves`, each ring's
///   `half_width_mm` becomes `min(half_width_mm, k_thruster_ring_max_spacing_share L / N)`; every
///   other field is `telescopeTube`'s. So at any `L > 0` every band stays at least `(1 -
///   k_thruster_ring_max_spacing_share) L / N` of arc clear of both path ends. A path that
///   gives `telescopeTube` nothing gives an empty tube. The cap can undercut
///   `k_telescope_ring_min_half_width_mm`: it trades that legibility floor for sleeve visibility on
///   a strongly bent stalk. Pure, deterministic.
[[nodiscard]] TelescopeTube thrusterAntenna(std::span<TubeSample const> path);

/// \brief `path` cut short for a CORE trunk: a striped tube ends in a ball of the path's radius on
///   its last sample, which would cover the nozzle disc on the path's end at any bend. This
///   clears the disc at rest and in mild bends only: on a strongly bent stalk the disc is still
///   covered, by the neck from about 90 degrees between `idle_axis` and `axis` (half the disc at
///   90, its centre by 135) and by the socket ball past about 146 degrees, on either faction.
/// \pre `path` non-empty, as `sampleTube` makes it.
/// \detail With `L` the last sample's `arc_mm`, `R` its `radius_mm` and `A = L - R -
///   k_thruster_tentacle_end_clearance_mm`: `A <= 0` gives an empty path; otherwise every sample
///   with `arc_mm < A`, in order, then `tubeSampleAt(path, A)`. So the last ball's centre is `R +
///   k_thruster_tentacle_end_clearance_mm` of arc before the path's end. Pure, deterministic.
/// \todo ISSUE 26-11-02-07 Thruster stalks on a strong fold
[[nodiscard]] std::vector<TubeSample> thrusterTentaclePath(std::span<TubeSample const> path);

}  // namespace unbound::render
