/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/local_round_knowledge.hpp"

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

#include "src/unbound/app/preview_overlays.hpp"
#include "src/unbound/visibility/round_knowledge.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/world.hpp"

namespace unbound::app {

RoundKnowledge const* updateLocalRoundKnowledge(LocalRoundKnowledge* state, SessionView const& view,
                                                TeamKnowledge const* agents) {
    if (agents == nullptr) {
        *state = LocalRoundKnowledge{};
        return nullptr;
    }
    if (state->held &&
        (view.round_epoch != state->round_epoch || agents->side != state->knowledge.side ||
         view.world_tick < state->knowledge.updated_at)) {
        state->held = false;
        state->passed_explosions.clear();
    }

    PreviewFrame frame;
    frame.tick = view.world_tick;
    frame.ego_has_body = view.local.has_body;
    frame.ego = view.local.state;
    frame.others = view.others.get();
    frame.deployables = view.deployables.get();
    frame.flags = view.flags.get();
    WorldState world = previewWorld(frame);
    world.projectiles = *view.projectiles;

    std::vector<ExplosionEvent> events;
    std::vector<std::uint64_t> in_view;
    in_view.reserve(view.explosions->size());
    for (Explosion const& e : *view.explosions) {
        in_view.push_back(e.projectile_id);
        if (std::ranges::binary_search(state->passed_explosions, e.projectile_id)) continue;
        events.push_back(
            {e.spawn_timestamp, e.owner, e.projectile_id, e.source_weapon, e.position});
    }
    std::ranges::sort(in_view);

    state->knowledge = visibility::stepRoundKnowledge(
        state->held ? state->knowledge : RoundKnowledge{}, world, *agents, events);
    state->held = true;
    state->round_epoch = view.round_epoch;
    state->passed_explosions = std::move(in_view);
    return &state->knowledge;
}

}  // namespace unbound::app
