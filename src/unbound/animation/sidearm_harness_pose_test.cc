// The side arm's wrist harness from its headers: the harness rows
// (unbound/modelling/suit/sidearm_harness.hpp), sidearmHarnessPose, the draw and put-away angle
// schedules and the right hand's open shares (animation/human_arm_pose.hpp).
#include <gtest/gtest.h>

#include <algorithm>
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
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/sidearm_harness.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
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

constexpr std::array<SidearmHarnessState, 6> k_states = {
    {{0.0, 1.0}, {0.0, 0.0}, {0.0, 0.4}, {0.3, 0.0}, {0.7, 0.0}, {1.0, 0.0}}};

// The forearm and hand frames of `arm`.
struct Frames {
    Vec3<double> f_a;
    Vec3<double> t_a;
    Vec3<double> u_h;
};

Frames framesOf(HumanArmPose const& arm) {
    Vec3<double> const f = normalized(arm.wrist - arm.elbow);
    Vec3<double> const u = normalized(arm.hand_up - f * dot(arm.hand_up, f));
    return Frames{f, cross(u, f), arm.hand_up};
}

double drawnForearmRadiusMm(suit::SuitType suit) {
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    return static_cast<double>((std::max(p.forearm_radius.start, p.forearm_radius.end) +
                                drawnInflation(BodyPartKind::k_forearm, p.inflation))
                                   .numerical_value_in(mm));
}

// The largest coordinate along `axis` of the 8 corners of `box`, relative to `origin` (mm).
double maxCornerMm(WeaponBoxPose const& box, Vec3<Length> const& origin, Vec3<double> const& axis) {
    double best = -1e300;
    for (int c = 0; c < 8; ++c) {
        Vec3<Length> const p = box.center +
                               box.right * (box.half_extents.x * ((c & 1) != 0 ? 1.0 : -1.0)) +
                               box.up * (box.half_extents.y * ((c & 2) != 0 ? 1.0 : -1.0)) +
                               box.forward * (box.half_extents.z * ((c & 4) != 0 ? 1.0 : -1.0));
        best = std::max(best, dot(p - origin, axis).numerical_value_in(mm));
    }
    return best;
}

// --- rule ---

TEST(SidearmSeatOffsetTest, IsTheEnvelopesOverlapWithThePalmPlusTheGap) {
    for (weapon::WeaponType const w : sideArms()) {
        EXPECT_QUANTITY_NEAR(
            sidearmSeatOffset(w),
            MilliMeterF64{weaponFoldedHalfExtents(w).right - k_weapon_trigger_half_extents.right +
                          k_sidearm_seat_gap},
            1e-12 * mm);
    }
}

// --- link ---

TEST(SidearmLinkTest, ThePinSitsJustOutsideTheDrawnForearmLevelWithTheAttachPoint) {
    HumanArmPose const arm = someArm();
    Frames const fr = framesOf(arm);
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : sideArms()) {
            SidearmLink const link = sidearmLink(suit, w, arm);
            EXPECT_NEAR(dot(link.pin - arm.wrist, fr.t_a).numerical_value_in(mm),
                        -(drawnForearmRadiusMm(suit) +
                          static_cast<double>(k_sidearm_hinge_radius.numerical_value_in(mm))),
                        1e-6);
            WeaponBoxPose const b = sidearmHarnessPose(suit, w, arm, {0.0, 1.0}, link).gun;
            Vec3<Length> const a0 =
                b.center - b.up * b.half_extents.y - b.forward * b.half_extents.z;
            EXPECT_NEAR(dot(link.pin - a0, fr.u_h).numerical_value_in(mm), 0.0, 1e-6);
            EXPECT_GE(link.rest_angle, 0.0);
            EXPECT_LT(link.rest_angle, 2.0 * std::numbers::pi);
        }
    }
}

TEST(SidearmLinkTest, MovingTheArmRigidlyMovesThePinRigidlyAndKeepsTheAngle) {
    HumanArmPose const arm = someArm();
    Rigid const m{normalized(Vec3<double>{0.2, -0.4, 0.9}), 1.1,
                  Vec3<Length>{300.0 * mm, -50.0 * mm, 20.0 * mm}};
    HumanArmPose moved = arm;
    moved.shoulder = m.point(arm.shoulder);
    moved.elbow = m.point(arm.elbow);
    moved.wrist = m.point(arm.wrist);
    moved.hand_forward = m.dir(arm.hand_forward);
    moved.hand_up = m.dir(arm.hand_up);
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : sideArms()) {
            SidearmLink const a = sidearmLink(suit, w, arm);
            SidearmLink const b = sidearmLink(suit, w, moved);
            expectVecNear(m.point(a.pin), b.pin, 1e-6 * mm);
            EXPECT_NEAR(a.rest_angle, b.rest_angle, 1e-9);
        }
    }
}

