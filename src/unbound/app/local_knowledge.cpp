/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/local_knowledge.hpp"

#include <memory>
#include <optional>

#include "src/unbound/app/preview_overlays.hpp"
#include "unbound/kinematics/knowledge.hpp"
#include "unbound/state/world.hpp"

namespace unbound::app {

TeamKnowledge const* updateLocalKnowledge(KnowledgeWorker& worker, SessionView const& view,
                                          std::shared_ptr<GameMap const> const& map,
                                          std::uint64_t local_agent_id) {
    std::optional<KnowledgeSide> const side =
        view.replay_playback.active
            ? std::nullopt
            : knowledgeSideFor(view.local.has_body, local_agent_id, view.local.server_team);
    if (!side.has_value()) return nullptr;
    worker.collect();
    if (worker.wants(view.world_tick, *side)) {
        PreviewFrame frame;
        frame.tick = view.world_tick;
        frame.ego_has_body = view.local.has_body;
        frame.ego = view.local.state;
        frame.others = view.others.get();
        frame.deployables = view.deployables.get();
        frame.flags = view.flags.get();
        worker.submit(previewWorld(frame), map, *side);
    }
    return &worker.knowledgeFor(*side, view.world_tick);
}

}  // namespace unbound::app
