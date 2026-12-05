/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/pipe_bend.hpp"

#include <cmath>
#include <numbers>

namespace unbound {

double bendSectionSide(StructurePrimitive const& bend) {
    if (bend.bend_radius_mm > 0.0) return 1.0;
    return std::sin(bend.sweep_start_rad + 0.5 * bend.sweep_rad) >= 0.0 ? 1.0 : -1.0;
}

BendMeridian bendMeridianAt(StructurePrimitive const& bend, double x_mm, double y_mm) {
    constexpr double k_two_pi = 2.0 * std::numbers::pi;
    double const dx = x_mm - bend.center_x_mm;
    double const dy = y_mm - bend.center_y_mm;
    double const d = std::sqrt(dx * dx + dy * dy);
    double psi = d > 0.0 ? std::atan2(dy, dx) - bend.yaw_rad : 0.0;
    psi = std::fmod(psi, k_two_pi);
    if (psi < 0.0) psi += k_two_pi;
    bool const u_side = bendSectionSide(bend) > 0.0;
    BendMeridian m;
    m.phi_rad = u_side || d == 0.0 ? psi : std::fmod(psi + std::numbers::pi, k_two_pi);
    m.s_mm = u_side ? d - bend.bend_radius_mm : -d;
    m.u_x = std::cos(bend.yaw_rad + m.phi_rad);
    m.u_y = std::sin(bend.yaw_rad + m.phi_rad);
    m.in_range = m.phi_rad <= bend.bend_rad;
    return m;
}

bool bendSweepEndFaced(StructurePrimitive const& bend, double end_rad) {
    return bend.bend_radius_mm > 0.0 || std::abs(std::sin(end_rad)) >= 1e-9;
}

}  // namespace unbound
