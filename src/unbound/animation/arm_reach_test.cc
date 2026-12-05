/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/arm_reach.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <vector>

#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// detail::flagPullInShare and the flag lean helpers, from their Doxygen in arm_reach.hpp.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);

std::array<suit::SuitType, 3> const k_suits = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                               suit::SuitType::k_heavy};

double deg(double d) { return d * std::numbers::pi_v<double> / 180.0; }

void expectDirectionNear(Vec3<double> const& expected, Vec3<double> const& actual, double tol) {
    EXPECT_NEAR(expected.x, actual.x, tol);
    EXPECT_NEAR(expected.y, actual.y, tol);
    EXPECT_NEAR(expected.z, actual.z, tol);
}

// --- flagPullInShare ---

TEST(FlagPullInShareTest, IsZeroAtAndBeforeTheGrab) {
    EXPECT_EQ(detail::flagPullInShare(k_now, k_now), 0.0);
    EXPECT_EQ(detail::flagPullInShare(k_now - 1 * ns, k_now), 0.0);
    EXPECT_EQ(detail::flagPullInShare(k_now - k_flag_pull_in_ns, k_now), 0.0);
}

TEST(FlagPullInShareTest, IsHalfHalfwayThroughThePullIn) {
    EXPECT_NEAR(detail::flagPullInShare(k_now + k_flag_pull_in_ns / 2, k_now), 0.5, 1e-12);
}

TEST(FlagPullInShareTest, IsBelowOneJustBeforeTheEndAndOneFromTheEndOn) {
    EXPECT_LT(detail::flagPullInShare(k_now + k_flag_pull_in_ns - 1 * ns, k_now), 1.0);
    EXPECT_EQ(detail::flagPullInShare(k_now + k_flag_pull_in_ns, k_now), 1.0);
    EXPECT_EQ(detail::flagPullInShare(k_now + k_flag_pull_in_ns * 3, k_now), 1.0);
}

// --- the flag lean: flagLeanHead, flagLeanBlockedArc, flagLeanLimit ---

using detail::LeanArc;
using detail::LeanBand;
using detail::LeanEllipsoid;

constexpr double k_pi = std::numbers::pi_v<double>;

Vec3<double> mmOf(Vec3<Length> const& p) {
    return {p.x.numerical_value_in(mm), p.y.numerical_value_in(mm), p.z.numerical_value_in(mm)};
}

WeaponAim weaponAim(PlayerState const& state, Vec3<double> const& aim) {
    return WeaponAim{aim, eyePoint(state) + aim * k_view_aim_distance_mm};
}

// armPose's flag-lean inputs for one suit and aim pitch on the bodyMotionTarget torso: the torso
// and the head ellipsoid.
struct LeanCase {
    PlayerState state;
    SkeletonPose torso;
    LeanEllipsoid head;
};

LeanCase leanCase(suit::SuitType suit, double pitch_deg) {
    PlayerState state;
    state.spawn.suit_type = suit;
    Vec3<double> const aim = aimDirFromYawPitch(0.0, deg(pitch_deg));
    SkeletonPose const torso =
        torsoSkeletonPose(state, aim, bodyMotionTarget(state, weaponAim(state, aim)));
    return LeanCase{state, torso, detail::flagLeanHead(state, torso)};
}

TEST(FlagLeanHeadTest, TheAxesAreTheHeadBonesAndShrunkByTheGrowthItIsTheDrawnHelmet) {
    for (suit::SuitType const suit : k_suits) {
        for (double const pitch : {-80.0, 45.0}) {
            LeanCase const c = leanCase(suit, pitch);
            SCOPED_TRACE(::testing::Message() << static_cast<int>(suit) << " pitch " << pitch);
            BoneFrame const& head = c.torso.bones[toUnderlying(Bone::k_head)];
            expectDirectionNear(head.right, c.head.axes[0], 1e-12);
            expectDirectionNear(head.forward, c.head.axes[1], 1e-12);
            expectDirectionNear(head.up, c.head.axes[2], 1e-12);
            double const growth = suitGeometry(suit).arm.segment_radius.numerical_value_in(mm) +
                                  k_flag_reach_head_margin_mm.numerical_value_in(mm);
            BodyPartPoses const body = bodyPartPosesOn(c.state, c.torso, BodyLayer::k_drawn);
            BodyPartPose const* helmet = nullptr;
            for (std::size_t k = 0; k < body.count; ++k) {
                if (body.parts[k].kind == BodyPartKind::k_head) helmet = &body.parts[k];
            }
            ASSERT_NE(helmet, nullptr);
            for (std::size_t i = 0; i < 3; ++i) {
                for (double const sign : {-1.0, 1.0}) {
                    Vec3<Length> const vertex =
                        c.head.centre +
                        c.head.axes[i] * ((sign * (c.head.semi_axes_mm[i] - growth)) * mm);
                    EXPECT_NEAR(
                        posedBodyPartOutsideMm(c.state, BodyLayer::k_drawn, *helmet, vertex), 0.0,
                        1e-6)
                        << "axis " << i << " sign " << sign;
                }
            }
        }
    }
}

