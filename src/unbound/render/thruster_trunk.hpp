/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "src/unbound/animation/tube_layout.hpp"
#include "src/unbound/render/tube_path.hpp"
#include "unbound/common/suit/suit_type.hpp"

// The rest thruster trunks as data for measurements outside the renderer: the trunk
// `thrusterRoots` composes, sampled, and as sphere obstacles for the tube measures. Read by the
// tube report and tests; the draw path keeps its own composition.
namespace unbound::render {

/// \brief One pod's rest trunk: the pod's index in `suitThrusters(suit)` and its samples.
struct RestTrunk {
    std::size_t pod;
    std::vector<TubeSample> samples;
};

/// \brief The rest trunk of every pod of `suit` but the heel pods (`k_heel_outer`,
///   `k_heel_inner`), in `suitThrusters` order.
/// \detail With `pod = suitThrusters(suit)[i]` and `root = thrusterRoots(suit)[i]`: `samples =
///   sampleTube({thrusterStalk(o(root.point), root.tangent, o(pod.center), k_thruster_idle_axis,
///   k_pod_outlet_depth_share * pod.radius, k_thruster_stalk_radius_mm,
///   thrusterArrivalReachMm(root, k_thruster_idle_axis)).curve}, k_thruster_stalk_samples,
///   k_thruster_stalk_radius_mm, k_thruster_stalk_radius_mm)`, `o` a `FrameOffsetMm` as `(right,
///   forward, up)` mm: the trunk at rest toward the idle axis to the rest orb centre, in the body
///   frame at rest (the frame of `TubeObstacleSphere`). CORE's lead-in inside the body and MERC's
///   stilts are not part of it. Thread safe, deterministic.
/// \pre `suit` valid.
[[nodiscard]] std::vector<RestTrunk> restThrusterTrunks(suit::SuitType suit);

/// \brief Every sample of `trunks` as a sphere (`center_mm`, `radius_mm`), trunk by trunk in
///   order. Pure.
[[nodiscard]] std::vector<TubeObstacleSphere> trunkObstacles(std::span<RestTrunk const> trunks);

}  // namespace unbound::render
