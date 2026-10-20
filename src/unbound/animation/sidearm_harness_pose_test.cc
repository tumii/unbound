// The side arm's link from its headers: the rest rule (unbound/modelling/suit/sidearm_harness.hpp),
// sidearmLink, sidearmHarnessPose, the draw and put-away schedules, the right hand's open shares
// and the turned hand target slerpedHand (animation/human_arm_pose.hpp).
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

TEST(SidearmLinkTest, IsDeterministicAndTheTestArmMeetsTheDeterminantPrecondition) {
    HumanArmPose const arm = someArm();
    Frames const fr = framesOf(arm);
    Vec3<double> const t_h = cross(arm.hand_up, arm.hand_forward);
    double const det = (dot(arm.hand_forward, fr.f_a) * dot(t_h, fr.t_a)) -
                       (dot(t_h, fr.f_a) * dot(arm.hand_forward, fr.t_a));
    EXPECT_GE(det, 0.125);
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : sideArms()) {
            SidearmLink const a = sidearmLink(suit, w, arm);
            SidearmLink const b = sidearmLink(suit, w, arm);
            EXPECT_EQ(a.pin.x, b.pin.x);
            EXPECT_EQ(a.pin.y, b.pin.y);
            EXPECT_EQ(a.pin.z, b.pin.z);
            EXPECT_EQ(a.rest_angle, b.rest_angle);
        }
    }
}

