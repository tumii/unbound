#pragma once

#include <cstdint>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/net/reliable_events.hpp"
#include "src/unbound/physics/deployable.hpp"
#include "src/unbound/physics/movement_constraint.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/world/map_data.hpp"

namespace unbound {

/// \brief Reconstructs REMOTE agents' projectiles on the networked client by re-simulating them
///   from reliable fire events instead of sampling their positions from 20 Hz snapshots.
/// \detail Gives full-rate, sub-tick-correct remote projectiles for presentation/effect-timing
///   ONLY -- damage/death stay server-authoritative.
class RemoteProjectileReconstructor {
   public:
    /// `local_agent_id` -- skip own shots (those are predicted by GameClient).
    explicit RemoteProjectileReconstructor(std::uint64_t local_agent_id);

    /// Process delivered events: spawn on k_fire (remote owner), remove on
    ///   k_despawn/k_explosion. `constraint` is forwarded to stepProjectile.
    void ingest(std::vector<NetGameEvent> const& events, MovementConstraint const& constraint);

    /// Advance every tracked projectile from its stepped-to tick up to `now_tick` via
    ///   stepProjectile (catch-up for late-arriving fire events). Removes projectiles that hit
    ///   terrain/structure/deployable (should_despawn) or exceed their lifetime.
    /// \detail `deployables` is the client's current best knowledge of them
    /// (`GameClient::state()`'s
    ///   own `WorldState::deployables`) -- a reconstructed round collides with whatever the client
    ///   currently knows; a deployable destroyed between two full snapshots may stop a
    ///   reconstructed round for up to one full-snapshot period.
    void step(TickPoint now_tick, GameMap const& map, MovementConstraint const& constraint,
              std::vector<DeployableState> const& deployables);

    /// Current reconstructed remote projectiles for rendering.
    [[nodiscard]] std::vector<ProjectileState> const& projectiles() const;

    /// Clear on rejoin/respawn.
    void reset();

   private:
    struct Tracked {
        ProjectileState state;
        TickPoint stepped_to;
    };

    std::uint64_t m_local_agent_id;
    std::vector<Tracked> m_tracked;
    std::vector<ProjectileState> m_output;
};

}  // namespace unbound
