/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/client/remote_projectile_reconstructor.hpp"

#include <algorithm>
#include <cmath>

#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/fuse.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

namespace {

/// \brief The spawn-tick-convention `prev_position` of the beam-kind round `state` fired at
///   `muzzle`, published at `now_tick`: `muzzle` plus `state.live.velocity` times `n` whole ticks,
///   `n = max(0, (now_tick - spawn_timestamp) / k_physics_tick_ns)`, rounded to whole mm per axis.
Vec3Point<ExactLength> beamPublishedPrevPosition(ProjectileState const& state,
                                                 Vec3Point<ExactLength> const& muzzle,
                                                 TickPoint now_tick) {
    std::int64_t const age_ns = toNanos(now_tick) - toNanos(state.spawn.spawn_timestamp);
    std::int64_t const n = std::max<std::int64_t>(0, age_ns / k_physics_tick_ns);
    double const elapsed_s = static_cast<double>(n) * static_cast<double>(k_physics_tick_ns) * 1e-9;
    auto const advance = [&](ExactLength from, ExactSpeed speed) {
        double const travel_mm = static_cast<double>(speed.numerical_value_in(mm / s)) * elapsed_s;
        return from + std::llround(travel_mm) * mm;
    };
    Vec3<ExactSpeed> const& v = state.live.velocity;
    return Vec3Point<ExactLength>{advance(muzzle.x, v.x), advance(muzzle.y, v.y),
                                  advance(muzzle.z, v.z)};
}

}  // namespace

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
                ps.spawn.id = e.projectile_id;
                ps.spawn.owner = e.owner;
                ps.spawn.weapon = e.weapon;
                ps.live.position = e.position;
                ps.live.prev_position = e.position;
                ps.live.velocity = e.velocity;
                ps.spawn.spawn_timestamp = e.tick;
                ps.live.should_despawn = false;
                // Seeded ONE TICK "before" its own fire tick, unstepped (prev_position ==
                // position == the wire event's own muzzle) -- step()'s catch-up loop below then
                // takes this Tracked entry's own first iteration AT e.tick (next == stepped_to +
                // tick == e.tick), i.e. exactly one stepProjectile call with now ==
                // spawn_timestamp, matching physics/world_step.cpp's own spawn sequencing (a
                // freshly fired round takes its own first stepProjectile call in its own spawn
                // tick, before that tick's state is ever published -- see world_step.cpp's "Spawn
                // any fired projectiles before stepping" comment). Without this, a reconstructed
                // round's own age-0 state (zero steps taken) would not match a LOCAL round's own
                // age-0 state (one step already taken), so a beam round's recovered muzzle
                // (render/visuals.hpp's beamMuzzleFromFlight, whose \pre names this convention)
                // would sit one tick of flight behind the true muzzle at every age >= 1 tick.
                TickPoint const unstepped_at = tickFromNanos(toNanos(e.tick) - k_physics_tick_ns);
                m_tracked.push_back(Tracked{.state = ps,
                                            .stepped_to = unstepped_at,
                                            .despawn_requested = false,
                                            .finished_at = std::nullopt,
                                            .muzzle = e.position,
                                            .published = false,
                                            .despawn_tick = std::nullopt});
                break;
            }
            case NetEventKind::k_attach: {
                auto const it = std::find_if(
                    m_tracked.begin(), m_tracked.end(),
                    [&](Tracked const& t) { return t.state.spawn.id == e.projectile_id; });
                if (it == m_tracked.end() || it->finished_at.has_value()) break;
                if (projectileBehavior(it->state) != weapon::ImpactBehavior::k_sticky) break;
                weapon::Fuse const* const fuse = extension<weapon::Fuse>(it->state.spawn.weapon);
                it->state.live.motion = ProjectileMotion::k_attached;
                it->state.live.attached_agent = e.attached_agent;
                it->state.live.attach_offset = e.attach_offset;
                it->state.live.armed_remaining_ns =
                    fuse != nullptr ? fuse->fuse_after_impact : NanosecondI64{0 * ns};
                break;
            }
            case NetEventKind::k_bounce:
            case NetEventKind::k_melee_swing:
                break;
            case NetEventKind::k_despawn:
            case NetEventKind::k_explosion: {
                auto const it = std::find_if(
                    m_tracked.begin(), m_tracked.end(),
                    [&](Tracked const& t) { return t.state.spawn.id == e.projectile_id; });
                if (it == m_tracked.end()) break;
                if (isBeamProjectile(projectileBody(it->state)) && !it->finished_at.has_value()) {
                    it->despawn_requested = true;
                } else if (!isBeamProjectile(projectileBody(it->state)) && !it->published) {
                    it->despawn_requested = true;
                    it->despawn_tick = e.tick;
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
                                         std::vector<PlayerState> const& agents,
                                         std::span<RubberPatch const> rubber_patches) {
    // Defensive: cap catch-up to avoid runaway if a fire event is absurdly old.
    constexpr int k_max_catchup_ticks = 500;
    std::vector<StructurePrimitive> const deployable_solids = deployableSolids(deployables);
    SolidSet const solids{map, deployable_solids};
    m_bounces.clear();
    m_detonations.clear();
    m_unseen.clear();

    auto const report_unseen = [&](Tracked const& t) {
        if (t.published) return;
        bool const stepped = t.stepped_to >= t.state.spawn.spawn_timestamp;
        m_unseen.push_back(
            UnseenRemoteRound{.id = t.state.spawn.id,
                              .weapon = t.state.spawn.weapon,
                              .muzzle = t.muzzle,
                              .spawn_tick = t.state.spawn.spawn_timestamp,
                              .end_position = stepped ? t.state.live.position : t.muzzle,
                              .end_tick = stepped ? t.stepped_to : t.state.spawn.spawn_timestamp,
                              .owner = t.state.spawn.owner,
                              .owner_team = t.state.spawn.owner_team});
    };

    std::erase_if(m_tracked, [&](Tracked& t) {
        if (t.finished_at.has_value()) {
            return now_tick - *t.finished_at >= k_remote_beam_linger;
        }

        bool const beam = isBeamProjectile(projectileBody(t.state));
        bool const deferred = !beam && t.despawn_tick.has_value();
        TickPoint const target = deferred ? std::min(*t.despawn_tick, now_tick) : now_tick;
        int steps = 0;
        while (steps < k_max_catchup_ticks &&
               (t.stepped_to < target || (beam && t.despawn_requested))) {
            TickPoint const next = tickFromNanos(toNanos(t.stepped_to) + k_physics_tick_ns);
            t.state = stepProjectile(t.state, map, next, constraint, solids, rubber_patches);
            if (t.state.scratch.bounced_this_tick) {
                m_bounces.push_back(BounceEvent{next, t.state.spawn.owner, t.state.spawn.id,
                                                t.state.spawn.weapon, t.state.live.position,
                                                t.state.live.velocity});
            }
            if (t.state.live.should_despawn &&
                yieldPropertiesForWeapon(t.state.spawn.weapon).has_explosion) {
                m_detonations.push_back(ExplosionEvent{.tick = next,
                                                       .owner = t.state.spawn.owner,
                                                       .projectile_id = t.state.spawn.id,
                                                       .weapon = t.state.spawn.weapon,
                                                       .position = t.state.live.position});
            }
            if (t.state.live.motion == ProjectileMotion::k_attached) {
                std::vector<ProjectileState> carried{t.state};
                carryAttachedProjectiles(agents, &carried);
                t.state = carried.front();
            }
            t.stepped_to = next;
            ++steps;
            if (!t.settled_at.has_value() && settledHoverMine(t.state)) t.settled_at = next;
            bool const ended =
                t.state.live.should_despawn || isProjectileExpired(t.state, t.stepped_to);
            if (!ended) continue;
            if (!beam) {
                report_unseen(t);
                return true;
            }
            t.state.live.should_despawn = false;
            t.finished_at = t.stepped_to;
            return false;
        }
        if (deferred || (t.settled_at.has_value() &&
                         now_tick - *t.settled_at >= k_remote_settled_mine_linger)) {
            report_unseen(t);
            return true;
        }
        return false;
    });

    // Rebuild output.
    m_output.clear();
    m_output.reserve(m_tracked.size());
    for (Tracked& t : m_tracked) {
        t.published = true;
        m_output.push_back(t.state);
        if (!isBeamProjectile(projectileBody(t.state))) continue;
        m_output.back().live.prev_position = beamPublishedPrevPosition(t.state, t.muzzle, now_tick);
    }
}

std::vector<ProjectileState> const& RemoteProjectileReconstructor::projectiles() const {
    return m_output;
}

std::vector<BounceEvent> const& RemoteProjectileReconstructor::bounces() const { return m_bounces; }

std::vector<ExplosionEvent> const& RemoteProjectileReconstructor::detonations() const {
    return m_detonations;
}

std::vector<UnseenRemoteRound> const& RemoteProjectileReconstructor::unseenEnded() const {
    return m_unseen;
}

void RemoteProjectileReconstructor::reset() {
    m_unseen.clear();
    m_tracked.clear();
    m_output.clear();
    m_bounces.clear();
    m_detonations.clear();
}

}  // namespace unbound
