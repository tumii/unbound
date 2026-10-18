// arm_ready_pose.hpp: the ease, the pure core armReadySolve on
// hand-made inputs (exact ends, the eased Bezier, the claws on the effector, the pitch without
// roll, the two-leg elbow hint, lengths, continuity, determinism), the via offset and world via,
// and armReadyPose against armReadySolve of its documented inputs, with and without body motion.
// Never pins a via value of the table.

#include "src/unbound/animation/arm_ready_pose.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/animation/arm_chain.hpp"
#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/carrier_arm_pose.hpp"
#include "src/unbound/animation/rail_arm.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using Category = weapon::WeaponCategoryType;
using weapon::WeaponType;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

double lengthMm(Length v) { return v.numerical_value_in(mm); }

double distanceMm(Vec3<Length> const& a, Vec3<Length> const& b) {
    return lengthMm(magnitude(a - b));
}

Vec3<Length> pointMm(double x, double y, double z) { return Vec3<Length>{x * mm, y * mm, z * mm}; }

// Right-hand rotation of `v` about unit `axis` by `angle` (Rodrigues).
Vec3<double> rotated(Vec3<double> const& v, Vec3<double> const& axis, double angle) {
    return v * std::cos(angle) + cross(axis, v) * std::sin(angle) +
           axis * (dot(axis, v) * (1.0 - std::cos(angle)));
}

void expectSameBits(Vec3<Length> const& a, Vec3<Length> const& b, std::string const& what) {
    EXPECT_EQ(lengthMm(a.x), lengthMm(b.x)) << what;
    EXPECT_EQ(lengthMm(a.y), lengthMm(b.y)) << what;
    EXPECT_EQ(lengthMm(a.z), lengthMm(b.z)) << what;
}

void expectSameBits(Vec3<double> const& a, Vec3<double> const& b, std::string const& what) {
    EXPECT_EQ(a.x, b.x) << what;
    EXPECT_EQ(a.y, b.y) << what;
    EXPECT_EQ(a.z, b.z) << what;
}

void expectSameBits(WeaponBoxPose const& a, WeaponBoxPose const& b, std::string const& what) {
    expectSameBits(a.center, b.center, what + " center");
    expectSameBits(a.forward, b.forward, what + " forward");
    expectSameBits(a.right, b.right, what + " right");
    expectSameBits(a.up, b.up, what + " up");
    expectSameBits(a.half_extents, b.half_extents, what + " half extents");
}

void expectSameBits(ArmReadyPose const& a, ArmReadyPose const& b, std::string const& what) {
    expectSameBits(a.gun, b.gun, what + " gun");
    for (std::size_t j = 0; j < 3; ++j) expectSameBits(a.joint[j], b.joint[j], what + " joint");
    EXPECT_EQ(lengthMm(a.slide), lengthMm(b.slide)) << what;
    expectSameBits(a.hint, b.hint, what + " hint");
}

void expectNear(ArmReadyPose const& a, ArmReadyPose const& b, double tol_mm,
                std::string const& what) {
    EXPECT_LT(distanceMm(a.gun.center, b.gun.center), tol_mm) << what;
    EXPECT_LT(magnitude(a.gun.forward - b.gun.forward), 1e-9) << what;
    EXPECT_LT(magnitude(a.gun.right - b.gun.right), 1e-9) << what;
    EXPECT_LT(magnitude(a.gun.up - b.gun.up), 1e-9) << what;
    EXPECT_LT(distanceMm(a.gun.half_extents, b.gun.half_extents), tol_mm) << what;
    for (std::size_t j = 0; j < 3; ++j) {
        EXPECT_LT(distanceMm(a.joint[j], b.joint[j]), tol_mm) << what << " joint " << j;
    }
    EXPECT_NEAR(lengthMm(a.slide), lengthMm(b.slide), tol_mm) << what;
    EXPECT_LT(magnitude(a.hint - b.hint), 1e-9) << what;
}

void expectOrthonormal(WeaponBoxPose const& b, std::string const& what) {
    EXPECT_NEAR(magnitude(b.forward), 1.0, 1e-9) << what;
    EXPECT_NEAR(magnitude(b.right), 1.0, 1e-9) << what;
    EXPECT_NEAR(magnitude(b.up), 1.0, 1e-9) << what;
    EXPECT_NEAR(dot(b.forward, b.right), 0.0, 1e-9) << what;
    EXPECT_NEAR(dot(b.forward, b.up), 0.0, 1e-9) << what;
    EXPECT_NEAR(dot(b.right, b.up), 0.0, 1e-9) << what;
    EXPECT_LT(magnitude(b.up - cross(b.right, b.forward)), 1e-9) << what;
}

// --- armReadyEase ---

TEST(ArmReadyEaseTest, IsZeroHalfAndOneAtTheEndsAndTheMiddle) {
    EXPECT_EQ(armReadyEase(0.0), 0.0);
    EXPECT_EQ(armReadyEase(0.5), 0.5);
    EXPECT_EQ(armReadyEase(1.0), 1.0);
}

TEST(ArmReadyEaseTest, IsTheDocumentedCubic) {
    for (int k = 0; k <= 100; ++k) {
        double const t = k / 100.0;
        EXPECT_NEAR(armReadyEase(t), (3.0 * t * t) - (2.0 * t * t * t), 1e-15) << t;
    }
}

