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

// detail::flagReachJoints, detail::flagPullInShare and the flag lean helpers, from their Doxygen
// in arm_reach.hpp.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);

std::array<suit::SuitType, 3> const k_suits = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                               suit::SuitType::k_heavy};

double deg(double d) { return d * std::numbers::pi_v<double> / 180.0; }

// One chest the reach is posed on, with a root in front of it and a label.
struct ReachCase {
    suit::SuitType suit;
    BoneFrame chest;
    Vec3<Length> root;
    std::array<Length, 3> lengths;
    char const* label;
};

// Every suit on the rest chest of cardinal and pitched aims and on the chest posed by
// bodyMotionTarget at pitched aims.
std::vector<ReachCase> reachCases() {
    std::vector<ReachCase> cases;
    for (suit::SuitType const suit : k_suits) {
        PlayerState state;
        state.spawn.suit_type = suit;
        std::array<Length, 3> const lengths = detail::armSegmentLengths(suit);
        for (double const yaw : {0.0, 90.0, 180.0, 270.0}) {
            for (double const pitch : {-80.0, -45.0, 0.0, 45.0}) {
                Vec3<double> const aim = aimDirFromYawPitch(deg(yaw), deg(pitch));
                BoneFrame const rest =
                    restSkeletonPose(state, aim).bones[toUnderlying(Bone::k_chest)];
                Vec3<Length> const root = rest.origin + rest.up * (100.0 * mm);
                cases.push_back({suit, rest, root, lengths, "rest chest"});
                WeaponAim const weapon_aim{aim, eyePoint(state) + aim * k_view_aim_distance_mm};
                BoneFrame const posed =
                    torsoSkeletonPose(state, aim, bodyMotionTarget(state, weapon_aim))
                        .bones[toUnderlying(Bone::k_chest)];
                cases.push_back({suit, posed, posed.origin + posed.up * (100.0 * mm), lengths,
                                 "bodyMotionTarget chest"});
            }
        }
    }
    return cases;
}

Vec3<Length> elbowOf(ReachCase const& c) {
    return c.root + c.chest.up * (c.lengths[0] + c.lengths[1]);
}

// A point `distance_mm` from the elbow along `dir` (chest-frame components right, forward, up).
Vec3<Length> fromElbow(ReachCase const& c, double right, double forward, double up,
                       double distance_mm) {
    Vec3<double> const dir =
        normalized(c.chest.right * right + c.chest.forward * forward + c.chest.up * up);
    return elbowOf(c) + dir * (distance_mm * mm);
}

Vec3<double> handDirection(std::array<Vec3<Length>, 4> const& j) { return normalized(j[3] - j[2]); }

void expectDirectionNear(Vec3<double> const& expected, Vec3<double> const& actual, double tol) {
    EXPECT_NEAR(expected.x, actual.x, tol);
    EXPECT_NEAR(expected.y, actual.y, tol);
    EXPECT_NEAR(expected.z, actual.z, tol);
}

void expectPointNear(Vec3<Length> const& expected, Vec3<Length> const& actual, Length tol) {
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, tol);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, tol);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, tol);
}

// The structure every flagReachJoints result has: the root, segments 1 and 2 up the chest, the
// hand segment exactly l3 long.
std::array<Vec3<Length>, 4> reachChecked(ReachCase const& c, Vec3<Length> const& grip) {
    std::array<Vec3<Length>, 4> const j = detail::flagReachJoints(c.root, grip, c.lengths, c.chest);
    EXPECT_EQ(j[0].x.numerical_value_in(mm), c.root.x.numerical_value_in(mm));
    EXPECT_EQ(j[0].y.numerical_value_in(mm), c.root.y.numerical_value_in(mm));
    EXPECT_EQ(j[0].z.numerical_value_in(mm), c.root.z.numerical_value_in(mm));
    expectPointNear(c.chest.up * c.lengths[0], j[1] - j[0], 1e-6 * mm);
    expectPointNear(c.chest.up * c.lengths[1], j[2] - j[1], 1e-6 * mm);
    EXPECT_NEAR(magnitude(j[3] - j[2]).numerical_value_in(mm) / c.lengths[2].numerical_value_in(mm),
                1.0, 1e-9);
    return j;
}

