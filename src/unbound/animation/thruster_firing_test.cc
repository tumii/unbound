#include "src/unbound/animation/thruster_firing.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <random>
#include <span>
#include <utility>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/agent_input.hpp"
#include "src/unbound/physics/movement_constraint.hpp"
#include "src/unbound/physics/player_debug.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"

namespace unbound {
namespace {

TEST(ThrusterAimTest, AMainFiresStraightDownForUpwardThrust) {
    for (ThrusterSide const side : {ThrusterSide::k_left, ThrusterSide::k_right}) {
        ThrusterAim const aim =
            thrusterAim(ThrusterRole::k_main, side, Vec3<double>{0.0, 0.0, -1.0});
        EXPECT_TRUE(aim.fires);
        EXPECT_DOUBLE_EQ(aim.exhaust.z, -1.0);
    }
}

// A shoulder pod exhausts only to its own side: wanting the exhaust toward -right turns the right
// pod off and leaves the left one firing straight out.
TEST(ThrusterAimTest, AShoulderPodIsOffWhenTheExhaustIsWantedTowardTheOtherSide) {
    Vec3<double> const toward_left{-1.0, 0.0, 0.0};
    EXPECT_FALSE(thrusterAim(ThrusterRole::k_shoulder, ThrusterSide::k_right, toward_left).fires);
    ThrusterAim const left =
        thrusterAim(ThrusterRole::k_shoulder, ThrusterSide::k_left, toward_left);
    EXPECT_TRUE(left.fires);
    EXPECT_DOUBLE_EQ(left.exhaust.x, -1.0);
}

// The mirror image: wanting the exhaust toward +right turns the left pod off.
TEST(ThrusterAimTest, TheMirrorShoulderPodIsOffForTheMirroredWish) {
    Vec3<double> const toward_right{1.0, 0.0, 0.0};
    EXPECT_FALSE(thrusterAim(ThrusterRole::k_shoulder, ThrusterSide::k_left, toward_right).fires);
    EXPECT_TRUE(thrusterAim(ThrusterRole::k_shoulder, ThrusterSide::k_right, toward_right).fires);
}

// A boot pod never exhausts upward: thrusting straight down leaves it off.
TEST(ThrusterAimTest, BootPodsAreOffWhenThrustingStraightDown) {
    Vec3<double> const up{0.0, 0.0, 1.0};
    for (ThrusterSide const side : {ThrusterSide::k_left, ThrusterSide::k_right}) {
        EXPECT_FALSE(thrusterAim(ThrusterRole::k_boot_shin, side, up).fires);
        EXPECT_FALSE(thrusterAim(ThrusterRole::k_boot_ankle, side, up).fires);
    }
}

// The half-space boundary `o = 0` counts as inside: straight back fires for a shoulder pod on
// either side and comes back unchanged.
TEST(ThrusterAimTest, TheOutwardBoundaryCountsAsInside) {
    Vec3<double> const back{0.0, -1.0, 0.0};
    for (ThrusterSide const side : {ThrusterSide::k_left, ThrusterSide::k_right}) {
        ThrusterAim const aim = thrusterAim(ThrusterRole::k_shoulder, side, back);
        EXPECT_TRUE(aim.fires);
        EXPECT_DOUBLE_EQ(aim.exhaust.y, -1.0);
    }
}

// --- PLAN-thruster-pods test contract ---

constexpr std::array<ThrusterRole, 6> k_roles = {
    ThrusterRole::k_main,           ThrusterRole::k_shoulder,  ThrusterRole::k_shoulder_top,
    ThrusterRole::k_shoulder_flank, ThrusterRole::k_boot_shin, ThrusterRole::k_boot_ankle};
constexpr std::array<ThrusterSide, 2> k_sides = {ThrusterSide::k_left, ThrusterSide::k_right};
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr double k_tol = 1e-12;
constexpr double k_pi = std::numbers::pi;

double sigmaOf(ThrusterSide side) { return side == ThrusterSide::k_left ? -1.0 : 1.0; }

double radiansOf(DegreeI32 angle) {
    return static_cast<double>(angle.numerical_value_in(deg)) * k_pi / 180.0;
}

// A direction given as (outward, forward, up) for a pod on `side`, in the bone's axes.
Vec3<double> outward(ThrusterSide side, double o, double f, double u) {
    return normalized(Vec3<double>{sigmaOf(side) * o, f, u});
}

void expectDirNear(Vec3<double> const& expected, Vec3<double> const& actual, double tol = 1e-9) {
    EXPECT_NEAR(expected.x, actual.x, tol);
    EXPECT_NEAR(expected.y, actual.y, tol);
    EXPECT_NEAR(expected.z, actual.z, tol);
}

void expectFiresAlong(ThrusterRole role, ThrusterSide side, Vec3<double> const& wanted,
                      Vec3<double> const& exhaust) {
    SCOPED_TRACE(::testing::Message()
                 << "role " << static_cast<int>(role) << " side " << static_cast<int>(side));
    ThrusterAim const aim = thrusterAim(role, side, wanted);
    EXPECT_TRUE(aim.fires);
    expectDirNear(exhaust, aim.exhaust);
}

void expectIdle(ThrusterRole role, ThrusterSide side, Vec3<double> const& wanted) {
    SCOPED_TRACE(::testing::Message()
                 << "role " << static_cast<int>(role) << " side " << static_cast<int>(side));
    ThrusterAim const aim = thrusterAim(role, side, wanted);
    EXPECT_FALSE(aim.fires);
    expectDirNear(thrusterIdleAxis(role, side), aim.exhaust, k_tol);
}

TEST(ThrusterIdleAxisTest, IsUnitMirroredAcrossSidesAndAimsAtItselfFiring) {
    for (ThrusterRole const role : k_roles) {
        SCOPED_TRACE(static_cast<int>(role));
        Vec3<double> const left = thrusterIdleAxis(role, ThrusterSide::k_left);
        Vec3<double> const right = thrusterIdleAxis(role, ThrusterSide::k_right);
        EXPECT_NEAR(magnitude(left), 1.0, k_tol);
        EXPECT_NEAR(magnitude(right), 1.0, k_tol);
        expectDirNear(Vec3<double>{-right.x, right.y, right.z}, left, k_tol);
        for (ThrusterSide const side : k_sides) {
            Vec3<double> const idle = thrusterIdleAxis(role, side);
            ThrusterAim const aim = thrusterAim(role, side, idle);
            EXPECT_TRUE(aim.fires);
            expectDirNear(idle, aim.exhaust, k_tol);
        }
    }
}

TEST(ThrusterIdleAxisTest, EachRolesIdleAxisIsItsDocumentedDirection) {
    double const gamma = radiansOf(k_boot_shin_back_tilt);
    for (ThrusterSide const side : k_sides) {
        double const s = sigmaOf(side);
        expectDirNear({0, 0, -1}, thrusterIdleAxis(ThrusterRole::k_main, side), k_tol);
        expectDirNear({0, 0, -1}, thrusterIdleAxis(ThrusterRole::k_boot_ankle, side), k_tol);
        expectDirNear({s, 0, 0}, thrusterIdleAxis(ThrusterRole::k_shoulder, side), k_tol);
        expectDirNear({s, 0, 0}, thrusterIdleAxis(ThrusterRole::k_shoulder_flank, side), k_tol);
        expectDirNear({0, 0, 1}, thrusterIdleAxis(ThrusterRole::k_shoulder_top, side), k_tol);
        expectDirNear({0, -std::sin(gamma), -std::cos(gamma)},
                      thrusterIdleAxis(ThrusterRole::k_boot_shin, side), k_tol);
    }
}

// Class (a): a wanted exhaust strictly inside the role's allowed set comes back and fires.
TEST(ThrusterAimTest, AWantedExhaustInsideTheRolesSetComesBackAndFires) {
    double const delta = radiansOf(k_main_min_down_tilt);
    double const gamma = radiansOf(k_boot_shin_back_tilt);
    for (ThrusterSide const side : k_sides) {
        // Halfway between the wedge rays, leaning back.
        Vec3<double> const main =
            outward(side, std::cos(delta) / 2.0, -0.3, (-1.0 - std::sin(delta)) / 2.0);
        Vec3<double> const shin =
            outward(side, 0.2, (-1.0 - std::sin(gamma)) / 2.0, -std::cos(gamma) / 2.0);
        std::array<std::pair<ThrusterRole, Vec3<double>>, 7> const inside = {{
            {ThrusterRole::k_main, main},
            {ThrusterRole::k_shoulder, outward(side, 0.5, 0.4, 0.6)},
            {ThrusterRole::k_shoulder, outward(side, 0.5, -0.4, -0.6)},
            {ThrusterRole::k_shoulder_top, outward(side, 0.3, 0.7, 0.4)},
            {ThrusterRole::k_shoulder_flank, outward(side, 0.6, -0.3, -0.5)},
            {ThrusterRole::k_boot_shin, shin},
            {ThrusterRole::k_boot_ankle, outward(side, 0.5, 0.6, -0.3)},
        }};
        for (auto const& [role, wanted] : inside) expectFiresAlong(role, side, wanted, wanted);
    }
}

// Class (b): outside the set, a projection whose cosine reaches the threshold fires along the
// normalised projection.
TEST(ThrusterAimTest, AnOutsideWishWithAWideEnoughProjectionFiresAlongTheProjection) {
    double const delta = radiansOf(k_main_min_down_tilt);
    double const gamma = radiansOf(k_boot_shin_back_tilt);
    for (ThrusterSide const side : k_sides) {
        double const s = sigmaOf(side);
        // f clamped to 0.
        expectFiresAlong(ThrusterRole::k_main, side, outward(side, 0.0, 0.6, -0.8), {0, 0, -1});
        // (o, u) beyond the out-and-down ray lands on it.
        expectFiresAlong(ThrusterRole::k_main, side, outward(side, 1.0, 0.0, 0.2),
                         {s * std::cos(delta), 0, -std::sin(delta)});
        // The carve drops the downward part of a forward-and-down wish.
        expectFiresAlong(ThrusterRole::k_shoulder, side, outward(side, 0.0, 0.8, -0.6), {0, 1, 0});
        // Inward clamped to 0.
        expectFiresAlong(ThrusterRole::k_shoulder, side, outward(side, -0.3, 0.0, 0.9), {0, 0, 1});
        expectFiresAlong(ThrusterRole::k_shoulder_top, side, outward(side, 0.0, 0.9, -0.4),
                         {0, 1, 0});
        expectFiresAlong(ThrusterRole::k_shoulder_flank, side, outward(side, 1.0, 1.0, 0.0),
                         {s, 0, 0});
        // Straight down lands on the back-and-down ray.
        expectFiresAlong(ThrusterRole::k_boot_shin, side, outward(side, 0.0, 0.0, -1.0),
                         {0, -std::sin(gamma), -std::cos(gamma)});
        expectFiresAlong(ThrusterRole::k_boot_ankle, side, outward(side, 0.0, 0.5, 0.5), {0, 1, 0});
    }
}

// Class (c): a projection whose cosine stays below the threshold gives the idle axis, not firing.
TEST(ThrusterAimTest, AProjectionBelowTheFiringCosineIdles) {
    for (ThrusterSide const side : k_sides) {
        expectIdle(ThrusterRole::k_main, side, outward(side, 0.0, 0.98, -0.2));
        expectIdle(ThrusterRole::k_shoulder_top, side, outward(side, 0.0, 0.2, -1.0));
        expectIdle(ThrusterRole::k_shoulder_flank, side, outward(side, 0.1, 1.0, 0.0));
        expectIdle(ThrusterRole::k_boot_ankle, side, outward(side, 0.0, 0.2, 1.0));
        expectIdle(ThrusterRole::k_shoulder, side, outward(side, -1.0, 0.0, 0.2));
    }
}

// Class (d): a zero projection gives the idle axis, not firing.
TEST(ThrusterAimTest, AZeroProjectionIdles) {
    for (ThrusterSide const side : k_sides) {
        expectIdle(ThrusterRole::k_shoulder, side, outward(side, -1.0, 0.0, 0.0));
        expectIdle(ThrusterRole::k_main, side, Vec3<double>{0.0, 0.0, 1.0});
        expectIdle(ThrusterRole::k_shoulder_top, side, outward(side, -0.6, 0.0, -0.8));
        expectIdle(ThrusterRole::k_shoulder_flank, side, outward(side, -0.6, 0.8, 0.0));
        expectIdle(ThrusterRole::k_boot_shin, side, outward(side, 0.0, 1.0, 0.0));
        expectIdle(ThrusterRole::k_boot_ankle, side, outward(side, -0.6, 0.0, 0.8));
    }
}

TEST(ThrusterAimTest, HalfSpaceBoundariesCountAsInside) {
    for (ThrusterSide const side : k_sides) {
        // o = 0.
        for (ThrusterRole const role :
             {ThrusterRole::k_shoulder, ThrusterRole::k_shoulder_top,
              ThrusterRole::k_shoulder_flank, ThrusterRole::k_boot_ankle}) {
            Vec3<double> const back_up =
                outward(side, 0.0, -0.6, role == ThrusterRole::k_boot_ankle ? -0.8 : 0.8);
            expectFiresAlong(role, side, back_up, back_up);
        }
        // u = 0.
        Vec3<double> const out = outward(side, 1.0, 0.0, 0.0);
        expectFiresAlong(ThrusterRole::k_shoulder_top, side, out, out);
        expectFiresAlong(ThrusterRole::k_boot_ankle, side, out, out);
        // f = 0.
        expectFiresAlong(ThrusterRole::k_shoulder_flank, side, out, out);
        Vec3<double> const down{0.0, 0.0, -1.0};
        expectFiresAlong(ThrusterRole::k_main, side, down, down);
    }
}

TEST(ThrusterAimTest, TheShoulderCarveAppliesOnlyWhenStrictlyForwardAndDown) {
    for (ThrusterSide const side : k_sides) {
        // f > 0, u = 0: no carve.
        expectFiresAlong(ThrusterRole::k_shoulder, side, {0, 1, 0}, {0, 1, 0});
        // f = 0, u < 0: no carve.
        expectFiresAlong(ThrusterRole::k_shoulder, side, {0, 0, -1}, {0, 0, -1});
        // f > 0, u < 0 by a hair: the downward part goes, and the remaining forward sliver is too
        // narrow to fire.
        expectIdle(ThrusterRole::k_shoulder, side, outward(side, 0.0, 1e-3, -1.0));
    }
}

TEST(ThrusterAimTest, WedgeBoundaryRaysAreInside) {
    double const delta = radiansOf(k_main_min_down_tilt);
    double const gamma = radiansOf(k_boot_shin_back_tilt);
    for (ThrusterSide const side : k_sides) {
        double const s = sigmaOf(side);
        Vec3<double> const out_down{s * std::cos(delta), 0.0, -std::sin(delta)};
        expectFiresAlong(ThrusterRole::k_main, side, out_down, out_down);
        Vec3<double> const back{0.0, -1.0, 0.0};
        expectFiresAlong(ThrusterRole::k_boot_shin, side, back, back);
        Vec3<double> const back_down{0.0, -std::sin(gamma), -std::cos(gamma)};
        expectFiresAlong(ThrusterRole::k_boot_shin, side, back_down, back_down);
    }
}

// The projection of (0, c, -sqrt(1 - c^2)) for a top pod is (0, 1, 0), whose cosine with the wish
// is exactly c.
TEST(ThrusterAimTest, ACosineExactlyAtTheThresholdFiresAndJustBelowItDoesNot) {
    double const c = k_thruster_min_fire_cos;
    for (ThrusterSide const side : k_sides) {
        expectFiresAlong(ThrusterRole::k_shoulder_top, side, {0.0, c, -std::sqrt(1.0 - (c * c))},
                         {0, 1, 0});
        double const below = c - 1e-9;
        expectIdle(ThrusterRole::k_shoulder_top, side,
                   {0.0, below, -std::sqrt(1.0 - (below * below))});
    }
}

// The five worked cases of the plan's "Ranges and aim", each given by its wanted exhaust `w`.
TEST(ThrusterAimWorkedCasesTest, WantedExhaustStraightDownFiresEveryPodButTheTopPodsDownward) {
    double const gamma = radiansOf(k_boot_shin_back_tilt);
    Vec3<double> const w{0.0, 0.0, -1.0};
    for (ThrusterSide const side : k_sides) {
        for (ThrusterRole const role :
             {ThrusterRole::k_main, ThrusterRole::k_shoulder, ThrusterRole::k_shoulder_flank,
              ThrusterRole::k_boot_ankle}) {
            expectFiresAlong(role, side, w, w);
        }
        expectFiresAlong(ThrusterRole::k_boot_shin, side, w,
                         {0, -std::sin(gamma), -std::cos(gamma)});
        EXPECT_FALSE(thrusterAim(ThrusterRole::k_shoulder_top, side, w).fires);
    }
}

TEST(ThrusterAimWorkedCasesTest, WantedExhaustTowardPlusRightFiresOnlyTheRightPods) {
    double const delta = radiansOf(k_main_min_down_tilt);
    Vec3<double> const w{1.0, 0.0, 0.0};
    for (ThrusterRole const role : k_roles) {
        EXPECT_FALSE(thrusterAim(role, ThrusterSide::k_left, w).fires) << static_cast<int>(role);
    }
    expectFiresAlong(ThrusterRole::k_main, ThrusterSide::k_right, w,
                     {std::cos(delta), 0, -std::sin(delta)});
    for (ThrusterRole const role : k_roles) {
        if (role == ThrusterRole::k_main) continue;
        expectFiresAlong(role, ThrusterSide::k_right, w, w);
    }
}

TEST(ThrusterAimWorkedCasesTest, WantedExhaustForwardAndDownFiresShouldersForwardAndMainsDown) {
    Vec3<double> const w = normalized(Vec3<double>{0.0, 1.0, -1.0});
    for (ThrusterSide const side : k_sides) {
        expectFiresAlong(ThrusterRole::k_main, side, w, {0, 0, -1});
        expectFiresAlong(ThrusterRole::k_shoulder, side, w, {0, 1, 0});
        expectFiresAlong(ThrusterRole::k_shoulder_top, side, w, {0, 1, 0});
        expectFiresAlong(ThrusterRole::k_shoulder_flank, side, w, {0, 0, -1});
    }
}

TEST(ThrusterAimWorkedCasesTest, WantedExhaustStraightBackFiresEveryPodStraightBack) {
    Vec3<double> const w{0.0, -1.0, 0.0};
    for (ThrusterSide const side : k_sides) {
        for (ThrusterRole const role : k_roles) expectFiresAlong(role, side, w, w);
    }
}

TEST(ThrusterAimWorkedCasesTest, WantedExhaustStraightUpFiresOnlyTheShoulderRolesUpward) {
    Vec3<double> const w{0.0, 0.0, 1.0};
    for (ThrusterSide const side : k_sides) {
        for (ThrusterRole const role :
             {ThrusterRole::k_main, ThrusterRole::k_boot_shin, ThrusterRole::k_boot_ankle}) {
            EXPECT_FALSE(thrusterAim(role, side, w).fires) << static_cast<int>(role);
        }
        for (ThrusterRole const role : {ThrusterRole::k_shoulder, ThrusterRole::k_shoulder_top,
                                        ThrusterRole::k_shoulder_flank}) {
            expectFiresAlong(role, side, w, w);
        }
    }
}

TEST(ThrusterAimTest, TheLeftResultIsTheMirroredRightResult) {
    std::mt19937 rng(20261001U);
    std::normal_distribution<double> normal(0.0, 1.0);
    for (int n = 0; n < 500; ++n) {
        Vec3<double> const w = normalized(Vec3<double>{normal(rng), normal(rng), normal(rng)});
        Vec3<double> const mirrored{-w.x, w.y, w.z};
        for (ThrusterRole const role : k_roles) {
            ThrusterAim const left = thrusterAim(role, ThrusterSide::k_left, w);
            ThrusterAim const right = thrusterAim(role, ThrusterSide::k_right, mirrored);
            EXPECT_EQ(left.fires, right.fires) << n << " role " << static_cast<int>(role);
            expectDirNear({-right.exhaust.x, right.exhaust.y, right.exhaust.z}, left.exhaust,
                          k_tol);
        }
    }
}

// --- thrusterFlameRadiusMm ---

TEST(ThrusterFlameRadiusTest, IsTheOutletShareOfThePodRadiusAtTheOutletAndNarrowerThanTheBall) {
    for (int const r : {20, 35, 45}) {
        double const outlet = k_thruster_flame_outlet_radius_share * r;
        EXPECT_DOUBLE_EQ(thrusterFlameRadiusMm(r * mm, 0.0, 400.0), outlet);
        EXPECT_LT(thrusterFlameRadiusMm(r * mm, 0.0, 400.0), static_cast<double>(r));
        EXPECT_GT(thrusterFlameRadiusMm(r * mm, 0.0, 400.0), 0.0);
    }
}

TEST(ThrusterFlameRadiusTest, NarrowsLinearlyToZeroAtTheApex) {
    double const length = 400.0;
    double const outlet = thrusterFlameRadiusMm(40 * mm, 0.0, length);
    EXPECT_NEAR(thrusterFlameRadiusMm(40 * mm, length / 2.0, length), outlet / 2.0, 1e-12);
    EXPECT_NEAR(thrusterFlameRadiusMm(40 * mm, length / 4.0, length), outlet * 0.75, 1e-12);
    EXPECT_DOUBLE_EQ(thrusterFlameRadiusMm(40 * mm, length, length), 0.0);
    double previous = outlet;
    for (double along = 10.0; along <= length; along += 10.0) {
        double const now = thrusterFlameRadiusMm(40 * mm, along, length);
        EXPECT_LT(now, previous) << along;
        previous = now;
    }
}

TEST(ThrusterFlameRadiusTest, IsClampedBetweenZeroAndTheOutletRadius) {
    double const outlet = thrusterFlameRadiusMm(40 * mm, 0.0, 400.0);
    EXPECT_DOUBLE_EQ(thrusterFlameRadiusMm(40 * mm, -100.0, 400.0), outlet);
    EXPECT_DOUBLE_EQ(thrusterFlameRadiusMm(40 * mm, 900.0, 400.0), 0.0);
}

TEST(ThrusterFlameRadiusTest, ANonPositiveLengthGivesTheOutletRadiusEverywhere) {
    double const outlet = k_thruster_flame_outlet_radius_share * 40.0;
    for (double const length : {0.0, -50.0}) {
        for (double const along : {-10.0, 0.0, 10.0, 1000.0}) {
            EXPECT_DOUBLE_EQ(thrusterFlameRadiusMm(40 * mm, along, length), outlet);
        }
    }
}

// --- exhaustClearsBody ---

MilliMeterF64 const k_long = 3000.0 * mm;

Vec3<double> pointOf(FrameOffsetMm const& o) {
    return {static_cast<double>(o.right.numerical_value_in(mm)),
            static_cast<double>(o.forward.numerical_value_in(mm)),
            static_cast<double>(o.up.numerical_value_in(mm))};
}

TEST(ExhaustClearsBodyTest, AMainExhaustingStraightDownClears) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            if (pods[i].role != ThrusterRole::k_main) continue;
            EXPECT_TRUE(exhaustClearsBody(suit, i, {0.0, 0.0, -1.0}, k_long))
                << suit::name(suit) << " " << i;
        }
    }
}

