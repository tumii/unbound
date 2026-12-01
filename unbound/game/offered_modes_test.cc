/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/offered_modes.hpp"

#include "gtest/gtest.h"
#include "unbound/game/game_mode.hpp"

namespace unbound {
namespace {

// The three modes without finished server logic are hidden from every picker.
TEST(OfferedModesTest, ControlRoughballAndSliceWarsAreNotOffered) {
    EXPECT_FALSE(isOfferedMode(ModeKind::k_control));
    EXPECT_FALSE(isOfferedMode(ModeKind::k_roughball));
    EXPECT_FALSE(isOfferedMode(ModeKind::k_slice_wars));
}

// Every other declared mode is offered.
TEST(OfferedModesTest, EveryOtherModeIsOffered) {
    for (ModeKind const kind : k_all_mode_kinds) {
        bool const hidden = kind == ModeKind::k_control || kind == ModeKind::k_roughball ||
                            kind == ModeKind::k_slice_wars;
        EXPECT_EQ(isOfferedMode(kind), !hidden) << modeName(kind);
    }
}

// Usable at compile time, as its constexpr signature promises.
TEST(OfferedModesTest, IsUsableInAConstantExpression) {
    static_assert(!isOfferedMode(ModeKind::k_control));
    static_assert(isOfferedMode(ModeKind::k_duel));
    SUCCEED();
}

}  // namespace
}  // namespace unbound
