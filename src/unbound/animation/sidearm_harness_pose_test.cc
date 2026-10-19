// The side arm's wrist harness from its headers: the harness rows
// (unbound/modelling/suit/sidearm_harness.hpp), sidearmHarnessPose, the draw and put-away angle
// schedules and the right hand's open shares (animation/human_arm_pose.hpp).
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <string>
#include <vector>

#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/modelling/suit/sidearm_harness.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

std::vector<weapon::WeaponType> sideArms() {
    std::vector<weapon::WeaponType> out;
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        if (weapon::describe(w).category == weapon::WeaponCategoryType::k_side_arm) {
            out.push_back(w);
        }
    }
    return out;
}

void expectVecNear(Vec3<Length> const& want, Vec3<Length> const& got, MilliMeterF64 tol) {
    EXPECT_QUANTITY_NEAR(want.x, got.x, tol);
    EXPECT_QUANTITY_NEAR(want.y, got.y, tol);
    EXPECT_QUANTITY_NEAR(want.z, got.z, tol);
}

void expectDirNear(Vec3<double> const& want, Vec3<double> const& got, double tol) {
    EXPECT_NEAR(want.x, got.x, tol);
    EXPECT_NEAR(want.y, got.y, tol);
    EXPECT_NEAR(want.z, got.z, tol);
}

void expectOrthonormalRightHanded(WeaponBoxPose const& b) {
    EXPECT_NEAR(magnitude(b.forward), 1.0, 1e-9);
    EXPECT_NEAR(magnitude(b.right), 1.0, 1e-9);
    EXPECT_NEAR(magnitude(b.up), 1.0, 1e-9);
    EXPECT_NEAR(dot(b.forward, b.right), 0.0, 1e-9);
    EXPECT_NEAR(dot(b.forward, b.up), 0.0, 1e-9);
    EXPECT_NEAR(dot(b.right, b.up), 0.0, 1e-9);
    expectDirNear(cross(b.right, b.forward), b.up, 1e-9);
}

// A right arm somewhere in front of a chest, its hand axes unit and orthogonal.
HumanArmPose someArm() {
    HumanArmPose arm;
    arm.shoulder = Vec3<Length>{200.0 * mm, -150.0 * mm, 1450.0 * mm};
    arm.elbow = Vec3<Length>{320.0 * mm, -220.0 * mm, 1200.0 * mm};
    arm.wrist = Vec3<Length>{560.0 * mm, -180.0 * mm, 1150.0 * mm};
    arm.hand_forward = normalized(Vec3<double>{0.9, 0.2, -0.1});
    Vec3<double> const up = Vec3<double>{0.0, 0.0, 1.0};
    arm.hand_up = normalized(up - arm.hand_forward * dot(up, arm.hand_forward));
    arm.hold = HandHold::k_grip;
    arm.grip = HandGrip::k_trigger;
    return arm;
}

// Rodrigues' rotation of `v` by `angle` about the unit `axis`.
Vec3<double> rotated(Vec3<double> const& v, Vec3<double> const& axis, double angle) {
    return v * std::cos(angle) + cross(axis, v) * std::sin(angle) +
           axis * (dot(axis, v) * (1.0 - std::cos(angle)));
}

// A rigid motion: rotation about `axis` by `angle` around the origin, then a translation.
struct Rigid {
    Vec3<double> axis;
    double angle;
    Vec3<Length> shift;
    [[nodiscard]] Vec3<double> dir(Vec3<double> const& v) const { return rotated(v, axis, angle); }
    [[nodiscard]] Vec3<Length> point(Vec3<Length> const& p) const {
        Vec3<double> const p_mm{p.x.numerical_value_in(mm), p.y.numerical_value_in(mm),
                                p.z.numerical_value_in(mm)};
        Vec3<double> const r = dir(p_mm);
        return Vec3<Length>{r.x * mm, r.y * mm, r.z * mm} + shift;
    }
};

constexpr std::array<double, 7> k_phis = {0.0, 0.3, 1.0, 1.7, 2.4, 3.1, 4.0};

// --- harness rows ---

TEST(SidearmHarnessTest, EverySuitsRowIsAdmissible) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_TRUE(sidearmHarnessAdmissible(sidearmHarness(suit))) << suit::name(suit);
        EXPECT_EQ(sidearmHarness(suit), k_sidearm_harness_rows[toUnderlying(suit)]);
    }
}

