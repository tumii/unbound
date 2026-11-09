#include "src/unbound/animation/arm_reach.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// detail::flagReachJoints and detail::flagPullInShare, from their Doxygen in arm_reach.hpp.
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

}  // namespace
}  // namespace unbound
