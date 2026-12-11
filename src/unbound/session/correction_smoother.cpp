/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/correction_smoother.hpp"

#include <cmath>
#include <utility>

#include "unbound/common/units.hpp"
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

}  // namespace unbound
