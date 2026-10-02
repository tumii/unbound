#pragma once

#include <cstdint>
#include <vector>

#include "src/unbound/core/types.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/agent_action.hpp"
#include "src/unbound/physics/deployable.hpp"
#include "src/unbound/physics/events.hpp"
#include "src/unbound/physics/explosion.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/movement_constraint.hpp"
#include "src/unbound/physics/player_debug.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/match_phase.hpp"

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
    // setMatchOverride. Defaults reproduce today's play (always live, no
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

/// \brief The movement constraint stepWorld threads into every agent's step() for `world`:
///   `clampedTo(world.slice)` when `world.constraint.clamped()`, else `freeHeading()`.
/// \detail `world.slice` is the single source of truth for the clamped plane; a plane stored in
///   `world.constraint` itself is ignored.
[[nodiscard]] constexpr MovementConstraint effectiveConstraint(WorldState const& world) {
    return world.constraint.clamped() ? clampedTo(world.slice) : freeHeading();
}

/// \brief All agents' inputs for one tick, parallel to WorldState::agents by index.
/// \detail A missing entry (fewer inputs than agents) is treated as a default (no-keys-held,
///   deciding) input -- e.g. the uncontrolled bots.
struct WorldInput {
    std::vector<AgentInput> agent_inputs;
};

/// \brief Per-phase wall-clock costs of one stepWorld() call, in microseconds.
/// \detail A side-channel measurement that NEVER affects the returned WorldState (so
///   determinism/replay is unaffected; the replay path passes nullptr). The physics layer's own
///   timing type; the app maps it onto the render layer's PhysicsTickTiming for the debug HUD,
///   keeping physics free of a render dep.
struct WorldStepTiming {
    std::int64_t agents_step_us = 0;
    std::int64_t projectiles_step_us = 0;
    std::int64_t collision_resolve_us = 0;
    std::int64_t total_us = 0;
    int agent_count = 0;
    int projectile_count = 0;
};

