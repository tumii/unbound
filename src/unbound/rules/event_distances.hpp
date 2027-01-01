/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

/// \brief What the server remembers between steps to measure event distances.
struct EventOrigins {
    std::map<std::uint64_t, Vec3Point<ExactLength>> round_muzzle;  ///< projectile id -> muzzle
    /// Indexed by flag team id: where that flag's last throw started, while it is still out. Never
    /// a flag that captures a zone.
    std::array<std::optional<Vec3Point<ExactLength>>, k_max_teams + 1> flag_throw;
};

/// \brief One step's distances, aligned with that step's event lists.
struct StepDistances {
    std::vector<std::int32_t> death_mm;  ///< one per `events.deaths` entry, same order
    std::vector<std::int32_t> flag_mm;   ///< one per `events.flags` entry, same order
    [[nodiscard]] bool operator==(StepDistances const&) const = default;
};

/// \brief Folds one world step into `origins` and returns the step's distances.
/// \pre `after` was produced by stepWorld from `before` with `events`; called once per step in
///   tick order.
/// \detail Distances are 3D, rounded to the nearest mm and clamped to [0, INT32_MAX]. An agent's
///   position is read from `before`, else from `after`, unless stated otherwise below. In order:
///   1. Every `round_muzzle` entry whose id is not a projectile of `before` is erased.
///   2. Every FireEvent adds `round_muzzle[projectile_id] = position`.
///   3. `death_mm[i]` for `events.deaths[i]`: 0 unless `midair`. Else with D = the last
///      DamageEvent of `events.damage` whose target is the victim and whose amount > 0: the
///      distance from `round_muzzle[D.projectile_id]` to `D.position`; 0 when there is no such
///      D, `D.projectile_id == 0`, or the id has no entry.
///   4. `flag_mm[i]` for `events.flags[i]`, in list order, each event also updating the memory
///      of its `flag_team` (a `flag_team > k_max_teams` gives 0 and changes nothing):
///      - an event with a `zone_index` other than `k_flag_no_zone` gives 0 and changes no memory.
///      - k_thrown: 0; `flag_throw[flag_team]` = the thrower's position, or cleared when the
///        thrower is in neither world.
///      - k_grabbed with origin k_air: the distance from `flag_throw[flag_team]` to the
///        grabber's position in `after` (else `before`) when a throw is remembered and the
///        grabber is in either world, else 0; then the entry is cleared.
///      - k_returned with an origin other than k_timer: the distance from that flag's
///        `live.position` in `before` to its `spawn.stand`; 0 when `before` has no flag of
///        that team that captures no zone; then the entry is cleared.
///      - every other flag event: 0; the entry is cleared.
///   So a throw and its catch in two different steps measure the pass; a round keeps its
///   muzzle through the step in which it ends. Pure apart from `origins`.
[[nodiscard]] StepDistances foldEventOrigins(EventOrigins& origins, WorldState const& before,
                                             WorldState const& after,
                                             WorldStepEvents const& events);

}  // namespace unbound
