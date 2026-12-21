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

namespace {

/// \brief The length of `v`.
double lengthMm(Vec3d const& v) { return std::sqrt(dot(v, v)); }

/// \brief The distance along a->b of the line's last sample (every step from a, b last) for
///   which `clear` fails, or nullopt when every sample is clear; samples are tested from b back.
template <typename Clear>
std::optional<double> lastBlockedOnLine(Vec3d const& a, Vec3d const& b, Clear const& clear) {
    Vec3d const delta = b - a;
    double const length_mm = lengthMm(delta);
    double const step = render::k_camera_arm_step_mm;
    if (!(length_mm > 0.0)) {
        if (clear(a)) return std::nullopt;
        return 0.0;
    }
    auto const count = static_cast<std::int64_t>(std::ceil(length_mm / step));
    for (std::int64_t k = count; k >= 0; --k) {
        double const t = std::min(static_cast<double>(k) * step, length_mm);
        if (!clear(a + (delta * (t / length_mm)))) return t;
    }
    return std::nullopt;
}

/// \brief The point of a->b at min(t + step, |b - a|), past the blocked sample at `t`.
Vec3d pastBlocked(Vec3d const& a, Vec3d const& b, double t) {
    Vec3d const delta = b - a;
    double const length_mm = lengthMm(delta);
    if (!(length_mm > 0.0)) return a;
    double const at = std::min(t + render::k_camera_arm_step_mm, length_mm);
    return a + (delta * (at / length_mm));
}

}  // namespace

ui::DeathCamRise deathCamRise(GameMap const& map, CameraPose const& start, CameraPose const& top,
                              double max_terrain_mm) {
    double const clearance = render::k_camera_arm_clearance_mm;
    double const step = render::k_camera_arm_step_mm;
    auto const clear = [&](Vec3d const& p) {
        return p.z > max_terrain_mm + clearance ||
               render3d::cameraTerrainClear(map, render3d::Vec3{p.x, p.y, p.z}, clearance);
    };
    Vec3d const& to = top.position_mm;
    CameraPose from = start;
    if (!clear(from.position_mm)) {
        std::optional<double> const t = lastBlockedOnLine(start.position_mm, to, clear);
        from.position_mm = pastBlocked(start.position_mm, to, t.value_or(0.0));
    }
    Vec3d const back = ui::deathCamDollyDirection(from);
    double reach = ui::k_death_cam_dolly_mm;
    for (double t = step;; t += step) {
        double const at = std::min(t, ui::k_death_cam_dolly_mm);
        if (!clear(from.position_mm + (back * at))) {
            reach = t - step;
            break;
        }
        if (at >= ui::k_death_cam_dolly_mm) break;
    }
    Vec3d const dolly_end = from.position_mm + (back * reach);
    std::optional<double> const straight_blocked = lastBlockedOnLine(dolly_end, to, clear);
    if (!straight_blocked.has_value()) {
        return ui::DeathCamRise{from, dolly_end, dolly_end, std::nullopt};
    }
    Vec3d const control{dolly_end.x, dolly_end.y, to.z};
    double const arc_mm = lengthMm(control - dolly_end) + lengthMm(to - control);
    std::int64_t const m =
        std::max<std::int64_t>(1, static_cast<std::int64_t>(std::ceil(arc_mm / step)));
    bool arc_clear = true;
    for (std::int64_t k = 0; k <= m && arc_clear; ++k) {
        double const u = static_cast<double>(k) / static_cast<double>(m);
        double const v = 1.0 - u;
        arc_clear = clear((dolly_end * (v * v)) + (control * (2.0 * u * v)) + (to * (u * u)));
    }
    if (arc_clear) return ui::DeathCamRise{from, dolly_end, dolly_end, control};
    return ui::DeathCamRise{from, dolly_end, pastBlocked(dolly_end, to, *straight_blocked),
                            std::nullopt};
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