// A (100, 150, 200) mm ellipsoid at a generic orientation, and a generic orthonormal (v, w).
struct ArcScene {
    LeanEllipsoid e;
    Vec3<double> v;
    Vec3<double> w;
};

ArcScene arcScene() {
    Vec3<double> const a0 = normalized(Vec3<double>{0.3, -0.5, 0.8});
    Vec3<double> const a1 = normalized(cross(a0, Vec3<double>{0.7, 0.2, 0.1}));
    Vec3<double> const a2 = cross(a0, a1);
    Vec3<double> const v = normalized(Vec3<double>{-0.4, 0.9, 0.2});
    Vec3<double> const w = normalized(cross(v, Vec3<double>{0.1, 0.3, -0.9}));
    return ArcScene{
        LeanEllipsoid{
            detail::armMmToLength({120.0, -40.0, 900.0}), {a0, a1, a2}, {100.0, 150.0, 200.0}},
        v, w};
}

// An independent ray/ellipsoid test: in the unit-sphere coordinates of `e`, the ray's quadratic
// has a real root at a positive ray parameter.
bool rayMeets(LeanEllipsoid const& e, Vec3<Length> const& from, Vec3<double> const& dir) {
    Vec3<double> const rel = mmOf(from - e.centre);
    double pp = 0.0;
    double pd = 0.0;
    double dd = 0.0;
    for (std::size_t i = 0; i < 3; ++i) {
        double const p = dot(rel, e.axes[i]) / e.semi_axes_mm[i];
        double const d = dot(dir, e.axes[i]) / e.semi_axes_mm[i];
        pp += p * p;
        pd += p * d;
        dd += d * d;
    }
    double const disc = pd * pd - dd * (pp - 1.0);
    if (disc < 0.0) return false;
    return (-pd + std::sqrt(disc)) / dd > 0.0;
}

void expectArcMatchesRays(ArcScene const& s, Vec3<Length> const& from) {
    std::optional<LeanArc> const arc = detail::flagLeanBlockedArc(s.e, from, s.v, s.w);
    if (arc) {
        EXPECT_LE(arc->lo, arc->hi);
        EXPECT_GE(arc->lo, -k_pi / 2);
        EXPECT_LE(arc->hi, k_pi / 2);
    }
    int checked = 0;
    for (int k = 1; k <= 2000; ++k) {
        double const x = -k_pi / 2 + k_pi * k / 2001.0;
        if (arc && (std::abs(x - arc->lo) < 1e-6 || std::abs(x - arc->hi) < 1e-6)) continue;
        bool const inside = arc && x > arc->lo && x < arc->hi;
        EXPECT_EQ(inside, rayMeets(s.e, from, s.v * std::cos(x) + s.w * std::sin(x))) << "x " << x;
        ++checked;
    }
    EXPECT_GT(checked, 1990);
}

TEST(FlagLeanBlockedArcTest, FromInsideTheEllipsoidEveryAngleIsBlocked) {
    ArcScene const s = arcScene();
    std::optional<LeanArc> const arc =
        detail::flagLeanBlockedArc(s.e, s.e.centre + s.e.axes[2] * (50.0 * mm), s.v, s.w);
    ASSERT_TRUE(arc.has_value());
    EXPECT_DOUBLE_EQ(arc->lo, -k_pi / 2);
    EXPECT_DOUBLE_EQ(arc->hi, k_pi / 2);
}

TEST(FlagLeanBlockedArcTest, AnEllipsoidBehindTheStartBlocksNothing) {
    ArcScene const s = arcScene();
    EXPECT_FALSE(
        detail::flagLeanBlockedArc(s.e, s.e.centre + s.v * (1000.0 * mm), s.v, s.w).has_value());
}

TEST(FlagLeanBlockedArcTest, AnEllipsoidStraightAlongVBlocksAnArcAroundZero) {
    ArcScene const s = arcScene();
    std::optional<LeanArc> const arc =
        detail::flagLeanBlockedArc(s.e, s.e.centre - s.v * (1000.0 * mm), s.v, s.w);
    ASSERT_TRUE(arc.has_value());
    EXPECT_LT(arc->lo, 0.0);
    EXPECT_GT(arc->hi, 0.0);
}

TEST(FlagLeanBlockedArcTest, AnEllipsoidTowardWBlocksAnArcAboveZero) {
    ArcScene const s = arcScene();
    std::optional<LeanArc> const arc = detail::flagLeanBlockedArc(
        s.e, s.e.centre - s.v * (500.0 * mm) - s.w * (1000.0 * mm), s.v, s.w);
    ASSERT_TRUE(arc.has_value());
    EXPECT_GT(arc->lo, 0.0);
}

TEST(FlagLeanBlockedArcTest, APlaneMissingTheEllipsoidBlocksNothing) {
    ArcScene const s = arcScene();
    Vec3<double> const normal = cross(s.v, s.w);
    EXPECT_FALSE(
        detail::flagLeanBlockedArc(s.e, s.e.centre + normal * (1000.0 * mm), s.v, s.w).has_value());
}

