#include "src/unbound/app/follow_camera_pose.hpp"

#include <algorithm>
#include <cmath>

#include "src/unbound/core/interp.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/view_cameras.hpp"
#include "unbound/common/suit/suits.hpp"

namespace unbound::app {

CameraPose followCameraPose(PlayerState const& agent, ui::FollowView view,
                            ui::FollowLook const& look, ThirdPersonRig const& rig,
                            double distance_scale, GameMap const& map, double agent_frac) {
    Vec3Point<ExactLength> const feet =
        lerpPoint(agent.body.prev_position, agent.body.position, agent_frac);
    render3d::Vec3 const anchor{static_cast<double>(toMillimeters(feet.x)),
                                static_cast<double>(toMillimeters(feet.y)),
                                static_cast<double>(toMillimeters(feet.z))};
    render3d::Camera3D camera;
    if (view == ui::FollowView::k_first) {
        render::updateFirstPersonCamera(&camera, anchor,
                                        render::firstPersonEyeHeightMm(agent.suit_type),
                                        look.yaw_rad, look.pitch_rad);
    } else {
        double const height_mm =
            toMillimetersF64(suit::describe(agent.suit_type).height) + rig.height_above_head_mm;
        render::updateThirdPersonCamera(&camera, anchor, look.yaw_rad, look.pitch_rad, 0.0,
                                        rig.distance_mm * distance_scale, height_mm, rig.side_mm,
                                        map);
    }
    return CameraPose{Vec3d{camera.position.x, camera.position.y, camera.position.z}, camera.yaw,
                      camera.pitch};
}

double maxTerrainHeightMm(GameMap const& map) {
    float highest_m = 0.0f;
    for (MapLayer const& layer : map.layers) {
        for (float const height_m : layer.heights_m) {
            if (!std::isnan(height_m)) highest_m = std::max(highest_m, height_m);
        }
    }
    return static_cast<double>(highest_m) * 1000.0;
}

}  // namespace unbound::app
