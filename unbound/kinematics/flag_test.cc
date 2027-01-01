/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/flag.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <vector>

#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr NanosecondI64 k_dt = std::int64_t{16'000'000} * ns;

FlagState flagOf(std::uint8_t team, FlagPhase phase) {
    FlagState f;
    f.spawn.team_id = team;
    f.live.phase = phase;
    return f;
}

Vec3Point<ExactLength> pointMm(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3Point<ExactLength>{exactLengthFromMm(x), exactLengthFromMm(y), exactLengthFromMm(z)};
}

std::int64_t mmOf(MilliMeterF64 v) { return static_cast<std::int64_t>(v.numerical_value_in(mm)); }

Vec3<Speed> speedMmS(double x, double y, double z) {
    return Vec3<Speed>{x * mm / s, y * mm / s, z * mm / s};
}

constexpr std::array<FlagPhase, 4> k_all_phases{FlagPhase::k_home, FlagPhase::k_dropped,
                                                FlagPhase::k_carried, FlagPhase::k_flying};

TEST(FlagIsOwnTest, MercAgentOwnsNoFlagInAnyPhase) {
    for (std::uint8_t flag_team = 0; flag_team <= k_max_teams; ++flag_team) {
        for (FlagPhase const phase : k_all_phases) {
            EXPECT_FALSE(flagIsOwn(flagOf(flag_team, phase), k_merc_team))
                << int{flag_team} << " " << static_cast<int>(phase);
        }
    }
}

TEST(FlagIsOwnTest, NumberedTeamOwnsExactlyItsOwnTeamsFlagInAnyPhase) {
    for (std::uint8_t agent_team = 1; agent_team <= k_max_teams; ++agent_team) {
        for (std::uint8_t flag_team = 0; flag_team <= k_max_teams; ++flag_team) {
            for (FlagPhase const phase : k_all_phases) {
                EXPECT_EQ(flagIsOwn(flagOf(flag_team, phase), agent_team), flag_team == agent_team)
                    << int{agent_team} << " " << int{flag_team} << " " << static_cast<int>(phase);
            }
        }
    }
}

TEST(FlagHandleableTest, NotOwnFlagIsHandleableExactlyWhileHomeOrDropped) {
    struct Pair {
        std::uint8_t agent_team;
        std::uint8_t flag_team;
    };
    for (Pair const pair : {Pair{k_merc_team, 0}, Pair{k_merc_team, 1}, Pair{1, 2}, Pair{2, 0}}) {
        for (FlagPhase const phase : k_all_phases) {
            FlagState const flag = flagOf(pair.flag_team, phase);
            ASSERT_FALSE(flagIsOwn(flag, pair.agent_team));
            bool const want = phase == FlagPhase::k_home || phase == FlagPhase::k_dropped;
            EXPECT_EQ(flagHandleable(flag, pair.agent_team), want)
                << int{pair.agent_team} << " " << int{pair.flag_team} << " "
                << static_cast<int>(phase);
        }
    }
}

TEST(FlagHandleableTest, OwnFlagIsHandleableOnlyWhileDropped) {
    for (std::uint8_t team = 1; team <= k_max_teams; ++team) {
        for (FlagPhase const phase : k_all_phases) {
            FlagState const flag = flagOf(team, phase);
            ASSERT_TRUE(flagIsOwn(flag, team));
            EXPECT_EQ(flagHandleable(flag, team), phase == FlagPhase::k_dropped)
                << int{team} << " " << static_cast<int>(phase);
        }
    }
}

// --- zone flags ---

FlagState zoneFlagOf(std::uint8_t owner, FlagPhase phase) {
    FlagState f = flagOf(0, phase);
    f.spawn.zone_index = 0;
    f.live.owner_team = owner;
    return f;
}

TEST(IsZoneFlagTest, OnlyAFlagWithAZoneIndexIsAZoneFlag) {
    FlagState f = flagOf(0, FlagPhase::k_home);
    f.spawn.zone_index = k_flag_no_zone;
    EXPECT_FALSE(isZoneFlag(f));
    for (std::int32_t const zone : {0, 7}) {
        f.spawn.zone_index = zone;
        EXPECT_TRUE(isZoneFlag(f)) << zone;
    }
}

