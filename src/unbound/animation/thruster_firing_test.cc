#include "src/unbound/animation/thruster_firing.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/thruster_clearance.hpp"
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

void expectDirNear(Vec3<double> const& expected, Vec3<double> const& actual, double tol = 1e-9) {
    EXPECT_NEAR(expected.x, actual.x, tol);
    EXPECT_NEAR(expected.y, actual.y, tol);
    EXPECT_NEAR(expected.z, actual.z, tol);
}

TEST(ThrusterIdleAxisTest, IsUnitAndMirroredAcrossSides) {
    for (ThrusterRole const role : k_roles) {
        SCOPED_TRACE(static_cast<int>(role));
        Vec3<double> const left = thrusterIdleAxis(role, ThrusterSide::k_left);
        Vec3<double> const right = thrusterIdleAxis(role, ThrusterSide::k_right);
        EXPECT_NEAR(magnitude(left), 1.0, k_tol);
        EXPECT_NEAR(magnitude(right), 1.0, k_tol);
        expectDirNear(Vec3<double>{-right.x, right.y, right.z}, left, k_tol);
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

// --- thrusterFlameRadiusMm ---

TEST(ThrusterFlameRadiusTest, IsTheOutletShareOfThePodRadiusAtTheOutletAndNarrowerThanTheBall) {
    for (int const r : {20, 35, 45}) {
        double const outlet = k_pod_outlet_radius_share * r;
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
    double const outlet = k_pod_outlet_radius_share * 40.0;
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

// A lower main touches the pack (its mount, tested on the flame's axis only): straight down
// clears.
TEST(ExhaustClearsBodyTest, ALowerMainExhaustingStraightDownClears) {
    for (suit::SuitType const suit : k_suits) {
        BodyLandmarks const land = bodyLandmarks(suitGeometry(suit).body_proportions);
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            if (pods[i].role != ThrusterRole::k_main ||
                pods[i].center.forward != land.backpack_forward) {
                continue;
            }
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

// A longer flame never clears where a shorter one does not (lengths 0, 500 and 3000 mm on the
// 124 directions of {-2..2}^3), and some flame of the suits' pods is clear at its outlet but
// blocked further out.
TEST(ExhaustClearsBodyTest, ALongerFlameNeverClearsMore) {
    int outlet_clear_but_blocked = 0;
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            for (Vec3<double> const& e : latticeDirections()) {
                bool const at_outlet = exhaustClearsBody(suit, i, e, 0.0 * mm);
                bool const middle = exhaustClearsBody(suit, i, e, 500.0 * mm);
                bool const longer = exhaustClearsBody(suit, i, e, k_long);
                if (middle) EXPECT_TRUE(at_outlet) << suit::name(suit) << " " << i;
                if (longer) EXPECT_TRUE(middle) << suit::name(suit) << " " << i;
                if (at_outlet && !longer) ++outlet_clear_but_blocked;
            }
        }
    }
    EXPECT_GT(outlet_clear_but_blocked, 0);
}

// --- smoke: sim -> debug thrust -> presentation rule, the path addThrusters takes ---

// The wanted exhaust, in the chest bone's axes of the torso pose addThrusters uses, of a single
// agent of `suit` stepped through the real sim for `ticks` ticks with the jet held and no move.
Vec3<double> jettingWantedExhaust(suit::SuitType suit, int ticks) {
    GameMap const map = flatFloor();
    constexpr std::uint64_t k_agent = 3;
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
    in.controls.thrust_z = 1;
    in.controls.view_yaw = yawToQuantum(35.0 * k_pi / 180.0);
    std::vector<AgentDebugSample> debug;
    for (int tick = 0; tick < ticks; ++tick) {
        in.controls.tick = world.tick + k_physics_tick_ns * ns;
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        world = stepWorld(world, wi, map, nullptr, nullptr, &debug);
    }
    EXPECT_EQ(world.agents.size(), 1u);
    PlayerState const& stepped = world.agents.front();
    Vec3d const thrust = agentDebugOf(debug, k_agent).thrust_accel;
    Vec3<double> const t{thrust.x, thrust.y, thrust.z};
    EXPECT_GT(magnitude(t), 0.0);
    Vec3<double> const wanted_world = -normalized(t);
    SkeletonPose const torso = torsoSkeletonPose(
        stepped, aimDirFromYawPitch(yawFromQuantum(stepped.look.view_yaw), 0.0), {});
    BoneFrame const& f = torso.bones[toUnderlying(Bone::k_chest)];
    return normalized(Vec3<double>{dot(wanted_world, f.right), dot(wanted_world, f.forward),
                                   dot(wanted_world, f.up)});
}

// Every main and every k_shoulder / k_shoulder_flank pod fires for `wanted`, within the fire
// cone, exactly along `wanted` where its cell is clear.
void expectMainsAndShouldersFire(suit::SuitType suit, ThrusterClearance const& table,
                                 Vec3<double> const& wanted) {
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    double const cone = std::cos(radiansOf(k_thruster_fire_cone));
    int checked = 0;
    for (std::size_t i = 0; i < pods.size(); ++i) {
        ThrusterRole const role = pods[i].role;
        if (role != ThrusterRole::k_main && role != ThrusterRole::k_shoulder &&
            role != ThrusterRole::k_shoulder_flank) {
            continue;
        }
        SCOPED_TRACE(i);
        ++checked;
        ThrusterAim const aim = thrusterAim(table, suit, i, wanted);
        EXPECT_TRUE(aim.fires);
        EXPECT_GE(dot(aim.exhaust, wanted), cone - 1e-12);
        if (table.clear[i].test(thrusterClearanceCell(wanted))) {
            EXPECT_EQ(aim.exhaust.x, wanted.x);
            EXPECT_EQ(aim.exhaust.y, wanted.y);
            EXPECT_EQ(aim.exhaust.z, wanted.z);
        }
    }
    EXPECT_GT(checked, 0);
}

TEST(ThrusterAimSmokeTest, JettingUpFiresEveryMainAndShoulderPodWithinTheCone) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        ThrusterClearance const table = buildThrusterClearance(suit, k_long);
        expectMainsAndShouldersFire(suit, table, jettingWantedExhaust(suit, 30));
    }
}

}  // namespace
}  // namespace unbound
