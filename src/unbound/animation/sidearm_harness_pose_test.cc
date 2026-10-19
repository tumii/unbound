// The side arm's wrist harness from its headers: the harness rows
// (unbound/modelling/suit/sidearm_harness.hpp), sidearmHarnessPose, the draw and put-away angle
// schedules and the right hand's open shares (animation/human_arm_pose.hpp).
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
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

constexpr std::array<SidearmHarnessState, 6> k_states = {
    {{0.0, 1.0}, {0.0, 0.0}, {0.0, 0.4}, {0.7, 0.0}, {1.9, 0.0}, {3.1, 0.0}}};

// The forearm frame of `arm`: along the forearm, the back-of-hand side, the thumb side.
struct ForearmFrame {
    Vec3<double> f;
    Vec3<double> u;
    Vec3<double> t;
};

ForearmFrame forearmFrame(HumanArmPose const& arm) {
    Vec3<double> const f = normalized(arm.wrist - arm.elbow);
    Vec3<double> const u = normalized(arm.hand_up - f * dot(arm.hand_up, f));
    return ForearmFrame{f, u, cross(u, f)};
}

// --- link rows ---

TEST(SidearmHarnessTest, EverySuitsRowIsAdmissible) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_TRUE(sidearmHarnessAdmissible(sidearmHarness(suit))) << suit::name(suit);
    }
}

TEST(SidearmHarnessTest, AdmissibleAcceptsTheRangeEndsAndRejectsOffGridOrOutOfRangeValues) {
    SidearmHarness const lo{.pivot_back = 80 * mm, .pivot_below = 0 * mm, .rest_angle = 90 * deg};
    SidearmHarness const hi{
        .pivot_back = 200 * mm, .pivot_below = 120 * mm, .rest_angle = 210 * deg};
    EXPECT_TRUE(sidearmHarnessAdmissible(lo));
    EXPECT_TRUE(sidearmHarnessAdmissible(hi));
    auto const with = [](SidearmHarness h, auto change) {
        change(h);
        return h;
    };
    EXPECT_FALSE(sidearmHarnessAdmissible(with(lo, [](auto& h) { h.pivot_back = 75 * mm; })));
    EXPECT_FALSE(sidearmHarnessAdmissible(with(hi, [](auto& h) { h.pivot_back = 205 * mm; })));
    EXPECT_FALSE(sidearmHarnessAdmissible(with(lo, [](auto& h) { h.pivot_below = -5 * mm; })));
    EXPECT_FALSE(sidearmHarnessAdmissible(with(hi, [](auto& h) { h.pivot_below = 125 * mm; })));
    EXPECT_FALSE(sidearmHarnessAdmissible(with(lo, [](auto& h) { h.rest_angle = 85 * deg; })));
    EXPECT_FALSE(sidearmHarnessAdmissible(with(hi, [](auto& h) { h.rest_angle = 215 * deg; })));
    EXPECT_FALSE(sidearmHarnessAdmissible(with(lo, [](auto& h) { h.pivot_back = 82 * mm; })));
    EXPECT_FALSE(sidearmHarnessAdmissible(with(lo, [](auto& h) { h.pivot_below = 3 * mm; })));
    EXPECT_FALSE(sidearmHarnessAdmissible(with(lo, [](auto& h) { h.rest_angle = 92 * deg; })));
}

TEST(SidearmSeatOffsetTest, IsTheEnvelopesOverlapWithThePalmPlusTheGap) {
    for (weapon::WeaponType const w : sideArms()) {
        EXPECT_QUANTITY_NEAR(
            sidearmSeatOffset(w),
            MilliMeterF64{weaponFoldedHalfExtents(w).right - k_weapon_trigger_half_extents.right +
                          k_sidearm_seat_gap},
            1e-12 * mm);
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
                EXPECT_QUANTITY_NEAR(p.strap.half_extents.x,
                                     MilliMeterF64{k_sidearm_strap_section.width} * 0.5,
                                     1e-12 * mm);
                EXPECT_QUANTITY_NEAR(p.strap.half_extents.y,
                                     MilliMeterF64{k_sidearm_strap_section.thickness} * 0.5,
                                     1e-12 * mm);
            }
        }
    }
}

TEST(SidearmHarnessPoseTest, UnseatedTheGunSitsTheSeatOffsetOffThePalmSide) {
    HumanArmPose const arm = someArm();
    ForearmFrame const frame = forearmFrame(arm);
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : sideArms()) {
            WeaponBoxPose const seated = sidearmHarnessPose(suit, w, arm, {0.0, 1.0}).gun;
            for (SidearmHarnessState const hs : k_states) {
                if (hs.angle != 0.0) continue;
                WeaponBoxPose const gun = sidearmHarnessPose(suit, w, arm, hs).gun;
                EXPECT_QUANTITY_NEAR(dot(gun.center - seated.center, frame.u),
                                     sidearmSeatOffset(w) * -(1.0 - hs.seat), 1e-9 * mm);
            }
        }
    }
}

