/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/late_judge.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

#include "src/unbound/physics/constants.hpp"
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

// ISSUE 26-12-11-65 a late round's frame lookups are linear in frames times agents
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
    std::optional<TickPoint> first;
    Vec3<Speed> applied{};
    Vec3<Length> late_travel{};
    for (LateImpulse const& impulse : impulses) {
        if (impulse.tick >= now) continue;
        first = first.has_value() ? std::min(*first, impulse.tick) : impulse.tick;
        applied = applied + impulse.velocity_delta;
        if (impulse.stage == LateImpulseStage::k_in_step) {
            late_travel = late_travel + impulse.velocity_delta * k_physics_tick;
        }
        if (!started_supported) {
            std::int64_t const lag_ticks = toNanos(now - impulse.tick) / k_physics_tick_ns;
            result.displacement =
                result.displacement +
                impulse.velocity_delta * (k_physics_tick * static_cast<double>(lag_ticks));
        }
    }
    if (!started_supported || !first.has_value()) return result;
    double const keep_per_tick =
        1.0 - (ground_friction * k_physics_tick).numerical_value_in(mp_units::one);
    Length const ground_tolerance = k_ground_epsilon_mm * mm;
    Vec3<Speed> velocity{};
    Vec3<Length> travel{};
    Length height{};
    /// \brief Adds every counted impulse of `stage` at `tick` to `velocity`.
    auto const add = [&](TickPoint tick, LateImpulseStage stage) {
        for (LateImpulse const& impulse : impulses) {
            if (impulse.tick == tick && impulse.stage == stage && impulse.tick < now) {
                velocity = velocity + impulse.velocity_delta;
            }
        }
    };
    for (TickPoint tick = *first; tick <= now; tick += k_physics_tick_ns * ns) {
        if (height <= ground_tolerance) {
            Vec3<Speed> const normal_part = ground_normal * dot(velocity, ground_normal);
            velocity = normal_part + (velocity - normal_part) * keep_per_tick;
        } else {
            velocity.z -= k_gravity * k_physics_tick;
        }
        add(tick, LateImpulseStage::k_in_step);
        travel = travel + velocity * k_physics_tick;
        Length const raw_height = height + dot(velocity, ground_normal) * k_physics_tick;
        Length const snapped =
            std::max<Length>(std::round(raw_height.numerical_value_in(mm)) * mm, Length{});
        if (raw_height < Length{}) {
            Speed const into_support = dot(velocity, ground_normal);
            velocity = velocity - ground_normal * (into_support * (1.0 + k_impact_bounce_fraction));
        }
        travel = travel + ground_normal * (snapped - raw_height);
        height = snapped;
        add(tick, LateImpulseStage::k_after_step);
    }
    Length const late_into_support = dot(late_travel, ground_normal);
    if (late_into_support < Length{}) {
        late_travel = late_travel - ground_normal * late_into_support;
    }
    result.displacement = travel - late_travel;
    result.velocity_change = velocity - applied;
    result.lifted_off = height > ground_tolerance;
    return result;
}

}  // namespace unbound
