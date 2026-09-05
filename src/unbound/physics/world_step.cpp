#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/explosion.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/world/structure_primitive.hpp"

namespace unbound {

namespace {

// Visual fade window for a rendered explosion burst -- also bounds how long
// a finished explosion is retained in WorldState (the one-shot force was
// applied on its spawn tick; this is purely how long the *visual* keeps
// being published for the render thread to fade it out smoothly).
constexpr std::int64_t k_explosion_visual_lifetime_ns = 350'000'000;  // 350ms

// Runtime SuitType -> the right monomorphic step<Suit>/spawnFiredProjectile
// instantiation. Value dispatch (no vtable), per the CRTP PhysicsEntity
// convention -- the same call-site switch other physics TUs keep their own
// copies of (collisionVolumeForSuitType, etc.).
PlayerState stepAnySuit(PlayerState const& state, PlayerInputState const& input, GameMap const& map,
                        MovementConstraint const& constraint,
                        std::span<StructurePrimitive const> solids) {
    switch (state.suit_type) {
        case SuitType::k_light:
            return step(state, input, map, LightSuit{}, constraint, solids);
        case SuitType::k_medium:
            return step(state, input, map, MediumSuit{}, constraint, solids);
        case SuitType::k_heavy:
            return step(state, input, map, HeavySuit{}, constraint, solids);
    }
    return step(state, input, map, LightSuit{}, constraint, solids);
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
    // Damage attribution is collected only when the caller wants events (the
    // authoritative server); nullptr skips it on the client/replay hot path.
    std::vector<DamageEvent>* damage_out = events_out != nullptr ? &events_out->damage : nullptr;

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
    std::vector<StructurePrimitive> const solids = worldSolids(map, next.deployables);

    // Step every agent by its own input (missing input => default/no-keys, the
    // uncontrolled bots).
    auto const agents_start = std::chrono::steady_clock::now();
    next.agents.reserve(prev.agents.size());
    for (std::size_t i = 0; i < prev.agents.size(); ++i) {
        PlayerInputState const& in =
            i < input.agent_inputs.size() ? input.agent_inputs[i] : k_default_input;
        PlayerState stepped = stepAnySuit(prev.agents[i], in, map, constraint, solids);
        // Agent clocks are slaved to the world clock: a freshly (re)spawned
        // agent whose stamp disagrees is snapped into lockstep on its first
        // step, so per-agent time can never drift from the world tick again.
        stepped.timestamp = next.tick;
        next.agents.push_back(std::move(stepped));
    }
    std::int64_t const agents_step_us = microsSince(agents_start);

    // A melee swing's own event, one per commit -- the local/host sound path's trigger. The wedge
    // visual is drawn from the swing state itself (PlayerState::melee_swing_remaining_ns/
    // melee_swing_yaw), so a joined client needs none of this to see a remote swing.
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
        // One fire request spawns weaponSpec(currentWeapon(agent)).pellets projectiles (1 for
        // every weapon but the shotgun's 6) -- each its own id (consecutive, off the same
        // per-agent counter) and its own FireEvent.
        std::uint8_t const pellets = weaponSpec(currentWeapon(agent)).pellets;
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
                                                      fired.position, fired.velocity});
            }
            next.projectiles.push_back(fired);
        }
    }
    // The arm's throw: independent of the fire loop above, so a chaingun burst
    // and a grenade throw on the same tick get consecutive ids (both draw from
    // the same per-agent projectiles_spawned counter) and each its own
    // FireEvent -- see PlayerState::throw_requested_this_tick.
    for (std::size_t i = 0; i < next.agents.size(); ++i) {
        PlayerState& agent = next.agents[i];
        if (!agent.throw_requested_this_tick) continue;
        PlayerInputState const& in =
            i < input.agent_inputs.size() ? input.agent_inputs[i] : k_default_input;
        ProjectileState thrown = spawnThrownAnySuit(agent, in, constraint);
        thrown.owner = agent.agent_id;
        thrown.owner_team = agent.team_id;
        thrown.id = (agent.agent_id << 32) | agent.projectiles_spawned;
        ++agent.projectiles_spawned;
        if (events_out != nullptr) {
            events_out->fires.push_back(FireEvent{next.tick, thrown.owner, thrown.id, thrown.kind,
                                                  thrown.position, thrown.velocity});
        }
        next.projectiles.push_back(thrown);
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

    auto const collision_start = std::chrono::steady_clock::now();
    // A swing lands the tick it commits -- resolved before the projectile pass, so melee and a
    // simultaneous shot both land on the same tick they're each requested.
    resolveMeleeHits(&next.agents, next.tick, damage_out, next.friendly_fire);
    // owner is a stable agent id, so the self-collision grace applies to
    // the firer only; agents also push apart from each other.
    resolveProjectileCollisions(&next.agents, next.tick, &next.projectiles, damage_out,
                                next.friendly_fire);
    resolveAgentCollisions(&next.agents);
    std::int64_t const collision_resolve_us = microsSince(collision_start);

    // Any projectile flagged for despawn this tick spawns its explosion (if its
    // kind has one) and applies the one-shot blast to every agent before it's
    // pruned (below, on the next tick's carry-forward).
    next.explosions = prev.explosions;
    for (ProjectileState const& p : next.projectiles) {
        if (!p.should_despawn) continue;
        if (events_out != nullptr) {
            events_out->despawns.push_back(
                DespawnEvent{next.tick, p.owner, p.id, p.kind, p.position});
        }
        ProjectileYieldProperties const yield_props = yieldPropertiesForProjectile(p.kind);
        if (!yield_props.has_explosion) continue;

        Explosion explosion;
        explosion.position = p.position;
        explosion.radius_mm = yield_props.explosion_radius_mm;
        explosion.source_projectile_kind = p.kind;
        explosion.spawn_timestamp = next.tick;
        explosion.damage_percent = p.damage_percent;
        // A kinetic grenade's payload doubles the blast's knockback (CSV "half damage, double
        // knockback") -- damage_percent above already carries the halved value (set at spawn,
        // spawnThrownProjectile), so only the impulse side needs the payload check here.
        explosion.impulse_percent =
            p.kind == ProjectileKind::k_grenade && p.payload == GrenadePayload::k_kinetic ? 200
                                                                                          : 100;
        if (events_out != nullptr) {
            events_out->explosions.push_back(
                ExplosionEvent{next.tick, p.owner, p.id, p.kind, explosion.position});
        }
        std::vector<DeployableDamageEvent>* deployable_damage_out =
            events_out != nullptr ? &events_out->deployable_damage : nullptr;
        applyExplosionForce(explosion, yield_props.explosion_peak_impulse,
                            yield_props.explosion_peak_damage, p.owner, p.owner_team, &next.agents,
                            &next.projectiles, damage_out, next.friendly_fire, &next.deployables,
                            deployable_damage_out);
        next.explosions.push_back(explosion);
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
    // above).
    if (events_out != nullptr) {
        for (DeployableState const& deployable : next.deployables) {
            if (deployable.hitpoints > 0) continue;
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

    // An agent drained to 0 armor is dead -- remove its capsule, the EGO
    // INCLUDED: "I have no body" is the app's death signal (the published
    // LocalPlayerView::has_body drives the respawn picker). Respawn re-adds by
    // stable id (resetAgent), and owners are stable agent ids, so removal never
    // invalidates a projectile.
    // Attribute each death before pruning: the killer is the source of the
    // LAST damage that landed on the victim this tick (== victim for a
    // self/environment kill). All damage flows through applyDamage's events,
    // so every armor<=0 death this tick has at least one.
    if (events_out != nullptr) {
        for (PlayerState const& agent : next.agents) {
            if (agent.armor > 0) continue;
            std::uint64_t killer = agent.agent_id;
            for (auto it = events_out->damage.rbegin(); it != events_out->damage.rend(); ++it) {
                if (it->target_agent == agent.agent_id) {
                    killer = it->source_owner;
                    break;
                }
            }
            events_out->deaths.push_back(DeathEvent{killer, agent.agent_id});
        }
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
