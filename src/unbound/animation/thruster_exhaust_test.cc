/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// thruster_exhaust.hpp: thrusterCellOpen and exhaustClearsSolid from the header's Doxygen.
#include "src/unbound/animation/thruster_exhaust.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

#include "src/unbound/animation/thruster_clearance.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"

namespace unbound {
namespace {

using V = Vec3<double>;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

// The point of cell `cell`'s face at grid offsets `(i + a, j + b)`, as the header states it.
V cellPoint(std::size_t cell, double a, double b) {
    std::size_t const n = k_thruster_clearance_cells_per_edge;
    std::size_t const f = cell / (n * n);
    std::size_t const i = (cell / n) % n;
    std::size_t const j = cell % n;
    std::size_t const m = f / 2;
    double const major = (f % 2) == 0 ? 1.0 : -1.0;
    std::array<double, 3> d{};
    d[m] = major;
    std::size_t const u = m == 0 ? 1 : 0;
    std::size_t const v = m == 2 ? 1 : 2;
    d[u] = -1.0 + (2.0 * (static_cast<double>(i) + a) / static_cast<double>(n));
    d[v] = -1.0 + (2.0 * (static_cast<double>(j) + b) / static_cast<double>(n));
    return {d[0], d[1], d[2]};
}

// --- thrusterCellOpen ---

TEST(ThrusterCellOpenTest, IsOpenExactlyWhenARepresentativeCentreOrBoundarySampleIsAllowed) {
    std::array<double, 5> const q{0.0, 0.25, 0.5, 0.75, 1.0};
    for (suit::SuitType const suit : k_suits) {
        std::size_t open = 0;
        std::size_t closed = 0;
        for (ThrusterGeometry const& pod : suitThrusters(suit)) {
            for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
                std::vector<V> samples{thrusterClearanceCellRepresentative(c),
                                       thrusterClearanceCellCenter(c)};
                for (double const a : q) {
                    for (double const b : q) {
                        if (a == 0.0 || a == 1.0 || b == 0.0 || b == 1.0) {
                            samples.push_back(cellPoint(c, a, b));
                        }
                    }
                }
                bool expected = false;
                for (V const& d : samples) {
                    if (!thrusterForbidden(suit, pod.role, pod.side, d)) expected = true;
                }
                bool const got = thrusterCellOpen(suit, pod.role, pod.side, c);
                EXPECT_EQ(got, expected) << suit::name(suit) << " cell " << c;
                (got ? open : closed) += 1;
            }
        }
        EXPECT_GT(open, 0U) << suit::name(suit);
        EXPECT_GT(closed, 0U) << suit::name(suit);
    }
}

TEST(ThrusterCellOpenTest, EveryCellHoldingAnAllowedJetIsOpen) {
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterGeometry const& pod : suitThrusters(suit)) {
            std::uint32_t const forbidden = thrusterForbiddenMask(suit, pod.role);
            for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                if ((forbidden & (std::uint32_t{1} << k)) != 0) continue;
                std::size_t const c = thrusterClearanceCell(thrusterJetDirection(k, pod.side));
                EXPECT_TRUE(thrusterCellOpen(suit, pod.role, pod.side, c))
                    << suit::name(suit) << " jet " << k;
            }
        }
    }
}

// --- exhaustClearsSolid ---

// A sphere solid of centre `s`, radius `rho`, with its bounding box; outside that box grown by any
// margin the exact distance is at least that margin, so the precondition holds.
struct Sphere {
    V s;
    double rho;
    std::array<double, 3> low() const { return {s.x - rho, s.y - rho, s.z - rho}; }
    std::array<double, 3> high() const { return {s.x + rho, s.y + rho, s.z + rho}; }
    double operator()(V const& p) const { return magnitude(p - s) - rho; }
};

constexpr MilliMeterI32 k_r = 40 * mm;
V const k_center{0.0, 0.0, 0.0};
V const k_up{0.0, 0.0, 1.0};

double outletUp() { return k_pod_outlet_depth_share * 40.0; }
double clearance() { return (k_pod_outlet_radius_share * 40.0) + k_thruster_clearance_margin_mm; }

bool clears(Sphere const& sphere, double length) {
    return exhaustClearsSolid(k_center, k_r, k_up, length * mm, sphere.low(), sphere.high(),
                              [&](V const& p) { return sphere(p); });
}