/// \brief Advances the whole world by one 100Hz tick: steps every agent by its own input (each
///   dispatched to its suit, against a solids span built from `map.structures` plus every alive
///   deployable), spawns any fired projectiles (each stamped with its firer's own
///   `PlayerState::team_id` as `ProjectileState::owner_team`, see spawnFiredProjectile/
///   spawnThrownProjectile), steps the projectiles against the same solids span
///   (a structure/deployable impact deals direct-hit damage to the deployable it hit, except for a
///   `k_landing` round -- the flag -- which deals none), resolves
///   projectile/agent and agent/agent collisions, spawns+applies explosions (splash damage reaches
///   deployables too, no impulse), advances every deployable's shield regen, culls every live
///   deployable whose centre x/y fails `boundsContain(effectivePlayBounds(map), ...)` on that
///   same tick (the circle itself for a circle play area; hitpoints to 0, no blast, a
///   `DeployableDestroyedEvent` with killer 0, never chain-detonated), and prunes despawned
///   projectiles / dead agents / faded explosions / destroyed deployables (`hitpoints <= 0`). Every
///   landing hit on an agent (direct projectile, splash, or melee) also records that agent's
///   `PlayerState::vitals.last_damage_yaw` toward the hit's own origin -- see
///   `resolveProjectileCollisions`/ `applyExplosionForce`/`resolveMeleeHits`'s own doc comments for
///   which origin each uses.
/// \detail Pure with respect to state: the same (prev, input, map-via-prev.slice) always yields the
///   same result, so a recorded WorldInput stream re-simulates identically (see replay_test). An
///   empty `prev.deployables` reproduces byte-identical results to before deployables existed. A
///   carried flag's own throw is spawned from the throw loop (before `armPlaces`) -- suppressed by
///   `step()` itself (`AgentStepOutput::throw_released`) for an agent already overcharged this
///   tick, so an overcharge that lands mid-swing never lets a throw beat the drop below to the
///   flag. A thrown flag is a flag projectile (physics/flag_step.hpp's `launchFlagProjectile`) that
///   takes its first `stepProjectile` this tick. After the deployable prune and before the
///   death-attribution block, the flag pass runs: a kinetic/shock grenade's landing direct hit on a
///   flag carrier forces the flag out (`applyForcedFlagDrops`, PLAN-shock-payload-flag-drop), then
///   PLAN-overcharge-state's `dropFlagsOfOverchargedCarriers` -- it reads `next`'s own
///   post-`step()` `overcharge_remaining_ns` (not `prev`'s), so a dash or a shock hit that lands
///   THIS tick already drops the flag by the end of THIS tick, one tick sooner than `step()`'s own
///   prev-based arm gates -- both after every blast of the tick, so no blast of the tick pushes a
///   flag they free; then `advanceFlags` (mirror/plant flying flags, drops of dead carriers,
///   return timers), `unearthPlantedFlags` (this tick's blasts on planted flags) and
///   `resolveFlagTouches` (which likewise skips any agent `isOvercharged` this same post-step
///   tick -- neither grab nor return nor capture) -- an empty `prev.flags` reproduces
///   byte-identical results to before flags existed.
///   `timing_out` (optional) receives the per-phase costs; pass nullptr on the hot deterministic
///   path where timing isn't wanted. `events_out` (optional) receives the tick's damage + death +
///   deployable-damage/-destroyed events for attribution stats -- a deterministic side-channel
///   that never feeds back into the sim; nullptr skips collecting them entirely (client
///   prediction / replay). Each agent's own per-tick `step()` (physics_world.hpp) applies the
///   carried flag's own mass/drag load to its carrier -- see that function's own doc for exactly
///   when. Right after stepping each agent, a positive `AgentStepOutput::impact_hitpoints`
///   (the surface impacts that agent's `step()` resolved) is applied with `applyArmorDamage` at the
///   world tick (armor only, never shield; nothing while spawn-held) and, when that removed
///   hitpoints, the agent's hurt direction is recorded along the reverse of its velocity change
///   this tick (prev velocity minus stepped velocity, pointing at the surface) and a
///   `DamageEvent{id, id, removed, post-step position, post-step velocity,
///   DamageSource::k_environment}` is reported with the agent as its own source; an agent brought
///   to 0 armor this way dies this tick with `DeathEvent{victim, victim, k_environment}` unless a
///   later damage event this tick is attributed. The agent/agent pass is `resolveAgentCollisions`
///   with `prev.agents` as the tick-start poses and `next.friendly_fire`; a crash death is
///   `DeathEvent{other agent, victim, k_collision}`.
/// \detail Projectile pass order: carry-forward (drops last tick's despawned and expired rounds),
///   fire/throw spawns, the protector pass, the `stepProjectile` loop, then
///   `carryAttachedProjectiles` (after every agent has stepped and after the `stepProjectile`
///   loop; before the mine conversion, melee, `resolveProjectileCollisions`,
///   `resolveAgentCollisions` and the grapple tethers), so an attached
///   round takes its agent's post-`step()` position and velocity. Detach timing: an agent killed
///   in tick T by anything after that carry (melee, a projectile, an explosion, a crash) is still
///   alive at T's carry, so its round is carried in T and the agent is pruned at the end of T; in
///   T+1 `stepProjectile` holds the round (countdown only) and T+1's carry finds the agent
///   missing and detaches it at T's carried position and velocity; it flies from T+2's
///   `stepProjectile`. An agent whose own `step()` brings its armor to 0 in tick T (surface
///   impact damage), or that is spawn-held, detaches its round in T's own carry, at the pose of
///   the last carry that found it alive. `events_out`, when given, also receives `fires`,
///   `attaches` (one `AttachEvent` per round that attached this tick, from
///   `resolveProjectileCollisions`), `explosions`, `despawns`, `melee_swings` and `flags`.
/// \detail A mine driven to `hitpoints <= 0` this tick (direct damage, its own `stepMine`
///   detonation, or another mine's blast in this same chain-reaction sweep) explodes through
///   `applyExplosionForce` (physics/explosion.hpp) with `source_owner = mine.owner` (so the kill
///   is credited to whoever placed/threw it, and their own self-hit is exempted the same way a
///   live agent's self-splash is) and `source_team = mine.team_id`, which
///   `placedDeployable`/`mineFromProjectile` always stamp `0` (PLAN-night5-mines-neutral, a mine
///   is team-less) -- so the blast lands on every agent it reaches, including the placer's own
///   teammates, regardless of `WorldState::friendly_fire` (see `applyExplosionForce`'s own doc for
///   the `damageLands` rule this follows from).
/// \detail Decide path: an agent whose `AgentInput` holds `PlayerIntents` decides its actions in
///   its own step() (`AgentStepOutput::actions`). Every spawn goes through a `LaunchBasis` stored
///   in its action, aimed at `effectiveAimTarget(post-step agent, controls.aim_target)`: a
///   `k_fire` takes `first_projectile_id = (agent_id << 32) | projectiles_spawned` and then
///   `fireLaunchBasis` of the post-step agent toward it with that id (so the barrel of a two-muzzle
///   weapon follows the spawn count), and spawns `pellets` rounds with `spawnFromBasis`
///   (FireEvent tick = the action's tick); a projectile `k_arm_throw` takes `throwLaunchBasis` and
///   the next id; a flag `k_arm_throw` takes `flagThrowLaunchBasis` (no projectile id: the flag
///   round's id is `flagProjectileId`); a placement `k_arm_throw` takes `placementLaunchBasis` with
///   the agent's view yaw (centre = `basis.origin`, yaw = `basis.yaw`) -- on the decide and the
///   apply path alike, a placement whose `basis.origin` is `placementBlocked` (replaced_owner =
///   the placer for a protector, else empty; physics/deployable_step.hpp) against this tick's
///   deployables places nothing, destroys nothing (not even the placer's own protector), and
///   refunds one arm pouch slot: the placer's `arm.items_ready` becomes `min(items_ready + 1,
///   armCapacity(suit, arm.item))`; the `k_arm_throw` action still lands in
///   `events_out->actions` (the server re-decides it), and the arm cooldown and
///   `refill_remaining_ns` stay as the charge commit set them; an unblocked protector placement
///   first destroys the placer's live protector, then appends the new one; a `k_grapple_cast` takes
///   `grappleLaunchBasis` and casts from `basis.origin` along `basisViewAimDirection`. After a
///   spawn `projectiles_spawned = low32(first_projectile_id) + rounds spawned`.
///   A deciding agent's `k_fire` is launched toward `ballisticAimTarget(...)` of its aim point
///   (physics/ballistic_aim.hpp); an authored `k_fire` keeps its own basis.
///   `events_out->actions` receives every performed action (bases and ids filled), per agent in
///   agent order.
/// \detail Apply path: an agent whose `AgentInput` holds an action list is stepped by
///   `stepAuthored` (physics/action_gate.hpp): it performs exactly those actions -- per kind,
///   every late one (tick < the produced tick) in tick order, each on its own resource against
///   the running state with its timers back-dated, then at most one in time (tick == the produced
///   tick) gated as the decide path gates it (see step()) -- every in-time spawn judged for
///   plausibility and every spawn, late or in time, for projectile ids against the running spawn
///   count (see stepAuthored). Every performed fire, arm throw and grapple cast spawns, per agent
///   in performed order. Every refused action is in
///   `events_out->rejected_actions`; the performed ones are in `events_out->actions` with their
///   seqs. Spawns use the action's own basis and ids: `spawnFromBasis` for fire and thrown
///   rounds, `launchFlag` for a flag, `placedDeployable` at `basis.origin` with yaw `basis.yaw`,
///   the grapple cast from `basis.origin`; `projectiles_spawned` becomes the larger of its value
///   and `low32(first_projectile_id) + rounds`. A late fire or thrown round is created as at
///   `action.tick` (`spawn_timestamp` = `action.tick`, its FireEvent stamped `action.tick` with the
///   spawn position and velocity) and then advanced one `stepProjectile` per tick from
///   `action.tick` up to but not including the produced tick, each with its own tick as clock and
///   against this tick's solids, before the protector pass; no agent is judged in the catch-up. A
///   round that expires on the way is dropped; one that despawns (or a hover mine that settles)
///   stops there and enters the produced tick in that state -- the projectile step skips it, its
///   despawn, blast or mine conversion happens at the produced tick. Placements, flag throws,
///   grapple casts and melee swings of a late action happen at the produced tick. Equivalence:
///   for any prev and intents, running the decide path, then the apply path from the same prev
///   with the recorded actions (seqs set) and the same controls, yields the identical WorldState
///   and FireEvents.
/// \pre Every authored action has `tick <= the produced tick` and `tick >= the produced tick -
///   k_action_late_window_ticks ticks`; every authored action has `seq != 0`.
/// \detail `debug_out` (optional): when non-null it receives one `AgentDebugSample` per agent of
///   the returned world (every agent that survived this tick's death prune), in agent order, each
///   the force breakdown of that agent's own step() this tick; its previous contents are
///   replaced. nullptr skips collecting it. Never affects the returned world.
/// \detail `events_out->bounces` receives one `BounceEvent` per round whose `stepProjectile`
///   call in the main projectile pass set `bounced_this_tick` (stamped with the produced tick,
///   the round's post-step position and velocity), in projectile order; the late-round catch-up
///   emits none.
WorldState stepWorld(WorldState const& prev, WorldInput const& input, GameMap const& map,
                     WorldStepTiming* timing_out = nullptr, WorldStepEvents* events_out = nullptr,
                     std::vector<AgentDebugSample>* debug_out = nullptr);

}  // namespace unbound
