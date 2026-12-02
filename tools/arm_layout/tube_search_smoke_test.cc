/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke: the tube report of every shipped suit's row names, per gun, the gun against the rest
// trunks and the other stowed guns, its share count, the tubes against the trunks and the right
// arm (field names from `tubeReport`'s brief; the layout is not checked).

#include <gtest/gtest.h>

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/animation/tube_layout.hpp"
#include "tools/arm_layout/tube_search.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"

namespace unbound::tools {
namespace {

std::size_t linesWith(std::vector<std::string> const& lines, std::string_view field) {
    std::size_t n = 0;
    for (std::string const& l : lines) {
        if (l.find(field) != std::string::npos) ++n;
    }
    return n;
}

TEST(TubeReportSmokeTest, EveryGunReportsTrunksStowedGunsSharesAndTheRightArm) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        SCOPED_TRACE(static_cast<int>(suit));
        std::size_t guns = 0;
        for (StowSlot const slot : {StowSlot::k_small, StowSlot::k_medium}) {
            guns += tubeSlotGuns(suit, slot).size();
        }
        std::vector<std::string> const lines =
            tubeReport(suit, k_tube_rows[static_cast<std::size_t>(suit)]);
        ASSERT_FALSE(lines.empty());
        for (std::string_view const field : {"trunk", "stowed", "shares", "stow trunk",
                                             "rest trunk", "right arm upper", "forearm"}) {
            EXPECT_GE(linesWith(lines, field), guns) << field;
        }
    }
}

}  // namespace
}  // namespace unbound::tools
