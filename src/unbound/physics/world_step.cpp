#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/explosion.hpp"
#include "src/unbound/physics/flag_step.hpp"
#include "src/unbound/physics/grapple.hpp"
#include "src/unbound/physics/grapple_step.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/shock.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/world/structure_primitive.hpp"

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

Vec3Point<ExactLength> toExactLengthPoint(Vec3<Length> const& v) {
    return {static_cast<std::int64_t>(std::llround(v.x.numerical_value_in(mm))) * mm,
            static_cast<std::int64_t>(std::llround(v.y.numerical_value_in(mm))) * mm,
            static_cast<std::int64_t>(std::llround(v.z.numerical_value_in(mm))) * mm};
}

// Runtime SuitType -> the right monomorphic step<Suit>/spawnFiredProjectile
// instantiation. Value dispatch (no vtable), per the CRTP PhysicsEntity
// convention -- the same call-site switch other physics TUs keep their own
// copies of (collisionVolumeForSuitType, etc.).
PlayerState stepAnySuit(PlayerState const& state, PlayerInputState const& input, GameMap const& map,
                        MovementConstraint const& constraint,
                        std::span<StructurePrimitive const> solids,
                        std::uint8_t live_owned_mines_count) {
    switch (state.suit_type) {
        case SuitType::k_light:
            return step(state, input, map, LightSuit{}, constraint, solids, live_owned_mines_count);
        case SuitType::k_medium:
            return step(state, input, map, MediumSuit{}, constraint, solids,
                        live_owned_mines_count);
        case SuitType::k_heavy:
            return step(state, input, map, HeavySuit{}, constraint, solids, live_owned_mines_count);
    }
    return step(state, input, map, LightSuit{}, constraint, solids, live_owned_mines_count);
}

ProjectileState spawnFiredAnySuit(PlayerState const& state, PlayerInputState const& input,
                                  MovementConstraint const& constraint, std::size_t pellet_index) {
    switch (state.suit_type) {
        case SuitType::k_light:
            return spawnFiredProjectile(state, input, LightSuit{}, constraint, pellet_index);
        case SuitType::k_medium:
            return spawnFiredProjectile(state, input, MediumSuit{}, constraint, pellet_index);
        case SuitType::k_heavy:
            return spawnFiredProjectile(state, input, HeavySuit{}, constraint, pellet_index);
    }
    return spawnFiredProjectile(state, input, LightSuit{}, constraint, pellet_index);
}

ProjectileState spawnThrownAnySuit(PlayerState const& state, PlayerInputState const& input,
                                   MovementConstraint const& constraint) {
    switch (state.suit_type) {
        case SuitType::k_light:
            return spawnThrownProjectile(state, input, LightSuit{}, constraint);
        case SuitType::k_medium:
            return spawnThrownProjectile(state, input, MediumSuit{}, constraint);
        case SuitType::k_heavy:
            return spawnThrownProjectile(state, input, HeavySuit{}, constraint);
    }
    return spawnThrownProjectile(state, input, LightSuit{}, constraint);
}

std::int64_t microsSince(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() -
                                                                 start)
        .count();
}

PlayerInputState const k_default_input{};

}  // namespace

