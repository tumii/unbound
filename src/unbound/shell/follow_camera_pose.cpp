/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/follow_camera_pose.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/view_cameras.hpp"
#include "src/unbound/world/layer_pair.hpp"
#include "unbound/common/interp.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"

namespace unbound::app {

CameraPose followCameraPose(PlayerState const& agent, ui::FollowView view,
                            ui::FollowLook const& look, ThirdPersonRig const& rig,
                            double distance_scale, GameMap const& map, double agent_frac) {
    Vec3Point<ExactLength> const feet =
        lerpPoint(agent.live.body.prev_position, agent.live.body.position, agent_frac);
    render3d::Vec3 const anchor{static_cast<double>(toMillimeters(feet.x)),
                                static_cast<double>(toMillimeters(feet.y)),
                                static_cast<double>(toMillimeters(feet.z))};
    render3d::Camera3D camera;
    if (view == ui::FollowView::k_first) {
        render::updateFirstPersonCamera(&camera, anchor, agent.spawn.suit_type, look.yaw_rad,
                                        look.pitch_rad, map);
    } else {
        double const height_mm = toMillimetersF64(suit::describe(agent.spawn.suit_type).height) +
                                 rig.height_above_head_mm;
        render::updateThirdPersonCamera(&camera, anchor, look.yaw_rad, look.pitch_rad,
                                        rig.distance_mm * distance_scale, height_mm, rig.side_mm,
                                        map);
    }
    return CameraPose{Vec3d{camera.position.x, camera.position.y, camera.position.z}, camera.yaw,
                      camera.pitch};
}

double maxTerrainHeightMm(GameMap const& map) {
    float highest_m = 0.0f;
    for (std::size_t li = 0; li < map.layers.size(); ++li) {
        MapLayer const& layer = map.layers[li];
        std::optional<std::size_t> const pair_ceiling = boundedPairCeiling(map, li);
        for (std::size_t i = 0; i < layer.heights_m.size(); ++i) {
            float const height_m = layer.heights_m[i];
            if (std::isnan(height_m)) continue;
            if (pair_ceiling.has_value() && layer.grid_width > 0 &&
                !pairSampleInUse(map, *pair_ceiling,
                                 static_cast<std::uint32_t>(i % layer.grid_width),
                                 static_cast<std::uint32_t>(i / layer.grid_width))) {
                continue;
            }
            highest_m = std::max(highest_m, height_m);
        }
    }
    return static_cast<double>(highest_m) * 1000.0;
}

}  // namespace unbound::app
