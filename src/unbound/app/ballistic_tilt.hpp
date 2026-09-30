#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/movement_constraint.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/world/map_data.hpp"

// The drawn tilt of a heavy's large gravity weapon onto its ballistic launch (playtest fixup
// after PLAN-laser-ballistic-aim): which agents tilt, a once-per-sim-tick cache of the solve, and
// the crosshair's launch elevation. main.cpp and tools/scene_viewer both call it.
namespace unbound::app {

/// \brief One `BallisticTilt` per agent of `agents` whose current large weapon gets the
///   ballistic aim this tick, in `agents` order.
/// \pre every agent's `slots.current < k_inventory_slot_count` and `suit_type` valid.
/// \detail For each `agent`, `ballisticLaunch(agents, map, constraint, agent,
///   agent.slots.current, (agent.agent_id << 32) | agent.projectiles_spawned)` (the id its next
///   shot gets, the one `stepWorld`'s fire path passes, so the drawn barrel and the fired round
///   share the solve); an agent whose launch has a value gets `{agent_id, aim_point in mm
///   doubles, elevation_rad}`, every other agent none. So an agent tilts only while its current
///   slot is the large carrier's, the weapon launches a gravity round, the session is free
///   heading, its laser is not switched off (`look.large_laser_off`), and its laser's eye ray ends
///   on a solid or an agent. Pure; each entry costs up to two full ballistic solves.
[[nodiscard]] std::vector<BallisticTilt> ballisticTilts(std::span<PlayerState const> agents,
                                                        GameMap const& map,
                                                        MovementConstraint const& constraint);

/// \brief `ballisticTilts` refreshed at most once per sim tick.
class BallisticTiltCache {
   public:
    /// \brief The tilts of `agents` at `tick`.
    /// \pre as `ballisticTilts`.
    /// \detail Returns the stored list unchanged when `tick` equals the tick of the previous
    ///   `update` (whatever `agents`, `map` or `constraint` are now); otherwise stores and returns
    ///   `ballisticTilts(agents, map, constraint)` and remembers `tick`. A fresh cache has no tick,
    ///   so its first `update` always solves. The reference stays valid until the next `update`.
    [[nodiscard]] std::vector<BallisticTilt> const& update(TickPoint tick,
                                                           std::span<PlayerState const> agents,
                                                           GameMap const& map,
                                                           MovementConstraint const& constraint);

   private:
    std::optional<TickPoint> m_tick;
    std::vector<BallisticTilt> m_tilts;
};

/// \brief The launch elevation the crosshair reads: the `elevation_rad` of the first entry of
///   `tilts` whose `agent_id` is `owner_id`, else `nullopt` (also when `owner_id` is `nullopt`,
///   a frame whose crosshair has no owner). Pure.
[[nodiscard]] std::optional<double> crosshairLaunchElevation(std::span<BallisticTilt const> tilts,
                                                             std::optional<std::uint64_t> owner_id);

}  // namespace unbound::app
