#include "src/unbound/client/remote_projectile_reconstructor.hpp"

#include <algorithm>

#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/sim_constants.hpp"

namespace unbound {

RemoteProjectileReconstructor::RemoteProjectileReconstructor(std::uint64_t local_agent_id)
    : m_local_agent_id(local_agent_id) {}

void RemoteProjectileReconstructor::ingest(std::vector<NetGameEvent> const& events,
                                           MovementConstraint const& /*constraint*/) {
    for (NetGameEvent const& e : events) {
        switch (e.kind) {
            case NetEventKind::k_fire: {
                if (e.owner == m_local_agent_id) break;
                ProjectileState ps;
                ps.id = e.projectile_id;
                ps.owner = e.owner;
                ps.kind = e.projectile_kind;
                ps.position = e.position;
                ps.prev_position = e.position;
                ps.velocity = e.velocity;
                ps.spawn_timestamp = e.tick;
                ps.should_despawn = false;
                m_tracked.push_back(Tracked{ps, e.tick, false, std::nullopt});
                break;
            }
            case NetEventKind::k_despawn:
            case NetEventKind::k_explosion: {
                auto const it =
                    std::find_if(m_tracked.begin(), m_tracked.end(),
                                 [&](Tracked const& t) { return t.state.id == e.projectile_id; });
                if (it == m_tracked.end()) break;
                if (isBeamProjectile(it->state.kind) && !it->finished_at.has_value()) {
                    it->despawn_requested = true;
                } else if (!isBeamProjectile(it->state.kind)) {
                    m_tracked.erase(it);
                }
                break;
            }
        }
    }
}

void RemoteProjectileReconstructor::step(TickPoint now_tick, GameMap const& map,
                                         MovementConstraint const& constraint,
                                         std::vector<DeployableState> const& deployables) {
    // Defensive: cap catch-up to avoid runaway if a fire event is absurdly old.
    constexpr int k_max_catchup_ticks = 500;
    std::vector<StructurePrimitive> const solids = worldSolids(map, deployables);

    std::erase_if(m_tracked, [&](Tracked& t) {
        if (t.finished_at.has_value()) {
            return now_tick - *t.finished_at >= k_remote_beam_linger;
        }

        bool const beam = isBeamProjectile(t.state.kind);
        int steps = 0;
        while (steps < k_max_catchup_ticks &&
               (t.stepped_to < now_tick || (beam && t.despawn_requested))) {
            TickPoint const next = tickFromNanos(toNanos(t.stepped_to) + k_physics_tick_ns);
            t.state = stepProjectile(t.state, map, next, constraint, solids);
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

void RemoteProjectileReconstructor::reset() {
    m_tracked.clear();
    m_output.clear();
}

}  // namespace unbound