TEST(FlagLeanBlockedArcTest, AnAngleIsInsideTheArcExactlyWhenItsRayMeetsTheEllipsoid) {
    ArcScene const s = arcScene();
    Vec3<double> const n = cross(s.v, s.w);
    std::array<Vec3<Length>, 8> const starts = {
        s.e.centre + s.e.axes[2] * (50.0 * mm),
        s.e.centre + s.v * (1000.0 * mm),
        s.e.centre - s.v * (1000.0 * mm),
        s.e.centre - s.v * (500.0 * mm) - s.w * (1000.0 * mm),
        s.e.centre + n * (1000.0 * mm),
        s.e.centre - s.v * (300.0 * mm) + s.w * (400.0 * mm) + n * (120.0 * mm),
        s.e.centre + s.v * (50.0 * mm) - s.w * (600.0 * mm) - n * (80.0 * mm),
        s.e.centre - s.v * (180.0 * mm) + s.w * (10.0 * mm) + n * (30.0 * mm)};
    for (std::size_t i = 0; i < starts.size(); ++i) {
        SCOPED_TRACE(i);
        expectArcMatchesRays(s, starts[i]);
    }
}

TEST(FlagLeanLimitTest, NoArcGivesTheWantedLean) {
    EXPECT_EQ(detail::flagLeanLimit(0.4, std::nullopt), 0.4);
}

TEST(FlagLeanLimitTest, AnArcAtOrBelowZeroGivesTheWantedLean) {
    EXPECT_EQ(detail::flagLeanLimit(0.4, LeanArc{-0.5, -0.1}), 0.4);
    EXPECT_EQ(detail::flagLeanLimit(0.4, LeanArc{-0.5, 0.0}), 0.4);
}

TEST(FlagLeanLimitTest, AnArcAtOrBeyondTheWantedLeanGivesTheWantedLean) {
    EXPECT_EQ(detail::flagLeanLimit(0.4, LeanArc{0.5, 0.9}), 0.4);
    EXPECT_EQ(detail::flagLeanLimit(0.4, LeanArc{0.4, 0.9}), 0.4);
}

TEST(FlagLeanLimitTest, AnArcStartingInsideTheLeanStopsItAtTheArcStart) {
    EXPECT_EQ(detail::flagLeanLimit(0.4, LeanArc{0.1, 0.9}), 0.1);
    EXPECT_EQ(detail::flagLeanLimit(0.4, LeanArc{0.1, 0.2}), 0.1);
}

TEST(FlagLeanLimitTest, AnArcAcrossZeroStopsTheLeanAtZero) {
    EXPECT_EQ(detail::flagLeanLimit(0.4, LeanArc{-0.2, 0.1}), 0.0);
    EXPECT_EQ(detail::flagLeanLimit(0.4, LeanArc{0.0, 0.1}), 0.0);
}

TEST(FlagLeanLimitTest, AZeroLeanStaysZeroForEveryArc) {
    std::array<std::optional<LeanArc>, 5> const arcs = {std::nullopt, LeanArc{-0.5, -0.1},
                                                        LeanArc{-0.2, 0.1}, LeanArc{0.1, 0.9},
                                                        LeanArc{-k_pi / 2, k_pi / 2}};
    for (std::optional<LeanArc> const& arc : arcs) EXPECT_EQ(detail::flagLeanLimit(0.0, arc), 0.0);
}

// --- flagLeanFitted ---

// The smallest |p0 + tau q|^2 over tau of the line through `from` along `along`, in the unit-sphere
// coordinates of `e`.
double lineMinNormSq(LeanEllipsoid const& e, Vec3<Length> const& from, Vec3<double> const& along) {
    Vec3<double> const rel = mmOf(from - e.centre);
    double pp = 0.0;
    double pq = 0.0;
    double qq = 0.0;
    for (std::size_t i = 0; i < 3; ++i) {
        double const p = dot(rel, e.axes[i]) / e.semi_axes_mm[i];
        double const q = dot(along, e.axes[i]) / e.semi_axes_mm[i];
        pp += p * p;
        pq += p * q;
        qq += q * q;
    }
    return pp - pq * pq / qq;
}

void expectSameFrame(LeanEllipsoid const& expected, LeanEllipsoid const& actual) {
    EXPECT_QUANTITY_EQ(expected.centre.x, actual.centre.x);
    EXPECT_QUANTITY_EQ(expected.centre.y, actual.centre.y);
    EXPECT_QUANTITY_EQ(expected.centre.z, actual.centre.z);
    for (std::size_t i = 0; i < 3; ++i) expectDirectionNear(expected.axes[i], actual.axes[i], 0.0);
}

TEST(FlagLeanFittedTest, ALineMissingTheHeadLeavesItUnchanged) {
    ArcScene const s = arcScene();
    Vec3<Length> const from = s.e.centre + s.e.axes[0] * (500.0 * mm);
    ASSERT_GE(lineMinNormSq(s.e, from, s.e.axes[1]), 1.0);
    LeanEllipsoid const fitted = detail::flagLeanFitted(s.e, from, s.e.axes[1]);
    expectSameFrame(s.e, fitted);
    for (std::size_t i = 0; i < 3; ++i) EXPECT_EQ(s.e.semi_axes_mm[i], fitted.semi_axes_mm[i]);
}

