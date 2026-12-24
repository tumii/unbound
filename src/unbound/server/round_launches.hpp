/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

#include "src/unbound/net/game_events.hpp"
#include "unbound/state/projectile.hpp"

namespace unbound {

/// \brief The k_fire events of the rounds in flight, to send a round's end relative to its launch.
///   Not thread-safe.
class RoundLaunches {
   public:
    /// \brief One tick's `events` (as toNetEvents gives them) with from_launch set, and position
    ///   zeroed, on every k_despawn that launchOffset can shorten.
    /// \param rounds The world's projectiles after that tick.
    /// \detail Every k_fire is remembered by its id, a later one with the same id replacing it. A
    ///   k_despawn stays as it is when no k_fire with its id was seen, in this call or an earlier
    ///   one, when launchOffset gives nothing, or when the event before it is the k_explosion of
    ///   the same id. All other events, and the order, are unchanged. Afterwards every launch whose
    ///   id no element of `rounds` has is forgotten.
    ///
    ///   Call it once for every tick in order, also for ticks whose events nobody receives: the
    ///   fires of a tick left out are not remembered, and the ends of their rounds in later ticks
    ///   keep their absolute position.
    [[nodiscard]] std::vector<NetGameEvent> withLaunchOffsets(
        std::vector<NetGameEvent> events, std::span<ProjectileState const> rounds);

    /// \brief Forgets every launch.
    void clear();

    /// \brief How many launches are remembered.
    [[nodiscard]] std::size_t size() const;

   private:
    std::unordered_map<std::uint64_t, NetGameEvent> m_launches;
};

}  // namespace unbound
