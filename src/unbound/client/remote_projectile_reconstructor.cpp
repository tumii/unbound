/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/client/remote_projectile_reconstructor.hpp"

#include <algorithm>
#include <utility>

#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/fuse.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/tuning.hpp"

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
                ps.spawn.id = e.projectile_id;
                ps.spawn.owner = e.owner;
                ps.spawn.weapon = e.weapon;
                ps.live.position = e.position;
                ps.live.prev_position = e.position;
                ps.spawn.origin = e.position;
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
                // age-0 state (one step already taken).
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
                it->hidden_since.reset();
                it->contact_holds = false;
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
    m_leadable.clear();
    m_unseen.clear();

    std::erase_if(m_contact_targets, [&](TickTargets const& entry) {
        return entry.tick == now_tick ||
               entry.tick <= now_tick - k_contact_history_ticks * k_physics_tick_ns * ns ||
               entry.tick > now_tick;
    });
    TickTargets current{.tick = now_tick, .targets = {}};
    current.targets.reserve(agents.size());
    for (PlayerState const& a : agents) current.targets.push_back(contactTargetOf(a, now_tick));
    m_contact_targets.push_back(std::move(current));
    auto const targets_at = [&](TickPoint tick) -> std::vector<ContactTarget> const* {
        auto const it = std::ranges::find_if(
            m_contact_targets, [&](TickTargets const& entry) { return entry.tick == tick; });
        return it == m_contact_targets.end() ? nullptr : &it->targets;
    };

    for (Tracked& t : m_tracked) {
        if (t.hidden_since.has_value() &&
            now_tick - *t.hidden_since >= m_round_trip + k_hidden_round_grace) {
            t.hidden_since.reset();
            t.contact_holds = false;
        }
    }

    for (Tracked& t : m_tracked) {
        if (t.published) continue;
        auto const owner = std::ranges::find_if(
            agents, [&](PlayerState const& a) { return a.spawn.agent_id == t.state.spawn.owner; });
        t.state.spawn.owner_team = owner == agents.end() ? 0 : owner->spawn.team_id;
    }

    // ISSUE 26-12-11-67 a published round hiding and ending in one step is never shown
    auto const report_unseen = [&](Tracked const& t) {
        if (t.published) return;
        bool const stepped = t.stepped_to >= t.state.spawn.spawn_timestamp;
        if (t.hidden_since.has_value()) {
            m_unseen.push_back(UnseenRemoteRound{.id = t.state.spawn.id,
                                                 .weapon = t.state.spawn.weapon,
                                                 .muzzle = t.muzzle,
                                                 .spawn_tick = t.state.spawn.spawn_timestamp,
                                                 .end_position = t.contact_state.live.position,
                                                 .end_tick = *t.hidden_since,
                                                 .owner = t.state.spawn.owner,
                                                 .owner_team = t.state.spawn.owner_team});
            return;
        }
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
        while (steps < k_max_catchup_ticks && !t.contact_holds &&
               (t.stepped_to < target || (beam && t.despawn_requested))) {
            TickPoint const next = tickFromNanos(toNanos(t.stepped_to) + k_physics_tick_ns);
            t.state = stepProjectile(t.state, map, next, constraint, solids, rubber_patches);
            std::vector<ContactTarget> const* const targets =
                t.ever_hidden ? nullptr : targets_at(next);
            std::optional<RoundContact> const contact =
                targets == nullptr ? std::nullopt : firstAgentContact(t.state, next, *targets);
            if (contact.has_value() && beam) {
                t.state.live.position = contact->point;
                t.state.live.should_despawn = false;
                t.stepped_to = next;
                t.finished_at = next;
                return false;
            }
            if (contact.has_value()) {
                t.hidden_since = next;
                t.ever_hidden = true;
                t.contact_published = false;
                t.contact_state = t.state;
                t.contact_state.live.position = contact->point;
                t.contact_state.live.should_despawn = true;
                if (contact->attaches) {
                    t.contact_holds = true;
                    t.stepped_to = next;
                    break;
                }
            }
            bool const hidden = t.hidden_since.has_value();
            if (t.state.scratch.bounced_this_tick && !hidden) {
                m_bounces.push_back(BounceEvent{next, t.state.spawn.owner, t.state.spawn.id,
                                                t.state.spawn.weapon, t.state.live.position,
                                                t.state.live.velocity});
            }
            if (t.state.live.should_despawn && !hidden &&
                yieldPropertiesForWeapon(t.state.spawn.weapon).has_explosion) {
                ExplosionEvent const detonation{.tick = next,
                                                .owner = t.state.spawn.owner,
                                                .projectile_id = t.state.spawn.id,
                                                .weapon = t.state.spawn.weapon,
                                                .position = t.state.live.position};
                m_detonations.push_back(detonation);
                if (!t.ever_hidden) m_leadable.push_back(detonation);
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
        if (t.hidden_since.has_value()) {
            if (t.contact_published) continue;
            t.contact_published = true;
            t.published = true;
            m_output.push_back(t.contact_state);
            continue;
        }
        t.published = true;
        m_output.push_back(t.state);
    }
}

std::vector<ProjectileState> const& RemoteProjectileReconstructor::projectiles() const {
    return m_output;
}

std::vector<BounceEvent> const& RemoteProjectileReconstructor::bounces() const { return m_bounces; }

std::vector<ExplosionEvent> const& RemoteProjectileReconstructor::detonations() const {
    return m_detonations;
}

std::vector<ExplosionEvent> const& RemoteProjectileReconstructor::leadableDetonations() const {
    return m_leadable;
}

void RemoteProjectileReconstructor::setRoundTrip(NanosecondI64 round_trip) {
    m_round_trip = std::max(round_trip, NanosecondI64{0 * ns});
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
    m_leadable.clear();
    m_contact_targets.clear();
}

}  // namespace unbound
