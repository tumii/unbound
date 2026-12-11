/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <span>

#include "src/unbound/physics/late_action.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"

// The pure helpers stepWorld judges a late action with: which past entry judges an agent, the
// judged copy of an agent and how its changes land, and how a late author's impulses back-date.
namespace unbound {

/// \brief The entry of agent `agent_id` that judges it at the past tick `tick`, or nullptr.
/// \detail Only frames with a tick before `now` count. Returns a pointer into the agents of the
///   first counted frame whose tick is `tick`, at the entry with that `spawn.agent_id`, when
///   every counted frame with a tick after `tick` also holds an agent with that id. nullptr when
///   no counted frame has `tick`, when that frame lacks the id, or when a counted frame with a
///   later tick lacks it (the agent died or left and came back in between: its earlier life is
///   never judged). `tick >= now`: nullptr. Pure.
[[nodiscard]] PlayerState const* frameAgent(std::span<LateJudgeFrame const> frames, TickPoint tick,
                                            TickPoint now, std::uint64_t agent_id);

/// \brief `live` as judged at a past tick: a copy of `live` whose `live.body` (the whole
///   AgentBody) and `live.look.view_yaw`/`live.look.view_pitch` are `framed`'s. Every other
///   field (spawn, vitals, slots, arm, grapple, melee, the rest of the look) is `live`'s. Pure.
[[nodiscard]] PlayerState judgedAt(PlayerState const& live, PlayerState const& framed);

/// \brief Lands on `live` what a judgement did to `judged` (made by judgedAt(live, framed) and
///   then changed): `live` takes every field of `judged` except `live.body`,
///   `live.look.view_yaw` and `live.look.view_pitch`, which stay `live`'s, and
///   `live.body.velocity` gains `judged.live.body.velocity - framed.live.body.velocity`.
/// \return That velocity change (zero when the judgement changed no velocity).
/// \pre `judged.spawn.agent_id == live.spawn.agent_id == framed.spawn.agent_id`.
Vec3<ExactSpeed> landJudged(PlayerState& live, PlayerState const& judged,
                            PlayerState const& framed);

/// \brief What back-dating moves at the produced tick: a displacement of the author's feet and a
///   change of its velocity.
struct LateBackDate {
    /// How far the author's feet move, swept against solids by the caller.
    Vec3<Length> displacement{};
    /// What is added to the author's velocity, on top of the impulses themselves.
    Vec3<Speed> velocity_change{};
};

/// \brief The displacement and velocity change that make one author's `impulses`, all applied
///   at the produced tick `now`, act as of their own ticks.
/// \detail `t = k_physics_tick`. Only impulses with `tick < now` count; for each,
///   `L_i = (now - tick) / t` (whole ticks, rounded down) and `dv_i = velocity_delta`.
///   `displacement = Σ dv_i * L_i * t` and `velocity_change = 0`, except that when
///   `started_supported` and at least one counted impulse has `dv_i.z > 0` (a lift), the lag's
///   gravity is added once: with `L` the largest `L_i` and `Z` the sum of `dv_i.z` over the
///   lifting impulses, `displacement.z -= k_gravity * t * t * L * (L + 1) / 2` and
///   `velocity_change.z = -min(k_gravity * L * t, Z)`. No counted impulse (empty, or every tick
///   at or after `now`): both zero. `started_supported` is the author's support at the start of
///   the produced tick (`prev.live.body.grounded` in stepWorld). `agent_id` is not read.
///   Pure.
/// \pre Every element of `impulses` names the same author.
[[nodiscard]] LateBackDate backDate(std::span<LateImpulse const> impulses, TickPoint now,
                                    bool started_supported);

}  // namespace unbound
