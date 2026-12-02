/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The hold rules (the plan's acceptance criteria 1-7) over the shipped hold table: every suit,
// every gun of each hold class and every check pitch, measured by the same report the hold search
// prints. No sample fails a hard rule; a residual is listed in `k_hold_cover_residuals` exactly
// when the report finds one, at its rounded measure. Never pins a row.

#include "tools/arm_layout/hold_search.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <iterator>
#include <numbers>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/human_arm_types.hpp"
#include "src/unbound/animation/joint_limits.hpp"
#include "tools/arm_layout/hold_yields.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/hold_table.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

namespace unbound::tools {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

JointLimitTable const& bakedTable(suit::SuitType suit) {
    static std::array<std::optional<JointLimitTable>, 3> tables;
    auto& slot = tables[static_cast<std::size_t>(suit)];
    if (!slot) {
        std::string const path = std::string("src/unbound/animation/joint_limits_") +
                                 std::string(suit::name(suit)) + ".jlt";
        std::ifstream in(path, std::ios::binary);
        EXPECT_TRUE(in.good()) << path;
        std::vector<char> chars((std::istreambuf_iterator<char>(in)),
                                std::istreambuf_iterator<char>());
        std::vector<std::byte> bytes(chars.size());
        std::memcpy(bytes.data(), chars.data(), chars.size());
        slot = parseJointLimitTable(std::span<std::byte const>(bytes));
        EXPECT_TRUE(slot.has_value()) << path;
    }
    return *slot;
}

std::string label(suit::SuitType suit, HoldClass cls, weapon::WeaponType w, double pitch) {
    return std::string(suit::name(suit)) + " class " + std::to_string(static_cast<int>(cls)) + " " +
           std::string(weapon::name(w)) + " pitch " + std::to_string(pitch);
}

std::optional<HoldCoverResidual> listedResidual(suit::SuitType suit, HoldClass cls,
                                                weapon::WeaponType w, double pitch,
                                                HoldResidualKind kind) {
    for (HoldCoverResidual const& r : k_hold_cover_residuals) {
        if (r.suit == suit && r.cls == cls && r.weapon == w && r.kind == kind &&
            static_cast<double>(r.pitch_deg) == pitch) {
            return r;
        }
    }
    return std::nullopt;
}

std::optional<HoldYield> listedYield(suit::SuitType suit, HoldClass cls, weapon::WeaponType w,
                                     double pitch, HoldYieldKind kind) {
    for (HoldYield const& y : k_hold_yields) {
        if (y.suit == suit && y.cls == cls && y.weapon == w && y.kind == kind &&
            static_cast<double>(y.pitch_deg) == pitch) {
            return y;
        }
    }
    return std::nullopt;
}

double roundedToThousandths(double v) { return std::round(v * 1000.0) / 1000.0; }

TEST(HoldCoverLimitTest, OnlyTheLargeClassAtALevelLookHasTheTighterLimit) {
    EXPECT_EQ(holdCoverLimit(HoldClass::k_large, 0.0), k_hold_large_level_cover_max);
    EXPECT_LT(k_hold_large_level_cover_max, k_hold_cover_max);
    for (double const pitch : {5.0, -10.0}) {
        EXPECT_EQ(holdCoverLimit(HoldClass::k_large, pitch), k_hold_cover_max);
    }
    for (HoldClass const cls :
         {HoldClass::k_side_arm, HoldClass::k_small, HoldClass::k_medium, HoldClass::k_arm}) {
        EXPECT_EQ(holdCoverLimit(cls, 0.0), k_hold_cover_max);
    }
}

TEST(HoldHardFailureTest, CoverBetweenTheLimitsFailsOnlyTheLargeClassAtALevelLook) {
    HoldMeasure m;
    m.reach_margin_mm = 10.0;
    m.cover.cover = (k_hold_large_level_cover_max + k_hold_cover_max) / 2.0;
    m.cover.gun = k_hold_gun_min * 2.0;
    EXPECT_TRUE(holdHardFailure(HoldClass::k_large, 0.0, m));
    EXPECT_FALSE(holdHardFailure(HoldClass::k_large, 5.0, m));
    EXPECT_FALSE(holdHardFailure(HoldClass::k_medium, 0.0, m));
}

constexpr std::array<HoldClass, 3> k_hand_classes = {HoldClass::k_side_arm, HoldClass::k_small,
                                                     HoldClass::k_medium};
constexpr std::array<HoldClass, 2> k_robot_classes = {HoldClass::k_large, HoldClass::k_arm};

// A measure that keeps every hard rule except possibly the aim error.
HoldMeasure keepsEveryOtherRule(double aim_error_deg) {
    HoldMeasure m;
    m.reach_margin_mm = 10.0;
    m.limits_ok = true;
    m.clip = 0;
    m.cover.cover = k_hold_large_level_cover_max / 2.0;
    m.cover.gun = k_hold_gun_min * 2.0;
    m.barrel_up = 0.5;
    m.aim_error_deg = aim_error_deg;
    return m;
}

constexpr std::array<double, 4> k_aim_pitches = {-89.0, 0.0, 45.0, 89.0};

constexpr std::array<HoldClass, 5> k_all_classes = {HoldClass::k_side_arm, HoldClass::k_small,
                                                    HoldClass::k_medium, HoldClass::k_large,
                                                    HoldClass::k_arm};

// The aim-error ceiling holds for every class at every pitch, straight down and up included.
TEST(HoldHardFailureTest, AimErrorAboveTheCeilingFailsEveryClassAtEveryPitch) {
    for (HoldClass const cls : k_all_classes) {
        for (double const pitch : k_aim_pitches) {
            SCOPED_TRACE(std::to_string(static_cast<int>(cls)) + " " + std::to_string(pitch));
            EXPECT_TRUE(
                holdHardFailure(cls, pitch, keepsEveryOtherRule(k_hold_aim_error_max_deg + 1.0)));
            EXPECT_FALSE(
                holdHardFailure(cls, pitch, keepsEveryOtherRule(k_hold_aim_error_max_deg - 1.0)));
        }
    }
}

// Measures that break chosen yielding rules, on top of one that keeps every rule.
HoldMeasure withReach(HoldMeasure m, double margin) {
    m.reach_margin_mm = margin;
    return m;
}

HoldMeasure withHolderClip(HoldMeasure m) {
    m.holder_clip = 1;
    m.clip = m.gun_clip + m.holder_clip;
    return m;
}

HoldMeasure withGunClip(HoldMeasure m) {
    m.gun_clip = 1;
    m.clip = m.gun_clip + m.holder_clip;
    return m;
}

HoldMeasure withGunShare(HoldMeasure m, double share) {
    m.cover.gun = share;
    return m;
}

// Reach, both clips and the gun share (at a level look) broken at once.
HoldMeasure breaksEveryYieldingRule() {
    return withGunShare(withGunClip(withHolderClip(withReach(keepsEveryOtherRule(0.0), -1.0))),
                        k_hold_gun_min / 2.0);
}

// `base` with, one per entry, the aim error, the joint limits, `barrel_up` or the strict cover
// broken.
std::vector<HoldMeasure> unyieldingBreaks(HoldMeasure const& base) {
    HoldMeasure aim = base;
    aim.aim_error_deg = k_hold_aim_error_max_deg + 1.0;
    HoldMeasure limits = base;
    limits.limits_ok = false;
    HoldMeasure up = base;
    up.barrel_up = 1.0;
    HoldMeasure cover = base;
    cover.cover.cover = k_hold_cover_max + 0.1;
    return {aim, limits, up, cover};
}

TEST(HoldYieldKindsTest, HandHeldClassesNeverYield) {
    for (HoldClass const cls : k_hand_classes) {
        EXPECT_TRUE(holdYieldKinds(cls, 0.0, breaksEveryYieldingRule()).empty())
            << static_cast<int>(cls);
    }
}

TEST(HoldYieldKindsTest, EachYieldingRuleAloneGivesExactlyItsKind) {
    using K = HoldYieldKind;
    HoldMeasure const ok = keepsEveryOtherRule(0.0);
    for (HoldClass const cls : k_robot_classes) {
        SCOPED_TRACE(static_cast<int>(cls));
        EXPECT_EQ(holdYieldKinds(cls, 0.0, withReach(ok, -1.0)), std::vector<K>{K::k_reach});
        EXPECT_EQ(holdYieldKinds(cls, 0.0, withHolderClip(ok)), std::vector<K>{K::k_arm_clip});
        EXPECT_EQ(holdYieldKinds(cls, 0.0, withGunClip(ok)), std::vector<K>{K::k_gun_clip});
        EXPECT_EQ(holdYieldKinds(cls, 0.0, withGunShare(ok, k_hold_gun_min / 2.0)),
                  std::vector<K>{K::k_gun_share});
    }
}

TEST(HoldYieldKindsTest, AllFourTogetherComeInEnumOrder) {
    using K = HoldYieldKind;
    std::vector<K> const all{K::k_reach, K::k_arm_clip, K::k_gun_clip, K::k_gun_share};
    for (HoldClass const cls : k_robot_classes) {
        EXPECT_EQ(holdYieldKinds(cls, 0.0, breaksEveryYieldingRule()), all)
            << static_cast<int>(cls);
    }
}

TEST(HoldYieldKindsTest, AMeasureThatKeepsEveryRuleYieldsNothing) {
    for (HoldClass const cls : k_robot_classes) {
        for (double const pitch : k_aim_pitches) {
            EXPECT_TRUE(holdYieldKinds(cls, pitch, keepsEveryOtherRule(0.0)).empty())
                << static_cast<int>(cls) << " " << pitch;
        }
    }
}

TEST(HoldYieldKindsTest, GunShareOutsideTheStrictBandIsNoYield) {
    HoldMeasure const m = withGunShare(keepsEveryOtherRule(0.0), k_hold_gun_min / 2.0);
    for (HoldClass const cls : k_robot_classes) {
        EXPECT_TRUE(holdYieldKinds(cls, 45.0, m).empty()) << static_cast<int>(cls);
    }
}

TEST(HoldYieldKindsTest, AReachMarginOfExactlyZeroIsNoYield) {
    for (HoldClass const cls : k_robot_classes) {
        EXPECT_TRUE(holdYieldKinds(cls, 0.0, withReach(keepsEveryOtherRule(0.0), 0.0)).empty())
            << static_cast<int>(cls);
    }
}

TEST(HoldYieldKindsTest, UnyieldingRulesNeverAddAKind) {
    for (HoldClass const cls : k_robot_classes) {
        for (HoldMeasure const& m : unyieldingBreaks(keepsEveryOtherRule(0.0))) {
            EXPECT_TRUE(holdYieldKinds(cls, 0.0, m).empty()) << static_cast<int>(cls);
        }
    }
}

TEST(HoldYieldValueTest, ReachRoundsToTenthsHalfAwayFromZero) {
    HoldMeasure const ok = keepsEveryOtherRule(0.0);
    EXPECT_DOUBLE_EQ(holdYieldValue(HoldYieldKind::k_reach, withReach(ok, -4.56)), -4.6);
    double const tiny = holdYieldValue(HoldYieldKind::k_reach, withReach(ok, -0.04));
    EXPECT_EQ(tiny, 0.0);
    EXPECT_TRUE(std::signbit(tiny)) << "lists as -0.0";
    EXPECT_DOUBLE_EQ(holdYieldValue(HoldYieldKind::k_reach, withReach(ok, -0.25)), -0.3);
    EXPECT_DOUBLE_EQ(holdYieldValue(HoldYieldKind::k_reach, withReach(ok, 0.25)), 0.3);
}

TEST(HoldYieldValueTest, ClipKindsAreTheCounts) {
    HoldMeasure m = keepsEveryOtherRule(0.0);
    m.holder_clip = 3;
    m.gun_clip = 2;
    m.clip = 5;
    EXPECT_EQ(holdYieldValue(HoldYieldKind::k_arm_clip, m), 3.0);
    EXPECT_EQ(holdYieldValue(HoldYieldKind::k_gun_clip, m), 2.0);
}

TEST(HoldYieldValueTest, GunShareRoundsToThousandths) {
    HoldMeasure const ok = keepsEveryOtherRule(0.0);
    EXPECT_DOUBLE_EQ(holdYieldValue(HoldYieldKind::k_gun_share, withGunShare(ok, 0.00449)), 0.004);
    EXPECT_DOUBLE_EQ(holdYieldValue(HoldYieldKind::k_gun_share, withGunShare(ok, 0.00451)), 0.005);
}

// Every measure the cases above use, for the cross-function identities.
std::vector<HoldMeasure> everyUnitCase() {
    HoldMeasure const ok = keepsEveryOtherRule(0.0);
    std::vector<HoldMeasure> cases{ok,
                                   keepsEveryOtherRule(k_hold_aim_error_max_deg + 1.0),
                                   keepsEveryOtherRule(k_hold_aim_error_max_deg - 1.0),
                                   withReach(ok, -1.0),
                                   withReach(ok, 0.0),
                                   withHolderClip(ok),
                                   withGunClip(ok),
                                   withGunShare(ok, k_hold_gun_min / 2.0),
                                   breaksEveryYieldingRule()};
    for (HoldMeasure const& m : unyieldingBreaks(ok)) cases.push_back(m);
    for (HoldMeasure const& m : unyieldingBreaks(breaksEveryYieldingRule())) cases.push_back(m);
    return cases;
}

TEST(HoldUnyieldingFailureTest, HandHeldEqualsTheHardFailure) {
    for (HoldClass const cls : k_hand_classes) {
        for (double const pitch : k_aim_pitches) {
            for (HoldMeasure const& m : everyUnitCase()) {
                EXPECT_EQ(holdUnyieldingFailure(cls, pitch, m), holdHardFailure(cls, pitch, m))
                    << static_cast<int>(cls) << " " << pitch;
            }
        }
    }
}

TEST(HoldUnyieldingFailureTest, RobotArmsPassWhenOnlyYieldingRulesBreak) {
    for (HoldClass const cls : k_robot_classes) {
        EXPECT_FALSE(holdUnyieldingFailure(cls, 0.0, breaksEveryYieldingRule()))
            << static_cast<int>(cls);
        EXPECT_TRUE(holdHardFailure(cls, 0.0, breaksEveryYieldingRule())) << static_cast<int>(cls);
    }
}

TEST(HoldUnyieldingFailureTest, RobotArmsFailWhenAnUnyieldingRuleBreaksToo) {
    for (HoldClass const cls : k_robot_classes) {
        for (HoldMeasure const& m : unyieldingBreaks(breaksEveryYieldingRule())) {
            EXPECT_TRUE(holdUnyieldingFailure(cls, 0.0, m)) << static_cast<int>(cls);
        }
    }
}

TEST(HoldUnyieldingFailureTest, HardFailureIsAnUnyieldingFailureOrAYield) {
    for (HoldClass const cls : k_all_classes) {
        for (double const pitch : k_aim_pitches) {
            for (HoldMeasure const& m : everyUnitCase()) {
                EXPECT_EQ(
                    holdHardFailure(cls, pitch, m),
                    holdUnyieldingFailure(cls, pitch, m) || !holdYieldKinds(cls, pitch, m).empty())
                    << static_cast<int>(cls) << " " << pitch;
            }
        }
    }
}

TEST(HoldYieldsTableTest, EveryEntryIsOfARobotArmClass) {
    for (HoldYield const& y : k_hold_yields) {
        EXPECT_TRUE(y.cls == HoldClass::k_large || y.cls == HoldClass::k_arm)
            << static_cast<int>(y.cls);
    }
}

TEST(HoldYieldsTableTest, NoTwoEntriesShareTheirSampleAndKind) {
    std::set<std::tuple<int, int, int, int, int>> seen;
    for (HoldYield const& y : k_hold_yields) {
        EXPECT_TRUE(seen.emplace(static_cast<int>(y.suit), static_cast<int>(y.cls),
                                 static_cast<int>(y.weapon), y.pitch_deg, static_cast<int>(y.kind))
                        .second)
            << y.pitch_deg;
    }
}

TEST(HoldLargeRowsTest, TheShippedRowsKeepTheLevelCoverLimit) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    std::vector<HoldSampleReport> const report =
        holdReport(bakedTable(suit), suit, HoldClass::k_large, holdCurve(suit, HoldClass::k_large));
    int level = 0;
    for (HoldSampleReport const& s : report) {
        EXPECT_FALSE(holdUnyieldingFailure(HoldClass::k_large, s.pitch_deg, s.measure))
            << label(suit, HoldClass::k_large, s.weapon, s.pitch_deg);
        if (s.pitch_deg != 0.0) continue;
        ++level;
        EXPECT_LE(s.measure.cover.cover, k_hold_large_level_cover_max)
            << label(suit, HoldClass::k_large, s.weapon, s.pitch_deg);
    }
    EXPECT_GT(level, 0);
}

class HoldMatrixTest : public ::testing::TestWithParam<HoldClass> {};

// Criteria 1-5: joint limits kept, barrel within its ceiling, cover in its strict band and aim
// error within 2 degrees at every pitch (`k_hold_curves`: no unyielding failure on the shipped
// rows); a robot-arm sample may break reach, clip or the strict gun share only as a listed yield
// (`k_hold_yields`), a hand-held sample never;
// outside the strict bands a residual is listed exactly when the report finds one, at its measure
// rounded to thousandths (`k_hold_cover_residuals`).
TEST_P(HoldMatrixTest, EverySampleKeepsTheHoldRulesAndEveryResidualIsListedAtItsValue) {
    HoldClass const cls = GetParam();
    int sampled = 0;
    std::ptrdiff_t yields_found = 0;
    for (suit::SuitType const suit : k_suits) {
        if (holdGunSet(suit, cls).empty()) continue;
        std::vector<HoldSampleReport> const report =
            holdReport(bakedTable(suit), suit, cls, holdCurve(suit, cls));
        for (HoldSampleReport const& s : report) {
            ++sampled;
            HoldMeasure const& m = s.measure;
            SCOPED_TRACE(label(suit, cls, s.weapon, s.pitch_deg));
            EXPECT_FALSE(holdUnyieldingFailure(cls, s.pitch_deg, m))
                << "reach " << m.reach_margin_mm << " limits " << m.limits_ok << " clip " << m.clip
                << " cover " << m.cover.cover << " gun " << m.cover.gun << " aim "
                << m.aim_error_deg << " barrel_up " << m.barrel_up;
            bool const cover_over = m.cover.cover > k_hold_cover_max;
            std::optional<HoldCoverResidual> const cover_r =
                listedResidual(suit, cls, s.weapon, s.pitch_deg, HoldResidualKind::k_cover);
            if (cover_r) {
                EXPECT_NEAR(cover_r->value, roundedToThousandths(m.cover.cover), 1e-12);
                EXPECT_TRUE(cover_over) << "listed but cover " << m.cover.cover;
            } else {
                EXPECT_FALSE(cover_over) << "unlisted cover " << m.cover.cover;
            }
            for (HoldYieldKind const kind : holdYieldKinds(cls, s.pitch_deg, m)) {
                std::optional<HoldYield> const y =
                    listedYield(suit, cls, s.weapon, s.pitch_deg, kind);
                if (!y) {
                    ADD_FAILURE() << "unlisted yield " << static_cast<int>(kind);
                    continue;
                }
                ++yields_found;
                EXPECT_DOUBLE_EQ(y->value, holdYieldValue(kind, m)) << static_cast<int>(kind);
            }
            bool const gun_under = holdGunBand(cls, s.pitch_deg) &&
                                   !holdCoverStrict(cls, s.pitch_deg) &&
                                   m.cover.gun < holdGunMin(cls);
            std::optional<HoldCoverResidual> const gun_r =
                listedResidual(suit, cls, s.weapon, s.pitch_deg, HoldResidualKind::k_gun);
            if (gun_r) {
                EXPECT_NEAR(gun_r->value, roundedToThousandths(m.cover.gun), 1e-12);
                EXPECT_TRUE(gun_under) << "listed but gun share " << m.cover.gun;
            } else {
                EXPECT_FALSE(gun_under) << "unlisted gun share " << m.cover.gun;
            }
        }
    }
    EXPECT_GT(sampled, 0);
    // No stale entry: every listed yield of this class was found on a sample (entries are unique).
    auto const listed = std::count_if(k_hold_yields.begin(), k_hold_yields.end(),
                                      [cls](HoldYield const& y) { return y.cls == cls; });
    EXPECT_EQ(yields_found, listed);
}

INSTANTIATE_TEST_SUITE_P(EveryHoldClass, HoldMatrixTest,
                         ::testing::Values(HoldClass::k_side_arm, HoldClass::k_small,
                                           HoldClass::k_medium, HoldClass::k_large,
                                           HoldClass::k_arm),
                         [](auto const& info) {
                             return std::to_string(static_cast<int>(info.param));
                         });

class HoldContinuityTest : public ::testing::TestWithParam<HoldClass> {};

// `k_hold_curves`' \detail: on the report's holder state, between adjacent whole-degree pitches the
// muzzle moves less than 30 mm and the gun's right axis never flips; and the round leaves the drawn
// muzzle (firingWeaponPose, muzzlePoint) within 0.5 mm.
TEST_P(HoldContinuityTest, TheMuzzleIsTheDrawnOneAndMovesSmoothlyWithThePitch) {
    HoldClass const cls = GetParam();
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : holdGunSet(suit, cls)) {
            std::optional<Vec3<Length>> previous;
            Vec3<double> previous_right{};
            for (int p = -89; p <= 89; ++p) {
                HoldCase const c = holdCase(suit, cls, w, p);
                auto const slot = static_cast<InventorySlot>(c.state.live.slots.current);
                WeaponBoxPose const drawn = firingWeaponPose(c.state, c.aim, slot);
                FrameOffsetMm const mz = weaponMuzzles(w)[muzzleIndexForShot(w, 0)];
                Vec3<Length> const drawn_muzzle =
                    drawn.center + drawn.forward * drawn.half_extents.z +
                    drawn.right * MilliMeterF64{mz.right} + drawn.up * MilliMeterF64{mz.up} +
                    drawn.forward * MilliMeterF64{mz.forward};
                Vec3<Length> const sim = muzzlePoint(c.state, c.aim, 0);
                SCOPED_TRACE(label(suit, cls, w, p));
                EXPECT_LT(magnitude(sim - drawn_muzzle), 0.5 * mm);
                if (previous) {
                    EXPECT_LT(magnitude(sim - *previous), 30.0 * mm);
                    EXPECT_GT(dot(drawn.right, previous_right), 0.0);
                }
                previous = sim;
                previous_right = drawn.right;
            }
        }
    }
}