TEST(FlagTeamTest, ATeamFlagBelongsToItsTeamWhateverTheOwnerHolds) {
    for (std::uint8_t team = 1; team <= 2; ++team) {
        for (std::uint8_t owner = 0; owner <= 2; ++owner) {
            FlagState f = flagOf(team, FlagPhase::k_home);
            f.live.owner_team = owner;
            EXPECT_EQ(flagTeam(f), team) << int{owner};
        }
    }
}

TEST(FlagTeamTest, ATeamZeroFlagBelongsToItsOwnerInEveryPhase) {
    for (std::uint8_t owner = 0; owner <= 2; ++owner) {
        for (FlagPhase const phase : k_all_phases) {
            EXPECT_EQ(flagTeam(zoneFlagOf(owner, phase)), owner) << static_cast<int>(phase);
        }
    }
}

TEST(FlagIsOwnTest, AZoneFlagIsOwnExactlyToItsNumberedOwner) {
    for (std::uint8_t owner = 0; owner <= 2; ++owner) {
        for (std::uint8_t agent_team = 0; agent_team <= 2; ++agent_team) {
            for (FlagPhase const phase : k_all_phases) {
                EXPECT_EQ(flagIsOwn(zoneFlagOf(owner, phase), agent_team),
                          agent_team != k_merc_team && agent_team == owner)
                    << int{owner} << " " << int{agent_team} << " " << static_cast<int>(phase);
            }
        }
    }
}

TEST(FlagHandleableTest, AZoneFlagsOwnerOnlyReturnsItEveryOtherTeamMayTakeIt) {
    for (std::uint8_t owner = 0; owner <= 2; ++owner) {
        for (std::uint8_t agent_team = 0; agent_team <= 2; ++agent_team) {
            bool const is_owner = owner != 0 && agent_team == owner;
            SCOPED_TRACE(::testing::Message() << int{owner} << " " << int{agent_team});
            EXPECT_EQ(flagHandleable(zoneFlagOf(owner, FlagPhase::k_home), agent_team), !is_owner);
            EXPECT_TRUE(flagHandleable(zoneFlagOf(owner, FlagPhase::k_dropped), agent_team));
            EXPECT_FALSE(flagHandleable(zoneFlagOf(owner, FlagPhase::k_carried), agent_team));
            EXPECT_FALSE(flagHandleable(zoneFlagOf(owner, FlagPhase::k_flying), agent_team));
        }
    }
}

TEST(FlagCarryVelocityCorrectionTest, ZeroInputsGiveZero) {
    Vec3<Speed> const zero = speedMmS(0, 0, 0);
    Vec3<Speed> const out = flagCarryVelocityCorrection(80.0 * kg, zero, zero, k_dt);
    EXPECT_QUANTITY_EQ(0.0 * mm / s, out.x);
    EXPECT_QUANTITY_EQ(0.0 * mm / s, out.y);
    EXPECT_QUANTITY_EQ(0.0 * mm / s, out.z);
}

TEST(FlagCarryVelocityCorrectionTest, OpposesNonGravityChangeAndIsBoundedByIt) {
    Vec3<Speed> const dv = speedMmS(500, 0, 0);
    Vec3<Speed> const out = flagCarryVelocityCorrection(80.0 * kg, speedMmS(0, 0, 0), dv, k_dt);
    EXPECT_LT(out.x, 0.0 * mm / s);
    EXPECT_LE(-out.x, dv.x);
    EXPECT_QUANTITY_EQ(0.0 * mm / s, out.y);
    EXPECT_QUANTITY_EQ(0.0 * mm / s, out.z);
}

