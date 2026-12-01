/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/correction_smoother.hpp"

#include <cmath>

#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {

std::optional<Vec3i> localAgentPositionMm(WorldState const& world, std::uint64_t id) {
    for (PlayerState const& agent : world.agents) {
        if (agent.spawn.agent_id == id) return toRenderVec3i(agent.live.body.position);
    }
    return std::nullopt;
}

void CorrectionSmoother::onCorrection(Vec3i const& before_mm, Vec3i const& after_mm) {
    double const dx = static_cast<double>(before_mm.x - after_mm.x) + m_x;
    double const dy = static_cast<double>(before_mm.y - after_mm.y) + m_y;
    double const dz = static_cast<double>(before_mm.z - after_mm.z) + m_z;
    // A huge jump is a teleport (respawn/rejoin correction), not a
    // misprediction -- snap rather than sliding the ego across the map.
    if (dx * dx + dy * dy + dz * dz > k_snap_mm * k_snap_mm) {
        reset();
        return;
    }
    m_x = dx;
    m_y = dy;
    m_z = dz;
}

void CorrectionSmoother::decay() {
    m_x *= k_decay_per_tick;
    m_y *= k_decay_per_tick;
    m_z *= k_decay_per_tick;
    if (m_x * m_x + m_y * m_y + m_z * m_z < 1.0) reset();  // < 1mm: done
}

void CorrectionSmoother::reset() { m_x = m_y = m_z = 0.0; }

Vec3i CorrectionSmoother::offsetMm() const {
    return Vec3i{static_cast<Millimeters>(std::llround(m_x)),
                 static_cast<Millimeters>(std::llround(m_y)),
                 static_cast<Millimeters>(std::llround(m_z))};
}

}  // namespace unbound
