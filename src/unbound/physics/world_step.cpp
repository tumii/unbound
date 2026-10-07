#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>

#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/ballistic_aim.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/explosion.hpp"
#include "src/unbound/physics/flag_step.hpp"
#include "src/unbound/physics/grapple.hpp"
#include "src/unbound/physics/grapple_step.hpp"
#include "src/unbound/physics/midair.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/world/structure_primitive.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"

namespace unbound {

namespace {

// Visual fade window for a rendered explosion burst -- also bounds how long
// a finished explosion is retained in WorldState (the one-shot force was
// applied on its spawn tick; this is purely how long the *visual* keeps
// being published for the render thread to fade it out smoothly).
constexpr std::int64_t k_explosion_visual_lifetime_ns = 350'000'000;  // 350ms

// State<->math boundary conversions for the grapple cast below -- same local per-TU copy
// convention as projectile.cpp/physics_world.cpp/grapple.cpp's own.
Vec3<Length> toLengthVec(Vec3Point<ExactLength> const& p) { return {p.x, p.y, p.z}; }

/// \brief The weapon whose table row a mine blast of `payload` reads (push, payload, source
///   weapon of the event): the hover mine of that payload, `weapon::armThrowWeapon(k_hover,
///   payload)`, for placed (ground) and hover mines alike.
/// \detail A payload no hover mine carries (`k_none`, `k_kinetic`, `k_deployable_protector`, never
///   produced by the sim and rejected by the wire decoder) falls back to the explosive hover mine,
///   so the result always has a `weapon::Explosion` extension.
weapon::WeaponType mineBlastWeapon(weapon::PayloadType payload) {
    weapon::WeaponType const own = weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover, payload);
    return own != weapon::WeaponType::k_none
               ? own
               : weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover,
                                        weapon::PayloadType::k_explosive);
}

std::int64_t microsSince(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() -
                                                                 start)
        .count();
}

AgentInput const k_default_input{};

/// \brief Whether `p` is a hover mine that has settled (its conversion into a mine deployable is
///   due this tick).
bool settledMine(ProjectileState const& p) {
    return projectileBehavior(p) == weapon::ImpactBehavior::k_hover &&
           p.motion == ProjectileMotion::k_hover;
}

/// \brief Advances `round`, spawned late at its authored tick `from`, through every tick from
///   `from` up to but not including `to` (each step with that tick as its clock, against `solids`,
///   no agent judged), so it enters `to` where an in-time spawn would; nullopt when it expires on
///   the way. Stops early once it despawns or a hover mine settles: the round enters `to` in that
///   state, and its despawn, blast or conversion happens at `to`.
std::optional<ProjectileState> catchUpLateRound(ProjectileState round, TickPoint from, TickPoint to,
                                                GameMap const& map,
                                                MovementConstraint const& constraint,
                                                std::span<StructurePrimitive const> solids) {
    for (TickPoint tick = from; tick < to; tick += k_physics_tick_ns * ns) {
        round = stepProjectile(round, map, tick, constraint, solids);
        if (isProjectileExpired(round, tick)) return std::nullopt;
        if (round.should_despawn || settledMine(round)) break;
    }
    return round;
}

/// \brief The aim point agent `i` (stepped to `agent`) decides its spawns toward:
///   `effectiveAimTarget(agent, controls.aim_target)` of its input, or nullopt when its input is an
///   action list (the actions carry their own bases).
std::optional<Vec3Point<ExactLength>> decidingAimTarget(WorldInput const& input, std::size_t i,
                                                        PlayerState const& agent) {
    AgentInput const& in = i < input.agent_inputs.size() ? input.agent_inputs[i] : k_default_input;
    if (!std::holds_alternative<PlayerIntents>(in.decisions)) return std::nullopt;
    return effectiveAimTarget(agent, in.controls.aim_target);
}

}  // namespace

