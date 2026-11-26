#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/animation/tube_layout.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"

// The tube search: measures a suit's tube switch keys against the tube promise model
// (animation/tube_layout.hpp) and refines each slot's swing anchor by a grid and a coordinate
// descent within a hard time budget. A tool library: nothing in the game links it; its rows are
// pasted into `k_tube_rows` (unbound/modelling/suit/tube_arms.hpp).
namespace unbound::tools {

/// \brief The tube search's time budget per slot (seconds): 900, about 2.7 times the slowest
///   slot's full refinement.
inline constexpr double k_tube_budget_s = 900.0;

/// \brief The grid stage: every swing anchor offset whose three components are multiples of
///   `k_tube_grid_step_mm` in [-k_tube_grid_reach_mm, k_tube_grid_reach_mm] (125 points with the
///   seed itself).
inline constexpr int k_tube_grid_reach_mm = 80;
inline constexpr int k_tube_grid_step_mm = 40;

/// \brief The coordinate descent's steps (mm), in order.
inline constexpr std::array<int, 5> k_tube_descent_steps_mm{20, 10, 5, 2, 1};

/// \brief The clearance (mm) below which the comfort term counts.
inline constexpr double k_tube_comfort_mm = 25.0;

/// \brief The weights of a slot score's terms: hard, soft, comfort; the length's weight is 1.
inline constexpr double k_tube_hard_weight = 1.0e6;
inline constexpr double k_tube_soft_weight = 1.0e3;
inline constexpr double k_tube_comfort_weight = 10.0;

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

/// \brief One slot's score terms (see `tubeSlotScore`) and their weighted total.
struct TubeSlotScore {
    double hard;
    double soft;
    double comfort;
    double length;
    /// \brief `k_tube_hard_weight * hard + k_tube_soft_weight * soft + k_tube_comfort_weight *
    ///   comfort + length`.
    [[nodiscard]] double total() const;
};

/// \brief The score of `row`'s slot `slot` on `suit`, with the sphere obstacles `trunks`.
/// \detail Over every gun `g` of `tubeSlotGuns(suit, slot)` with an engaged `tubeLayoutState(suit,
///   slot, g)` (`L`), with `K = tubeSwitchKeysOf(row, suit, slot, g)`, `m = measureTubePaths(L,
///   K, sample_mm, trunks)`, `a = measureTubeRightArm(L, K, sample_mm)`, `l =
///   measureLiftArmClearance(L, K)`, `M = k_tube_search_margin_mm` and `+(x) = max(0, x)`:
///   - `hard` sums `+(-m.body_mm) + +(m.right_reach_mm) + +(m.left_reach_mm) + +(m.held_step_mm -
///     k_tube_search_step_mm) + +(M - a.upper_arm_mm) + +(M - a.forearm_mm) + +(l.inside_ms -
///     k_switch_lift_inside_max_ms) + +(-l.return_mm) + +(K.stow.anchor.right + 1 mm -
///     K.swing.anchor.right)` (the last in mm: the swing lies right of every gun's stowed rear
///     face). 0 exactly when every hand target is in reach, the driven point moves at most
///     `k_tube_search_step_mm` per ms, both right arm capsules keep `M`, the lift arm holds the
///     gun at most `k_switch_lift_inside_max_ms` samples and clears it on its way back, no body
///     part is entered and the swing lies right of every stow.
///   - `soft` sums, over `c` in `m.main_mm, m.waist_mm, m.extra_mm, m.stowed_gun_mm`, `+(M - c)`;
///     `comfort` sums `+(k_tube_comfort_mm - c)` over the same (`+inf` adds 0). So `comfort >=
///     soft >= 0`.
///   - `length` is the sum of every incoming and outgoing leg length of `m`, divided by the gun
///     count; 0 with no gun.
///   Deterministic, pure.
/// \pre `suit` valid; `row.slots[slot]` engaged; `row.hand_over` and `row.take_over` equal
///   `k_tube_rows[suit]`'s (the right arm reads the table's); `sample_mm > 0`; every sphere of
///   `trunks` finite with `radius_mm >= 0`.
[[nodiscard]] TubeSlotScore tubeSlotScore(suit::SuitType suit, StowSlot slot,
                                          TubeSuitRow const& row, double sample_mm,
                                          std::span<TubeObstacleSphere const> trunks);

/// \brief The score of `row` on `suit`: the sum of `tubeSlotScore(suit, s, row, sample_mm,
///   trunks).total()` over every engaged slot `s`, with `trunks =
///   render::trunkObstacles(render::restThrusterTrunks(suit))`.
/// \pre as `tubeSlotScore`, for every engaged slot.
[[nodiscard]] double tubeRowScore(suit::SuitType suit, TubeSuitRow const& row, double sample_mm);

/// \brief The result of one refinement: the row, its score (`tubeRowScore` at
///   `k_tube_search_sample_mm` for a row, `tubeSlotScore(...).total()` for a slot), the seconds it
///   took, the number of scored candidates (the seed counted) and whether the budget cut it short.
struct TubeSearchResult {
    TubeSuitRow row;
    double score;
    double seconds;
    std::size_t evaluations;
    bool budget_hit;
};

/// \brief Refines the swing anchor of `seed`'s slot `slot` on `suit`; nothing else of the row
///   changes.
/// \detail Scores with `tubeSlotScore` at `k_tube_search_sample_mm` and the rest trunks
///   (`render::trunkObstacles(render::restThrusterTrunks(suit))`, computed once). Keeps a
///   candidate only when its total is strictly below the best so far. First the grid: offsets
///   `(dr, df, du)` of the seed's swing anchor, `dr` outermost and `du` innermost, each running
///   from `-k_tube_grid_reach_mm` to `+k_tube_grid_reach_mm` in `k_tube_grid_step_mm` steps,
///   the zero offset skipped. Then the descent from the grid's best: for each step of
///   `k_tube_descent_steps_mm` in order, sweeps repeat while a sweep improved. A sweep visits
///   `right`, `forward`, `up` in that order. On each it tries `+step`, then `-step`, keeps the
///   first strictly better one and goes on to the next coordinate. Before each candidate, once
///   `budget_s` seconds (wall clock from the call) have passed, no further candidate is scored
///   and `budget_hit` is true. No randomness: the result is a function of the arguments whenever
///   `budget_hit` is false. With `budget_s <= 0` the result is the seed with its score, 1
///   evaluation, `budget_hit` true.
/// \pre as `tubeSlotScore` for `seed`; `budget_s` finite.
[[nodiscard]] TubeSearchResult refineTubeSlot(suit::SuitType suit, StowSlot slot,
                                              TubeSuitRow const& seed, double budget_s);

/// \brief `refineTubeSlot` on every engaged slot of `seed`, one after the other, each with
///   `budget_s`: the swing anchors of the slots' results merged into `seed`. `score` is
///   `tubeRowScore` of the merged row at `k_tube_search_sample_mm` (the slots score
///   independently, so it equals the sum of the slots' scores); `seconds` and `evaluations` are
///   the slots' sums; `budget_hit` is true when any slot's is.
/// \pre as `refineTubeSlot`.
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
///   back, and the right arm (`measureTubeRightArm` on `row`'s keys at `k_tube_report_mm`, fields
///   `right arm upper` and `forearm`) (measured, not promised).
/// \pre `suit` valid.
[[nodiscard]] std::vector<std::string> tubeReport(suit::SuitType suit, TubeSuitRow const& row);

/// \brief `row` as the C++ initialiser of its `k_tube_rows` entry.
[[nodiscard]] std::string tubeRowText(TubeSuitRow const& row);

}  // namespace unbound::tools
