#include "src/unbound/animation/thruster_firing.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/thruster_clearance.hpp"
#include "src/unbound/animation/thruster_housing.hpp"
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
// clears. On the light it is measured, not promised (PLAN-mannequin-skeleton D2): its mains'
// straight-down flame meets the mannequin's pelvis.
TEST(ExhaustClearsBodyTest, ALowerMainExhaustingStraightDownClears) {
    for (suit::SuitType const suit : k_suits) {
        bool const promised = suit != suit::SuitType::k_light;
        BodyLandmarks const land = bodyLandmarks(suitGeometry(suit).body_proportions);
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            if (pods[i].role != ThrusterRole::k_main ||
                pods[i].center.forward != land.backpack_forward) {
                continue;
            }
            bool const clears = exhaustClearsBody(suit, i, {0.0, 0.0, -1.0}, k_long);
            if (!promised) {
                std::printf("[measured] %s lower main %zu straight down clears: %d\n",
                            std::string(suit::name(suit)).c_str(), i, clears ? 1 : 0);
                continue;
            }
            EXPECT_TRUE(clears) << suit::name(suit) << " " << i;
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

// --- PLAN-plate-redesign-second-pass: exhaustClearsBody classes ---

std::size_t rightPodOf(suit::SuitType suit, ThrusterRole role) {
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    for (std::size_t i = 0; i < pods.size(); ++i) {
        if (pods[i].role == role && pods[i].side == ThrusterSide::k_right) return i;
    }
    return pods.size();
}

// A unit direction at `angle_rad` from unit `axis`, tilted toward some perpendicular.
Vec3<double> tiltedFrom(Vec3<double> const& axis, double angle_rad, double spin_rad = 0.0) {
    Vec3<double> const helper =
        std::fabs(axis.x) < 0.9 ? Vec3<double>{1.0, 0.0, 0.0} : Vec3<double>{0.0, 1.0, 0.0};
    Vec3<double> const p = normalized(cross(axis, helper));
    Vec3<double> const q = cross(axis, p);
    Vec3<double> const side = (p * std::cos(spin_rad)) + (q * std::sin(spin_rad));
    return normalized((axis * std::cos(angle_rad)) + (side * std::sin(angle_rad)));
}

// The embedded pods' tilt limit off the housing axis (the outlet disc stays in front of the lip
// plane) and the holder pods' base cone about -idle (PLAN-thruster-housings Part C).
double embeddedTiltLimitRad() {
    return std::atan(k_pod_outlet_depth_share / k_pod_outlet_radius_share);
}

double holderBaseLimitRad() {
    return radiansOf(k_yoke_base_half_angle) +
           std::asin(k_pod_outlet_radius_share / k_housing_recess_share);
}

double holderBossLimitRad() {
    return std::atan(k_pod_outlet_radius_share / k_pod_outlet_depth_share) +
           std::asin(k_yoke_boss_share / k_yoke_reach_share);
}

// An exhaust the pod's own housing blocks never clears: an embedded pod's exhaust more than the
// tilt limit off its idle axis, a holder pod's exhaust inside the base cone about -idle or inside
// a boss cone about +-forward.
TEST(ExhaustClearsBodyTest, AnExhaustIntoThePodsOwnHousingNeverClears) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            Vec3<double> const idle = thrusterIdleAxis(pods[i].role, pods[i].side);
            for (double const spin : {0.0, 1.0, 2.5, 4.0}) {
                if (thrusterHousingKind(pods[i].role) == ThrusterHousingKind::k_embedded) {
                    for (double const off :
                         {embeddedTiltLimitRad() + radiansOf(1 * deg), 1.2, k_pi / 2.0, k_pi}) {
                        EXPECT_FALSE(
                            exhaustClearsBody(suit, i, tiltedFrom(idle, off, spin), k_long))
                            << suit::name(suit) << " " << i << " " << off;
                    }
                    continue;
                }
                for (double const below : {0.0, 0.5, holderBaseLimitRad() - radiansOf(1 * deg)}) {
                    EXPECT_FALSE(exhaustClearsBody(suit, i, tiltedFrom(-idle, below, spin), k_long))
                        << suit::name(suit) << " " << i << " " << below;
                }
                for (Vec3<double> const pivot :
                     {Vec3<double>{0.0, 1.0, 0.0}, Vec3<double>{0.0, -1.0, 0.0}}) {
                    for (double const below : {0.0, holderBossLimitRad() - radiansOf(1 * deg)}) {
                        EXPECT_FALSE(
                            exhaustClearsBody(suit, i, tiltedFrom(pivot, below, spin), k_long))
                            << suit::name(suit) << " " << i << " " << below;
                    }
                }
            }
        }
    }
}