INSTANTIATE_TEST_SUITE_P(EveryHoldClass, HoldContinuityTest,
                         ::testing::Values(HoldClass::k_side_arm, HoldClass::k_small,
                                           HoldClass::k_medium, HoldClass::k_large,
                                           HoldClass::k_arm),
                         [](auto const& info) {
                             return std::to_string(static_cast<int>(info.param));
                         });

// A listed residual relaxes its rule: a cover residual lies above the ceiling, a gun residual
// not above the visibility floor (the listed value is the measure rounded to thousandths, so a
// measure just below the floor is listed at the floor).
// `value` is the measure rounded to thousandths, so a measure just past the bound may round onto
// it; HoldMatrixTest checks the unrounded measure strictly.
TEST(HoldResidualTest, EveryResidualBreaksTheRuleItRelaxes) {
    for (HoldCoverResidual const& r : k_hold_cover_residuals) {
        if (r.kind == HoldResidualKind::k_cover) {
            EXPECT_GE(r.value, k_hold_cover_max) << r.pitch_deg;
        } else {
            EXPECT_LE(r.value, holdGunMin(r.cls)) << r.pitch_deg;
        }
    }
}

// The ball launcher is a side arm: only the side-arm class covers it; small guns fill the others.
TEST(HoldGunSetTest, TheBallLauncherIsInTheSideArmSetAlone) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<weapon::WeaponType> const side_arms = holdGunSet(suit, HoldClass::k_side_arm);
        EXPECT_NE(
            std::find(side_arms.begin(), side_arms.end(), weapon::WeaponType::k_ball_launcher),
            side_arms.end())
            << suit::name(suit);
        for (HoldClass const cls : {HoldClass::k_small, HoldClass::k_medium}) {
            std::vector<weapon::WeaponType> const guns = holdGunSet(suit, cls);
            if (guns.empty()) continue;
            EXPECT_EQ(std::find(guns.begin(), guns.end(), weapon::WeaponType::k_ball_launcher),
                      guns.end())
                << suit::name(suit) << " class " << static_cast<int>(cls);
            EXPECT_NE(std::find(guns.begin(), guns.end(), weapon::WeaponType::k_chaingun_s),
                      guns.end())
                << suit::name(suit) << " class " << static_cast<int>(cls);
        }
    }
}

