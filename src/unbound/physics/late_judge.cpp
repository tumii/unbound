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

LateBackDate backDate(std::span<LateImpulse const> impulses, TickPoint now,
                      bool started_supported) {
    LateBackDate result;
    std::int64_t lift_ticks = 0;
    Speed lift{};
    bool lifts = false;
    for (LateImpulse const& impulse : impulses) {
        if (impulse.tick >= now) continue;
        std::int64_t const lag_ticks = toNanos(now - impulse.tick) / k_physics_tick_ns;
        result.displacement =
            result.displacement +
            impulse.velocity_delta * (k_physics_tick * static_cast<double>(lag_ticks));
        if (impulse.velocity_delta.z > Speed{}) {
            lifts = true;
            lift_ticks = std::max(lift_ticks, lag_ticks);
            lift += impulse.velocity_delta.z;
        }
    }
    if (!started_supported || !lifts) return result;
    auto const lag = static_cast<double>(lift_ticks);
    result.displacement.z -= k_gravity * k_physics_tick * k_physics_tick * lag * (lag + 1.0) / 2.0;
    result.velocity_change.z = -std::min<Speed>(k_gravity * k_physics_tick * lag, lift);
    return result;
}

}  // namespace unbound