TEST(ExhaustClearsSolidTest, ASphereOnTheAxisBlocksALongColumnButNotAShortOne) {
    Sphere const sphere{{0.0, 0.0, outletUp() + 500.0}, 50.0};
    EXPECT_FALSE(clears(sphere, 1000.0));
    EXPECT_TRUE(clears(sphere, 100.0));
    Sphere const behind{{0.0, 0.0, -500.0}, 50.0};
    EXPECT_TRUE(clears(behind, 1000.0)) << "a sphere behind the orb is never sampled";
}

TEST(ExhaustClearsSolidTest, EqualityAtTheOutletClearsAndOneMillimetreCloserDoesNot) {
    double const rho = 30.0;
    Sphere const at{{rho + clearance(), 0.0, outletUp()}, rho};
    EXPECT_TRUE(clears(at, 0.0));
    Sphere const closer{{rho + clearance() - 1.0, 0.0, outletUp()}, rho};
    EXPECT_FALSE(clears(closer, 0.0));
}

TEST(ExhaustClearsSolidTest, AZeroLengthSamplesOnlyTheOutlet) {
    Sphere const sphere{{0.0, 0.0, outletUp() + 200.0}, 50.0};
    EXPECT_TRUE(clears(sphere, 0.0));
    EXPECT_FALSE(clears(sphere, 300.0));
}

// --- isThrusterObstacle(kind, role, exhaust) ---

constexpr std::array<ThrusterRole, 8> k_all_roles = {
    ThrusterRole::k_main_lower, ThrusterRole::k_main_upper, ThrusterRole::k_main_lower_outer,
    ThrusterRole::k_main_rear,  ThrusterRole::k_shoulder,   ThrusterRole::k_waist,
    ThrusterRole::k_heel_outer, ThrusterRole::k_heel_inner};
constexpr std::array<ThrusterRole, 4> k_main_role_list = {
    ThrusterRole::k_main_lower, ThrusterRole::k_main_upper, ThrusterRole::k_main_lower_outer,
    ThrusterRole::k_main_rear};
constexpr std::array<BodyPartKind, 5> k_leg_kinds = {
    BodyPartKind::k_thigh, BodyPartKind::k_knee_joint, BodyPartKind::k_shin,
    BodyPartKind::k_ankle_joint, BodyPartKind::k_foot};

bool isArm(BodyPartKind kind) {
    return kind == BodyPartKind::k_upper_arm || kind == BodyPartKind::k_elbow_joint ||
           kind == BodyPartKind::k_forearm || kind == BodyPartKind::k_hand;
}

std::array<BodyPartKind, 19> allKinds() {
    std::array<BodyPartKind, 19> kinds{};
    for (int k = 0; k <= static_cast<int>(BodyPartKind::k_foot); ++k) {
        kinds[static_cast<std::size_t>(k)] = static_cast<BodyPartKind>(k);
    }
    return kinds;
}

/// \brief Exhausts over every octant and the axis planes, forward-and-down ones included.
std::vector<V> exhaustSamples() {
    std::vector<V> out;
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            for (int z = -1; z <= 1; ++z) {
                if (x == 0 && y == 0 && z == 0) continue;
                out.push_back(V{0.3 * x, 0.7 * y, 0.9 * z});
            }
        }
    }
    return out;
}

TEST(IsThrusterObstacleExhaustTest, ArmKindsNeverBlock) {
    for (BodyPartKind const kind : allKinds()) {
        if (!isArm(kind)) continue;
        for (ThrusterRole const role : k_all_roles) {
            for (V const& e : exhaustSamples()) {
                EXPECT_FALSE(isThrusterObstacle(kind, role, e))
                    << static_cast<int>(kind) << " role " << static_cast<int>(role);
            }
        }
    }
}

TEST(IsThrusterObstacleExhaustTest, LegsDoNotBlockAMainsForwardAndDownExhaust) {
    for (ThrusterRole const role : k_main_role_list) {
        for (BodyPartKind const kind : k_leg_kinds) {
            for (V const& e : {V{0.0, 1.0, -1.0}, V{0.2, 0.5, -1.0}, V{-1.0, 1.0, -1.0}}) {
                EXPECT_FALSE(isThrusterObstacle(kind, role, e))
                    << static_cast<int>(kind) << " role " << static_cast<int>(role);
            }
        }
    }
}

