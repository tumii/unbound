/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// routeShapeValid's map-free validity rules and betterScore's strict ranking.

#include "src/unbound/route/route.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "tools/route_search/route_run.hpp"
#include "unbound/common/weapon/weapon_type.hpp"

namespace unbound::route_search {
using namespace unbound::route;
namespace {

Route validRoute() {
    Route r;
    r.policies.resize(2);
    return r;
}

TEST(RouteShapeValid, DefaultRouteWithTwoPoliciesIsValid) {
    EXPECT_TRUE(routeShapeValid(validRoute()));
}

TEST(RouteShapeValid, PolicyCountMustMatchLegCount) {
    Route r = validRoute();
    r.policies.resize(1);
    EXPECT_FALSE(routeShapeValid(r));
    r.policies.resize(3);
    EXPECT_FALSE(routeShapeValid(r));
    r.approach.push_back({1000, 0});
    EXPECT_TRUE(routeShapeValid(r));
    r.ret.push_back({0, 1000});
    EXPECT_FALSE(routeShapeValid(r));
    r.policies.resize(4);
    EXPECT_TRUE(routeShapeValid(r));
}

TEST(RouteShapeValid, JetPercentagesMustBeOrderedAndInRange) {
    Route r = validRoute();
    r.policies[1].jet_off_pct = r.policies[1].jet_on_pct;
    EXPECT_FALSE(routeShapeValid(r));

    r = validRoute();
    r.policies[0].jet_on_pct = 101;
    EXPECT_FALSE(routeShapeValid(r));
    r.policies[0].jet_on_pct = 100;
    EXPECT_TRUE(routeShapeValid(r));

    r = validRoute();
    r.policies[0].jet_off_pct = -1;
    EXPECT_FALSE(routeShapeValid(r));
    r.policies[0].jet_off_pct = 0;
    EXPECT_TRUE(routeShapeValid(r));
}

TEST(RouteShapeValid, TeamMustBeOneOrTwo) {
    Route r = validRoute();
    r.team = 0;
    EXPECT_FALSE(routeShapeValid(r));
    r.team = 3;
    EXPECT_FALSE(routeShapeValid(r));
    r.team = 2;
    EXPECT_TRUE(routeShapeValid(r));
}

TEST(RouteShapeValid, PhasesHoldAtMostMaxWaypoints) {
    Route r = validRoute();
    r.approach.assign(k_max_waypoints, RouteWaypoint{});
    r.policies.resize(k_max_waypoints + 2);
    EXPECT_TRUE(routeShapeValid(r));
    r.approach.push_back({});
    r.policies.push_back({});
    EXPECT_FALSE(routeShapeValid(r));

    r = validRoute();
    r.ret.assign(k_max_waypoints + 1, RouteWaypoint{});
    r.policies.resize(k_max_waypoints + 3);
    EXPECT_FALSE(routeShapeValid(r));
}

TEST(RouteShapeValid, LoadoutThatValidateLoadoutRefusesIsInvalid) {
    Route r = validRoute();
    r.weapons[0] = weapon::WeaponType::k_disc_launcher_s;  // a ranged weapon in the melee slot
    EXPECT_FALSE(routeShapeValid(r));
}

TEST(RouteShapeValid, EveryNamedModeAndJumpIsValid) {
    for (LegMode m : {LegMode::k_default, LegMode::k_low, LegMode::k_high}) {
        for (LegJump j : {LegJump::k_none, LegJump::k_disc_45_behind}) {
            Route r = validRoute();
            r.policies[0].mode = m;
            r.policies[1].jump = j;
            EXPECT_TRUE(routeShapeValid(r));
        }
    }
}

TEST(RouteShapeValid, ModeOrJumpPastTheLastEnumeratorIsInvalid) {
    Route r = validRoute();
    r.policies[1].mode = static_cast<LegMode>(3);
    EXPECT_FALSE(routeShapeValid(r));
    r = validRoute();
    r.policies[0].jump = static_cast<LegJump>(2);
    EXPECT_FALSE(routeShapeValid(r));
}

RouteScore score(std::int32_t tier) {
    RouteScore s;
    s.tier = tier;
    return s;
}

RouteScore captured(std::int32_t tier, std::int32_t grab, std::int32_t capture, std::int32_t lost) {
    RouteScore s = score(tier);
    s.grab_tick = grab;
    s.capture_tick = capture;
    s.start_armor = 100;
    s.end_armor = 100 - lost;
    s.end = RouteEnd::k_captured;
    return s;
}

RouteScore grabbed(std::int32_t tier, std::int64_t home_gap, std::int32_t grab) {
    RouteScore s = score(tier);
    s.grab_tick = grab;
    s.min_gap_home_mm = home_gap;
    return s;
}

RouteScore ungrabbed(std::int32_t tier, std::int64_t enemy_gap) {
    RouteScore s = score(tier);
    s.min_gap_enemy_mm = enemy_gap;
    return s;
}

/// Scores covering every tier and every tie-break level; any two differ in a ranked key.
std::vector<RouteScore> scoreSet() {
    return {
        captured(5, 100, 300, 0),  captured(5, 100, 400, 0),  captured(5, 200, 400, 0),
        captured(5, 100, 300, 10), captured(4, 100, 300, 60), captured(4, 100, 300, 70),
        captured(4, 100, 400, 60), captured(4, 200, 400, 60), grabbed(3, 1000, 100),
        grabbed(3, 2000, 100),     grabbed(3, 1000, 200),     grabbed(2, 1000, 100),
        ungrabbed(1, 500),         ungrabbed(1, 900),         ungrabbed(0, 500),
        ungrabbed(0, 900),
    };
}

TEST(BetterScore, IsIrreflexive) {
    for (RouteScore const& s : scoreSet()) {
        EXPECT_FALSE(betterScore(s, s));
    }
}

TEST(BetterScore, IsAsymmetricAndDecidesEveryRankedDifference) {
    std::vector<RouteScore> const set = scoreSet();
    for (std::size_t i = 0; i < set.size(); ++i) {
        for (std::size_t j = 0; j < set.size(); ++j) {
            if (i == j) continue;
            bool const ab = betterScore(set[i], set[j]);
            bool const ba = betterScore(set[j], set[i]);
            EXPECT_FALSE(ab && ba) << i << " vs " << j;
            EXPECT_TRUE(ab || ba) << i << " vs " << j;
        }
    }
}

TEST(BetterScore, IsTransitive) {
    std::vector<RouteScore> const set = scoreSet();
    for (RouteScore const& a : set) {
        for (RouteScore const& b : set) {
            for (RouteScore const& c : set) {
                if (betterScore(a, b) && betterScore(b, c)) {
                    EXPECT_TRUE(betterScore(a, c));
                }
            }
        }
    }
}

TEST(BetterScore, HigherTierWinsRegardlessOfTimes) {
    std::vector<RouteScore> const set = scoreSet();
    for (RouteScore const& a : set) {
        for (RouteScore const& b : set) {
            if (a.tier > b.tier) {
                EXPECT_TRUE(betterScore(a, b));
            }
        }
    }
    EXPECT_TRUE(betterScore(captured(5, 100, 11000, 49), captured(4, 100, 150, 51)));
    EXPECT_TRUE(betterScore(ungrabbed(1, 100000), ungrabbed(0, 0)));
}

TEST(BetterScore, TierFiveShorterReturnBeatsLongerEvenWithLaterCapture) {
    EXPECT_TRUE(betterScore(captured(5, 500, 700, 0), captured(5, 100, 400, 0)));
    EXPECT_FALSE(betterScore(captured(5, 100, 400, 0), captured(5, 500, 700, 0)));
}

TEST(BetterScore, TierFiveTieBreaksOnCaptureTickThenArmorLost) {
    EXPECT_TRUE(betterScore(captured(5, 100, 300, 20), captured(5, 200, 400, 0)));
    EXPECT_TRUE(betterScore(captured(5, 100, 300, 0), captured(5, 100, 300, 20)));
}

TEST(BetterScore, TierFourLessArmorLostBeatsShorterReturn) {
    EXPECT_TRUE(betterScore(captured(4, 100, 900, 60), captured(4, 100, 200, 70)));
    EXPECT_TRUE(betterScore(captured(4, 100, 300, 60), captured(4, 100, 400, 60)));
    EXPECT_TRUE(betterScore(captured(4, 300, 500, 60), captured(4, 100, 400, 60)));
}

TEST(BetterScore, GrabbedTiersRankByHomeGapThenGrabTick) {
    EXPECT_TRUE(betterScore(grabbed(3, 1000, 900), grabbed(3, 2000, 100)));
    EXPECT_TRUE(betterScore(grabbed(2, 1000, 100), grabbed(2, 1000, 200)));
}

TEST(BetterScore, UngrabbedTiersRankBySmallerEnemyGap) {
    EXPECT_TRUE(betterScore(ungrabbed(1, 500), ungrabbed(1, 900)));
    EXPECT_TRUE(betterScore(ungrabbed(0, 500), ungrabbed(0, 900)));
    EXPECT_FALSE(betterScore(ungrabbed(0, 900), ungrabbed(0, 500)));
}

}  // namespace
}  // namespace unbound::route_search