TEST(SidearmHarnessTest, AdmissibleAcceptsTheRangeEndsAndRejectsOffGridOrOutOfRangeValues) {
    SidearmHarness const lo{.pivot_forward = -80 * mm, .pivot_up = 0 * mm, .rest_angle = 120 * deg};
    SidearmHarness const hi{.pivot_forward = 40 * mm, .pivot_up = 80 * mm, .rest_angle = 230 * deg};
    EXPECT_TRUE(sidearmHarnessAdmissible(lo));
    EXPECT_TRUE(sidearmHarnessAdmissible(hi));
    auto with = [](SidearmHarness h, auto edit) {
        edit(h);
        return h;
    };
    EXPECT_FALSE(sidearmHarnessAdmissible(with(lo, [](auto& h) { h.pivot_forward = -85 * mm; })));
    EXPECT_FALSE(sidearmHarnessAdmissible(with(hi, [](auto& h) { h.pivot_forward = 45 * mm; })));
    EXPECT_FALSE(sidearmHarnessAdmissible(with(lo, [](auto& h) { h.pivot_up = -5 * mm; })));
    EXPECT_FALSE(sidearmHarnessAdmissible(with(hi, [](auto& h) { h.pivot_up = 85 * mm; })));
    EXPECT_FALSE(sidearmHarnessAdmissible(with(lo, [](auto& h) { h.rest_angle = 115 * deg; })));
    EXPECT_FALSE(sidearmHarnessAdmissible(with(hi, [](auto& h) { h.rest_angle = 235 * deg; })));
    EXPECT_FALSE(sidearmHarnessAdmissible(with(lo, [](auto& h) { h.pivot_forward = -78 * mm; })));
    EXPECT_FALSE(sidearmHarnessAdmissible(with(lo, [](auto& h) { h.pivot_up = 3 * mm; })));
    EXPECT_FALSE(sidearmHarnessAdmissible(with(lo, [](auto& h) { h.rest_angle = 121 * deg; })));
}

TEST(SidearmRestAngleTest, IsTheRowsRestAngleInRadians) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_NEAR(
            sidearmRestAngle(suit),
            sidearmHarness(suit).rest_angle.numerical_value_in(deg) * std::numbers::pi / 180.0,
            1e-12);
    }
}

// --- sidearmHarnessPose ---

TEST(SidearmHarnessPoseTest, AtAngleZeroTheHandsGripPalmPointIsThePalmCentre) {
    HumanArmPose const arm = someArm();
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : sideArms()) {
            SidearmHarnessPose const p = sidearmHarnessPose(suit, w, arm, 0.0);
            expectVecNear(palmCenter(suit, arm), gripPalmPoint(p.gun, w, suit, BodySide::k_right),
                          1e-9 * mm);
            expectDirNear(arm.hand_forward, p.gun.forward, 1e-12);
            expectDirNear(arm.hand_up, p.gun.right, 1e-12);
        }
    }
}

TEST(SidearmHarnessPoseTest, TheHingeSitsPivotForwardAlongTheHandAndPivotUpOnItsThumbSide) {
    HumanArmPose const arm = someArm();
    Vec3<double> const thumb = cross(arm.hand_up, arm.hand_forward);
    for (suit::SuitType const suit : k_suits) {
        SidearmHarness const h = sidearmHarness(suit);
        for (weapon::WeaponType const w : sideArms()) {
            for (double const phi : k_phis) {
                expectVecNear(arm.wrist + arm.hand_forward * MilliMeterF64{h.pivot_forward} +
                                  thumb * MilliMeterF64{h.pivot_up},
                              sidearmHarnessPose(suit, w, arm, phi).hinge, 1e-9 * mm);
            }
        }
    }
}

TEST(SidearmHarnessPoseTest, TheHingeToAttachDistanceIsTheSameAtEveryAngle) {
    HumanArmPose const arm = someArm();
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : sideArms()) {
            SidearmHarnessPose const p0 = sidearmHarnessPose(suit, w, arm, 0.0);
            for (double const phi : k_phis) {
                SidearmHarnessPose const p = sidearmHarnessPose(suit, w, arm, phi);
                EXPECT_QUANTITY_NEAR(p0.strap.half_extents.z, p.strap.half_extents.z, 1e-6 * mm);
                // The strap runs from the hinge: its centre is half its length from the hinge.
                EXPECT_QUANTITY_NEAR(magnitude(p.strap.center - p.hinge), p.strap.half_extents.z,
                                     1e-6 * mm);
            }
        }
    }
}

TEST(SidearmHarnessPoseTest, TheStrapHasTheDocumentedSection) {
    HumanArmPose const arm = someArm();
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : sideArms()) {
            for (double const phi : k_phis) {
                SidearmHarnessPose const p = sidearmHarnessPose(suit, w, arm, phi);
                EXPECT_QUANTITY_NEAR(p.strap.half_extents.x,
                                     MilliMeterF64{k_sidearm_strap_section.width} * 0.5, 1e-9 * mm);
                EXPECT_QUANTITY_NEAR(p.strap.half_extents.y,
                                     MilliMeterF64{k_sidearm_strap_section.thickness} * 0.5,
                                     1e-9 * mm);
            }
        }
    }
}

