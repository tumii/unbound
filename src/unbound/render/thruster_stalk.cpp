#include "src/unbound/render/thruster_stalk.hpp"

#include <algorithm>

namespace unbound::render {

ThrusterStalk thrusterStalk(Vec3<double> const& center_mm, Vec3<double> const& idle_axis,
                            Vec3<double> const& axis, double orb_radius_mm, double outlet_depth_mm,
                            double radius_mm) {
    Vec3<double> const socket = center_mm - idle_axis * orb_radius_mm;
    Vec3<double> const nozzle = center_mm + axis * outlet_depth_mm;
    double const third = magnitude(nozzle - socket) / 3.0;
    return ThrusterStalk{.curve = {.control_mm = {socket, socket + idle_axis * third,
                                                  nozzle - axis * third, nozzle}},
                         .socket_mm = socket,
                         .nozzle_mm = nozzle,
                         .axis = axis,
                         .radius_mm = radius_mm};
}

TelescopeTube thrusterAntenna(std::span<TubeSample const> path) {
    TelescopeTube tube = telescopeTube(path, k_thruster_antenna_sleeves);
    for (TelescopeRing& ring : tube.rings) {
        ring.half_width_mm =
            std::min(ring.half_width_mm, k_thruster_ring_max_spacing_share * path.back().arc_mm /
                                             static_cast<double>(k_thruster_antenna_sleeves));
    }
    return tube;
}

std::vector<TubeSample> thrusterTentaclePath(std::span<TubeSample const> path) {
    TubeSample const& last = path.back();
    double const end_arc_mm = last.arc_mm - last.radius_mm - k_thruster_tentacle_end_clearance_mm;
    std::vector<TubeSample> trunk;
    if (end_arc_mm <= 0.0) return trunk;
    for (TubeSample const& sample : path) {
        if (sample.arc_mm >= end_arc_mm) break;
        trunk.push_back(sample);
    }
    trunk.push_back(tubeSampleAt(path, end_arc_mm));
    return trunk;
}

}  // namespace unbound::render