// Each hand-held class holds exactly the hand-held guns its carrier takes, ascending; a suit
// without the carrier has an empty set.
TEST(HoldGunSetTest, AHandHeldSetIsWhatItsCarrierTakes) {
    using Category = weapon::WeaponCategoryType;
    for (suit::SuitType const suit : k_suits) {
        suit::WeaponCapacity const& cap = suit::describe(suit).capacity;
        for (HoldClass const cls :
             {HoldClass::k_side_arm, HoldClass::k_small, HoldClass::k_medium}) {
            Category const carrier = holdClassCarrier(cls);
            bool const has = cls == HoldClass::k_side_arm ? cap.sidearm > 0
                             : cls == HoldClass::k_small  ? cap.small > 0
                                                          : cap.medium > 0;
            std::vector<weapon::WeaponType> want;
            for (std::size_t i = 0;
                 has && i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
                auto const w = static_cast<weapon::WeaponType>(i);
                Category const own = weapon::category(w);
                bool const hand_held = own == Category::k_side_arm || own == Category::k_small ||
                                       own == Category::k_medium;
                if (hand_held && carrierTakes(carrier, own)) want.push_back(w);
            }
            EXPECT_EQ(holdGunSet(suit, cls), want)
                << suit::name(suit) << " class " << static_cast<int>(cls);
        }
    }
}