TEST(SidearmLinkTest, ADeeperRuleRestsTheGunFurtherUnderAndFurtherBack) {
    HumanArmPose const arm = someArm();
    Frames const fr = framesOf(arm);
    SidearmRestRule const base{.behind_wrist = 5 * mm, .under_forearm = 5 * mm};
    SidearmRestRule const lower{.behind_wrist = 5 * mm, .under_forearm = 25 * mm};
    SidearmRestRule const back{.behind_wrist = 40 * mm, .under_forearm = 5 * mm};
    auto rested = [&](suit::SuitType suit, weapon::WeaponType w, SidearmRestRule const& rule) {
        return sidearmHarnessPose(suit, w, arm, {1.0, 0.0}, sidearmLink(suit, w, arm, rule))
            .gun.center;
    };
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : sideArms()) {
            Vec3<Length> const at_base = rested(suit, w, base);
            EXPECT_LT(dot(rested(suit, w, lower) - at_base, fr.t_a).numerical_value_in(mm), 0.0);
            EXPECT_LT(dot(rested(suit, w, back) - at_base, fr.f_a).numerical_value_in(mm), 0.0);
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

TEST(SidearmHarnessPoseTest, WithTheSeatFixedTheGunCentreRunsOnACircleNormalToTheHandUp) {
    HumanArmPose const arm = someArm();
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : sideArms()) {
            for (double const seat : {0.0, 0.5}) {
                std::vector<Vec3<double>> pts;
                for (int k = 0; k <= 10; ++k) {
                    Vec3<Length> const c =
                        sidearmHarnessPose(suit, w, arm, {k / 10.0, seat}).gun.center;
                    pts.push_back(Vec3<double>{c.x.numerical_value_in(mm),
                                               c.y.numerical_value_in(mm),
                                               c.z.numerical_value_in(mm)});
                }
                // In the plane normal to u_h.
                for (Vec3<double> const& p : pts) {
                    EXPECT_NEAR(dot(p - pts.front(), arm.hand_up), 0.0, 1e-6);
                }
                // On the circle through the first, middle and last samples (circumcentre).
                Vec3<double> const a = pts[5] - pts[0];
                Vec3<double> const b = pts[10] - pts[0];
                Vec3<double> const n = cross(a, b);
                double const nn = dot(n, n);
                if (nn < 1e-9) continue;  // no turn: a zero rest angle
                Vec3<double> const centre =
                    pts[0] + (cross(n, a) * dot(b, b) + cross(b, n) * dot(a, a)) * (0.5 / nn);
                double const r = magnitude(pts[0] - centre);
                for (Vec3<double> const& p : pts) EXPECT_NEAR(magnitude(p - centre), r, 1e-6);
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

TEST(SidearmScheduleTest, OutsideZeroToOneTheSchedulesHoldTheirEndStates) {
    EXPECT_EQ(sidearmDrawHarness(-0.5), sidearmDrawHarness(0.0));
    EXPECT_EQ(sidearmDrawHarness(1.5), sidearmDrawHarness(1.0));
    EXPECT_EQ(sidearmPutAwayHarness(-0.5), sidearmPutAwayHarness(0.0));
    EXPECT_EQ(sidearmPutAwayHarness(1.5), sidearmPutAwayHarness(1.0));
}

TEST(SidearmPutAwayHarnessTest, IsMonotoneAndInRange) {
    double swing = 0.0;
    double seat = 1.0;
    for (int k = 0; k <= 1000; ++k) {
        SidearmHarnessState const hs = sidearmPutAwayHarness(k / 1000.0);
        EXPECT_GE(hs.swing, swing - 1e-12);
        EXPECT_LE(hs.seat, seat + 1e-12);
        EXPECT_GE(hs.swing, 0.0);
        EXPECT_LE(hs.swing, 1.0);
        EXPECT_GE(hs.seat, 0.0);
        EXPECT_LE(hs.seat, 1.0);
        swing = hs.swing;
        seat = hs.seat;
    }
}

TEST(SidearmDrawHarnessTest, StaysInRange) {
    for (int k = 0; k <= 1000; ++k) {
        SidearmHarnessState const hs = sidearmDrawHarness(k / 1000.0);
        EXPECT_GE(hs.swing, 0.0);
        EXPECT_LE(hs.swing, 1.0);
        EXPECT_GE(hs.seat, 0.0);
        EXPECT_LE(hs.seat, 1.0);
    }
}

// Zero slope at a bound: the one-sided difference quotient over `h` on either side is far below
// the phases' mean slopes (at least 1 / (1/5) = 5 per unit of progress) and shrinks with `h`.
template <typename F>
void expectFlatAt(F const& f, double bound) {
    for (double const side : {-1.0, 1.0}) {
        auto quotient = [&](double h) {
            SidearmHarnessState const a = f(bound);
            SidearmHarnessState const b = f(bound + side * h);
            return std::max(std::abs(b.swing - a.swing), std::abs(b.seat - a.seat)) / h;
        };
        EXPECT_LT(quotient(1e-5), 0.05) << bound << " side " << side;
        EXPECT_LE(quotient(1e-6), quotient(1e-5) * 0.2 + 1e-9) << bound << " side " << side;
    }
}

TEST(SidearmScheduleTest, BothSchedulesHaveZeroSlopeAtEveryBound) {
    for (double const b : {k_sidearm_reach_end, k_sidearm_swing_end, k_sidearm_seat_end}) {
        expectFlatAt([](double t) { return sidearmDrawHarness(t); }, b);
    }
    for (double const b : {k_sidearm_open_end, k_sidearm_unseat_end, k_sidearm_swing_back_end}) {
        expectFlatAt([](double t) { return sidearmPutAwayHarness(t); }, b);
    }
}

// --- the turned hand target ---

detail::HandTarget handTarget(Vec3<Length> const& palm, Vec3<double> const& forward,
                              Vec3<double> const& up, HandGrip grip) {
    return detail::HandTarget{.palm = palm, .forward = forward, .up = up, .grip = grip};
}

void expectUnitOrthogonal(detail::HandTarget const& h) {
    EXPECT_NEAR(magnitude(h.forward), 1.0, 1e-9);
    EXPECT_NEAR(magnitude(h.up), 1.0, 1e-9);
    EXPECT_NEAR(dot(h.forward, h.up), 0.0, 1e-9);
}

TEST(SlerpedHandTest, TakesAAtZeroBAtOneAndTheLinearPalmBetween) {
    detail::HandTarget const a =
        handTarget(Vec3<Length>{100.0 * mm, 0.0 * mm, 1200.0 * mm}, Vec3<double>{1.0, 0.0, 0.0},
                   Vec3<double>{0.0, 0.0, 1.0}, HandGrip::k_relaxed);
    detail::HandTarget const b = handTarget(
        Vec3<Length>{300.0 * mm, -100.0 * mm, 1000.0 * mm}, normalized(Vec3<double>{0.0, 1.0, 1.0}),
        normalized(Vec3<double>{0.0, -1.0, 1.0}), HandGrip::k_trigger);
    Vec3<double> const side{0.0, -1.0, 0.0};
    detail::HandTarget const at0 = detail::slerpedHand(a, b, 0.0, side);
    detail::HandTarget const at1 = detail::slerpedHand(a, b, 1.0, side);
    expectVecNear(a.palm, at0.palm, 1e-9 * mm);
    expectDirNear(a.forward, at0.forward, 1e-12);
    EXPECT_EQ(at0.grip, a.grip);
    expectVecNear(b.palm, at1.palm, 1e-9 * mm);
    expectDirNear(b.forward, at1.forward, 1e-12);
    EXPECT_EQ(at1.grip, b.grip);
    for (int k = 0; k <= 20; ++k) {
        double const s = k / 20.0;
        detail::HandTarget const h = detail::slerpedHand(a, b, s, side);
        expectVecNear(a.palm + (b.palm - a.palm) * s, h.palm, 1e-9 * mm);
        expectUnitOrthogonal(h);
        EXPECT_EQ(h.grip, s >= 0.5 ? b.grip : a.grip) << s;
    }
}

TEST(SlerpedHandTest, TurnsBetweenOppositeForwardsWithoutPassingAZeroForward) {
    Vec3<Length> const palm{0.0 * mm, 0.0 * mm, 1000.0 * mm};
    detail::HandTarget const a = handTarget(palm, Vec3<double>{1.0, 0.0, 0.0},
                                            Vec3<double>{0.0, 0.0, 1.0}, HandGrip::k_relaxed);
    detail::HandTarget const b = handTarget(palm, Vec3<double>{-1.0, 0.0, 0.0},
                                            Vec3<double>{0.0, 0.0, 1.0}, HandGrip::k_trigger);
    Vec3<double> previous = a.forward;
    for (int k = 0; k <= 100; ++k) {
        detail::HandTarget const h =
            detail::slerpedHand(a, b, k / 100.0, Vec3<double>{0.0, 0.0, 1.0});
        expectUnitOrthogonal(h);
        // An even turn of half a turn: about 1.8 degrees per step, never a jump.
        EXPECT_LT(std::acos(std::clamp(dot(previous, h.forward), -1.0, 1.0)), 0.05) << k;
        previous = h.forward;
    }
    expectDirNear(b.forward, previous, 1e-12);
}

}  // namespace
}  // namespace unbound