TEST(FlagCarryVelocityCorrectionTest, DragOpposesVelocity) {
    Vec3<Speed> const v = speedMmS(0, -20'000, 0);
    Vec3<Speed> const out = flagCarryVelocityCorrection(80.0 * kg, v, speedMmS(0, 0, 0), k_dt);
    EXPECT_GT(out.y, 0.0 * mm / s);
    EXPECT_QUANTITY_EQ(0.0 * mm / s, out.x);
    EXPECT_QUANTITY_EQ(0.0 * mm / s, out.z);
}

TEST(FlagCarryVelocityCorrectionTest, HeavierSuitFeelsSmallerCorrection) {
    Vec3<Speed> const dv = speedMmS(0, 0, 800);
    Vec3<Speed> const light = flagCarryVelocityCorrection(60.0 * kg, speedMmS(0, 0, 0), dv, k_dt);
    Vec3<Speed> const heavy = flagCarryVelocityCorrection(200.0 * kg, speedMmS(0, 0, 0), dv, k_dt);
    EXPECT_LT(-heavy.z, -light.z);
    EXPECT_GT(-heavy.z, 0.0 * mm / s);
}

TEST(FlagTouchesTest, SamePositionTouches) {
    FlagState f;
    f.live.position = pointMm(1000, 2000, 300);
    EXPECT_TRUE(flagTouches(f, pointMm(1000, 2000, 300)));
}

TEST(FlagTouchesTest, HorizontalBoundIsInclusive) {
    FlagState f;
    f.live.position = pointMm(0, 0, 0);
    std::int64_t const r = mmOf(k_flag_grab_radius_mm);
    EXPECT_TRUE(flagTouches(f, pointMm(r, 0, 0)));
    EXPECT_TRUE(flagTouches(f, pointMm(0, -r, 0)));
    EXPECT_FALSE(flagTouches(f, pointMm(r + 1, 0, 0)));
    EXPECT_FALSE(flagTouches(f, pointMm(0, -r - 1, 0)));
}

TEST(FlagTouchesTest, VerticalBoundIsInclusive) {
    FlagState f;
    f.live.position = pointMm(0, 0, 0);
    std::int64_t const h = mmOf(k_flag_grab_half_height_mm);
    EXPECT_TRUE(flagTouches(f, pointMm(0, 0, h)));
    EXPECT_TRUE(flagTouches(f, pointMm(0, 0, -h)));
    EXPECT_FALSE(flagTouches(f, pointMm(0, 0, h + 1)));
    EXPECT_FALSE(flagTouches(f, pointMm(0, 0, -h - 1)));
}

TEST(FlagTouchesTest, IgnoresPhase) {
    for (FlagPhase phase :
         {FlagPhase::k_home, FlagPhase::k_dropped, FlagPhase::k_carried, FlagPhase::k_flying}) {
        FlagState const f = flagOf(1, phase);
        EXPECT_TRUE(flagTouches(f, f.live.position));
    }
}

TEST(FlagIndexHeldByTest, FindsTheCarriedFlagOfTheHolder) {
    std::vector<FlagState> flags{flagOf(1, FlagPhase::k_home), flagOf(2, FlagPhase::k_carried)};
    flags[1].live.holder = 7;
    ASSERT_TRUE(flagIndexHeldBy(flags, 7).has_value());
    EXPECT_EQ(*flagIndexHeldBy(flags, 7), 1U);
    EXPECT_FALSE(flagIndexHeldBy(flags, 8).has_value());
}

TEST(FlagIndexHeldByTest, HolderOutsideCarriedPhaseDoesNotCount) {
    std::vector<FlagState> flags{flagOf(1, FlagPhase::k_dropped)};
    flags[0].live.holder = 7;
    EXPECT_FALSE(flagIndexHeldBy(flags, 7).has_value());
    EXPECT_FALSE(flagIndexHeldBy({}, 7).has_value());
}

// --- flagThrowSpeed ---

// The flag body is far heavier than the grenade body, so holding the arm's launch WORK
// constant necessarily gives the flag a lower launch SPEED than the grenade's own arm-throw;
// that relation, not a literal number, is what the test pins.
TEST(FlagThrowSpeedTest, IsBelowTheGrenadesOwnArmThrowLaunchSpeed) {
    Speed const grenade_launch_speed =
        launchSpeedMmPerSecond(weapon::k_default_arm_throw) * (mm / s);
    EXPECT_LT(flagThrowSpeed(), grenade_launch_speed);
}

}  // namespace
}  // namespace unbound
