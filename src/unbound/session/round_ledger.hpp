/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <map>
#include <span>
#include <vector>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/state/ended_round.hpp"
#include "unbound/state/events.hpp"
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
    /// \detail A tracked id's muzzle is the `prev_position` of the first state observed for it,
    ///   its `spawn_tick` that state's `spawn_timestamp`, its `weapon` that state's `weapon`,
    ///   its `owner`/`owner_team` that state's `spawn.owner`/`spawn.owner_team`. A
    ///   beam-kind round's (isBeamProjectile of its body) muzzle is instead its fire origin: the
    ///   `position` of the `fires` entry with its id when there is one, else
    ///   `beamFireOrigin(prev_position, velocity, spawn_timestamp, world.tick)` of that first
    ///   state. The second is exact for a round first observed at age 0 and for a round published
    ///   by RemoteProjectileReconstructor (also when first observed later than its spawn tick, a
    ///   remote round reconstructed late). For a round stepWorld spawned late (fired at a tick
    ///   earlier than the one it first appears in) and observed without its fire, it is within
    ///   (n + 1) / 2 mm per axis of the origin while that first state flies (n its age in whole
    ///   ticks), and is not the origin when that first state is already `should_despawn` (the
    ///   round hit during its catch-up; the result then lies up to n ticks of flight behind the
    ///   origin); passing that step's fires gives the origin in both cases. Any other round first
    ///   observed later than its spawn tick keeps
    ///   the `prev_position` of that first observation as its muzzle. A round present and
    ///   `should_despawn` in one world ends on the next observation that lacks it, at that despawn
    ///   position and that world's tick. An id that reappears after ending is tracked afresh (its
    ///   muzzle is the new first observation); its earlier ended entry stays listed until it ages
    ///   out. Rounds that end in the same observation are appended in ascending id order.
    ///   `fires` are the fire events of the step that produced `world` (stepWorld's
    ///   `WorldStepEvents::fires`), or empty; an entry whose round is not first observed in this
    ///   call is ignored.
    void observe(WorldState const& world, std::span<FireEvent const> fires = {});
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

   private:
    struct Tracked {
        weapon::WeaponType weapon = weapon::WeaponType::k_none;
        Vec3Point<ExactLength> muzzle;
        TickPoint spawn_tick = tickFromNanos(0);
        Vec3Point<ExactLength> last_position;
        TickPoint last_tick = tickFromNanos(0);
        std::uint64_t owner = 0;
        std::uint8_t owner_team = 0;
    };

    std::map<std::uint64_t, Tracked> m_tracked;
    std::vector<EndedRound> m_ended;
};

}  // namespace unbound