// The raised mains sit on the pack's rear face above its bottom: forward runs into the pack.
TEST(ExhaustClearsBodyTest, ARaisedMainExhaustingStraightForwardDoesNotClear) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    BodyLandmarks const land = bodyLandmarks(suitGeometry(suit).body_proportions);
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    int raised = 0;
    for (std::size_t i = 0; i < pods.size(); ++i) {
        if (pods[i].role != ThrusterRole::k_main || pods[i].center.forward != land.backpack_rear) {
            continue;
        }
        ++raised;
        EXPECT_FALSE(exhaustClearsBody(suit, i, {0.0, 1.0, 0.0}, k_long)) << i;
    }
    EXPECT_GT(raised, 0);
}

// The heavy's lower outer main exhausting toward the raised outer main's centre does not clear.
TEST(ExhaustClearsBodyTest, AnotherPodOnTheAxisBlocks) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    BodyLandmarks const land = bodyLandmarks(suitGeometry(suit).body_proportions);
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    // Right twins of the mains: the outermost lower and the outermost raised.
    std::size_t lower = pods.size();
    std::size_t raised = pods.size();
    for (std::size_t i = 0; i < pods.size(); ++i) {
        ThrusterGeometry const& p = pods[i];
        if (p.role != ThrusterRole::k_main || p.side != ThrusterSide::k_right) continue;
        std::size_t& slot = p.center.forward == land.backpack_rear ? raised : lower;
        if (slot == pods.size() || p.center.right > pods[slot].center.right) slot = i;
    }
    ASSERT_LT(lower, pods.size());
    ASSERT_LT(raised, pods.size());
    Vec3<double> const toward =
        normalized(pointOf(pods[raised].center) - pointOf(pods[lower].center));
    EXPECT_FALSE(exhaustClearsBody(suit, lower, toward, k_long));
}

