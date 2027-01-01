/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/event_distances.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

#include "unbound/game/flag.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"

namespace unbound {

namespace {

/// \brief The 3D distance between `a` and `b`, rounded to the nearest mm and clamped to
///   [0, INT32_MAX].
std::int32_t distanceMm(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    auto const d = a - b;
    auto const x = static_cast<double>(d.x.numerical_value_in(mm));
    auto const y = static_cast<double>(d.y.numerical_value_in(mm));
    auto const z = static_cast<double>(d.z.numerical_value_in(mm));
    double const length = std::round(std::sqrt((x * x) + (y * y) + (z * z)));
    double const limit = static_cast<double>(std::numeric_limits<std::int32_t>::max());
    return static_cast<std::int32_t>(std::min(length, limit));
}

/// \brief The position of the agent with `id` in `first`, else in `second`, else empty.
std::optional<Vec3Point<ExactLength>> agentPosition(WorldState const& first,
                                                    WorldState const& second, std::uint64_t id) {
    for (WorldState const* world : {&first, &second}) {
        auto const it = std::ranges::find(
            world->agents, id, [](PlayerState const& agent) { return agent.spawn.agent_id; });
        if (it != world->agents.end()) return it->live.body.position;
    }
    return std::nullopt;
}

/// \brief The distance of one death per step 3 of foldEventOrigins.
std::int32_t deathDistance(EventOrigins const& origins, WorldStepEvents const& events,
                           DeathEvent const& death) {
    if (!death.midair) return 0;
    auto const attributed = std::ranges::find_if(
        events.damage.rbegin(), events.damage.rend(), [&](DamageEvent const& event) {
            return event.target_agent == death.victim && event.amount > 0;
        });
    if (attributed == events.damage.rend() || attributed->projectile_id == 0) return 0;
    auto const muzzle = origins.round_muzzle.find(attributed->projectile_id);
    if (muzzle == origins.round_muzzle.end()) return 0;
    return distanceMm(muzzle->second, attributed->position);
}

/// \brief The distance of one flag event per step 4 of foldEventOrigins, updating `throw_origin`
///   (the memory of the event's flag team).
std::int32_t flagDistance(std::optional<Vec3Point<ExactLength>>& throw_origin,
                          WorldState const& before, WorldState const& after,
                          FlagEvent const& event) {
    if (event.kind == FlagEventKind::k_thrown) {
        throw_origin = agentPosition(before, after, event.agent);
        return 0;
    }
    std::int32_t distance = 0;
    if (event.kind == FlagEventKind::k_grabbed && event.origin == FlagEventOrigin::k_air &&
        throw_origin.has_value()) {
        auto const catcher = agentPosition(after, before, event.agent);
        if (catcher.has_value()) distance = distanceMm(*throw_origin, *catcher);
    } else if (event.kind == FlagEventKind::k_returned &&
               event.origin != FlagEventOrigin::k_timer) {
        auto const flag = std::ranges::find_if(before.flags, [&event](FlagState const& f) {
            return f.spawn.team_id == event.flag_team && f.spawn.zone_index == k_flag_no_zone;
        });
        if (flag != before.flags.end()) {
            distance = distanceMm(flag->live.position, flag->spawn.stand);
        }
    }
    throw_origin.reset();
    return distance;
}

}  // namespace

StepDistances foldEventOrigins(EventOrigins& origins, WorldState const& before,
                               WorldState const& after, WorldStepEvents const& events) {
    std::set<std::uint64_t> live;
    for (ProjectileState const& projectile : before.projectiles) live.insert(projectile.spawn.id);
    std::erase_if(origins.round_muzzle,
                  [&](auto const& entry) { return !live.contains(entry.first); });
    for (FireEvent const& fire : events.fires) {
        origins.round_muzzle[fire.projectile_id] = fire.position;
    }
    StepDistances result;
    result.death_mm.reserve(events.deaths.size());
    for (DeathEvent const& death : events.deaths) {
        result.death_mm.push_back(deathDistance(origins, events, death));
    }
    result.flag_mm.reserve(events.flags.size());
    for (FlagEvent const& event : events.flags) {
        if (event.zone_index != k_flag_no_zone || event.flag_team > k_max_teams) {
            result.flag_mm.push_back(0);
            continue;
        }
        result.flag_mm.push_back(
            flagDistance(origins.flag_throw[event.flag_team], before, after, event));
    }
    return result;
}

}  // namespace unbound