// --- The side-arm wrist and support rules ---

constexpr double k_deg = std::numbers::pi / 180.0;

// A right arm with hand frame `f`, `u`, the wrist at `wrist` and the elbow at `wrist - length d`.
HumanArmPose armWithForearm(Vec3<double> const& f, Vec3<double> const& u, Vec3<double> const& d,
                            Vec3<Length> const& wrist, double length_mm) {
    HumanArmPose arm;
    arm.hand_forward = f;
    arm.hand_up = u;
    arm.wrist = wrist;
    arm.elbow = wrist - (Vec3<Length>{d.x * mm, d.y * mm, d.z * mm} * length_mm);
    arm.shoulder = arm.elbow - Vec3<Length>{0.0 * mm, 0.0 * mm, 300.0 * mm};
    return arm;
}

// A generic orthonormal hand frame (not axis aligned), `n = cross(u, f)`.
struct Frame {
    Vec3<double> f;
    Vec3<double> u;
    Vec3<double> n;
};

Frame genericFrame() {
    Vec3<double> const f = normalized(Vec3<double>{0.3, 0.8, -0.2});
    Vec3<double> const u = normalized(cross(f, Vec3<double>{0.1, 0.2, 1.0}));
    return {f, u, cross(u, f)};
}

constexpr Vec3<Length> k_wrist_at{120.0 * mm, 450.0 * mm, 1300.0 * mm};

TEST(WristAnglesTest, AForearmAlongTheBarrelIsStraight) {
    Frame const fr = genericFrame();
    WristAngles const a = wristAngles(armWithForearm(fr.f, fr.u, fr.f, k_wrist_at, 260.0));
    EXPECT_NEAR(a.deviation_deg, 0.0, 1e-9);
    EXPECT_NEAR(a.flexion_deg, 0.0, 1e-9);
}

TEST(WristAnglesTest, AForearmTurnedTowardTheThumbSideIsUlnarDeviation) {
    Frame const fr = genericFrame();
    for (double const a : {-40.0, -10.0, 10.0, 40.0}) {
        Vec3<double> const d = (fr.f * std::cos(a * k_deg)) + (fr.n * std::sin(a * k_deg));
        WristAngles const w = wristAngles(armWithForearm(fr.f, fr.u, d, k_wrist_at, 260.0));
        EXPECT_NEAR(w.deviation_deg, a, 1e-9) << a;
        EXPECT_NEAR(w.flexion_deg, 0.0, 1e-9) << a;
    }
}

