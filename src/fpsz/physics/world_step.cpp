#include <algorithm>
#include <chrono>
#include <cstddef>

#include "src/fpsz/physics/constants.hpp"
#include "src/fpsz/physics/explosion.hpp"
#include "src/fpsz/physics/physics_world.hpp"
#include "src/fpsz/physics/projectile.hpp"
#include "src/fpsz/physics/suit.hpp"
#include "src/fpsz/physics/weapon.hpp"
#include "src/fpsz/physics/world_state.hpp"

namespace fpsz {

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
                        MovementConstraint const& constraint) {
    switch (state.suit_type) {
        case SuitType::k_light:
            return step(state, input, map, LightSuit{}, constraint);
        case SuitType::k_medium:
            return step(state, input, map, MediumSuit{}, constraint);
        case SuitType::k_heavy:
            return step(state, input, map, HeavySuit{}, constraint);
    }
    return step(state, input, map, LightSuit{}, constraint);
}

ProjectileState spawnFiredAnySuit(PlayerState const& state, PlayerInputState const& input,
                                  MovementConstraint const& constraint) {
    switch (state.suit_type) {
        case SuitType::k_light:
            return spawnFiredProjectile(state, input, LightSuit{}, constraint);
        case SuitType::k_medium:
            return spawnFiredProjectile(state, input, MediumSuit{}, constraint);
        case SuitType::k_heavy:
            return spawnFiredProjectile(state, input, HeavySuit{}, constraint);
    }
    return spawnFiredProjectile(state, input, LightSuit{}, constraint);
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
    // unclamped (free-heading) session drops the plane entirely. Default
    // sessions are clamped => byte-identical to the pre-plan sim.
    MovementConstraint const constraint =
        prev.constraint.clamped() ? clampedTo(slice) : freeHeading();
    // Damage attribution is collected only when the caller wants events (the
    // authoritative server); nullptr skips it on the client/replay hot path.
    std::vector<DamageEvent>* damage_out = events_out != nullptr ? &events_out->damage : nullptr;

    WorldState next;
    next.slice = prev.slice;
    next.constraint = prev.constraint;  // session movement mode is carried forward unchanged
    // The world clock advances by exactly one fixed tick, unconditionally --
    // never derived from any agent's own timestamp. (It used to copy
    // agents.front().timestamp, so resetting the front agent for a respawn
    // dragged the whole world clock backwards, and every client then rejected
    // all later snapshots as stale -- see netcode_fix_plan.md F2.)
    next.tick = prev.tick + k_physics_tick_ns * ns;

    // Step every agent by its own input (missing input => default/no-keys, the
    // uncontrolled bots). Timed as one phase (unlike the old code, this now
    // also covers the bots, not just the ego).
    auto const agents_start = std::chrono::steady_clock::now();
    next.agents.reserve(prev.agents.size());
    for (std::size_t i = 0; i < prev.agents.size(); ++i) {
        PlayerInputState const& in =
            i < input.agent_inputs.size() ? input.agent_inputs[i] : k_default_input;
        PlayerState stepped = stepAnySuit(prev.agents[i], in, map, constraint);
        // Agent clocks are slaved to the world clock: a freshly (re)spawned
        // agent whose stamp disagrees is snapped into lockstep on its first
        // step, so per-agent time can never drift from the world tick again.
        stepped.timestamp = next.tick;
        next.agents.push_back(std::move(stepped));
    }
    std::int64_t const agents_step_us = microsSince(agents_start);

    // Carry projectiles forward, dropping the previous tick's despawned/expired
    // ones now (the old loop erased them at end-of-tick after publishing, so a
    // freshly-impacted round is still rendered for its impact frame -- the same
    // effect here, since this tick's newly-flagged despawns stay in the output
    // below and are only dropped on the *next* stepWorld).
    for (ProjectileState const& p : prev.projectiles) {
        if (p.should_despawn || isProjectileExpired(p, prev.tick)) continue;
        next.projectiles.push_back(p);
    }

    auto const projectiles_start = std::chrono::steady_clock::now();
    // Spawn any fired projectiles before stepping, so a just-fired round takes
    // its own first stepProjectile on the tick it was created. owner is the
    // firer's index into `agents` (Phase 1 replaces this with a stable id).
    for (std::size_t i = 0; i < next.agents.size(); ++i) {
        PlayerState& agent = next.agents[i];
        if (!agent.fire_requested_this_tick) continue;
        PlayerInputState const& in =
            i < input.agent_inputs.size() ? input.agent_inputs[i] : k_default_input;
        ProjectileState fired = spawnFiredAnySuit(agent, in, constraint);
        // Deterministic, owner-scoped id: high half is the firer's stable
        // agent id, low half its own spawn counter -- unique across owners and
        // reproducible from the input stream.
        fired.owner = agent.agent_id;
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
    for (ProjectileState& projectile : next.projectiles) {
        projectile = stepProjectile(projectile, map, next.tick, constraint);
    }
    std::int64_t const projectiles_step_us = microsSince(projectiles_start);

    auto const collision_start = std::chrono::steady_clock::now();
    // owner is an index into `agents`, so the self-collision grace applies to
    // the firer only; agents also push apart from each other.
    resolveProjectileCollisions(&next.agents, next.tick, &next.projectiles, damage_out);
    resolveAgentCollisions(&next.agents);
    std::int64_t const collision_resolve_us = microsSince(collision_start);

    // Any projectile flagged for despawn this tick spawns its explosion (if its
    // kind has one) and applies the one-shot blast to every agent before it's
    // pruned (below, on the next tick's carry-forward).
    next.explosions = prev.explosions;
    for (ProjectileState const& p : next.projectiles) {
        if (!p.should_despawn) continue;
        ProjectileYieldProperties const yield_props = yieldPropertiesForProjectile(p.kind);
        if (!yield_props.has_explosion) continue;

        Explosion explosion;
        explosion.position = p.position;
        explosion.radius_mm = yield_props.explosion_radius_mm;
        explosion.source_projectile_kind = p.kind;
        explosion.spawn_timestamp = next.tick;
        if (events_out != nullptr) {
            events_out->explosions.push_back(
                ExplosionEvent{next.tick, p.owner, p.kind, explosion.position});
        }
        applyExplosionForce(explosion, yield_props.explosion_peak_impulse,
                            yield_props.explosion_peak_damage, p.owner, &next.agents,
                            &next.projectiles, damage_out);
        next.explosions.push_back(explosion);
    }
    std::erase_if(next.explosions, [&](Explosion const& e) {
        return toNanos(next.tick - e.spawn_timestamp) >= k_explosion_visual_lifetime_ns;
    });

    // An agent drained to 0 armor is dead -- remove its capsule, the EGO
    // INCLUDED. "I have no body" is the app's death signal now (the published
    // LocalPlayerView::has_body drives the respawn picker), so the old
    // keep-the-dead-ego-so-the-app-can-see-armor-0 special case is obsolete --
    // and it made the host's dead ego linger as a corpse in every world while
    // a dead joiner vanished. Respawn re-adds by stable id (resetAgent), and
    // owners are stable agent ids, so removal never invalidates a projectile.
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

}  // namespace fpsz