TEST(FlagLeanFittedTest, ALineThroughTheCentreShrinksTheHeadToNothing) {
    ArcScene const s = arcScene();
    Vec3<Length> const from = s.e.centre - s.v * (1000.0 * mm);
    LeanEllipsoid const fitted = detail::flagLeanFitted(s.e, from, s.v);
    expectSameFrame(s.e, fitted);
    for (std::size_t i = 0; i < 3; ++i) EXPECT_NEAR(fitted.semi_axes_mm[i], 0.0, 1e-6);
}

TEST(FlagLeanFittedTest, ALineCuttingTheHeadEndsJustOutsideIt) {
    ArcScene const s = arcScene();
    std::array<Vec3<Length>, 3> const starts = {
        s.e.centre - s.v * (1000.0 * mm) + s.w * (40.0 * mm),
        s.e.centre + s.e.axes[2] * (50.0 * mm),
        s.e.centre - s.v * (300.0 * mm) - s.w * (90.0 * mm)};
    for (std::size_t k = 0; k < starts.size(); ++k) {
        SCOPED_TRACE(k);
        double const g = lineMinNormSq(s.e, starts[k], s.v);
        ASSERT_GT(g, 0.0);
        ASSERT_LT(g, 1.0);
        LeanEllipsoid const fitted = detail::flagLeanFitted(s.e, starts[k], s.v);
        expectSameFrame(s.e, fitted);
        double const after = lineMinNormSq(fitted, starts[k], s.v);
        EXPECT_GE(after, 1.0 - 1e-6);
        // Shrunk by (1 - 1e-9) past tangency, the line sits a hair outside: 1 + about 2e-9.
        EXPECT_LE(after, 1.0 + 1e-6);
    }
}

// --- flagLeanBand ---

