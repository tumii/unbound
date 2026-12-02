/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

/// \brief Which side of its bend axis a k_bend's cross-section lies on: +1 along u(phi), -1
///   along -u(phi).
/// \detail +1 for a corner (bend_radius_mm > 0, its section centred bend_radius_mm out along u).
///   For a bowl (bend_radius_mm == 0): +1 when sin(sweep_start_rad + sweep_rad / 2) >= 0 (the
///   section's angles within [0, pi], the u side), -1 otherwise (within [-pi, 0]). Pure.
/// \pre `bend.kind == StructureKind::k_bend`.
[[nodiscard]] double bendSectionSide(StructurePrimitive const& bend);

/// \brief The revolution angle and in-plane coordinate at which a world plan point meets a
///   k_bend's cross-section.
struct BendMeridian {
    double phi_rad = 0.0;   ///< Revolution angle of the meridian half-plane, in [0, 2*pi).
    double s_mm = 0.0;      ///< Cross-section local x of the point (along u(phi), from the
                            ///< centreline).
    double u_x = 1.0;       ///< World x of u(phi).
    double u_y = 0.0;       ///< World y of u(phi).
    bool in_range = false;  ///< phi_rad <= bend_rad: the half-plane carries the cross-section.
};

/// \brief Where world plan point (x_mm, y_mm) meets `bend`'s cross-section.
/// \detail With d the horizontal distance of the point from the bend axis (center_x, center_y)
///   and psi its angle from the yaw direction, counter-clockwise seen from +z, in [0, 2*pi): a
///   section on the u side (bendSectionSide +1) is met at phi = psi, s = d - bend_radius_mm; a
///   bowl section on the -u side at phi = psi + pi (wrapped into [0, 2*pi)), s = -d. A point on
///   the axis (d == 0) takes phi = 0 on either side (u(0) stands in for the radial direction). u =
///   (cos(yaw + phi), sin(yaw + phi)). in_range = phi <= bend_rad (inclusive). Pure.
/// \pre `bend.kind == StructureKind::k_bend`.
[[nodiscard]] BendMeridian bendMeridianAt(StructurePrimitive const& bend, double x_mm, double y_mm);

/// \brief Whether the cross-section's sweep end at angle `end_rad` (sweep_start_rad or
///   sweep_start_rad + sweep_rad) is a real face of `bend`.
/// \detail False only for a bowl (bend_radius_mm == 0) whose end radial lies on the bend axis
///   (|sin(end_rad)| < 1e-9): the revolution closes the section there, so that end has no cut,
///   no lip and no rim. True otherwise. Pure.
/// \pre `bend.kind == StructureKind::k_bend`.
[[nodiscard]] bool bendSweepEndFaced(StructurePrimitive const& bend, double end_rad);

}  // namespace unbound