TEST(ArmReadyEaseTest, HasZeroSlopeAtBothEndsAndPeakSlopeOneAndAHalfInTheMiddle) {
    double const h = 1e-6;
    EXPECT_NEAR((armReadyEase(h) - armReadyEase(0.0)) / h, 0.0, 1e-5);
    EXPECT_NEAR((armReadyEase(1.0) - armReadyEase(1.0 - h)) / h, 0.0, 1e-5);
    EXPECT_NEAR((armReadyEase(0.5 + h) - armReadyEase(0.5 - h)) / (2.0 * h), 1.5, 1e-6);
    for (int k = 0; k < 1000; ++k) {
        double const t = k / 1000.0;
        double const slope = (armReadyEase(t + 1e-3) - armReadyEase(t)) / 1e-3;
        EXPECT_LE(slope, 1.5 + 1e-9) << t;
    }
}

TEST(ArmReadyEaseTest, IsMonotoneAndClampedOutsideTheUnitInterval) {
    double previous = armReadyEase(0.0);
    for (int k = 1; k <= 1000; ++k) {
        double const e = armReadyEase(k / 1000.0);
        EXPECT_GE(e, previous) << k;
        previous = e;
    }
    for (double const t : {-1e-9, -0.3, -7.0}) EXPECT_EQ(armReadyEase(t), 0.0) << t;
    for (double const t : {1.0 + 1e-9, 1.3, 9.0}) EXPECT_EQ(armReadyEase(t), 1.0) << t;
}

// --- armReadySolve on hand-made inputs ---

// A chest with the unit axes, a root 1 m up, two 300 mm segments hanging back and up (the elbow
// off the straight-up chord), the railgun's arm rail, its folded box hanging muzzle up from the
// effector, a held box pitched over from the hang about -chest.right, and a via above and behind.
struct Fixture {
    BoneFrame chest{.origin = pointMm(0.0, 0.0, 1000.0),
                    .right = {1.0, 0.0, 0.0},
                    .forward = {0.0, 1.0, 0.0},
                    .up = {0.0, 0.0, 1.0}};
    Vec3<Length> root = pointMm(0.0, 0.0, 1000.0);
    Length l = 300.0 * mm;
    std::array<Vec3<Length>, 3> hang_joints{};
    WeaponPart rail{};
    Length hang_slide{};
    WeaponBoxPose hang_box{};
    WeaponBoxPose held{};
    Length drawn_slide{};
    Vec3<Length> via = pointMm(120.0, -150.0, 1550.0);
    Vec3<double> via_hint = normalized(Vec3<double>{1.0, -1.0, 0.0});
    Vec3<double> fire_hint{1.0, 0.0, 0.0};

    explicit Fixture(double held_pitch_deg = 90.0,
                     Vec3<Length> held_center = pointMm(150.0, 280.0, 1150.0)) {
        Vec3<double> const d1{0.0, -0.6, 0.8};
        Vec3<double> const d2{0.0, 0.6, 0.8};
        hang_joints = {root, root + d1 * l, root + d1 * l + d2 * l};
        rail = *weaponRail(WeaponType::k_railgun, Category::k_arm);
        Vec3<Length> const half = weaponFrameVec(weaponFoldedHalfExtents(WeaponType::k_railgun));
        hang_slide = railHangSlide(rail, half, 60 * mm);
        hang_box = hangingWeaponBox(hang_joints[2], chest, half, rail, hang_slide);
        double const a = held_pitch_deg * std::numbers::pi / 180.0;
        Vec3<double> const minus_right = chest.right * -1.0;
        held = WeaponBoxPose{held_center, rotated(hang_box.forward, minus_right, a),
                             rotated(hang_box.right, minus_right, a),
                             rotated(hang_box.up, minus_right, a),
                             weaponFrameVec(weaponBoxHalfExtents(WeaponType::k_railgun))};
        drawn_slide = 10.0 * mm;
    }

    [[nodiscard]] ArmReadyPose at(double tau) const {
        return armReadySolve(chest, root, l, hang_joints, hang_box, hang_slide, held, drawn_slide,
                             rail, via, via_hint, fire_hint, tau);
    }

    [[nodiscard]] Vec3<Length> t1() const { return railClawAnchor(held, rail, drawn_slide); }

    [[nodiscard]] Vec3<Length> bezier(double tau) const {
        double const s = armReadyEase(tau);
        return hang_joints[2] * ((1.0 - s) * (1.0 - s)) + via * (2.0 * s * (1.0 - s)) +
               t1() * (s * s);
    }

    // The unit part of the hanging elbow's offset orthogonal to the hanging chord.
    [[nodiscard]] Vec3<double> h0() const {
        Vec3<Length> const e = hang_joints[1] - root;
        Vec3<double> const c = normalized(hang_joints[2] - root);
        Vec3<double> const ed{lengthMm(e.x), lengthMm(e.y), lengthMm(e.z)};
        return normalized(ed - c * dot(ed, c));
    }
};

TEST(ArmReadySolveTest, TheFixtureMeetsThePreconditions) {
    Fixture const f;
    EXPECT_LT(distanceMm(railClawAnchor(f.hang_box, f.rail, f.hang_slide), f.hang_joints[2]), 1e-9);
    EXPECT_NEAR(distanceMm(f.hang_joints[1], f.root), 300.0, 1e-9);
    EXPECT_NEAR(distanceMm(f.hang_joints[2], f.hang_joints[1]), 300.0, 1e-9);
    expectOrthonormal(f.held, "held");
    // T1 within the comfortable reach, so the drawn end is the plain two-bone solve.
    EXPECT_LT(distanceMm(f.t1(), f.root), lengthMm(f.l * 2.0 * (1.0 - k_rail_arm_soft_reach_band)));
}