std::vector<Vec3<double>> latticeDirections() {
    std::vector<Vec3<double>> directions;
    for (int x = -2; x <= 2; ++x) {
        for (int y = -2; y <= 2; ++y) {
            for (int z = -2; z <= 2; ++z) {
                if (x == 0 && y == 0 && z == 0) continue;
                directions.push_back(normalized(Vec3<double>{
                    static_cast<double>(x), static_cast<double>(y), static_cast<double>(z)}));
            }
        }
    }
    return directions;
}

// Length 0 tests the outlet point only, so any length below one sample step agrees with it, a
// longer flame never clears where a shorter one does not, and some flame of the suit's pods is
// clear at its outlet but blocked further out.
TEST(ExhaustClearsBodyTest, LengthZeroChecksOnlyTheOutletPointAndLongerNeverClearsMore) {
    int outlet_clear_but_blocked = 0;
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            for (Vec3<double> const& e : latticeDirections()) {
                bool const at_outlet = exhaustClearsBody(suit, i, e, 0.0 * mm);
                EXPECT_EQ(exhaustClearsBody(suit, i, e, 9.0 * mm), at_outlet)
                    << suit::name(suit) << " " << i;
                bool const longer = exhaustClearsBody(suit, i, e, k_long);
                if (longer) EXPECT_TRUE(at_outlet) << suit::name(suit) << " " << i;
                if (at_outlet && !longer) ++outlet_clear_but_blocked;
            }
        }
    }
    EXPECT_GT(outlet_clear_but_blocked, 0);
}

