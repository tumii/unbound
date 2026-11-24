#include "src/unbound/render/thruster_stalk.hpp"

#include <algorithm>
#include <span>

namespace unbound::render {

ThrusterStalk thrusterStalk(Vec3<double> const& root_mm, Vec3<double> const& root_tangent,
                            Vec3<double> const& center_mm, Vec3<double> const& axis,
                            double outlet_depth_mm, double radius_mm, double arrival_reach_max_mm) {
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
    return ThrusterStalk{
        .curve = {.control_mm = {root_mm, root_mm + root_tangent * handle,
                                 bell - arrival * std::min(handle, arrival_reach_max_mm), bell}},
        .root_mm = root_mm,
        .bell_mm = bell,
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

}  // namespace unbound::render