TEST(ArmReadySolveTest, AtOrBeforeZeroItIsExactlyTheHang) {
    Fixture const f;
    for (double const tau : {0.0, -0.25, -3.0}) {
        ArmReadyPose const p = f.at(tau);
        std::string const what = "tau " + std::to_string(tau);
        for (std::size_t j = 0; j < 3; ++j) expectSameBits(p.joint[j], f.hang_joints[j], what);
        expectSameBits(p.gun, f.hang_box, what);
        EXPECT_EQ(lengthMm(p.slide), lengthMm(f.hang_slide)) << what;
        EXPECT_LT(magnitude(p.hint - f.h0()), 1e-12) << what;
    }
}

TEST(ArmReadySolveTest, AtOrAfterOneItIsExactlyTheDrawnPose) {
    Fixture const f;
    RailArmPose const drawn =
        railArmSolve(f.root, f.l, f.l, f.fire_hint, f.held, f.rail, f.drawn_slide);
    TwoBonePosture const two = solveTwoBone(f.root, f.t1(), f.l, f.l, f.fire_hint);
    for (double const tau : {1.0, 1.25, 4.0}) {
        ArmReadyPose const p = f.at(tau);
        std::string const what = "tau " + std::to_string(tau);
        for (std::size_t j = 0; j < 3; ++j) {
            expectSameBits(p.joint[j], drawn.chain.joint[j], what);
        }
        expectSameBits(p.joint[1], two.joint, what + " two-bone elbow");
        expectSameBits(p.gun, f.held, what);
        EXPECT_EQ(lengthMm(p.slide), lengthMm(f.drawn_slide)) << what;
        expectSameBits(p.hint, f.fire_hint, what);
    }
}

TEST(ArmReadySolveTest, TheEffectorFollowsTheEasedBezierWithinReach) {
    Fixture const f;
    for (double const tau : {0.25, 0.5, 0.75}) {
        Vec3<Length> const target = f.bezier(tau);
        ASSERT_LE(distanceMm(target, f.root), 2.0 * lengthMm(f.l)) << tau;
        ArmReadyPose const p = f.at(tau);
        EXPECT_LT(distanceMm(p.joint[2], target), 1e-6) << tau;
        EXPECT_LT(distanceMm(p.joint[0], f.root), 1e-9) << tau;
    }
}

TEST(ArmReadySolveTest, TheGunsClawAnchorIsOnTheEffectorTargetAndTheClawsSlideEased) {
    Fixture const f;
    for (double const tau : {0.1, 0.25, 0.5, 0.75, 0.9}) {
        ArmReadyPose const p = f.at(tau);
        double const s = armReadyEase(tau);
        EXPECT_NEAR(lengthMm(p.slide), lengthMm(f.hang_slide + (f.drawn_slide - f.hang_slide) * s),
                    1e-9)
            << tau;
        Vec3<Length> const anchor = railClawAnchor(p.gun, f.rail, p.slide);
        EXPECT_LT(distanceMm(anchor, f.bezier(tau)), 1e-9) << tau;
        EXPECT_LT(distanceMm(anchor, p.joint[2]), 1e-6) << tau;
        EXPECT_LT(distanceMm(p.gun.half_extents, f.held.half_extents), 1e-12) << tau;
    }
}

TEST(ArmReadySolveTest, TheGunsAxesStayOrthonormalAndRightHanded) {
    // Also with a held box that is not a pure pitch of the hang (yawed and rolled).
    Fixture f;
    Fixture g;
    Vec3<double> const yaw_axis{0.0, 0.0, 1.0};
    g.held.forward = rotated(g.held.forward, yaw_axis, 0.7);
    g.held.right = rotated(g.held.right, yaw_axis, 0.7);
    g.held.up = rotated(g.held.up, yaw_axis, 0.7);
    g.held.right = rotated(g.held.right, g.held.forward, -1.1);
    g.held.up = rotated(g.held.up, g.held.forward, -1.1);
    for (Fixture const* x : {&f, &g}) {
        for (int k = 0; k <= 40; ++k) {
            expectOrthonormal(x->at(k / 40.0).gun, "k " + std::to_string(k));
        }
    }
}

TEST(ArmReadySolveTest, AHangAndHeldPairDifferingByAPitchPitchesByExactlyThatAngleEased) {
    for (double const pitch_deg : {90.0, 150.0, 45.0, -60.0, 180.0}) {
        Fixture const f(pitch_deg);
        Vec3<double> const axis = f.chest.right * -1.0;
        for (double const tau : {0.2, 0.5, 0.8}) {
            double const phi = pitch_deg * std::numbers::pi / 180.0 * armReadyEase(tau);
            WeaponBoxPose const gun = f.at(tau).gun;
            std::string const what =
                "pitch " + std::to_string(pitch_deg) + " tau " + std::to_string(tau);
            EXPECT_LT(magnitude(gun.forward - rotated(f.hang_box.forward, axis, phi)), 1e-9)
                << what;
            EXPECT_LT(magnitude(gun.right - rotated(f.hang_box.right, axis, phi)), 1e-9) << what;
            EXPECT_LT(magnitude(gun.up - rotated(f.hang_box.up, axis, phi)), 1e-9) << what;
        }
    }
}

TEST(ArmReadySolveTest, TheElbowHintRunsThroughTheViaHintInTwoLegs) {
    Fixture const f;
    ArmReadyPose const mid = f.at(0.5);
    expectSameBits(mid.hint, f.via_hint, "s = 1/2");
    for (double const tau : {0.2, 0.4, 0.6, 0.85}) {
        double const s = armReadyEase(tau);
        Vec3<double> const want =
            s < 0.5 ? slerpUnit(f.h0(), f.via_hint, 2.0 * s, f.chest.right)
                    : slerpUnit(f.via_hint, f.fire_hint, (2.0 * s) - 1.0, f.chest.right);
        ArmReadyPose const p = f.at(tau);
        EXPECT_LT(magnitude(p.hint - want), 1e-9) << tau;
        TwoBonePosture const two = solveTwoBone(f.root, f.bezier(tau), f.l, f.l, want);
        EXPECT_LT(distanceMm(p.joint[1], two.joint), 1e-6) << tau;
    }
}

