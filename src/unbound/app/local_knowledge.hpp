#pragma once

#include <cstdint>

#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/visibility/knowledge.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/state/knowledge.hpp"

// The play frame's local-side knowledge: which side the local viewer gathers for and the tracker
// step over the published view, kept out of main.cpp.
namespace unbound::app {

/// \brief Steps `tracker` for the local side of `view` and returns its knowledge, or nullptr when
///   there is none.
/// \detail The side is nullopt during a replay (`view.replay_playback.active`), else
///   `knowledgeSideFor(view.local.has_body, local_agent_id, view.local.server_team)`; no side
///   returns nullptr and leaves `tracker` untouched. With a side: when
///   `tracker.due(view.world_tick, side)`, the world `previewWorld` builds from {tick =
///   view.world_tick, ego_has_body = view.local.has_body, ego = view.local.state, others,
///   deployables and flags of `view`} is passed to `tracker.update(world, map, side)` and its
///   result returned; otherwise the held knowledge
///   (`tracker.held()`) is returned without building a world. Same result as calling `update`
///   every frame.
/// \pre `view.others`, `view.deployables` and `view.flags` are non-null.
/// \todo ISSUE 26-10-21-04 Knowledge step spikes the main thread every 100 ms
[[nodiscard]] TeamKnowledge const* updateLocalKnowledge(visibility::KnowledgeTracker& tracker,
                                                        SessionView const& view, GameMap const& map,
                                                        std::uint64_t local_agent_id);

}  // namespace unbound::app