double elevation(Vec3<double> const& dir, BoneFrame const& chest) {
    return std::asin(std::clamp(dot(dir, chest.up), -1.0, 1.0));
}

Vec3<double> levelOf(Vec3<double> const& dir, BoneFrame const& chest) {
    return normalized(dir - chest.up * dot(dir, chest.up));
}

// Behind the side plane the floor is 0: a grip at or above the elbow's horizontal is pointed at
// exactly; one below it gets the hand level along the grip's level direction (the formula of
// flagReachJoints' detail with phi = 0).
TEST(FlagReachJointsTest, AGripBehindTheSidePlaneIsPointedAtUnlessBelowTheElbow) {
    for (ReachCase const& c : reachCases()) {
        for (double const right : {-1.0, 0.0, 1.0}) {
            for (double const up : {-2.0, -0.5, 0.0, 0.5, 2.0}) {
                Vec3<Length> const grip = fromElbow(c, right, -1.0, up, 900.0);
                Vec3<double> const toward = normalized(grip - elbowOf(c));
                Vec3<double> const hand = handDirection(reachChecked(c, grip));
                SCOPED_TRACE(::testing::Message() << c.label << " right " << right << " up " << up);
                expectDirectionNear(up >= 0.0 ? toward : levelOf(toward, c.chest), hand, 1e-9);
            }
        }
    }
}

TEST(FlagReachJointsTest, AGripAheadAboveTheFloorIsPointedAtExactly) {
    double const floor = deg(k_flag_reach_hand_floor_deg);
    for (ReachCase const& c : reachCases()) {
        for (double const above : {deg(1.0), deg(30.0), deg(70.0)}) {
            for (double const right : {0.0, 0.5, -1.0}) {
                double const e = floor + above;
                double const level = std::cos(e) / std::hypot(1.0, right);
                Vec3<Length> const grip = fromElbow(c, right * level, level, std::sin(e), 1200.0);
                SCOPED_TRACE(::testing::Message() << c.label << " right " << right);
                expectDirectionNear(normalized(grip - elbowOf(c)),
                                    handDirection(reachChecked(c, grip)), 1e-9);
            }
        }
    }
}

// A standing flag 2000 mm straight ahead on the ground, its grip below the floor: the hand keeps
// the grip's level direction but is raised over it.
TEST(FlagReachJointsTest, AFlagAheadOnTheGroundIsPointedOverAtItsLevelDirection) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state;
        state.spawn.suit_type = suit;
        for (double const yaw : {0.0, 90.0, 180.0, 270.0}) {
            Vec3<double> const aim = aimDirFromYawPitch(deg(yaw), 0.0);
            BoneFrame const chest = restSkeletonPose(state, aim).bones[toUnderlying(Bone::k_chest)];
            ReachCase const c{suit, chest, chest.origin + chest.up * (100.0 * mm),
                              detail::armSegmentLengths(suit), "rest"};
            detail::HeadingBasis const h = detail::headingBasis(aim);
            Vec3<double> const base_mm = h.horizontal * 2000.0;
            Vec3<Length> const grip = detail::standingFlagGrip(Vec3Point<ExactLength>{
                exactLengthFromMm(std::llround(base_mm.x)),
                exactLengthFromMm(std::llround(base_mm.y)), exactLengthFromMm(0)});
            Vec3<double> const toward = normalized(grip - elbowOf(c));
            Vec3<double> const hand = handDirection(reachChecked(c, grip));
            SCOPED_TRACE(::testing::Message() << static_cast<int>(suit) << " yaw " << yaw);
            ASSERT_LT(elevation(toward, chest), deg(k_flag_reach_hand_floor_deg))
                << "test setup: the grip is below the floor";
            expectDirectionNear(levelOf(toward, chest), levelOf(hand, chest), 1e-9);
            EXPECT_GT(elevation(hand, chest), elevation(toward, chest));
            EXPECT_LT(dot(hand, toward), 1.0 - 1e-6) << "the hand does not point at the grip";
        }
    }
}

