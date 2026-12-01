/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <string>
#include <vector>

#include "src/unbound/animation/tube_layout.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"

// The tube report: measures a suit's tube switch keys against the tube promise model
// (animation/tube_layout.hpp) and prints what it measured. A tool library: nothing in the game
// links it; the rows it reads are `k_tube_rows` (unbound/modelling/suit/tube_arms.hpp).
namespace unbound::tools {

/// \brief The surface sampling of the report (mm).
inline constexpr double k_tube_report_mm = 15.0;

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

}  // namespace unbound::tools