TEST(WristAnglesTest, AForearmTurnedTowardTheGunsRightIsFlexion) {
    Frame const fr = genericFrame();
    for (double const a : {-40.0, -10.0, 10.0, 40.0}) {
        Vec3<double> const d = (fr.f * std::cos(a * k_deg)) + (fr.u * std::sin(a * k_deg));
        WristAngles const w = wristAngles(armWithForearm(fr.f, fr.u, d, k_wrist_at, 260.0));
        EXPECT_NEAR(w.flexion_deg, a, 1e-9) << a;
        EXPECT_NEAR(w.deviation_deg, 0.0, 1e-9) << a;
    }
}

TEST(WristAnglesTest, DependsNeitherOnTheForearmLengthNorOnTheWristPosition) {
    Frame const fr = genericFrame();
    Vec3<double> const d = normalized((fr.f * 0.9) + (fr.n * 0.3) + (fr.u * -0.2));
    WristAngles const base = wristAngles(armWithForearm(fr.f, fr.u, d, k_wrist_at, 260.0));
    for (double const length : {40.0, 900.0}) {
        for (Vec3<Length> const& at :
             {k_wrist_at, Vec3<Length>{-700.0 * mm, 20.0 * mm, 90.0 * mm}}) {
            WristAngles const w = wristAngles(armWithForearm(fr.f, fr.u, d, at, length));
            EXPECT_NEAR(w.deviation_deg, base.deviation_deg, 1e-9);
            EXPECT_NEAR(w.flexion_deg, base.flexion_deg, 1e-9);
        }
    }
}

TEST(HoldWristMaxDegTest, LevelAboveAndDownBelowWithTheMeanHalfway) {
    EXPECT_EQ(holdWristMaxDeg(0.0), k_hold_wrist_level_max_deg);
    EXPECT_EQ(holdWristMaxDeg(30.0), k_hold_wrist_level_max_deg);
    EXPECT_EQ(holdWristMaxDeg(-30.0), k_hold_wrist_down_max_deg);
    EXPECT_EQ(holdWristMaxDeg(-60.0), k_hold_wrist_down_max_deg);
    EXPECT_NEAR(holdWristMaxDeg(-15.0),
                (k_hold_wrist_level_max_deg + k_hold_wrist_down_max_deg) / 2.0, 1e-12);
}

TEST(HoldWristMaxDegTest, NonIncreasingInThePitchAndContinuousAtTheEnds) {
    for (double p = -30.0; p < 0.0; p += 0.5) {
        EXPECT_GE(holdWristMaxDeg(p), holdWristMaxDeg(p + 0.5)) << p;
    }
    for (double const end : {-30.0, 0.0}) {
        EXPECT_NEAR(holdWristMaxDeg(end - 1e-9), holdWristMaxDeg(end + 1e-9), 1e-6) << end;
    }
}

TEST(HoldWristRuledTest, TheLightAndMediumSuitsAreHeldToTheWristRule) {
    EXPECT_TRUE(holdWristRuled(suit::SuitType::k_light));
    EXPECT_TRUE(holdWristRuled(suit::SuitType::k_medium));
    EXPECT_FALSE(holdWristRuled(suit::SuitType::k_heavy));
}

HoldMeasure withWrist(HoldMeasure m, double deviation, double flexion) {
    m.wrist = WristAngles{.deviation_deg = deviation, .flexion_deg = flexion};
    return m;
}

HoldMeasure withSupport(HoldMeasure m, double margin_mm) {
    m.support_margin_mm = margin_mm;
    return m;
}

constexpr std::array<double, 5> k_wrist_band_pitches = {-60.0, -20.0, 0.0, 30.0, 60.0};

TEST(HoldWristExcessDegTest, ZeroOutsideTheSideArmTheBandOrWithoutAWrist) {
    HoldMeasure const bent = withWrist(keepsEveryOtherRule(0.0), 80.0, -80.0);
    for (HoldClass const cls :
         {HoldClass::k_small, HoldClass::k_medium, HoldClass::k_large, HoldClass::k_arm}) {
        EXPECT_EQ(holdWristExcessDeg(cls, 0.0, bent), 0.0) << static_cast<int>(cls);
    }
    EXPECT_EQ(holdWristExcessDeg(HoldClass::k_side_arm, 0.0, keepsEveryOtherRule(0.0)), 0.0);
    double const out = k_hold_wrist_band_deg + 1e-6;
    EXPECT_EQ(holdWristExcessDeg(HoldClass::k_side_arm, out, bent), 0.0);
    EXPECT_EQ(holdWristExcessDeg(HoldClass::k_side_arm, -out, bent), 0.0);
    EXPECT_GT(holdWristExcessDeg(HoldClass::k_side_arm, k_hold_wrist_band_deg, bent), 0.0);
}

TEST(HoldWristExcessDegTest, ZeroAtTheBoundAndOneDegreePerDegreeBeyond) {
    HoldMeasure const ok = keepsEveryOtherRule(0.0);
    HoldClass const s = HoldClass::k_side_arm;
    for (double const p : k_wrist_band_pitches) {
        SCOPED_TRACE(p);
        double const b = holdWristMaxDeg(p);
        EXPECT_NEAR(holdWristExcessDeg(s, p, withWrist(ok, b, 0.0)), 0.0, 1e-9);
        EXPECT_NEAR(holdWristExcessDeg(s, p, withWrist(ok, 0.0, b)), 0.0, 1e-9);
        EXPECT_NEAR(holdWristExcessDeg(s, p, withWrist(ok, 0.0, -b)), 0.0, 1e-9);
        EXPECT_NEAR(holdWristExcessDeg(s, p, withWrist(ok, b + 1.0, 0.0)), 1.0, 1e-9);
        EXPECT_NEAR(holdWristExcessDeg(s, p, withWrist(ok, 0.0, b + 1.0)), 1.0, 1e-9);
        EXPECT_NEAR(holdWristExcessDeg(s, p, withWrist(ok, 0.0, -(b + 1.0))), 1.0, 1e-9);
        double const radial = -k_hold_wrist_radial_max_deg;
        EXPECT_NEAR(holdWristExcessDeg(s, p, withWrist(ok, radial, 0.0)), 0.0, 1e-9);
        EXPECT_NEAR(holdWristExcessDeg(s, p, withWrist(ok, radial - 1.0, 0.0)), 1.0, 1e-9);
        EXPECT_NEAR(holdWristExcessDeg(s, p, withWrist(ok, b + 1.0, b + 2.0)), 3.0, 1e-9);
    }
}

TEST(HoldSupportDeficitMmTest, ZeroOutsideTheSideArmTheBandOrWithoutAMargin) {
    HoldMeasure const short_m = withSupport(keepsEveryOtherRule(0.0), -500.0);
    for (HoldClass const cls :
         {HoldClass::k_small, HoldClass::k_medium, HoldClass::k_large, HoldClass::k_arm}) {
        EXPECT_EQ(holdSupportDeficitMm(cls, 0.0, short_m), 0.0) << static_cast<int>(cls);
    }
    EXPECT_EQ(holdSupportDeficitMm(HoldClass::k_side_arm, 0.0, keepsEveryOtherRule(0.0)), 0.0);
    double const out = k_hold_support_band_deg + 1e-6;
    EXPECT_EQ(holdSupportDeficitMm(HoldClass::k_side_arm, out, short_m), 0.0);
    EXPECT_EQ(holdSupportDeficitMm(HoldClass::k_side_arm, -out, short_m), 0.0);
    EXPECT_GT(holdSupportDeficitMm(HoldClass::k_side_arm, k_hold_support_band_deg, short_m), 0.0);
}

