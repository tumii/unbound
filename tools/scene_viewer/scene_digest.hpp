/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

// The outcome digest scene_trace writes for `--digest`: one line per kill and flag event, per-pair
// hit totals and every scripted agent's final armor, so a scene author learns whether the scripted
// outcome happened without reading the raw trace.
namespace unbound::tools {

/// \brief Per-pair hit totals of a digest.
struct SceneHitTotals {
    int count = 0;   ///< DamageEvents with amount > 0
    int damage = 0;  ///< sum of their amounts
};

/// \brief What a scene run has produced so far for its digest.
struct SceneDigest {
    std::vector<std::string> lines;  ///< `kill` and `flag` lines, in order, without newlines
    std::map<std::pair<std::uint64_t, std::uint64_t>, SceneHitTotals> hits;  ///< (source, target)
};

/// \brief The display name of agent `agent_id` in `script`: `agents[id].name`, else
///   `botDisplayName(agents[id].suit)`; `agent<id>` when the id is not an index of
///   `script.agents`. Pure.
[[nodiscard]] std::string sceneAgentName(SceneScript const& script, std::uint64_t agent_id);

/// \brief Adds scene tick `tick` (`before` stepped to `after` with `events`) to `digest`.
/// \pre `digest != nullptr`; `tick >= 0`; `after` and `events` come from stepping `before`.
/// \detail Appends one `kill t_ms=<int> killer="<name>" victim="<name>" weapon=<weapon::name>
///   cause=<projectile|explosion|melee|environment|collision> distance_m=<%.1f> midair=<0|1>`
///   line per DeathEvent in event order, then one `flag t_ms=<int> kind=<grabbed|dropped|thrown|
///   returned|captured> agent="<name>" flag_team=<int> agent_team=<int>` line per FlagEvent in
///   event order, which ends with ` zone=<int>` (the event's `zone_index`) for a zone flag and
///   for no other, with `t_ms = tick * 10` (the `--do` time base, so a death the trace prints under
///   `tick <(tick + 1) * 10 ms>` reads `t_ms=<tick * 10>`). `distance_m` is the distance between
///   killer's and victim's `live.body.position` in `before`, metres, one decimal; 0.0 when killer
///   equals victim or either is absent from `before`. Names from `sceneAgentName`, printed
///   verbatim between double quotes. Every DamageEvent with `amount > 0` adds 1 to
///   `hits[{source_owner, target_agent}].count` and its amount to `.damage` (self and environment
///   damage under the ids the event names); zero-amount events add nothing. `after` is not read.
void accumulateDigest(SceneDigest* digest, SceneScript const& script, std::int64_t tick,
                      WorldState const& before, WorldState const& after,
                      WorldStepEvents const& events);

/// \brief The digest text: `digest.lines` in order, then `hits source="<name>" target="<name>"
///   count=<int> damage=<int>` per `hits` entry by ascending (source, target), then one `final
///   agent="<name>" alive=<0|1> armor=<int>` line per `script.agents` index in order, alive 1
///   when an agent with that id is in `final_world.agents` and armor its `live.vitals.armor`
///   (alive 0 and armor 0 when absent). Every line ends in `\n`. Pure.
[[nodiscard]] std::string formatDigest(SceneDigest const& digest, SceneScript const& script,
                                       WorldState const& final_world);

}  // namespace unbound::tools
