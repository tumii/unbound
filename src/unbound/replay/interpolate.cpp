/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/interpolate.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <unordered_map>

#include "unbound/common/interp.hpp"
#include "unbound/common/units.hpp"

namespace unbound::replay {

namespace {

constexpr std::int64_t k_yaw_circle = 65536;

ExactSpeed lerpSpeed(ExactSpeed a, ExactSpeed b, double f) {
    double const a_raw = static_cast<double>(a.numerical_value_in(mm / s));
    double const b_raw = static_cast<double>(b.numerical_value_in(mm / s));
    return std::llround(a_raw + (b_raw - a_raw) * f) * (mm / s);
}

Vec3<ExactSpeed> lerpVelocity(Vec3<ExactSpeed> const& a, Vec3<ExactSpeed> const& b, double f) {
    return Vec3<ExactSpeed>{lerpSpeed(a.x, b.x, f), lerpSpeed(a.y, b.y, f), lerpSpeed(a.z, b.z, f)};
}

std::uint16_t lerpYaw(std::uint16_t a, std::uint16_t b, double f) {
    std::int64_t delta = static_cast<std::int64_t>(b) - static_cast<std::int64_t>(a);
    if (delta > k_yaw_circle / 2) delta -= k_yaw_circle;
    if (delta < -k_yaw_circle / 2) delta += k_yaw_circle;
    if (delta == -k_yaw_circle / 2) delta = k_yaw_circle / 2;
    std::int64_t const moved = std::llround(static_cast<double>(delta) * f);
    std::int64_t wrapped = (static_cast<std::int64_t>(a) + moved) % k_yaw_circle;
    if (wrapped < 0) wrapped += k_yaw_circle;
    return static_cast<std::uint16_t>(wrapped);
}

std::int16_t lerpPitch(std::int16_t a, std::int16_t b, double f) {
    double const a_raw = static_cast<double>(a);
    double const b_raw = static_cast<double>(b);
    return static_cast<std::int16_t>(std::llround(a_raw + (b_raw - a_raw) * f));
}

void interpolateAgent(PlayerState& out, PlayerState const& b, double f) {
    out.live.body.position = lerpPoint(out.live.body.position, b.live.body.position, f);
    out.live.body.velocity = lerpVelocity(out.live.body.velocity, b.live.body.velocity, f);
    out.live.look.view_yaw = lerpYaw(out.live.look.view_yaw, b.live.look.view_yaw, f);
    out.live.look.view_pitch = lerpPitch(out.live.look.view_pitch, b.live.look.view_pitch, f);
    if (out.live.look.aim_target && b.live.look.aim_target) {
        out.live.look.aim_target = lerpPoint(*out.live.look.aim_target, *b.live.look.aim_target, f);
    }
}

}  // namespace

WorldState interpolateWorld(WorldState const& a, WorldState const& b, double f) {
    if (f <= 0.0) return a;
    if (f >= 1.0) return b;
    WorldState out = a;
    if (b.tick > a.tick) {
        std::int64_t const span_ns = toNanos(b.tick) - toNanos(a.tick);
        out.tick = a.tick + std::llround(static_cast<double>(span_ns) * f) * ns;
    }
    std::unordered_map<std::uint64_t, PlayerState const*> b_agents;
    for (PlayerState const& agent : b.agents) b_agents.emplace(agent.spawn.agent_id, &agent);
    for (PlayerState& agent : out.agents) {
        auto const found = b_agents.find(agent.spawn.agent_id);
        if (found != b_agents.end()) interpolateAgent(agent, *found->second, f);
    }
    std::unordered_map<std::uint64_t, ProjectileState const*> b_projectiles;
    for (ProjectileState const& projectile : b.projectiles) {
        b_projectiles.emplace(projectile.spawn.id, &projectile);
    }
    for (ProjectileState& projectile : out.projectiles) {
        auto const found = b_projectiles.find(projectile.spawn.id);
        if (found == b_projectiles.end()) continue;
        projectile.live.position =
            lerpPoint(projectile.live.position, found->second->live.position, f);
        projectile.live.velocity =
            lerpVelocity(projectile.live.velocity, found->second->live.velocity, f);
    }
    for (std::size_t i = 0; i < out.flags.size() && i < b.flags.size(); ++i) {
        FlagState& flag = out.flags[i];
        FlagState const& next = b.flags[i];
        if (flag.live.phase == FlagPhase::k_carried || next.live.phase == FlagPhase::k_carried)
            continue;
        flag.live.position = lerpPoint(flag.live.position, next.live.position, f);
    }
    return out;
}

}  // namespace unbound::replay
