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
    /// Whether the in-time impulses hold the author off its support at the produced tick: true
    /// only for a `started_supported` author whose modelled height `h` after the tick `now` is
    /// above `k_ground_epsilon_mm`; false for an airborne author or when no impulse counts.
    bool lifted_off = false;
};

/// \brief The displacement and velocity change that make one author's `impulses`, all applied
///   at the produced tick `now`, act as of their own ticks.
/// \detail `t = k_physics_tick`. Only impulses with `tick < now` count ("counted"); for each,
///   `L_i = (now - tick) / t` (whole ticks, rounded down) and `dv_i = velocity_delta`. No counted
///   impulse (empty, or every tick at or after `now`): both zero.
///   Not `started_supported` (an airborne author, on which gravity and drag act alike with and
///   without the impulses): `displacement = Σ dv_i * L_i * t`, `velocity_change = 0`, whatever the
///   stages.
///   `started_supported`: the result is the in-time contribution of the impulses minus the late
///   one. The in-time contribution is this model, run on a velocity `u` (starts zero), a travel
///   `d` (starts zero) and a height `h` above the support along `n` = `ground_normal` (a unit
///   vector; starts zero), once per tick τ from the earliest counted tick up to and including
///   `now`, in step()'s order: (1) when `h <= k_ground_epsilon_mm` (on the ground) the part of `u`
///   tangential to `n` is scaled by `r = 1 - ground_friction * t` (one tick of step()'s ground
///   friction; the normal part `n * dot(u, n)` is kept), else `u.z` loses `k_gravity * t`;
///   (2) every counted `k_in_step` impulse with tick τ is added to `u`; (3) `d += u * t` and the
///   height becomes `h' = max(0, round(h + dot(u, n) * t))` to whole mm (as step() stores the
///   feet); when the unrounded height is below 0 (the body meets the support) the normal part of
///   `u` is reflected at the agents' restitution, `u -= n * dot(u, n) * (1 +
///   k_impact_bounce_fraction)` (step()'s contact rule: the support stops the fall and bounces a
///   fraction of it back); `d` moves along `n` by `h'` minus the unrounded height, and `h = h'`;
///   (4) every counted `k_after_step` impulse with tick τ is added to `u`. The late
///   contribution: velocity `Σ dv_i` over every counted impulse, travel `D = Σ dv_i * t` over the
///   counted `k_in_step` ones (a `k_after_step` change at `now` has not moved the author yet),
///   less `n * dot(D, n)` when that is negative (the support holds the late author too). Result:
///   `displacement = d - D`, `velocity_change = u - Σ dv_i`. So a grounded level change decays
///   over the lag as step()'s friction decays it (a `k_after_step` one from the tick after its
///   own on), a change into the support is held by it and bounces off it at the restitution (a
///   large one, such as a blast at the author's feet, lifts it off), a lift keeps the ground's
///   friction until it starts a tick more than `k_ground_epsilon_mm` above the support, then falls
///   under gravity and lands (bouncing likewise), and gravity over a lift is counted once per
///   author. Stiction, the friction cap, the walk drive and drag are not modelled. The support
///   is a plane, so the whole-mm height matches step()'s stored feet exactly only on flat ground.
///   `lifted_off` is `h > k_ground_epsilon_mm` after the tick `now` (step()'s ground tolerance:
///   the in-time author does not stand on its support at `now`).
///   `ground_friction` is the author's ground friction rate (the caller passes zero for a skiing
///   or jetting author), `started_supported` the author's support at the start of the produced
///   tick (`prev.live.body.grounded` in stepWorld). `agent_id` is not read. Pure.
/// \pre Every element of `impulses` names the same author; `0 <= ground_friction * t < 1`.
/// \pre When `started_supported`, every counted impulse's `tick` lies on `now`'s tick grid
///   (`now - tick` a whole multiple of `t`): the model steps in whole ticks from the earliest
///   counted tick and adds an impulse only at its exact tick.
[[nodiscard]] LateBackDate backDate(std::span<LateImpulse const> impulses, TickPoint now,
                                    bool started_supported, PerSecondF64 ground_friction = {},
                                    Vec3<double> const& ground_normal = {0.0, 0.0, 1.0});

}  // namespace unbound
