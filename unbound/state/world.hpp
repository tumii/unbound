#pragma once

#include <cstdint>
#include <vector>

#include "src/unbound/core/types.hpp"
#include "src/unbound/core/units.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"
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
///   Each agent carries its own stable PlayerState::agent_id (the ego is k_ego_agent_id), so
///   identity does not depend on position in `agents` -- a dead agent can be removed without
///   invalidating any ProjectileState::owner. The ego is kept at index 0 as a convenience for the
///   app, but nothing in the sim relies on that ordering. Projectile ids are minted from each
///   firer's own PlayerState::projectiles_spawned, so there is no central id counter here.
struct WorldState {
    TickPoint tick = tickFromNanos(0);
    // One world-level playable slice shared by every agent (the mini-
    // multiplayer demo is a single fixed slice as the level; per-player slice
    // selection stays only in the single-player prototype's respawn flow).
    Slice slice;
    // Session movement mode (see MovementConstraint). The default is CLAMPED,
    // the fixed-slice 1D movement. `slice` above stays
    // the single source of truth for the clamped plane -- stepWorld rebinds the
    // threaded constraint to it each tick -- so only this field's clamped/
    // unclamped choice is consulted here (a stored plane, if any, is ignored).
    // Deliberately NOT serialized: a deserialized snapshot defaults to
    // clamped. The session's real mode travels via the k_session_info
    // announcement, and GameClient re-applies its sticky override after every
    // applySnapshot -- without that re-apply a snapshot silently re-clamps.
    MovementConstraint constraint;
    // Match state GameServer announces (mode/phase clock + scoring live beside
    // GameServer::stats(), not here). Deliberately NOT serialized, same
    // precedent and pitfall as constraint above: the server announces it via
    // k_sim_rules and GameClient re-applies it after every applySnapshot via
    // setMatchOverride. Defaults reproduce normal play (always live, no
    // friendly-fire rule to consult) so every caller that never sets these
    // stays correct with zero changes -- roam's own preset agrees.
    MatchPhase phase = MatchPhase::k_live;
    bool friendly_fire = false;
    std::vector<PlayerState> agents;
    std::vector<ProjectileState> projectiles;
    std::vector<Explosion> explosions;
    // Placed, static, destructible boxes (see physics/deployable.hpp): every alive one is a
    // solid the kernel treats exactly like a map structure (agents pushed out/stood on, rounds
    // impact it) -- see physics/deployable_step.hpp's worldSolids, which is what stitches
    // map.structures and this vector into the one span every kernel call of a tick shares.
    std::vector<DeployableState> deployables;
    /// The next id `stepWorld` (placements, mine conversions) and `GameServer::addDeployable`
    /// mint from -- starts at 1, never 0, monotonic, incremented by every mint, and rides every
    /// snapshot (so a joined client's own predicted placements never collide with the host's).
    std::uint64_t next_deployable_id = 1;
    /// One entry per `ObjectiveKind::k_flag_stand` objective of the map, seeded by `initialFlags`
    /// (`GameServer`'s constructors) and stepped every tick by `advanceFlags`/`resolveFlagTouches`
    /// (physics/flag_step.hpp) regardless of mode -- a map with no flag stands leaves this empty
    /// and the pass a no-op. Rides every snapshot, including lean ones (a carried flag moves every
    /// tick).
    std::vector<FlagState> flags;
    /// How long an unheld flag (flying or dropped) waits before it returns home on its own --
    /// `ModeRules::flag_return_s` via `GameServer::setModeRules`, default
    /// `k_flag_return_default_ns` (60s). A duration, never a timestamp. Rides every snapshot.
    NanosecondI64 flag_return_ns = k_flag_return_default_ns;
};

}  // namespace unbound