// A chest frame with forward +y, right +x and up +z.
BoneFrame worldChest() {
    return BoneFrame{Vec3<Length>{}, {1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, {0.0, 0.0, 1.0}};
}

LeanEllipsoid sphereAt(Vec3<double> const& centre_mm, double radius_mm) {
    return LeanEllipsoid{detail::armMmToLength(centre_mm),
                         {Vec3<double>{1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, {0.0, 0.0, 1.0}},
                         {radius_mm, radius_mm, radius_mm}};
}

// An ellipsoid of the arc scene's orientation and size, off the mid-plane in front of the origin.
LeanEllipsoid tiltedHead() {
    LeanEllipsoid e = arcScene().e;
    e.centre = detail::armMmToLength({140.0, 600.0, 250.0});
    return e;
}

// Whether the vertical plane through `root` at azimuth `phi` meets `head`: `(n.d)^2 <= n^T S n`.
bool planeMeets(LeanEllipsoid const& head, Vec3<Length> const& root, BoneFrame const& chest,
                double phi) {
    Vec3<double> const n = chest.forward * -std::sin(phi) + chest.right * std::cos(phi);
    double const nd = dot(n, mmOf(head.centre - root));
    double nsn = 0.0;
    for (std::size_t i = 0; i < 3; ++i) {
        double const a = dot(n, head.axes[i]) * head.semi_axes_mm[i];
        nsn += a * a;
    }
    return nd * nd <= nsn;
}

TEST(FlagLeanBandTest, ASphereStraightAheadGivesASymmetricBandOfItsAngularRadius) {
    LeanBand const band =
        detail::flagLeanBand(sphereAt({0.0, 800.0, 0.0}, 200.0), Vec3<Length>{}, worldChest());
    EXPECT_EQ(band.centre, 0.0);
    EXPECT_NEAR(band.lo, -band.hi, 1e-12);
    EXPECT_NEAR(band.hi, std::asin(200.0 / 800.0), 1e-9);
}

TEST(FlagLeanBandTest, ARootInsideTheShadowGivesAHalfTurn) {
    LeanBand const band =
        detail::flagLeanBand(sphereAt({30.0, 20.0, 500.0}, 200.0), Vec3<Length>{}, worldChest());
    EXPECT_NEAR(band.hi - band.lo, k_pi, 1e-12);
    EXPECT_LE(band.lo, band.centre);
    EXPECT_GE(band.hi, band.centre);
}

TEST(FlagLeanBandTest, JustInsideEachEdgeThePlaneMeetsTheHeadAndJustOutsideItMisses) {
    LeanEllipsoid const head = tiltedHead();
    BoneFrame const chest = worldChest();
    for (Vec3<double> const& root_mm : {Vec3<double>{0.0, 0.0, 0.0}, Vec3<double>{-90.0, 50.0, 0.0},
                                        Vec3<double>{200.0, -300.0, 400.0}}) {
        Vec3<Length> const root = detail::armMmToLength(root_mm);
        LeanBand const band = detail::flagLeanBand(head, root, chest);
        SCOPED_TRACE(::testing::Message() << root_mm.x << " " << root_mm.y);
        EXPECT_LE(band.lo, band.centre);
        EXPECT_LE(band.centre, band.hi);
        EXPECT_TRUE(planeMeets(head, root, chest, band.lo + 1e-3));
        EXPECT_TRUE(planeMeets(head, root, chest, band.hi - 1e-3));
        EXPECT_FALSE(planeMeets(head, root, chest, band.lo - 1e-3));
        EXPECT_FALSE(planeMeets(head, root, chest, band.hi + 1e-3));
    }
}

LeanEllipsoid mirrored(LeanEllipsoid e) {
    e.centre.x = -e.centre.x;
    for (Vec3<double>& a : e.axes) a.x = -a.x;
    return e;
}

TEST(FlagLeanBandTest, AMirroredHeadAndRootGiveTheMirroredBand) {
    LeanEllipsoid const head = tiltedHead();
    Vec3<Length> const root = detail::armMmToLength({-90.0, 50.0, 30.0});
    Vec3<Length> mirror_root = root;
    mirror_root.x = -mirror_root.x;
    LeanBand const band = detail::flagLeanBand(head, root, worldChest());
    LeanBand const other = detail::flagLeanBand(mirrored(head), mirror_root, worldChest());
    EXPECT_NEAR(other.centre, -band.centre, 1e-9);
    EXPECT_NEAR(other.lo, -band.hi, 1e-9);
    EXPECT_NEAR(other.hi, -band.lo, 1e-9);
}

// --- flagReachSweep ---

Vec3<double> rot(Vec3<double> const& v, Vec3<double> const& w, double x) {
    return v * std::cos(x) + w * std::sin(x);
}

// A sweep plane: `v`, and `t` at `theta` from it toward `w`.
struct SweepScene {
    Vec3<double> v;
    Vec3<double> w;
    Vec3<double> t;
};

SweepScene sweepScene(double theta) {
    ArcScene const s = arcScene();
    return SweepScene{s.v, s.w, rot(s.v, s.w, theta)};
}

void expectUnit(Vec3<double> const& d) { EXPECT_NEAR(dot(d, d), 1.0, 1e-12); }

TEST(FlagReachSweepTest, ShareZeroEqualOrOppositeDirectionsGiveV) {
    SweepScene const s = sweepScene(deg(70.0));
    LeanEllipsoid const head = sphereAt({0.0, 0.0, 100000.0}, 10.0);
    Vec3<Length> const from{};
    expectDirectionNear(s.v, detail::flagReachSweep(head, from, s.v, s.t, 0.0), 1e-12);
    expectDirectionNear(s.v, detail::flagReachSweep(head, from, s.v, s.v, 0.7), 1e-12);
    expectDirectionNear(s.v, detail::flagReachSweep(head, from, s.v, s.v * -1.0, 0.7), 1e-12);
}

TEST(FlagReachSweepTest, AHeadFarOffTheArcLetsTheSweepTurnByTheShare) {
    double const theta = deg(70.0);
    SweepScene const s = sweepScene(theta);
    LeanEllipsoid const head =
        sphereAt(mmOf(Vec3<Length>{} + cross(s.v, s.w) * (5000.0 * mm)), 100.0);
    Vec3<double> const half = detail::flagReachSweep(head, Vec3<Length>{}, s.v, s.t, 0.5);
    expectDirectionNear(rot(s.v, s.w, 0.5 * theta), half, 1e-9);
    expectUnit(half);
    Vec3<double> const full = detail::flagReachSweep(head, Vec3<Length>{}, s.v, s.t, 1.0);
    expectDirectionNear(s.t, full, 1e-9);
    expectUnit(full);
}

TEST(FlagReachSweepTest, FromInsideTheHeadTheSweepStaysOnV) {
    SweepScene const s = sweepScene(deg(70.0));
    LeanEllipsoid const head = sphereAt({0.0, 0.0, 0.0}, 100.0);
    expectDirectionNear(s.v, detail::flagReachSweep(head, Vec3<Length>{}, s.v, s.t, 1.0), 1e-12);
}

TEST(FlagReachSweepTest, AHeadInTheMiddleOfTheArcStopsTheSweepWhereItsRayTouches) {
    double const theta = deg(80.0);
    SweepScene const s = sweepScene(theta);
    LeanEllipsoid const head = sphereAt(mmOf(rot(s.v, s.w, theta / 2) * (800.0 * mm)), 150.0);
    Vec3<double> const r = detail::flagReachSweep(head, Vec3<Length>{}, s.v, s.t, 1.0);
    expectUnit(r);
    EXPECT_NEAR(dot(r, cross(s.v, s.w)), 0.0, 1e-12) << "on the arc's plane";
    double const x = std::atan2(dot(r, s.w), dot(r, s.v));
    std::optional<LeanArc> const arc = detail::flagLeanBlockedArc(head, Vec3<Length>{}, s.v, s.w);
    ASSERT_TRUE(arc.has_value());
    EXPECT_NEAR(x, arc->lo, 1e-9) << "the ray touches the head";
    EXPECT_GE(x, 0.0);
    EXPECT_LT(x, theta / 2) << "between v and the head";
}

TEST(FlagReachSweepTest, AnUnblockedArcWiderThanAQuarterTurnReachesT) {
    for (double const theta_deg : {100.0, 120.0, 135.0}) {
        SweepScene const s = sweepScene(deg(theta_deg));
        LeanEllipsoid const head =
            sphereAt(mmOf(Vec3<Length>{} + cross(s.v, s.w) * (5000.0 * mm)), 100.0);
        Vec3<double> const r = detail::flagReachSweep(head, Vec3<Length>{}, s.v, s.t, 1.0);
        SCOPED_TRACE(theta_deg);
        expectDirectionNear(s.t, r, 1e-9);
        expectUnit(r);
    }
}

// --- flagReachChain ---

// armPose's flag-reach inputs at level aim: the chest, the arm root on it, the head ellipsoid.
struct ChainCase {
    suit::SuitType suit;
    BoneFrame chest;
    Vec3<Length> root;
    LeanEllipsoid head;
    std::array<Length, 3> lengths;
};

ChainCase chainCase(suit::SuitType suit, bool moved) {
    PlayerState state;
    state.spawn.suit_type = suit;
    Vec3<double> const aim = aimDirFromYawPitch(0.0, 0.0);
    BodyMotion const motion = moved ? bodyMotionTarget(state, weaponAim(state, aim)) : BodyMotion{};
    SkeletonPose const torso = torsoSkeletonPose(state, aim, motion);
    BoneFrame const chest = torso.bones[toUnderlying(Bone::k_chest)];
    return ChainCase{suit, chest,
                     restPointOn(suit, torso, Bone::k_chest, suitGeometry(suit).arm.root),
                     detail::flagLeanHead(state, torso), detail::armSegmentLengths(suit)};
}

// The chest's horizontal direction at azimuth `phi` (radians from forward toward right).
Vec3<double> bearingDir(BoneFrame const& chest, double phi) {
    return chest.forward * std::cos(phi) + chest.right * std::sin(phi);
}

// The grip at azimuth `az_deg` from the root, `d_mm` out on the chest's horizontal and `dz_mm` up.
Vec3<Length> gripAt(ChainCase const& c, double az_deg, double d_mm, double dz_mm) {
    return c.root + bearingDir(c.chest, deg(az_deg)) * (d_mm * mm) + c.chest.up * (dz_mm * mm);
}

std::array<Vec3<Length>, 4> chain(ChainCase const& c, Vec3<Length> const& grip, double share) {
    return detail::flagReachChain(c.root, grip, c.lengths, c.chest, c.head, share);
}

double elevation(ChainCase const& c, Vec3<Length> const& grip) {
    Vec3<double> const rel = mmOf(grip - c.root);
    double const up = dot(rel, c.chest.up);
    double const flat = std::hypot(dot(rel, c.chest.forward), dot(rel, c.chest.right));
    return std::max(0.0, std::atan2(up, flat));
}

double largestStepMm(std::array<Vec3<Length>, 4> const& a, std::array<Vec3<Length>, 4> const& b) {
    double largest = 0.0;
    for (std::size_t i = 0; i < 4; ++i) {
        largest = std::max(largest, magnitude(a[i] - b[i]).numerical_value_in(mm));
    }
    return largest;
}

constexpr std::array<double, 8> k_chain_bearings = {0.0,   45.0,   90.0,  135.0,
                                                    180.0, -135.0, -90.0, -45.0};
constexpr std::array<double, 3> k_chain_heights = {-1500.0, 0.0, 1500.0};

// Every suit, both motions, every grid grip: `check(case, grip, label)`.
template <typename Check>
void forEveryChainGrip(Check const& check) {
    for (suit::SuitType const suit : k_suits) {
        for (bool const moved : {false, true}) {
            ChainCase const c = chainCase(suit, moved);
            for (double const az : k_chain_bearings) {
                for (double const dz : k_chain_heights) {
                    SCOPED_TRACE(::testing::Message() << static_cast<int>(suit) << " moved "
                                                      << moved << " az " << az << " dz " << dz);
                    check(c, gripAt(c, az, 1400.0, dz));
                }
            }
        }
    }
}

TEST(FlagReachChainTest, ShareZeroIsTheFlagCarry) {
    forEveryChainGrip([](ChainCase const& c, Vec3<Length> const& grip) {
        std::array<Vec3<Length>, 4> const carry =
            armForward(c.root, c.chest, armKeyframeDirections(ArmKeyframe::k_flag_carry, c.suit, 1),
                       c.lengths, 3);
        std::array<Vec3<Length>, 4> const joints = chain(c, grip, 0.0);
        for (std::size_t i = 0; i < 4; ++i) {
            EXPECT_QUANTITY_NEAR(carry[i].x, joints[i].x, 1e-9 * mm) << "joint " << i;
            EXPECT_QUANTITY_NEAR(carry[i].y, joints[i].y, 1e-9 * mm) << "joint " << i;
            EXPECT_QUANTITY_NEAR(carry[i].z, joints[i].z, 1e-9 * mm) << "joint " << i;
        }
    });
}

TEST(FlagReachChainTest, EveryShareStartsAtTheRootWithExactSegmentLengths) {
    forEveryChainGrip([](ChainCase const& c, Vec3<Length> const& grip) {
        for (double const share : {0.0, 0.3, 0.7, 1.0}) {
            std::array<Vec3<Length>, 4> const joints = chain(c, grip, share);
            EXPECT_QUANTITY_EQ(c.root.x, joints[0].x);
            EXPECT_QUANTITY_EQ(c.root.y, joints[0].y);
            EXPECT_QUANTITY_EQ(c.root.z, joints[0].z);
            for (std::size_t i = 0; i < 3; ++i) {
                Length const length = magnitude(joints[i + 1] - joints[i]);
                EXPECT_QUANTITY_NEAR(c.lengths[i], length, c.lengths[i] * 1e-9)
                    << "share " << share << " segment " << i;
            }
        }
    });
}

TEST(FlagReachChainTest, NoSegmentPointsBelowTheChestsHorizontal) {
    forEveryChainGrip([](ChainCase const& c, Vec3<Length> const& grip) {
        for (double const share : {0.0, 0.25, 0.5, 0.75, 1.0}) {
            std::array<Vec3<Length>, 4> const joints = chain(c, grip, share);
            for (std::size_t i = 0; i < 3; ++i) {
                EXPECT_GE(dot(normalized(joints[i + 1] - joints[i]), c.chest.up), -1e-9)
                    << "share " << share << " segment " << i;
            }
        }
    });
}

TEST(FlagReachChainTest, AtFullReachNoSegmentAxisIsInsideTheFittedHead) {
    forEveryChainGrip([](ChainCase const& c, Vec3<Length> const& grip) {
        LeanEllipsoid const fitted = detail::flagLeanFitted(c.head, c.root, c.chest.up);
        std::array<Vec3<Length>, 4> const joints = chain(c, grip, 1.0);
        double smallest = std::numeric_limits<double>::infinity();
        for (std::size_t seg = 0; seg < 3; ++seg) {
            for (int k = 0; k <= 100; ++k) {
                Vec3<double> const rel = mmOf(
                    joints[seg] + (joints[seg + 1] - joints[seg]) * (k / 100.0) - fitted.centre);
                double r2 = 0.0;
                for (std::size_t i = 0; i < 3; ++i) {
                    double const p = dot(rel, fitted.axes[i]) / fitted.semi_axes_mm[i];
                    r2 += p * p;
                }
                smallest = std::min(smallest, std::sqrt(r2));
            }
        }
        EXPECT_GE(smallest, 1.0 - 1e-6);
    });
}

TEST(FlagReachChainTest, AGripBehindTiltsSegmentOneTowardIt) {
    for (suit::SuitType const suit : k_suits) {
        for (bool const moved : {false, true}) {
            ChainCase const c = chainCase(suit, moved);
            for (double const dz : k_chain_heights) {
                SCOPED_TRACE(::testing::Message()
                             << static_cast<int>(suit) << " moved " << moved << " dz " << dz);
                for (double const share : {0.5, 1.0}) {
                    std::array<Vec3<Length>, 4> const joints =
                        chain(c, gripAt(c, 180.0, 1400.0, dz), share);
                    EXPECT_GT(dot(bearingDir(c.chest, k_pi), joints[1] - joints[0]), 0.0 * mm)
                        << "share " << share;
                }
            }
        }
    }
}

constexpr std::array<suit::SuitType, 2> k_slim_suits = {suit::SuitType::k_light,
                                                        suit::SuitType::k_medium};

TEST(FlagReachChainTest, AGripFortyFiveDegreesAsideTiltsSegmentOneByTheCapTowardItsSide) {
    double const cap = deg(k_flag_reach_tilt_cap_deg);
    for (suit::SuitType const suit : k_slim_suits) {
        for (bool const moved : {false, true}) {
            ChainCase const c = chainCase(suit, moved);
            for (double const az : {45.0, -45.0}) {
                for (double const dz : k_chain_heights) {
                    SCOPED_TRACE(::testing::Message() << static_cast<int>(suit) << " moved "
                                                      << moved << " az " << az << " dz " << dz);
                    Vec3<Length> const grip = gripAt(c, az, 1400.0, dz);
                    std::array<Vec3<Length>, 4> const joints = chain(c, grip, 1.0);
                    Vec3<Length> const s1 = joints[1] - joints[0];
                    double const lateral = dot(c.chest.right, s1).numerical_value_in(mm);
                    EXPECT_GT(lateral * az, 0.0) << "on the grip's side";
                    double const flat =
                        std::hypot(dot(c.chest.forward, s1).numerical_value_in(mm), lateral);
                    double const tilt = std::min(cap, k_pi / 2 - elevation(c, grip));
                    EXPECT_NEAR(flat, c.lengths[0].numerical_value_in(mm) * std::sin(tilt), 1e-6);
                }
            }
        }
    }
}

TEST(FlagReachChainTest, WithinTheFadeSegmentOneTiltsByThePartOfTheCapTheFadeAllows) {
    double const cap = deg(k_flag_reach_tilt_cap_deg);
    double const offset = deg(k_flag_reach_fade_deg) / 2;
    for (suit::SuitType const suit : k_suits) {
        for (bool const moved : {false, true}) {
            ChainCase const c = chainCase(suit, moved);
            LeanEllipsoid const fitted = detail::flagLeanFitted(c.head, c.root, c.chest.up);
            LeanBand const band = detail::flagLeanBand(fitted, c.root, c.chest);
            for (double const side : {-1.0, 1.0}) {
                double const rel = side * offset;
                SCOPED_TRACE(::testing::Message()
                             << static_cast<int>(suit) << " moved " << moved << " side " << side);
                ASSERT_GT(rel, band.lo - band.centre);
                ASSERT_LT(rel, band.hi - band.centre);
                Vec3<Length> const grip =
                    c.root + bearingDir(c.chest, band.centre + rel) * (1400.0 * mm);
                std::array<Vec3<Length>, 4> const joints = chain(c, grip, 1.0);
                double const tilt = std::acos(
                    std::clamp(dot(normalized(joints[1] - joints[0]), c.chest.up), -1.0, 1.0));
                EXPECT_NEAR(tilt, 0.5 * std::min(cap, k_pi / 2 - elevation(c, grip)), 1e-6);
            }
        }
    }
}

// `p` reflected in the chest's mid-plane through the root.
Vec3<Length> mirror(ChainCase const& c, Vec3<Length> const& p) {
    return p - c.chest.right * (2.0 * dot(c.chest.right, p - c.root));
}

TEST(FlagReachChainTest, MirroredGripsGiveMirroredJointsOnTheSlimSuits) {
    for (suit::SuitType const suit : k_slim_suits) {
        for (bool const moved : {false, true}) {
            ChainCase const c = chainCase(suit, moved);
            for (double const az : {10.0, 45.0, 90.0, 135.0}) {
                for (double const dz : k_chain_heights) {
                    SCOPED_TRACE(::testing::Message() << static_cast<int>(suit) << " moved "
                                                      << moved << " az " << az << " dz " << dz);
                    Vec3<Length> const grip = gripAt(c, az, 1400.0, dz);
                    for (double const share : {0.5, 1.0}) {
                        std::array<Vec3<Length>, 4> const a = chain(c, grip, share);
                        std::array<Vec3<Length>, 4> const b = chain(c, mirror(c, grip), share);
                        for (std::size_t i = 0; i < 4; ++i) {
                            Vec3<Length> const m = mirror(c, b[i]);
                            EXPECT_QUANTITY_NEAR(a[i].x, m.x, 1e-6 * mm) << "joint " << i;
                            EXPECT_QUANTITY_NEAR(a[i].y, m.y, 1e-6 * mm) << "joint " << i;
                            EXPECT_QUANTITY_NEAR(a[i].z, m.z, 1e-6 * mm) << "joint " << i;
                        }
                    }
                }
            }
        }
    }
}

TEST(FlagReachChainTest, TheJointsMoveContinuouslyWithTheShare) {
    forEveryChainGrip([](ChainCase const& c, Vec3<Length> const& grip) {
        auto const largest = [&](int steps) {
            double step = 0.0;
            std::array<Vec3<Length>, 4> previous = chain(c, grip, 0.0);
            for (int k = 1; k <= steps; ++k) {
                std::array<Vec3<Length>, 4> const joints = chain(c, grip, k / double(steps));
                step = std::max(step, largestStepMm(previous, joints));
                previous = joints;
            }
            return step;
        };
        EXPECT_LE(largest(300), largest(30) / 5.0);
    });
}

TEST(FlagReachChainTest, TheJointsMoveContinuouslyAsTheGripComesCloser) {
    for (suit::SuitType const suit : k_suits) {
        for (bool const moved : {false, true}) {
            ChainCase const c = chainCase(suit, moved);
            for (double const az : {0.0, 90.0, -90.0, 180.0}) {
                for (double const dz : {-1500.0, 0.0, 600.0}) {
                    SCOPED_TRACE(::testing::Message() << static_cast<int>(suit) << " moved "
                                                      << moved << " az " << az << " dz " << dz);
                    auto const largest = [&](int step_mm) {
                        double step = 0.0;
                        std::array<Vec3<Length>, 4> previous =
                            chain(c, gripAt(c, az, 3000.0, dz), 1.0);
                        for (int d = 3000 - step_mm; d >= 1000; d -= step_mm) {
                            std::array<Vec3<Length>, 4> const joints =
                                chain(c, gripAt(c, az, d, dz), 1.0);
                            step = std::max(step, largestStepMm(previous, joints));
                            previous = joints;
                        }
                        return step;
                    };
                    // A level or low grip can leave the joints still as it comes closer; a 1e-9
                    // mm floor keeps rounding noise from counting as a step.
                    EXPECT_LE(largest(1), std::max(largest(10) / 5.0, 1e-9));
                }
            }
        }
    }
}

TEST(FlagReachChainTest, TheJointsMoveContinuouslyAsTheGripCirclesTheSlimSuits) {
    for (suit::SuitType const suit : k_slim_suits) {
        for (bool const moved : {false, true}) {
            ChainCase const c = chainCase(suit, moved);
            SCOPED_TRACE(::testing::Message() << static_cast<int>(suit) << " moved " << moved);
            auto const largest = [&](int tenths) {
                double step = 0.0;
                std::array<Vec3<Length>, 4> previous =
                    chain(c, gripAt(c, -180.0, 1400.0, 0.0), 1.0);
                for (int k = tenths; k <= 3600; k += tenths) {
                    std::array<Vec3<Length>, 4> const joints =
                        chain(c, gripAt(c, -180.0 + k / 10.0, 1400.0, 0.0), 1.0);
                    step = std::max(step, largestStepMm(previous, joints));
                    previous = joints;
                }
                return step;
            };
            EXPECT_LE(largest(1), largest(10) / 5.0);
        }
    }
}

}  // namespace
}  // namespace unbound