// Also with a via out of reach.
TEST(ArmReadySolveTest, SegmentLengthsAreExactlyLAtEveryProgress) {
    Fixture f;
    Fixture far;
    far.via = pointMm(0.0, -2500.0, 2500.0);
    for (Fixture const* x : {&f, &far}) {
        for (int k = -2; k <= 42; ++k) {
            ArmReadyPose const p = x->at(k / 40.0);
            EXPECT_NEAR(distanceMm(p.joint[1], p.joint[0]) / 300.0, 1.0, 1e-9) << k;
            EXPECT_NEAR(distanceMm(p.joint[2], p.joint[1]) / 300.0, 1.0, 1e-9) << k;
        }
    }
}

TEST(ArmReadySolveTest, BeyondReachTheArmPointsStraightAtTheTarget) {
    Fixture f;
    f.via = pointMm(0.0, -2500.0, 2500.0);
    Vec3<Length> const target = f.bezier(0.5);
    ASSERT_GT(distanceMm(target, f.root), 2.0 * lengthMm(f.l));
    ArmReadyPose const p = f.at(0.5);
    Vec3<double> const toward = normalized(target - f.root);
    EXPECT_LT(distanceMm(p.joint[2], f.root + toward * (f.l * 2.0)), 1e-6);
}

TEST(ArmReadySolveTest, IsContinuousAtBothEnds) {
    Fixture const f;
    for (auto const [inner, outer] : {std::pair{1e-6, 0.0}, std::pair{1.0 - 1e-6, 1.0}}) {
        ArmReadyPose const a = f.at(inner);
        ArmReadyPose const b = f.at(outer);
        std::string const what = "tau " + std::to_string(outer);
        for (std::size_t j = 0; j < 3; ++j) {
            EXPECT_LT(distanceMm(a.joint[j], b.joint[j]), 1e-3) << what << " joint " << j;
        }
        EXPECT_LT(distanceMm(a.gun.center, b.gun.center), 1e-3) << what;
        EXPECT_LT(magnitude(a.gun.forward - b.gun.forward), 1e-6) << what;
        EXPECT_LT(magnitude(a.gun.up - b.gun.up), 1e-6) << what;
        EXPECT_NEAR(lengthMm(a.slide), lengthMm(b.slide), 1e-3) << what;
    }
}

TEST(ArmReadySolveTest, IsDeterministic) {
    Fixture const f;
    for (double const tau : {0.0, 0.3, 0.5, 0.77, 1.0}) {
        expectSameBits(f.at(tau), f.at(tau), "tau " + std::to_string(tau));
    }
}

// --- detail::armReadyViaOffset and armReadyVia ---

ArmReadyPath handMadePath() {
    return ArmReadyPath{.via_level = {.right = 170 * mm, .forward = -655 * mm, .up = 2003 * mm},
                        .via_pitch = {.right = -51 * mm, .forward = 80 * mm, .up = -345 * mm},
                        .via_hint = {.polar = 30 * deg, .azimuth = 90 * deg},
                        .large_via_hint = {.polar = 60 * deg, .azimuth = 120 * deg}};
}

I32 expectedComponent(MilliMeterI32 level, MilliMeterI32 pitch, double e) {
    double const ec = std::clamp(e, -89.0, 89.0);
    return static_cast<I32>(
        std::round(static_cast<double>(level.numerical_value_in(mm)) +
                   (static_cast<double>(pitch.numerical_value_in(mm)) * (ec / 89.0))));
}

TEST(ArmReadyViaOffsetTest, IsTheLevelPlusThePitchScaledByElevationRoundedToWholeMm) {
    ArmReadyPath const r = handMadePath();
    for (double const e : {-89.0, -44.5, 0.0, 17.3, 89.0}) {
        FrameOffsetMm const o = detail::armReadyViaOffset(r, e, 1.0);
        EXPECT_EQ(o.right.numerical_value_in(mm),
                  expectedComponent(r.via_level.right, r.via_pitch.right, e))
            << e;
        EXPECT_EQ(o.forward.numerical_value_in(mm),
                  expectedComponent(r.via_level.forward, r.via_pitch.forward, e))
            << e;
        EXPECT_EQ(o.up.numerical_value_in(mm), expectedComponent(r.via_level.up, r.via_pitch.up, e))
            << e;
    }
    FrameOffsetMm const level = detail::armReadyViaOffset(r, 0.0, 1.0);
    EXPECT_EQ(level, r.via_level);
}

TEST(ArmReadyViaOffsetTest, RoundsHalfAwayFromZero) {
    // e = 44.5 is exactly half of 89: a pitch component of +-1 mm adds exactly +-0.5 mm.
    ArmReadyPath r{};
    r.via_level = {.right = 10 * mm, .forward = -10 * mm, .up = 0 * mm};
    r.via_pitch = {.right = 1 * mm, .forward = -1 * mm, .up = -1 * mm};
    FrameOffsetMm const o = detail::armReadyViaOffset(r, 44.5, 1.0);
    EXPECT_EQ(o.right, 11 * mm);
    EXPECT_EQ(o.forward, -11 * mm);
    EXPECT_EQ(o.up, -1 * mm);
}

