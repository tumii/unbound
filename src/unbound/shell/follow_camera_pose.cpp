/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/follow_camera_pose.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/camera_arm.hpp"
#include "src/unbound/render/view_cameras.hpp"
#include "src/unbound/render/view_tuning.hpp"
#include "src/unbound/world/layer_pair.hpp"
#include "unbound/common/interp.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"

namespace unbound::app {

CameraPose deathCamClearStart(GameMap const& map, CameraPose const& start, CameraPose const& top,
                              double max_terrain_mm) {
    Vec3d const a = start.position_mm;
    Vec3d const delta = top.position_mm - a;
    double const length_mm =
        std::sqrt((delta.x * delta.x) + (delta.y * delta.y) + (delta.z * delta.z));
    if (!(length_mm > 0.0)) return start;
    double const clearance = render::k_camera_arm_clearance_mm;
    double const step = render::k_camera_arm_step_mm;
    auto const at = [&](double t) { return a + (delta * (t / length_mm)); };
    auto const count = static_cast<std::int64_t>(std::ceil(length_mm / step));
    constexpr std::int64_t k_span = 32;
    std::optional<double> last_blocked;
    for (std::int64_t span_end = count; span_end >= 0 && !last_blocked.has_value();
         span_end -= k_span) {
        std::int64_t const span_begin = std::max<std::int64_t>(0, span_end - k_span + 1);
        Vec3d const p0 = at(std::min(static_cast<double>(span_begin) * step, length_mm));
        Vec3d const p1 = at(std::min(static_cast<double>(span_end) * step, length_mm));
        render3d::Vec3 const lo{std::min(p0.x, p1.x), std::min(p0.y, p1.y), std::min(p0.z, p1.z)};
        render3d::Vec3 const hi{std::max(p0.x, p1.x), std::max(p0.y, p1.y), std::max(p0.z, p1.z)};
        std::vector<render3d::CameraObstacle> const obstacles =
            render3d::cameraObstacles(map, lo, hi, clearance);
        if (obstacles.empty() && lo.z > max_terrain_mm + clearance) continue;
        for (std::int64_t k = span_end; k >= span_begin; --k) {
            double const t = std::min(static_cast<double>(k) * step, length_mm);
            Vec3d const p = at(t);
            if (!render3d::cameraPointClear(map, obstacles, render3d::Vec3{p.x, p.y, p.z},
                                            clearance)) {
                last_blocked = t;
                break;
            }
        }
    }
    if (!last_blocked.has_value()) return start;
    Vec3d const facing{std::cos(start.pitch_rad) * std::cos(start.yaw_rad),
                       std::cos(start.pitch_rad) * std::sin(start.yaw_rad),
                       std::sin(start.pitch_rad)};
    double t = std::min(*last_blocked + step, length_mm);
    while (t < length_mm) {
        Vec3d const q = at(t) + (facing * k_death_cam_view_clear_mm);
        render3d::Vec3 const q3{q.x, q.y, q.z};
        std::vector<render3d::CameraObstacle> const ahead =
            render3d::cameraObstacles(map, q3, q3, clearance);
        if (render3d::cameraPointClear(map, ahead, q3, clearance)) break;
        t = std::min(t + step, length_mm);
    }
    return CameraPose{at(t), start.yaw_rad, start.pitch_rad};
}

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
