/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <vector>

#include "src/unbound/shell/session_datums.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/round_knowledge.hpp"

// The play frame's knowledge of enemy rounds, deployables and explosions, stepped from the
// published view on the frame itself, so a blast is known while it is still drawn.
namespace unbound::app {

/// \brief What updateLocalRoundKnowledge keeps from frame to frame.
struct LocalRoundKnowledge {
    /// The last result; meaningful only while `held`.
    RoundKnowledge knowledge;
    bool held = false;
    /// SessionView::round_epoch of the last step.
    std::uint64_t round_epoch = 0;
    /// The projectile_id of every explosion of the last stepped view, sorted ascending.
    std::vector<std::uint64_t> passed_explosions;
};

/// \brief This frame's knowledge of enemy rounds, deployables and explosions for `agents->side`,
///   stepped from the published view.
/// \pre `state` is non-null.
/// \pre `view.others`, `view.projectiles`, `view.explosions`, `view.deployables` and `view.flags`
///   are non-null; every agent's `spawn.suit_type` is valid.
/// \detail With `agents` null (the frame has no side): `*state` becomes `LocalRoundKnowledge{}`
///   and the result is null. Otherwise:
///   1. Start over (`state->held = false`, `passed_explosions` cleared) when `state->held` and
///      (`view.round_epoch != state->round_epoch`, `agents->side != state->knowledge.side` or
///      `view.world_tick < state->knowledge.updated_at`).
///   2. world = previewWorld({tick = view.world_tick, ego_has_body = view.local.has_body, ego =
///      view.local.state, others, deployables and flags of `view`}) with `projectiles =
///      *view.projectiles`.
///   3. events: for each Explosion `e` of `*view.explosions` in order whose `projectile_id` is
///      not in `passed_explosions`, `ExplosionEvent{e.spawn_timestamp, e.owner, e.projectile_id,
///      e.source_weapon, e.position}`. Every `owner` and `projectile_id` value, 0 included, is
///      an ordinary id.
///   4. `state->knowledge = visibility::stepRoundKnowledge(held ? state->knowledge :
///      RoundKnowledge{}, world, *agents, events)`; `held = true`; `round_epoch =
///      view.round_epoch`; `passed_explosions` = the sorted projectile ids of
///      `*view.explosions`.
///
///   So an explosion is judged on the first call whose view holds it and not again while the
///   following views keep holding its id; its entry stays as stepRoundKnowledge keeps an entry
///   no event names. A call repeated at the same `view.world_tick` steps again. An `agents` older
///   than `view.world_tick` (the knowledge worker's held knowledge) is used as it is.
///   Returns `&state->knowledge`, valid until the next call on `state`.
[[nodiscard]] RoundKnowledge const* updateLocalRoundKnowledge(LocalRoundKnowledge* state,
                                                              SessionView const& view,
                                                              TeamKnowledge const* agents);

}  // namespace unbound::app
