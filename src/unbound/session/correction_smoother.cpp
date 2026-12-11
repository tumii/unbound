/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/correction_smoother.hpp"

#include <cmath>
#include <numbers>
#include <set>
#include <utility>

#include "unbound/common/angle.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/projectile.hpp"

namespace unbound {

std::optional<Vec3i> localAgentPositionMm(WorldState const& world, std::uint64_t id) {
    for (PlayerState const& agent : world.agents) {
        if (agent.spawn.agent_id != id) continue;
        if (agent.live.vitals.spawn_hold_remaining_ns > 0 * ns) return std::nullopt;
        return toRenderVec3i(agent.live.body.position);
    }
    return std::nullopt;
}

void CorrectionSmoother::onCorrection(Vec3i const& before_mm, Vec3i const& after_mm) {
    double const dx = static_cast<double>(before_mm.x - after_mm.x) + m_x;
    double const dy = static_cast<double>(before_mm.y - after_mm.y) + m_y;
    double const dz = static_cast<double>(before_mm.z - after_mm.z) + m_z;
    // Longer than any knock a correction carries: snap rather than slide across the map.
    if (dx * dx + dy * dy + dz * dz > k_snap_mm * k_snap_mm) {
        reset();
        return;
    }
    m_x = dx;
    m_y = dy;
    m_z = dz;
}

namespace {

/// \brief Rounds each axis of an unrounded mm offset to the nearest mm (std::llround).
Vec3i roundedMm(double x, double y, double z) {
    return Vec3i{static_cast<Millimeters>(std::llround(x)),
                 static_cast<Millimeters>(std::llround(y)),
                 static_cast<Millimeters>(std::llround(z))};
}

/// \brief Multiplies an unrounded mm offset by CorrectionSmoother::k_decay_per_tick and zeroes it
///   when it is then shorter than 1 mm.
void decayExact(double& x, double& y, double& z) {
    x *= CorrectionSmoother::k_decay_per_tick;
    y *= CorrectionSmoother::k_decay_per_tick;
    z *= CorrectionSmoother::k_decay_per_tick;
    if (x * x + y * y + z * z < 1.0) x = y = z = 0.0;
}

}  // namespace

RenderOffset CorrectionSmoother::advanceTick() {
    Vec3i const before = offsetMm();
    decayExact(m_x, m_y, m_z);
    return RenderOffset{.position_mm = offsetMm(), .prev_position_mm = before};
}

void CorrectionSmoother::reset() { m_x = m_y = m_z = 0.0; }

Vec3i CorrectionSmoother::offsetMm() const { return roundedMm(m_x, m_y, m_z); }

void OwnRoundOffsets::advanceTick(WorldState const& world, std::uint64_t owner,
                                  RenderOffset const& ego) {
    std::map<std::uint64_t, RenderOffset> offsets;
    std::map<std::uint64_t, Exact> exact;
    for (ProjectileState const& round : world.projectiles) {
        if (round.spawn.owner != owner) continue;
        std::uint64_t const id = round.spawn.id;
        auto const tracked = m_exact.find(id);
        if (tracked == m_exact.end()) {
            offsets[id] = ego;
            exact[id] = Exact{.x = static_cast<double>(ego.position_mm.x),
                              .y = static_cast<double>(ego.position_mm.y),
                              .z = static_cast<double>(ego.position_mm.z)};
            continue;
        }
        Exact e = tracked->second;
        decayExact(e.x, e.y, e.z);
        offsets[id] = RenderOffset{.position_mm = roundedMm(e.x, e.y, e.z),
                                   .prev_position_mm = m_offsets.at(id).position_mm};
        exact[id] = e;
    }
    m_offsets = std::move(offsets);
    m_exact = std::move(exact);
}

void OwnRoundOffsets::reset() {
    m_offsets.clear();
    m_exact.clear();
}

std::map<std::uint64_t, RenderOffset> const& OwnRoundOffsets::offsets() const { return m_offsets; }

std::map<std::uint64_t, Vec3i> agentPositionsMm(WorldState const& world) {
    std::map<std::uint64_t, Vec3i> positions;
    std::set<std::uint64_t> seen;
    for (PlayerState const& agent : world.agents) {
        if (!seen.insert(agent.spawn.agent_id).second) continue;
        if (agent.live.vitals.spawn_hold_remaining_ns > 0 * ns) continue;
        positions.emplace(agent.spawn.agent_id, toRenderVec3i(agent.live.body.position));
    }
    return positions;
}

void RemoteCorrections::onReconcile(std::map<std::uint64_t, Vec3i> const& before,
                                    std::map<std::uint64_t, Vec3i> const& after,
                                    std::uint64_t local_id) {
    std::map<std::uint64_t, Exact> exact;
    for (auto const& [id, b] : before) {
        if (id == local_id) continue;
        auto const a = after.find(id);
        if (a == after.end()) continue;
        Exact e{};
        if (auto const held = m_exact.find(id); held != m_exact.end()) e = held->second;
        e.x += static_cast<double>(b.x - a->second.x);
        e.y += static_cast<double>(b.y - a->second.y);
        e.z += static_cast<double>(b.z - a->second.z);
        if (e.x * e.x + e.y * e.y + e.z * e.z > k_snap_mm * k_snap_mm) continue;
        exact[id] = e;
    }
    m_exact = std::move(exact);
    std::erase_if(m_offsets, [this](auto const& entry) { return !m_exact.contains(entry.first); });
}

void RemoteCorrections::advanceTick() {
    std::map<std::uint64_t, RenderOffset> offsets;
    for (auto it = m_exact.begin(); it != m_exact.end();) {
        Exact& e = it->second;
        if (e.x == 0.0 && e.y == 0.0 && e.z == 0.0) {
            it = m_exact.erase(it);
            continue;
        }
        Vec3i const before = roundedMm(e.x, e.y, e.z);
        e.x *= k_decay_per_tick;
        e.y *= k_decay_per_tick;
        e.z *= k_decay_per_tick;
        if (e.x * e.x + e.y * e.y + e.z * e.z < 1.0) e.x = e.y = e.z = 0.0;
        offsets[it->first] =
            RenderOffset{.position_mm = roundedMm(e.x, e.y, e.z), .prev_position_mm = before};
        ++it;
    }
    m_offsets = std::move(offsets);
}

void RemoteCorrections::reset() {
    m_exact.clear();
    m_offsets.clear();
}

std::map<std::uint64_t, RenderOffset> const& RemoteCorrections::offsets() const {
    return m_offsets;
}

namespace {

/// \brief `radians` wrapped into (−π, π].
double wrappedAngle(double radians) {
    double const turn = 2.0 * std::numbers::pi;
    double w = std::fmod(radians, turn);
    if (w > std::numbers::pi) w -= turn;
    if (w <= -std::numbers::pi) w += turn;
    return w;
}

}  // namespace

void RemoteLookSmoother::advanceTick(WorldState const& world, std::uint64_t local_id) {
    double const alpha = 1.0 - std::exp(-static_cast<double>(k_physics_tick_ns) /
                                        static_cast<double>(k_time_constant_ns));
    std::map<std::uint64_t, Drawn> drawn;
    std::map<std::uint64_t, LookQuanta> looks;
    for (PlayerState const& agent : world.agents) {
        std::uint64_t const id = agent.spawn.agent_id;
        if (id == local_id || drawn.contains(id)) continue;
        LookQuanta const target_q{.yaw = agent.live.look.view_yaw,
                                  .pitch = agent.live.look.view_pitch};
        Drawn const target{.yaw = yawFromQuantum(target_q.yaw),
                           .pitch = pitchFromQuantum(target_q.pitch)};
        Drawn next = target;
        auto const old = m_drawn.find(id);
        if (old != m_drawn.end() && agent.live.vitals.spawn_hold_remaining_ns <= 0 * ns) {
            double const yaw_gap = wrappedAngle(target.yaw - old->second.yaw);
            double const pitch_gap = target.pitch - old->second.pitch;
            if (std::abs(yaw_gap) <= k_snap_rad && std::abs(pitch_gap) <= k_snap_rad) {
                next.yaw = wrappedAngle(old->second.yaw + yaw_gap * alpha);
                next.pitch = old->second.pitch + pitch_gap * alpha;
                if (yawToQuantum(next.yaw) == target_q.yaw &&
                    pitchToQuantum(next.pitch) == target_q.pitch) {
                    next = target;
                }
            }
        }
        drawn[id] = next;
        looks[id] = LookQuanta{.yaw = yawToQuantum(next.yaw), .pitch = pitchToQuantum(next.pitch)};
    }
    m_drawn = std::move(drawn);
    m_looks = std::move(looks);
}

void RemoteLookSmoother::reset() {
    m_drawn.clear();
    m_looks.clear();
}

std::map<std::uint64_t, LookQuanta> const& RemoteLookSmoother::looks() const { return m_looks; }

}  // namespace unbound
