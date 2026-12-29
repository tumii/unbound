/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <vector>

#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/state/rules.hpp"

// The simulated world at one tick, as pure data.
namespace unbound {

/// \brief The stable agent id the ego (local player) carries by convention; the app reads it back
///   for the camera/HUD.
/// \detail Death is signaled by ABSENCE: every dead agent (the ego included) is pruned by
///   stepWorld, and the app's publish layer reports "no body" to drive the respawn picker.
inline constexpr std::uint64_t k_ego_agent_id = 0;

/// \brief The entire dynamic simulation state at one tick -- "the whole gamestate" the netcode
///   snapshots and the replay/rollback machinery rewinds to.
/// \detail Every per-tick input plus one of these fully determines the next one via stepWorld(),
///   which is what makes the sim deterministically re-computable (see stepWorld's own contract).
///   Each agent carries its own stable AgentSpawn::agent_id (the ego is k_ego_agent_id), so
///   identity does not depend on position in `agents` -- a dead agent can be removed without
///   invalidating any ProjectileSpawn::owner. The ego is kept at index 0 as a convenience for the
///   app, but nothing in the sim relies on that ordering. Projectile ids are minted from each
///   firer's own AgentLive::projectiles_spawned, so there is no central id counter here.
struct WorldState {
    TickPoint tick = tickFromNanos(0);
    SessionRules rules;
    std::vector<PlayerState> agents;
    std::vector<ProjectileState> projectiles;
    std::vector<Explosion> explosions;
    /// Placed, static, destructible boxes (see kinematics/deployable.hpp): every alive one is a
    /// solid the kernel treats exactly like a map structure (agents pushed out/stood on, rounds
    /// impact it) -- see physics/deployable_step.hpp's worldSolids, which is what stitches
    /// map.structures and this vector into the one span every kernel call of a tick shares.
    std::vector<DeployableState> deployables;
    /// The next id `stepWorld` (placements, mine conversions) and `GameServer::addDeployable`
    /// mint from -- starts at 1, never 0, monotonic, incremented by every mint, and rides every
    /// snapshot (so a joined client's own predicted placements never collide with the host's).
    std::uint64_t next_deployable_id = 1;
    /// The flags the running match seeded (`seededFlags`, server/flag_presence.hpp, by
    /// `GameServer`'s constructors and `GameServer::resetFlags`): the subset of the map's
    /// `ObjectiveKind::k_flag_stand` objectives the mode keeps, in objective order -- none under
    /// a mode that seeds no flags (duel, tdm, ffa), and none on a map with no flag stands.
    /// Stepped every tick by `advanceFlags`/`resolveFlagTouches` (physics/flag_step.hpp)
    /// regardless of mode; an empty vector makes the pass a no-op. Rides every snapshot,
    /// whatever its sections (a carried flag moves every tick).
    std::vector<FlagState> flags;
    /// Rubber patches, in spawn order: `stepWorld` appends one per rubber explosion and drops each
    /// at the first tick with `tick - spawn_tick >= k_rubber_patch_lifetime_ns`. Rides every
    /// snapshot, whatever its sections.
    std::vector<RubberPatch> rubber_patches;
};

}  // namespace unbound