// Criterion 4: every firing aim of every pod, for the 124 directions of {-2..2}^3, clears 3 m;
// so does every idle axis.
TEST(ExhaustClearsBodyTest, EveryFiringAimAndEveryIdleAxisOfEveryPodClears) {
    std::vector<Vec3<double>> const directions = latticeDirections();
    ASSERT_EQ(directions.size(), 124u);
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " pod " << i);
            EXPECT_TRUE(
                exhaustClearsBody(suit, i, thrusterIdleAxis(pods[i].role, pods[i].side), k_long));
            for (Vec3<double> const& w : directions) {
                ThrusterAim const aim = thrusterAim(pods[i].role, pods[i].side, w);
                if (!aim.fires) continue;
                EXPECT_TRUE(exhaustClearsBody(suit, i, aim.exhaust, k_long))
                    << "w " << w.x << " " << w.y << " " << w.z;
            }
        }
    }
}

// --- smoke: sim -> debug thrust -> presentation rule, the path addThrusters takes ---

TEST(ThrusterAimSmokeTest, JettingBackAndUpFiresMainsDownAndShouldersForwardClearOfTheBody) {
    GameMap const map = flatFloor();
    constexpr std::uint64_t k_agent = 3;
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        WorldState world;
        world.constraint = freeHeading();
        PlayerState agent;
        agent.agent_id = k_agent;
        agent.suit_type = suit;
        agent.vitals.energy = suit::describe(suit).energy;
        agent.vitals.armor = suit::describe(suit).armor;
        agent.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 3000 * mm};
        agent.body.prev_position = agent.body.position;
        world.agents.push_back(agent);

        PlayerInputState in;
        in.controls.jet_held = true;
        in.controls.move_back = true;
        in.controls.thrust_z = 1;
        in.controls.view_yaw = yawToQuantum(35.0 * k_pi / 180.0);
        std::vector<AgentDebugSample> debug;
        for (int tick = 0; tick < 20; ++tick) {
            in.controls.tick = world.tick + k_physics_tick_ns * ns;
            WorldInput wi;
            wi.agent_inputs.push_back(AgentInput(in));
            world = stepWorld(world, wi, map, nullptr, nullptr, &debug);
        }
        ASSERT_EQ(world.agents.size(), 1u);
        PlayerState const& stepped = world.agents.front();
        Vec3d const thrust = agentDebugOf(debug, k_agent).thrust_accel;
        Vec3<double> const t{thrust.x, thrust.y, thrust.z};
        ASSERT_GT(magnitude(t), 0.0);
        Vec3<double> const wanted_world = -normalized(t);
        SkeletonPose const torso = torsoSkeletonPose(
            stepped, aimDirFromYawPitch(yawFromQuantum(stepped.look.view_yaw), 0.0), {});

        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        int mains = 0;
        for (std::size_t i = 0; i < pods.size(); ++i) {
            SCOPED_TRACE(i);
            BoneFrame const& f = torso.bones[toUnderlying(thrusterBone(pods[i]))];
            Vec3<double> const wanted{dot(wanted_world, f.right), dot(wanted_world, f.forward),
                                      dot(wanted_world, f.up)};
            ThrusterAim const aim = thrusterAim(pods[i].role, pods[i].side, wanted);
            switch (pods[i].role) {
                case ThrusterRole::k_main:
                    ++mains;
                    EXPECT_TRUE(aim.fires);
                    EXPECT_LT(aim.exhaust.z, 0.0);
                    EXPECT_LE(aim.exhaust.y, 0.0);
                    break;
                case ThrusterRole::k_shoulder:
                case ThrusterRole::k_shoulder_top:
                    if (aim.fires) EXPECT_GT(aim.exhaust.y, 0.0);
                    break;
                default:
                    break;
            }
            if (aim.fires) EXPECT_TRUE(exhaustClearsBody(suit, i, aim.exhaust, k_long));
        }
        EXPECT_GT(mains, 0);
    }
}

}  // namespace
}  // namespace unbound