TEST(ExhaustClearsBodyTest, TheLightsRightShoulderPodClearsDownAndOutboard) {
    suit::SuitType const suit = suit::SuitType::k_light;
    std::size_t const i = rightPodOf(suit, ThrusterRole::k_shoulder);
    ASSERT_LT(i, suitThrusters(suit).size());
    EXPECT_TRUE(exhaustClearsBody(suit, i, {0.0, 0.0, -1.0}, k_long));
    EXPECT_TRUE(exhaustClearsBody(suit, i, {1.0, 0.0, 0.0}, k_long));
}

TEST(ExhaustClearsBodyTest, TheLightsRightMainExhaustingForwardIntoTheBodyDoesNotClear) {
    suit::SuitType const suit = suit::SuitType::k_light;
    std::size_t const i = rightPodOf(suit, ThrusterRole::k_main);
    ASSERT_LT(i, suitThrusters(suit).size());
    EXPECT_FALSE(exhaustClearsBody(suit, i, {0.0, 1.0, 0.0}, k_long));
}

TEST(ExhaustClearsBodyTest, TheLightsRightMainExhaustingTowardItsTwinDoesNotClear) {
    suit::SuitType const suit = suit::SuitType::k_light;
    std::size_t const i = rightPodOf(suit, ThrusterRole::k_main);
    ASSERT_LT(i, suitThrusters(suit).size());
    EXPECT_FALSE(exhaustClearsBody(suit, i, {-1.0, 0.0, 0.0}, k_long));
}

// Length 0 still tests the sample at the outlet: the twin main is that close.
TEST(ExhaustClearsBodyTest, ALengthZeroFlameStillTestsItsOutlet) {
    suit::SuitType const suit = suit::SuitType::k_light;
    std::size_t const i = rightPodOf(suit, ThrusterRole::k_main);
    ASSERT_LT(i, suitThrusters(suit).size());
    EXPECT_FALSE(exhaustClearsBody(suit, i, {-1.0, 0.0, 0.0}, 0.0 * mm));
    EXPECT_TRUE(exhaustClearsBody(suit, i, {0.0, 0.0, -1.0}, 0.0 * mm));
}

// --- thrusterClearanceCell / thrusterClearanceCellCenter ---

constexpr std::size_t k_n = k_thruster_clearance_cells_per_edge;

std::size_t faceOf(std::size_t cell) { return cell / (k_n * k_n); }
std::size_t iOf(std::size_t cell) { return (cell / k_n) % k_n; }
std::size_t jOf(std::size_t cell) { return cell % k_n; }

TEST(ThrusterClearanceCellTest, EachAxisDirectionLandsOnItsFace) {
    struct Case {
        Vec3<double> d;
        std::size_t face;
    };
    for (Case const& c :
         {Case{{1.0, 0.2, -0.3}, 0}, Case{{-1.0, 0.2, -0.3}, 1}, Case{{0.2, 1.0, -0.3}, 2},
          Case{{0.2, -1.0, -0.3}, 3}, Case{{0.2, -0.3, 1.0}, 4}, Case{{0.2, -0.3, -1.0}, 5}}) {
        std::size_t const cell = thrusterClearanceCell(c.d);
        EXPECT_LT(cell, k_thruster_clearance_cells);
        EXPECT_EQ(faceOf(cell), c.face) << c.d.x << " " << c.d.y << " " << c.d.z;
    }
}

