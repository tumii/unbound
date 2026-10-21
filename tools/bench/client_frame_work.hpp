#pragma once

#include <cstdint>

#include "src/unbound/app/ballistic_tilt.hpp"
#include "src/unbound/app/knowledge_worker.hpp"
#include "src/unbound/app/preview_overlays.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/profile/profile_data.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

namespace unbound::bench {

/// \brief The live client's per-tick CPU work for one viewer (what main.cpp runs each frame
///   besides input, shell, panels and drawing), with the caches and the knowledge worker main.cpp
///   keeps.
/// \detail Each `run` records four depth-0 scopes on the calling thread's current profile, in
///   this order: "main.ski_lock_face" skiLockFaceNear(ego, map, worldSolids(map,
///   world.deployables)); "main.knowledge", with side = *knowledgeSideFor(true, viewer_id,
///   ego.spawn.team_id): knowledge.collect(), then, when knowledge.wants(world.tick, side),
///   knowledge.submit(a copy of world, a non-owning pointer to map, side), then
///   knowledge.knowledgeFor(side, world.tick); "main.previews" previews.update(PreviewFrame{tick =
///   world.tick, map, constraint = effectiveConstraint(world), ego_has_body = true, ego, others =
///   world.agents without the ego in their order, deployables, flags, held, show_path = false,
///   presentation, knowledge = the knowledge just picked}, a default FrameScene, the palette
///   buildColorPalette(ColorSettings{}, ColorViewer{viewer_id, ego team})); "main.ballistic_tilt"
///   when !tilts.current(world.tick): tilts.update(world.tick, ego then others, map, constraint).
///   Without an installed profile the same work runs unrecorded.
///   "main.ballistic_tilt" is recorded on every run; the tilt update inside it runs only when the
///   cache is not current for `world.tick`. A knowledge step runs on the worker's own thread and
///   only when due, so its knowledge reaches the previews one run after the step was submitted. A
///   team for which knowledgeSideFor gives nullopt (a spectator team) leaves the worker untouched
///   and passes no knowledge. The worker's profile records with settings {"knowledge", no
///   retention limit, no warm-up, budget k_knowledge_period}.
class ClientFrameWork {
   public:
    /// \brief Starts the knowledge worker's thread.
    ClientFrameWork();

    /// \brief One frame for `viewer_id` in `world`; returns the frame's preview overlays (valid
    ///   until the next run).
    /// \pre `world.agents` holds an agent with agent_id `viewer_id`; every agent's suit_type is
    ///   valid and `live.slots.current < k_inventory_slot_count`; `presentation` may be null;
    ///   `map` stays alive until the next `settle` (or the destructor) returns.
    app::PreviewOverlays const& run(WorldState const& world, WorldPresentation const* presentation,
                                    std::uint64_t viewer_id, PlayerControls const& held,
                                    GameMap const& map);

    /// \brief Blocks until the knowledge worker has no step queued or running.
    void settle();

    /// \brief The knowledge worker `run` drives: its `held()` is the knowledge picked up by the
    ///   latest run whose team had a side (nullptr before a step was picked up) and its `steps()`
    ///   counts the stepKnowledge calls as of that pick-up.
    [[nodiscard]] app::KnowledgeWorker const& knowledge() const { return m_knowledge; }

    /// \brief Waits idle, then the knowledge worker's profile capture (thread "knowledge").
    [[nodiscard]] profile::ThreadCapture knowledgeCapture();

   private:
    app::KnowledgeWorker m_knowledge;
    app::PreviewOverlayCache m_previews;
    app::BallisticTiltCache m_tilts;
};

}  // namespace unbound::bench
