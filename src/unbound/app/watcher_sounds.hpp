/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <map>

#include "src/unbound/audio/sound_knowledge.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/round_knowledge.hpp"

// What a team watcher (shell/watcher_filter.hpp) may hear, built each of its frames from the
// published view and its side's knowledge: the sounds of what it is shown.
namespace unbound::app {

/// \brief What watcherSounds keeps from frame to frame.
struct WatcherSoundState {
    KnowledgeSide side;
    TickPoint updated_at = tickFromNanos(0);
    /// Agents shown when they were last in the view, with the tick of that view.
    std::map<std::uint64_t, TickPoint> shown;
};

/// \brief What the team watcher of `agents.side` may hear in this frame.
/// \pre `state` non-null; `rounds.side == agents.side`; the view's shared vectors are non-null and
///   every agent's `spawn.suit_type` is valid.
/// \detail `active` is true. `*state` starts over when `agents.side` changed or `view.world_tick`
///   is earlier than `updated_at`.
///   - `agents`: `agents.side.agent_id`; every agent of `view.others` with
///     `shell::agentShownToWatcher(agents, agent)`; and every agent that is not in `view.others`,
///     was shown when it last was, and left less than `visibility::k_round_knowledge_retention`
///     before `view.world_tick` (counted from the last view that held it). An agent in
///     `view.others` that is not shown is never listed.
///   - `objects`: the id of every known entry of `rounds.rounds` and `rounds.explosions`, and
///     `deployableProjectileId(id, 0)` of every known entry of `rounds.deployables`.
///   - `spheres`: `visibility::detectionSpheres` of the world `previewWorld` builds from the view,
///     each with its `sparse_range` as `radius_mm`.
///   `agents` and `objects` are sorted without repeats.
[[nodiscard]] SoundKnowledge watcherSounds(WatcherSoundState* state, SessionView const& view,
                                           TeamKnowledge const& agents,
                                           RoundKnowledge const& rounds);

}  // namespace unbound::app