TEST(IsThrusterObstacleExhaustTest, LegsBlockAMainsExhaustThatIsNotForwardAndDown) {
    for (ThrusterRole const role : k_main_role_list) {
        for (BodyPartKind const kind : k_leg_kinds) {
            for (V const& e :
                 {V{0.0, 0.0, -1.0}, V{0.0, 1.0, 0.0}, V{0.0, -1.0, -1.0}, V{0.0, 1e-9, 1.0}}) {
                EXPECT_TRUE(isThrusterObstacle(kind, role, e))
                    << static_cast<int>(kind) << " role " << static_cast<int>(role);
            }
        }
    }
}

// The inequalities are strict: a zero forward or zero up component blocks.
TEST(IsThrusterObstacleExhaustTest, AZeroForwardOrUpComponentBlocks) {
    for (ThrusterRole const role : k_main_role_list) {
        for (BodyPartKind const kind : k_leg_kinds) {
            EXPECT_TRUE(isThrusterObstacle(kind, role, V{0.5, 0.0, -1.0}));
            EXPECT_TRUE(isThrusterObstacle(kind, role, V{0.5, 1.0, 0.0}));
            EXPECT_TRUE(isThrusterObstacle(kind, role, V{0.0, 0.0, -1.0}));
            EXPECT_FALSE(isThrusterObstacle(kind, role, V{0.5, 1e-9, -1e-9}));
        }
    }
}

TEST(IsThrusterObstacleExhaustTest, HipJointAndPelvisBlockEveryRoleAlongEveryExhaust) {
    for (ThrusterRole const role : k_all_roles) {
        for (V const& e : exhaustSamples()) {
            EXPECT_TRUE(isThrusterObstacle(BodyPartKind::k_hip_joint, role, e));
            EXPECT_TRUE(isThrusterObstacle(BodyPartKind::k_pelvis, role, e));
        }
    }
}

TEST(IsThrusterObstacleExhaustTest, ShoulderAndWaistAreBlockedByEveryNonArmKind) {
    for (ThrusterRole const role : {ThrusterRole::k_shoulder, ThrusterRole::k_waist}) {
        for (BodyPartKind const kind : allKinds()) {
            for (V const& e : exhaustSamples()) {
                EXPECT_EQ(isThrusterObstacle(kind, role, e), !isArm(kind))
                    << static_cast<int>(kind) << " role " << static_cast<int>(role);
            }
        }
    }
}

// A heel role keeps the boot rule at every exhaust: the role form without the exhaust.
TEST(IsThrusterObstacleExhaustTest, AHeelRoleKeepsTheBootRule) {
    for (ThrusterRole const role : {ThrusterRole::k_heel_outer, ThrusterRole::k_heel_inner}) {
        for (BodyPartKind const kind : allKinds()) {
            for (V const& e : exhaustSamples()) {
                EXPECT_EQ(isThrusterObstacle(kind, role, e), isThrusterObstacle(kind, role))
                    << static_cast<int>(kind) << " role " << static_cast<int>(role);
            }
            EXPECT_EQ(isThrusterObstacle(BodyPartKind::k_foot, role, V{0.0, 0.0, -1.0}), false);
        }
    }
}

TEST(IsThrusterObstacleExhaustTest, IsScaleInvariantAndConstexpr) {
    for (ThrusterRole const role : k_all_roles) {
        for (BodyPartKind const kind : allKinds()) {
            for (V const& e : exhaustSamples()) {
                EXPECT_EQ(isThrusterObstacle(kind, role, e * 7.5),
                          isThrusterObstacle(kind, role, e));
            }
        }
    }
    static_assert(
        !isThrusterObstacle(BodyPartKind::k_shin, ThrusterRole::k_main_lower, V{0.0, 1.0, -1.0}));
    SUCCEED();
}

// --- isThrusterOrbObstacle ---

constexpr std::array<ThrusterRole, 2> k_heel_role_list = {ThrusterRole::k_heel_outer,
                                                          ThrusterRole::k_heel_inner};

bool isHeelRole(ThrusterRole role) {
    return role == ThrusterRole::k_heel_outer || role == ThrusterRole::k_heel_inner;
}

bool isMainRole(ThrusterRole role) {
    return std::find(k_main_role_list.begin(), k_main_role_list.end(), role) !=
           k_main_role_list.end();
}

