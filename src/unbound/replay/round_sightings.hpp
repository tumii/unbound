/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <unordered_map>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/world.hpp"

namespace unbound::replay {

/// \brief Where and when a round was first held by an observed world.
struct RoundSighting {
    TickPoint tick = tickFromNanos(0);
    Vec3Point<ExactLength> position;
};

/// \brief The first sightings of late rounds in a stream of worlds: rounds first held by a world
///   whose tick is after their `spawn_timestamp`. Not thread-safe.
/// \detail A round is "observed" the first time a world given to `observe` holds it with
///   d = world.tick - spawn.spawn_timestamp <= k_backfill_max_span_ticks * k_physics_tick_ns.
///   On that observation it gets a sighting {world.tick, live.position} exactly when d > 0. Later
///   observations never change or add a sighting for it. A world holding the round with a larger
///   d changes nothing (no observation, no sighting). Memory: the observed ids without sighting
///   are kept only while d is within the span; sightings are kept until `clear`.
class RoundSightings {
   public:
    /// \brief Observes every projectile of `world` by the rule above, in any tick order (a world
    ///   whose tick is earlier than a previous one is fine: its d is computed the same way).
    void observe(WorldState const& world);
    /// \brief The sighting of projectile `id`, or nullopt when it has none (never observed,
    ///   observed with d <= 0, or cleared).
    [[nodiscard]] std::optional<RoundSighting> find(std::uint64_t id) const;
    /// \brief Forgets every observation and sighting.
    void clear();

   private:
    std::unordered_map<std::uint64_t, RoundSighting> m_sightings;
    std::unordered_map<std::uint64_t, TickPoint> m_unsighted;
};

}  // namespace unbound::replay
