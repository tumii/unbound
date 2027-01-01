/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/zone_flag_mode.hpp"

#include <gtest/gtest.h>

#include "unbound/game/game_mode.hpp"

namespace unbound {
namespace {

static_assert(modePlaysZoneFlags(ModeKind::k_ctf), "usable in constant expressions");

TEST(ModePlaysZoneFlagsTest, IsTrueForCtfAndNoOtherMode) {
    for (ModeKind const kind : k_all_mode_kinds) {
        EXPECT_EQ(modePlaysZoneFlags(kind), kind == ModeKind::k_ctf) << modeName(kind);
    }
}

}  // namespace
}  // namespace unbound