TEST(SidearmHarnessPoseTest, BothBoxesAreOrthonormalAndRightHandedAtEveryAngle) {
    HumanArmPose const arm = someArm();
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : sideArms()) {
            for (double const phi : k_phis) {
                SidearmHarnessPose const p = sidearmHarnessPose(suit, w, arm, phi);
                expectOrthonormalRightHanded(p.gun);
                expectOrthonormalRightHanded(p.strap);
            }
        }
    }
}

// The gun turns about the hinge line along `hand_up` by `phi`, right-handed: its axis along the
// hinge stays, its distance from the hinge and its height along the axis stay, and its forward is
// the in-hand forward turned by `phi`.
TEST(SidearmHarnessPoseTest, TheGunTurnsRightHandedAboutTheHingeLineAlongHandUp) {
    HumanArmPose const arm = someArm();
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : sideArms()) {
            SidearmHarnessPose const p0 = sidearmHarnessPose(suit, w, arm, 0.0);
            Vec3<Length> const off0 = p0.gun.center - p0.hinge;
            for (double const phi : k_phis) {
                SidearmHarnessPose const p = sidearmHarnessPose(suit, w, arm, phi);
                expectVecNear(p0.hinge, p.hinge, 1e-9 * mm);
                expectDirNear(arm.hand_up, p.gun.right, 1e-9);
                expectDirNear(rotated(p0.gun.forward, arm.hand_up, phi), p.gun.forward, 1e-9);
                Vec3<Length> const off = p.gun.center - p.hinge;
                EXPECT_QUANTITY_NEAR(magnitude(off0), magnitude(off), 1e-6 * mm);
                EXPECT_QUANTITY_NEAR(dot(arm.hand_up, off0), dot(arm.hand_up, off), 1e-6 * mm);
                expectVecNear(p0.gun.half_extents, p.gun.half_extents, 1e-12 * mm);
            }
        }
    }
}

TEST(SidearmHarnessPoseTest, MovingTheArmRigidlyMovesTheResultRigidly) {
    HumanArmPose const arm = someArm();
    Rigid const m{normalized(Vec3<double>{0.3, -0.5, 0.8}), 1.1,
                  Vec3<Length>{-400.0 * mm, 900.0 * mm, 35.0 * mm}};
    HumanArmPose moved = arm;
    moved.shoulder = m.point(arm.shoulder);
    moved.elbow = m.point(arm.elbow);
    moved.wrist = m.point(arm.wrist);
    moved.hand_forward = m.dir(arm.hand_forward);
    moved.hand_up = m.dir(arm.hand_up);
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : sideArms()) {
            for (double const phi : k_phis) {
                SidearmHarnessPose const a = sidearmHarnessPose(suit, w, arm, phi);
                SidearmHarnessPose const b = sidearmHarnessPose(suit, w, moved, phi);
                expectVecNear(m.point(a.hinge), b.hinge, 1e-6 * mm);
                for (auto const& [x, y] : {std::pair{a.gun, b.gun}, std::pair{a.strap, b.strap}}) {
                    expectVecNear(m.point(x.center), y.center, 1e-6 * mm);
                    expectDirNear(m.dir(x.forward), y.forward, 1e-9);
                    expectDirNear(m.dir(x.right), y.right, 1e-9);
                    expectDirNear(m.dir(x.up), y.up, 1e-9);
                    expectVecNear(x.half_extents, y.half_extents, 1e-9 * mm);
                }
            }
        }
    }
}

TEST(SidearmHarnessPoseTest, IsDeterministicAndTheShortOverloadUsesTheSuitsRow) {
    HumanArmPose const arm = someArm();
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : sideArms()) {
            for (double const phi : k_phis) {
                SidearmHarnessPose const a = sidearmHarnessPose(suit, w, arm, phi);
                SidearmHarnessPose const b =
                    sidearmHarnessPose(suit, w, arm, phi, sidearmHarness(suit));
                expectVecNear(a.gun.center, b.gun.center, 0.0 * mm);
                expectDirNear(a.gun.forward, b.gun.forward, 0.0);
                expectDirNear(a.strap.forward, b.strap.forward, 0.0);
                expectVecNear(a.strap.center, b.strap.center, 0.0 * mm);
                expectVecNear(a.hinge, b.hinge, 0.0 * mm);
            }
        }
    }
}

// --- the schedules ---

TEST(SidearmScheduleTest, ThePhaseBoundsAreTheDocumentedFractions) {
    EXPECT_EQ(k_sidearm_reach_end, 1.0 / 2.0);
    EXPECT_EQ(k_sidearm_snap_end, 17.0 / 20.0);
    EXPECT_EQ(k_sidearm_open_end, 1.0 / 10.0);
    EXPECT_EQ(k_sidearm_snap_back_end, k_tube_in_end);
}

constexpr double k_rest = 2.6;