TEST(ThrusterClearanceCellTest, MinusOneZeroAndPlusOneMapToTheFirstMiddleAndLastIndex) {
    // On face +x, u = y / x and v = z / x; a tie |x| = |y| or |x| = |z| goes to x.
    std::size_t const lo = thrusterClearanceCell({1.0, -1.0, -1.0});
    EXPECT_EQ(faceOf(lo), 0u);
    EXPECT_EQ(iOf(lo), 0u);
    EXPECT_EQ(jOf(lo), 0u);
    std::size_t const mid = thrusterClearanceCell({1.0, 0.0, 0.0});
    EXPECT_EQ(iOf(mid), k_n / 2);
    EXPECT_EQ(jOf(mid), k_n / 2);
    std::size_t const hi = thrusterClearanceCell({1.0, 1.0, 1.0});
    EXPECT_EQ(faceOf(hi), 0u);
    EXPECT_EQ(iOf(hi), k_n - 1);
    EXPECT_EQ(jOf(hi), k_n - 1);
    // A tie |y| = |z| goes to y.
    EXPECT_EQ(faceOf(thrusterClearanceCell({0.0, -1.0, 1.0})), 3u);
}

TEST(ThrusterClearanceCellTest, ScalingTheDirectionKeepsTheCell) {
    for (Vec3<double> const& d : latticeDirections()) {
        std::size_t const cell = thrusterClearanceCell(d);
        EXPECT_EQ(thrusterClearanceCell(d * 0.001), cell);
        EXPECT_EQ(thrusterClearanceCell(d * 1000.0), cell);
    }
}

TEST(ThrusterClearanceCellTest, EveryCentreIsUnitAndRoundTripsToItsCell) {
    for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
        Vec3<double> const centre = thrusterClearanceCellCenter(c);
        EXPECT_NEAR(magnitude(centre), 1.0, 1e-12) << c;
        EXPECT_EQ(thrusterClearanceCell(centre), c);
    }
}

// --- PLAN-plate-redesign-second-pass round 1: the odd grid ---

// The cell of `c`'s centre with x negated.
std::size_t mirrorCell(std::size_t c) {
    Vec3<double> const centre = thrusterClearanceCellCenter(c);
    return thrusterClearanceCell({-centre.x, centre.y, centre.z});
}

TEST(ThrusterClearanceCellTest, TheEdgeIsOddSoEveryFaceAxisIsACellCentre) {
    EXPECT_EQ(k_n % 2, 1u);
    for (Vec3<double> const& axis :
         {Vec3<double>{1, 0, 0}, Vec3<double>{-1, 0, 0}, Vec3<double>{0, 1, 0},
          Vec3<double>{0, -1, 0}, Vec3<double>{0, 0, 1}, Vec3<double>{0, 0, -1}}) {
        expectDirNear(axis, thrusterClearanceCellCenter(thrusterClearanceCell(axis)), 1e-12);
    }
}

TEST(ThrusterClearanceCellTest, NegatingXMapsEveryCellOntoACell) {
    for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
        SCOPED_TRACE(c);
        std::size_t const m = mirrorCell(c);
        ASSERT_LT(m, k_thruster_clearance_cells);
        EXPECT_EQ(mirrorCell(m), c);
        Vec3<double> const centre = thrusterClearanceCellCenter(c);
        expectDirNear({-centre.x, centre.y, centre.z}, thrusterClearanceCellCenter(m), 1e-12);
    }
}

// --- buildThrusterClearance ---

ThrusterClearance const& tableOf(suit::SuitType suit) {
    static std::array<ThrusterClearance, 3> const k_tables = {
        buildThrusterClearance(suit::SuitType::k_light, k_long),
        buildThrusterClearance(suit::SuitType::k_medium, k_long),
        buildThrusterClearance(suit::SuitType::k_heavy, k_long)};
    return k_tables[static_cast<std::size_t>(suit)];
}

TEST(BuildThrusterClearanceTest, CoversExactlyTheSuitsPods) {
    for (suit::SuitType const suit : k_suits) {
        ThrusterClearance const& t = tableOf(suit);
        EXPECT_EQ(t.pods, suitThrusters(suit).size());
        for (std::size_t i = t.pods; i < k_max_thrusters; ++i) {
            EXPECT_TRUE(t.clear[i].none()) << i;
            for (std::uint16_t const n : t.nearest[i]) EXPECT_EQ(n, k_thruster_no_clear_cell);
        }
    }
}

