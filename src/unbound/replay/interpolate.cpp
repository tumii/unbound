#include "src/unbound/replay/interpolate.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <unordered_map>

#include "src/unbound/core/interp.hpp"
#include "src/unbound/core/units.hpp"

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
    out.body.position = lerpPoint(out.body.position, b.body.position, f);
    out.body.velocity = lerpVelocity(out.body.velocity, b.body.velocity, f);
    out.look.view_yaw = lerpYaw(out.look.view_yaw, b.look.view_yaw, f);
    out.look.view_pitch = lerpPitch(out.look.view_pitch, b.look.view_pitch, f);
    if (out.look.aim_target && b.look.aim_target) {
        out.look.aim_target = lerpPoint(*out.look.aim_target, *b.look.aim_target, f);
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
    for (PlayerState const& agent : b.agents) b_agents.emplace(agent.agent_id, &agent);
    for (PlayerState& agent : out.agents) {
        auto const found = b_agents.find(agent.agent_id);
        if (found != b_agents.end()) interpolateAgent(agent, *found->second, f);
    }
    std::unordered_map<std::uint64_t, ProjectileState const*> b_projectiles;
    for (ProjectileState const& projectile : b.projectiles) {
        b_projectiles.emplace(projectile.id, &projectile);
    }
    for (ProjectileState& projectile : out.projectiles) {
        auto const found = b_projectiles.find(projectile.id);
        if (found == b_projectiles.end()) continue;
        projectile.position = lerpPoint(projectile.position, found->second->position, f);
        projectile.velocity = lerpVelocity(projectile.velocity, found->second->velocity, f);
    }
    for (std::size_t i = 0; i < out.flags.size() && i < b.flags.size(); ++i) {
        FlagState& flag = out.flags[i];
        FlagState const& next = b.flags[i];
        if (flag.phase == FlagPhase::k_carried || next.phase == FlagPhase::k_carried) continue;
        flag.position = lerpPoint(flag.position, next.position, f);
    }
    return out;
}

}  // namespace unbound::replay
