/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/overlay_geometry.hpp"

#include <algorithm>
#include <iterator>

#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/physics/laser_ray.hpp"
#include "src/unbound/preview/marker_laser.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/marker.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"

namespace unbound::app {

Vec3d toRenderMm(Vec3<Length> const& v) {
    return Vec3d{v.x.numerical_value_in(mm), v.y.numerical_value_in(mm),
                 v.z.numerical_value_in(mm)};
}

OverlayTubeGeometry tubeGeometry(PlayerState const& agent, TrajectoryPreview const& path) {
    OverlayTubeGeometry tube;
    tube.agent_id = agent.spawn.agent_id;
    tube.team_id = agent.spawn.team_id;
    tube.centers_mm.reserve(path.centers.size());
    for (Vec3<Length> const& center : path.centers) tube.centers_mm.push_back(toRenderMm(center));
    tube.radius_mm = path.radius.numerical_value_in(mm);
    return tube;
}

std::optional<OverlayTubeGeometry> trimmedTubeGeometry(PlayerState const& agent,
                                                       TrajectoryPreview path) {
    Length const half_height = suit::describe(agent.spawn.suit_type).height * 0.5;
    Length const clearance = half_height + path.radius;
    Vec3<Length> const start = Vec3<Length>{agent.live.body.position.x, agent.live.body.position.y,
                                            agent.live.body.position.z} +
                               Vec3<Length>{0.0 * mm, 0.0 * mm, half_height};
    auto const nearest = magnitude(path.centers[1] - start) < magnitude(path.centers[0] - start)
                             ? std::next(path.centers.begin())
                             : path.centers.begin();
    auto const first_clear = std::find_if(nearest, path.centers.end(), [&](Vec3<Length> const& c) {
        return magnitude(c - start) >= clearance;
    });
    if (std::distance(first_clear, path.centers.end()) < 2) return std::nullopt;
    path.centers.erase(path.centers.begin(), first_clear);
    return tubeGeometry(agent, path);
}

std::vector<OverlayBeamGeometry> agentBeamGeometry(WorldState const& world, GameMap const& map,
                                                   MovementConstraint const& constraint,
                                                   bool ego_has_body, std::uint64_t ego_id,
                                                   WorldPresentation const* presentation) {
    std::vector<OverlayBeamGeometry> beams;
    for (PlayerState const& agent : world.agents) {
        if (ego_has_body && agent.spawn.agent_id == ego_id) continue;
        if (!laserShown(agent)) continue;
        MarkerLaserHit const hit =
            castMarkerLaser(world, map, agent.spawn.agent_id, eyePoint(agent),
                            aimDirFromViewAngles(agent), k_marker_laser_range_mm);
        AgentPresentation const agent_presentation =
            presentation != nullptr ? presentationOf(*presentation, agent.spawn.agent_id)
                                    : AgentPresentation{};
        beams.push_back(OverlayBeamGeometry{
            toRenderMm(wristLaserPoint(agent, weaponAimOf(agent, constraint.plane), world.tick,
                                       BodyMotion{}, agent_presentation)),
            toRenderMm(hit.end), agent.spawn.agent_id, agent.spawn.team_id, hit.hit});
    }
    return beams;
}

std::vector<OverlayBeamGeometry> turretBeamGeometry(WorldState const& world, GameMap const& map) {
    std::vector<OverlayBeamGeometry> beams;
    double const range_mm =
        extension<weapon::Marker>(weapon::WeaponType::k_marker)->range.numerical_value_in(mm);
    for (DeployableState const& turret : world.deployables) {
        if (turret.spawn.kind != DeployableKind::k_marker_turret || turret.live.hitpoints <= 0)
            continue;
        if (!turret.live.tracked_agent.has_value()) continue;
        Vec3<Length> const emitter = markerEmitterPoint(turret);
        LaserRayHit const hit =
            // ISSUE 26-09-28-00 Fix trajectory preview beam visibility, seams and test gaps
            castLaserRay(world.agents, map, std::nullopt, emitter, markerAimDirection(turret),
                         range_mm, k_marker_laser_solid_step_mm);
        beams.push_back(OverlayBeamGeometry{toRenderMm(emitter), toRenderMm(hit.end),
                                            turret.spawn.owner, turret.spawn.team_id, false,
                                            turret.spawn.id});
    }
    return beams;
}

}  // namespace unbound::app