TEST(BuildThrusterClearanceTest, EachBitIsExhaustClearsBodyAtTheCellCentre) {
    for (suit::SuitType const suit : k_suits) {
        ThrusterClearance const& t = tableOf(suit);
        for (std::size_t i = 0; i < t.pods; ++i) {
            for (std::size_t c = i % 7; c < k_thruster_clearance_cells; c += 9) {
                EXPECT_EQ(t.clear[i].test(c),
                          exhaustClearsBody(suit, i, thrusterClearanceCellCenter(c), k_long))
                    << suit::name(suit) << " pod " << i << " cell " << c;
            }
        }
    }
}

// Whether pod `i` of `suit` may have no clear direction on the PLAN-mannequin-skeleton body: the
// heavy's ankle pods, whose every exhaust meets the mannequin's feet or shins (measured, not
// promised, D2).
bool mayBeBlocked(suit::SuitType suit, std::size_t i) {
    return suit == suit::SuitType::k_heavy &&
           suitThrusters(suit)[i].role == ThrusterRole::k_boot_ankle;
}

TEST(BuildThrusterClearanceTest, NearestIsItselfWhenClearElseTheClosestClearCell) {
    for (suit::SuitType const suit : k_suits) {
        ThrusterClearance const& t = tableOf(suit);
        for (std::size_t i = 0; i < t.pods; ++i) {
            SCOPED_TRACE(i);
            if (!t.clear[i].any() && mayBeBlocked(suit, i)) {
                std::printf("[measured] %s pod %zu: no clear cell\n",
                            std::string(suit::name(suit)).c_str(), i);
                continue;
            }
            ASSERT_TRUE(t.clear[i].any()) << suit::name(suit);
            int blocked_checked = 0;
            for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
                std::uint16_t const n = t.nearest[i][c];
                if (t.clear[i].test(c)) {
                    EXPECT_EQ(n, c);
                    continue;
                }
                if (blocked_checked >= 50 || c % 3 != 0) continue;
                ++blocked_checked;
                ASSERT_LT(n, k_thruster_clearance_cells);
                EXPECT_TRUE(t.clear[i].test(n));
                Vec3<double> const centre = thrusterClearanceCellCenter(c);
                double const best = dot(thrusterClearanceCellCenter(n), centre);
                for (std::size_t o = 0; o < k_thruster_clearance_cells; ++o) {
                    if (!t.clear[i].test(o)) continue;
                    EXPECT_LE(dot(thrusterClearanceCellCenter(o), centre), best + 1e-12)
                        << c << " " << o;
                }
            }
        }
    }
}

TEST(BuildThrusterClearanceTest, MirrorPairsHaveMirroredClearBits) {
    for (suit::SuitType const suit : k_suits) {
        ThrusterClearance const& t = tableOf(suit);
        for (std::size_t q = 0; (2 * q) + 1 < t.pods; ++q) {
            for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
                Vec3<double> const centre = thrusterClearanceCellCenter(c);
                std::size_t const m = thrusterClearanceCell({-centre.x, centre.y, centre.z});
                EXPECT_EQ(t.clear[2 * q].test(c), t.clear[(2 * q) + 1].test(m))
                    << suit::name(suit) << " pair " << q << " cell " << c;
            }
        }
    }
}

TEST(BuildThrusterClearanceTest, IsDeterministic) {
    ThrusterClearance const again = buildThrusterClearance(suit::SuitType::k_light, k_long);
    ThrusterClearance const& first = tableOf(suit::SuitType::k_light);
    EXPECT_EQ(again.pods, first.pods);
    EXPECT_EQ(again.clear, first.clear);
    EXPECT_EQ(again.nearest, first.nearest);
}

TEST(BuildThrusterClearanceTest, NearestMirrorsBetweenTwins) {
    for (suit::SuitType const suit : k_suits) {
        ThrusterClearance const& t = tableOf(suit);
        for (std::size_t q = 0; (2 * q) + 1 < t.pods; ++q) {
            for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
                std::uint16_t const a = t.nearest[2 * q][c];
                std::uint16_t const b = t.nearest[(2 * q) + 1][mirrorCell(c)];
                if (b == k_thruster_no_clear_cell) {
                    EXPECT_EQ(a, k_thruster_no_clear_cell);
                    continue;
                }
                EXPECT_EQ(a, mirrorCell(b)) << suit::name(suit) << " pair " << q << " cell " << c;
            }
        }
    }
}

