/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <vector>

#include "src/unbound/shell/session_datums.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/round_knowledge.hpp"

// The play frame's knowledge of enemy rounds, deployables and explosions, stepped from the
// published view on the frame itself, so a blast is known while it is still drawn.
namespace unbound::app {

/// \brief What identifies an explosion from one view to the next: its `projectile_id` and
///   `position` together.
/// \detail One id can name two blasts (on a joiner a led blast and the server's, farther apart than
///   `k_led_explosion_match_mm`, unbound/client/remote_explosion_feed.hpp), so the id alone does
///   not. `spawn_timestamp` is no part of it: `RemoteExplosionFeed::presented` rewrites it from
///   call to call.
struct PassedExplosion {
    std::uint64_t projectile_id = 0;
    Vec3Point<ExactLength> position;
};

/// \brief Whether both fields are equal, `position` compared component-wise (`Vec3Point` has no
///   `operator==` of its own).
constexpr bool operator==(PassedExplosion const& a, PassedExplosion const& b) {
    return a.projectile_id == b.projectile_id && a.position.x == b.position.x &&
           a.position.y == b.position.y && a.position.z == b.position.z;
}

/// \brief What updateLocalRoundKnowledge keeps from frame to frame.
struct LocalRoundKnowledge {
    /// The last result; meaningful only while `held`.
    RoundKnowledge knowledge;
    bool held = false;
    /// SessionView::world_epoch of the last step.
    std::uint64_t world_epoch = 0;
    /// Every explosion of the last stepped view, one element each, in the view's order.
    std::vector<PassedExplosion> passed_explosions;
};

/// \brief This frame's knowledge of enemy rounds, deployables and explosions for `agents->side`,
///   stepped from the published view.
/// \pre `state` is non-null.
/// \pre `view.others`, `view.projectiles`, `view.explosions`, `view.deployables` and `view.flags`
///   are non-null; every agent's `spawn.suit_type` is valid.
/// \detail With `agents` null (no side, or a playback the caller masks): `*state` is unchanged and
///   the result is null, so knowledge gathered before the pause counts after it. Otherwise:
///   1. Start over (`state->held = false`, `passed_explosions` cleared) when `state->held` and
///      (`view.world_epoch != state->world_epoch` or `agents->side != state->knowledge.side`).
///      A new `round_epoch` or an earlier `world_tick` alone does not start over: a view older than
///      the last stepped one is stepped with `state->knowledge.updated_at` lowered to its tick.
///   2. world = previewWorld({tick = view.world_tick, ego_has_body = view.local.has_body, ego =
///      view.local.state, others, deployables and flags of `view`}) with `projectiles =
///      *view.projectiles`.
///   3. events: for each Explosion `e` of `*view.explosions` in order whose
///      `PassedExplosion{e.projectile_id, e.position}` is not in `passed_explosions`,
///      `ExplosionEvent{e.spawn_timestamp, e.owner, e.projectile_id, e.source_weapon,
///      e.position}`. Every `owner` and `projectile_id` value, 0 included, is an ordinary id.
///   4. `state->knowledge = visibility::stepRoundKnowledge(held ? state->knowledge :
///      RoundKnowledge{}, world, *agents, events)`; `held = true`; `world_epoch =
///      view.world_epoch`; `passed_explosions` = the `PassedExplosion` of every element of
///      `*view.explosions`, in order.
///
///   So an explosion is judged on the first call whose view holds it and not again while the
///   following views keep holding it (same `projectile_id` and `position`, whatever its other
///   fields); its entry stays as stepRoundKnowledge keeps an entry no event names. Entries are
///   keyed by `projectile_id` alone: of two new explosions with one id in one view the last in
///   view order gives the entry, and a later explosion with that id at another position is
///   judged and replaces the entry, while the earlier one, if still in the view, is not passed
///   again. A call repeated at the same `view.world_tick` steps again. An `agents` older than
///   `view.world_tick` (the knowledge worker's held knowledge) is used as it is.
///   Returns `&state->knowledge`, valid until the next call on `state`.
[[nodiscard]] RoundKnowledge const* updateLocalRoundKnowledge(LocalRoundKnowledge* state,
                                                              SessionView const& view,
                                                              TeamKnowledge const* agents);

}  // namespace unbound::app
