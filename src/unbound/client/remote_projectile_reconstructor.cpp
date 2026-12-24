/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/client/remote_projectile_reconstructor.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/fuse.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/kinematics/late_window.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

namespace {

/// \brief One physics tick as a duration.
constexpr NanosecondI64 k_tick = k_physics_tick_ns * ns;

/// \brief A point in mm, for the threat distance.
struct MmPoint {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

/// \brief `p` in mm.
MmPoint mmOf(Vec3Point<ExactLength> const& p) {
    return {static_cast<double>(toMillimeters(p.x)), static_cast<double>(toMillimeters(p.y)),
            static_cast<double>(toMillimeters(p.z))};
}

/// \brief `v` in mm.
MmPoint mmOf(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

/// \brief The distance from `a` to `b` in mm.
double distanceMm(MmPoint const& a, MmPoint const& b) {
    double const dx = a.x - b.x;
    double const dy = a.y - b.y;
    double const dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

/// \brief True for the identity clock (shown at the present).
bool isIdentity(CatchUpClock const& c) { return c.origin == c.first_shown; }

}  // namespace

bool isPredictableRemoteRound(ProjectileState const& round) {
    return isAgentMintedProjectileId(round.spawn.id) && !isBeamProjectile(projectileBody(round)) &&
           projectileBehavior(round) != weapon::ImpactBehavior::k_hover;
}

MilliMeterF64 threatExemptRadius(weapon::WeaponType w) {
    weapon::Explosion const* const blast = extension<weapon::Explosion>(w);
    if (blast == nullptr) return k_threat_exempt_radius;
    return std::max(k_threat_exempt_radius, blast->radius + k_threat_blast_margin);
}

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
                applyUnmatched(e);
                break;
            }
            case NetEventKind::k_attach:
                if (!applyAttach(e)) noteUnmatched(e);
                break;
            case NetEventKind::k_bounce:
            case NetEventKind::k_melee_swing:
                break;
            case NetEventKind::k_despawn:
            case NetEventKind::k_explosion:
                if (!applyEnd(e.projectile_id, e.tick)) noteUnmatched(e);
                break;
        }
    }
}

void RemoteProjectileReconstructor::attach(Tracked& t, std::uint64_t agent,
                                           Vec3<ExactLength> const& offset,
                                           NanosecondI64 remaining) {
    if (t.finished_at.has_value()) return;
    if (projectileBehavior(t.state) != weapon::ImpactBehavior::k_sticky) return;
    if (t.hidden_since.has_value()) unhideWarp(t.state.spawn.id);
    t.hidden_since.reset();
    t.contact_holds = false;
    t.state.live.motion = ProjectileMotion::k_attached;
    t.state.live.attached_agent = agent;
    t.state.live.attach_offset = offset;
    t.state.live.armed_remaining_ns = remaining;
}

bool RemoteProjectileReconstructor::applyAttach(NetGameEvent const& e) {
    auto const it = std::ranges::find_if(
        m_tracked, [&](Tracked const& t) { return t.state.spawn.id == e.projectile_id; });
    if (it == m_tracked.end()) return false;
    weapon::Fuse const* const fuse = extension<weapon::Fuse>(it->state.spawn.weapon);
    attach(*it, e.attached_agent, e.attach_offset,
           fuse != nullptr ? fuse->fuse_after_impact : NanosecondI64{0 * ns});
    return true;
}