// Among the clear cells of equal (exact) dot with the wanted cell's centre: the larger
// sigma * centre.x, then the lowest index (right pod) or lowest mirror index (left pod).
TEST(BuildThrusterClearanceTest, NearestBreaksExactTiesOutboardThenByIndex) {
    int ties = 0;
    for (suit::SuitType const suit : k_suits) {
        ThrusterClearance const& t = tableOf(suit);
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (std::size_t i = 0; i < t.pods; ++i) {
            double const sigma = sigmaOf(pods[i].side);
            std::vector<std::size_t> clear;
            for (std::size_t o = 0; o < k_thruster_clearance_cells; ++o) {
                if (t.clear[i].test(o)) clear.push_back(o);
            }
            for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
                if (t.clear[i].test(c)) continue;
                Vec3<double> const centre = thrusterClearanceCellCenter(c);
                std::size_t best = k_thruster_clearance_cells;
                double best_dot = 0.0;
                double best_out = 0.0;
                std::size_t best_key = 0;
                int candidates = 0;
                for (std::size_t const o : clear) {
                    Vec3<double> const oc = thrusterClearanceCellCenter(o);
                    double const d = dot(oc, centre);
                    double const out = sigma * oc.x;
                    std::size_t const key = sigma > 0.0 ? o : mirrorCell(o);
                    if (best == k_thruster_clearance_cells || d > best_dot) {
                        best = o;
                        best_dot = d;
                        best_out = out;
                        best_key = key;
                        candidates = 1;
                        continue;
                    }
                    if (d < best_dot) continue;
                    ++candidates;
                    if (out > best_out || (out == best_out && key < best_key)) {
                        best = o;
                        best_out = out;
                        best_key = key;
                    }
                }
                if (candidates > 1) ++ties;
                EXPECT_EQ(t.nearest[i][c], best)
                    << suit::name(suit) << " pod " << i << " cell " << c;
            }
        }
    }
    EXPECT_GT(ties, 0);
}

// --- thrusterAim on hand-made tables ---

ThrusterClearance emptyTable(suit::SuitType suit) {
    ThrusterClearance t;
    t.pods = suitThrusters(suit).size();
    for (auto& row : t.nearest) row.fill(k_thruster_no_clear_cell);
    return t;
}

TEST(ThrusterAimTest, AClearCellFiresExactlyAlongTheWantedExhaust) {
    suit::SuitType const suit = suit::SuitType::k_light;
    Vec3<double> const wanted = normalized(Vec3<double>{0.3, -0.2, -0.9});
    ThrusterClearance t = emptyTable(suit);
    std::size_t const c = thrusterClearanceCell(wanted);
    t.clear[0].set(c);
    t.nearest[0][c] = static_cast<std::uint16_t>(c);
    ThrusterAim const aim = thrusterAim(t, suit, 0, wanted);
    EXPECT_TRUE(aim.fires);
    EXPECT_EQ(aim.exhaust.x, wanted.x);
    EXPECT_EQ(aim.exhaust.y, wanted.y);
    EXPECT_EQ(aim.exhaust.z, wanted.z);
    Vec3<double> const longer = wanted * 2.0;
    ThrusterAim const unchanged = thrusterAim(t, suit, 0, longer);
    EXPECT_TRUE(unchanged.fires);
    EXPECT_EQ(unchanged.exhaust.x, longer.x);
    EXPECT_EQ(unchanged.exhaust.y, longer.y);
    EXPECT_EQ(unchanged.exhaust.z, longer.z);
}

// A blocked wanted cell whose nearest clear centre is `angle_deg` from `wanted`.
ThrusterAim aimWithNearestAt(double angle_deg, Vec3<double>& centre_out) {
    suit::SuitType const suit = suit::SuitType::k_light;
    std::size_t const n = thrusterClearanceCell({0.0, 0.0, -1.0});
    Vec3<double> const centre = thrusterClearanceCellCenter(n);
    Vec3<double> const wanted = tiltedFrom(centre, angle_deg * k_pi / 180.0, 0.7);
    std::size_t const c = thrusterClearanceCell(wanted);
    EXPECT_NE(c, n);
    ThrusterClearance t = emptyTable(suit);
    t.clear[0].set(n);
    for (std::size_t k = 0; k < k_thruster_clearance_cells; ++k) {
        t.nearest[0][k] = static_cast<std::uint16_t>(n);
    }
    centre_out = centre;
    return thrusterAim(t, suit, 0, wanted);
}