TEST(FlagReachJointsTest, StraightAheadTheFloorIsTheHandFloorConstant) {
    double const floor = deg(k_flag_reach_hand_floor_deg);
    for (ReachCase const& c : reachCases()) {
        SCOPED_TRACE(c.label);
        double const over = floor + deg(0.01);
        Vec3<Length> const above = fromElbow(c, 0.0, std::cos(over), std::sin(over), 1000.0);
        expectDirectionNear(normalized(above - elbowOf(c)), handDirection(reachChecked(c, above)),
                            1e-9);
        double const under = floor - deg(0.01);
        Vec3<Length> const below = fromElbow(c, 0.0, std::cos(under), std::sin(under), 1000.0);
        EXPECT_NEAR(elevation(handDirection(reachChecked(c, below)), c.chest), floor, 1e-9);
    }
}

// On the side plane the floor is 0, so a grip below the elbow gets the hand level, toward the
// grip's side (the formula of flagReachJoints' detail with phi = 0).
TEST(FlagReachJointsTest, AGripOnTheSidePlaneBelowTheElbowGetsALevelHand) {
    for (ReachCase const& c : reachCases()) {
        for (double const right : {-1.0, 1.0}) {
            Vec3<Length> const grip = fromElbow(c, right, 0.0, -0.6, 800.0);
            SCOPED_TRACE(::testing::Message() << c.label << " right " << right);
            expectDirectionNear(c.chest.right * right, handDirection(reachChecked(c, grip)), 1e-9);
        }
    }
}

TEST(FlagReachJointsTest, AtTheFlagCarryHandTheReachIsTheFlagCarryPose) {
    for (ReachCase const& c : reachCases()) {
        std::array<Vec3<Length>, 4> const carry =
            armForward(c.root, c.chest, armKeyframeDirections(ArmKeyframe::k_flag_carry, c.suit, 1),
                       c.lengths, 3);
        std::array<Vec3<Length>, 4> const reach = reachChecked(c, carry[3]);
        SCOPED_TRACE(c.label);
        for (std::size_t i = 0; i < 4; ++i) expectPointNear(carry[i], reach[i], 1e-6 * mm);
    }
}

TEST(FlagReachJointsTest, AGripAtTheElbowPointsBackAndOneStraightBelowPointsDown) {
    for (ReachCase const& c : reachCases()) {
        SCOPED_TRACE(c.label);
        expectDirectionNear(c.chest.forward * -1.0, handDirection(reachChecked(c, elbowOf(c))),
                            1e-9);
        Vec3<Length> const below = elbowOf(c) - c.chest.up * (600.0 * mm);
        expectDirectionNear(c.chest.up * -1.0, handDirection(reachChecked(c, below)), 1e-9);
    }
}

// The largest hand step over `steps` equal bearing steps of a grip swept once around the elbow
// at a fixed distance and depth.
double largestHandStepMm(ReachCase const& c, int steps, double depth) {
    double largest = 0.0;
    std::array<Vec3<Length>, 4> previous{};
    for (int i = 0; i <= steps; ++i) {
        double const b = 2.0 * std::numbers::pi_v<double> * i / steps;
        Vec3<Length> const grip = elbowOf(c) + c.chest.forward * (std::cos(b) * 1000.0 * mm) +
                                  c.chest.right * (std::sin(b) * 1000.0 * mm) +
                                  c.chest.up * (depth * mm);
        std::array<Vec3<Length>, 4> const j =
            detail::flagReachJoints(c.root, grip, c.lengths, c.chest);
        if (i > 0)
            largest = std::max(largest, magnitude(j[3] - previous[3]).numerical_value_in(mm));
        previous = j;
    }
    return largest;
}

