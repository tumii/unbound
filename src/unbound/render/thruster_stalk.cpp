#include "src/unbound/render/thruster_stalk.hpp"

#include <algorithm>

namespace unbound::render {

ThrusterStalk thrusterStalk(Vec3<double> const& root_mm, Vec3<double> const& root_tangent,
                            Vec3<double> const& center_mm, Vec3<double> const& axis,
                            double outlet_depth_mm, double radius_mm) {
    Vec3<double> const nozzle = center_mm + axis * outlet_depth_mm;
    Vec3<double> const bell = nozzle - axis * k_thruster_nozzle_length_mm;
    double const span_mm = magnitude(bell - root_mm);
    double const handle = k_thruster_stiffness * span_mm;
    Vec3<double> arrival = axis;
    if (span_mm > 0.0) {
        Vec3<double> const chord = (bell - root_mm) / span_mm;
        double const along_chord = dot(axis, chord);
        if (along_chord < 0.0) {
            Vec3<double> const turned =
                axis - chord * (along_chord * (1.0 + k_thruster_arrival_lead));
            arrival = turned / magnitude(turned);
        }
    }
    return ThrusterStalk{.curve = {.control_mm = {root_mm, root_mm + root_tangent * handle,
                                                  bell - arrival * handle, bell}},
                         .root_mm = root_mm,
                         .bell_mm = bell,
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

TelescopeTube thrusterKneeAntenna(std::span<TubeSample const> path, double knee_arc_mm) {
    if (path.empty()) return {};
    if (knee_arc_mm <= 0.0 || knee_arc_mm >= path.back().arc_mm) return thrusterAntenna(path);
    TubeSample knee = tubeSampleAt(path, knee_arc_mm);
    TelescopeTube tube;
    tube.sleeves.push_back({.start_mm = path.front().center_mm,
                            .end_mm = knee.center_mm,
                            .start_radius_mm = path.front().radius_mm,
                            .end_radius_mm = knee.radius_mm});
    knee.arc_mm = 0.0;
    std::vector<TubeSample> rest{knee};
    for (TubeSample const& sample : path) {
        if (sample.arc_mm <= knee_arc_mm) continue;
        rest.push_back(sample);
        rest.back().arc_mm -= knee_arc_mm;
    }
    TelescopeTube const lower = thrusterAntenna(rest);
    tube.sleeves.insert(tube.sleeves.end(), lower.sleeves.begin(), lower.sleeves.end());
    tube.rings = lower.rings;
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
