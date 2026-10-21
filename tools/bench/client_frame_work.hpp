#pragma once

#include <cstdint>

#include "src/unbound/app/knowledge_worker.hpp"
#include "src/unbound/app/overlays_worker.hpp"
#include "src/unbound/app/preview_overlays.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/profile/profile_data.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

namespace unbound::bench {

/// \brief The live client's per-tick CPU work for one viewer (what main.cpp runs each frame
///   besides input, shell, panels and drawing), with the cache and the knowledge and overlays
///   workers main.cpp keeps.
/// \detail Each `run` records four depth-0 scopes on the calling thread's current profile, in
///   this order: "main.ski_lock_face" skiLockFaceNear(ego, map, worldSolids(map,
///   world.deployables)); "main.knowledge", with side = *knowledgeSideFor(true, viewer_id,
///   ego.spawn.team_id): knowledge.collect(), then, when knowledge.wants(world.tick, side),
///   knowledge.submit(a copy of world, a non-owning pointer to map, side), then
///   knowledge.knowledgeFor(side, world.tick); "main.previews": frame_part =
///   previews.update(frame = PreviewFrame{tick = world.tick, map, constraint =
///   effectiveConstraint(world), ego_has_body = true, ego, others = world.agents without the ego
///   in their order, deployables, flags, held, show_path = false, presentation, knowledge = the
///   knowledge just picked}, a default FrameScene, the palette buildColorPalette(ColorSettings{},
///   ColorViewer{viewer_id, ego team})), then overlays.collect(), then, when
///   overlays.wants(world.tick), overlays.submit(previewWorld(frame), a non-owning pointer to map,
///   the constraint, true, viewer_id, a non-owning pointer to presentation, a copy of the picked
///   knowledge when there is one, frame_part.lasered_agent), and the returned overlays are
///   assembleOverlays(frame_part, overlays.held(), the same scene and palette);
///   "main.ballistic_tilt": the tilts of overlays.held() (none while it is null) and
///   crosshairLaunchElevation of them for the viewer. Without an installed profile the same work
///   runs unrecorded.
///   The knowledge step and the overlays job run on their workers' own threads, so their results
///   reach the previews one run after they were submitted (`settle` between runs). A team for
///   which knowledgeSideFor gives nullopt (a spectator team) leaves the knowledge worker untouched
///   and passes no knowledge. The knowledge worker's profile records with settings {"knowledge",
///   no retention limit, no warm-up, budget k_knowledge_period}; the overlays worker's with
///   {"overlays", no retention limit, no warm-up, budget k_main_frame_budget_ns}.
class ClientFrameWork {
   public:
    /// \brief Starts the knowledge and overlays workers' threads.
    ClientFrameWork();

    /// \brief One frame for `viewer_id` in `world`; returns the frame's preview overlays (valid
    ///   until the next run).
    /// \pre `world.agents` holds an agent with agent_id `viewer_id`; every agent's suit_type is
    ///   valid and `live.slots.current < k_inventory_slot_count`; `presentation` may be null;
    ///   `map` and `presentation` stay alive until the next `settle` (or the destructor)
    ///   returns.
    app::PreviewOverlays const& run(WorldState const& world, WorldPresentation const* presentation,
                                    std::uint64_t viewer_id, PlayerControls const& held,
                                    GameMap const& map);

    /// \brief Blocks until neither worker has a job queued or running.
    void settle();

    /// \brief The knowledge worker `run` drives: its `held()` is the knowledge picked up by the
    ///   latest run whose team had a side (nullptr before a step was picked up) and its `steps()`
    ///   counts the stepKnowledge calls as of that pick-up.
    [[nodiscard]] app::KnowledgeWorker const& knowledge() const { return m_knowledge; }

    /// \brief Waits idle, then the knowledge worker's profile capture (thread "knowledge").
    [[nodiscard]] profile::ThreadCapture knowledgeCapture();

    /// \brief Waits idle, then the overlays worker's profile capture (thread "overlays").
    [[nodiscard]] profile::ThreadCapture overlaysCapture();

   private:
    app::KnowledgeWorker m_knowledge;
    app::OverlaysWorker m_overlays;
    app::PreviewOverlayCache m_previews;
    app::PreviewOverlays m_assembled;
};

}  // namespace unbound::bench
