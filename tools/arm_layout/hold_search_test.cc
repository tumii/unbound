// The hold rules (the plan's acceptance criteria 1-7) over the shipped hold table: every suit,
// every gun of each hold class and every check pitch, measured by the same report the hold search
// prints. Hard failures are only those `k_hold_curves`' \detail names; every residual the report
// finds is listed in `k_hold_cover_residuals` at its measured value. Never pins a row.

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

// The hard failures `k_hold_curves`' \detail documents: on the heavy's `k_large` curve the medium
// impalers' gun share is 0 from -10 to +10 degrees and the large impalers touch the body at -85 and
// -80 degrees.
bool documentedFailure(suit::SuitType suit, HoldClass cls, weapon::WeaponType w, double pitch) {
    if (suit != suit::SuitType::k_heavy || cls != HoldClass::k_large) return false;
    if (w == weapon::WeaponType::k_impaler_m || w == weapon::WeaponType::k_impaler_ex_m) {
        return pitch >= -10.0 && pitch <= 10.0;
    }
    if (w == weapon::WeaponType::k_impaler_l || w == weapon::WeaponType::k_impaler_ex_l) {
        return pitch == -85.0 || pitch == -80.0;
    }
    return false;
}

class HoldMatrixTest : public ::testing::TestWithParam<HoldClass> {};

// Criteria 1-5: holder on the grip in reach and limits, no clip, cover and gun share in their
// bands, aim error in its band; outside the strict bands a residual is listed at its value.
TEST_P(HoldMatrixTest, EverySampleKeepsTheHoldRulesOrIsADocumentedException) {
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
            if (documentedFailure(suit, cls, s.weapon, s.pitch_deg)) {
                bool const medium = s.weapon == weapon::WeaponType::k_impaler_m ||
                                    s.weapon == weapon::WeaponType::k_impaler_ex_m;
                if (medium) {
                    EXPECT_LT(m.cover.gun, k_hold_gun_min);
                } else {
                    EXPECT_GT(m.gun_clip, 0u);
                }
                continue;
            }
            EXPECT_FALSE(holdHardFailure(cls, s.pitch_deg, m))
                << "reach " << m.reach_margin_mm << " limits " << m.limits_ok << " clip " << m.clip
                << " cover " << m.cover.cover << " gun " << m.cover.gun << " aim "
                << m.aim_error_deg << " barrel_up " << m.barrel_up;
            bool const cover_over = m.cover.cover > k_hold_cover_max;
            std::optional<HoldCoverResidual> const cover_r =
                listedResidual(suit, cls, s.weapon, s.pitch_deg, HoldResidualKind::k_cover);
            if (cover_r) {
                EXPECT_NEAR(cover_r->value, m.cover.cover, 0.01);
            } else {
                EXPECT_FALSE(cover_over) << "unlisted cover " << m.cover.cover;
            }
            bool const gun_under = holdGunBand(cls, s.pitch_deg) && m.cover.gun < k_hold_gun_min;
            std::optional<HoldCoverResidual> const gun_r =
                listedResidual(suit, cls, s.weapon, s.pitch_deg, HoldResidualKind::k_gun);
            if (gun_r) {
                EXPECT_NEAR(gun_r->value, m.cover.gun, 0.01);
            } else {
                EXPECT_FALSE(gun_under) << "unlisted gun share " << m.cover.gun;
            }
        }
    }
    EXPECT_GT(sampled, 0);
}

// The documented exceptions are hard failures, all of them and nothing else on that curve.
TEST(HoldMatrixExceptionsTest, TheHeavysLargeCurveFailsExactlyWhereItsDetailSays) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    std::vector<HoldSampleReport> const report =
        holdReport(bakedTable(suit), suit, HoldClass::k_large, holdCurve(suit, HoldClass::k_large));
    std::size_t failures = 0;
    std::size_t documented = 0;
    for (HoldSampleReport const& s : report) {
        bool const fails = holdHardFailure(HoldClass::k_large, s.pitch_deg, s.measure);
        bool const listed = documentedFailure(suit, HoldClass::k_large, s.weapon, s.pitch_deg);
        failures += fails ? 1 : 0;
        documented += listed ? 1 : 0;
        if (fails) EXPECT_TRUE(listed) << label(suit, HoldClass::k_large, s.weapon, s.pitch_deg);
    }
    EXPECT_LE(failures, documented);
}

INSTANTIATE_TEST_SUITE_P(EveryHoldClass, HoldMatrixTest,
                         ::testing::Values(HoldClass::k_side_arm, HoldClass::k_small,
                                           HoldClass::k_medium, HoldClass::k_large,
                                           HoldClass::k_arm),
                         [](auto const& info) {
                             return std::to_string(static_cast<int>(info.param));
                         });

class HoldContinuityTest : public ::testing::TestWithParam<HoldClass> {};

// Criteria 6 and 7: the round leaves the drawn muzzle (within 0.5 mm), and between adjacent
// 1-degree pitches the muzzle moves less than 30 mm and the gun's right axis keeps its side.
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

// Smoke: one refinement from the shipped row finishes within its budget, keeps the rows' barrel
// bound, and is not worse than its seed.
TEST(HoldSearchSmokeTest, RefiningTheSideArmCurveFinishesWithinItsBudget) {
    suit::SuitType const suit = suit::SuitType::k_light;
    HoldClass const cls = HoldClass::k_side_arm;
    JointLimitTable const& table = bakedTable(suit);
    HoldCurve const& seed = holdCurve(suit, cls);
    std::size_t seed_failures = 0;
    for (HoldSampleReport const& s : holdReport(table, suit, cls, seed)) {
        seed_failures += holdHardFailure(cls, s.pitch_deg, s.measure) ? 1 : 0;
    }
    double const budget_s = 7.0;
    HoldSearchResult const r =
        searchHold(table, suit, cls, seed, k_hold_curves[static_cast<std::size_t>(suit)], budget_s);
    EXPECT_LE(r.seconds, budget_s + 1.0);
    EXPECT_LE(r.hard_failures, seed_failures);
    double const max_up = std::sin(89.0 * std::numbers::pi / 180.0);
    for (HoldKey const& key : r.curve) {
        double const x = key.barrel.right;
        double const y = key.barrel.forward;
        double const z = key.barrel.up;
        EXPECT_LE(std::abs(z), max_up * std::sqrt((x * x) + (y * y) + (z * z)) + 1e-9);
    }
}

}  // namespace
}  // namespace unbound::tools
