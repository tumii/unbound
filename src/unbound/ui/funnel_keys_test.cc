/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/funnel_keys.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <set>

#include "unbound/game/game_mode.hpp"
#include "unbound/game/player_role.hpp"

namespace unbound::ui {
namespace {

constexpr PlayerRole k_all_roles[] = {PlayerRole::k_flex, PlayerRole::k_capper,
                                      PlayerRole::k_offense, PlayerRole::k_defense,
                                      PlayerRole::k_on_flag};

// Every field the kind does not name keeps its default.
void expectOnly(FunnelDigitAction const& a, FunnelDigitKind kind, std::uint8_t team = 0,
                PlayerRole role = PlayerRole::k_flex, int loadout = 0) {
    EXPECT_EQ(a.kind, kind);
    EXPECT_EQ(a.team, team);
    EXPECT_EQ(a.role, role);
    EXPECT_EQ(a.loadout, loadout);
}

TEST(FunnelKeysTest, RoleStepWinsThenTeamActiveElseLoadout) {
    EXPECT_EQ(funnelKeyStep(false, false), FunnelKeyStep::k_loadout);
    EXPECT_EQ(funnelKeyStep(true, false), FunnelKeyStep::k_team);
    EXPECT_EQ(funnelKeyStep(false, true), FunnelKeyStep::k_role);
    EXPECT_EQ(funnelKeyStep(true, true), FunnelKeyStep::k_role);
}

TEST(FunnelKeysTest, TeamDigitIsOneForTheTeamlessTeamElseTheTeam) {
    EXPECT_EQ(teamDigit(k_merc_team, 0), 1);
    for (std::uint8_t n = 1; n <= k_max_teams; ++n) {
        for (std::uint8_t t = 1; t <= n; ++t) EXPECT_EQ(teamDigit(t, n), t) << int(n);
    }
}

TEST(FunnelKeysTest, RoleDigitsAreDistinctAndFollowTheDocumentedOrder) {
    std::set<int> digits;
    for (PlayerRole r : k_all_roles) digits.insert(roleDigit(r));
    EXPECT_EQ(digits.size(), k_player_role_count);
    EXPECT_EQ(roleDigit(PlayerRole::k_flex), k_flex_role_digit);
    EXPECT_EQ(roleDigit(PlayerRole::k_capper), 1);
    EXPECT_EQ(roleDigit(PlayerRole::k_offense), 2);
    EXPECT_EQ(roleDigit(PlayerRole::k_defense), 3);
    EXPECT_EQ(roleDigit(PlayerRole::k_on_flag), 4);
}

TEST(FunnelKeysTest, RoleDigitRoundTripsThroughFunnelDigitAction) {
    for (std::uint8_t n = 0; n <= k_max_teams; ++n) {
        for (PlayerRole r : k_all_roles) {
            expectOnly(funnelDigitAction(FunnelKeyStep::k_role, n, roleDigit(r)),
                       FunnelDigitKind::k_role, 0, r);
        }
    }
}

TEST(FunnelKeysTest, TeamDigitRoundTripsThroughFunnelDigitAction) {
    expectOnly(funnelDigitAction(FunnelKeyStep::k_team, 0, teamDigit(k_merc_team, 0)),
               FunnelDigitKind::k_team, k_merc_team);
    for (std::uint8_t n = 1; n <= k_max_teams; ++n) {
        for (std::uint8_t t = 1; t <= n; ++t) {
            expectOnly(funnelDigitAction(FunnelKeyStep::k_team, n, teamDigit(t, n)),
                       FunnelDigitKind::k_team, t);
        }
    }
}

TEST(FunnelKeysTest, TeamlessTeamStepHasOnePlayDigitAndSpectate) {
    for (int d = 0; d <= 9; ++d) {
        FunnelDigitAction const a = funnelDigitAction(FunnelKeyStep::k_team, 0, d);
        if (d == 1) {
            expectOnly(a, FunnelDigitKind::k_team, k_merc_team);
        } else if (d == 8) {
            expectOnly(a, FunnelDigitKind::k_spectate);
        } else {
            expectOnly(a, FunnelDigitKind::k_none);
        }
    }
}

TEST(FunnelKeysTest, TeamStepDigitsPickTeamsAutoAndSpectate) {
    for (std::uint8_t n = 1; n <= k_max_teams; ++n) {
        for (int d = 0; d <= 9; ++d) {
            SCOPED_TRACE(testing::Message() << "teams " << int(n) << " digit " << d);
            FunnelDigitAction const a = funnelDigitAction(FunnelKeyStep::k_team, n, d);
            if (d == 0) {
                expectOnly(a, FunnelDigitKind::k_auto_team);
            } else if (d == 8) {
                expectOnly(a, FunnelDigitKind::k_spectate);
            } else if (d <= n) {
                expectOnly(a, FunnelDigitKind::k_team, static_cast<std::uint8_t>(d));
            } else {
                expectOnly(a, FunnelDigitKind::k_none);
            }
        }
    }
}

TEST(FunnelKeysTest, TheDigitPastTheLastTeamPicksNothing) {
    for (std::uint8_t n = 1; n < k_max_teams; ++n) {
        EXPECT_EQ(funnelDigitAction(FunnelKeyStep::k_team, n, n).kind, FunnelDigitKind::k_team);
        EXPECT_EQ(funnelDigitAction(FunnelKeyStep::k_team, n, n + 1).kind, FunnelDigitKind::k_none);
    }
}

TEST(FunnelKeysTest, RoleStepDigitsAboveFourPickNothing) {
    for (std::uint8_t n = 0; n <= k_max_teams; ++n) {
        for (int d = 5; d <= 9; ++d) {
            expectOnly(funnelDigitAction(FunnelKeyStep::k_role, n, d), FunnelDigitKind::k_none);
        }
    }
}

TEST(FunnelKeysTest, LoadoutStepDigitsOneToNineChooseThatLoadoutAndZeroNothing) {
    for (std::uint8_t n = 0; n <= k_max_teams; ++n) {
        expectOnly(funnelDigitAction(FunnelKeyStep::k_loadout, n, 0), FunnelDigitKind::k_none);
        for (int d = 1; d <= 9; ++d) {
            expectOnly(funnelDigitAction(FunnelKeyStep::k_loadout, n, d),
                       FunnelDigitKind::k_loadout, 0, PlayerRole::k_flex, d);
        }
    }
}

}  // namespace
}  // namespace unbound::ui