TEST(FlagReachJointsTest, TheHandMovesContinuouslyAsTheGripCirclesTheElbow) {
    for (ReachCase const& c : reachCases()) {
        for (double const depth : {-1500.0, -400.0, 0.0, 300.0}) {
            double const coarse = largestHandStepMm(c, 360, depth);
            double const fine = largestHandStepMm(c, 3600, depth);
            EXPECT_LE(fine, coarse / 5.0) << c.label << " depth " << depth;
        }
    }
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

// --- the flag lean: flagLeanHead, flagLeanBlockedArc, flagLeanLimit, flagLean, flagLeanJoints ---

using detail::LeanArc;
using detail::LeanEllipsoid;

constexpr double k_pi = std::numbers::pi_v<double>;

double capRad() { return deg(k_flag_reach_lean_cap_deg); }

Vec3<double> mmOf(Vec3<Length> const& p) {
    return {p.x.numerical_value_in(mm), p.y.numerical_value_in(mm), p.z.numerical_value_in(mm)};
}

WeaponAim weaponAim(PlayerState const& state, Vec3<double> const& aim) {
    return WeaponAim{aim, eyePoint(state) + aim * k_view_aim_distance_mm};
}

// armPose's flag-lean inputs for one suit and aim pitch on the bodyMotionTarget torso: the root
// restPointOn(.., arm.root), the chest, the head ellipsoid and the sign of the root's right offset.
struct LeanCase {
    suit::SuitType suit;
    PlayerState state;
    SkeletonPose torso;
    BoneFrame chest;
    Vec3<Length> root;
    LeanEllipsoid head;
    double root_side;
    std::array<Length, 3> lengths;
};

LeanCase leanCase(suit::SuitType suit, double pitch_deg, bool moved = true) {
    PlayerState state;
    state.spawn.suit_type = suit;
    Vec3<double> const aim = aimDirFromYawPitch(0.0, deg(pitch_deg));
    SkeletonPose const torso = torsoSkeletonPose(
        state, aim, moved ? bodyMotionTarget(state, weaponAim(state, aim)) : BodyMotion{});
    FrameOffsetMm const arm_root = suitGeometry(suit).arm.root;
    double const right = arm_root.right.numerical_value_in(mm);
    return LeanCase{suit,
                    state,
                    torso,
                    torso.bones[toUnderlying(Bone::k_chest)],
                    restPointOn(suit, torso, Bone::k_chest, arm_root),
                    detail::flagLeanHead(state, torso),
                    right > 0   ? 1.0
                    : right < 0 ? -1.0
                                : 0.0,
                    detail::armSegmentLengths(suit)};
}

std::vector<LeanCase> leanCases() {
    std::vector<LeanCase> cases;
    for (suit::SuitType const suit : k_suits) {
        for (double const pitch : {0.0, 45.0}) cases.push_back(leanCase(suit, pitch));
    }
    return cases;
}

// The grip `out_mm` from the root at `bearing_deg` (0 along chest.forward, 90 toward chest.right),
// `up_mm` along chest.up.
Vec3<Length> gripAt(LeanCase const& c, double bearing_deg, double out_mm, double up_mm = 0.0) {
    Vec3<double> const dir =
        c.chest.forward * std::cos(deg(bearing_deg)) + c.chest.right * std::sin(deg(bearing_deg));
    return c.root + dir * (out_mm * mm) + c.chest.up * (up_mm * mm);
}

detail::FlagLean leanAt(LeanCase const& c, Vec3<Length> const& grip) {
    return detail::flagLean(c.root, grip, c.chest, c.head, c.root_side);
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

TEST(FlagLeanTest, AMidlineRootLeansNeitherWayForAGripStraightAhead) {
    bool ran = false;
    for (LeanCase const& c : leanCases()) {
        if (c.root_side != 0.0) continue;
        ran = true;
        detail::FlagLean const lean = leanAt(c, gripAt(c, 0.0, 1500.0));
        EXPECT_NEAR(lean.sigma, 0.0, 1e-9) << static_cast<int>(c.suit);
        EXPECT_NEAR(lean.omega, 0.0, 1e-9) << static_cast<int>(c.suit);
    }
    EXPECT_TRUE(ran) << "a suit with the arm root on the midline";
}

TEST(FlagLeanTest, AMidlineRootSwingsBackByTheCapForAGripStraightBehind) {
    for (LeanCase const& c : leanCases()) {
        if (c.root_side != 0.0) continue;
        detail::FlagLean const lean = leanAt(c, gripAt(c, 180.0, 1500.0));
        EXPECT_NEAR(lean.sigma, 0.0, 1e-9) << static_cast<int>(c.suit);
        EXPECT_NEAR(lean.omega, -capRad(), 1e-9) << static_cast<int>(c.suit);
    }
}

TEST(FlagLeanTest, AMidlineRootTiltsTowardAGripAtTheSide) {
    for (LeanCase const& c : leanCases()) {
        if (c.root_side != 0.0) continue;
        for (double const bearing : {90.0, -90.0}) {
            SCOPED_TRACE(::testing::Message() << static_cast<int>(c.suit) << " " << bearing);
            detail::FlagLean const lean = leanAt(c, gripAt(c, bearing, 1500.0));
            EXPECT_EQ(lean.side, bearing > 0 ? 1.0 : -1.0);
            EXPECT_NEAR(lean.omega, 0.0, 1e-9);
            EXPECT_GT(lean.sigma, 0.0);
            EXPECT_LE(lean.sigma, capRad() + 1e-12);
        }
    }
}

TEST(FlagLeanTest, AMidlineRootNeverSwingsForward) {
    for (LeanCase const& c : leanCases()) {
        if (c.root_side != 0.0) continue;
        for (int b = 0; b < 360; b += 15) {
            for (double const up : {-1500.0, 0.0, 1500.0}) {
                EXPECT_LE(leanAt(c, gripAt(c, b, 1500.0, up)).omega, 0.0)
                    << static_cast<int>(c.suit) << " bearing " << b << " up " << up;
            }
        }
    }
}

// The mirror sentence holds for the head of an unmoved, unrolled body: the zero motion.
TEST(FlagLeanTest, AMidlineRootLeansMirroredForAMirroredGrip) {
    for (suit::SuitType const suit : k_suits) {
        for (double const pitch : {0.0, 45.0}) {
            LeanCase const c = leanCase(suit, pitch, false);
            if (c.root_side != 0.0) continue;
            for (int b = 15; b < 180; b += 15) {
                for (double const up : {-1500.0, 0.0, 1500.0}) {
                    SCOPED_TRACE(::testing::Message()
                                 << static_cast<int>(c.suit) << " bearing " << b << " up " << up);
                    detail::FlagLean const right = leanAt(c, gripAt(c, b, 1500.0, up));
                    detail::FlagLean const left = leanAt(c, gripAt(c, -b, 1500.0, up));
                    EXPECT_NEAR(right.sigma, left.sigma, 1e-9);
                    EXPECT_NEAR(right.omega, left.omega, 1e-9);
                    EXPECT_EQ(right.side, -left.side);
                }
            }
            for (double const b : {0.0, 180.0}) {
                Vec3<Length> grip = gripAt(c, b, 1500.0);
                grip = grip - c.chest.right * dot(grip - c.root, c.chest.right);
                EXPECT_EQ(leanAt(c, grip).side, 1.0) << "on the mid-plane, bearing " << b;
            }
        }
    }
}

TEST(FlagLeanTest, AnOffsetRootLeansOnlyToItsOwnSide) {
    bool ran = false;
    for (LeanCase const& c : leanCases()) {
        if (c.root_side == 0.0) continue;
        ran = true;
        for (int b = 0; b < 360; b += 15) {
            for (double const up : {-1500.0, 0.0, 1500.0}) {
                EXPECT_EQ(leanAt(c, gripAt(c, b, 1500.0, up)).side, c.root_side)
                    << static_cast<int>(c.suit) << " bearing " << b << " up " << up;
            }
        }
    }
    EXPECT_TRUE(ran) << "a suit with the arm root off the midline";
}

TEST(FlagLeanTest, AnOffsetRootDoesNotTiltTowardAGripAcrossTheHead) {
    for (LeanCase const& c : leanCases()) {
        if (c.root_side == 0.0) continue;
        for (int b = 30; b <= 150; b += 30) {
            EXPECT_EQ(leanAt(c, gripAt(c, -c.root_side * b, 1500.0)).sigma, 0.0)
                << static_cast<int>(c.suit) << " bearing " << b;
        }
    }
}

TEST(FlagLeanTest, AnOffsetRootSwingsForwardForAGripStraightAhead) {
    for (LeanCase const& c : leanCases()) {
        if (c.root_side == 0.0) continue;
        for (double const up : {-1500.0, 0.0, 1500.0}) {
            detail::FlagLean const lean = leanAt(c, gripAt(c, 0.0, 1500.0, up));
            EXPECT_EQ(lean.sigma, 0.0) << static_cast<int>(c.suit) << " up " << up;
            EXPECT_GT(lean.omega, 0.0) << static_cast<int>(c.suit) << " up " << up;
        }
    }
}

TEST(FlagLeanTest, EveryLeanStaysWithinTheCap) {
    for (LeanCase const& c : leanCases()) {
        for (int b = 0; b < 360; b += 5) {
            for (double const up : {-1500.0, -300.0, 0.0, 300.0, 1500.0}) {
                for (double const out : {200.0, 800.0, 1500.0}) {
                    detail::FlagLean const lean = leanAt(c, gripAt(c, b, out, up));
                    SCOPED_TRACE(::testing::Message() << static_cast<int>(c.suit) << " bearing "
                                                      << b << " up " << up << " out " << out);
                    EXPECT_GE(lean.sigma, 0.0);
                    EXPECT_LE(lean.sigma, capRad() + 1e-12);
                    EXPECT_LE(std::abs(lean.omega), capRad() + 1e-12);
                    EXPECT_TRUE(lean.side == 1.0 || lean.side == -1.0);
                }
            }
        }
    }
}

TEST(FlagLeanTest, AGripAtTheRootGivesNoLean) {
    for (LeanCase const& c : leanCases()) {
        detail::FlagLean const lean = leanAt(c, c.root);
        EXPECT_EQ(lean.sigma, 0.0);
        EXPECT_EQ(lean.omega, 0.0);
        EXPECT_EQ(lean.side, 1.0);
    }
}

TEST(FlagLeanTest, TheLeanChangesContinuouslyWithTheGripsBearing) {
    for (LeanCase const& c : leanCases()) {
        detail::FlagLean previous = leanAt(c, gripAt(c, 0.0, 1500.0));
        for (int k = 1; k <= 1440; ++k) {
            double const bearing = 0.25 * k;
            detail::FlagLean const lean = leanAt(c, gripAt(c, bearing, 1500.0));
            EXPECT_LE(std::abs(lean.sigma - previous.sigma), deg(2.0))
                << static_cast<int>(c.suit) << " bearing " << bearing;
            EXPECT_LE(std::abs(lean.omega - previous.omega), deg(2.0))
                << static_cast<int>(c.suit) << " bearing " << bearing;
            previous = lean;
        }
    }
}

// The grips the joints tests lean toward: ahead, to each side, behind, high and low.
std::array<Vec3<Length>, 6> jointsGrips(LeanCase const& c) {
    return {gripAt(c, 0.0, 1500.0),         gripAt(c, 90.0, 1500.0),
            gripAt(c, -90.0, 1500.0),       gripAt(c, 180.0, 1500.0),
            gripAt(c, 45.0, 1200.0, 900.0), gripAt(c, -135.0, 1500.0, -1200.0)};
}

std::array<Vec3<Length>, 4> leanJoints(LeanCase const& c, Vec3<Length> const& grip,
                                       detail::FlagLean const& lean, double share) {
    return detail::flagLeanJoints(c.root, grip, c.lengths, c.chest, lean, share);
}

void expectJointsNear(std::array<Vec3<Length>, 4> const& expected,
                      std::array<Vec3<Length>, 4> const& actual, Length tol) {
    for (std::size_t i = 0; i < 4; ++i) {
        SCOPED_TRACE(::testing::Message() << "joint " << i);
        expectPointNear(expected[i], actual[i], tol);
    }
}

TEST(FlagLeanJointsTest, ShareZeroIsTheFlagCarry) {
    for (LeanCase const& c : leanCases()) {
        std::array<Vec3<Length>, 4> const carry =
            armForward(c.root, c.chest, armKeyframeDirections(ArmKeyframe::k_flag_carry, c.suit, 1),
                       c.lengths, 3);
        for (Vec3<Length> const& grip : jointsGrips(c)) {
            expectJointsNear(carry, leanJoints(c, grip, leanAt(c, grip), 0.0), 1e-9 * mm);
        }
    }
}

TEST(FlagLeanJointsTest, ShareOneWithoutALeanIsTheFlagReach) {
    for (LeanCase const& c : leanCases()) {
        for (Vec3<Length> const& grip : jointsGrips(c)) {
            for (double const side : {1.0, -1.0}) {
                expectJointsNear(detail::flagReachJoints(c.root, grip, c.lengths, c.chest),
                                 leanJoints(c, grip, detail::FlagLean{side, 0.0, 0.0}, 1.0),
                                 1e-9 * mm);
            }
        }
    }
}

TEST(FlagLeanJointsTest, EveryShareKeepsTheRootTheLengthsAndSegmentsOneAndTwoInLine) {
    for (LeanCase const& c : leanCases()) {
        for (Vec3<Length> const& grip : jointsGrips(c)) {
            detail::FlagLean const lean = leanAt(c, grip);
            for (int k = 0; k <= 20; ++k) {
                std::array<Vec3<Length>, 4> const j = leanJoints(c, grip, lean, k / 20.0);
                SCOPED_TRACE(::testing::Message() << static_cast<int>(c.suit) << " share " << k);
                EXPECT_EQ(j[0].x.numerical_value_in(mm), c.root.x.numerical_value_in(mm));
                EXPECT_EQ(j[0].y.numerical_value_in(mm), c.root.y.numerical_value_in(mm));
                EXPECT_EQ(j[0].z.numerical_value_in(mm), c.root.z.numerical_value_in(mm));
                for (std::size_t i = 0; i < 3; ++i) {
                    EXPECT_NEAR(magnitude(j[i + 1] - j[i]).numerical_value_in(mm) /
                                    c.lengths[i].numerical_value_in(mm),
                                1.0, 1e-9);
                }
                Vec3<double> const d1 = normalized(j[1] - j[0]);
                Vec3<double> const d2 = normalized(j[2] - j[1]);
                EXPECT_NEAR(magnitude(cross(d1, d2)), 0.0, 1e-9);
                EXPECT_GT(dot(d1, d2), 0.0);
            }
        }
    }
}

TEST(FlagLeanJointsTest, AtShareOneSegmentOneLeansAlongTheDocumentedDirection) {
    for (LeanCase const& c : leanCases()) {
        for (Vec3<Length> const& grip : jointsGrips(c)) {
            detail::FlagLean const lean = leanAt(c, grip);
            Vec3<double> const tilted = c.chest.up * std::cos(lean.sigma) +
                                        c.chest.right * (lean.side * std::sin(lean.sigma));
            Vec3<double> const d =
                tilted * std::cos(lean.omega) + c.chest.forward * std::sin(lean.omega);
            std::array<Vec3<Length>, 4> const j = leanJoints(c, grip, lean, 1.0);
            expectDirectionNear(d, normalized(j[1] - j[0]), 1e-9);
        }
    }
}

double largestJointStepMm(std::array<Vec3<Length>, 4> const& a,
                          std::array<Vec3<Length>, 4> const& b) {
    double largest = 0.0;
    for (std::size_t i = 0; i < 4; ++i) {
        largest = std::max(largest, magnitude(a[i] - b[i]).numerical_value_in(mm));
    }
    return largest;
}

TEST(FlagLeanJointsTest, TheJointsMoveContinuouslyWithTheShare) {
    for (LeanCase const& c : leanCases()) {
        for (Vec3<Length> const& grip : jointsGrips(c)) {
            detail::FlagLean const lean = leanAt(c, grip);
            auto const largest_step = [&](int steps) {
                double largest = 0.0;
                std::array<Vec3<Length>, 4> previous = leanJoints(c, grip, lean, 0.0);
                for (int k = 1; k <= steps; ++k) {
                    std::array<Vec3<Length>, 4> const j =
                        leanJoints(c, grip, lean, static_cast<double>(k) / steps);
                    largest = std::max(largest, largestJointStepMm(previous, j));
                    previous = j;
                }
                return largest;
            };
            EXPECT_LE(largest_step(1000), largest_step(100) / 5.0) << static_cast<int>(c.suit);
        }
    }
}

}  // namespace
}  // namespace unbound
