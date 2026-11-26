#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <vector>

#include "src/unbound/animation/tube_layout.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"

// The tube search: measures a suit's tube switch keys against the tube promise model
// (animation/tube_layout.hpp) and nudges the hand-authored key anchors by a bounded coordinate
// descent within a hard time budget. A tool library: nothing in the game links it; its rows are
// pasted into `k_tube_rows` (unbound/modelling/suit/tube_arms.hpp).
namespace unbound::tools {

/// \brief The tube search's time budget per suit and slot (seconds).
inline constexpr double k_tube_budget_s = 30.0;

/// \brief The coordinate descent's first and last anchor step (mm).
inline constexpr int k_tube_step_first_mm = 10;
inline constexpr int k_tube_step_last_mm = 1;

/// \brief The surface sampling the search scores with (mm; the report uses `k_tube_report_mm`).
inline constexpr double k_tube_search_sample_mm = 40.0;

/// \brief The clearance the search aims for beyond the model's own (mm): the shipped rows keep it
///   against the error of the coarse sampling the search scores with.
inline constexpr double k_tube_search_margin_mm = 3.0;

/// \brief The largest held-point move per 1 ms the search aims for (mm): the 20 mm bound less 1 mm
///   of margin.
inline constexpr double k_tube_search_step_mm = 19.0;

/// \brief The surface sampling of the report (mm).
inline constexpr double k_tube_report_mm = 15.0;

/// \brief The score of `row` on `suit`: over every slot of the row and every gun
///   `tubeSlotGuns` gives it, with `g = k_tube_search_margin_mm`: `1000 * (max(0, g - body_mm) +
///   max(0, g - main_mm) + max(0, right_reach_mm) + max(0, left_reach_mm)) + 100 * max(0, g -
///   waist_mm) + 1000 * max(0, held_step_mm - k_tube_search_step_mm)` plus the driven point's
///   path length of every leg divided by the gun count (`measureTubePaths` at `sample_mm`; the
///   measure samples at `tubeSampleShares`; no sphere obstacles). 0 would be no path at all; lower
///   is better.
/// \pre `suit` valid.
/// \todo ISSUE 26-10-19-05 Tube search refines only the anchors
[[nodiscard]] double tubeRowScore(suit::SuitType suit, TubeSuitRow const& row, double sample_mm);

/// \brief The result of one refinement: the row, its score, the seconds it took and the number
///   of scored candidates.
struct TubeSearchResult {
    TubeSuitRow row;
    double score;
    double seconds;
    std::size_t evaluations;
};

/// \brief Coordinate descent on the key anchors of `seed` (the hand-over and take-over anchors,
///   then every slot's swing anchor; one coordinate at a time, +step then -step, keeping a strictly
///   better score), the step halving from `k_tube_step_first_mm` to `k_tube_step_last_mm` once a
///   full sweep improves nothing; stops at the last step's quiet sweep or when `budget_s` seconds
///   (wall clock, the slots' budgets summed) have passed, keeping the best row found. No grid, no
///   restart, no random sample. Deterministic for a given budget that is never reached.
/// \pre `suit` valid.
[[nodiscard]] TubeSearchResult refineTubeRow(suit::SuitType suit, TubeSuitRow const& seed,
                                             double budget_s);

/// \brief The report lines of `row` on `suit`: per slot and gun (every `tubeSlotGuns` gun) the
///   minimum body, main and waist clearance (with where and when), the reach
///   excesses, the leg lengths, the tubes' maximum stretch (`tubeMaxStretch`), the largest
///   held-point move per 1 ms (`held_step_mm`) and the tube clearance per path
///   (`measureTubeClearance`); the last two tube measures read the shipped table. Beside these, the
///   gun against the suit's rest thruster trunks (`trunkObstacles(restThrusterTrunks(suit))`,
///   field `trunk`) and the other stowed guns (`stowed`), its share count (`shares`), and the tubes
///   against the trunks per path (`trunk`), stowed (`stow trunk`) and at rest (`rest trunk`). Then
///   one line per gun: `measureLiftArmClearance`, how many 1 ms samples of the switch the utility
///   arm turning into `k_switch_lift` is inside the gun box and the least distance of its turn
///   back, and the right arm (`measureTubeRightArm` at `k_tube_report_mm`, fields `right arm upper`
///   and `forearm`) (measured, not promised).
/// \pre `suit` valid.
[[nodiscard]] std::vector<std::string> tubeReport(suit::SuitType suit, TubeSuitRow const& row);

/// \brief `row` as the C++ initialiser of its `k_tube_rows` entry.
[[nodiscard]] std::string tubeRowText(TubeSuitRow const& row);

}  // namespace unbound::tools