bool RemoteProjectileReconstructor::applyEnd(std::uint64_t id, TickPoint end_tick) {
    Warp* const warp = findWarp(id);
    if (warp != nullptr) {
        warp->event_end =
            warp->event_end.has_value() ? std::min(*warp->event_end, end_tick) : end_tick;
    }
    auto const it =
        std::ranges::find_if(m_tracked, [&](Tracked const& t) { return t.state.spawn.id == id; });
    if (it == m_tracked.end()) return false;
    if (isBeamProjectile(projectileBody(it->state))) {
        if (!it->finished_at.has_value()) it->despawn_requested = true;
        return true;
    }
    if (!it->published) {
        it->despawn_requested = true;
        it->despawn_tick = end_tick;
        return true;
    }
    if (warp != nullptr) {
        if (it->hidden_since.has_value() && !warp->contact_tick.has_value()) {
            warp->contact_tick = it->hidden_since;
            warp->contact_state = it->contact_state;
        }
        warp->truth_tracked = false;
        warp->truth_end = it->stepped_to;
    }
    m_tracked.erase(it);
    m_over.insert_or_assign(id, m_last_step);
    return true;
}

void RemoteProjectileReconstructor::noteUnmatched(NetGameEvent const& e) {
    if (e.owner == m_local_agent_id) return;
    Unmatched& noted =
        m_unmatched
            .try_emplace(e.projectile_id, Unmatched{.owner = e.owner, .noted_at = m_last_step})
            .first->second;
    if (e.kind == NetEventKind::k_attach) {
        if (!noted.attach.has_value()) noted.attach = e;
        return;
    }
    noted.ends.push_back(UnmatchedEnd{.tick = e.tick, .steps = m_steps});
}

void RemoteProjectileReconstructor::applyUnmatched(NetGameEvent const& fire) {
    auto const node = m_unmatched.extract(fire.projectile_id);
    if (node.empty()) return;
    Unmatched& noted = node.mapped();
    if (noted.attach.has_value() && noted.attach->tick >= fire.tick) {
        static_cast<void>(applyAttach(*noted.attach));
    }
    std::erase_if(noted.ends, [&](UnmatchedEnd const& end) { return end.tick < fire.tick; });
    if (noted.ends.empty()) return;
    m_tracked.back().ended_before_fire = noted.ends.front().steps < m_steps;
    static_cast<void>(
        applyEnd(fire.projectile_id, std::ranges::min(noted.ends, {}, &UnmatchedEnd::tick).tick));
}

