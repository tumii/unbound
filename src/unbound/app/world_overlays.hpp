/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/app/agent_path_cache.hpp"
#include "src/unbound/app/preview_overlays.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

// The world's per-tick overlays (other agents' wrist beams, marker turret beams, tracked path
// tubes and the lasered agent's tube) as uncoloured geometry built off the frame thread, and
// their colouring and merge with the frame's own parts into PreviewOverlays.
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
};

/// \brief An uncoloured path tube of agent `agent_id` (team `team_id`): centres and radius in mm.
struct OverlayTubeGeometry {
    std::uint64_t agent_id = 0;
    std::uint8_t team_id = 0;
    std::vector<Vec3d> centers_mm;
    double radius_mm = 0.0;
};

/// \brief What `buildWorldOverlayParts` reads. Non-owning pointers.
struct WorldOverlayInputs {
    WorldState const* world = nullptr;
    GameMap const* map = nullptr;
    MovementConstraint constraint;
    bool ego_has_body = false;
    std::uint64_t ego_id = 0;
    /// The published presentation of `world`, or null for none (a default presentation per
    /// wrist laser start).
    WorldPresentation const* presentation = nullptr;
    /// The viewing side's knowledge, or null for none (no tracked tubes).
    TeamKnowledge const* knowledge = nullptr;
    /// The agent the frame's own beam ends on, if any.
    std::optional<std::uint64_t> lasered_agent;
};

/// \brief The world's overlays for one tick, uncoloured, plus the tilts the worker adds.
struct WorldOverlayParts {
    TickPoint tick = tickFromNanos(0);
    std::vector<OverlayBeamGeometry> agent_beams;
    std::vector<OverlayBeamGeometry> turret_beams;
    std::vector<OverlayTubeGeometry> tracked_tubes;
    std::optional<OverlayTubeGeometry> lasered_tube;
    std::vector<BallisticTilt> tilts;
};

/// \brief The world's overlays of `inputs`, without colour and without tilts (`tilts` empty).
/// \pre `world` and `map` non-null; every agent's `suit_type` valid and `slots.current <
///   k_inventory_slot_count`.
/// \detail `tick = world->tick`. With a null `path_cache` the geometry equals
///   `buildPreviewOverlays`' for the same world (with `ego` the agent `ego_id`, the same
///   presentation and knowledge):
///   - `agent_beams`: its `agent_beams` geometry (`start_mm`, `end_mm`) and `hit` (the cast's
///     `hit`), with `owner_id`/`team_id` the agent's. One per agent with `laserShown`, in
///     `world->agents` order, skipping the agent with `ego_id` when `ego_has_body` (a bodiless
///     viewer skips none).
///   - `turret_beams`: its `turret_beams` geometry, with `owner_id = spawn.owner` and `team_id =
///     spawn.team_id` and `hit` false, in `world->deployables` order: one per marker turret with
///     hitpoints > 0 and a `tracked_agent` (a dead turret or one without a target gives none).
///   - `tracked_tubes`: its tracked tubes, trimmed at the agent's body: with `p` the agent's
///     current capsule centre (feet plus half the suit height), the first centre is dropped when
///     the second is strictly nearer `p` (a reused path whose agent has moved past the middle
///     of its first segment; only the first segment is compared, as a path that loops back may
///     pass `p` again later), then from the first kept centre on every centre
///     closer to `p` than half the suit height plus the path radius is dropped until the first
///     that is not, and fewer than 2 remaining centres give no tube; in `world->agents` order,
///     `agent_id`/`team_id` the agent's. Empty with null `knowledge`. No agent is skipped here: the
///     lasered agent's tracked tube is dropped at assembly.
///   - `lasered_tube`: when `lasered_agent` names an agent of `world->agents`, that agent's
///     `predictTrajectory` with `inferHeldControls(agent, constraint)`, the same ticks, sampling
///     and solids as `buildPreviewOverlays`' tube (2), untrimmed, `agent_id`/`team_id` the
///     agent's. Otherwise (empty, or naming no agent of the world) empty.
///   With a non-null `path_cache`, every path of `lasered_tube` and `tracked_tubes` comes from
///   `path_cache->pathFor(agent, world->tick, predict)` (with `predict` the null-cache
///   prediction), and `path_cache->prune()` runs once at the end, also when no path was
///   requested. On a tick where every requested path is rebuilt the parts equal the null-cache
///   result; otherwise each tube is that agent's path from up to `k_agent_path_refresh_ticks - 1`
///   ticks earlier, the tracked one trimmed at the agent's current body. Pure with a null
///   `path_cache`; otherwise it changes only `*path_cache`.
[[nodiscard]] WorldOverlayParts buildWorldOverlayParts(WorldOverlayInputs const& inputs,
                                                       AgentPathCache* path_cache = nullptr);

/// \brief The frame's overlays: `frame_part` (from `PreviewOverlayCache::update`) completed with
///   `parts` (null: none yet), coloured for `scene` and `palette`.
/// \detail
///   - `beam`, `lasered_agent` and `grapple_aim`: from `frame_part`.
///   - `tubes`, in order: `frame_part.tubes` (the own path, when shown); then `parts->lasered_tube`
///     when it is set and its `agent_id == frame_part.lasered_agent` (so never with an empty
///     `frame_part.lasered_agent`), in `scene.ego_colors.effect`'s RGB at
///     `k_trajectory_tube_alpha`; then each `parts->tracked_tubes` entry whose agent is not
///     `frame_part.lasered_agent`, in `sceneAgentColors(scene, palette, agent_id,
///     team_id).effect`'s RGB at `k_trajectory_tube_alpha`.
///   - `agent_beams`: `frame_part.agent_beams` copied unchanged (their `hit` included), then each
///     `parts->agent_beams` entry, in
///     `sceneAgentColors(scene, palette, owner_id, team_id).player`'s RGB at alpha 1, with
///     `wrist_agent = owner_id` and `hit` = the entry's `hit`.
///   - `turret_beams`: `frame_part.turret_beams` copied unchanged (their `hit` included), then
///     each `parts->turret_beams` entry, in `markerBeamColor(owner_id, team_id, scene, palette)`;
///     the beams appended from `parts` have `wrist_agent` empty and `hit` false.
///   Tubes carry the geometry's centres and radius unchanged. With null `parts`: `frame_part`
///   unchanged. Pure.
[[nodiscard]] PreviewOverlays assembleOverlays(PreviewOverlays const& frame_part,
                                               WorldOverlayParts const* parts,
                                               FrameScene const& scene,
                                               ColorPalette const& palette);

}  // namespace unbound::app
