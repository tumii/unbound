#include "src/unbound/render/thruster_stalk.hpp"

#include <algorithm>

namespace unbound::render {

ThrusterStalk thrusterStalk(Vec3<double> const& root_mm, Vec3<double> const& root_tangent,
                            Vec3<double> const& center_mm, Vec3<double> const& axis,
                            double outlet_depth_mm, double radius_mm) {
    Vec3<double> const nozzle = center_mm + axis * outlet_depth_mm;
    double const span_mm = magnitude(nozzle - root_mm);
    double const handle = k_thruster_stiffness * span_mm;
    Vec3<double> arrival = axis;
    if (span_mm > 0.0) {
        Vec3<double> const chord = (nozzle - root_mm) / span_mm;
        double const along_chord = dot(axis, chord);
        if (along_chord < 0.0) {
            Vec3<double> const turned =
                axis - chord * (along_chord * (1.0 + k_thruster_arrival_lead));
            arrival = turned / magnitude(turned);
        }
    }
    return ThrusterStalk{.curve = {.control_mm = {root_mm, root_mm + root_tangent * handle,
                                                  nozzle - arrival * handle, nozzle}},
                         .root_mm = root_mm,
                         .nozzle_mm = nozzle,
                         .axis = axis,
                         .radius_mm = radius_mm};
}

CubicSpan thrusterDropSpan(Vec3<double> const& root_mm, Vec3<double> const& root_tangent,
                           Vec3<double> const& knee_mm, Vec3<double> const& knee_tangent) {
    double const handle = k_thruster_stiffness * magnitude(knee_mm - root_mm);
    return CubicSpan{.control_mm = {root_mm, root_mm + root_tangent * handle,
                                    knee_mm - knee_tangent * handle, knee_mm}};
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