TEST(SidearmHarnessPoseTest, WithTheSeatFixedTheGunMovesOnACircleNormalToTheBackOfTheHand) {
    HumanArmPose const arm = someArm();
    ForearmFrame const frame = forearmFrame(arm);
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : sideArms()) {
            SidearmHarnessPose const base = sidearmHarnessPose(suit, w, arm, {0.0, 0.0});
            auto const attach = [](SidearmHarnessPose const& p) {
                return p.strap.center + p.strap.forward * p.strap.half_extents.z;
            };
            Vec3<Length> const offset = base.gun.center - attach(base);
            Vec3<Length> const r0 = base.gun.center - base.hinge - offset;
            Length const height = dot(r0, frame.u);
            Length const radius = magnitude(r0 - frame.u * height);
            for (double const angle : {0.3, 1.2, 2.5}) {
                SidearmHarnessPose const p = sidearmHarnessPose(suit, w, arm, {angle, 0.0});
                Vec3<Length> const r = p.gun.center - p.hinge - offset;
                expectVecNear(p.gun.center - attach(p), offset, 1e-9 * mm);
                EXPECT_QUANTITY_NEAR(dot(r, frame.u), height, 1e-9 * mm);
                EXPECT_QUANTITY_NEAR(magnitude(r - frame.u * dot(r, frame.u)), radius, 1e-9 * mm);
            }
            WeaponBoxPose const turned = sidearmHarnessPose(suit, w, arm, {0.01, 0.0}).gun;
            EXPECT_LT(dot(turned.center - base.gun.center, frame.t), 0.0 * mm);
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
                expectDirNear(m.dir(a.gun.forward), b.gun.forward, 1e-9);
                expectDirNear(m.dir(a.strap.forward), b.strap.forward, 1e-9);
            }
        }
    }
}

TEST(SidearmHarnessPoseTest, TheShortOverloadUsesTheSuitsRow) {
    HumanArmPose const arm = someArm();
    for (suit::SuitType const suit : k_suits) {
        SidearmHarnessPose const a =
            sidearmHarnessPose(suit, weapon::WeaponType::k_pistol, arm, {1.0, 0.0});
        SidearmHarnessPose const b = sidearmHarnessPose(suit, weapon::WeaponType::k_pistol, arm,
                                                        {1.0, 0.0}, sidearmHarness(suit));
        expectVecNear(a.gun.center, b.gun.center, 0.0 * mm);
        expectVecNear(a.hinge, b.hinge, 0.0 * mm);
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

constexpr double k_rest = 2.6;

TEST(SidearmDrawHarnessTest, HitsTheDocumentedStatesAtTheBoundsAndIsMonotone) {
    EXPECT_EQ(sidearmDrawHarness(k_rest, 0.0), (SidearmHarnessState{k_rest, 0.0}));
    EXPECT_EQ(sidearmDrawHarness(k_rest, k_sidearm_reach_end), (SidearmHarnessState{k_rest, 0.0}));
    EXPECT_EQ(sidearmDrawHarness(k_rest, k_sidearm_swing_end), (SidearmHarnessState{0.0, 0.0}));
    EXPECT_EQ(sidearmDrawHarness(k_rest, k_sidearm_seat_end), (SidearmHarnessState{0.0, 1.0}));
    EXPECT_EQ(sidearmDrawHarness(k_rest, 1.0), (SidearmHarnessState{0.0, 1.0}));
    double angle = k_rest;
    double seat = 0.0;
    for (int k = 0; k <= 1000; ++k) {
        SidearmHarnessState const hs = sidearmDrawHarness(k_rest, k / 1000.0);
        EXPECT_LE(hs.angle, angle + 1e-12);
        EXPECT_GE(hs.seat, seat - 1e-12);
        angle = hs.angle;
        seat = hs.seat;
    }
}

TEST(SidearmPutAwayHarnessTest, HitsTheDocumentedStatesAtTheBounds) {
    EXPECT_EQ(sidearmPutAwayHarness(k_rest, 0.0), (SidearmHarnessState{0.0, 1.0}));
    EXPECT_EQ(sidearmPutAwayHarness(k_rest, k_sidearm_open_end), (SidearmHarnessState{0.0, 1.0}));
    EXPECT_EQ(sidearmPutAwayHarness(k_rest, k_sidearm_unseat_end), (SidearmHarnessState{0.0, 0.0}));
    EXPECT_EQ(sidearmPutAwayHarness(k_rest, k_sidearm_swing_back_end),
              (SidearmHarnessState{k_rest, 0.0}));
    EXPECT_EQ(sidearmPutAwayHarness(k_rest, 1.0), (SidearmHarnessState{k_rest, 0.0}));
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
