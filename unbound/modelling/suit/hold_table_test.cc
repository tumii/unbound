/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/modelling/suit/hold_table.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <numbers>
#include <optional>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {
namespace {

using weapon::WeaponCategoryType;

constexpr std::array k_suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                             suit::SuitType::k_heavy};

double asMm(MilliMeterI32 length) { return static_cast<double>(length.numerical_value_in(mm)); }

Vec3<double> gripMm(HoldKey const& key) {
    return {asMm(key.grip.right), asMm(key.grip.forward), asMm(key.grip.up)};
}

Vec3<double> hintMm(HoldKey const& key) {
    return {asMm(key.elbow_hint.right), asMm(key.elbow_hint.forward), asMm(key.elbow_hint.up)};
}

Vec3<double> barrelUnit(DirectionMilli d) {
    double const x = d.right;
    double const y = d.forward;
    double const z = d.up;
    double const len = std::sqrt((x * x) + (y * y) + (z * z));
    return {x / len, y / len, z / len};
}

double length(Vec3<double> v) { return std::sqrt((v.x * v.x) + (v.y * v.y) + (v.z * v.z)); }

TEST(HoldCurvesTest, EveryBarrelStaysWithinTwoDegreesOfTheAimAtEveryWholeDegree) {
    double const max_rad = 2.0 * std::numbers::pi / 180.0;
    for (suit::SuitType const suit : k_suits) {
        for (HoldClass const cls : {HoldClass::k_side_arm, HoldClass::k_small, HoldClass::k_medium,
                                    HoldClass::k_large, HoldClass::k_arm}) {
            for (int deg = -89; deg <= 89; ++deg) {
                double const p = deg * std::numbers::pi / 180.0;
                Vec3<double> const a{0.0, std::cos(p), std::sin(p)};
                Vec3<double> const b = holdAt(suit, cls, static_cast<double>(deg)).barrel;
                double const d = std::clamp((a.x * b.x) + (a.y * b.y) + (a.z * b.z), -1.0, 1.0);
                EXPECT_LE(std::acos(d), max_rad) << "suit " << static_cast<int>(suit) << " class "
                                                 << static_cast<int>(cls) << " pitch " << deg;
            }
        }
    }
}

TEST(HoldCoverResidualsTest, ASideArmRowIsOfTheSideArmClass) {
    for (HoldCoverResidual const& residual : k_hold_cover_residuals) {
        if (weapon::category(residual.weapon) != WeaponCategoryType::k_side_arm) continue;
        EXPECT_EQ(residual.cls, HoldClass::k_side_arm) << weapon::name(residual.weapon);
    }
}

void expectNear(Vec3<double> a, Vec3<double> b, double tol) {
    EXPECT_NEAR(a.x, b.x, tol);
    EXPECT_NEAR(a.y, b.y, tol);
    EXPECT_NEAR(a.z, b.z, tol);
}

void expectSame(HoldSample const& a, HoldSample const& b) {
    expectNear(a.grip_mm, b.grip_mm, 1e-9);
    expectNear(a.barrel, b.barrel, 1e-9);
    expectNear(a.elbow_hint_mm, b.elbow_hint_mm, 1e-9);
}

HoldClass classAt(std::size_t i) { return static_cast<HoldClass>(i); }

TEST(HoldClassTest, EveryGunCarrierMapsToTheClassOfTheSameNameAndBack) {
    for (std::size_t i = 0; i < k_hold_class_count; ++i) {
        HoldClass const cls = classAt(i);
        WeaponCategoryType const carrier = holdClassCarrier(cls);
        EXPECT_NE(carrier, WeaponCategoryType::k_none);
        EXPECT_EQ(holdClass(carrier), std::optional<HoldClass>{cls});
    }
    EXPECT_EQ(holdClass(WeaponCategoryType::k_side_arm), HoldClass::k_side_arm);
    EXPECT_EQ(holdClass(WeaponCategoryType::k_small), HoldClass::k_small);
    EXPECT_EQ(holdClass(WeaponCategoryType::k_medium), HoldClass::k_medium);
    EXPECT_EQ(holdClass(WeaponCategoryType::k_large), HoldClass::k_large);
    EXPECT_EQ(holdClass(WeaponCategoryType::k_arm), HoldClass::k_arm);
}

