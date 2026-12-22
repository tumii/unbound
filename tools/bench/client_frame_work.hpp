/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/app/ballistic_tilt.hpp"
#include "src/unbound/app/knowledge_worker.hpp"
#include "src/unbound/app/overlays_worker.hpp"
#include "src/unbound/app/preview_overlays.hpp"
#include "src/unbound/render/debris.hpp"
#include "src/unbound/render/debris_worker.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/profile/profile_data.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

namespace unbound::bench {

/// \brief Whether and how `ClientFrameWork::run` mirrors the 3D renderer's death-debris update.
struct DebrisBenchOptions {
    /// Whether every run records the fifth scope "main.debris".
    bool enabled = false;
    /// World time in ms from which every agent except the viewer is left out of the suits.
    std::optional<std::int64_t> vanish_ms;
};

/// \brief The live client's per-tick CPU work for one viewer (what main.cpp runs each frame
///   besides input, shell, panels and drawing), with the cache and the knowledge and overlays
///   workers main.cpp keeps.
/// \detail Each `run` records four depth-0 scopes on the calling thread's current profile, in
///   this order: "main.ski_lock_face" skiLockFaceNear(ego, map, SolidSet{map,
///   deployableSolids(world.deployables)}); "main.knowledge", with side = *knowledgeSideFor(true,
///   viewer_id, ego.spawn.team_id): knowledge.collect(), then, when knowledge.wants(world.tick,
///   side), knowledge.submit(a copy of world, a non-owning pointer to map, side), then
///   knowledge.knowledgeFor(side, world.tick); "main.previews": frame_part =
///   previews.update(frame = PreviewFrame{tick = world.tick, map, constraint =
///   effectiveConstraint(world), ego_has_body = true, ego, others = world.agents without the ego
///   in their order, deployables, flags, held, show_path = false, presentation, knowledge = the
///   knowledge just picked}, a default FrameScene, the palette buildColorPalette(ColorSettings{},
///   ColorViewer{viewer_id, ego team})), then overlays.collect(), then, when
///   overlays.wants(world.tick), overlays.submit(previewWorld(frame), a non-owning pointer to map,
///   the constraint, true, viewer_id, a non-owning pointer to presentation, a copy of the picked
///   knowledge when there is one, frame_part.lasered_agent), and the returned overlays are
///   assembleOverlays(frame_part, overlays.held(), the same scene and palette, no watcher);
///   "main.ballistic_tilt": the tilts of overlays.held() (none while it is null) and
///   crosshairLaunchElevation of them for the viewer. With `debris.enabled`, a fifth scope
///   "main.debris": one DebrisSuit per agent of `world.agents` in order (left out: every agent
///   except the viewer once `debris.vanish_ms` is set and toNanos(world.tick) >= vanish_ms ms),
///   with aim = weaponAimOf(agent), motion = BodyMotion{}, presentation =
///   presentationOf(*presentation, id) (the default when `presentation` is null), colours player
///   {0.8, 0.8, 0.8, 1}, armour {0.4, 0.4, 0.4, 1}, effect {0.2, 0.6, 1.0, 1}; then
///   DebrisWorker::update(suits, world.explosions, toNanos(world.tick), 0) on a debris worker
///   over `map`, created by startDebrisWorker or else by the first such run, with settings
///   {"debris", no retention limit, no warm-up, budget k_main_frame_budget_ns}. Without an
///   installed profile the same work runs unrecorded. The knowledge step and the overlays job run
///   on their workers' own threads, so their results reach the previews one run after they were
///   submitted (`settle` between runs). A team for which knowledgeSideFor gives nullopt (a
///   spectator team) leaves the knowledge worker untouched and passes no knowledge. The knowledge
///   worker's profile records with settings {"knowledge", no retention limit, no warm-up, budget
///   k_knowledge_period}; the overlays worker's with
///   {"overlays", no retention limit, no warm-up, budget k_main_frame_budget_ns}.
class ClientFrameWork {
   public:
    /// \brief Starts the knowledge and overlays workers' threads; `debris` as in the class detail.
    explicit ClientFrameWork(DebrisBenchOptions debris = {});

    /// \brief One frame for `viewer_id` in `world`; returns the frame's preview overlays (valid
    ///   until the next run).
    /// \pre `world.agents` holds an agent with agent_id `viewer_id`; every agent's suit_type is
    ///   valid and `live.slots.current < k_inventory_slot_count`; `presentation` may be null;
    ///   `map` and `presentation` stay alive until the next `settle` (or the destructor)
    ///   returns; with `debris.enabled`, every run passes the same `map` and it outlives this
    ///   object.
    app::PreviewOverlays const& run(WorldState const& world, WorldPresentation const* presentation,
                                    std::uint64_t viewer_id, PlayerControls const& held,
                                    GameMap const& map);

    /// \brief With `debris.enabled` and no debris worker yet, starts the debris worker's thread
    ///   over `map` now instead of on the first run (a thread takes its creator's CPU affinity at
    ///   that moment); otherwise nothing.
    /// \pre `map` is the map every run passes and it outlives this object.
    void startDebrisWorker(GameMap const& map);

    /// \brief Blocks until no worker (knowledge, overlays, and debris once created) has a job
    ///   queued or running.
    void settle();

    /// \brief The knowledge worker `run` drives: its `held()` is the knowledge picked up by the
    ///   latest run whose team had a side (nullptr before a step was picked up) and its `steps()`
    ///   counts the stepKnowledge calls as of that pick-up.
    [[nodiscard]] app::KnowledgeWorker const& knowledge() const { return m_knowledge; }

    /// \brief Waits idle, then the knowledge worker's profile capture (thread "knowledge").
    [[nodiscard]] profile::ThreadCapture knowledgeCapture();

    /// \brief Waits idle, then the overlays worker's profile capture (thread "overlays").
    [[nodiscard]] profile::ThreadCapture overlaysCapture();

    /// \brief The debris pieces the latest run's DebrisWorker::update returned (empty before a
    ///   run with `debris.enabled`).
    [[nodiscard]] std::vector<render::DebrisPiece> const& debrisPieces() const {
        return m_debris_pieces;
    }

    /// \brief With `debris.enabled`: waits idle, then the debris worker's profile capture (thread
    ///   "debris", empty frames before its first job). Without: nullopt.
    [[nodiscard]] std::optional<profile::ThreadCapture> debrisCapture();

   private:
    DebrisBenchOptions m_debris_options;
    std::vector<render::DebrisPiece> m_debris_pieces;
    app::KnowledgeWorker m_knowledge;
    app::OverlaysWorker m_overlays;
    app::PreviewOverlayCache m_previews;
    app::PreviewOverlays m_assembled;
    app::MaxRangeElevationCache m_max_range;
    std::optional<render::DebrisWorker> m_debris_worker;
};

}  // namespace unbound::bench