WorldState stepWorld(WorldState const& prev, WorldInput const& input, GameMap const& map,
                     WorldStepTiming* timing_out, WorldStepEvents* events_out,
                     std::vector<AgentDebugSample>* debug_out) {
    auto const tick_start = std::chrono::steady_clock::now();
    MovementConstraint const constraint = effectiveConstraint(prev);
    // Damage/explosion records are always collected locally, regardless of whether the caller
    // wants a copy back (events_out may be null on the client/replay hot path) -- the flag pass
    // below (applyForcedFlagDrops, unearthPlantedFlags) reads them to decide whether a hit or a
    // blast frees a flag, and that physical effect on WorldState must not depend on the caller's
    // own logging choice (events.hpp's own
    // "never affecting the next step" invariant is about events_out's absence never CHANGING
    // stepWorld's result, not about these two vectors never being built at all). Copied into
    // events_out, if present, once nothing later in this tick still needs them.
    std::vector<DamageEvent> local_damage;
    std::vector<DamageEvent>* damage_out = &local_damage;
    std::vector<ExplosionEvent> local_explosions;

    WorldState next;
    next.slice = prev.slice;
    next.constraint = prev.constraint;  // session movement mode is carried forward unchanged
    // Announced match state is server-driven, not stepWorld-driven -- carried
    // forward unchanged like constraint (see WorldState::phase).
    next.phase = prev.phase;
    next.friendly_fire = prev.friendly_fire;
    // The world clock advances by exactly one fixed tick, unconditionally --
    // never derived from any agent's own timestamp: an agent-derived clock
    // lets a respawn reset drag the world clock backwards, making clients
    // reject all later snapshots as stale.
    next.tick = prev.tick + k_physics_tick_ns * ns;

    // Deployables carry forward unchanged before this tick's damage/regen/prune passes below --
    // every alive one is a solid the kernel treats exactly like a map structure this tick (see
    // worldSolids's own doc: map structures first, then one entry per deployable, in order).
    next.deployables = prev.deployables;
    next.next_deployable_id = prev.next_deployable_id;
    // Flags carry forward unchanged before the flag pass below (PLAN-flag), same convention as
    // deployables above.
    next.flags = prev.flags;
    next.flag_return_ns = prev.flag_return_ns;
    std::vector<StructurePrimitive> const solids = worldSolids(map, next.deployables);
    NanosecondI64 const dt = k_physics_tick_ns * ns;

    // Step every agent by its own input (missing input => default/no-keys, the
    // uncontrolled bots).
    auto const agents_start = std::chrono::steady_clock::now();
    next.agents.reserve(prev.agents.size());
    // This tick's per-agent step outputs, parallel to next.agents by index until the death prune
    // at the end of this function (nothing in between adds or removes an agent).
    std::vector<AgentStepOutput> outputs;
    outputs.reserve(prev.agents.size());
    std::vector<AgentDebugSample> debug_samples;
    if (debug_out != nullptr) debug_samples.reserve(prev.agents.size());
    for (std::size_t i = 0; i < prev.agents.size(); ++i) {
        AgentInput const& in =
            i < input.agent_inputs.size() ? input.agent_inputs[i] : k_default_input;
        std::uint8_t const live_owned_placed_count =
            livePlacedCountForArm(next.deployables, prev.agents[i].agent_id,
                                  prev.agents[i].arm.item, prev.agents[i].arm.weapon);
        std::vector<AgentAction> const* const authored_list =
            std::get_if<std::vector<AgentAction>>(&in.decisions);
        AgentStep step_result =
            authored_list != nullptr
                ? stepAuthored(prev.agents[i], in.controls, *authored_list, next.tick, map,
                               constraint, solids, live_owned_placed_count)
                : step(prev.agents[i], in, next.tick, map, constraint, solids,
                       live_owned_placed_count);
        PlayerState stepped = std::move(step_result.state);
        AgentStepOutput& output = step_result.output;
        if (output.impact_hitpoints > 0) {
            std::int32_t const removed =
                applyArmorDamage(stepped, output.impact_hitpoints, next.tick);
            if (removed > 0) {
                Vec3<ExactSpeed> const lost = prev.agents[i].body.velocity - stepped.body.velocity;
                recordDamageDirection(
                    stepped, Vec3<double>{static_cast<double>(lost.x.numerical_value_in(mm / s)),
                                          static_cast<double>(lost.y.numerical_value_in(mm / s)),
                                          static_cast<double>(lost.z.numerical_value_in(mm / s))});
                damage_out->push_back(DamageEvent{stepped.agent_id, stepped.agent_id, removed,
                                                  stepped.body.position, stepped.body.velocity,
                                                  DamageSource::k_environment});
            }
        }
        if (events_out != nullptr) {
            events_out->rejected_actions.insert(events_out->rejected_actions.end(),
                                                output.rejected.begin(), output.rejected.end());
        }
        if (debug_out != nullptr) {
            debug_samples.push_back(AgentDebugSample{stepped.agent_id, step_result.debug});
        }
        next.agents.push_back(std::move(stepped));
        outputs.push_back(std::move(output));
    }
    std::int64_t const agents_step_us = microsSince(agents_start);

    // A melee swing's own event, one per commit -- the local/host sound path's trigger. The wedge
    // visual is drawn from the swing state itself (PlayerState::melee.swing_remaining_ns/
    // melee.swing_yaw/melee.swing_pitch), so a joined client needs none of this to see a remote
    // swing.
    if (events_out != nullptr) {
        for (std::size_t i = 0; i < next.agents.size(); ++i) {
            PlayerState const& agent = next.agents[i];
            if (!outputs[i].melee_committed) continue;
            events_out->melee_swings.push_back(MeleeSwingEvent{
                next.tick, agent.agent_id, agent.body.position, agent.melee.swing_yaw});
        }
    }

    // Carry projectiles forward, dropping the previous tick's despawned/expired
    // ones now. This tick's newly-flagged despawns stay in the output below and
    // are only dropped on the *next* stepWorld, so a freshly-impacted round is
    // still rendered for its impact frame.
    for (ProjectileState const& p : prev.projectiles) {
        if (p.should_despawn || isProjectileExpired(p, prev.tick)) continue;
        next.projectiles.push_back(p);
    }

    auto const projectiles_start = std::chrono::steady_clock::now();
    // Spawn any fired projectiles before stepping, so a just-fired round takes
    // its own first stepProjectile on the tick it was created.
    for (std::size_t i = 0; i < next.agents.size(); ++i) {
        PlayerState& agent = next.agents[i];
        for (AgentAction& fire_action : outputs[i].actions) {
            if (fire_action.kind != ActionKind::k_fire) continue;
            AgentAction* const fire = &fire_action;
            if (std::optional<Vec3Point<ExactLength>> const aim_target =
                    decidingAimTarget(input, i, agent)) {
                fire->first_projectile_id = (agent.agent_id << 32) | agent.projectiles_spawned;
                fire->basis = fireLaunchBasis(
                    agent,
                    ballisticAimTarget(next.agents, map, constraint, agent, fire->slot, *aim_target,
                                       fire->first_projectile_id),
                    fire->first_projectile_id);
            }
            // One fire spawns weapon::describe(weapon).firing.pellets projectiles (1 for every
            // weapon but the shotgun's 6) from the action's basis -- each its own id (consecutive
            // from the action's first id: high half the firer's stable agent id, low half its own
            // spawn counter) and its own FireEvent carrying the muzzle state before this tick's own
            // stepProjectile.
            std::uint8_t const pellets =
                weapon::describe(agent.loadout.weapons[fire->slot]).firing.pellets;
            for (std::uint8_t pellet = 0; pellet < pellets; ++pellet) {
                ProjectileState const fired = spawnFromBasis(agent, *fire, pellet);
                if (events_out != nullptr) {
                    events_out->fires.push_back(FireEvent{fire->tick, fired.owner, fired.id,
                                                          fired.weapon, fired.position,
                                                          fired.velocity});
                }
                std::optional<ProjectileState> const caught_up =
                    catchUpLateRound(fired, fire->tick, next.tick, map, constraint, solids);
                if (caught_up.has_value()) next.projectiles.push_back(*caught_up);
            }
            agent.projectiles_spawned = std::max<std::uint64_t>(
                agent.projectiles_spawned, (fire->first_projectile_id & 0xFFFF'FFFFULL) + pellets);
        }
    }
    // The arm's launch: independent of the fire loop above, so a chaingun burst and an arm
    // launch on the same tick get consecutive projectile ids (both draw from the same per-agent
    // projectiles_spawned counter) and each its own FireEvent -- see
    // AgentStepOutput::throw_released. armPlaces (weapon.hpp) decides whether this is a
    // PLACEMENT (the protector, the marker, or a ground mine: an arm throwable with behavior
    // k_placed) instead of a throw: a protector placement (never a marker's) first destroys the
    // placer's own previous protector, if any (cap replacement, "placing a new one destroys the
    // owner's previous one") -- its own DeployableDestroyedEvent is pushed here, before any later
    // pass this tick, since it is skipped by every one of them once hitpoints <= 0.
    for (std::size_t i = 0; i < next.agents.size(); ++i) {
        PlayerState& agent = next.agents[i];
        for (AgentAction& arm_throw : outputs[i].actions) {
            if (arm_throw.kind != ActionKind::k_arm_throw) continue;
            AgentAction* const thrown_action = &arm_throw;
            std::optional<Vec3Point<ExactLength>> const aim_target =
                decidingAimTarget(input, i, agent);
            if (agent.arm.item == ArmItem::k_flag) {
                if (aim_target.has_value()) {
                    thrown_action->basis = flagThrowLaunchBasis(agent, *aim_target);
                }
                launchFlag(&next, agent, thrown_action->basis, events_out);
                continue;
            }
            if (armPlaces(agent.arm.item, agent.arm.weapon)) {
                DeployableKind const kind = armPlacedKind(agent.arm.item);
                if (aim_target.has_value()) {
                    thrown_action->basis =
                        placementLaunchBasis(agent, *aim_target, agent.look.view_yaw, map, kind);
                }
                std::optional<std::uint64_t> const replaced_owner =
                    kind == DeployableKind::k_protector_turret
                        ? std::optional<std::uint64_t>{agent.agent_id}
                        : std::nullopt;
                if (placementBlocked(kind, thrown_action->basis.origin, next.deployables,
                                     replaced_owner)) {
                    agent.arm.items_ready =
                        std::min<std::uint8_t>(static_cast<std::uint8_t>(agent.arm.items_ready + 1),
                                               armCapacity(agent.suit_type, agent.arm.item));
                    continue;
                }
                if (kind == DeployableKind::k_protector_turret) {
                    for (DeployableState& existing : next.deployables) {
                        if (existing.kind != DeployableKind::k_protector_turret ||
                            existing.owner != agent.agent_id || existing.hitpoints <= 0) {
                            continue;
                        }
                        existing.hitpoints = 0;
                        if (events_out != nullptr) {
                            events_out->deployable_destroyed.push_back(
                                DeployableDestroyedEvent{agent.agent_id, existing.id});
                        }
                    }
                }
                next.deployables.push_back(placedDeployable(kind, agent, thrown_action->basis.yaw,
                                                            thrown_action->basis.origin,
                                                            next.next_deployable_id));
                ++next.next_deployable_id;
                continue;
            }
            if (aim_target.has_value()) {
                thrown_action->basis = throwLaunchBasis(agent, *aim_target);
                thrown_action->first_projectile_id =
                    (agent.agent_id << 32) | agent.projectiles_spawned;
            }
            ProjectileState const thrown = spawnFromBasis(agent, *thrown_action, 0);
            agent.projectiles_spawned =
                std::max<std::uint64_t>(agent.projectiles_spawned,
                                        (thrown_action->first_projectile_id & 0xFFFF'FFFFULL) + 1);
            if (events_out != nullptr) {
                events_out->fires.push_back(FireEvent{thrown_action->tick, thrown.owner, thrown.id,
                                                      thrown.weapon, thrown.position,
                                                      thrown.velocity});
            }
            std::optional<ProjectileState> const caught_up =
                catchUpLateRound(thrown, thrown_action->tick, next.tick, map, constraint, solids);
            if (caught_up.has_value()) next.projectiles.push_back(*caught_up);
        }
    }

    // The grapple's own cast (PLAN-arm-alternatives, extended by PLAN-grapple-physics with a hit
    // kind/target and the rest length the tether pass below reads, and by PLAN-grapple-rope with
    // the k_ground/k_miss outcome split), beside the throw loop above: independent of it
    // (AgentStepOutput::grapple_launched, set by step() on an ArmItem::k_grapple launch, never
    // AgentStepOutput::throw_released), no projectile, no event, no force of its own here -- just
    // the attachment state and the post-cast presentation (grapple.remaining_ns/grapple.miss/
    // grapple.cast_origin) both renderers draw from. `origin` is `grappleMuzzlePoint`
    // (physics/weapon_pose.hpp, PLAN-weapon-presentation) -- the arm-slot launcher's own muzzle, a
    // pure function of `state`/`aim_dir` alone, not the drawn hand (physics/arm_pose.hpp's
    // armPose is presentation only: PLAN-arm-kinematics found stepWorld reading the hand here,
    // which made a purely cosmetic arm retune also move where a grapple cast originates -- fixed
    // by routing through a stable, sim-side muzzle point instead, same idea `throwOrigin` already
    // gave the throw loop above) -- at a first approximation of the aim (the agent's own view
    // angles), refined to the
    // direction that actually passes through `aim_target` from that origin -- the same "correct
    // the muzzle offset" idea projectile.cpp's spawn path uses, falling back to the view-angle
    // direction when the aim point is degenerate relative to the origin (within 1mm). A cast
    // never happens while already attached (step()'s cut rule consumes the throw_held press
    // first), so this never overwrites a live tether mid-flight. `k_attached` sets the rest
    // length and clears any stale miss presentation; `k_ground`/`k_miss` each set their own
    // retract/flyoff timer, miss kind and cast origin (PLAN-grapple-rope's grappleRopeGeometry
    // reads the latter for the k_flying_off polyline).
    for (std::size_t i = 0; i < next.agents.size(); ++i) {
        PlayerState& agent = next.agents[i];
        for (AgentAction& grapple_cast : outputs[i].actions) {
            if (grapple_cast.kind != ActionKind::k_grapple_cast) continue;
            AgentAction* const cast = &grapple_cast;
            if (std::optional<Vec3Point<ExactLength>> const aim_target =
                    decidingAimTarget(input, i, agent)) {
                cast->basis = grappleLaunchBasis(agent, *aim_target);
            }
            Vec3Point<ExactLength> const origin = cast->basis.origin;
            Vec3<double> const aim_dir = basisViewAimDirection(cast->basis);
            GrappleHit const hit = grappleCast(
                origin, aim_dir, extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->range,
                map, solids, next.agents, agent.agent_id, next.flags);
            agent.grapple.target = hit.kind;
            agent.grapple.target_id = hit.target_id;
            agent.grapple.anchor = hit.anchor;
            switch (hit.outcome) {
                case GrappleCastOutcome::k_attached: {
                    Vec3<Length> const owner_center =
                        toLengthVec(agent.body.position) +
                        Vec3<Length>{0.0 * mm, 0.0 * mm,
                                     suit::describe(agent.suit_type).height * 0.5};
                    Length const rest = magnitude(toLengthVec(hit.anchor) - owner_center);
                    agent.grapple.rest_length_mm =
                        static_cast<std::int32_t>(std::llround(rest.numerical_value_in(mm)));
                    agent.grapple.remaining_ns = 0 * ns;
                    agent.grapple.miss = GrappleMissKind::k_none;
                    break;
                }
                case GrappleCastOutcome::k_ground:
                    agent.grapple.rest_length_mm = 0;
                    agent.grapple.remaining_ns =
                        extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->retract;
                    agent.grapple.miss = GrappleMissKind::k_retracting;
                    agent.grapple.cast_origin = origin;
                    break;
                case GrappleCastOutcome::k_miss:
                    agent.grapple.rest_length_mm = 0;
                    agent.grapple.remaining_ns =
                        weapon::describe(weapon::WeaponType::k_grapple).lifetime;
                    agent.grapple.miss = GrappleMissKind::k_flying_off;
                    agent.grapple.cast_origin = origin;
                    break;
            }
        }
    }
    if (events_out != nullptr) {
        for (std::size_t i = 0; i < next.agents.size(); ++i) {
            for (AgentAction const& action : outputs[i].actions) {
                events_out->actions.push_back(AgentActionRecord{next.agents[i].agent_id, action});
            }
        }
    }

    // The protector pass: every alive turret tracks and, on its own cooldown, fires at the
    // closest hostile large projectile within range -- before the projectile step below, so a
    // round fired this tick takes its own first stepProjectile the same as an agent's shot does.
    for (DeployableState& turret : next.deployables) {
        if (turret.kind != DeployableKind::k_protector_turret || turret.hitpoints <= 0) continue;
        ProtectorTick const tick = stepProtector(turret, next.projectiles, next.tick, dt);
        turret = tick.next;
        if (!tick.round.has_value()) continue;
        ProjectileState const& round = *tick.round;
        if (events_out != nullptr) {
            events_out->fires.push_back(FireEvent{next.tick, round.owner, round.id, round.weapon,
                                                  round.position, round.velocity});
        }
        next.projectiles.push_back(round);
    }

    // The marker pass (PLAN-arm-aim-aids): every alive marker turret picks the closest visible
    // hostile agent in range from this tick's post-step agents, turns toward it and marks whichever
    // hostile agent its beam rests on.
    for (DeployableState& marker : next.deployables) {
        if (marker.kind != DeployableKind::k_marker_turret || marker.hitpoints <= 0) continue;
        marker = stepMarker(marker, next.agents, map, dt);
    }

    for (ProjectileState& projectile : next.projectiles) {
        if (projectile.should_despawn || settledMine(projectile)) continue;
        Vec3<ExactSpeed> const v0 = projectile.velocity;
        projectile = stepProjectile(projectile, map, next.tick, constraint, solids);
        if (events_out != nullptr && projectile.bounced_this_tick) {
            events_out->bounces.push_back(BounceEvent{next.tick, projectile.owner, projectile.id,
                                                      projectile.weapon, projectile.position,
                                                      projectile.velocity});
        }
        // A structure impact this tick that lands on a deployable (index past the map's own
        // structures in the shared solids span) deals the same direct-hit damage an agent hit
        // would, using the round's PRE-step velocity -- stepProjectile's own bounce/wall
        // resolution has already redirected/dulled the post-step velocity by the time we get
        // here, which would understate the true impact. A landing (flag) round deals none.
        if (projectileBehavior(projectile) != weapon::ImpactBehavior::k_landing &&
            projectile.impact_solid >= 0 &&
            static_cast<std::size_t>(projectile.impact_solid) >= map.structures.size()) {
            std::size_t const deployable_index =
                static_cast<std::size_t>(projectile.impact_solid) - map.structures.size();
            if (deployable_index < next.deployables.size()) {
                DeployableState& deployable = next.deployables[deployable_index];
                std::uint8_t const owner_team = teamOfAgent(next.agents, projectile.owner);
                if (damageLands(owner_team, deployable.team_id, next.friendly_fire)) {
                    std::int32_t const removed = applyDeployableDamage(
                        deployable, projectileImpactDamage(projectile, Vec3<Speed>{v0}), next.tick);
                    if (events_out != nullptr && removed > 0) {
                        events_out->deployable_damage.push_back(
                            DeployableDamageEvent{projectile.owner, deployable.id, removed});
                    }
                }
            }
        }
    }
    carryAttachedProjectiles(next.agents, &next.projectiles);
    std::int64_t const projectiles_step_us = microsSince(projectiles_start);

    // Mine conversion: a thrown hover mine that just settled (stepProjectile set motion to
    // k_hover this tick) becomes a mine deployable instead of ever surviving as a projectile --
    // no k_hover projectile is left standing past this point. Vector order, so minted ids ascend
    // in that same order.
    for (ProjectileState const& p : next.projectiles) {
        if (!settledMine(p)) continue;
        if (events_out != nullptr) {
            events_out->despawns.push_back(
                DespawnEvent{next.tick, p.owner, p.id, p.weapon, p.position});
        }
        next.deployables.push_back(mineFromProjectile(p, next.next_deployable_id));
        ++next.next_deployable_id;
    }
    std::erase_if(next.projectiles, settledMine);

    auto const collision_start = std::chrono::steady_clock::now();
    // A swing lands the tick it commits -- resolved before the projectile pass, so melee and a
    // simultaneous shot both land on the same tick they're each requested.
    resolveMeleeHits(&next.agents, outputs, next.tick, damage_out, next.friendly_fire);
    // owner is a stable agent id, so the self-collision grace applies to
    // the firer only; agents also push apart from each other.
    resolveProjectileCollisions(
        &next.agents, next.tick, &next.projectiles, damage_out, next.friendly_fire,
        events_out != nullptr ? &events_out->attaches : nullptr, next.flags);
    resolveAgentCollisions(&next.agents, prev.agents, next.tick, damage_out, next.friendly_fire);
    std::int64_t const collision_resolve_us = microsSince(collision_start);

    // The grapple tether pass (PLAN-grapple-physics, wrap/unwrap added by PLAN-grapple-rope):
    // after resolveAgentCollisions so it sees this tick's final positions, before the mine pass --
    // velocity-only, so the next tick's step() integrates and resolves collisions as usual (the
    // positional drift of a velocity-level rope constraint is removed by the hard-stop's
    // Baumgarte bias term instead). `solids` is the same span the cast above already built, so a
    // deployable placed/destroyed earlier this tick is wrapped around exactly as a map structure.
    applyGrappleTethers(&next, k_physics_tick, solids);

    // Mine pass: every live mine arms/detonates against this tick's final agent positions (after
    // melee/projectile/agent collisions above have all resolved). A detonating mine is only
    // zeroed here -- the actual blast is the mine-chain sub-pass of the explosion pass below, so
    // a mine zeroed by direct damage earlier this tick (the structure-impact pass, or a
    // protector's own round) explodes through that exact same path.
    for (DeployableState& mine : next.deployables) {
        if (mine.kind != DeployableKind::k_mine || mine.hitpoints <= 0) continue;
        MineTick const tick = stepMine(mine, next.agents, next.tick, dt);
        mine = tick.next;
        if (tick.detonate) mine.hitpoints = 0;
    }

    // Bounds: a deployable placed/settled/found outside the map's effective play bounds this
    // tick is destroyed without a blast (killer 0 -- environmental, not attributable to any
    // agent) and marked suppressed so the mine-chain sub-pass below never detonates it. Already-
    // dead deployables (an earlier pass this tick, e.g. the protector cap-replacement above)
    // are skipped so they don't get a second DeployableDestroyedEvent.
    std::vector<bool> deployable_suppressed(next.deployables.size(), false);
    PlayBoundsMm const play_bounds = effectivePlayBounds(map);
    for (std::size_t i = 0; i < next.deployables.size(); ++i) {
        DeployableState& deployable = next.deployables[i];
        if (deployable.hitpoints <= 0) continue;
        if (boundsContain(play_bounds, static_cast<double>(toMillimeters(deployable.center.x)),
                          static_cast<double>(toMillimeters(deployable.center.y)))) {
            continue;
        }
        deployable.hitpoints = 0;
        deployable_suppressed[i] = true;
        if (events_out != nullptr) {
            events_out->deployable_destroyed.push_back(DeployableDestroyedEvent{0, deployable.id});
        }
    }

    // Any projectile flagged for despawn this tick spawns its explosion (if its
    // kind has one) and applies the one-shot blast to every agent before it's
    // pruned (below, on the next tick's carry-forward).
    next.explosions = prev.explosions;
    for (ProjectileState const& p : next.projectiles) {
        if (!p.should_despawn) continue;
        if (events_out != nullptr) {
            events_out->despawns.push_back(
                DespawnEvent{next.tick, p.owner, p.id, p.weapon, p.position});
        }
        ProjectileYieldProperties const yield_props = yieldPropertiesForWeapon(p.weapon);
        if (!yield_props.has_explosion) continue;

        Explosion explosion;
        explosion.position = p.position;
        explosion.source_weapon = p.weapon;
        explosion.spawn_timestamp = next.tick;
        local_explosions.push_back(
            ExplosionEvent{next.tick, p.owner, p.id, explosion.source_weapon, explosion.position});
        std::vector<DeployableDamageEvent>* deployable_damage_out =
            events_out != nullptr ? &events_out->deployable_damage : nullptr;
        std::size_t const first = damage_out->size();
        std::optional<std::uint64_t> const struck = p.struck_agent;
        std::uint64_t const owner = p.owner;
        weapon::WeaponType const fired_by = p.weapon;
        applyExplosionForce(explosion, yield_props.explosion_peak_impulse,
                            yield_props.explosion_explosive_damage, p.owner, p.owner_team,
                            &next.agents, &next.projectiles, damage_out, next.friendly_fire,
                            &next.deployables, deployable_damage_out);
        next.explosions.push_back(explosion);
        if (!struck.has_value()) continue;
        auto const target = std::ranges::find(next.agents, *struck, &PlayerState::agent_id);
        if (target == next.agents.end()) continue;
        std::uint8_t const owner_team = teamOfAgent(next.agents, owner);
        for (std::size_t e = first; e < damage_out->size(); ++e) {
            DamageEvent& event = (*damage_out)[e];
            if (event.source != DamageSource::k_explosion || event.target_agent != *struck) {
                continue;
            }
            event.midair = event.amount > 0 && isMidairHit(HitDelivery::k_own_contact_blast,
                                                           fired_by, owner, owner_team, *target);
        }
    }

    // Mine chain reactions: repeat over next.deployables until a full sweep finds nothing new --
    // a mine at hitpoints <= 0 (from any source this tick: a direct structure-impact hit above,
    // its own stepMine detonation just above, or another mine's blast in this very loop), not
    // suppressed (the bounds pass above) and not yet detonated, explodes with the yield of the
    // hover mine of its own stored payload (mineBlastWeapon).
    // applyExplosionForce's deployable pass skips any deployable already at hitpoints <= 0, so a
    // chain reaction can zero but never re-damage a mine that has already gone off.
    std::vector<bool> mine_detonated(next.deployables.size(), false);
    bool mine_chain_progressed = true;
    while (mine_chain_progressed) {
        mine_chain_progressed = false;
        for (std::size_t i = 0; i < next.deployables.size(); ++i) {
            DeployableState const& mine = next.deployables[i];
            if (mine.kind != DeployableKind::k_mine || mine.hitpoints > 0) continue;
            if (deployable_suppressed[i] || mine_detonated[i]) continue;
            mine_detonated[i] = true;
            mine_chain_progressed = true;

            Explosion explosion;
            explosion.position = mine.center;
            explosion.source_weapon = mineBlastWeapon(mine.payload);
            explosion.spawn_timestamp = next.tick;
            local_explosions.push_back(ExplosionEvent{next.tick, mine.owner,
                                                      deployableProjectileId(mine.id, 0),
                                                      explosion.source_weapon, explosion.position});
            ProjectileYieldProperties const mine_yield =
                yieldPropertiesForWeapon(explosion.source_weapon);
            std::vector<DeployableDamageEvent>* deployable_damage_out =
                events_out != nullptr ? &events_out->deployable_damage : nullptr;
            applyExplosionForce(explosion, mine_yield.explosion_peak_impulse,
                                mine_yield.explosion_explosive_damage, mine.owner, mine.team_id,
                                &next.agents, &next.projectiles, damage_out, next.friendly_fire,
                                &next.deployables, deployable_damage_out);
            next.explosions.push_back(explosion);
        }
    }

    std::erase_if(next.explosions, [&](Explosion const& e) {
        return toNanos(next.tick - e.spawn_timestamp) >= k_explosion_visual_lifetime_ns;
    });

    // Shield regen runs after this tick's damage, so a hit this tick closes the gate this tick --
    // the same order as an agent's own step().
    for (DeployableState& deployable : next.deployables) {
        deployable = stepDeployableShield(deployable, next.tick);
    }

    // A deployable drained to 0 hitpoints is pruned; the killer is the source of the LAST
    // DeployableDamageEvent this tick naming it, or 0 if none landed this tick (e.g. it was
    // already at 0 from an earlier tick's rounding, though applyDeployableDamage floors at 0 so
    // that cannot actually happen today -- kept for symmetry with the agent death attribution
    // above). Skips any id already named in events_out->deployable_destroyed this tick -- the
    // protector cap-replacement pass and the bounds pass each push their own event immediately,
    // ahead of every later pass this tick, so this loop must not double-report them.
    if (events_out != nullptr) {
        for (DeployableState const& deployable : next.deployables) {
            if (deployable.hitpoints > 0) continue;
            bool already_named = false;
            for (DeployableDestroyedEvent const& e : events_out->deployable_destroyed) {
                if (e.deployable_id == deployable.id) {
                    already_named = true;
                    break;
                }
            }
            if (already_named) continue;
            std::uint64_t killer = 0;
            for (auto it = events_out->deployable_damage.rbegin();
                 it != events_out->deployable_damage.rend(); ++it) {
                if (it->deployable_id == deployable.id) {
                    killer = it->source_owner;
                    break;
                }
            }
            events_out->deployable_destroyed.push_back(
                DeployableDestroyedEvent{killer, deployable.id});
        }
    }
    std::erase_if(next.deployables, [](DeployableState const& d) { return d.hitpoints <= 0; });

    // The flag pass (PLAN-flag, PLAN-flag-as-projectile): the forced drops of this tick's direct
    // hits (PLAN-shock-payload-flag-drop) and the overcharge drops (PLAN-overcharge-state) launch
    // their flag projectiles after every blast of the tick, so none of them pushes a flag it has
    // just freed; advanceFlags then mirrors/plants flying flags, drops the flags of dead carriers
    // and runs the return timers; unearthPlantedFlags lets this tick's blasts free planted flags;
    // resolveFlagTouches does the grabs/returns/captures -- every tick in every mode (a map with no
    // flag stands leaves next.flags empty and every call a no-op), before the death-attribution
    // block below so a carrier that died this tick already has its flag dropped (with its arm
    // restored) by the time that death is attributed and its body pruned.
    applyForcedFlagDrops(&next, local_damage, events_out);
    dropFlagsOfOverchargedCarriers(&next, events_out);
    advanceFlags(&next, map, dt, events_out);
    unearthPlantedFlags(&next, local_explosions);
    resolveFlagTouches(&next, events_out);

    // An agent drained to 0 armor is dead -- remove its capsule, the EGO
    // INCLUDED: "I have no body" is the app's death signal (the published
    // LocalPlayerView::has_body drives the respawn picker). Respawn re-adds by
    // stable id (resetAgent), and owners are stable agent ids, so removal never
    // invalidates a projectile.
    // Attribute each death before pruning: the killer is the source of the
    // LAST damage that landed on the victim this tick (== victim for a
    // self/environment kill). All damage flows through applyDamage's events,
    // so every armor<=0 death this tick has at least one -- with real (> 0)
    // amount: a zero-amount event (a flag-forcing shock hit on an empty-energy
    // target, PLAN-shock-payload-flag-drop fix round 2) never removed any armor, so it
    // must never win attribution over a real hit that actually did.
    if (events_out != nullptr) {
        for (PlayerState const& agent : next.agents) {
            if (agent.vitals.armor > 0) continue;
            std::uint64_t killer = agent.agent_id;
            DamageSource cause = DamageSource::k_environment;
            weapon::WeaponType fired_by = weapon::WeaponType::k_none;
            bool midair = false;
            for (auto it = local_damage.rbegin(); it != local_damage.rend(); ++it) {
                if (it->target_agent == agent.agent_id && it->amount > 0) {
                    killer = it->source_owner;
                    cause = it->source;
                    fired_by = it->weapon;
                    midair = it->midair;
                    break;
                }
            }
            events_out->deaths.push_back(
                DeathEvent{killer, agent.agent_id, cause, fired_by, midair});
        }
        events_out->damage = std::move(local_damage);
        events_out->explosions = std::move(local_explosions);
    }
    if (debug_out != nullptr) {
        debug_out->clear();
        for (std::size_t i = 0; i < next.agents.size(); ++i) {
            if (next.agents[i].vitals.armor > 0) debug_out->push_back(debug_samples[i]);
        }
    }
    std::erase_if(next.agents, [](PlayerState const& a) { return a.vitals.armor <= 0; });

    if (timing_out != nullptr) {
        timing_out->agents_step_us = agents_step_us;
        timing_out->projectiles_step_us = projectiles_step_us;
        timing_out->collision_resolve_us = collision_resolve_us;
        timing_out->total_us = microsSince(tick_start);
        timing_out->agent_count = static_cast<int>(next.agents.size());
        timing_out->projectile_count = static_cast<int>(next.projectiles.size());
    }
    return next;
}

}  // namespace unbound