TEST(HoldClassTest, CarriersWithoutAGunHaveNoHoldClass) {
    EXPECT_EQ(holdClass(WeaponCategoryType::k_none), std::nullopt);
    EXPECT_EQ(holdClass(WeaponCategoryType::k_melee), std::nullopt);
    EXPECT_EQ(holdClass(WeaponCategoryType::k_count), std::nullopt);
    EXPECT_EQ(holdClassCarrier(HoldClass::k_count), WeaponCategoryType::k_none);
}

TEST(HoldKeyPitchesTest, AscendingAndCappedAt89) {
    EXPECT_EQ(k_hold_key_pitches_deg.front(), -89);
    EXPECT_EQ(k_hold_key_pitches_deg.back(), 89);
    for (std::size_t i = 1; i < k_hold_key_count; ++i) {
        EXPECT_LT(k_hold_key_pitches_deg[i - 1], k_hold_key_pitches_deg[i]);
    }
}

TEST(HoldCurveTest, ReadsTheTableEntry) {
    for (auto const suit : k_suits) {
        for (std::size_t c = 0; c < k_hold_class_count; ++c) {
            EXPECT_EQ(&holdCurve(suit, classAt(c)),
                      &k_hold_curves[static_cast<std::size_t>(suit)][c]);
        }
    }
}

TEST(HoldCurveTest, EveryBarrelIsUnitWithinAThousandthAndShortOfVertical) {
    double const max_up = std::sin(89.0 * std::numbers::pi / 180.0);
    for (auto const suit : k_suits) {
        for (std::size_t c = 0; c < k_hold_class_count; ++c) {
            for (HoldKey const& key : holdCurve(suit, classAt(c))) {
                double const x = key.barrel.right;
                double const y = key.barrel.forward;
                double const z = key.barrel.up;
                double const len = std::sqrt((x * x) + (y * y) + (z * z));
                EXPECT_NEAR(len, 1000.0, 1.0)
                    << "suit " << static_cast<int>(suit) << " class " << c;
                EXPECT_LE(std::abs(z), max_up * len + 1e-9)
                    << "suit " << static_cast<int>(suit) << " class " << c;
            }
        }
    }
}

TEST(HoldCurveTest, SmallAndMediumGripsLieWithin60MmAtEveryKey) {
    for (auto const suit : k_suits) {
        HoldCurve const& small = holdCurve(suit, HoldClass::k_small);
        HoldCurve const& medium = holdCurve(suit, HoldClass::k_medium);
        for (std::size_t k = 0; k < k_hold_key_count; ++k) {
            Vec3<double> const a = gripMm(small[k]);
            Vec3<double> const b = gripMm(medium[k]);
            EXPECT_LE(length({a.x - b.x, a.y - b.y, a.z - b.z}), 60.0)
                << "suit " << static_cast<int>(suit) << " key " << k;
        }
    }
}

TEST(HoldAtTest, EqualsTheKeyAtEveryKeyPitch) {
    for (auto const suit : k_suits) {
        for (std::size_t c = 0; c < k_hold_class_count; ++c) {
            HoldCurve const& curve = holdCurve(suit, classAt(c));
            for (std::size_t k = 0; k < k_hold_key_count; ++k) {
                HoldSample const s = holdAt(curve, k_hold_key_pitches_deg[k]);
                expectNear(s.grip_mm, gripMm(curve[k]), 1e-9);
                expectNear(s.elbow_hint_mm, hintMm(curve[k]), 1e-9);
                expectNear(s.barrel, barrelUnit(curve[k].barrel), 1e-9);
            }
        }
    }
}

TEST(HoldAtTest, GripAndElbowHintAreLinearBetweenKeys) {
    for (auto const suit : k_suits) {
        for (std::size_t c = 0; c < k_hold_class_count; ++c) {
            HoldCurve const& curve = holdCurve(suit, classAt(c));
            for (std::size_t k = 0; k + 1 < k_hold_key_count; ++k) {
                double const p0 = k_hold_key_pitches_deg[k];
                double const p1 = k_hold_key_pitches_deg[k + 1];
                HoldSample const mid = holdAt(curve, 0.5 * (p0 + p1));
                Vec3<double> const g0 = gripMm(curve[k]);
                Vec3<double> const g1 = gripMm(curve[k + 1]);
                Vec3<double> const h0 = hintMm(curve[k]);
                Vec3<double> const h1 = hintMm(curve[k + 1]);
                expectNear(mid.grip_mm,
                           {0.5 * (g0.x + g1.x), 0.5 * (g0.y + g1.y), 0.5 * (g0.z + g1.z)}, 1e-9);
                expectNear(mid.elbow_hint_mm,
                           {0.5 * (h0.x + h1.x), 0.5 * (h0.y + h1.y), 0.5 * (h0.z + h1.z)}, 1e-9);
                HoldSample const q = holdAt(curve, p0 + (0.25 * (p1 - p0)));
                expectNear(q.grip_mm,
                           {(0.75 * g0.x) + (0.25 * g1.x), (0.75 * g0.y) + (0.25 * g1.y),
                            (0.75 * g0.z) + (0.25 * g1.z)},
                           1e-9);
            }
        }
    }
}

