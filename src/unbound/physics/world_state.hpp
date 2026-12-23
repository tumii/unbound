/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/physics/late_action.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/debug.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

/// \brief Wall-clock cost of one stepWorld() call, per phase, in ns.
/// \detail A side channel that never affects the returned WorldState (the replay path passes
///   nullptr). `started_ns` is steady_clock since its epoch at entry (the clock profile::nowNs
///   reads). The nine phases are consecutive, in this order, and sum to `total_ns` exactly:
///   solids (deployableSolids), agents (agent steps, melee events, fired spawns), projectiles (the
///   marker pass, wrist-laser marks included, then the projectile step), collisions (melee hits,
///   projectile, shockwave and agent collisions), tethers_mines (grapple tethers, mine pass, bounds
///   cull), explosions (projectile blasts, mine chain, expiry), deployables (shield regen,
///   destroyed events, prune), flags (the flag pass), finish (deaths, presentation, debug samples,
///   agent prune). Every phase is >= 0. `agent_count` and `projectile_count` are the returned
///   world's sizes.
struct WorldStepTiming {
    std::int64_t started_ns = 0;
    std::int64_t solids_ns = 0;
    std::int64_t agents_ns = 0;
    std::int64_t projectiles_ns = 0;
    std::int64_t collisions_ns = 0;
    std::int64_t tethers_mines_ns = 0;
    std::int64_t explosions_ns = 0;
    std::int64_t deployables_ns = 0;
    std::int64_t flags_ns = 0;
    std::int64_t finish_ns = 0;
    std::int64_t total_ns = 0;
    int agent_count = 0;
    int projectile_count = 0;
};

