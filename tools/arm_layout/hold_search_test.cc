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

#include "src/unbound/animation/joint_limits.hpp"
#include "tools/arm_layout/hold_yields.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/hold_table.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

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
                                   m.cover.gun < k_hold_gun_min;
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
            EXPECT_LE(r.value, k_hold_gun_min) << r.pitch_deg;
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

}  // namespace
}  // namespace unbound::tools
