/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/preview/trajectory.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

// The uncoloured geometry of the world's overlays (other agents' wrist beams, marker turret beams
// and path tubes trimmed at the agent's body), shared by buildPreviewOverlays and
// buildWorldOverlayParts so both draw the same shapes.
namespace unbound::app {

/// \brief An uncoloured beam: from `start_mm` to `end_mm` (world mm); `owner_id`/`team_id` pick
///   its colour at assembly (the wrist agent for an agent beam, `spawn.owner`/`spawn.team_id` for
///   a turret beam).
struct OverlayBeamGeometry {
    Vec3d start_mm;
    Vec3d end_mm;
    std::uint64_t owner_id = 0;
    std::uint8_t team_id = 0;
    bool hit = false;  ///< the laser's MarkerLaserHit::hit (agent beams; false for turret beams)
    std::uint64_t deployable_id = 0;  ///< the turret's `spawn.id` (turret beams; 0 for agent beams)
};

/// \brief An uncoloured path tube of agent `agent_id` (team `team_id`): centres and radius in mm.
struct OverlayTubeGeometry {
    std::uint64_t agent_id = 0;
    std::uint8_t team_id = 0;
    std::vector<Vec3d> centers_mm;
    double radius_mm = 0.0;
};

/// \brief `v` in mm as render doubles. Pure.
[[nodiscard]] Vec3d toRenderMm(Vec3<Length> const& v);

/// \brief `path` of `agent` as tube geometry: `agent_id`/`team_id` the agent's, every centre and
///   the radius in mm doubles, centres in order. Pure.
[[nodiscard]] OverlayTubeGeometry tubeGeometry(PlayerState const& agent,
                                               TrajectoryPreview const& path);

/// \brief `path` of `agent` trimmed at the agent's body, or nullopt when too little is left.
/// \detail With `p` the agent's current capsule centre (`body.position` plus half the suit
///   height up), the first centre is dropped when the second is strictly nearer `p` (a reused path
///   whose agent has moved past the middle of its first segment; only the first segment is
///   compared, as a path that loops back may pass `p` again later). Then, from the first kept
///   centre on, every centre closer to `p` than half the suit height plus the path radius is
///   dropped until the first that is not. Fewer than 2 remaining centres give nullopt (e.g. a
///   standing agent); otherwise `tubeGeometry` of the remaining path. For a fresh path, whose
///   first centre is `p`, this drops exactly the leading centres closer than that clearance to
///   the first centre. Pure.
/// \pre `path.centers.size() >= 2`; `agent.spawn.suit_type` valid.
[[nodiscard]] std::optional<OverlayTubeGeometry> trimmedTubeGeometry(PlayerState const& agent,
                                                                     TrajectoryPreview path);

/// \brief The wrist laser beams of every agent of `world.agents` with `laserShown(agent)`, in
///   `world.agents` order, skipping the agent with `ego_id` when `ego_has_body` (a bodiless viewer
///   skips none).
/// \detail Each beam goes from `wristLaserPoint(agent, weaponAimOf(agent, constraint.plane),
///   world.tick, {}, its presentation)` (the agent's entry of `presentation` via `presentationOf`;
///   a default presentation when `presentation` is null) to `castMarkerLaser(world, map,
///   agent.spawn.agent_id, eyePoint(agent), aimDirFromViewAngles(agent),
///   k_marker_laser_range_mm).end`, in mm doubles, with `owner_id`/`team_id` the agent's and `hit`
///   the cast's `hit`. Pure.
/// \pre every agent's `slots.current < k_inventory_slot_count`.
/// \todo ISSUE 26-10-28-04 Overlay worker cost: no bench exercises path prediction
[[nodiscard]] std::vector<OverlayBeamGeometry> agentBeamGeometry(
    WorldState const& world, GameMap const& map, MovementConstraint const& constraint,
    bool ego_has_body, std::uint64_t ego_id, WorldPresentation const* presentation);

/// \brief The beams of every deployable of `world.deployables` with kind k_marker_turret,
///   hitpoints > 0 and a `tracked_agent`, in `world.deployables` order.
/// \detail Each beam goes from `markerEmitterPoint(d)` to `castLaserRay(world.agents, map,
///   nullopt, markerEmitterPoint(d), markerAimDirection(d), Marker::range,
///   k_marker_laser_solid_step_mm).end`, in mm doubles, with `owner_id = spawn.owner`, `team_id =
///   spawn.team_id`, `hit` false and `deployable_id = spawn.id`. Pure.
[[nodiscard]] std::vector<OverlayBeamGeometry> turretBeamGeometry(WorldState const& world,
                                                                  GameMap const& map);

}  // namespace unbound::app