// --- link pose ---

TEST(SidearmHarnessPoseTest, SeatedInTheHandTheGunIsGrippedAtThePalmCentre) {
    HumanArmPose const arm = someArm();
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : sideArms()) {
            WeaponBoxPose const gun = sidearmHarnessPose(suit, w, arm, {0.0, 1.0}).gun;
            expectVecNear(gripPalmPoint(gun, w, suit, BodySide::k_right), palmCenter(suit, arm),
                          1e-9 * mm);
            expectDirNear(gun.forward, arm.hand_forward, 1e-12);
            expectDirNear(gun.right, arm.hand_up, 1e-12);
        }
    }
}

TEST(SidearmHarnessPoseTest, AtRestTheGunMeetsBothRestEqualities) {
    HumanArmPose const arm = someArm();
    Frames const fr = framesOf(arm);
    for (SidearmRestRule const rule :
         {k_sidearm_rest, SidearmRestRule{.behind_wrist = 20 * mm, .under_forearm = 10 * mm}}) {
        for (suit::SuitType const suit : k_suits) {
            for (weapon::WeaponType const w : sideArms()) {
                WeaponBoxPose const gun =
                    sidearmHarnessPose(suit, w, arm, {1.0, 0.0}, sidearmLink(suit, w, arm, rule))
                        .gun;
                EXPECT_NEAR(maxCornerMm(gun, arm.wrist, fr.f_a),
                            -static_cast<double>(rule.behind_wrist.numerical_value_in(mm)), 1e-6);
                EXPECT_NEAR(maxCornerMm(gun, arm.wrist, fr.t_a),
                            -(drawnForearmRadiusMm(suit) +
                              static_cast<double>(rule.under_forearm.numerical_value_in(mm))),
                            1e-6);
            }
        }
    }
}

TEST(SidearmHarnessPoseTest, TheLinkIsRigidAndTheGunKeepsItsAxes) {
    HumanArmPose const arm = someArm();
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : sideArms()) {
            SidearmHarnessPose const seated = sidearmHarnessPose(suit, w, arm, {0.0, 1.0});
            Length const length = seated.strap.half_extents.z;
            for (SidearmHarnessState const hs : k_states) {
                SidearmHarnessPose const p = sidearmHarnessPose(suit, w, arm, hs);
                EXPECT_QUANTITY_NEAR(p.strap.half_extents.z, length, 1e-6 * mm);
                expectDirNear(p.gun.forward, seated.gun.forward, 1e-12);
                expectDirNear(p.gun.up, seated.gun.up, 1e-12);
                expectOrthonormalRightHanded(p.strap);
            }
        }
    }
}

TEST(SidearmHarnessPoseTest, UnseatedTheGunSitsTheSeatOffsetOffThePalmSide) {
    HumanArmPose const arm = someArm();
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : sideArms()) {
            WeaponBoxPose const seated = sidearmHarnessPose(suit, w, arm, {0.0, 1.0}).gun;
            for (SidearmHarnessState const hs : k_states) {
                WeaponBoxPose const gun = sidearmHarnessPose(suit, w, arm, hs).gun;
                EXPECT_QUANTITY_NEAR(dot(gun.center - seated.center, arm.hand_up),
                                     sidearmSeatOffset(w) * -(1.0 - hs.seat), 1e-9 * mm);
            }
        }
    }
}

TEST(SidearmHarnessPoseTest, MovingTheArmRigidlyMovesTheResultRigidly) {
    HumanArmPose const arm = someArm();
    Rigid const m{normalized(Vec3<double>{0.2, -0.4, 0.9}), 1.1,
                  Vec3<Length>{300.0 * mm, -50.0 * mm, 20.0 * mm}};
    HumanArmPose moved = arm;
    moved.shoulder = m.point(arm.shoulder);
    moved.elbow = m.point(arm.elbow);
    moved.wrist = m.point(arm.wrist);
    moved.hand_forward = m.dir(arm.hand_forward);
    moved.hand_up = m.dir(arm.hand_up);
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : sideArms()) {
            for (SidearmHarnessState const hs : k_states) {
                SidearmHarnessPose const a = sidearmHarnessPose(suit, w, arm, hs);
                SidearmHarnessPose const b = sidearmHarnessPose(suit, w, moved, hs);
                expectVecNear(m.point(a.gun.center), b.gun.center, 1e-6 * mm);
                expectVecNear(m.point(a.hinge), b.hinge, 1e-6 * mm);
                expectDirNear(m.dir(a.strap.forward), b.strap.forward, 1e-9);
            }
        }
    }
}

