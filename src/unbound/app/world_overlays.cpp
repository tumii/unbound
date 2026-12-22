/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/world_overlays.hpp"

#include <algorithm>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "src/unbound/app/overlay_geometry.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/preview/trajectory.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "unbound/kinematics/knowledge.hpp"

namespace unbound::app {
namespace {

/// \brief `geometry` as a drawn tube in `color`'s RGB at the tube alpha.
TrajectoryTube toTube(OverlayTubeGeometry const& geometry, RenderColor color) {
    return TrajectoryTube{geometry.centers_mm, geometry.radius_mm,
                          RenderColor{color.r, color.g, color.b, render::k_trajectory_tube_alpha}};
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

/// \brief The tracked agents' tubes, trimmed at each agent's body.
std::vector<OverlayTubeGeometry> buildTrackedTubes(WorldOverlayInputs const& inputs,
                                                   SolidSet solids, AgentPathCache* path_cache) {
    std::vector<OverlayTubeGeometry> tubes;
    for (PlayerState const& agent : inputs.world->agents) {
        if (!isTracked(*inputs.knowledge, agent)) continue;
        std::optional<OverlayTubeGeometry> tube =
            trimmedTubeGeometry(agent, agentPath(inputs, agent, solids, path_cache));
        if (tube.has_value()) tubes.push_back(std::move(*tube));
    }
    return tubes;
}

}  // namespace

WorldOverlayParts buildWorldOverlayParts(WorldOverlayInputs const& inputs,
                                         AgentPathCache* path_cache) {
    WorldOverlayParts parts;
    WorldState const& world = *inputs.world;
    parts.tick = world.tick;
    parts.agent_beams = agentBeamGeometry(world, *inputs.map, inputs.constraint,
                                          inputs.ego_has_body, inputs.ego_id, inputs.presentation);
    parts.turret_beams = turretBeamGeometry(world, *inputs.map);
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
                tubeGeometry(*lasered, agentPath(inputs, *lasered, solids, path_cache));
        }
        if (any_tracked) parts.tracked_tubes = buildTrackedTubes(inputs, solids, path_cache);
    }
    if (path_cache != nullptr) path_cache->prune();
    return parts;
}

PreviewOverlays assembleOverlays(PreviewOverlays const& frame_part, WorldOverlayParts const* parts,
                                 FrameScene const& scene, ColorPalette const& palette,
                                 bool watcher) {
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
        if (watcher && std::ranges::none_of(scene.agents, [&beam](RenderAgent const& agent) {
                return agent.state.spawn.agent_id == beam.owner_id;
            })) {
            continue;
        }
        RenderColor const color =
            sceneAgentColors(scene, palette, beam.owner_id, beam.team_id).player;
        out.agent_beams.push_back(MarkerBeam{beam.start_mm, beam.end_mm,
                                             RenderColor{color.r, color.g, color.b, 1.0f},
                                             beam.owner_id, beam.hit});
    }
    for (OverlayBeamGeometry const& beam : parts->turret_beams) {
        if (watcher &&
            std::ranges::none_of(scene.deployables, [&beam](DeployableState const& deployable) {
                return deployable.spawn.id == beam.deployable_id;
            })) {
            continue;
        }
        out.turret_beams.push_back(
            MarkerBeam{beam.start_mm, beam.end_mm,
                       markerBeamColor(beam.owner_id, beam.team_id, scene, palette)});
    }
    return out;
}

}  // namespace unbound::app