TEST(ThrusterAimTest, ABlockedCellFiresAlongTheNearestClearCentreInsideTheCone) {
    Vec3<double> centre;
    ThrusterAim const aim =
        aimWithNearestAt(radiansOf(k_thruster_fire_cone) * 180.0 / k_pi - 1.0, centre);
    EXPECT_TRUE(aim.fires);
    expectDirNear(centre, aim.exhaust, 0.0);
}

TEST(ThrusterAimTest, ABlockedCellWithItsNearestClearCentreOutsideTheConeStaysIdle) {
    Vec3<double> centre;
    ThrusterAim const aim =
        aimWithNearestAt(radiansOf(k_thruster_fire_cone) * 180.0 / k_pi + 1.0, centre);
    ThrusterGeometry const& pod = suitThrusters(suit::SuitType::k_light)[0];
    EXPECT_FALSE(aim.fires);
    expectDirNear(thrusterIdleAxis(pod.role, pod.side), aim.exhaust, 0.0);
}

TEST(ThrusterAimTest, APodWithNoClearCellStaysIdle) {
    suit::SuitType const suit = suit::SuitType::k_light;
    ThrusterClearance const t = emptyTable(suit);
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    for (std::size_t i = 0; i < pods.size(); ++i) {
        ThrusterAim const aim = thrusterAim(t, suit, i, {0.0, 0.0, -1.0});
        EXPECT_FALSE(aim.fires);
        expectDirNear(thrusterIdleAxis(pods[i].role, pods[i].side), aim.exhaust, 0.0);
    }
}

TEST(ThrusterAimTest, OnTheRealTablesEveryFiringAimIsInTheConeAndInAClearCell) {
    double const cone = std::cos(radiansOf(k_thruster_fire_cone));
    for (suit::SuitType const suit : k_suits) {
        ThrusterClearance const& t = tableOf(suit);
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (std::size_t i = 0; i < t.pods; ++i) {
            int fired = 0;
            for (Vec3<double> const& wanted : latticeDirections()) {
                ThrusterAim const aim = thrusterAim(t, suit, i, wanted);
                if (!aim.fires) {
                    expectDirNear(thrusterIdleAxis(pods[i].role, pods[i].side), aim.exhaust, 0.0);
                    continue;
                }
                ++fired;
                EXPECT_GE(dot(aim.exhaust, wanted), cone - 1e-12) << suit::name(suit) << " " << i;
                EXPECT_TRUE(t.clear[i].test(thrusterClearanceCell(aim.exhaust)))
                    << suit::name(suit) << " " << i;
            }
            if (fired == 0 && mayBeBlocked(suit, i)) {
                std::printf("[measured] %s pod %zu: fires for no lattice direction\n",
                            std::string(suit::name(suit)).c_str(), i);
                continue;
            }
            EXPECT_GT(fired, 0) << suit::name(suit) << " " << i;
        }
    }
}

// Criterion 8: an inward horizontal exhaust (-sigma, 0, 0) fires no shoulder or flank pod.
TEST(ThrusterAimTest, AnInwardHorizontalExhaustFiresNoShoulderOrFlankPod) {
    for (suit::SuitType const suit : k_suits) {
        ThrusterClearance const& t = tableOf(suit);
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        int checked = 0;
        for (std::size_t i = 0; i < t.pods; ++i) {
            if (pods[i].role != ThrusterRole::k_shoulder &&
                pods[i].role != ThrusterRole::k_shoulder_flank) {
                continue;
            }
            ++checked;
            ThrusterAim const aim = thrusterAim(t, suit, i, {-sigmaOf(pods[i].side), 0.0, 0.0});
            EXPECT_FALSE(aim.fires) << suit::name(suit) << " " << i;
        }
        EXPECT_GT(checked, 0) << suit::name(suit);
    }
}

