/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/thruster_trunk.hpp"

#include <cstddef>
#include <span>
#include <vector>

#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/tube_layout.hpp"
#include "src/unbound/render/thruster_root.hpp"
#include "src/unbound/render/thruster_stalk.hpp"
#include "src/unbound/render/tube_path.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"

namespace unbound::render {
namespace {

/// \brief `p` as `(right, forward, up)` mm.
Vec3<double> mmOf(FrameOffsetMm const& p) {
    return {static_cast<double>(p.right.numerical_value_in(mm)),
            static_cast<double>(p.forward.numerical_value_in(mm)),
            static_cast<double>(p.up.numerical_value_in(mm))};
}

}  // namespace

std::vector<RestTrunk> restThrusterTrunks(suit::SuitType suit) {
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    std::span<ThrusterRoot const> const roots = thrusterRoots(suit);
    std::vector<RestTrunk> trunks;
    for (std::size_t i = 0; i < pods.size(); ++i) {
        ThrusterGeometry const& pod = pods[i];
        if (pod.role == ThrusterRole::k_heel_outer || pod.role == ThrusterRole::k_heel_inner) {
            continue;
        }
        ThrusterRoot const& root = roots[i];
        double const depth =
            k_pod_outlet_depth_share * static_cast<double>(pod.radius.numerical_value_in(mm));
        std::vector<CubicSpan> const spans{
            thrusterStalk(mmOf(root.point), root.tangent, mmOf(pod.center), k_thruster_idle_axis,
                          depth, k_thruster_stalk_radius_mm,
                          thrusterArrivalReachMm(root, k_thruster_idle_axis))
                .curve};
        trunks.push_back(
            {.pod = i,
             .samples = sampleTube(spans, k_thruster_stalk_samples, k_thruster_stalk_radius_mm,
                                   k_thruster_stalk_radius_mm)});
    }
    return trunks;
}

std::vector<TubeObstacleSphere> trunkObstacles(std::span<RestTrunk const> trunks) {
    std::vector<TubeObstacleSphere> spheres;
    for (RestTrunk const& trunk : trunks) {
        for (TubeSample const& sample : trunk.samples) {
            spheres.push_back({.center_mm = sample.center_mm, .radius_mm = sample.radius_mm});
        }
    }
    return spheres;
}

}  // namespace unbound::render