TEST(ArmReadyViaOffsetTest, IsClampedBeyondEightyNineDegrees) {
    ArmReadyPath const r = handMadePath();
    EXPECT_EQ(detail::armReadyViaOffset(r, 120.0, 1.0), detail::armReadyViaOffset(r, 89.0, 1.0));
    EXPECT_EQ(detail::armReadyViaOffset(r, 90.0, 1.0), detail::armReadyViaOffset(r, 89.0, 1.0));
    EXPECT_EQ(detail::armReadyViaOffset(r, -400.0, 1.0), detail::armReadyViaOffset(r, -89.0, 1.0));
}

TEST(ArmReadyViaOffsetTest, SideMinusOneIsTheMirror) {
    ArmReadyPath const r = handMadePath();
    for (double const e : {-89.0, -10.0, 0.0, 33.0, 89.0}) {
        EXPECT_EQ(detail::armReadyViaOffset(r, e, -1.0),
                  mirroredAcrossRight(detail::armReadyViaOffset(r, e, 1.0)))
            << e;
    }
}

// A state of `suit` away from the origin, facing `yaw_rad` and looking at `pitch_deg`.
PlayerState placed(suit::SuitType suit, double yaw_rad, double pitch_deg) {
    PlayerState s;
    s.spawn.suit_type = suit;
    s.live.body.position = Vec3Point<ExactLength>{1300 * mm, -450 * mm, 200 * mm};
    s.live.look.view_yaw = yawToQuantum(yaw_rad);
    s.live.look.view_pitch = pitchToQuantum(pitch_deg * std::numbers::pi / 180.0);
    return s;
}

