#include "src/unbound/app/local_knowledge.hpp"

#include <optional>

#include "src/unbound/app/preview_overlays.hpp"
#include "unbound/kinematics/knowledge.hpp"
#include "unbound/state/world.hpp"

namespace unbound::app {

TeamKnowledge const* updateLocalKnowledge(visibility::KnowledgeTracker& tracker,
                                          SessionView const& view, GameMap const& map,
                                          std::uint64_t local_agent_id) {
    std::optional<KnowledgeSide> const side =
        view.replay_playback.active
            ? std::nullopt
            : knowledgeSideFor(view.local.has_body, local_agent_id, view.local.server_team);
    if (!side.has_value()) return nullptr;
    if (!tracker.due(view.world_tick, *side)) return tracker.held();
    PreviewFrame frame;
    frame.tick = view.world_tick;
    frame.ego_has_body = view.local.has_body;
    frame.ego = view.local.state;
    frame.others = view.others.get();
    frame.deployables = view.deployables.get();
    frame.flags = view.flags.get();
    WorldState const world = previewWorld(frame);
    return &tracker.update(world, map, *side);
}

}  // namespace unbound::app