TEST(HoldAtTest, BarrelIsTheNormalisedBlendAndUnitEverywhere) {
    for (auto const suit : k_suits) {
        for (std::size_t c = 0; c < k_hold_class_count; ++c) {
            HoldCurve const& curve = holdCurve(suit, classAt(c));
            for (double p = -95.0; p <= 95.0; p += 2.5) {
                EXPECT_NEAR(length(holdAt(curve, p).barrel), 1.0, 1e-9) << p;
            }
            for (std::size_t k = 0; k + 1 < k_hold_key_count; ++k) {
                double const p0 = k_hold_key_pitches_deg[k];
                double const p1 = k_hold_key_pitches_deg[k + 1];
                DirectionMilli const a = curve[k].barrel;
                DirectionMilli const b = curve[k + 1].barrel;
                Vec3<double> const blend{0.5 * (a.right + b.right), 0.5 * (a.forward + b.forward),
                                         0.5 * (a.up + b.up)};
                double const len = length(blend);
                expectNear(holdAt(curve, 0.5 * (p0 + p1)).barrel,
                           {blend.x / len, blend.y / len, blend.z / len}, 1e-9);
            }
        }
    }
}

TEST(HoldAtTest, ClampedOutsideTheCap) {
    for (auto const suit : k_suits) {
        for (std::size_t c = 0; c < k_hold_class_count; ++c) {
            HoldCurve const& curve = holdCurve(suit, classAt(c));
            expectSame(holdAt(curve, -90.0), holdAt(curve, -89.0));
            expectSame(holdAt(curve, -180.0), holdAt(curve, -89.0));
            expectSame(holdAt(curve, 90.0), holdAt(curve, 89.0));
            expectSame(holdAt(curve, 400.0), holdAt(curve, 89.0));
        }
    }
}

TEST(HoldAtTest, ContinuousAcrossKeys) {
    HoldCurve const& curve = holdCurve(suit::SuitType::k_medium, HoldClass::k_small);
    for (std::size_t k = 1; k + 1 < k_hold_key_count; ++k) {
        double const p = k_hold_key_pitches_deg[k];
        HoldSample const below = holdAt(curve, p - 1e-6);
        HoldSample const above = holdAt(curve, p + 1e-6);
        expectNear(below.grip_mm, above.grip_mm, 1e-3);
        expectNear(below.barrel, above.barrel, 1e-6);
        expectNear(below.elbow_hint_mm, above.elbow_hint_mm, 1e-3);
    }
}

TEST(HoldAtTest, SuitOverloadReadsOnlyTheCurve) {
    for (auto const suit : k_suits) {
        for (std::size_t c = 0; c < k_hold_class_count; ++c) {
            for (double p = -100.0; p <= 100.0; p += 7.5) {
                expectSame(holdAt(suit, classAt(c), p), holdAt(holdCurve(suit, classAt(c)), p));
            }
        }
    }
}

TEST(HoldCoverResidualTest, EveryResidualBreaksItsRuleAtAGridPitch) {
    for (HoldCoverResidual const& r : k_hold_cover_residuals) {
        EXPECT_NE(r.cls, HoldClass::k_count);
        EXPECT_GE(r.pitch_deg, -89);
        EXPECT_LE(r.pitch_deg, 89);
        EXPECT_TRUE(r.pitch_deg % 5 == 0 || std::abs(r.pitch_deg) == 89) << r.pitch_deg;
        EXPECT_NEAR(r.value * 1000.0, std::round(r.value * 1000.0), 1e-6) << r.value;
        if (r.kind == HoldResidualKind::k_cover) EXPECT_GE(r.value, 0.300 - 1e-12);
    }
}

}  // namespace
}  // namespace unbound