TEST(SidearmDrawAngleTest, IsTheRestUpToHalfAndZeroFromSnapEnd) {
    for (double const t : {-1.0, 0.0, 0.25, k_sidearm_reach_end}) {
        EXPECT_EQ(sidearmDrawAngle(k_rest, t), k_rest) << t;
    }
    for (double const t : {k_sidearm_snap_end, 0.9, 1.0, 2.0}) {
        EXPECT_EQ(sidearmDrawAngle(k_rest, t), 0.0) << t;
    }
}

TEST(SidearmDrawAngleTest, IsContinuousAndNonIncreasingWithFlatEnds) {
    double previous = sidearmDrawAngle(k_rest, 0.0);
    for (int i = 1; i <= 10000; ++i) {
        double const t = i / 10000.0;
        double const a = sidearmDrawAngle(k_rest, t);
        EXPECT_LE(a, previous + 1e-12) << t;
        EXPECT_LE(previous - a, 1e-2) << t;
        previous = a;
    }
    double const h = 1e-6;
    EXPECT_LT(std::abs(sidearmDrawAngle(k_rest, k_sidearm_reach_end + h) - k_rest) / h, 1e-3);
    EXPECT_LT(std::abs(sidearmDrawAngle(k_rest, k_sidearm_snap_end - h)) / h, 1e-3);
}

TEST(SidearmPutAwayAngleTest, IsZeroUpToOpenEndAndTheRestFromSnapBackEnd) {
    for (double const t : {-1.0, 0.0, 0.05, k_sidearm_open_end}) {
        EXPECT_EQ(sidearmPutAwayAngle(k_rest, t), 0.0) << t;
    }
    for (double const t : {k_sidearm_snap_back_end, 0.5, 1.0, 2.0}) {
        EXPECT_EQ(sidearmPutAwayAngle(k_rest, t), k_rest) << t;
    }
}

TEST(SidearmPutAwayAngleTest, IsContinuousAndNonDecreasingWithFlatEnds) {
    double previous = sidearmPutAwayAngle(k_rest, 0.0);
    for (int i = 1; i <= 10000; ++i) {
        double const t = i / 10000.0;
        double const a = sidearmPutAwayAngle(k_rest, t);
        EXPECT_GE(a, previous - 1e-12) << t;
        EXPECT_LE(a - previous, 1e-2) << t;
        previous = a;
    }
    double const h = 1e-6;
    EXPECT_LT(std::abs(sidearmPutAwayAngle(k_rest, k_sidearm_open_end + h)) / h, 1e-3);
    EXPECT_LT(std::abs(sidearmPutAwayAngle(k_rest, k_sidearm_snap_back_end - h) - k_rest) / h,
              1e-3);
}

// --- open shares ---

TEST(SidearmDrawOpenShareTest, ClosedAtTheEndsFullyOpenWhileTheGunFlipsInAndContinuous) {
    EXPECT_EQ(sidearmDrawOpenShare(0.0), 0.0);
    EXPECT_EQ(sidearmDrawOpenShare(1.0), 0.0);
    EXPECT_EQ(sidearmDrawOpenShare(1.5), 0.0);
    for (double const t : {k_sidearm_reach_end, 0.6, 0.8, k_sidearm_snap_end - 1e-9}) {
        EXPECT_EQ(sidearmDrawOpenShare(t), 1.0) << t;
    }
    double previous = sidearmDrawOpenShare(0.0);
    for (int i = 0; i <= 10000; ++i) {
        double const t = i / 10000.0;
        double const s = sidearmDrawOpenShare(t);
        EXPECT_GE(s, 0.0) << t;
        EXPECT_LE(s, 1.0) << t;
        EXPECT_LE(std::abs(s - previous), 1e-2) << t;
        previous = s;
    }
}

TEST(SidearmPutAwayOpenShareTest, ClosedAtTheEndsOpenOnTheWayAndContinuous) {
    for (double const e : {k_tube_in_end, 1.0}) {
        SCOPED_TRACE("e " + std::to_string(e));
        EXPECT_EQ(sidearmPutAwayOpenShare(0.0, e), 0.0);
        EXPECT_EQ(sidearmPutAwayOpenShare(e, e), 0.0);
        EXPECT_EQ(sidearmPutAwayOpenShare(e + 0.1, e), 0.0);
        EXPECT_EQ(sidearmPutAwayOpenShare(k_sidearm_open_end, e), 1.0);
        double previous = 0.0;
        for (int i = 0; i <= 10000; ++i) {
            double const t = e * i / 10000.0;
            double const s = sidearmPutAwayOpenShare(t, e);
            EXPECT_GE(s, 0.0) << t;
            EXPECT_LE(s, 1.0) << t;
            EXPECT_LE(std::abs(s - previous), 1e-2) << t;
            previous = s;
        }
    }
}

}  // namespace
}  // namespace unbound
