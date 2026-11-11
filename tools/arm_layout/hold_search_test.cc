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
#include <utility>
#include <vector>

#include "src/unbound/animation/joint_limits.hpp"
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

TEST(HoldAimErrorMaxTest, HandHeldClassesUseTheHandCeilingAndRobotArmsTheArmCeiling) {
    for (HoldClass const cls : k_hand_classes) {
        EXPECT_EQ(holdAimErrorMax(cls), k_hold_hand_aim_error_max_deg) << static_cast<int>(cls);
    }
    for (HoldClass const cls : k_robot_classes) {
        EXPECT_EQ(holdAimErrorMax(cls), k_hold_aim_error_max_deg) << static_cast<int>(cls);
    }
}

TEST(HoldAimBandTest, HandHeldBandCoversEveryPitchFromStraightDownToStraightUp) {
    for (HoldClass const cls : k_hand_classes) {
        for (double const pitch : {-90.0, -89.0, 0.0, 89.0, 90.0}) {
            EXPECT_TRUE(holdAimBand(cls, pitch)) << static_cast<int>(cls) << " " << pitch;
        }
        for (double const pitch : {-91.0, 91.0}) {
            EXPECT_FALSE(holdAimBand(cls, pitch)) << static_cast<int>(cls) << " " << pitch;
        }
    }
}

TEST(HoldAimBandTest, RobotArmBandIsTenDegreesEitherSideOfLevelBothEndsIncluded) {
    for (HoldClass const cls : k_robot_classes) {
        for (double const pitch : {-10.0, 0.0, 10.0}) {
            EXPECT_TRUE(holdAimBand(cls, pitch)) << static_cast<int>(cls) << " " << pitch;
        }
        for (double const pitch : {-11.0, 11.0}) {
            EXPECT_FALSE(holdAimBand(cls, pitch)) << static_cast<int>(cls) << " " << pitch;
        }
    }
}

TEST(HoldHardFailureTest, HandHeldAimErrorAboveItsCeilingFailsAtASteepPitch) {
    for (HoldClass const cls : k_hand_classes) {
        double const max = holdAimErrorMax(cls);
        EXPECT_TRUE(holdHardFailure(cls, 75.0, keepsEveryOtherRule(max + 1.0)))
            << static_cast<int>(cls);
        EXPECT_FALSE(holdHardFailure(cls, 75.0, keepsEveryOtherRule(max - 1.0)))
            << static_cast<int>(cls);
    }
}

TEST(HoldHardFailureTest, LargeAimErrorCountsOnlyInsideItsBand) {
    double const max = holdAimErrorMax(HoldClass::k_large);
    EXPECT_FALSE(holdHardFailure(HoldClass::k_large, 75.0, keepsEveryOtherRule(30.0)));
    EXPECT_TRUE(holdHardFailure(HoldClass::k_large, 0.0, keepsEveryOtherRule(max + 1.0)));
    EXPECT_FALSE(holdHardFailure(HoldClass::k_large, 0.0, keepsEveryOtherRule(max - 1.0)));
}

TEST(HoldFailureDepthTest, HandHeldDepthIsTheAimErrorExcessOverItsCeiling) {
    for (HoldClass const cls : k_hand_classes) {
        double const max = holdAimErrorMax(cls);
        EXPECT_NEAR(holdFailureDepth(cls, 75.0, keepsEveryOtherRule(max + 1.0)), 1.0, 1e-9)
            << static_cast<int>(cls);
        EXPECT_EQ(holdFailureDepth(cls, 75.0, keepsEveryOtherRule(max - 1.0)), 0.0)
            << static_cast<int>(cls);
    }
}

TEST(HoldLargeRowsTest, TheShippedRowsKeepTheLevelCoverLimit) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    std::vector<HoldSampleReport> const report =
        holdReport(bakedTable(suit), suit, HoldClass::k_large, holdCurve(suit, HoldClass::k_large));
    int level = 0;
    for (HoldSampleReport const& s : report) {
        EXPECT_FALSE(holdHardFailure(HoldClass::k_large, s.pitch_deg, s.measure))
            << label(suit, HoldClass::k_large, s.weapon, s.pitch_deg);
        if (s.pitch_deg != 0.0) continue;
        ++level;
        EXPECT_LE(s.measure.cover.cover, k_hold_large_level_cover_max)
            << label(suit, HoldClass::k_large, s.weapon, s.pitch_deg);
    }
    EXPECT_GT(level, 0);
}

class HoldMatrixTest : public ::testing::TestWithParam<HoldClass> {};

// Criteria 1-5: holder on the grip in reach and limits, no clip, cover and gun share in their
// bands, aim error in its band (`k_hold_curves`: no hard failure on the shipped rows); outside the
// strict bands a residual is listed exactly when the report finds one, at its measure rounded to
// thousandths (`k_hold_cover_residuals`).
TEST_P(HoldMatrixTest, EverySampleKeepsTheHoldRulesAndEveryResidualIsListedAtItsValue) {
    HoldClass const cls = GetParam();
    int sampled = 0;
    for (suit::SuitType const suit : k_suits) {
        if (holdGunSet(suit, cls).empty()) continue;
        std::vector<HoldSampleReport> const report =
            holdReport(bakedTable(suit), suit, cls, holdCurve(suit, cls));
        for (HoldSampleReport const& s : report) {
            ++sampled;
            HoldMeasure const& m = s.measure;
            SCOPED_TRACE(label(suit, cls, s.weapon, s.pitch_deg));
            EXPECT_FALSE(holdHardFailure(cls, s.pitch_deg, m))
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
            bool const gun_under = holdGunBand(cls, s.pitch_deg) && m.cover.gun < k_hold_gun_min;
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
// below the visibility floor.
TEST(HoldResidualTest, EveryResidualBreaksTheRuleItRelaxes) {
    for (HoldCoverResidual const& r : k_hold_cover_residuals) {
        if (r.kind == HoldResidualKind::k_cover) {
            EXPECT_GT(r.value, k_hold_cover_max) << r.pitch_deg;
        } else {
            EXPECT_LT(r.value, k_hold_gun_min) << r.pitch_deg;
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
