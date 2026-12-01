/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/spotting.hpp"

#include <cstdint>
#include <map>
#include <set>
#include <utility>
#include <vector>

#include "src/unbound/rules/enemy.hpp"
#include "src/unbound/rules/match.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"

namespace unbound {

namespace {

/// \brief This step's enemy marks of every spotter in `after`, by spotter: wrist lasers and
///   owned (owner != 0) marker turrets, enemies only.
std::map<std::uint64_t, std::set<std::uint64_t>> marksOf(WorldState const& after,
                                                         MatchState const& match) {
    std::map<std::uint64_t, std::set<std::uint64_t>> marks;
    for (PlayerState const& agent : after.agents) {
        if (!agent.live.look.laser_mark.has_value()) continue;
        std::uint64_t const spotter = agent.spawn.agent_id;
        std::uint64_t const marked = *agent.live.look.laser_mark;
        if (!isEnemy(match, spotter, marked)) continue;
        marks[spotter].insert(marked);
    }
    for (DeployableState const& deployable : after.deployables) {
        if (deployable.spawn.kind != DeployableKind::k_marker_turret) continue;
        if (deployable.spawn.owner == 0 || !deployable.live.marked_agent.has_value()) continue;
        std::uint64_t const spotter = deployable.spawn.owner;
        std::uint64_t const marked = *deployable.live.marked_agent;
        if (!isEnemy(match, spotter, marked)) continue;
        marks[spotter].insert(marked);
    }
    return marks;
}

/// \brief Whether `stamps` holds a stamp at `key` younger than `cooldown` at `now`.
template <class Key>
bool coolingDown(std::map<Key, TickPoint> const& stamps, Key const& key, TickPoint now,
                 NanosecondI64 cooldown) {
    auto const it = stamps.find(key);
    return it != stamps.end() && now - it->second < cooldown;
}

/// \brief Erases every stamp of `stamps` with now - stamp >= k_spot_target_cooldown.
template <class Key>
void eraseExpired(std::map<Key, TickPoint>& stamps, TickPoint now) {
    std::erase_if(
        stamps, [now](auto const& entry) { return now - entry.second >= k_spot_target_cooldown; });
}

}  // namespace

std::vector<Spot> foldSpots(SpotMemory& memory, WorldState const& after, MatchState const& match) {
    TickPoint const now = after.tick;
    auto marks = marksOf(after, match);
    std::vector<Spot> spots;
    for (auto const& [spotter, targets] : marks) {
        auto const previous = memory.marks.find(spotter);
        for (std::uint64_t const target : targets) {
            if (previous != memory.marks.end() && previous->second.contains(target)) continue;
            auto const team_key = std::pair{teamOf(match, spotter), target};
            if (coolingDown(memory.announced, team_key, now, k_spot_target_cooldown)) continue;
            if (coolingDown(memory.said, spotter, now, k_spot_spotter_cooldown)) continue;
            spots.push_back(Spot{.spotter = spotter, .target = target});
            memory.announced[team_key] = now;
            memory.said[spotter] = now;
        }
    }
    memory.marks = std::move(marks);
    eraseExpired(memory.announced, now);
    eraseExpired(memory.said, now);
    return spots;
}

}  // namespace unbound
