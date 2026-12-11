/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/late_judge.hpp"

#include <algorithm>

#include "unbound/kinematics/tuning.hpp"

namespace unbound {

namespace {

/// \brief The entry with `spawn.agent_id == agent_id` in `agents`, or nullptr.
PlayerState const* findAgent(std::span<PlayerState const> agents, std::uint64_t agent_id) {
    auto const found = std::ranges::find(
        agents, agent_id, [](PlayerState const& agent) { return agent.spawn.agent_id; });
    return found == agents.end() ? nullptr : &*found;
}

}  // namespace

PlayerState const* frameAgent(std::span<LateJudgeFrame const> frames, TickPoint tick, TickPoint now,
                              std::uint64_t agent_id) {
    if (tick >= now) return nullptr;
    PlayerState const* entry = nullptr;
    for (LateJudgeFrame const& frame : frames) {
        if (frame.tick != tick) continue;
        entry = findAgent(frame.agents, agent_id);
        if (entry == nullptr) return nullptr;
        break;
    }
    if (entry == nullptr) return nullptr;
    for (LateJudgeFrame const& frame : frames) {
        if (frame.tick <= tick || frame.tick >= now) continue;
        if (findAgent(frame.agents, agent_id) == nullptr) return nullptr;
    }
    return entry;
}

PlayerState judgedAt(PlayerState const& live, PlayerState const& framed) {
    PlayerState judged = live;
    judged.live.body = framed.live.body;
    judged.live.look.view_yaw = framed.live.look.view_yaw;
    judged.live.look.view_pitch = framed.live.look.view_pitch;
    return judged;
}

Vec3<ExactSpeed> landJudged(PlayerState& live, PlayerState const& judged,
                            PlayerState const& framed) {
    AgentBody const body = live.live.body;
    auto const view_yaw = live.live.look.view_yaw;
    auto const view_pitch = live.live.look.view_pitch;
    Vec3<ExactSpeed> const change = judged.live.body.velocity - framed.live.body.velocity;
    live = judged;
    live.live.body = body;
    live.live.look.view_yaw = view_yaw;
    live.live.look.view_pitch = view_pitch;
    live.live.body.velocity = live.live.body.velocity + change;
    return change;
}

LateBackDate backDate(std::span<LateImpulse const> impulses, TickPoint now, bool started_supported,
                      PerSecondF64 ground_friction, Vec3<double> const& ground_normal) {
    LateBackDate result;
    std::int64_t lift_ticks = 0;
    Speed lift{};
    bool lifts = false;
    for (LateImpulse const& impulse : impulses) {
        if (impulse.tick >= now || impulse.velocity_delta.z <= Speed{}) continue;
        lifts = true;
        lift_ticks = std::max(lift_ticks, toNanos(now - impulse.tick) / k_physics_tick_ns);
        lift += impulse.velocity_delta.z;
    }
    auto const lag = static_cast<double>(lift_ticks);
    Speed const lag_gravity = k_gravity * k_physics_tick * lag;
    bool const stays_grounded = started_supported && (!lifts || lag_gravity >= lift);
    double const keep_per_tick =
        1.0 - (ground_friction * k_physics_tick).numerical_value_in(mp_units::one);
    bool const rubs = stays_grounded && ground_friction != PerSecondF64{};
    for (LateImpulse const& impulse : impulses) {
        if (impulse.tick >= now) continue;
        std::int64_t const lag_ticks = toNanos(now - impulse.tick) / k_physics_tick_ns;
        Vec3<Speed> const& dv = impulse.velocity_delta;
        if (!rubs) {
            result.displacement =
                result.displacement + dv * (k_physics_tick * static_cast<double>(lag_ticks));
            continue;
        }
        Vec3<Speed> const normal_part = ground_normal * dot(dv, ground_normal);
        Vec3<Speed> const tangential_part = dv - normal_part;
        double kept = 1.0;
        double kept_sum = 0.0;
        for (std::int64_t j = 1; j <= lag_ticks; ++j) {
            kept *= keep_per_tick;
            kept_sum += kept;
        }
        result.displacement = result.displacement +
                              normal_part * (k_physics_tick * static_cast<double>(lag_ticks)) +
                              tangential_part * (k_physics_tick * kept_sum);
        result.velocity_change = result.velocity_change - tangential_part * (1.0 - kept);
    }
    if (!started_supported || !lifts) return result;
    result.displacement.z -= k_gravity * k_physics_tick * k_physics_tick * lag * (lag + 1.0) / 2.0;
    result.velocity_change.z -= std::min<Speed>(lag_gravity, lift);
    return result;
}

}  // namespace unbound
