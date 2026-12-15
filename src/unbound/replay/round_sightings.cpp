/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/round_sightings.hpp"

#include "src/unbound/replay/round_backfill.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound::replay {

namespace {

/// \brief The longest fire-to-sighting delay that counts as an observation, in ns.
constexpr std::int64_t k_span_ns = k_backfill_max_span_ticks * k_physics_tick_ns;

}  // namespace

void RoundSightings::observe(WorldState const& world) {
    std::int64_t const tick_ns = toNanos(world.tick);
    std::erase_if(m_unsighted,
                  [&](auto const& entry) { return tick_ns - toNanos(entry.second) > k_span_ns; });
    for (ProjectileState const& projectile : world.projectiles) {
        std::int64_t const d = tick_ns - toNanos(projectile.spawn.spawn_timestamp);
        if (d > k_span_ns) continue;
        std::uint64_t const id = projectile.spawn.id;
        if (m_sightings.contains(id) || m_unsighted.contains(id)) continue;
        if (d > 0) {
            m_sightings.emplace(id, RoundSighting{world.tick, projectile.live.position});
        } else {
            m_unsighted.emplace(id, projectile.spawn.spawn_timestamp);
        }
    }
}

std::optional<RoundSighting> RoundSightings::find(std::uint64_t id) const {
    auto const found = m_sightings.find(id);
    if (found == m_sightings.end()) return std::nullopt;
    return found->second;
}

void RoundSightings::clear() {
    m_sightings.clear();
    m_unsighted.clear();
}

}  // namespace unbound::replay