TEST(IsThrusterOrbObstacleTest, AHeelOrbDoesNotBlockAMainsForwardAndDownExhaust) {
    for (ThrusterRole const role : k_main_role_list) {
        for (ThrusterRole const other : k_heel_role_list) {
            for (V const& e : {V{0.0, 1.0, -1.0}, V{1.0, 0.2, -3.0}}) {
                for (double const scale : {1.0, 0.01, 100.0}) {
                    EXPECT_FALSE(isThrusterOrbObstacle(role, other, e * scale))
                        << static_cast<int>(role) << " other " << static_cast<int>(other)
                        << " scale " << scale;
                }
            }
        }
    }
}

TEST(IsThrusterOrbObstacleTest, AHeelOrbBlocksAMainsExhaustOnOrPastTheBoundary) {
    for (ThrusterRole const role : k_main_role_list) {
        for (ThrusterRole const other : k_heel_role_list) {
            for (V const& e :
                 {V{0.0, 0.0, -1.0}, V{0.0, 1.0, 0.0}, V{0.0, -1.0, -1.0}, V{0.0, 1.0, 1.0}}) {
                EXPECT_TRUE(isThrusterOrbObstacle(role, other, e))
                    << static_cast<int>(role) << " other " << static_cast<int>(other) << " e "
                    << e.x << " " << e.y << " " << e.z;
            }
        }
    }
}

// One step inside each side of the forward boundary.
TEST(IsThrusterOrbObstacleTest, TheForwardBoundaryIsStrict) {
    for (ThrusterRole const role : k_main_role_list) {
        for (ThrusterRole const other : k_heel_role_list) {
            EXPECT_FALSE(isThrusterOrbObstacle(role, other, V{0.0, 1e-9, -1.0}));
            EXPECT_TRUE(isThrusterOrbObstacle(role, other, V{0.0, -1e-9, -1.0}));
            EXPECT_FALSE(isThrusterOrbObstacle(role, other, V{0.0, 1.0, -1e-9}));
            EXPECT_TRUE(isThrusterOrbObstacle(role, other, V{0.0, 1.0, 1e-9}));
        }
    }
}

TEST(IsThrusterOrbObstacleTest, EveryNonHeelOrbBlocksAMainAlongEveryExhaust) {
    for (ThrusterRole const role : k_main_role_list) {
        for (ThrusterRole const other : k_all_roles) {
            if (isHeelRole(other)) continue;
            for (V const& e : exhaustSamples()) {
                EXPECT_TRUE(isThrusterOrbObstacle(role, other, e))
                    << static_cast<int>(role) << " other " << static_cast<int>(other);
            }
        }
    }
}

TEST(IsThrusterOrbObstacleTest, EveryOrbBlocksANonMainRoleAlongEveryExhaust) {
    for (ThrusterRole const role : k_all_roles) {
        if (isMainRole(role)) continue;
        for (ThrusterRole const other : k_all_roles) {
            for (V const& e : exhaustSamples()) {
                EXPECT_TRUE(isThrusterOrbObstacle(role, other, e))
                    << static_cast<int>(role) << " other " << static_cast<int>(other);
            }
        }
    }
}

// Over every pair and every sample: exempt exactly for a main role, a heel other and a
// forward-and-down exhaust, at any positive scale.
TEST(IsThrusterOrbObstacleTest, IsExactlyTheMainHeelForwardDownExemptionAndScaleInvariant) {
    for (ThrusterRole const role : k_all_roles) {
        for (ThrusterRole const other : k_all_roles) {
            for (V const& e : exhaustSamples()) {
                bool const exempt = isMainRole(role) && isHeelRole(other) && e.y > 0.0 && e.z < 0.0;
                EXPECT_EQ(isThrusterOrbObstacle(role, other, e), !exempt)
                    << static_cast<int>(role) << " other " << static_cast<int>(other);
                EXPECT_EQ(isThrusterOrbObstacle(role, other, e * 7.5),
                          isThrusterOrbObstacle(role, other, e));
            }
        }
    }
}

TEST(IsThrusterOrbObstacleTest, IsConstexpr) {
    static_assert(!isThrusterOrbObstacle(ThrusterRole::k_main_upper, ThrusterRole::k_heel_outer,
                                         V{0.0, 1.0, -1.0}));
    static_assert(isThrusterOrbObstacle(ThrusterRole::k_main_upper, ThrusterRole::k_main_lower,
                                        V{0.0, 1.0, -1.0}));
    static_assert(isThrusterOrbObstacle(ThrusterRole::k_heel_outer, ThrusterRole::k_heel_inner,
                                        V{0.0, 1.0, -1.0}));
    SUCCEED();
}

}  // namespace
}  // namespace unbound
