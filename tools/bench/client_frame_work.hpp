#pragma once

#include <cstdint>

#include "src/unbound/app/ballistic_tilt.hpp"
#include "src/unbound/app/preview_overlays.hpp"
#include "src/unbound/visibility/knowledge.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

namespace unbound::bench {

/// \brief The live client's per-tick CPU work for one viewer (what main.cpp runs each frame
///   besides input, shell, panels and drawing), with the caches main.cpp keeps.
/// \detail Each `run` records four depth-0 scopes on the calling thread's current profile, in
///   this order: "main.ski_lock_face" skiLockFaceNear(ego, map, worldSolids(map,
///   world.deployables)); "main.knowledge" knowledge.update(world, map, *knowledgeSideFor(true,
///   viewer_id, ego.spawn.team_id)); "main.previews" previews.update(PreviewFrame{tick =
///   world.tick, map, constraint = effectiveConstraint(world), ego_has_body = true, ego, others =
///   world.agents without the ego in their order, deployables, flags, held, show_path = false,
///   presentation, knowledge = the knowledge just updated}, a default FrameScene, the palette
///   buildColorPalette(ColorSettings{}, ColorViewer{viewer_id, ego team})); "main.ballistic_tilt"
///   when !tilts.current(world.tick): tilts.update(world.tick, ego then others, map, constraint).
///   Without an installed profile the same work runs unrecorded.
///   "main.ballistic_tilt" is recorded on every run; the tilt update inside it runs only when the
///   cache is not current for `world.tick`. The knowledge tracker steps only when due
///   (KnowledgeTracker::update), so repeated runs at one tick leave the knowledge unchanged. A
///   team for which knowledgeSideFor gives nullopt (a spectator team) passes no knowledge.
class ClientFrameWork {
   public:
    /// \brief One frame for `viewer_id` in `world`; returns the frame's preview overlays (valid
    ///   until the next run).
    /// \pre `world.agents` holds an agent with agent_id `viewer_id`; every agent's suit_type is
    ///   valid and `live.slots.current < k_inventory_slot_count`; `presentation` may be null.
    app::PreviewOverlays const& run(WorldState const& world, WorldPresentation const* presentation,
                                    std::uint64_t viewer_id, PlayerControls const& held,
                                    GameMap const& map);

    /// \brief The knowledge tracker `run` steps: its `held()` is the knowledge of the latest run
    ///   whose team had a side (nullptr before any such run) -- a run whose team has no side leaves
    ///   the tracker untouched and passes no knowledge to the previews -- and its `steps()` counts
    ///   the stepKnowledge calls since construction.
    [[nodiscard]] visibility::KnowledgeTracker const& knowledge() const { return m_knowledge; }

   private:
    visibility::KnowledgeTracker m_knowledge;
    app::PreviewOverlayCache m_previews;
    app::BallisticTiltCache m_tilts;
};

}  // namespace unbound::bench
