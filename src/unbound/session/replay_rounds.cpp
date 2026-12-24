/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/replay_rounds.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "src/unbound/net/launch_offset.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "unbound/common/interp.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/state/projectile.hpp"

namespace unbound {

namespace {

/// \brief The team of the agent in `agents` whose `spawn.agent_id` is `owner`, or 0 when none is.
std::uint8_t ownerTeam(std::span<PlayerState const> agents, std::uint64_t owner) {
    auto const found = std::ranges::find_if(
        agents, [&](PlayerState const& agent) { return agent.spawn.agent_id == owner; });
    return found == agents.end() ? std::uint8_t{0} : found->spawn.team_id;
}

/// \brief Whether a fire with `weapon` is remembered as a non-beam round: not `k_none`, not a
///   beam body and not the thrown flag.
bool ghostable(weapon::WeaponType weapon) {
    if (weapon == weapon::WeaponType::k_none) return false;
    weapon::ProjectileType const body = weapon::projectile(weapon);
    return !isBeamProjectile(body) && body != weapon::ProjectileType::k_flag;
}

/// \brief The chord speed of one axis, `delta` over `span_ns`, rounded to the mm/s and clamped to
///   +-k_max_wire_speed_mm_s.
/// \pre span_ns > 0.
ExactSpeed chordSpeed(ExactLength delta, std::int64_t span_ns) {
    double const raw =
        static_cast<double>(toMillimeters(delta)) * 1e9 / static_cast<double>(span_ns);
    std::int64_t const rounded = std::clamp(static_cast<std::int64_t>(std::llround(raw)),
                                            -k_max_wire_speed_mm_s, k_max_wire_speed_mm_s);
    return rounded * (mm / s);
}

/// \brief Whether `world` holds a projectile with id `id`.
bool holdsProjectile(WorldState const& world, std::uint64_t id) {
    return std::ranges::any_of(world.projectiles,
                               [id](ProjectileState const& p) { return p.spawn.id == id; });
}

}  // namespace

bool ReplayRoundQueue::applyEnd(NetGameEvent const& end, std::span<PlayerState const> agents) {
    auto const fire = m_fires.find(end.projectile_id);
    if (fire != m_fires.end()) {
        NetGameEvent const& f = fire->second;
        std::optional<Vec3Point<ExactLength>> const position = endPosition(end, f);
        if (!position) return true;
        m_queued.push_back(EndedRound{f.projectile_id, f.weapon, f.position, f.tick, *position,
                                      end.tick, f.owner, ownerTeam(agents, f.owner)});
        m_fires.erase(fire);
        return true;
    }
    auto const round = m_rounds.find(end.projectile_id);
    if (round == m_rounds.end()) return false;
    Round& r = round->second;
    if (r.end_tick || end.tick < r.fire.tick) return true;
    std::optional<Vec3Point<ExactLength>> const position = endPosition(end, r.fire);
    if (!position) return true;
    r.end_tick = end.tick;
    r.end_position = *position;
    return true;
}

void ReplayRoundQueue::addEvents(std::span<NetGameEvent const> events,
                                 std::span<PlayerState const> agents) {
    for (NetGameEvent const& event : events) {
        if (event.kind == NetEventKind::k_fire) {
            if (isBeamProjectile(weapon::projectile(event.weapon))) {
                m_fires.insert_or_assign(event.projectile_id, event);
            } else if (ghostable(event.weapon)) {
                Round round;
                round.fire = event;
                round.owner_team = ownerTeam(agents, event.owner);
                m_rounds.try_emplace(event.projectile_id, round);
            }
            auto const early_end = m_early_ends.extract(event.projectile_id);
            if (!early_end.empty() && early_end.mapped().tick >= event.tick) {
                static_cast<void>(applyEnd(early_end.mapped(), agents));
            }
            continue;
        }
        if (event.kind != NetEventKind::k_despawn && event.kind != NetEventKind::k_explosion) {
            continue;
        }
        if (!applyEnd(event, agents)) m_early_ends.try_emplace(event.projectile_id, event);
    }
}

void ReplayRoundQueue::noteWorld(WorldState const& world) {
    for (ProjectileState const& projectile : world.projectiles) {
        m_seen.insert_or_assign(projectile.spawn.id, world.tick);
    }
}

// ISSUE 26-12-15-08 A live round sighted per tick but ending between k_low records stops at its
// sighting ISSUE 26-12-15-09 Live-buffer ghost handover steps up to 20 m for a few chaingun-L
// rounds
void ReplayRoundQueue::applyGhosts(WorldState* world, replay::RoundSightings const* sightings) {
    std::int64_t const x_ns = toNanos(world->tick);
    std::int64_t const max_span_ns = replay::k_backfill_max_span_ticks * k_physics_tick_ns;
    std::vector<ProjectileState> ghosts;
    for (auto& [id, round] : m_rounds) {
        std::int64_t const t0_ns = toNanos(round.fire.tick);
        std::optional<replay::RoundSighting> const sighting =
            sightings != nullptr ? sightings->find(id) : std::nullopt;
        bool end_anchor = false;
        std::int64_t ta_ns = 0;
        Vec3Point<ExactLength> pa;
        if (sighting && toNanos(sighting->tick) > t0_ns) {
            ta_ns = toNanos(sighting->tick);
            pa = sighting->position;
        } else if (round.end_tick && toNanos(*round.end_tick) > t0_ns) {
            end_anchor = true;
            ta_ns = toNanos(*round.end_tick);
            pa = round.end_position;
        } else {
            continue;
        }
        std::int64_t const span_ns = ta_ns - t0_ns;
        if (span_ns > max_span_ns) continue;

        ProjectileState ghost;
        ghost.spawn.id = id;
        ghost.spawn.owner = round.fire.owner;
        ghost.spawn.owner_team = round.owner_team;
        ghost.spawn.weapon = round.fire.weapon;
        ghost.spawn.spawn_timestamp = round.fire.tick;
        ghost.spawn.origin = round.fire.position;
        ghost.live.velocity = Vec3<ExactSpeed>{chordSpeed(pa.x - round.fire.position.x, span_ns),
                                               chordSpeed(pa.y - round.fire.position.y, span_ns),
                                               chordSpeed(pa.z - round.fire.position.z, span_ns)};
        ghost.live.motion = ProjectileMotion::k_free;
        if (x_ns >= t0_ns && x_ns < ta_ns) {
            if (end_anchor && holdsProjectile(*world, id)) continue;
            std::erase_if(world->projectiles,
                          [id](ProjectileState const& p) { return p.spawn.id == id; });
            ghost.live.position =
                lerpPoint(round.fire.position, pa,
                          static_cast<double>(x_ns - t0_ns) / static_cast<double>(span_ns));
            ghost.live.prev_position = ghost.live.position;
            ghosts.push_back(ghost);
        } else if (end_anchor && x_ns >= ta_ns && x_ns < ta_ns + k_replay_round_end_window_ns &&
                   !round.end_shown && !holdsProjectile(*world, id)) {
            ghost.live.position = pa;
            ghost.live.prev_position = pa;
            ghost.live.should_despawn = true;
            round.end_shown = true;
            ghosts.push_back(ghost);
        }
    }
    world->projectiles.insert(world->projectiles.end(), ghosts.begin(), ghosts.end());
}

std::vector<EndedRound> ReplayRoundQueue::takeDue(TickPoint tick) {
    std::vector<EndedRound> due;
    std::vector<EndedRound> kept;
    for (EndedRound const& round : m_queued) {
        if (round.end_tick > tick) {
            kept.push_back(round);
        } else if (!m_seen.contains(round.id)) {
            due.push_back(round);
        }
    }
    m_queued = std::move(kept);

    std::int64_t const tick_ns = toNanos(tick);
    auto const expired = [&](TickPoint const at) {
        return tick_ns - toNanos(at) > k_trail_history_retention_ns;
    };
    std::erase_if(m_seen, [&](auto const& entry) {
        return expired(entry.second) &&
               std::ranges::none_of(
                   m_queued, [&](EndedRound const& round) { return round.id == entry.first; });
    });
    std::erase_if(m_fires, [&](auto const& entry) { return expired(entry.second.tick); });
    std::erase_if(m_rounds, [&](auto const& entry) { return expired(entry.second.fire.tick); });
    std::erase_if(m_early_ends, [&](auto const& entry) { return expired(entry.second.tick); });
    return due;
}

void ReplayRoundQueue::reset() {
    m_fires.clear();
    m_rounds.clear();
    m_early_ends.clear();
    m_queued.clear();
    m_seen.clear();
}

}  // namespace unbound