TEST(HoldSupportDeficitMmTest, ZeroAtTheLeastMarginAndOneMmPerMmShort) {
    HoldMeasure const ok = keepsEveryOtherRule(0.0);
    HoldClass const s = HoldClass::k_side_arm;
    double const min = k_hold_support_margin_min_mm;
    for (double const p : {-30.0, 0.0, 30.0}) {
        SCOPED_TRACE(p);
        EXPECT_NEAR(holdSupportDeficitMm(s, p, withSupport(ok, min)), 0.0, 1e-9);
        EXPECT_NEAR(holdSupportDeficitMm(s, p, withSupport(ok, min + 1.0)), 0.0, 1e-9);
        EXPECT_NEAR(holdSupportDeficitMm(s, p, withSupport(ok, min - 1.0)), 1.0, 1e-9);
    }
}

// Measures that keep every other rule, with the wrist and the support each inside, at and beyond
// their bounds at `pitch`.
std::vector<HoldMeasure> wristAndSupportCases(double pitch) {
    HoldMeasure const ok = keepsEveryOtherRule(0.0);
    double const b = holdWristMaxDeg(pitch);
    double const min = k_hold_support_margin_min_mm;
    std::vector<HoldMeasure> out{ok};
    for (double const dev : {0.0, b, b + 1.0, -k_hold_wrist_radial_max_deg - 1.0}) {
        for (double const flex : {0.0, -b, b + 3.0}) {
            for (double const margin : {min + 10.0, min, min - 5.0}) {
                out.push_back(withSupport(withWrist(ok, dev, flex), margin));
            }
        }
    }
    return out;
}

TEST(HoldHardFailureTest, ASideArmFailsExactlyOnAWristExcessOrASupportDeficit) {
    HoldClass const s = HoldClass::k_side_arm;
    for (double const p : {-75.0, -60.0, -30.0, 0.0, 20.0, 45.0, 60.0}) {
        for (HoldMeasure const& m : wristAndSupportCases(p)) {
            EXPECT_EQ(holdHardFailure(s, p, m),
                      holdWristExcessDeg(s, p, m) > 0.0 || holdSupportDeficitMm(s, p, m) > 0.0)
                << p;
        }
    }
}

TEST(HoldFailureDepthTest, GrowsByTheSupportDeficitAndIgnoresTheWrist) {
    HoldClass const s = HoldClass::k_side_arm;
    for (double const p : {-30.0, 0.0, 30.0}) {
        SCOPED_TRACE(p);
        HoldMeasure const base = keepsEveryOtherRule(k_hold_aim_error_max_deg + 1.0);
        double const d0 = holdFailureDepth(s, p, base);
        for (double const margin : {k_hold_support_margin_min_mm - 7.0, -20.0}) {
            HoldMeasure const m = withSupport(base, margin);
            EXPECT_GT(holdSupportDeficitMm(s, p, m), 0.0);
            EXPECT_NEAR(holdFailureDepth(s, p, m), d0 + holdSupportDeficitMm(s, p, m), 1e-9);
        }
        double const b = holdWristMaxDeg(p);
        for (HoldMeasure const& m :
             {withWrist(base, 0.0, 0.0), withWrist(base, b + 5.0, -(b + 9.0)),
              withWrist(base, -k_hold_wrist_radial_max_deg - 4.0, 0.0)}) {
            EXPECT_DOUBLE_EQ(holdFailureDepth(s, p, m), d0);
        }
    }
}

TEST(HoldUnyieldingFailureTest, HandHeldStillEqualsTheHardFailureWithWristAndSupport) {
    for (HoldClass const cls : k_hand_classes) {
        for (double const p : {-60.0, 0.0, 30.0}) {
            for (HoldMeasure const& m : wristAndSupportCases(p)) {
                EXPECT_EQ(holdUnyieldingFailure(cls, p, m), holdHardFailure(cls, p, m))
                    << static_cast<int>(cls) << " " << p;
            }
        }
    }
}

TEST(MeasureHoldTest, ALightSideArmMeasuresTheWristAndTheSupportAtEveryPitch) {
    suit::SuitType const suit = suit::SuitType::k_light;
    HoldClass const cls = HoldClass::k_side_arm;
    for (weapon::WeaponType const w : holdGunSet(suit, cls)) {
        for (double const p : {-89.0, -45.0, 0.0, 70.0, 89.0}) {
            SCOPED_TRACE(label(suit, cls, w, p));
            HoldMeasure const m =
                measureHold(bakedTable(suit), holdCase(suit, cls, w, p), holdCurve(suit, cls));
            EXPECT_TRUE(m.wrist.has_value());
            EXPECT_TRUE(m.support_margin_mm.has_value());
        }
    }
}

TEST(MeasureHoldTest, AMediumSideArmMeasuresTheWristAndTheSupport) {
    suit::SuitType const suit = suit::SuitType::k_medium;
    HoldClass const cls = HoldClass::k_side_arm;
    for (weapon::WeaponType const w : holdGunSet(suit, cls)) {
        for (double const p : {-89.0, 0.0, 89.0}) {
            SCOPED_TRACE(label(suit, cls, w, p));
            HoldMeasure const m =
                measureHold(bakedTable(suit), holdCase(suit, cls, w, p), holdCurve(suit, cls));
            EXPECT_TRUE(m.wrist.has_value());
            EXPECT_TRUE(m.support_margin_mm.has_value());
        }
    }
}

TEST(MeasureHoldTest, AHeavySideArmMeasuresTheSupportAlone) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    HoldClass const cls = HoldClass::k_side_arm;
    for (weapon::WeaponType const w : holdGunSet(suit, cls)) {
        SCOPED_TRACE(label(suit, cls, w, 0.0));
        HoldMeasure const m =
            measureHold(bakedTable(suit), holdCase(suit, cls, w, 0.0), holdCurve(suit, cls));
        EXPECT_FALSE(m.wrist.has_value());
        EXPECT_TRUE(m.support_margin_mm.has_value());
    }
}

TEST(MeasureHoldTest, OtherClassesMeasureNeitherWristNorSupport) {
    for (suit::SuitType const suit : k_suits) {
        for (HoldClass const cls :
             {HoldClass::k_small, HoldClass::k_medium, HoldClass::k_large, HoldClass::k_arm}) {
            std::vector<weapon::WeaponType> const guns = holdGunSet(suit, cls);
            if (guns.empty()) continue;
            SCOPED_TRACE(label(suit, cls, guns.front(), 0.0));
            HoldMeasure const m = measureHold(
                bakedTable(suit), holdCase(suit, cls, guns.front(), 0.0), holdCurve(suit, cls));
            EXPECT_FALSE(m.wrist.has_value());
            EXPECT_FALSE(m.support_margin_mm.has_value());
        }
    }
}