// Criterion 6 for the aim: twins aim mirrored, straight down and on the lattice directions.
TEST(ThrusterAimTest, TwinsAimMirroredForMirroredWantedExhausts) {
    std::vector<Vec3<double>> wanted = latticeDirections();
    wanted.push_back({0.0, 0.0, -1.0});
    for (suit::SuitType const suit : k_suits) {
        ThrusterClearance const& t = tableOf(suit);
        for (std::size_t q = 0; (2 * q) + 1 < t.pods; ++q) {
            for (Vec3<double> const& w : wanted) {
                ThrusterAim const a = thrusterAim(t, suit, 2 * q, w);
                ThrusterAim const b = thrusterAim(t, suit, (2 * q) + 1, {-w.x, w.y, w.z});
                EXPECT_EQ(a.fires, b.fires) << suit::name(suit) << " pair " << q;
                expectDirNear({-b.exhaust.x, b.exhaust.y, b.exhaust.z}, a.exhaust, 1e-12);
            }
            ThrusterAim const down = thrusterAim(t, suit, 2 * q, {0.0, 0.0, -1.0});
            if (t.clear[2 * q].test(thrusterClearanceCell({0.0, 0.0, -1.0}))) {
                EXPECT_TRUE(down.fires);
                expectDirNear({0.0, 0.0, -1.0}, down.exhaust, 0.0);
            }
        }
    }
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

TEST(ThrusterAimSmokeTest, ExhaustingStraightDownFiresEveryMainAndShoulderPod) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        expectMainsAndShouldersFire(suit, tableOf(suit), {0.0, 0.0, -1.0});
    }
}

// Criterion 7b: exhausting down and forward, unit(0, 1, -2), on the real 3000 mm tables.
TEST(ThrusterAimSmokeTest, ExhaustingDownAndForwardFiresEveryMainAndShoulderPod) {
    Vec3<double> const wanted = normalized(Vec3<double>{0.0, 1.0, -2.0});
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        expectMainsAndShouldersFire(suit, tableOf(suit), wanted);
    }
}

// --- PLAN-thruster-housings: exhaustClearsBody's own-housing gate and housing obstacles ---

// The right main with the smallest |center.right| (the innermost pair's right twin).
std::size_t innermostRightMain(suit::SuitType suit) {
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    std::size_t best = pods.size();
    for (std::size_t i = 0; i < pods.size(); ++i) {
        if (pods[i].role != ThrusterRole::k_main || pods[i].side != ThrusterSide::k_right) continue;
        if (best == pods.size() || pods[i].center.right < pods[best].center.right) best = i;
    }
    return best;
}

// Criterion 7: the innermost main pair's cell of straight down is clear, so both fire exactly
// along it on the real 3000 mm tables. On the light measured, not promised
// (PLAN-mannequin-skeleton D2: straight down is blocked, the pair fires along the nearest clear
// cell).
TEST(ThrusterAimSmokeTest, TheInnermostMainPairFiresExactlyStraightDown) {
    Vec3<double> const down{0.0, 0.0, -1.0};
    for (suit::SuitType const suit : k_suits) {
        bool const promised = suit != suit::SuitType::k_light;
        SCOPED_TRACE(suit::name(suit));
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::size_t const right = innermostRightMain(suit);
        ASSERT_LT(right, pods.size());
        int checked = 0;
        for (std::size_t i = 0; i < pods.size(); ++i) {
            if (pods[i].role != ThrusterRole::k_main ||
                std::abs(pods[i].center.right.numerical_value_in(mm)) !=
                    std::abs(pods[right].center.right.numerical_value_in(mm))) {
                continue;
            }
            SCOPED_TRACE(i);
            ++checked;
            ThrusterAim const aim = thrusterAim(tableOf(suit), suit, i, down);
            if (!promised) {
                std::printf(
                    "[measured] %s innermost main %zu for straight down: fires %d, "
                    "exhaust (%.4f, %.4f, %.4f)\n",
                    std::string(suit::name(suit)).c_str(), i, aim.fires ? 1 : 0, aim.exhaust.x,
                    aim.exhaust.y, aim.exhaust.z);
                continue;
            }
            EXPECT_TRUE(aim.fires);
            EXPECT_EQ(aim.exhaust.x, down.x);
            EXPECT_EQ(aim.exhaust.y, down.y);
            EXPECT_EQ(aim.exhaust.z, down.z);
        }
        EXPECT_GE(checked, 2);
    }
}

