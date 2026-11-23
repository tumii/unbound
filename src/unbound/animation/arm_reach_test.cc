#include "src/unbound/animation/arm_reach.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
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

}  // namespace
}  // namespace unbound