// A hand-held measure counts at most one limb and one arm-gun finding on top of the gun's own
// clip samples (`HoldMeasure`).
TEST(MeasureHoldTest, AHandHeldHolderClipIsAtMostTwoOverTheShippedMediumMediumGrid) {
    suit::SuitType const suit = suit::SuitType::k_medium;
    HoldClass const cls = HoldClass::k_medium;
    for (HoldSampleReport const& s :
         holdReport(bakedTable(suit), suit, cls, holdCurve(suit, cls))) {
        SCOPED_TRACE(label(suit, cls, s.weapon, s.pitch_deg));
        EXPECT_LE(s.measure.holder_clip, 2U);
        EXPECT_EQ(s.measure.clip, s.measure.gun_clip + s.measure.holder_clip);
    }
}

HoldMeasure withElbow(HoldMeasure m, double lateral_mm) {
    m.elbow_lateral_mm = lateral_mm;
    return m;
}

TEST(HoldElbowDeficitMmTest, ZeroOutsideTheSideArmTheBandOrWithoutALateral) {
    HoldMeasure const tucked = withElbow(keepsEveryOtherRule(0.0), -10.0);
    for (HoldClass const cls :
         {HoldClass::k_small, HoldClass::k_medium, HoldClass::k_large, HoldClass::k_arm}) {
        EXPECT_EQ(holdElbowDeficitMm(cls, 0.0, tucked), 0.0) << static_cast<int>(cls);
    }
    EXPECT_EQ(holdElbowDeficitMm(HoldClass::k_side_arm, 0.0, keepsEveryOtherRule(0.0)), 0.0);
    EXPECT_GT(holdElbowDeficitMm(HoldClass::k_side_arm, 60.0, tucked), 0.0);
    EXPECT_GT(holdElbowDeficitMm(HoldClass::k_side_arm, -60.0, tucked), 0.0);
    EXPECT_EQ(holdElbowDeficitMm(HoldClass::k_side_arm, 61.0, tucked), 0.0);
    EXPECT_EQ(holdElbowDeficitMm(HoldClass::k_side_arm, -61.0, tucked), 0.0);
}

TEST(HoldElbowDeficitMmTest, ZeroAtOrBeyondTheMinimumAndOneMmPerMmShort) {
    HoldMeasure const ok = keepsEveryOtherRule(0.0);
    HoldClass const s = HoldClass::k_side_arm;
    double const min = k_hold_elbow_out_min_mm;
    for (double const p : {-60.0, -30.0, 0.0, 30.0, 60.0}) {
        SCOPED_TRACE(p);
        EXPECT_NEAR(holdElbowDeficitMm(s, p, withElbow(ok, min + 1.0)), 0.0, 1e-9);
        EXPECT_NEAR(holdElbowDeficitMm(s, p, withElbow(ok, min)), 0.0, 1e-9);
        EXPECT_NEAR(holdElbowDeficitMm(s, p, withElbow(ok, min - 1.0)), 1.0, 1e-9);
        EXPECT_NEAR(holdElbowDeficitMm(s, p, withElbow(ok, -10.0)), min + 10.0, 1e-9);
    }
}

TEST(HoldHardFailureTest, ASideArmFailsExactlyOnAnElbowDeficitWhenTheRestKeeps) {
    HoldClass const s = HoldClass::k_side_arm;
    double const min = k_hold_elbow_out_min_mm;
    for (double const p : {-75.0, -60.0, 0.0, 45.0, 60.0, 61.0}) {
        for (double const lateral : {min + 5.0, min + 1.0, min, min - 1.0, -10.0}) {
            HoldMeasure const m = withElbow(keepsEveryOtherRule(0.0), lateral);
            EXPECT_EQ(holdHardFailure(s, p, m), holdElbowDeficitMm(s, p, m) > 0.0)
                << p << " " << lateral;
        }
    }
}

TEST(HoldFailureDepthTest, GrowsByTheElbowDeficit) {
    HoldClass const s = HoldClass::k_side_arm;
    for (double const p : {-60.0, 0.0, 30.0}) {
        SCOPED_TRACE(p);
        HoldMeasure const base = keepsEveryOtherRule(k_hold_aim_error_max_deg + 1.0);
        double const d0 = holdFailureDepth(s, p, base);
        for (double const lateral : {k_hold_elbow_out_min_mm - 1.0, -10.0}) {
            HoldMeasure const m = withElbow(base, lateral);
            EXPECT_GT(holdElbowDeficitMm(s, p, m), 0.0);
            EXPECT_NEAR(holdFailureDepth(s, p, m), d0 + holdElbowDeficitMm(s, p, m), 1e-9);
        }
        EXPECT_NEAR(holdFailureDepth(s, p, withElbow(base, k_hold_elbow_out_min_mm + 3.0)), d0,
                    1e-9);
    }
}

TEST(MeasureHoldTest, EverySideArmSampleMeasuresTheElbowAndKeepsItOutInTheBand) {
    HoldClass const cls = HoldClass::k_side_arm;
    for (suit::SuitType const suit : k_suits) {
        if (holdGunSet(suit, cls).empty()) continue;
        for (HoldSampleReport const& s :
             holdReport(bakedTable(suit), suit, cls, holdCurve(suit, cls))) {
            SCOPED_TRACE(label(suit, cls, s.weapon, s.pitch_deg));
            ASSERT_TRUE(s.measure.elbow_lateral_mm.has_value());
            if (std::abs(s.pitch_deg) <= k_hold_wrist_band_deg) {
                EXPECT_GE(*s.measure.elbow_lateral_mm, k_hold_elbow_out_min_mm);
            }
        }
    }
}

TEST(MeasureHoldTest, OtherClassesNeverMeasureTheElbow) {
    for (suit::SuitType const suit : k_suits) {
        for (HoldClass const cls :
             {HoldClass::k_small, HoldClass::k_medium, HoldClass::k_large, HoldClass::k_arm}) {
            for (weapon::WeaponType const w : holdGunSet(suit, cls)) {
                for (double const p : {-60.0, 0.0, 60.0}) {
                    SCOPED_TRACE(label(suit, cls, w, p));
                    HoldMeasure const m = measureHold(bakedTable(suit), holdCase(suit, cls, w, p),
                                                      holdCurve(suit, cls));
                    EXPECT_FALSE(m.elbow_lateral_mm.has_value());
                }
            }
        }
    }
}

// hold_table.hpp: every side-arm key of a wrist-ruled suit keeps the gun at or right of the body
// axis.
TEST(HoldTableTest, EveryWristRuledSideArmKeyIsAtOrRightOfTheBodyAxis) {
    for (suit::SuitType const suit : {suit::SuitType::k_light, suit::SuitType::k_medium}) {
        for (HoldKey const& key : holdCurve(suit, HoldClass::k_side_arm)) {
            EXPECT_GE(key.grip.right, k_hold_side_arm_grip_right_min) << suit::name(suit);
        }
    }
}

// --- The per-class visibility floor ---

TEST(HoldGunMinTest, TheSideArmGetsTheSideArmFloorAndEveryOtherClassTheGeneralOne) {
    EXPECT_EQ(holdGunMin(HoldClass::k_side_arm), k_hold_side_arm_gun_min);
    for (HoldClass const cls :
         {HoldClass::k_small, HoldClass::k_medium, HoldClass::k_large, HoldClass::k_arm}) {
        EXPECT_EQ(holdGunMin(cls), k_hold_gun_min) << static_cast<int>(cls);
    }
}

