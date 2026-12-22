/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/watcher_sounds.hpp"

#include <algorithm>
#include <cstdint>
#include <map>
#include <vector>

#include "src/unbound/app/preview_overlays.hpp"
#include "src/unbound/shell/watcher_filter.hpp"
#include "src/unbound/visibility/knowledge.hpp"
#include "src/unbound/visibility/round_knowledge.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/world.hpp"

namespace unbound::app {

namespace {

/// \brief Sorts `ids` and drops repeats.
void sortUnique(std::vector<std::uint64_t>* ids) {
    std::ranges::sort(*ids);
    auto const repeats = std::ranges::unique(*ids);
    ids->erase(repeats.begin(), repeats.end());
}

/// \brief Brings `*shown` to `view`: an agent in the view is held with the view's tick when it is
///   shown and forgotten when it is not; one that left is forgotten once
///   `visibility::k_round_knowledge_retention` has passed.
void updateShown(std::map<std::uint64_t, TickPoint>* shown, SessionView const& view,
                 TeamKnowledge const& agents) {
    for (PlayerState const& agent : *view.others) {
        if (shell::agentShownToWatcher(agents, agent)) {
            shown->insert_or_assign(agent.spawn.agent_id, view.world_tick);
        } else {
            shown->erase(agent.spawn.agent_id);
        }
    }
    std::erase_if(*shown, [&](auto const& entry) {
        return view.world_tick - entry.second >= visibility::k_round_knowledge_retention;
    });
}

/// \brief The ids of the known rounds, explosions and deployables of `rounds`, as
///   `SoundEvent::object_id` names them, sorted without repeats.
std::vector<std::uint64_t> knownObjects(RoundKnowledge const& rounds) {
    std::vector<std::uint64_t> ids;
    for (ObjectKnowledge const& round : rounds.rounds) {
        if (round.known) ids.push_back(round.id);
    }
    for (ObjectKnowledge const& explosion : rounds.explosions) {
        if (explosion.known) ids.push_back(explosion.id);
    }
    for (ObjectKnowledge const& deployable : rounds.deployables) {
        if (deployable.known) ids.push_back(deployableProjectileId(deployable.id, 0));
    }
    sortUnique(&ids);
    return ids;
}

/// \brief The side's detection spheres in the world of `view`.
std::vector<SoundSphere> soundSpheres(SessionView const& view, KnowledgeSide side) {
    PreviewFrame frame;
    frame.tick = view.world_tick;
    frame.ego_has_body = view.local.has_body;
    frame.ego = view.local.state;
    frame.others = view.others.get();
    frame.deployables = view.deployables.get();
    frame.flags = view.flags.get();
    std::vector<SoundSphere> spheres;
    for (visibility::PlacedSphere const& placed :
         visibility::detectionSpheres(previewWorld(frame), side)) {
        spheres.push_back({{placed.centre_mm.x, placed.centre_mm.y, placed.centre_mm.z},
                           placed.sphere.sparse_range.numerical_value_in(mm)});
    }
    return spheres;
}

}  // namespace

SoundKnowledge watcherSounds(WatcherSoundState* state, SessionView const& view,
                             TeamKnowledge const& agents, RoundKnowledge const& rounds) {
    if (state->side != agents.side || view.world_tick < state->updated_at) {
        *state = WatcherSoundState{};
    }
    state->side = agents.side;
    state->updated_at = view.world_tick;
    updateShown(&state->shown, view, agents);

    SoundKnowledge knowledge;
    knowledge.active = true;
    knowledge.agents.push_back(agents.side.agent_id);
    for (auto const& [agent_id, shown_at] : state->shown) knowledge.agents.push_back(agent_id);
    sortUnique(&knowledge.agents);
    knowledge.objects = knownObjects(rounds);
    knowledge.spheres = soundSpheres(view, agents.side);
    return knowledge;
}

}  // namespace unbound::app