/// \brief Advances the whole world by one 100Hz tick: steps every agent by its own input (each
///   dispatched to its suit, against a solids span built from `map.structures` plus every alive
///   deployable), spawns any fired projectiles (each stamped with its firer's own
///   `AgentSpawn::team_id` as `ProjectileSpawn::owner_team`, see spawnFiredProjectile/
///   spawnThrownProjectile), steps the projectiles against the same solids span
///   (a structure/deployable impact deals direct-hit damage to the deployable it hit, except for a
///   `k_landing` round -- the flag -- which deals none), resolves
///   projectile/agent and agent/agent collisions, spawns+applies explosions (splash damage reaches
///   deployables too, no impulse), advances every deployable's shield regen, culls every live
///   deployable whose centre x/y fails `boundsContain(effectivePlayBounds(map), ...)` on that
///   same tick (the circle itself for a circle play area; hitpoints to 0, no blast, a
///   `DeployableDestroyedEvent` with killer 0, never chain-detonated), and prunes despawned
///   projectiles / dead agents / faded explosions / destroyed deployables (`hitpoints <= 0`). Every
///   landing hit on an agent (direct projectile, splash, or melee) also reports the direction
///   toward the hit's own origin in its `DamageEvent::source_yaw` -- see
///   `resolveProjectileCollisions`/
///   `applyExplosionForce`/`resolveMeleeHits`/`resolveSpeedLanceHits` (speed_lance.hpp, run right
///   after `resolveMeleeHits`)'s own doc comments for which origin each uses. The velocity a struck
///   target has after the lance pass is not final for the tick: the projectile, shockwave,
///   agent-collision and tether passes run after it and may change it further.
/// \detail Pure with respect to state: the same (prev, input, map-via-prev.rules.slice) always
///   yields the same result, so a recorded WorldInput stream re-simulates identically (see
///   replay_test). An empty `prev.deployables` reproduces byte-identical results to before
///   deployables existed. A carried flag's own throw is spawned from the throw loop (before
///   `armPlaces`) -- suppressed by `step()` itself (`AgentStepOutput::throw_released`) for an agent
///   already overcharged this tick, so an overcharge that lands mid-swing never lets a throw beat
///   the drop below to the flag. A thrown flag is a flag projectile (physics/flag_step.hpp's
///   `launchFlagProjectile`) that takes its first `stepProjectile` this tick. After the deployable
///   prune and before the death-attribution block, the flag pass runs: a kinetic/shock grenade's
///   landing direct hit on a flag carrier forces the flag out, then
///   `dropFlagsOfOverchargedCarriers` -- it reads `next`'s own post-`step()`
///   `overcharge_remaining_ns` (not `prev`'s), so a dash or a shock hit that lands THIS tick
///   already drops the flag by the end of THIS tick, one tick sooner than `step()`'s own prev-based
///   arm gates -- both after every blast of the tick, so no blast of the tick pushes a flag they
///   free; then `advanceFlags` (mirror/plant flying flags, drops of dead carriers, return timers),
///   `unearthPlantedFlags` (this tick's blasts on planted flags) and `resolveFlagTouches` (which
///   likewise skips any agent `isOvercharged` this same post-step tick -- neither grab nor return
///   nor capture) -- an empty `prev.flags` reproduces byte-identical results to before flags
///   existed. Rubber patches: `next.rubber_patches` starts as `prev.rubber_patches` minus every
///   patch with `next.tick - spawn_tick >= k_rubber_patch_lifetime_ns`, right after the deployables
///   are carried; that list goes to every agent `step`/`stepAuthored`, every late round's catch-up
///   and every `stepProjectile` of the tick (each tests activity at its own tick); every explosion
///   of the tick whose payload is `k_rubber` (a despawning round's or a mine's, chain reactions
///   included) then appends one `RubberPatch{explosion.position, explosion.source_weapon,
///   next.tick}`; for a mine that weapon is the hover mine row of its payload
///   (`weapon::armThrowWeapon(k_hover, k_rubber)`), for a placed ground mine too. A rubber burst
///   pushes and damages no one.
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
///   with `prev.agents` as the tick-start poses and `next.rules.friendly_fire`; a crash death is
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
///   detonation, its landing damage from `stepDeployableFall`, or another mine's blast in this
///   same chain-reaction sweep) explodes at its current (for a landed mine, its landed) centre
///   through `applyExplosionForce` (physics/explosion.hpp) with `source_owner = mine.spawn.owner`
///   (so the kill is credited to whoever placed/threw it, and their own self-hit is exempted the
///   same way a live agent's self-splash is) and `source_team = mine.spawn.team_id`, which
///   `placedDeployable`/`mineFromProjectile` always stamp `0` (a mine is team-less) -- so the
///   blast lands on every agent it reaches, including the placer's own teammates, regardless of
///   `SessionRules::friendly_fire` (see `applyExplosionForce`'s own doc for the `damageLands` rule
///   this follows from). Each such mine explodes exactly once, in the tick that drove it to 0, with
///   its own `ExplosionEvent`: a round's blast that destroys a mine yields two `explosions` that
///   tick (the round's and the mine's), whoever fired the round.
/// \detail Every blast of the tick, a round's or a mine's, appends one `Explosion` to the returned
///   state's `explosions` and, when `events_out` is given, emits one `ExplosionEvent`. The two are
///   equal in `owner`, `projectile_id`, position and tick (`Explosion::spawn_timestamp`,
///   `ExplosionEvent::tick`).
/// \detail Deployable passes, in tick order: the fall pass (`stepDeployableFall`, every falling
///   live deployable in vector order); the protector pass (`stepProtector`, physics/
///   deployable_step.hpp, every live protector turret that is not falling, in vector order, before
///   the projectile step; a round it fires is appended to the projectiles with a `FireEvent` and
///   takes its first `stepProjectile` this tick); the marker pass (`stepMarker` for every live
///   marker turret that is not falling, after the agents' laser marks); and, after the grapple
///   tethers (`applyGrappleTethers`, then `carryRopeAnchors` for the deployables the fall pass
///   moved) and so after the melee, projectile and agent collisions, the mine pass (`stepMine`
///   for every live mine against this tick's final agent positions; a mine it detonates gets
///   `hitpoints = 0` and explodes in the mine chain above). The bounds cull and the explosion pass
///   follow the mine pass.
/// \detail Decide path: an agent whose `AgentInput` holds `PlayerIntents` decides its actions in
///   its own step() (`AgentStepOutput::actions`). Every spawn goes through a `LaunchBasis` stored
///   in its action (every basis and spawn takes the stepped world's plane, `effectiveConstraint`),
///   aimed at `effectiveAimTarget(post-step agent, controls.aim_target)`: a
///   `k_fire` takes `first_projectile_id = (agent_id << 32) | projectiles_spawned` and then
///   `tickStartLaunchBasis(agent, fireLaunchBasis(post-step agent, ...))` toward it with that id
///   (so the barrel of a two-muzzle weapon follows the spawn count), and spawns `pellets` rounds
///   with `spawnFromBasis` (FireEvent tick = the action's tick); a projectile `k_arm_throw` takes
///   `tickStartLaunchBasis` of `throwLaunchBasis` and the next id; a flag `k_arm_throw` takes
///   `tickStartLaunchBasis` of `flagThrowLaunchBasis` (no projectile id: the flag round's id is
///   `flagProjectileId`); a placement `k_arm_throw` takes `placementLaunchBasis` with the agent's
///   view yaw (centre = `basis.origin`, yaw = `basis.yaw`) -- on the decide and the apply path
///   alike, a placement whose `basis.origin` is `placementBlocked` (replaced_owner = the placer for
///   a protector, else empty; physics/deployable_step.hpp) against this tick's deployables places
///   nothing, destroys nothing (not even the placer's own protector), and refunds one arm pouch
///   slot: the placer's `arm.items_ready` becomes `min(items_ready + 1, armCapacity(suit,
///   arm.item))`; the `k_arm_throw` action still lands in `events_out->actions` (the server
///   re-decides it), and the arm cooldown and `refill_remaining_ns` stay as the charge commit set
///   them; an unblocked protector placement first destroys the placer's live protector, then
///   appends the new one; a placement whose `deployPlacement(...).falls` (recomputed from the
///   basis's own `aim_target` and `yaw`) is true starts `falling` with the placer's post-step
///   (end-of-tick) velocity, and the same tick's fall pass already applies to it; the fall pass
///   (`stepDeployableFall`, physics/deployable_fall.hpp) runs over every falling live deployable
///   in vector order before the protector pass, and falling turrets skip the protector and marker
///   passes; the fall step emits no `DeployableDamageEvent`, so a turret destroyed by its landing
///   is pruned with a `DeployableDestroyedEvent` of killer 0; a `k_grapple_cast` takes
///   `grappleLaunchBasis` and launches a flying hook from `basis.origin` with `hookLaunchVelocity`
///   (physics/grapple.hpp): an in-time cast's hook starts at the cast's `basis.origin` and the same
///   tick's hook pass advances it once
///   (`advanceGrappleHook`), so after the cast tick its anchor is one flight step past
///   `basis.origin`; a late cast's hook is
///   caught up to the produced tick by one `advanceGrappleHook` per tick of lateness. After a spawn
///   `projectiles_spawned = low32(first_projectile_id) + rounds spawned`. Each spawned round
///   (fire or projectile throw, in time or late) passes `clearLaunchStart`
///   (physics/launch_clearance.hpp) against this tick's solids (map structures, then deployables)
///   before its `FireEvent`, recoil and late catch-up, so a round whose path from the shooter's
///   capsule axis to its origin is blocked starts on that axis. A deciding agent's `k_fire` is
///   launched toward `ballisticAimTarget(...)` of its aim point (physics/ballistic_aim.hpp); an
///   authored `k_fire` is not re-aimed (its basis is its own, or the server's when re-based on the
///   apply path below). `events_out->actions` receives every performed action
///   (bases and ids filled), per agent in agent order.
/// \detail Apply path: an agent whose `AgentInput` holds an action list is stepped by
///   `stepAuthored` (physics/action_gate.hpp): it performs exactly those actions -- per kind,
///   every late one (tick < the produced tick) in tick order, each on its own resource against
///   the running state with its timers back-dated, then at most one in time (tick == the produced
///   tick) gated as the decide path gates it (see step()) -- every in-time spawn's basis judged
///   against the author's blind window and re-based beyond it, and every spawn, late or in time,
///   for projectile ids against the running spawn count (see stepAuthored). Every performed fire,
///   arm throw and grapple cast spawns, per agent in performed order. Every refused action is in
///   `events_out->rejected_actions`; the performed ones are in `events_out->actions` with their
///   seqs. Spawns use the basis stepAuthored applied (the action's own, or the server's
///   launch basis when re-based) and the action's ids: `spawnFromBasis` for fire and thrown
///   rounds, `launchFlag` for a flag, `placedDeployable` at `basis.origin` with yaw `basis.yaw`,
///   the grapple cast from `basis.origin`; `projectiles_spawned` becomes the larger of its value
///   and `low32(first_projectile_id) + rounds`. A late fire or thrown round is created as at
///   `action.tick` (`spawn_timestamp` = `action.tick`, its FireEvent stamped `action.tick` with the
///   spawn position and velocity) and then advanced one catch-up step per tick from `action.tick`
///   up to but not including the produced tick, each a `stepProjectile` with its own tick as clock
///   and against this tick's solids, before the protector pass (see "Late judgement" for what a
///   step at a tick `late_frames` holds judges). Without such a frame no agent is judged in that
///   step, except by a shockwave part (see the shockwave paragraph). A late round's launch is
///   cleared (`clearLaunchStart`) from the author's `frameAgent(late_frames, action.tick, produced
///   tick, author)` entry (physics/late_judge.hpp) when there is one, else from the author as
///   stepped this tick. A round that expires on the way is dropped; one that despawns (or a hover
///   mine that settles) stops there and enters the produced tick in that state -- the projectile
///   step skips it, its despawn, blast or mine conversion happens at the produced tick. Placements,
///   flag throws, grapple casts and melee swings of a late action happen at the produced tick.
///   Equivalence: for any prev and intents, running the decide path, then the apply path from the
///   same prev with the recorded actions (seqs set) and the same controls, yields the identical
///   WorldState and FireEvents.
/// \detail Late judgement (`late_frames`, default none): frames at or after the produced tick
///   are ignored. For a late round, a catch-up step at a tick τ that a frame holds: (a) after its
///   stepProjectile, an attached round is carried as carryAttachedProjectiles carries it against
///   the judged copies at τ; (b) when at least one agent of this tick (stepped, before the
///   collision passes) has an entry `frameAgent(late_frames, τ, produced tick, id)`, the round is
///   resolved by `resolveProjectileCollisions` at τ, alone, against `judgedAt(live, entry)` of
///   every such agent, in agent order, with this tick's friendly-fire rule and no flags; then
///   `landJudged` lands each copy on its agent: its damage, overcharge, buckler and every other
///   change at the produced tick, its velocity by the copy's change; its position never moves; a
///   `vitals.last_damage` the landing changes to a tick before the produced tick becomes the
///   produced tick (damage never back-dates the shield regen gate). The events go to this tick's
///   `damage`, `attaches` (stamped τ) and `buckler_blocks` in spawn order. A round that despawns
///   in a step that judged agents (b) ends its catch-up there ("judged end" at τ); one that
///   despawns in a step without (no frame at τ, or a frame with no entry for any agent of this
///   tick) is not a judged end and enters the produced tick as without frames. A judged-end round
///   takes no part in this tick's `carryAttachedProjectiles` (it stays where its catch-up carried
///   it at τ, which is where it blasts) nor in its `resolveProjectileCollisions` (its
///   `struck_agent` is kept), and its blast at the produced
///   tick (DespawnEvent, ExplosionEvent, rubber patch and explosion record as for any round)
///   reaches the agents as judged copies at τ (agents with an entry; the others are not reached)
///   and the projectiles and deployables as they are; each copy lands as above; its midair mark
///   reads the struck agent's copy; a `last_damage` it lands is raised to the produced tick as in
///   (b). A shockwave part's catch-up sweep at τ tests an agent with an
///   entry at that entry's swept capsule (see applyShockwavePushes). With no frames, or no frame
///   for a step, the result is exactly that of the same call without frames. An in-time action
///   never reads the frames.
/// \detail Back-dated late impulses: every velocity change a late action (tick before the
///   produced tick P) makes on its own author this tick is a LateImpulse at the tick it belongs
///   to: each late jump and dash (`AgentStepOutput::late_impulses`, at the action's tick,
///   `k_in_step`), and, all `k_after_step`, a late shot's shockwave recoil (the fire's tick), a
///   late round's contact with its author in a judged catch-up step and its judged-end blast on
///   its author (τ), a late shockwave sweep's push on the part's owner (the sweep's tick). Once per
///   tick, after the explosion pass's mine chain (so every earlier pass of this tick sees the
///   author where it was without back-dating), each author with late impulses moves, in addition to
///   the velocity changes themselves, by `backDate(its impulses, P, its body.grounded in prev,
///   ground friction, its start normal)` (late_judge.hpp; ground friction is
///   `groundFrictionCoeff(suit)`, zero when its `body.skiing` or `body.jetting` in prev; the start
///   normal is `startSupport`'s normal of its state in prev, so a grounded author's impulses decay,
///   lift off, fall and land over the lag as step() would have moved them, each from the point of
///   the tick its stage names): the velocity change is added to its velocity (rounded per axis to
///   whole mm/s), and the displacement is swept from its position with `resolveBodyContacts` (its
///   capsule, mass and start face, at P, against this tick's solids and rubber patches); only the
///   resulting feet are kept. Its `grounded` then agrees with the back-dated pose: false when
///   backDate's `lifted_off` (the in-time impulses hold it off its support at P); else, for an
///   author grounded in prev whose feet were swept, step()'s walk support at the new feet
///   (`startSupport`'s `walk_grounded`), kept true for a skiing author the ski field bore; an
///   airborne author's is unchanged. `prev_position` and every other field are unchanged. An
///   agent with no late impulse is untouched; an in-time action makes none. Without frames, a late
///   round's contact or blast on its author happens at P against the live author and is not
///   back-dated.
/// \detail Frames hold each world as its producer made it: on a server the late action's own
///   effects on its author are not in them, so a late round's self-contact, self-blast and launch
///   clearance are judged against the author's body without those effects (at most `dv * lag`
///   away).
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
/// \detail `events_out->presentation` receives one `PresentationSample` per agent of the returned
///   world, in agent order: its own step()'s `AgentStep::presentation` with
///   `shield_blocked` = the OR of `shield_blocked` over this tick's `DamageEvent`s on it (false
///   when it took none), and `damage_yaw` = the `source_yaw` of the last of those events, in
///   `events_out->damage` order, that has one (empty when none has), and `buckler_blocked` = this
///   tick's `events_out->buckler_blocks` hold one with that `target_agent`, and `buckler_broke` =
///   one of them has `dropped`. An agent that died this step (pruned) gets no sample, whatever it
///   took. `events_out->buckler_blocks` receives every emitter's `BucklerBlockEvent`s in the order
///   `WorldStepEvents::buckler_blocks` states.
///   `events_out->flag_presentation` receives one `FlagPresentationSample` per flag grab
///   (`resolveFlagTouches`). stepWorld never reads presentation; neither output affects the
///   returned world.
/// \detail Shockwave weapons (a `weapon::Shockwave` row): on the tick a shot spawns, its shooter's
///   velocity loses `recoil_impulse / suit mass` along the centre part's launch direction (its
///   velocity minus the basis's shooter velocity), rounded to whole mm/s, once per shot. Right
///   after `resolveProjectileCollisions`, `applyShockwavePushes` (physics/shockwave.hpp) runs with
///   this tick's rules; its planted-flag pushes join the tick's `unearthPlantedFlags` sum. A
///   shot's energy cost is paid in `step()` (`FireGateInputs::energy_covers`). A part of a shot
///   authored before this tick records every catch-up step after which it is free, not
///   despawning and inside the map; this tick's `applyShockwavePushes` judges those steps (each
///   at its own tick's radius and push, targets moved back along their velocity before this
///   tick's shot recoil, an agent with a `late_frames` entry at that tick tested at that entry)
///   before the part's own sweep, so the targets its caught-up path met, bounces included, are
///   pushed at the produced tick. The recoil and the pushes both change
///   velocities at the produced tick; for a late shot the recoil and a late sweep's push on its
///   owner are also back-dated (see Back-dated late impulses).
/// \detail The marker pass runs after the agent step and before the projectile step, the damage
///   passes and the death prune, so a surviving agent's `look.laser_mark` may name an agent that
///   is killed and pruned later in the same tick. It first sets every agent's `look.laser_mark`:
///   for an agent with armor > 0
///   and laserShown, laserRayAgent(the pass's agents, map, its own id, eyePoint,
///   aimDirFromViewAngles, k_marker_laser_range_mm, k_marker_laser_solid_step_mm); empty for every
///   other agent. All queries read the agents as the pass found them. Then the marker turrets
///   step.
/// \detail Rounds on deployables: on a tick `stepProjectile` reports a contact with a deployable
///   (`impact_solid` indexes past `map.structures` in the tick's solids), that deployable takes
///   `directImpactHitpoints(round's weapon, immovable (std::nullopt), |round velocity before this
///   tick's step|)` (game/direct_hit.hpp): a deployable never moves, so the round's speed is the
///   closing speed and nothing is pushed. It goes through
///   `applyDeployableDamage`, when `damageLands` holds for the owner's team
///   (the round's `spawn.owner_team`) and the deployable's.
///   This holds for every round, bouncing or not, armed or not, shockwave parts included; only a
///   `k_landing` round deals none. A round bouncing against a deployable takes this rule on each
///   contact tick. `events_out->deployable_damage` receives one `DeployableDamageEvent` per direct
///   hit with `removed > 0`. An exploding round's blast damages the deployable separately, with its
///   own events. Blasts are reduced by map cover (applyExplosionForce's `cover_map`, here
///   `&map`), both a bursting round's and each mine of the chain. The movement constraint of the
///   whole step is `effectiveConstraint(prev)`; under the default clamped constraint rounds and
///   bodies are projected onto the slice, so an off-axis `aim_target` takes effect only under free
///   heading (see `MovementConstraint` in unbound/state/rules.hpp and `stepProjectile`). The result
///   does not depend on `map.structure_grid`: the grid only narrows which structures a query visits
///   (physics/solid_set.hpp).
/// \detail `prejudged_agent`: when it names an agent of `prev`, that agent's authored action list
///   is applied with `stepAuthored(..., judge_basis = false)`: its in-time spawns are never
///   basis-judged or re-based: they keep their own basis. Its
///   projectile-id check (`k_bad_projectile_id`), every gate of step() and every other agent are
///   unaffected; a deciding (intents) input of that agent is unaffected. nullopt (the default) or
///   an id no agent of `prev` has changes nothing: the result is exactly that of the call without
///   it. A client's reconciliation replay passes its own agent, whose actions only the server
///   judges; the server, the host and every recorded or hashed path leave it unset.
/// \detail `blind_window_ticks`: entry i is the blind window W of `prev.agents[i]` (see
///   stepAuthored), passed to that agent's stepAuthored when its input is an action list. A
///   missing entry (the span shorter than the agents, or empty, the default) counts as 0; the
///   entry of a deciding agent, and of `prejudged_agent`, has no effect. Server-only input: it is
///   not part of WorldInput, so it is never serialized, recorded or hashed. GameServer::tick
///   passes each authored agent's W of the list it applies; every other caller leaves it empty.
WorldState stepWorld(WorldState const& prev, WorldInput const& input, GameMap const& map,
                     WorldStepTiming* timing_out = nullptr, WorldStepEvents* events_out = nullptr,
                     std::vector<AgentDebugSample>* debug_out = nullptr,
                     std::optional<std::uint64_t> prejudged_agent = std::nullopt,
                     std::span<LateJudgeFrame const> late_frames = {},
                     std::span<std::int64_t const> blind_window_ticks = {});

}  // namespace unbound