// A measure keeping every rule but the gun share, which is `gun`.
HoldMeasure withGun(double gun) {
    HoldMeasure m = keepsEveryOtherRule(0.0);
    m.cover.gun = gun;
    return m;
}

constexpr double k_between_floors = (k_hold_side_arm_gun_min + k_hold_gun_min) / 2.0;

TEST(HoldGunMinTest, AShareBetweenTheFloorsFailsASmallGunButNotASideArmInsideTheStrictBand) {
    for (double const p : {-30.0, 0.0, 30.0}) {
        SCOPED_TRACE(p);
        ASSERT_TRUE(holdCoverStrict(HoldClass::k_side_arm, p) &&
                    holdGunBand(HoldClass::k_side_arm, p));
        HoldMeasure const m = withGun(k_between_floors);
        EXPECT_FALSE(holdHardFailure(HoldClass::k_side_arm, p, m));
        EXPECT_EQ(holdFailureDepth(HoldClass::k_side_arm, p, m), 0.0);
        EXPECT_TRUE(holdHardFailure(HoldClass::k_small, p, m));
        EXPECT_GT(holdFailureDepth(HoldClass::k_small, p, m), 0.0);
        EXPECT_TRUE(holdYieldKinds(HoldClass::k_side_arm, p, m).empty());
        EXPECT_TRUE(holdYieldKinds(HoldClass::k_small, p, m).empty());
        EXPECT_FALSE(holdResidual(HoldClass::k_side_arm, p, m));
        EXPECT_FALSE(holdResidual(HoldClass::k_small, p, m));
    }
}

TEST(HoldGunMinTest, AShareBetweenTheFloorsIsAGunShareYieldOfALargeGunAtALevelLook) {
    HoldMeasure const m = withGun(k_between_floors);
    std::vector<HoldYieldKind> const kinds = holdYieldKinds(HoldClass::k_large, 0.0, m);
    EXPECT_EQ(kinds, std::vector<HoldYieldKind>{HoldYieldKind::k_gun_share});
    EXPECT_TRUE(holdHardFailure(HoldClass::k_large, 0.0, m));
}

TEST(HoldGunMinTest, OutsideTheStrictBandAShareBetweenTheFloorsIsAResidualOfASmallGunOnly) {
    double const p = -45.0;
    for (HoldClass const cls : {HoldClass::k_side_arm, HoldClass::k_small}) {
        ASSERT_FALSE(holdCoverStrict(cls, p));
        ASSERT_TRUE(holdGunBand(cls, p));
    }
    HoldMeasure const m = withGun(k_between_floors);
    EXPECT_FALSE(holdResidual(HoldClass::k_side_arm, p, m));
    EXPECT_TRUE(holdResidual(HoldClass::k_small, p, m));
    EXPECT_FALSE(holdHardFailure(HoldClass::k_side_arm, p, m));
    EXPECT_FALSE(holdHardFailure(HoldClass::k_small, p, m));
}

TEST(HoldGunMinTest, EachFloorSeparatesFailureFromPassOneMillionthEitherSide) {
    constexpr double k_unit = 1e-6;
    for (HoldClass const cls : {HoldClass::k_side_arm, HoldClass::k_small, HoldClass::k_large}) {
        double const floor = holdGunMin(cls);
        SCOPED_TRACE(static_cast<int>(cls));
        HoldMeasure const below = withGun(floor - k_unit);
        HoldMeasure const above = withGun(floor + k_unit);
        EXPECT_TRUE(holdHardFailure(cls, 0.0, below));
        EXPECT_FALSE(holdHardFailure(cls, 0.0, above));
        EXPECT_GT(holdFailureDepth(cls, 0.0, below), 0.0);
        EXPECT_EQ(holdFailureDepth(cls, 0.0, above), 0.0);
        bool const robot = cls == HoldClass::k_large;
        EXPECT_EQ(holdYieldKinds(cls, 0.0, below).empty(), !robot);
        EXPECT_TRUE(holdYieldKinds(cls, 0.0, above).empty());
        if (robot) continue;
        EXPECT_TRUE(holdResidual(cls, -45.0, below));
        EXPECT_FALSE(holdResidual(cls, -45.0, above));
    }
}

// Smoke, through the renderers' entry point: a settled light pistol at level aim keeps its right
// wrist inside the wrist rule's bounds and is supported by the left hand; a heavy pistol at level
// aim is supported too.
TEST(SideArmHoldSmokeTest, ALevelPistolHasAStraightWristAndTheLeftHandOnTheSupport) {
    constexpr TickPoint k_later = tickFromNanos(10'000'000'000);
    for (suit::SuitType const suit : {suit::SuitType::k_light, suit::SuitType::k_heavy}) {
        SCOPED_TRACE(suit::name(suit));
        HoldCase const c = holdCase(suit, HoldClass::k_side_arm, weapon::WeaponType::k_pistol, 0.0);
        AgentPresentation presentation;
        presentation.previous_slot = c.state.live.slots.current;
        HumanArmPoses const arms = humanArmPoses(c.state, c.aim, k_later, c.motion, presentation);
        EXPECT_EQ(arms.left.hold, HandHold::k_support);
        if (suit != suit::SuitType::k_light) continue;
        WristAngles const w = wristAngles(arms.right);
        double const b = holdWristMaxDeg(0.0);
        EXPECT_LE(w.deviation_deg, b);
        EXPECT_GE(w.deviation_deg, -k_hold_wrist_radial_max_deg);
        EXPECT_LE(std::abs(w.flexion_deg), b);
    }
}

// Smoke, through the renderers' entry point: the medium's settled pistol at level aim is gripped,
// supported by the left hand, its right wrist inside the wrist rule's level bounds, and the table's
// grip at or right of the body axis.
TEST(SideArmHoldSmokeTest, AMediumLevelPistolIsGrippedSupportedAndKeepsTheWristRule) {
    constexpr TickPoint k_later = tickFromNanos(10'000'000'000);
    suit::SuitType const suit = suit::SuitType::k_medium;
    HoldCase const c = holdCase(suit, HoldClass::k_side_arm, weapon::WeaponType::k_pistol, 0.0);
    AgentPresentation presentation;
    presentation.previous_slot = c.state.live.slots.current;
    HumanArmPoses const arms = humanArmPoses(c.state, c.aim, k_later, c.motion, presentation);
    EXPECT_EQ(arms.right.hold, HandHold::k_grip);
    EXPECT_EQ(arms.left.hold, HandHold::k_support);
    WristAngles const w = wristAngles(arms.right);
    double const b = holdWristMaxDeg(0.0);
    EXPECT_LE(w.deviation_deg, b);
    EXPECT_GE(w.deviation_deg, -k_hold_wrist_radial_max_deg);
    EXPECT_LE(std::abs(w.flexion_deg), b);
    for (HoldKey const& key : holdCurve(suit, HoldClass::k_side_arm)) {
        EXPECT_GE(key.grip.right, k_hold_side_arm_grip_right_min);
    }
}

}  // namespace
}  // namespace unbound::tools
