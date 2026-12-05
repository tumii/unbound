/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/thruster_stalk.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <vector>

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

namespace {

/// \brief `thrusterRingClearArcMm` over any range `others` of sample ranges.
template <typename Others>
double ringClearArcMm(std::span<TubeSample const> path, Others const& others) {
    if (path.empty()) return 0.0;
    auto const clear = [&](TubeSample const& sample) {
        for (auto const& other : others) {
            for (TubeSample const& neighbour : other) {
                if (magnitude(sample.center_mm - neighbour.center_mm) <
                    k_thruster_ring_clearance_mm) {
                    return false;
                }
            }
        }
        return true;
    };
    double from = path.back().arc_mm;
    for (std::size_t i = path.size(); i-- > 0;) {
        if (!clear(path[i])) break;
        from = path[i].arc_mm;
    }
    return from;
}

}  // namespace

double thrusterRingClearArcMm(std::span<TubeSample const> path,
                              std::span<std::vector<TubeSample> const> others) {
    return ringClearArcMm(path, others);
}

double thrusterRingClearArcMm(std::span<TubeSample const> path,
                              std::span<std::span<TubeSample const> const> others) {
    return ringClearArcMm(path, others);
}

TelescopeTube thrusterAntennaFrom(std::span<TubeSample const> path, double from_arc_mm) {
    if (path.empty()) return {};
    if (from_arc_mm <= 0.0) return thrusterAntenna(path);
    if (from_arc_mm >= path.back().arc_mm) {
        TelescopeTube tube = thrusterAntenna(path);
        tube.rings.clear();
        return tube;
    }
    TubeSample start = tubeSampleAt(path, from_arc_mm);
    TelescopeTube tube;
    tube.sleeves.push_back({.start_mm = path.front().center_mm,
                            .end_mm = start.center_mm,
                            .start_radius_mm = path.front().radius_mm,
                            .end_radius_mm = start.radius_mm});
    start.arc_mm = 0.0;
    std::vector<TubeSample> rest{start};
    for (TubeSample const& sample : path) {
        if (sample.arc_mm <= from_arc_mm) continue;
        rest.push_back(sample);
        rest.back().arc_mm -= from_arc_mm;
    }
    TelescopeTube const past = thrusterAntenna(rest);
    tube.sleeves.insert(tube.sleeves.end(), past.sleeves.begin(), past.sleeves.end());
    tube.rings = past.rings;
    return tube;
}

Vec3<double> thrusterLeadDirection(Vec3<double> const& root_tangent, Vec3<double> const& up,
                                   Vec3<double> const& forward) {
    Vec3<double> const across = (root_tangent * -1.0) + (up * dot(root_tangent, up));
    double const length = magnitude(across);
    return length >= 1e-6 ? across / length : forward;
}

CubicSpan thrusterLeadIn(Vec3<double> const& root_mm, Vec3<double> const& root_tangent,
                         Vec3<double> const& lead_direction) {
    double const step = k_thruster_lead_in_mm / 3.0;
    Vec3<double> const start = root_mm + (lead_direction * k_thruster_lead_in_mm);
    return CubicSpan{.control_mm = {start, start - (lead_direction * step),
                                    root_mm - (root_tangent * step), root_mm}};
}

}  // namespace unbound::render
