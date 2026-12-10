/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <map>
#include <vector>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/state/ended_round.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

/// \brief Remembers every round seen across consecutive stepped worlds and lists those that
///   ended within the trail retention window (`k_trail_history_retention_ns`). Not thread-safe;
///   one per producing thread.
/// \detail A round that spawns and ends within one tick lives in exactly
///   one stepped world and can fall between two rendered frames; the ledger sees every stepped
///   world, so the render side still learns where such a round left and where it ended.
class RoundLedger {
   public:
    /// \brief Records `world`'s projectiles (flag rounds, `projectileBody == k_flag`, excluded)
    ///   and moves every tracked id absent from `world` to the ended list with its last observed
    ///   position and tick; drops ended rounds whose `end_tick` is at least
    ///   `k_trail_history_retention_ns` older than `world.tick` (one kept exactly one tick short of
    ///   that age stays listed).
    /// \pre `world.tick` is not earlier than the previous call's (a reset world restarts with
    ///   `reset()`).
    /// \detail A tracked id's muzzle is the `spawn.origin` of the first state observed for it
    ///   (where it was fired from, whenever it is first observed, also when that state is already
    ///   `should_despawn`), its `spawn_tick` that state's `spawn_timestamp`, its `weapon` that
    ///   state's `weapon`, its `owner`/`owner_team` that state's `spawn.owner`/`spawn.owner_team`.
    ///   A round present and
    ///   `should_despawn` in one world ends on the next observation that lacks it, at that despawn
    ///   position and that world's tick. An id that reappears after ending is tracked afresh (its
    ///   muzzle is the new first observation's `spawn.origin`); its earlier ended entry stays
    ///   listed until it ages out. Rounds that end in the same observation are appended in
    ///   ascending id order.
    void observe(WorldState const& world);
    /// \brief Lists `round` as ended without it ever being observed (a remote round the
    ///   reconstructor removed before publishing it).
    /// \detail Inserted into ended() keeping ascending end_tick, after every listed round with the
    ///   same end_tick. The next observe() drops it by the usual retention rule; reset() forgets
    ///   it. An id already tracked or listed is still added (ids of unseen rounds are never
    ///   observed).
    void addEnded(EndedRound const& round);
    /// \brief Forgets everything, tracked and ended (map change, world reset, reconnect).
    void reset();
    /// \brief The ended rounds, oldest end first.
    [[nodiscard]] std::vector<EndedRound> const& ended() const { return m_ended; }
    /// \brief A counter that changes whenever ended() may have changed (a round ends or ages
    ///   out in observe(), addEnded(), reset()); equal values mean ended() is unchanged.
    [[nodiscard]] std::uint64_t endedVersion() const { return m_ended_version; }

   private:
    struct Tracked {
        weapon::WeaponType weapon = weapon::WeaponType::k_none;
        Vec3Point<ExactLength> muzzle;
        TickPoint spawn_tick = tickFromNanos(0);
        Vec3Point<ExactLength> last_position;
        TickPoint last_tick = tickFromNanos(0);
        std::uint64_t owner = 0;
        std::uint8_t owner_team = 0;
        /// The observe() call that last saw this round (m_observation at that call).
        std::uint64_t seen_in = 0;
    };

    std::map<std::uint64_t, Tracked> m_tracked;
    std::vector<EndedRound> m_ended;
    std::uint64_t m_observation = 0;
    std::uint64_t m_ended_version = 1;
};

}  // namespace unbound