// An embedded pod's exhaust inside the tilt limit can clear: the innermost main straight down,
// at 40 degrees outward and 1 degree inside the limit outward.
TEST(ExhaustClearsBodyTest, TheInnermostMainClearsInsideItsTiltLimit) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::size_t const i = innermostRightMain(suit);
        ASSERT_LT(i, suitThrusters(suit).size());
        bool const down_clears = exhaustClearsBody(suit, i, {0.0, 0.0, -1.0}, k_long);
        if (suit != suit::SuitType::k_light) {
            EXPECT_TRUE(down_clears);
        } else {
            std::printf("[measured] %s innermost main %zu straight down clears: %d\n",
                        std::string(suit::name(suit)).c_str(), i, down_clears ? 1 : 0);
        }
        for (double const tilt :
             {radiansOf(40 * deg), embeddedTiltLimitRad() - radiansOf(1 * deg)}) {
            Vec3<double> const outward{std::sin(tilt), 0.0, -std::cos(tilt)};
            EXPECT_TRUE(exhaustClearsBody(suit, i, outward, k_long)) << tilt;
        }
    }
}

// Straight down passes a holder pod's own-housing gate: every k_shoulder and k_shoulder_flank
// pod fires for it.
TEST(ExhaustClearsBodyTest, StraightDownPassesEveryShoulderAndFlankPodsOwnHousing) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            if (pods[i].role != ThrusterRole::k_shoulder &&
                pods[i].role != ThrusterRole::k_shoulder_flank) {
                continue;
            }
            ++checked;
            EXPECT_TRUE(thrusterAim(tableOf(suit), suit, i, {0.0, 0.0, -1.0}).fires)
                << suit::name(suit) << " " << i;
        }
    }
    EXPECT_GT(checked, 0);
}

// A flame whose axis ends inside another pod's housing collar does not clear, though it is
// within its own tilt limit and its end point is clear of every pod ball.
TEST(ExhaustClearsBodyTest, AFlameEndingInsideANeighboursCollarDoesNotClear) {
    double const m = k_thruster_clearance_margin_mm;
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            if (thrusterHousingKind(pods[i].role) != ThrusterHousingKind::k_embedded) continue;
            Vec3<double> const ci = pointOf(pods[i].center);
            double const ri = static_cast<double>(pods[i].radius.numerical_value_in(mm));
            Vec3<double> const ni = thrusterIdleAxis(pods[i].role, pods[i].side);
            for (std::size_t j = 0; j < pods.size(); ++j) {
                if (j == i ||
                    thrusterHousingKind(pods[j].role) != ThrusterHousingKind::k_embedded) {
                    continue;
                }
                Vec3<double> const cj = pointOf(pods[j].center);
                double const rj = static_cast<double>(pods[j].radius.numerical_value_in(mm));
                Vec3<double> const nj = thrusterIdleAxis(pods[j].role, pods[j].side);
                for (double const spin : {0.0, 1.5, 3.0, 4.5}) {
                    // A point in the collar wall: behind the lip plane, between ball and rim.
                    Vec3<double> const u = tiltedFrom(nj, k_pi / 2.0, spin);
                    Vec3<double> const p = cj - (nj * (0.5 * rj)) + (u * (1.35 * rj));
                    if (thrusterHousingDistance(suit, p, std::nullopt) >= -1.0) continue;
                    bool near_a_ball = false;
                    for (ThrusterGeometry const& other : pods) {
                        double const ro = static_cast<double>(other.radius.numerical_value_in(mm));
                        near_a_ball = near_a_ball || magnitude(p - pointOf(other.center)) < ro + m;
                    }
                    if (near_a_ball) continue;
                    Vec3<double> const e = normalized(p - ci);
                    if (std::acos(std::clamp(dot(e, ni), -1.0, 1.0)) >
                        embeddedTiltLimitRad() - radiansOf(1 * deg)) {
                        continue;
                    }
                    double const length = magnitude(p - ci) - (k_pod_outlet_depth_share * ri);
                    if (length <= 0.0) continue;
                    ++checked;
                    EXPECT_FALSE(exhaustClearsBody(suit, i, e, length * mm))
                        << suit::name(suit) << " " << i << " into " << j;
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

}  // namespace
}  // namespace unbound
