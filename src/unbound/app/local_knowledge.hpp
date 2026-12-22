/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <memory>
#include <optional>

#include "src/unbound/app/knowledge_worker.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/state/knowledge.hpp"

// The play frame's local-side knowledge: which side the local viewer gathers for and the knowledge
// worker's step over the published view, kept out of main.cpp.
namespace unbound::app {

/// \brief The local side's knowledge for this frame, stepped on `worker`.
/// \pre `view.others`, `view.deployables`, `view.flags` and `map` are non-null; `map` is the map
///   `view` plays on.
/// \detail A replay here is a replay file's playback (`view.replay_playback.active &&
///   !view.replay_playback.live`); a live playback (a kill-cam, a highlight or a bodiless
///   spectator's live view, `live` set) has no side whatever
///   `replay_pov_agent` is. The side: outside any playback (`!view.replay_playback.active`)
///   `shell::localSide(view, local_agent_id)` (a teamless player keeps its side without a body),
///   and `replay_pov_agent` is ignored; in a replay, when `replay_pov_agent` is set and an agent of
///   `view.others` has that `spawn.agent_id`, `knowledgeSideFor(true, *replay_pov_agent, <that
///   agent>.spawn.team_id)`, else nullopt (no POV agent, or an id no agent of `view.others` has).
///   No side:
///   returns nullptr and leaves `worker` untouched (no collect, no submit). With a side:
///   `worker.collect()`; when `worker.wants(view.world_tick, side)`, submits the world
///   `previewWorld` builds from {tick = view.world_tick, ego_has_body = view.local.has_body, ego =
///   view.local.state, others, deployables and flags of `view`} (built only then); returns
///   `&worker.knowledgeFor(side, view.world_tick)`, which is never null. Never blocks on a running
///   step. A caller that waits idle after every call sees, from the second call on, the knowledge
///   a `KnowledgeTracker` updated with the same worlds returned one call earlier.
[[nodiscard]] TeamKnowledge const* updateLocalKnowledge(
    KnowledgeWorker& worker, SessionView const& view, std::shared_ptr<GameMap const> const& map,
    std::uint64_t local_agent_id, std::optional<std::uint64_t> replay_pov_agent);

}  // namespace unbound::app