void RemoteProjectileReconstructor::expireUnmatched(TickPoint now_tick) {
    auto const expired = [&](std::optional<TickPoint>& noted_at) {
        noted_at = std::min(noted_at.value_or(now_tick), now_tick);
        return now_tick - *noted_at >= k_remote_unmatched_event_retention;
    };
    std::erase_if(m_unmatched, [&](auto& entry) { return expired(entry.second.noted_at); });
    std::erase_if(m_over, [&](auto& entry) { return expired(entry.second); });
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
    m_new.clear();
    ++m_steps;
    m_last_step = now_tick;
    expireUnmatched(now_tick);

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
            unhideWarp(t.state.spawn.id);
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

    enum class Outcome : std::uint8_t { k_keep, k_remove, k_ended };
    auto const advance = [&](Tracked& t, std::vector<TrueState>* record) -> Outcome {
        if (t.finished_at.has_value()) {
            return now_tick - *t.finished_at >= k_remote_beam_linger ? Outcome::k_remove
                                                                     : Outcome::k_keep;
        }

        bool const beam = isBeamProjectile(projectileBody(t.state));
        bool const deferred = !beam && t.despawn_tick.has_value();
        TickPoint const target = deferred ? std::min(*t.despawn_tick, now_tick) : now_tick;
        bool const judged_by_prediction = t.listed && !t.ever_hidden;
        int steps = 0;
        while (steps < k_max_catchup_ticks && !t.contact_holds &&
               (t.stepped_to < target || (beam && t.despawn_requested))) {
            TickPoint const next = tickFromNanos(toNanos(t.stepped_to) + k_physics_tick_ns);
            t.state = stepProjectile(t.state, map, next, constraint, solids, rubber_patches);
            bool const self_tested =
                !judged_by_prediction && !t.hidden_since.has_value() && !t.self_hidden;
            std::vector<ContactTarget> const* const targets =
                self_tested ? targets_at(next) : nullptr;
            std::optional<RoundContact> const contact =
                targets == nullptr ? std::nullopt : firstAgentContact(t.state, next, *targets);
            if (judged_by_prediction && t.predicted_contact.has_value() &&
                t.predicted_contact->tick == next && t.predicted_contact->untouched &&
                (t.state.live.should_despawn || isProjectileExpired(t.state, next))) {
                t.predicted_contact.reset();
            }
            if (judged_by_prediction && t.predicted_contact.has_value() &&
                t.predicted_contact->tick == next) {
                t.hidden_since = next;
                t.ever_hidden = true;
                t.contact_published = false;
                t.contact_state = t.state;
                t.contact_state.live.position = t.predicted_contact->point;
                t.contact_state.live.should_despawn = true;
                t.predicted_contact.reset();
                weapon::Fuse const* const fuse = extension<weapon::Fuse>(t.state.spawn.weapon);
                if (contactRule(t.state, next).sticks && fuse != nullptr &&
                    fuse->fuse_after_impact > 0 * ns) {
                    t.contact_holds = true;
                    t.stepped_to = next;
                    if (record != nullptr) record->push_back(TrueState{next, t.state});
                    break;
                }
            }
            if (contact.has_value() && beam) {
                t.state.live.position = contact->point;
                t.state.live.should_despawn = false;
                t.stepped_to = next;
                t.finished_at = next;
                return Outcome::k_keep;
            }
            if (contact.has_value()) {
                t.hidden_since = next;
                t.ever_hidden = true;
                t.self_hidden = true;
                t.contact_published = false;
                t.contact_state = t.state;
                t.contact_state.live.position = contact->point;
                t.contact_state.live.should_despawn = true;
                if (contact->attaches) {
                    t.contact_holds = true;
                    t.stepped_to = next;
                    if (record != nullptr) record->push_back(TrueState{next, t.state});
                    break;
                }
            }
            bool const hidden = t.hidden_since.has_value();
            if (t.state.scratch.bounced_this_tick && !hidden) {
                m_bounces.push_back(BounceEvent{next, t.state.spawn.owner, t.state.spawn.id,
                                                t.state.spawn.weapon, t.state.live.position,
                                                t.state.live.velocity});
            }
            if (t.state.live.should_despawn && !hidden && !t.ended_before_fire &&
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
            if (record != nullptr) record->push_back(TrueState{next, t.state});
            if (!t.settled_at.has_value() && settledHoverMine(t.state)) t.settled_at = next;
            bool const ended =
                t.state.live.should_despawn || isProjectileExpired(t.state, t.stepped_to);
            if (!ended) continue;
            if (!beam) return Outcome::k_ended;
            t.state.live.should_despawn = false;
            t.finished_at = t.stepped_to;
            return Outcome::k_keep;
        }
        if (deferred || (t.settled_at.has_value() &&
                         now_tick - *t.settled_at >= k_remote_settled_mine_linger)) {
            return Outcome::k_ended;
        }
        return Outcome::k_keep;
    };

    PlayerState const* const local = [&]() -> PlayerState const* {
        auto const it = std::ranges::find_if(
            agents, [&](PlayerState const& a) { return a.spawn.agent_id == m_local_agent_id; });
        return it == agents.end() || it->live.vitals.armor <= 0 ? nullptr : &*it;
    }();
    MmPoint const local_centre =
        local == nullptr ? MmPoint{} : mmOf(contactTargetOf(*local, now_tick).dome_centre_now);
    MmPoint const local_velocity =
        local == nullptr
            ? MmPoint{}
            : MmPoint{static_cast<double>(local->live.body.velocity.x.numerical_value_in(mm / s)),
                      static_cast<double>(local->live.body.velocity.y.numerical_value_in(mm / s)),
                      static_cast<double>(local->live.body.velocity.z.numerical_value_in(mm / s))};
    auto const centre_at = [&](TickPoint tick) -> MmPoint {
        if (tick <= now_tick) {
            if (std::vector<ContactTarget> const* const stored = targets_at(tick)) {
                auto const it = std::ranges::find_if(*stored, [&](ContactTarget const& c) {
                    return c.agent_id == m_local_agent_id;
                });
                if (it != stored->end()) return mmOf(it->dome_centre_now);
            }
            return local_centre;
        }
        double const seconds = static_cast<double>(toNanos(tick - now_tick)) * 1e-9;
        return MmPoint{local_centre.x + local_velocity.x * seconds,
                       local_centre.y + local_velocity.y * seconds,
                       local_centre.z + local_velocity.z * seconds};
    };
    auto const threatens = [&](TickPoint tick, Vec3Point<ExactLength> const& position,
                               MilliMeterF64 radius) {
        return local != nullptr &&
               distanceMm(mmOf(position), centre_at(tick)) <= toMillimetersF64(radius);
    };

    // ISSUE 26-12-11-68 a warped round's look-ahead is computed once and goes stale when its truth
    // diverges
    auto const decide_warp = [&](Tracked const& t, std::vector<TrueState>&& fresh,
                                 bool ended) -> Warp* {
        if (t.ended_before_fire) return nullptr;
        weapon::ProjectileType const body = projectileBody(t.state);
        if (weapon::isBullet(body) || isBeamProjectile(body) || fresh.empty()) return nullptr;
        TickPoint const fire_tick = t.state.spawn.spawn_timestamp;
        NanosecondI64 const lag = now_tick - fire_tick;
        if (lag <= 0 * ns || lag > k_catch_up_max_lag) return nullptr;
        MilliMeterF64 const radius = threatExemptRadius(t.state.spawn.weapon);
        for (TrueState const& past : fresh) {
            if (threatens(past.tick, past.state.live.position, radius)) return nullptr;
        }
        std::vector<TruePosition> look_ahead;
        if (!ended && !t.contact_holds) {
            TickPoint const horizon = now_tick + catchUpWindow(lag);
            ProjectileState copy = t.state;
            TickPoint tick = t.stepped_to;
            while (tick < horizon) {
                tick = tick + k_tick;
                copy = stepProjectile(copy, map, tick, constraint, solids, rubber_patches);
                if (threatens(tick, copy.live.position, radius)) return nullptr;
                look_ahead.push_back(TruePosition{tick, copy.live.position});
                if (copy.live.should_despawn || isProjectileExpired(copy, tick)) break;
            }
        }
        Warp warp;
        warp.id = t.state.spawn.id;
        warp.clock = CatchUpClock{.origin = fire_tick, .first_shown = now_tick};
        warp.fire_tick = fire_tick;
        warp.threat_radius = radius;
        warp.history = std::move(fresh);
        warp.look_ahead = std::move(look_ahead);
        m_warps.push_back(std::move(warp));
        return &m_warps.back();
    };

    auto const retest_warp = [&](Warp& w, Tracked const& t) {
        if (isIdentity(w.clock)) return;
        TickPoint const warp_end =
            w.clock.first_shown + catchUpWindow(w.clock.first_shown - w.clock.origin);
        if (now_tick >= warp_end) return;
        std::erase_if(w.look_ahead, [&](TruePosition const& p) { return p.tick <= now_tick; });
        bool threat = threatens(t.stepped_to, t.state.live.position, w.threat_radius);
        for (TruePosition const& p : w.look_ahead) {
            if (threat) break;
            threat = p.tick <= warp_end && threatens(p.tick, p.position, w.threat_radius);
        }
        if (threat) {
            w.clock =
                CatchUpClock{.origin = w.clock.first_shown, .first_shown = w.clock.first_shown};
        }
    };

    auto const sync_contact = [](Warp& w, Tracked const& t) {
        if (t.hidden_since.has_value() && !w.contact_tick.has_value()) {
            w.contact_tick = t.hidden_since;
            w.contact_state = t.contact_state;
        }
    };

    std::erase_if(m_warps, [&](Warp const& w) {
        return !w.truth_tracked && (w.done || isIdentity(w.clock));
    });

    std::erase_if(m_tracked, [&](Tracked& t) {
        Warp* warp = t.warped ? findWarp(t.state.spawn.id) : nullptr;
        std::vector<TrueState> fresh;
        std::vector<TrueState>* record = nullptr;
        if (!t.warp_decided) {
            record = &fresh;
        } else if (warp != nullptr && !isIdentity(warp->clock)) {
            record = &warp->history;
        }
        Outcome const outcome = advance(t, record);
        if (!t.warp_decided) {
            t.warp_decided = true;
            warp = decide_warp(t, std::move(fresh), outcome != Outcome::k_keep);
            t.warped = warp != nullptr;
        } else if (warp != nullptr) {
            retest_warp(*warp, t);
        }
        if (warp != nullptr) sync_contact(*warp, t);
        if (outcome == Outcome::k_keep) return false;
        if (warp != nullptr) {
            warp->truth_tracked = false;
            warp->truth_end = t.stepped_to;
        }
        if (t.published && t.hidden_since.has_value() && !t.contact_published) {
            t.ending = true;
            return false;
        }
        if (outcome == Outcome::k_ended && !t.warped) report_unseen(t);
        m_over.insert_or_assign(t.state.spawn.id, now_tick);
        return true;
    });

    std::vector<ContactTarget> const& targets_now = *targets_at(now_tick);
    m_output.clear();
    m_output.reserve(m_tracked.size());
    m_presented.clear();
    m_presented.reserve(m_tracked.size());
    for (Tracked& t : m_tracked) {
        Warp* const warp = t.warped ? findWarp(t.state.spawn.id) : nullptr;
        bool const at_truth = warp == nullptr || isIdentity(warp->clock);
        if (!at_truth && !t.ending) {
            std::optional<ProjectileState> const drawn =
                drawWarp(*warp, now_tick, agents, targets_now);
            if (drawn.has_value()) m_presented.push_back(*drawn);
        }
        if (t.hidden_since.has_value()) {
            if (t.contact_published) continue;
            t.contact_published = true;
            t.published = true;
            m_output.push_back(t.contact_state);
            if (at_truth) m_presented.push_back(t.contact_state);
            continue;
        }
        t.published = true;
        m_output.push_back(t.state);
        if (at_truth) m_presented.push_back(t.state);
        if (!t.listed && !t.ever_hidden && isPredictableRemoteRound(t.state) &&
            t.state.spawn.spawn_timestamp <= now_tick && t.stepped_to == now_tick) {
            t.listed = true;
            m_new.push_back(t.state);
        }
    }
    std::erase_if(m_tracked, [&](Tracked const& t) {
        if (t.ending) m_over.insert_or_assign(t.state.spawn.id, now_tick);
        return t.ending;
    });
    for (Warp& w : m_warps) {
        if (w.truth_tracked || isIdentity(w.clock)) continue;
        std::optional<ProjectileState> const drawn = drawWarp(w, now_tick, agents, targets_now);
        if (drawn.has_value()) m_presented.push_back(*drawn);
    }
    m_clocks.clear();
    m_clocks.reserve(m_warps.size());
    for (Warp const& w : m_warps) m_clocks.push_back(RoundClock{w.id, w.clock});
}

RemoteProjectileReconstructor::Warp* RemoteProjectileReconstructor::findWarp(std::uint64_t id) {
    auto const it = std::ranges::find_if(m_warps, [&](Warp const& w) { return w.id == id; });
    return it == m_warps.end() ? nullptr : &*it;
}

void RemoteProjectileReconstructor::unhideWarp(std::uint64_t id) {
    Warp* const warp = findWarp(id);
    if (warp == nullptr) return;
    warp->clock =
        CatchUpClock{.origin = warp->clock.first_shown, .first_shown = warp->clock.first_shown};
    warp->contact_tick.reset();
    warp->done = false;
}

std::optional<ProjectileState> RemoteProjectileReconstructor::drawWarp(
    Warp& w, TickPoint now_tick, std::vector<PlayerState> const& agents,
    std::vector<ContactTarget> const& targets_now) {
    if (w.done || w.history.empty()) return std::nullopt;
    TickPoint const shown = presentedTick(w.clock, now_tick);
    std::int64_t const whole_ticks =
        std::max<std::int64_t>(0, toNanos(shown - w.fire_tick) / k_physics_tick_ns);
    TickPoint const s_tick = w.fire_tick + whole_ticks * k_tick;
    auto const state_at = [&](TickPoint tick) -> ProjectileState const& {
        auto const it = std::find_if(w.history.rbegin(), w.history.rend(),
                                     [&](TrueState const& e) { return e.tick <= tick; });
        return it == w.history.rend() ? w.history.front().state : it->state;
    };

    std::optional<TickPoint> end;
    auto const lower_end = [&](std::optional<TickPoint> tick) {
        if (tick.has_value() && (!end.has_value() || *tick < *end)) end = tick;
    };
    lower_end(w.contact_tick);
    if (!w.truth_tracked) lower_end(w.truth_end);
    lower_end(w.event_end);

    ProjectileState drawn = state_at(s_tick);
    Vec3Point<ExactLength> const prev =
        !w.drawn ? drawn.live.prev_position : (w.drawn_now < now_tick ? w.drawn_at : w.drawn_from);
    if (end.has_value() && s_tick >= *end) {
        bool const at_contact = w.contact_tick.has_value() && *w.contact_tick == *end;
        drawn = at_contact ? w.contact_state : state_at(*end);
        drawn.live.should_despawn = true;
        w.done = true;
    } else if (w.contact_tick.has_value()) {
        ProjectileState probe = drawn;
        probe.live.prev_position = prev;
        std::optional<RoundContact> const contact = firstAgentContact(probe, s_tick, targets_now);
        if (contact.has_value()) {
            drawn = probe;
            drawn.live.position = contact->point;
            drawn.live.should_despawn = true;
            w.done = true;
        }
    }
    if (!w.done && drawn.live.motion == ProjectileMotion::k_attached) {
        std::vector<ProjectileState> carried{drawn};
        carryAttachedProjectiles(agents, &carried);
        drawn = carried.front();
    }
    drawn.live.prev_position = prev;
    drawn.spawn.spawn_timestamp = now_tick - (s_tick - w.fire_tick);

    if (!w.drawn || w.drawn_now < now_tick) {
        w.drawn_from = prev;
        w.drawn_now = now_tick;
    }
    w.drawn = true;
    w.drawn_at = drawn.live.position;
    auto const keep_from = std::find_if(w.history.begin(), w.history.end(),
                                        [&](TrueState const& e) { return e.tick >= s_tick; });
    if (keep_from != w.history.end()) w.history.erase(w.history.begin(), keep_from);
    return drawn;
}

std::vector<ProjectileState> const& RemoteProjectileReconstructor::projectiles() const {
    return m_output;
}

std::vector<ProjectileState> const& RemoteProjectileReconstructor::presentedProjectiles() const {
    return m_presented;
}

std::vector<RoundClock> const& RemoteProjectileReconstructor::clocks() const { return m_clocks; }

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

std::vector<ProjectileState> const& RemoteProjectileReconstructor::newRounds() const {
    return m_new;
}

void RemoteProjectileReconstructor::relist() {
    for (Tracked& t : m_tracked) {
        t.listed = false;
        t.predicted_contact.reset();
    }
}

void RemoteProjectileReconstructor::notePredictedContact(std::uint64_t projectile_id,
                                                         TickPoint contact_tick,
                                                         Vec3Point<ExactLength> contact_point,
                                                         bool untouched) {
    auto const it = std::ranges::find_if(
        m_tracked, [&](Tracked const& t) { return t.state.spawn.id == projectile_id; });
    if (it == m_tracked.end() || !it->listed || it->hidden_since.has_value() ||
        it->stepped_to >= contact_tick) {
        return;
    }
    it->predicted_contact = Tracked::NotedContact{contact_tick, contact_point, untouched};
}

void RemoteProjectileReconstructor::reset() {
    m_new.clear();
    m_unseen.clear();
    m_tracked.clear();
    m_output.clear();
    m_bounces.clear();
    m_detonations.clear();
    m_leadable.clear();
    m_contact_targets.clear();
    m_warps.clear();
    m_presented.clear();
    m_clocks.clear();
    m_unmatched.clear();
    m_over.clear();
    m_last_listing.reset();
    m_last_step.reset();
}

std::vector<std::uint64_t> RemoteProjectileReconstructor::adoptListing(
    std::span<ProjectileState const> rounds, TickPoint tick) {
    if (m_last_listing.has_value() && tick < *m_last_listing) return {};
    m_last_listing = tick;

    std::vector<std::uint64_t> ended;
    for (Tracked const& t : m_tracked) {
        if (t.despawn_requested || t.finished_at.has_value()) continue;
        if (!actionPastLateWindow(t.state.spawn.spawn_timestamp, tick)) continue;
        bool const listed = std::ranges::any_of(rounds, [&](ProjectileState const& round) {
            return round.spawn.id == t.state.spawn.id;
        });
        if (!listed) ended.push_back(t.state.spawn.id);
    }
    for (std::uint64_t const id : ended) static_cast<void>(applyEnd(id, tick));

    for (ProjectileState const& round : rounds) {
        if (!isReconstructedRound(round, m_local_agent_id)) continue;
        std::uint64_t const id = round.spawn.id;
        auto const known = std::ranges::find_if(
            m_tracked, [&](Tracked const& t) { return t.state.spawn.id == id; });
        if (known != m_tracked.end()) {
            if (round.live.motion == ProjectileMotion::k_attached &&
                known->state.live.motion != ProjectileMotion::k_attached) {
                attach(*known, round.live.attached_agent, round.live.attach_offset,
                       round.live.armed_remaining_ns);
            }
            continue;
        }
        auto const unmatched = m_unmatched.find(id);
        bool const end_noted = unmatched != m_unmatched.end() && !unmatched->second.ends.empty();
        if (end_noted || m_over.contains(id)) continue;
        m_tracked.push_back(Tracked{.state = round,
                                    .stepped_to = tick,
                                    .muzzle = round.spawn.origin,
                                    .published = true,
                                    .warp_decided = true});
        if (unmatched == m_unmatched.end()) continue;
        std::optional<NetGameEvent> const noted_attach = unmatched->second.attach;
        m_unmatched.erase(unmatched);
        if (noted_attach.has_value() && noted_attach->tick > tick) {
            static_cast<void>(applyAttach(*noted_attach));
        }
    }
    return ended;
}

void RemoteProjectileReconstructor::setLocalAgent(std::uint64_t local_agent_id) {
    m_local_agent_id = local_agent_id;
    std::erase_if(m_tracked, [&](Tracked const& t) {
        if (t.state.spawn.owner != local_agent_id) return false;
        std::uint64_t const id = t.state.spawn.id;
        std::erase_if(m_warps, [&](Warp const& w) { return w.id == id; });
        m_over.insert_or_assign(id, m_last_step);
        return true;
    });
    std::erase_if(m_unmatched,
                  [&](auto const& entry) { return entry.second.owner == local_agent_id; });
}

void RemoteProjectileReconstructor::restartAs(std::uint64_t local_agent_id) {
    std::unordered_map<std::uint64_t, Unmatched> kept = std::move(m_unmatched);
    std::optional<TickPoint> const last_step = m_last_step;
    reset();
    m_local_agent_id = local_agent_id;
    std::erase_if(kept, [&](auto const& entry) { return entry.second.owner == local_agent_id; });
    m_unmatched = std::move(kept);
    m_last_step = last_step;
}

}  // namespace unbound
