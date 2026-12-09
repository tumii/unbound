/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <utility>
#include <vector>

#include "unbound/common/units.hpp"
#include "unbound/state/match.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

/// \brief A spot: `spotter` started marking enemy `target` and the cooldowns let it through.
struct Spot {
    std::uint64_t spotter = 0;
    std::uint64_t target = 0;
    [[nodiscard]] bool operator==(Spot const&) const = default;
};

/// \brief What foldSpots carries from tick to tick.
struct SpotMemory {
    /// By spotter: the enemies its wrist laser or its marker turrets rested on in the last step.
    std::map<std::uint64_t, std::set<std::uint64_t>> marks;
    /// By (spotter's team, target): the tick of the last spot of that target to that team.
    std::map<std::pair<std::uint8_t, std::uint64_t>, TickPoint> announced;
    /// By spotter: the tick of its last spot.
    std::map<std::uint64_t, TickPoint> said;
};

/// \brief How long a target spotted to a team stays unannounced to that team again.
inline constexpr NanosecondI64 k_spot_target_cooldown = 5'000'000'000 * ns;
/// \brief How long a spotter stays silent after one of its spots.
inline constexpr NanosecondI64 k_spot_spotter_cooldown = 2'000'000'000 * ns;

/// \brief The spots of one step, in ascending (spotter, target) order.
/// \detail now = after.tick. This step's marks of spotter s: `look.laser_mark` of the agent with
///   id s in `after.agents` when set and isEnemy(match, s, mark); and `live.marked_agent` of
///   every k_marker_turret deployable in `after.deployables` with spawn.owner == s != 0, when
///   set and isEnemy(match, s, marked). A pair (s, t) is new when t is not in memory.marks[s]
///   (the previous step's marks). For each new pair in ascending order: skipped when
///   memory.announced[(teamOf(match, s), t)] exists and now - it < k_spot_target_cooldown;
///   skipped when memory.said[s] exists and now - it < k_spot_spotter_cooldown; otherwise
///   Spot{s, t} is returned and both stamps become now (so a later pair of the same step sees
///   them). A mark held across steps is not new, so it spots once, however long it is held; a
///   skipped pair is not retried while held. Releasing the laser key off the large carrier ends
///   the wrist-laser mark on the step that applies the release (`laserShown` turns false, so
///   `look.laser_mark` is empty; see `AgentLook::laser_mark`), so lasering the same target again
///   makes a new pair. Afterwards memory.marks holds exactly this step's
///   marks (a spotter without any is erased), and every stamp with now - stamp >=
///   k_spot_target_cooldown is erased. The rule does not read the mode's team count: in a
///   teamless match every other agent is an enemy. Deterministic (ordered containers only).
[[nodiscard]] std::vector<Spot> foldSpots(SpotMemory& memory, WorldState const& after,
                                          MatchState const& match);

}  // namespace unbound