// --- schedules ---

TEST(SidearmScheduleTest, ThePhaseBoundsAreTheDocumentedFractions) {
    EXPECT_EQ(k_sidearm_reach_end, 1.0 / 2.0);
    EXPECT_EQ(k_sidearm_swing_end, 4.0 / 5.0);
    EXPECT_EQ(k_sidearm_seat_end, 9.0 / 10.0);
    EXPECT_EQ(k_sidearm_open_end, 1.0 / 15.0);
    EXPECT_EQ(k_sidearm_unseat_end, 2.0 / 15.0);
    EXPECT_EQ(k_sidearm_swing_back_end, k_tube_in_end);
}

TEST(SidearmDrawHarnessTest, HitsTheDocumentedStatesAtTheBoundsAndIsMonotone) {
    EXPECT_EQ(sidearmDrawHarness(0.0), (SidearmHarnessState{1.0, 0.0}));
    EXPECT_EQ(sidearmDrawHarness(k_sidearm_reach_end), (SidearmHarnessState{1.0, 0.0}));
    EXPECT_EQ(sidearmDrawHarness(k_sidearm_swing_end), (SidearmHarnessState{0.0, 0.0}));
    EXPECT_EQ(sidearmDrawHarness(k_sidearm_seat_end), (SidearmHarnessState{0.0, 1.0}));
    EXPECT_EQ(sidearmDrawHarness(1.0), (SidearmHarnessState{0.0, 1.0}));
    double swing = 1.0;
    double seat = 0.0;
    for (int k = 0; k <= 1000; ++k) {
        SidearmHarnessState const hs = sidearmDrawHarness(k / 1000.0);
        EXPECT_LE(hs.swing, swing + 1e-12);
        EXPECT_GE(hs.seat, seat - 1e-12);
        swing = hs.swing;
        seat = hs.seat;
    }
}

TEST(SidearmPutAwayHarnessTest, HitsTheDocumentedStatesAtTheBounds) {
    EXPECT_EQ(sidearmPutAwayHarness(0.0), (SidearmHarnessState{0.0, 1.0}));
    EXPECT_EQ(sidearmPutAwayHarness(k_sidearm_open_end), (SidearmHarnessState{0.0, 1.0}));
    EXPECT_EQ(sidearmPutAwayHarness(k_sidearm_unseat_end), (SidearmHarnessState{0.0, 0.0}));
    EXPECT_EQ(sidearmPutAwayHarness(k_sidearm_swing_back_end), (SidearmHarnessState{1.0, 0.0}));
    EXPECT_EQ(sidearmPutAwayHarness(1.0), (SidearmHarnessState{1.0, 0.0}));
}

TEST(SidearmDrawOpenShareTest, ClosedAtTheEndsOpenFromReachToSeatAndContinuous) {
    EXPECT_EQ(sidearmDrawOpenShare(0.0), 0.0);
    EXPECT_EQ(sidearmDrawOpenShare(k_sidearm_reach_end), 1.0);
    EXPECT_EQ(sidearmDrawOpenShare(0.85), 1.0);
    EXPECT_EQ(sidearmDrawOpenShare(1.0), 0.0);
    for (int k = 1; k <= 1000; ++k) {
        EXPECT_LT(
            std::abs(sidearmDrawOpenShare(k / 1000.0) - sidearmDrawOpenShare((k - 1) / 1000.0)),
            0.02);
    }
}

TEST(SidearmPutAwayOpenShareTest, ClosedAtTheEndsOpenOnTheWayAndContinuous) {
    for (double const e : {k_tube_in_end, 1.0}) {
        EXPECT_EQ(sidearmPutAwayOpenShare(0.0, e), 0.0);
        EXPECT_EQ(sidearmPutAwayOpenShare(k_sidearm_open_end, e), 1.0);
        EXPECT_EQ(sidearmPutAwayOpenShare(e, e), 0.0);
        for (int k = 1; k <= 3000; ++k) {
            EXPECT_LT(std::abs(sidearmPutAwayOpenShare(k / 3000.0, e) -
                               sidearmPutAwayOpenShare((k - 1) / 3000.0, e)),
                      0.03);
        }
    }
}

}  // namespace
}  // namespace unbound
