#include "src/unbound/client/remote_projectile_reconstructor.hpp"

#include <algorithm>

#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/fuse.hpp"

namespace unbound {

RemoteProjectileReconstructor::RemoteProjectileReconstructor(std::uint64_t local_agent_id)
    : m_local_agent_id(local_agent_id) {}

void RemoteProjectileReconstructor::ingest(std::vector<NetGameEvent> const& events,
                                           MovementConstraint const& /*constraint*/) {
    for (NetGameEvent const& e : events) {
        switch (e.kind) {
            case NetEventKind::k_fire: {
                if (e.owner == m_local_agent_id) break;
                if (weapon::projectile(e.weapon) == weapon::ProjectileType::k_none) break;
                ProjectileState ps;
                ps.id = e.projectile_id;
                ps.owner = e.owner;
                ps.weapon = e.weapon;
                ps.position = e.position;
                ps.prev_position = e.position;
                ps.velocity = e.velocity;
                ps.spawn_timestamp = e.tick;
                ps.should_despawn = false;
                // Seeded ONE TICK "before" its own fire tick, unstepped (prev_position ==
                // position == the wire event's own muzzle) -- step()'s catch-up loop below then
                // takes this Tracked entry's own first iteration AT e.tick (next == stepped_to +
                // tick == e.tick), i.e. exactly one stepProjectile call with now ==
                // spawn_timestamp, matching physics/world_step.cpp's own spawn sequencing (a
                // freshly fired round takes its own first stepProjectile call in its own spawn
                // tick, before that tick's state is ever published -- see world_step.cpp's "Spawn
                // any fired projectiles before stepping" comment). Without this, a reconstructed
                // round's own age-0 state (zero steps taken) did not match a LOCAL round's own
                // age-0 state (one step already taken), so a beam round's recovered muzzle
                // (render/visuals.hpp's beamMuzzleFromFlight, whose \pre now names this convention)
                // sat one tick of flight behind the true muzzle at every age >= 1 tick
                // (PLAN-prenet-visual-fixes review round 1).
                TickPoint const unstepped_at = tickFromNanos(toNanos(e.tick) - k_physics_tick_ns);
                m_tracked.push_back(Tracked{ps, unstepped_at, false, std::nullopt});
                break;
            }
            case NetEventKind::k_attach: {
                auto const it =
                    std::find_if(m_tracked.begin(), m_tracked.end(),
                                 [&](Tracked const& t) { return t.state.id == e.projectile_id; });
                if (it == m_tracked.end() || it->finished_at.has_value()) break;
                if (projectileBehavior(it->state) != weapon::ImpactBehavior::k_sticky) break;
                weapon::Fuse const* const fuse = extension<weapon::Fuse>(it->state.weapon);
                it->state.motion = ProjectileMotion::k_attached;
                it->state.attached_agent = e.attached_agent;
                it->state.attach_offset = e.attach_offset;
                it->state.armed_remaining_ns =
                    fuse != nullptr ? fuse->fuse_after_impact : NanosecondI64{0 * ns};
                break;
            }
            case NetEventKind::k_bounce:
                break;
            case NetEventKind::k_despawn:
            case NetEventKind::k_explosion: {
                auto const it =
                    std::find_if(m_tracked.begin(), m_tracked.end(),
                                 [&](Tracked const& t) { return t.state.id == e.projectile_id; });
                if (it == m_tracked.end()) break;
                if (isBeamProjectile(projectileBody(it->state)) && !it->finished_at.has_value()) {
                    it->despawn_requested = true;
                } else if (!isBeamProjectile(projectileBody(it->state))) {
                    m_tracked.erase(it);
                }
                break;
            }
        }
    }
}

void RemoteProjectileReconstructor::step(TickPoint now_tick, GameMap const& map,
                                         MovementConstraint const& constraint,
                                         std::vector<DeployableState> const& deployables,
                                         std::vector<PlayerState> const& agents) {
    // Defensive: cap catch-up to avoid runaway if a fire event is absurdly old.
    constexpr int k_max_catchup_ticks = 500;
    std::vector<StructurePrimitive> const solids = worldSolids(map, deployables);
    m_bounces.clear();

    std::erase_if(m_tracked, [&](Tracked& t) {
        if (t.finished_at.has_value()) {
            return now_tick - *t.finished_at >= k_remote_beam_linger;
        }

        bool const beam = isBeamProjectile(projectileBody(t.state));
        int steps = 0;
        while (steps < k_max_catchup_ticks &&
               (t.stepped_to < now_tick || (beam && t.despawn_requested))) {
            TickPoint const next = tickFromNanos(toNanos(t.stepped_to) + k_physics_tick_ns);
            t.state = stepProjectile(t.state, map, next, constraint, solids);
            if (t.state.bounced_this_tick) {
                m_bounces.push_back(BounceEvent{next, t.state.owner, t.state.id, t.state.weapon,
                                                t.state.position, t.state.velocity});
            }
            if (t.state.motion == ProjectileMotion::k_attached) {
                std::vector<ProjectileState> carried{t.state};
                carryAttachedProjectiles(agents, &carried);
                t.state = carried.front();
            }
            t.stepped_to = next;
            ++steps;
            bool const ended = t.state.should_despawn || isProjectileExpired(t.state, t.stepped_to);
            if (!ended) continue;
            if (!beam) return true;
            t.state.should_despawn = false;
            t.finished_at = t.stepped_to;
            return false;
        }
        return false;
    });

    // Rebuild output.
    m_output.clear();
    m_output.reserve(m_tracked.size());
    for (Tracked const& t : m_tracked) {
        m_output.push_back(t.state);
    }
}

std::vector<ProjectileState> const& RemoteProjectileReconstructor::projectiles() const {
    return m_output;
}

std::vector<BounceEvent> const& RemoteProjectileReconstructor::bounces() const { return m_bounces; }

void RemoteProjectileReconstructor::reset() {
    m_tracked.clear();
    m_output.clear();
    m_bounces.clear();
}

}  // namespace unbound
