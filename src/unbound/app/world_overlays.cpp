/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/world_overlays.hpp"

#include <algorithm>
#include <iterator>
#include <span>
#include <utility>
#include <vector>

#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/laser_ray.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/preview/marker_laser.hpp"
#include "src/unbound/preview/trajectory.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/marker.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/kinematics/knowledge.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"

namespace unbound::app {
namespace {

/// \brief `v` as render mm doubles.
Vec3d toRenderMm(Vec3<Length> const& v) {
    return Vec3d{v.x.numerical_value_in(mm), v.y.numerical_value_in(mm),
                 v.z.numerical_value_in(mm)};
}

/// \brief `path` of `agent` as uncoloured tube geometry.
OverlayTubeGeometry toTubeGeometry(PlayerState const& agent, TrajectoryPreview const& path) {
    OverlayTubeGeometry tube;
    tube.agent_id = agent.spawn.agent_id;
    tube.team_id = agent.spawn.team_id;
    tube.centers_mm.reserve(path.centers.size());
    for (Vec3<Length> const& center : path.centers) tube.centers_mm.push_back(toRenderMm(center));
    tube.radius_mm = path.radius.numerical_value_in(mm);
    return tube;
}

/// \brief `geometry` as a drawn tube in `color`'s RGB at the tube alpha.
TrajectoryTube toTube(OverlayTubeGeometry const& geometry, RenderColor color) {
    return TrajectoryTube{geometry.centers_mm, geometry.radius_mm,
                          RenderColor{color.r, color.g, color.b, render::k_trajectory_tube_alpha}};
}

/// \brief The presentation of `agent_id` in `inputs.presentation`, a default one when null.
AgentPresentation presentationIn(WorldOverlayInputs const& inputs, std::uint64_t agent_id) {
    return inputs.presentation != nullptr ? presentationOf(*inputs.presentation, agent_id)
                                          : AgentPresentation{};
}

/// \brief `agent`'s 2 s predicted path with its inferred held controls.
TrajectoryPreview predictAgentPath(WorldOverlayInputs const& inputs, PlayerState const& agent,
                                   SolidSet solids) {
    return predictTrajectory(agent, inferHeldControls(agent, inputs.constraint), inputs.world->tick,
                             *inputs.map, inputs.constraint, solids, k_trajectory_preview_ticks,
                             k_trajectory_sample_ticks);
}

/// \brief `agent`'s predicted path: from `path_cache` when non-null, else predicted now.
TrajectoryPreview agentPath(WorldOverlayInputs const& inputs, PlayerState const& agent,
                            SolidSet solids, AgentPathCache* path_cache) {
    if (path_cache == nullptr) return predictAgentPath(inputs, agent, solids);
    return path_cache->pathFor(agent, inputs.world->tick,
                               [&] { return predictAgentPath(inputs, agent, solids); });
}

/// \brief Whether `knowledge` reads `agent` as tracked.
bool isTracked(TeamKnowledge const& knowledge, PlayerState const& agent) {
    std::optional<AgentInfo> const info = infoFor(knowledge, agent);
    return info.has_value() && info->tracked;
}

/// \brief The wrist beams of every agent with a shown laser but the embodied ego.
/// \todo ISSUE 26-10-28-04 Overlay worker cost: no bench exercises path prediction
std::vector<OverlayBeamGeometry> buildAgentBeams(WorldOverlayInputs const& inputs) {
    std::vector<OverlayBeamGeometry> beams;
    WorldState const& world = *inputs.world;
    for (PlayerState const& agent : world.agents) {
        if (inputs.ego_has_body && agent.spawn.agent_id == inputs.ego_id) continue;
        if (!laserShown(agent)) continue;
        MarkerLaserHit const hit =
            castMarkerLaser(world, *inputs.map, agent.spawn.agent_id, eyePoint(agent),
                            aimDirFromViewAngles(agent), k_marker_laser_range_mm);
        beams.push_back(OverlayBeamGeometry{
            toRenderMm(wristLaserPoint(agent, weaponAimOf(agent, inputs.constraint.plane),
                                       world.tick, BodyMotion{},
                                       presentationIn(inputs, agent.spawn.agent_id))),
            toRenderMm(hit.end), agent.spawn.agent_id, agent.spawn.team_id, hit.hit});
    }
    return beams;
}

/// \brief The beams of every live marker turret with a target.
std::vector<OverlayBeamGeometry> buildTurretBeams(WorldOverlayInputs const& inputs) {
    std::vector<OverlayBeamGeometry> beams;
    WorldState const& world = *inputs.world;
    double const range_mm =
        extension<weapon::Marker>(weapon::WeaponType::k_marker)->range.numerical_value_in(mm);
    for (DeployableState const& turret : world.deployables) {
        if (turret.spawn.kind != DeployableKind::k_marker_turret || turret.live.hitpoints <= 0)
            continue;
        if (!turret.live.tracked_agent.has_value()) continue;
        Vec3<Length> const emitter = markerEmitterPoint(turret);
        LaserRayHit const hit =
            // ISSUE 26-09-28-00 Fix trajectory preview beam visibility, seams and test gaps
            castLaserRay(world.agents, *inputs.map, std::nullopt, emitter,
                         markerAimDirection(turret), range_mm, k_marker_laser_solid_step_mm);
        beams.push_back(OverlayBeamGeometry{toRenderMm(emitter), toRenderMm(hit.end),
                                            turret.spawn.owner, turret.spawn.team_id});
    }
    return beams;
}

/// \brief The tracked agents' tubes, trimmed at each agent's body.
std::vector<OverlayTubeGeometry> buildTrackedTubes(WorldOverlayInputs const& inputs,
                                                   SolidSet solids, AgentPathCache* path_cache) {
    std::vector<OverlayTubeGeometry> tubes;
    for (PlayerState const& agent : inputs.world->agents) {
        if (!isTracked(*inputs.knowledge, agent)) continue;
        TrajectoryPreview path = agentPath(inputs, agent, solids, path_cache);
        Length const half_height = suit::describe(agent.spawn.suit_type).height * 0.5;
        Length const clearance = half_height + path.radius;
        Vec3<Length> const start =
            Vec3<Length>{agent.live.body.position.x, agent.live.body.position.y,
                         agent.live.body.position.z} +
            Vec3<Length>{0.0 * mm, 0.0 * mm, half_height};
        auto const nearest = magnitude(path.centers[1] - start) < magnitude(path.centers[0] - start)
                                 ? std::next(path.centers.begin())
                                 : path.centers.begin();
        auto const first_clear = std::find_if(
            nearest, path.centers.end(),
            [&](Vec3<Length> const& center) { return magnitude(center - start) >= clearance; });
        if (std::distance(first_clear, path.centers.end()) < 2) continue;
        path.centers.erase(path.centers.begin(), first_clear);
        tubes.push_back(toTubeGeometry(agent, path));
    }
    return tubes;
}

}  // namespace

// ISSUE 26-10-21-12 World overlay geometry exists twice
WorldOverlayParts buildWorldOverlayParts(WorldOverlayInputs const& inputs,
                                         AgentPathCache* path_cache) {
    WorldOverlayParts parts;
    WorldState const& world = *inputs.world;
    parts.tick = world.tick;
    parts.agent_beams = buildAgentBeams(inputs);
    parts.turret_beams = buildTurretBeams(inputs);
    auto const lasered = std::ranges::find_if(world.agents, [&inputs](PlayerState const& agent) {
        return inputs.lasered_agent.has_value() && agent.spawn.agent_id == *inputs.lasered_agent;
    });
    bool const any_tracked = inputs.knowledge != nullptr &&
                             std::ranges::any_of(world.agents, [&inputs](PlayerState const& agent) {
                                 return isTracked(*inputs.knowledge, agent);
                             });
    if (lasered != world.agents.end() || any_tracked) {
        std::vector<StructurePrimitive> const deployable_solids =
            deployableSolids(world.deployables);
        SolidSet const solids{*inputs.map, deployable_solids};
        if (lasered != world.agents.end()) {
            parts.lasered_tube =
                toTubeGeometry(*lasered, agentPath(inputs, *lasered, solids, path_cache));
        }
        if (any_tracked) parts.tracked_tubes = buildTrackedTubes(inputs, solids, path_cache);
    }
    if (path_cache != nullptr) path_cache->prune();
    return parts;
}

PreviewOverlays assembleOverlays(PreviewOverlays const& frame_part, WorldOverlayParts const* parts,
                                 FrameScene const& scene, ColorPalette const& palette) {
    PreviewOverlays out = frame_part;
    if (parts == nullptr) return out;
    std::optional<std::uint64_t> const lasered = frame_part.lasered_agent;
    if (parts->lasered_tube.has_value() && lasered.has_value() &&
        parts->lasered_tube->agent_id == *lasered) {
        out.tubes.push_back(toTube(*parts->lasered_tube, scene.ego_colors.effect));
    }
    for (OverlayTubeGeometry const& tube : parts->tracked_tubes) {
        if (lasered.has_value() && tube.agent_id == *lasered) continue;
        out.tubes.push_back(
            toTube(tube, sceneAgentColors(scene, palette, tube.agent_id, tube.team_id).effect));
    }
    for (OverlayBeamGeometry const& beam : parts->agent_beams) {
        RenderColor const color =
            sceneAgentColors(scene, palette, beam.owner_id, beam.team_id).player;
        out.agent_beams.push_back(MarkerBeam{beam.start_mm, beam.end_mm,
                                             RenderColor{color.r, color.g, color.b, 1.0f},
                                             beam.owner_id, beam.hit});
    }
    for (OverlayBeamGeometry const& beam : parts->turret_beams) {
        out.turret_beams.push_back(
            MarkerBeam{beam.start_mm, beam.end_mm,
                       markerBeamColor(beam.owner_id, beam.team_id, scene, palette)});
    }
    return out;
}

}  // namespace unbound::app
