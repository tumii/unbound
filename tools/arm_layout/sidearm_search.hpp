#pragma once

#include <cstddef>

#include "src/unbound/animation/joint_limits.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/sidearm_harness.hpp"

// The side-arm harness search: a descent on a suit's harness row
// (unbound/modelling/suit/sidearm_harness.hpp) against the side-arm promise model
// (animation/sidearm_model.hpp). A tool library: nothing in the game links it; its rows are pasted
// into `k_sidearm_harness_rows`.
namespace unbound::tools {

/// \brief The result of one search: the harness row and its asserted violation count.
struct SidearmSearchResult {
    SidearmHarness harness;
    std::size_t violations;
};

/// \brief The starting row of `type`: `{round5(forearm_length / 2), round5((forearm_radius.start +
///   forearm_radius.end) / 2), 180}` (mm, mm, degrees) of the suit's body proportions, `round5` the
///   nearest multiple of 5 (halves away from zero): the pin on the core forearm's underside at
///   mid-length, a half turn. Admissible. Pure.
/// \pre `type` valid.
[[nodiscard]] SidearmHarness sidearmSearchStart(suit::SuitType type);

/// \brief The number of entries of `sidearmViolations(table, harness, type)` with
///   `sidearmViolationAsserted`. Pure, deterministic.
/// \pre `type` valid; `table.suit == type`.
[[nodiscard]] std::size_t sidearmAssertedCount(JointLimitTable const& table,
                                               SidearmHarness const& harness, suit::SuitType type);

/// \brief Descent from `sidearmSearchStart(type)` over the moves, in this order, -5, +5, -10,
///   +10, -20, +20 mm on `pivot_back`, then the same on `pivot_below`, then -5, +5, -15, +15
///   degrees on `rest_angle`: each round scores every admissible move (`sidearmHarnessAdmissible`)
///   by (asserted `sidearmViolations` count, `|rest_angle - 180| + |pivot_back - start.pivot_back|
///   + |pivot_below - start.pivot_below|`), compared lexicographically, and applies the best one
///   (ties to the earliest move) only when it is strictly better than the current row; it stops
///   when no move is. `violations` is the asserted count of the result. Deterministic.
/// \pre `type` valid; `table.suit == type`.
[[nodiscard]] SidearmSearchResult searchSidearmHarness(suit::SuitType type,
                                                       JointLimitTable const& table);

}  // namespace unbound::tools
