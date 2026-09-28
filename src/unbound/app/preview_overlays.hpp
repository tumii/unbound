#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/physics/agent_input.hpp"
#include "src/unbound/physics/movement_constraint.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/world/map_data.hpp"

namespace unbound::app {

/// \brief What buildPreviewOverlays reads: the world and map to predict in, the ego, the held
///   controls and which previews are on.
struct PreviewOverlayInputs {
    WorldState const* world = nullptr;
    GameMap const* map = nullptr;
    MovementConstraint constraint;
    bool ego_has_body = false;
    PlayerState ego;
    /// The controls the ego (or, in the scene viewer, the predicted agent) holds this frame.
    PlayerControls held;
    /// The agent whose path the own-path tube shows: the ego in play, `--predict`'s agent in
    /// the scene viewer.
    std::optional<PlayerState> path_subject;
    bool show_path = false;
    bool laser_on = false;
    RenderColor effect_color;
};

/// \brief What the frame previews: tubes in draw order, the beam, and the lasered agent.
struct PreviewOverlays {
    std::vector<TrajectoryTube> tubes;
    std::optional<MarkerBeam> beam;
    /// The agent the laser ends on, if any (for the caller's cache key).
    std::optional<std::uint64_t> lasered_agent;
};

/// \brief What the frame previews.
/// \pre `world` and `map` are non-null.
/// \detail Tubes, in this order:
///   (1) when show_path and path_subject is set, predictTrajectory(*path_subject, held,
///   world->tick, *map, constraint, worldSolids(*map, world->deployables),
///   k_trajectory_preview_ticks, k_trajectory_sample_ticks);
///   (2) when laser_on, ego_has_body and castMarkerLaser(*world, *map, ego.agent_id,
///   eyePoint(ego), aimDirFromViewAngles(ego), k_marker_laser_range_mm) ends on an agent that
///   is in world->agents, that agent's predictTrajectory with inferHeldControls(agent), same
///   start tick, constraint, solids, ticks and sampling.
///   Every tube uses effect_color's RGB with alpha k_trajectory_tube_alpha, and its radius and
///   centres converted to mm doubles. `beam` is set exactly when laser_on and ego_has_body: from
///   markerLaserOrigin(ego, aimDirFromViewAngles(ego)) to the cast's `end` (mm doubles), in
///   effect_color's RGB at alpha 1. `lasered_agent` is the cast's agent id when tube (2) exists,
///   else empty. With laser_on false or no body: no beam, no second tube, lasered_agent empty.
///   A lasered agent equal to path_subject's id still gets its own tube.
[[nodiscard]] PreviewOverlays buildPreviewOverlays(PreviewOverlayInputs const& inputs);

}  // namespace unbound::app
