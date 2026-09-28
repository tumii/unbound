#include "src/unbound/app/preview_overlays.hpp"

#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/preview/marker_laser.hpp"
#include "src/unbound/preview/trajectory.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"

namespace unbound::app {
namespace {

/// \brief `v` as render mm doubles.
Vec3d toRenderMm(Vec3<Length> const& v) {
    return Vec3d{v.x.numerical_value_in(mm), v.y.numerical_value_in(mm),
                 v.z.numerical_value_in(mm)};
}

/// \brief `path` as a tube in `color`'s RGB at the tube alpha.
TrajectoryTube toTube(TrajectoryPreview const& path, RenderColor color) {
    TrajectoryTube tube;
    tube.centers_mm.reserve(path.centers.size());
    for (Vec3<Length> const& center : path.centers) tube.centers_mm.push_back(toRenderMm(center));
    tube.radius_mm = path.radius.numerical_value_in(mm);
    tube.color = RenderColor{color.r, color.g, color.b, render::k_trajectory_tube_alpha};
    return tube;
}

}  // namespace

PreviewOverlays buildPreviewOverlays(PreviewOverlayInputs const& inputs) {
    PreviewOverlays out;
    WorldState const& world = *inputs.world;
    GameMap const& map = *inputs.map;
    bool const want_laser = inputs.laser_on && inputs.ego_has_body;
    bool const want_path = inputs.show_path && inputs.path_subject.has_value();
    if (!want_laser && !want_path) return out;
    std::vector<StructurePrimitive> const solids = worldSolids(map, world.deployables);
    if (want_path) {
        out.tubes.push_back(toTube(
            predictTrajectory(*inputs.path_subject, inputs.held, world.tick, map, inputs.constraint,
                              solids, k_trajectory_preview_ticks, k_trajectory_sample_ticks),
            inputs.effect_color));
    }
    if (!want_laser) return out;
    Vec3<double> const aim_dir = aimDirFromViewAngles(inputs.ego);
    MarkerLaserHit const hit = castMarkerLaser(
        world, map, inputs.ego.agent_id, eyePoint(inputs.ego), aim_dir, k_marker_laser_range_mm);
    out.beam = MarkerBeam{
        toRenderMm(markerLaserOrigin(inputs.ego, aim_dir)), toRenderMm(hit.end),
        RenderColor{inputs.effect_color.r, inputs.effect_color.g, inputs.effect_color.b, 1.0f}};
    if (!hit.agent_id.has_value()) return out;
    for (PlayerState const& agent : world.agents) {
        if (agent.agent_id != *hit.agent_id) continue;
        out.tubes.push_back(toTube(
            predictTrajectory(agent, inferHeldControls(agent), world.tick, map, inputs.constraint,
                              solids, k_trajectory_preview_ticks, k_trajectory_sample_ticks),
            inputs.effect_color));
        out.lasered_agent = agent.agent_id;
        break;
    }
    return out;
}

}  // namespace unbound::app