WeaponAim aimOf(PlayerState const& s, double yaw_rad, double pitch_deg) {
    Vec3<double> const dir = aimDirFromYawPitch(yaw_rad, pitch_deg * std::numbers::pi / 180.0);
    return WeaponAim{dir, eyePoint(s) + dir * (10'000.0 * mm)};
}

constexpr BodyMotion k_motion{.root_pitch = 0.12, .root_roll = -0.07, .torso_pitch = 0.2};

std::vector<double> sidesOf(suit::SuitType suit) {
    if (suit::describe(suit).capacity.large > 0) return {1.0, -1.0};
    return {1.0};
}

TEST(ArmReadyViaTest, IsTheChestPointOfTheRowsOffsetAtTheAimsElevation) {
    for (suit::SuitType const suit : k_suits) {
        for (double const side : sidesOf(suit)) {
            for (double const pitch : {-89.0, -30.0, 0.0, 60.0, 89.0}) {
                for (BodyMotion const& motion : {BodyMotion{}, k_motion}) {
                    double const yaw = 1.9;
                    PlayerState const s = placed(suit, yaw, pitch);
                    WeaponAim const aim = aimOf(s, yaw, pitch);
                    double const e = std::asin(aim.frame.z) * 180.0 / std::numbers::pi;
                    FrameOffsetMm const o =
                        detail::armReadyViaOffset(suitGeometry(suit).arm.ready, e, side);
                    Vec3<Length> const want = restPointOn(
                        suit, torsoSkeletonPose(s, aim.frame, motion), Bone::k_chest, o);
                    EXPECT_LT(distanceMm(armReadyVia(s, aim, side, motion), want), 1e-9)
                        << suit::name(suit) << " side " << side << " pitch " << pitch;
                }
            }
        }
    }
}

// Under a body motion the via moves rigidly with the chest: its offset from the chest's origin,
// read in the chest's axes, is the same with and without the motion.
TEST(ArmReadyViaTest, RidesOnTheChestUnderAMotion) {
    for (suit::SuitType const suit : k_suits) {
        double const yaw = -0.6;
        PlayerState const s = placed(suit, yaw, 20.0);
        WeaponAim const aim = aimOf(s, yaw, 20.0);
        BoneFrame const rest =
            torsoSkeletonPose(s, aim.frame, {}).bones[toUnderlying(Bone::k_chest)];
        BoneFrame const moved =
            torsoSkeletonPose(s, aim.frame, k_motion).bones[toUnderlying(Bone::k_chest)];
        Vec3<Length> const a = armReadyVia(s, aim, 1.0) - rest.origin;
        Vec3<Length> const b = armReadyVia(s, aim, 1.0, k_motion) - moved.origin;
        EXPECT_NEAR(lengthMm(dot(a, rest.right)), lengthMm(dot(b, moved.right)), 1e-9);
        EXPECT_NEAR(lengthMm(dot(a, rest.forward)), lengthMm(dot(b, moved.forward)), 1e-9);
        EXPECT_NEAR(lengthMm(dot(a, rest.up)), lengthMm(dot(b, moved.up)), 1e-9);
        EXPECT_GT(distanceMm(armReadyVia(s, aim, 1.0), armReadyVia(s, aim, 1.0, k_motion)), 1.0);
    }
}

// --- armReadyPose: armReadySolve of its documented inputs ---

// `s` with `w` on `side`: the arm slot (+1; the grapple as the arm item) or the first numbered
// slot the large carrier takes (-1; a medium gun fills the slot before it). Returns that slot.
InventorySlot equip(PlayerState& s, WeaponType w, double side) {
    s.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = WeaponType::k_melee;
    if (side > 0.0) {
        if (w == WeaponType::k_grapple) {
            s.live.arm.item = ArmItem::k_grapple;
        } else {
            s.live.arm.item = ArmItem::k_weapon;
            s.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = w;
        }
        return InventorySlot::k_arm;
    }
    InventorySlot slot = InventorySlot::k_weapon_1;
    if (weapon::category(w) == Category::k_medium) {
        s.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] = w;
        slot = InventorySlot::k_weapon_2;
    }
    s.spawn.loadout.weapons[static_cast<std::size_t>(slot)] = w;
    return slot;
}

ArmReadyPose documented(PlayerState const& s, WeaponAim const& aim, double side, WeaponType w,
                        InventorySlot slot, double tau, BodyMotion const& motion) {
    suit::SuitType const suit = s.spawn.suit_type;
    SuitGeometry const& g = suitGeometry(suit);
    BoneFrame const q = torsoSkeletonPose(s, aim.frame, motion).bones[toUnderlying(Bone::k_chest)];
    Vec3<Length> const root = weaponArmRoot(s, aim.frame, side, motion);
    Length const l = detail::weaponArmSegmentLengths(suit)[0];
    std::array<Length, 2> const lengths{l, l};
    std::array<Vec3<Length>, 4> const fk = armForward(
        root, q, armKeyframeDirections(ArmKeyframe::k_weapon_idle, suit, side), lengths, 2);
    WeaponBoxPose const b0 = hangingWeaponPose(s, aim.frame, side, w, motion);
    WeaponPart const rail = *weaponRail(w, side > 0.0 ? Category::k_arm : Category::k_large);
    Vec3<Length> const hh = weaponFrameVec(
        w == WeaponType::k_grapple ? k_grapple_launcher_half_extents : weaponFoldedHalfExtents(w));
    Length const g0 = railHangSlide(rail, hh, g.arm.hang.rear_drop);
    WeaponBoxPose const b1 =
        w == WeaponType::k_grapple
            ? detail::heldGunBox(
                  heldGunMuzzleAnchor(s, aim.frame, WeaponType::k_grapple, HoldClass::k_arm),
                  WeaponType::k_grapple)
            : firingWeaponPose(s, aim, slot);
    Length const g1 = MilliMeterF64{railGripSlide(rail)};
    Vec3<double> const hv =
        railArmFireHint(q, side > 0.0 ? g.arm.ready.via_hint : g.arm.ready.large_via_hint, side);
    Vec3<double> const h1 = railArmHoldHint(s, aim.frame, side, root, q);
    return armReadySolve(q, root, l, {fk[0], fk[1], fk[2]}, b0, g0, b1, g1, rail,
                         armReadyVia(s, aim, side, motion), hv, h1, tau);
}

// Every suit, side, a gun per carrier kind, pitches across the range and a yaw off the axes.
TEST(ArmReadyPoseTest, IsArmReadySolveOfItsDocumentedInputs) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        for (double const side : sidesOf(suit)) {
            std::vector<WeaponType> const guns =
                side > 0.0
                    ? std::vector<WeaponType>{WeaponType::k_railgun, WeaponType::k_chaingun_s,
                                              WeaponType::k_grapple}
                    : std::vector<WeaponType>{WeaponType::k_chaingun_l, WeaponType::k_chaingun_m};
            for (WeaponType const w : guns) {
                for (double const pitch : {-89.0, -20.0, 0.0, 45.0, 89.0}) {
                    for (double const tau : {0.0, 0.3, 0.5, 0.8, 1.0}) {
                        for (BodyMotion const& motion : {BodyMotion{}, k_motion}) {
                            double const yaw = 2.4;
                            PlayerState s = placed(suit, yaw, pitch);
                            InventorySlot const slot = equip(s, w, side);
                            WeaponAim const aim = aimOf(s, yaw, pitch);
                            std::string const what =
                                std::string(suit::name(suit)) + " " + std::string(weapon::name(w)) +
                                " side " + std::to_string(side) + " pitch " +
                                std::to_string(pitch) + " tau " + std::to_string(tau);
                            expectNear(armReadyPose(s, aim, side, w, tau, motion),
                                       documented(s, aim, side, w, slot, tau, motion), 1e-9, what);
                            ++checked;
                        }
                    }
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// With a body motion the hang end rides on the chest (the hanging pose under that motion) and the
// drawn end is the same gun for every motion.
TEST(ArmReadyPoseTest, UnderAMotionTheHangFollowsTheChestAndTheDrawnGunStays) {
    for (suit::SuitType const suit : k_suits) {
        for (double const side : sidesOf(suit)) {
            WeaponType const w = side > 0.0 ? WeaponType::k_railgun : WeaponType::k_chaingun_l;
            double const yaw = 0.4;
            PlayerState s = placed(suit, yaw, 10.0);
            equip(s, w, side);
            WeaponAim const aim = aimOf(s, yaw, 10.0);
            std::string const what =
                std::string(suit::name(suit)) + " side " + std::to_string(side);
            ArmReadyPose const hang = armReadyPose(s, aim, side, w, 0.0, k_motion);
            WeaponBoxPose const hanging = hangingWeaponPose(s, aim.frame, side, w, k_motion);
            EXPECT_LT(distanceMm(hang.gun.center, hanging.center), 1e-9) << what;
            EXPECT_LT(magnitude(hang.gun.forward - hanging.forward), 1e-12) << what;
            EXPECT_LT(magnitude(hang.gun.up - hanging.up), 1e-12) << what;
            EXPECT_GT(distanceMm(hang.gun.center, armReadyPose(s, aim, side, w, 0.0).gun.center),
                      1.0)
                << what;
            WeaponBoxPose const drawn = armReadyPose(s, aim, side, w, 1.0).gun;
            WeaponBoxPose const drawn_moved = armReadyPose(s, aim, side, w, 1.0, k_motion).gun;
            expectSameBits(drawn, drawn_moved, what + " drawn");
        }
    }
}

// At tau 0 the result is the hang whatever the slots hold: the held pose is not evaluated.
TEST(ArmReadyPoseTest, AtZeroItIsTheHangWhateverTheSlotsHold) {
    for (suit::SuitType const suit : k_suits) {
        double const yaw = 1.0;
        PlayerState s = placed(suit, yaw, -40.0);
        WeaponAim const aim = aimOf(s, yaw, -40.0);
        ArmReadyPose const p = armReadyPose(s, aim, 1.0, WeaponType::k_railgun, 0.0);
        WeaponBoxPose const hanging = hangingWeaponPose(s, aim.frame, 1.0, WeaponType::k_railgun);
        EXPECT_LT(distanceMm(p.gun.center, hanging.center), 1e-9) << suit::name(suit);
        EXPECT_LT(magnitude(p.gun.forward - hanging.forward), 1e-12) << suit::name(suit);
    }
}

// --- the pitch turns forward over the top; the remainder is a roll in the hang's frame ---

double thetaDeg(Vec3<double> const& held_forward, BoneFrame const& chest) {
    double t = std::atan2(dot(held_forward, chest.forward), dot(held_forward, chest.up)) * 180.0 /
               std::numbers::pi;
    if (t <= -90.0) t += 360.0;
    return t;
}

// theta in (-90, 270]: a held barrel pitched from the hang by any angle in that range (including
// past straight down and on toward the back) is reached by pitching exactly that much, eased.
TEST(ArmReadySolveTest, ThePitchIsTakenInMinus90To270Degrees) {
    for (double const pitch_deg : {-80.0, 182.0, 200.0, 260.0, 270.0}) {
        Fixture const f(pitch_deg);
        EXPECT_NEAR(thetaDeg(f.held.forward, f.chest), pitch_deg, 1e-9);
        Vec3<double> const axis = f.chest.right * -1.0;
        for (double const tau : {0.25, 0.5, 0.75}) {
            double const phi = pitch_deg * std::numbers::pi / 180.0 * armReadyEase(tau);
            WeaponBoxPose const gun = f.at(tau).gun;
            EXPECT_LT(magnitude(gun.forward - rotated(f.hang_box.forward, axis, phi)), 1e-9)
                << pitch_deg << " " << tau;
            EXPECT_LT(magnitude(gun.up - rotated(f.hang_box.up, axis, phi)), 1e-9)
                << pitch_deg << " " << tau;
        }
    }
}

// A held barrel leaning two degrees backward past straight down (plain atan2 about -178) turns
// forward over the top: half way it points forward, not back over the head.
TEST(ArmReadySolveTest, AHeldGunLeaningBackPastStraightDownTurnsForwardOverTheTop) {
    Fixture const f(182.0);
    WeaponBoxPose const mid = f.at(0.5).gun;
    EXPECT_GT(dot(mid.forward, f.chest.forward), 0.99);
}

// Continuous across the old crossover: sweeping the held pitch from 170 to 195 degrees (through
// straight down) moves the half-way barrel by at most about the eased half of each step.
TEST(ArmReadySolveTest, IsContinuousInTheHeldPitchAcrossStraightDown) {
    WeaponBoxPose previous = Fixture(170.0).at(0.5).gun;
    for (int k = 1; k <= 50; ++k) {
        double const pitch = 170.0 + (0.5 * k);
        WeaponBoxPose const gun = Fixture(pitch).at(0.5).gun;
        double const turn = std::acos(std::clamp(dot(previous.forward, gun.forward), -1.0, 1.0)) *
                            180.0 / std::numbers::pi;
        EXPECT_LT(turn, 1.0) << pitch;
        previous = gun;
    }
}

// A held gun pitched by `pitch_deg` from the hang and then rolled by `roll_deg` about its own
// barrel: the remainder is a pure roll.
Fixture rolledFixture(double pitch_deg, double roll_deg) {
    Fixture f(pitch_deg);
    double const r = roll_deg * std::numbers::pi / 180.0;
    f.held.right = rotated(f.held.right, f.held.forward, r);
    f.held.up = rotated(f.held.up, f.held.forward, r);
    return f;
}

// Mid-ready the barrel stays in the plane of the hang barrel and the held barrel (the chest's
// up-forward plane here): it is exactly the eased pitch of the hang barrel, the roll only turning
// the gun about it; no sideways swing.
TEST(ArmReadySolveTest, APureRollRemainderKeepsTheBarrelInThePitchPlane) {
    for (double const pitch_deg : {90.0, 150.0, 182.0}) {
        for (double const roll_deg : {30.0, -75.0, 170.0}) {
            Fixture const f = rolledFixture(pitch_deg, roll_deg);
            Vec3<double> const axis = f.chest.right * -1.0;
            for (double const tau : {0.2, 0.5, 0.8}) {
                double const phi = pitch_deg * std::numbers::pi / 180.0 * armReadyEase(tau);
                WeaponBoxPose const gun = f.at(tau).gun;
                std::string const what = std::to_string(pitch_deg) + " roll " +
                                         std::to_string(roll_deg) + " tau " + std::to_string(tau);
                EXPECT_NEAR(dot(gun.forward, f.chest.right), 0.0, 1e-9) << what;
                EXPECT_LT(magnitude(gun.forward - rotated(f.hang_box.forward, axis, phi)), 1e-9)
                    << what;
                expectOrthonormal(gun, what);
            }
        }
    }
}

TEST(ArmReadySolveTest, WithARemainderTauOneIsStillExactlyTheHeldPose) {
    for (double const pitch_deg : {90.0, 182.0, -60.0}) {
        Fixture f = rolledFixture(pitch_deg, 40.0);
        Vec3<double> const yaw{0.0, 0.0, 1.0};
        f.held.forward = rotated(f.held.forward, yaw, 0.3);
        f.held.right = rotated(f.held.right, yaw, 0.3);
        f.held.up = rotated(f.held.up, yaw, 0.3);
        expectSameBits(f.at(1.0).gun, f.held, "pitch " + std::to_string(pitch_deg));
    }
}

// Runtime: at a steep downward aim every suit's arm gun turns forward over the top (half way it
// points along the heading), and the half-way barrel moves continuously with the aim from -89 to
// -80 degrees (the old crossover near -87).
TEST(ArmReadyPoseTest, AtASteepDownAimTheGunTurnsForwardOverTheTopContinuously) {
    for (suit::SuitType const suit : k_suits) {
        double const yaw = 0.8;
        std::optional<Vec3<double>> previous;
        for (int k = 0; k <= 36; ++k) {
            double const pitch = -89.0 + (0.25 * k);
            PlayerState s = placed(suit, yaw, pitch);
            equip(s, WeaponType::k_railgun, 1.0);
            WeaponAim const aim = aimOf(s, yaw, pitch);
            BoneFrame const chest =
                torsoSkeletonPose(s, aim.frame, {}).bones[toUnderlying(Bone::k_chest)];
            Vec3<double> const f =
                armReadyPose(s, aim, 1.0, WeaponType::k_railgun, 0.5).gun.forward;
            std::string const what =
                std::string(suit::name(suit)) + " pitch " + std::to_string(pitch);
            EXPECT_GT(dot(f, chest.forward), 0.5) << what;
            if (previous.has_value()) {
                double const turn =
                    std::acos(std::clamp(dot(*previous, f), -1.0, 1.0)) * 180.0 / std::numbers::pi;
                EXPECT_LT(turn, 2.0) << what;
            }
            previous = f;
        }
    }
}

// --- wiring (A6): the posed arms and boxes are the documented armReadyPose call ---

constexpr TickPoint k_now = tickFromNanos(5'000'000'000);

TEST(ArmReadyWiringTest, TheGrappleLauncherAtAMidWeightIsTheReadyPoseAtThatWeight) {
    for (suit::SuitType const suit : k_suits) {
        double const yaw = 1.3;
        PlayerState s = placed(suit, yaw, 25.0);
        equip(s, WeaponType::k_grapple, 1.0);
        s.live.arm.charge_ns = armSpinupNs(ArmItem::k_grapple) / 2;
        double const w = grappleReadyWeight(s);
        ASSERT_GT(w, 0.0);
        ASSERT_LT(w, 1.0);
        WeaponAim const aim = aimOf(s, yaw, 25.0);
        ArmReadyPose const want = armReadyPose(s, aim, 1.0, WeaponType::k_grapple, w);
        expectSameBits(armWeaponBoxPose(s, aim, k_now), want.gun, suit::name(suit).data());
        ArmPose const arm = armPose(s, aim, k_now, {});
        ASSERT_EQ(arm.segment_count, 2u);
        for (std::size_t j = 0; j < 3; ++j) {
            EXPECT_LT(distanceMm(arm.joint[j], want.joint[j]), 1e-9) << suit::name(suit);
        }
    }
}

TEST(ArmReadyWiringTest, TheJustLeftArmSlotsArmIsTheReadyPoseAtOneMinusTheStow) {
    for (suit::SuitType const suit : k_suits) {
        double const yaw = -2.0;
        PlayerState s = placed(suit, yaw, -30.0);
        equip(s, WeaponType::k_railgun, 1.0);
        AgentPresentation presentation;
        presentation.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_arm);
        s.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
        s.live.slots.switched_at = k_now - k_robot_arm_draw_duration / 3;
        double const tau = 1.0 - slotStowProgress(s, presentation, k_now);
        ASSERT_GT(tau, 0.0);
        ASSERT_LT(tau, 1.0);
        WeaponAim const aim = aimOf(s, yaw, -30.0);
        ArmReadyPose const want = armReadyPose(s, aim, 1.0, WeaponType::k_railgun, tau);
        ArmPose const arm = armPose(s, aim, k_now, {}, {}, presentation);
        ASSERT_EQ(arm.segment_count, 2u);
        for (std::size_t j = 0; j < 3; ++j) {
            EXPECT_LT(distanceMm(arm.joint[j], want.joint[j]), 1e-9) << suit::name(suit);
        }
    }
}

TEST(ArmReadyWiringTest, TheJustLeftLargeSlotsArmIsTheReadyPoseAtOneMinusTheStow) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    for (WeaponType const w : {WeaponType::k_chaingun_l, WeaponType::k_chaingun_m}) {
        double const yaw = 0.2;
        PlayerState s = placed(suit, yaw, 40.0);
        InventorySlot const slot = equip(s, w, -1.0);
        AgentPresentation presentation;
        presentation.previous_slot = static_cast<std::uint8_t>(slot);
        s.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
        s.live.slots.switched_at = k_now - k_robot_arm_draw_duration / 4;
        double const tau = 1.0 - slotStowProgress(s, presentation, k_now);
        ASSERT_GT(tau, 0.0);
        ASSERT_LT(tau, 1.0);
        WeaponAim const aim = aimOf(s, yaw, 40.0);
        ArmReadyPose const want = armReadyPose(s, aim, -1.0, w, tau);
        CarrierArmPoses const poses = carrierArmPoses(s, aim, k_now, {}, presentation);
        bool found = false;
        for (std::size_t a = 0; a < poses.count; ++a) {
            if (poses.arms[a].carrier != Category::k_large) continue;
            found = true;
            for (std::size_t j = 0; j < 3; ++j) {
                EXPECT_LT(distanceMm(poses.arms[a].joint[j], want.joint[j]), 1e-9)
                    << weapon::name(w);
            }
        }
        EXPECT_TRUE(found) << weapon::name(w);
    }
}

}  // namespace
}  // namespace unbound
