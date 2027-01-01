/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/flag.hpp"
#include "unbound/state/flag.hpp"

// The flags a map starts with (one per ObjectiveKind::k_flag_stand). The flag's definitions
// (phases, geometry, grab/return rules) live in unbound/game/flag.hpp, its datum in
// unbound/state/flag.hpp and the pure flag rules every consumer (the sim, the server, both
// renderers) shares, the throw speed among them, in unbound/kinematics/flag.hpp; the algorithm that
// steps a flag through a tick lives in flag_step.hpp/.cpp (:sim).

namespace unbound {

static_assert(k_flag_no_zone == k_objective_unlinked,
              "a flag copies its stand's zone_index, so both spell 'no zone' alike");

/// \brief One `FlagState` at home per `ObjectiveKind::k_flag_stand` objective of `map`, in the
///   objectives' own order, `team_id`, `stand` and `zone_index` copied from the objective (x/y/z
///   rounded to mm); `owner_team` is 0.
/// \detail Every other objective kind is skipped. A map with no objectives yields an empty vector.
///   Pure.
[[nodiscard]] inline std::vector<FlagState> initialFlags(GameMap const& map) {
    std::vector<FlagState> flags;
    for (MapObjective const& objective : map.objectives) {
        if (objective.kind != ObjectiveKind::k_flag_stand) continue;
        FlagState flag;
        flag.spawn.team_id = objective.team_id;
        Vec3Point<ExactLength> const point{
            exactLengthFromMm(static_cast<std::int64_t>(std::llround(objective.x_mm))),
            exactLengthFromMm(static_cast<std::int64_t>(std::llround(objective.y_mm))),
            exactLengthFromMm(static_cast<std::int64_t>(std::llround(objective.z_mm)))};
        flag.spawn.stand = point;
        flag.spawn.zone_index = objective.zone_index;
        flag.live.position = point;
        flags.push_back(flag);
    }
    return flags;
}

}  // namespace unbound