WorldState stepWorld(WorldState const& prev, WorldInput const& input, GameMap const& map,
                     WorldStepTiming* timing_out, WorldStepEvents* events_out) {
    auto const tick_start = std::chrono::steady_clock::now();
    Slice const& slice = prev.slice;
    // The movement constraint threaded into each agent's step(). `slice` stays
    // the single source of truth for the clamped plane (projectiles + render
    // read it too), so a clamped session rebinds the constraint to it here; an
    // unclamped (free-heading) session drops the plane entirely.
    MovementConstraint const constraint =
        prev.constraint.clamped() ? clampedTo(slice) : freeHeading();
    // Damage/explosion records are always collected locally, regardless of whether the caller
    // wants a copy back (events_out may be null on the client/replay hot path) -- the flag pass
    // below (applyFlagHits) reads them to decide whether a hit moves a flag, and that physical
    // effect on WorldState must not depend on the caller's own logging choice (events.hpp's own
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
    for (std::size_t i = 0; i < prev.agents.size(); ++i) {
        PlayerInputState const& in =
            i < input.agent_inputs.size() ? input.agent_inputs[i] : k_default_input;
        std::uint8_t const live_owned_mines_count =
            liveMineCountForOwner(next.deployables, prev.agents[i].agent_id);
        PlayerState stepped =
            stepAnySuit(prev.agents[i], in, map, constraint, solids, live_owned_mines_count);
        // Agent clocks are slaved to the world clock: a freshly (re)spawned
        // agent whose stamp disagrees is snapped into lockstep on its first
        // step, so per-agent time can never drift from the world tick again.
        stepped.timestamp = next.tick;
        if (stepped.impact_hitpoints_this_tick > 0) {
            std::int32_t const removed =
                applyArmorDamage(stepped, stepped.impact_hitpoints_this_tick, next.tick);
            if (removed > 0) {
                Vec3<ExactSpeed> const lost = prev.agents[i].velocity - stepped.velocity;
                recordDamageDirection(
                    stepped, Vec3<double>{static_cast<double>(lost.x.numerical_value_in(mm / s)),
                                          static_cast<double>(lost.y.numerical_value_in(mm / s)),
                                          static_cast<double>(lost.z.numerical_value_in(mm / s))});
                damage_out->push_back(DamageEvent{
                    stepped.agent_id, stepped.agent_id, removed, stepped.position, stepped.velocity,
                    0.0 * kg, DamageSource::k_environment, weapon::ProjectileType::k_ball});
            }
        }
        next.agents.push_back(std::move(stepped));
    }
    std::int64_t const agents_step_us = microsSince(agents_start);

    // A melee swing's own event, one per commit -- the local/host sound path's trigger. The wedge
    // visual is drawn from the swing state itself (PlayerState::melee_swing_remaining_ns/
    // melee_swing_yaw/melee_swing_pitch), so a joined client needs none of this to see a remote
    // swing.
    if (events_out != nullptr) {
        for (PlayerState const& agent : next.agents) {
            if (!agent.melee_requested_this_tick) continue;
            events_out->melee_swings.push_back(
                MeleeSwingEvent{next.tick, agent.agent_id, agent.position, agent.melee_swing_yaw});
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
        if (!agent.fire_requested_this_tick) continue;
        PlayerInputState const& in =
            i < input.agent_inputs.size() ? input.agent_inputs[i] : k_default_input;
        // One fire request spawns weapon::describe(currentWeapon(agent)).firing.pellets projectiles
        // (1 for every weapon but the shotgun's 6) -- each its own id (consecutive, off the same
        // per-agent counter) and its own FireEvent.
        std::uint8_t const pellets = weapon::describe(currentWeapon(agent)).firing.pellets;
        for (std::uint8_t pellet = 0; pellet < pellets; ++pellet) {
            ProjectileState fired = spawnFiredAnySuit(agent, in, constraint, pellet);
            // Deterministic, owner-scoped id: high half is the firer's stable
            // agent id, low half its own spawn counter -- unique across owners and
            // reproducible from the input stream.
            fired.owner = agent.agent_id;
            fired.owner_team = agent.team_id;
            fired.id = (agent.agent_id << 32) | agent.projectiles_spawned;
            ++agent.projectiles_spawned;
            // A fire event carries the muzzle state (before this tick's own
            // stepProjectile), enough to reconstruct + sound the shot.
            if (events_out != nullptr) {
                events_out->fires.push_back(FireEvent{next.tick, fired.owner, fired.id, fired.kind,
                                                      firingWeapon(fired.kind, fired.weapon),
                                                      fired.position, fired.velocity});
            }
            next.projectiles.push_back(fired);
        }
    }
    // The arm's launch: independent of the fire loop above, so a chaingun burst and an arm
    // launch on the same tick get consecutive projectile ids (both draw from the same per-agent
    // projectiles_spawned counter) and each its own FireEvent -- see
    // PlayerState::throw_requested_this_tick. armPlaces (weapon.hpp) decides whether this is a
    // PLACEMENT (the protector, or a grenade with chassis == k_ground_mine) instead of today's
    // throw: a protector placement first destroys the placer's own previous protector, if any
    // (cap replacement, "placing a new one destroys the owner's previous one") -- its own
    // DeployableDestroyedEvent is pushed here, before any later pass this tick, since it is
    // skipped by every one of them once hitpoints <= 0.
    for (std::size_t i = 0; i < next.agents.size(); ++i) {
        PlayerState& agent = next.agents[i];
        if (!agent.throw_requested_this_tick) continue;
        PlayerInputState const& in =
            i < input.agent_inputs.size() ? input.agent_inputs[i] : k_default_input;
        if (agent.arm_item == ArmItem::k_flag) {
            launchFlag(&next, agent, in, events_out);
            continue;
        }
        if (armPlaces(agent.arm_item, agent.grenade)) {
            DeployableKind const kind = agent.arm_item == ArmItem::k_protector_turret
                                            ? DeployableKind::k_protector_turret
                                            : DeployableKind::k_mine;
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
            Vec3Point<ExactLength> const center = deployPlacement(agent, in, map, kind);
            next.deployables.push_back(
                placedDeployable(kind, agent, in, center, next.next_deployable_id));
            ++next.next_deployable_id;
            continue;
        }
        ProjectileState thrown = spawnThrownAnySuit(agent, in, constraint);
        thrown.owner = agent.agent_id;
        thrown.owner_team = agent.team_id;
        thrown.id = (agent.agent_id << 32) | agent.projectiles_spawned;
        ++agent.projectiles_spawned;
        if (events_out != nullptr) {
            events_out->fires.push_back(FireEvent{next.tick, thrown.owner, thrown.id, thrown.kind,
                                                  firingWeapon(thrown.kind, thrown.weapon),
                                                  thrown.position, thrown.velocity});
        }
        next.projectiles.push_back(thrown);
    }

    // The grapple's own cast (PLAN-arm-alternatives, extended by PLAN-grapple-physics with a hit
    // kind/target and the rest length the tether pass below reads, and by PLAN-grapple-rope with
    // the k_ground/k_miss outcome split), beside the throw loop above: independent of it
    // (agent.grapple_requested_this_tick, set by step() on an ArmItem::k_grapple launch, never
    // agent.throw_requested_this_tick), no projectile, no event, no force of its own here -- just
    // the attachment state and the post-cast presentation (grapple_remaining_ns/grapple_miss/
    // grapple_cast_origin) both renderers draw from. `origin` is `grappleMuzzlePoint`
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
        if (!agent.grapple_requested_this_tick) continue;
        PlayerInputState const& in =
            i < input.agent_inputs.size() ? input.agent_inputs[i] : k_default_input;
        Vec3<double> const view_aim_dir = aimDirFromViewAngles(agent);
        Vec3<Length> const origin = grappleMuzzlePoint(agent, view_aim_dir);
        Vec3<Length> const to_aim = toLengthVec(in.aim_target) - origin;
        Vec3<double> const aim_dir =
            magnitude(to_aim) < 1.0 * mm ? view_aim_dir : normalized(to_aim);
        GrappleHit const hit = grappleCast(toExactLengthPoint(origin), aim_dir, k_grapple_range_mm,
                                           map, solids, next.agents, agent.agent_id, next.flags);
        agent.grapple_target = hit.kind;
        agent.grapple_target_id = hit.target_id;
        agent.grapple_anchor = hit.anchor;
        switch (hit.outcome) {
            case GrappleCastOutcome::k_attached: {
                Vec3<Length> const owner_center =
                    toLengthVec(agent.position) +
                    Vec3<Length>{0.0 * mm, 0.0 * mm, suitHeightMm(agent.suit_type) * 0.5};
                Length const rest = magnitude(toLengthVec(hit.anchor) - owner_center);
                agent.grapple_rest_length_mm =
                    static_cast<std::int32_t>(std::llround(rest.numerical_value_in(mm)));
                agent.grapple_remaining_ns = 0 * ns;
                agent.grapple_miss = GrappleMissKind::k_none;
                break;
            }
            case GrappleCastOutcome::k_ground:
                agent.grapple_rest_length_mm = 0;
                agent.grapple_remaining_ns = k_grapple_retract_ns;
                agent.grapple_miss = GrappleMissKind::k_retracting;
                agent.grapple_cast_origin = toExactLengthPoint(origin);
                break;
            case GrappleCastOutcome::k_miss:
                agent.grapple_rest_length_mm = 0;
                agent.grapple_remaining_ns = k_grapple_line_ns;
                agent.grapple_miss = GrappleMissKind::k_flying_off;
                agent.grapple_cast_origin = toExactLengthPoint(origin);
                break;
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
            events_out->fires.push_back(FireEvent{next.tick, round.owner, round.id, round.kind,
                                                  firingWeapon(round.kind, round.weapon),
                                                  round.position, round.velocity});
        }
        next.projectiles.push_back(round);
    }

    for (ProjectileState& projectile : next.projectiles) {
        Vec3<ExactSpeed> const v0 = projectile.velocity;
        projectile = stepProjectile(projectile, map, next.tick, constraint, solids);
        // A structure impact this tick that lands on a deployable (index past the map's own
        // structures in the shared solids span) deals the same direct-hit damage an agent hit
        // would, using the round's PRE-step velocity -- stepProjectile's own bounce/wall
        // resolution has already redirected/dulled the post-step velocity by the time we get
        // here, which would understate the true impact.
        if (projectile.impact_solid >= 0 &&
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
    std::int64_t const projectiles_step_us = microsSince(projectiles_start);

    // Mine conversion: a thrown k_mine grenade that just settled (stepProjectile set motion to
    // k_hover this tick) becomes a mine deployable instead of ever surviving as a projectile --
    // no k_hover projectile is left standing past this point. Vector order, so minted ids ascend
    // in that same order.
    for (ProjectileState const& p : next.projectiles) {
        if (p.kind != weapon::ProjectileType::k_grenade ||
            p.chassis != weapon::ImpactBehavior::k_hover || p.motion != ProjectileMotion::k_hover) {
            continue;
        }
        if (events_out != nullptr) {
            events_out->despawns.push_back(DespawnEvent{
                next.tick, p.owner, p.id, p.kind, firingWeapon(p.kind, p.weapon), p.position});
        }
        next.deployables.push_back(mineFromProjectile(p, next.next_deployable_id));
        ++next.next_deployable_id;
    }
    std::erase_if(next.projectiles, [](ProjectileState const& p) {
        return p.kind == weapon::ProjectileType::k_grenade &&
               p.chassis == weapon::ImpactBehavior::k_hover &&
               p.motion == ProjectileMotion::k_hover;
    });

    auto const collision_start = std::chrono::steady_clock::now();
    // A swing lands the tick it commits -- resolved before the projectile pass, so melee and a
    // simultaneous shot both land on the same tick they're each requested.
    resolveMeleeHits(&next.agents, next.tick, damage_out, next.friendly_fire);
    // owner is a stable agent id, so the self-collision grace applies to
    // the firer only; agents also push apart from each other.
    resolveProjectileCollisions(&next.agents, next.tick, &next.projectiles, damage_out,
                                next.friendly_fire);
    // A kinetic/shock grenade's direct hit on a flag carrier forces the drop right away (PLAN-
    // shock-payload-flag-drop) -- before resolveProjectileFlagHits/advanceFlags, so the newly
    // k_flying flag is stepped by this same tick's advanceFlags rather than a tick late.
    applyForcedFlagDrops(&next, local_damage, events_out);
    // A round still live after the agent/terrain pass above (PLAN-flag) can still hit a
    // k_flying/k_dropped flag this same tick -- consumed exactly like a terrain impact; see
    // resolveProjectileFlagHits's own doc. next.flags is still this tick's carried-forward
    // (pre-advanceFlags) positions here, same convention as the agent capsules just resolved.
    resolveProjectileFlagHits(&next.projectiles, next.flags, damage_out);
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
            events_out->despawns.push_back(DespawnEvent{
                next.tick, p.owner, p.id, p.kind, firingWeapon(p.kind, p.weapon), p.position});
        }
        ProjectileYieldProperties const yield_props =
            yieldPropertiesForWeapon(firingWeapon(p.kind, p.weapon));
        if (!yield_props.has_explosion) continue;

        Explosion explosion;
        explosion.position = p.position;
        explosion.radius_mm = yield_props.explosion_radius_mm;
        explosion.source_projectile_kind = p.kind;
        explosion.source_weapon = firingWeapon(p.kind, p.weapon);
        explosion.spawn_timestamp = next.tick;
        explosion.damage_percent = p.damage_percent;
        // A kinetic grenade's payload boosts the blast's knockback (CSV "half damage, double
        // knockback") -- damage_percent above already carries the halved value (set at spawn,
        // spawnThrownProjectile/the table's own halved row, PLAN-night1-launcher-kinetic), so only
        // the impulse side needs the payload check here. A thrown kinetic grenade (the arm's own
        // throw, weapon::isArmThrowable(weapon)) keeps the full 200; a FIRED kinetic round (the
        // thumper, any grenade launcher) is instead capped at kineticImpulsePercent's own
        // k_fired_kinetic_push_cap_vs_disc of a disc blast's peak impulse -- see that function's
        // own doc. A shock grenade's payload instead halves it (k_shock_impulse_percent, "drop
        // without extra impulse"); explosion.payload carries the payload itself onward so
        // applyExplosionForce's shock damage rule applies (k_explosive for every non-grenade
        // kind, unaffected).
        explosion.payload = p.kind == weapon::ProjectileType::k_grenade
                                ? p.payload
                                : weapon::PayloadType::k_explosive;
        explosion.impulse_percent = 100;
        if (p.kind == weapon::ProjectileType::k_grenade) {
            if (p.payload == weapon::PayloadType::k_impulse) {
                bool const thrown = weapon::isArmThrowable(p.weapon);
                double const disc_peak_mm_s =
                    yieldPropertiesForWeapon(weapon::WeaponType::k_disc_launcher_s)
                        .explosion_peak_impulse.numerical_value_in(kg * mm / s);
                double const grenade_peak_mm_s =
                    yield_props.explosion_peak_impulse.numerical_value_in(kg * mm / s);
                explosion.impulse_percent =
                    kineticImpulsePercent(thrown, disc_peak_mm_s, grenade_peak_mm_s);
            } else if (p.payload == weapon::PayloadType::k_shock) {
                explosion.impulse_percent = k_shock_impulse_percent;
            }
        }
        local_explosions.push_back(ExplosionEvent{next.tick, p.owner, p.id, p.kind,
                                                  explosion.source_weapon, explosion.position,
                                                  explosion.impulse_percent, explosion.payload});
        std::vector<DeployableDamageEvent>* deployable_damage_out =
            events_out != nullptr ? &events_out->deployable_damage : nullptr;
        applyExplosionForce(explosion, yield_props.explosion_peak_impulse,
                            yield_props.explosion_peak_damage, p.owner, p.owner_team, &next.agents,
                            &next.projectiles, damage_out, next.friendly_fire, &next.deployables,
                            deployable_damage_out);
        next.explosions.push_back(explosion);
    }

    // Mine chain reactions: repeat over next.deployables until a full sweep finds nothing new --
    // a mine at hitpoints <= 0 (from any source this tick: a direct structure-impact hit above,
    // its own stepMine detonation just above, or another mine's blast in this very loop), not
    // suppressed (the bounds pass above) and not yet detonated, explodes with the grenade yield
    // and its own stored payload/damage_percent. applyExplosionForce's deployable pass skips any
    // deployable already at hitpoints <= 0, so a chain reaction can zero but never re-damage a
    // mine that has already gone off.
    ProjectileYieldProperties const grenade_yield =
        yieldPropertiesForWeapon(weapon::k_default_arm_throw);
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
            explosion.radius_mm = grenade_yield.explosion_radius_mm;
            explosion.source_projectile_kind = weapon::ProjectileType::k_mine;
            explosion.source_weapon =
                armThrowWeapon(GrenadeSpec{weapon::ImpactBehavior::k_hover, mine.payload});
            explosion.spawn_timestamp = next.tick;
            explosion.damage_percent = mine.damage_percent;
            explosion.payload = mine.payload;
            explosion.impulse_percent = 100;
            if (mine.payload == weapon::PayloadType::k_impulse) {
                explosion.impulse_percent = 200;
            } else if (mine.payload == weapon::PayloadType::k_shock) {
                explosion.impulse_percent = k_shock_impulse_percent;
            }
            local_explosions.push_back(
                ExplosionEvent{next.tick, mine.owner, deployableProjectileId(mine.id, 0),
                               explosion.source_projectile_kind, explosion.source_weapon,
                               explosion.position, explosion.impulse_percent, explosion.payload});
            std::vector<DeployableDamageEvent>* deployable_damage_out =
                events_out != nullptr ? &events_out->deployable_damage : nullptr;
            applyExplosionForce(explosion, grenade_yield.explosion_peak_impulse,
                                grenade_yield.explosion_peak_damage, mine.owner, mine.team_id,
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

    // The flag pass (PLAN-flag): carry/flight/grounding/timed-return, then this tick's own
    // projectile/explosion hits (applyFlagHits), then this tick's grabs/returns/captures -- runs
    // every tick in every mode (a map with no flag stands leaves next.flags empty and every call a
    // no-op), before the death-attribution block below so a carrier that died this tick already
    // has its flag dropped (with its arm restored) by the time that death is attributed and its
    // body pruned. dropFlagsOfOverchargedCarriers (PLAN-overcharge-state) runs right before
    // advanceFlags, after applyForcedFlagDrops above: a dash's own overcharge, or a splash-only
    // shock hit that applyForcedFlagDrops never named (no direct hit), drops the carrier's flag
    // this same tick too, so advanceFlags immediately steps its flight physics rather than a tick
    // late.
    dropFlagsOfOverchargedCarriers(&next, events_out);
    advanceFlags(&next, map, dt, events_out);
    applyFlagHits(&next, local_damage, local_explosions);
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
    // target, PLAN-shock-payload-flag-drop fix round 2, or resolveProjectileFlagHits'
    // own zero-amount self-hit sentinel for a flag shot) never removed any armor, so it
    // must never win attribution over a real hit that actually did.
    if (events_out != nullptr) {
        for (PlayerState const& agent : next.agents) {
            if (agent.armor > 0) continue;
            std::uint64_t killer = agent.agent_id;
            DamageSource cause = DamageSource::k_environment;
            weapon::ProjectileType kind = weapon::ProjectileType::k_ball;
            weapon::WeaponType fired_by = weapon::WeaponType::k_none;
            for (auto it = local_damage.rbegin(); it != local_damage.rend(); ++it) {
                if (it->target_agent == agent.agent_id && it->amount > 0) {
                    killer = it->source_owner;
                    cause = it->source;
                    kind = it->kind;
                    fired_by = it->weapon;
                    break;
                }
            }
            events_out->deaths.push_back(DeathEvent{killer, agent.agent_id, cause, kind, fired_by});
        }
        events_out->damage = std::move(local_damage);
        events_out->explosions = std::move(local_explosions);
    }
    std::erase_if(next.agents, [](PlayerState const& a) { return a.armor <= 0; });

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
