/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/seat_form.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <span>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/thruster_layout_check.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"

// seat_form.hpp against its Doxygen, on every suit: the glute's relations to the hip, the thigh and
// the stow floor, its growth from light to heavy, its rest clearance to orbs and stows, the outside
// bound's sign, symmetry and lower-bound property, and the bounds. No share or millimetre pinned.
namespace unbound::render3d {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

using V3 = std::array<double, 3>;

double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

double dist(V3 const& a, V3 const& b) { return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]); }

// The right part of `kind` of the suit's core body.
BodyPart rightPart(suit::SuitType suit, BodyPartKind kind) {
    for (BodyPart const& part : suitCoreBody(suit)) {
        if (part.kind == kind && part.side == BodySide::k_right) return part;
    }
    ADD_FAILURE() << "no right part";
    return {};
}

V3 hipCentre(suit::SuitType suit) {
    BodyPart const hip = rightPart(suit, BodyPartKind::k_hip_joint);
    return {mmOf(hip.a.right), mmOf(hip.a.forward), mmOf(hip.a.up)};
}

double thighRadius(suit::SuitType suit) {
    return mmOf(suitGeometry(suit).body_proportions.thigh_radius.start);
}

double stowFloor(suit::SuitType suit) { return mmOf(suitGeometry(suit).stow_floor_up); }

// Points on both glutes' surfaces, by latitude and longitude of each ellipsoid.
std::vector<V3> surfaceSamples(suit::SuitType suit) {
    SeatForm const s = seatForm(suit);
    constexpr int k_lat = 48;
    constexpr int k_lon = 96;
    std::vector<V3> out;
    for (double const mirror : {1.0, -1.0}) {
        for (int i = 0; i <= k_lat; ++i) {
            double const theta = std::numbers::pi * i / k_lat;
            for (int j = 0; j < k_lon; ++j) {
                double const phi = 2.0 * std::numbers::pi * j / k_lon;
                out.push_back(
                    {mirror * (s.center[0] + (s.radii[0] * std::sin(theta) * std::cos(phi))),
                     s.center[1] + (s.radii[1] * std::sin(theta) * std::sin(phi)),
                     s.center[2] + (s.radii[2] * std::cos(theta))});
            }
        }
    }
    return out;
}

double outside(suit::SuitType suit, V3 const& p) {
    return seatFormOutsideMm(suit, p[0], p[1], p[2]);
}

// The six points where the right glute's axes meet its surface.
std::array<V3, 6> axisPoints(SeatForm const& s) {
    std::array<V3, 6> out{};
    for (std::size_t k = 0; k < 3; ++k) {
        V3 lo = s.center;
        V3 hi = s.center;
        lo[k] -= s.radii[k];
        hi[k] += s.radii[k];
        out[2 * k] = lo;
        out[(2 * k) + 1] = hi;
    }
    return out;
}

// --- seatForm ---

TEST(SeatFormTest, EveryRadiusIsPositive) {
    for (suit::SuitType const suit : k_suits) {
        for (double const r : seatForm(suit).radii) EXPECT_GT(r, 0.0) << static_cast<int>(suit);
    }
}

TEST(SeatFormTest, TheRearmostPointStandsTheBulgeBehindTheThighsBackPlane) {
    for (suit::SuitType const suit : k_suits) {
        SeatForm const s = seatForm(suit);
        double const t = thighRadius(suit);
        double const back_plane = hipCentre(suit)[1] - t;
        EXPECT_NEAR(s.center[1] - s.radii[1], back_plane - (k_seat_bulge_share * t), 1e-6)
            << static_cast<int>(suit);
    }
}

TEST(SeatFormTest, TheOuterSideLiesAtMostOnTheThighsOuterSide) {
    for (suit::SuitType const suit : k_suits) {
        SeatForm const s = seatForm(suit);
        BodyPart const thigh = rightPart(suit, BodyPartKind::k_thigh);
        double const thigh_outer = std::fabs(mmOf(thigh.a.right)) + thighRadius(suit);
        EXPECT_LE(std::fabs(s.center[0]) + s.radii[0], thigh_outer + 1e-9)
            << static_cast<int>(suit);
    }
}

TEST(SeatFormTest, TheGluteSitsOnTheHipsSide) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_DOUBLE_EQ(seatForm(suit).center[0], hipCentre(suit)[0]) << static_cast<int>(suit);
    }
}

TEST(SeatFormTest, TheLowerEdgeLiesBelowTheHipJointAndTheUpperAboveTheStowFloor) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        SeatForm const s = seatForm(suit);
        EXPECT_LT(s.center[2] - s.radii[2], hipCentre(suit)[2]);
        EXPECT_GT(s.center[2] + s.radii[2], stowFloor(suit));
    }
}

TEST(SeatFormTest, EverySizeGrowsFromTheLightToTheHeavy) {
    for (std::size_t i = 0; i + 1 < k_suits.size(); ++i) {
        SeatForm const smaller = seatForm(k_suits[i]);
        SeatForm const larger = seatForm(k_suits[i + 1]);
        for (std::size_t k = 0; k < 3; ++k) {
            EXPECT_LT(smaller.radii[k], larger.radii[k]) << "suit " << i << " axis " << k;
        }
    }
}

TEST(SeatFormTest, AtRestEveryOrbStaysTheClearanceOffBothGlutes) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<V3> const surface = surfaceSamples(suit);
        for (ThrusterGeometry const& pod : suitThrusters(suit)) {
            V3 const c{mmOf(pod.center.right), mmOf(pod.center.forward), mmOf(pod.center.up)};
            SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(suit) << " orb at "
                                              << c[0] << ", " << c[1] << ", " << c[2]);
            EXPECT_GT(outside(suit, c), 0.0);
            double nearest = std::numeric_limits<double>::infinity();
            for (V3 const& p : surface) nearest = std::min(nearest, dist(p, c));
            EXPECT_GE(nearest - mmOf(pod.radius), k_seat_clear_mm);
        }
    }
}

TEST(SeatFormTest, AtRestEveryStowSolidStaysTheClearanceOffBothGlutes) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<V3> const surface = surfaceSamples(suit);
        std::vector<ArmLayoutStow> const stows =
            armLayoutStowsAt(suit, suitGeometry(suit).stow_floor_up);
        for (std::size_t n = 0; n < stows.size(); ++n) {
            for (std::size_t k = 0; k < stows[n].solid_count; ++k) {
                SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(suit) << " stow "
                                                  << n << " solid " << k);
                double nearest = std::numeric_limits<double>::infinity();
                for (V3 const& p : surface) {
                    nearest = std::min(nearest, weaponBoxOutsideMm(stows[n].solids[k],
                                                                   Vec3<double>{p[0], p[1], p[2]}));
                }
                EXPECT_GE(nearest, k_seat_clear_mm);
            }
        }
    }
}

TEST(SeatFormTest, AskingTwiceGivesTheSameForm) {
    for (suit::SuitType const suit : k_suits) {
        SeatForm const a = seatForm(suit);
        SeatForm const b = seatForm(suit);
        EXPECT_EQ(a.center, b.center);
        EXPECT_EQ(a.radii, b.radii);
    }
}

// --- seatFormOutsideMm ---

TEST(SeatFormOutsideMmTest, IsNegativeAtEitherGlutesCentre) {
    for (suit::SuitType const suit : k_suits) {
        V3 const c = seatForm(suit).center;
        EXPECT_LT(outside(suit, c), 0.0);
        EXPECT_LT(outside(suit, {-c[0], c[1], c[2]}), 0.0);
    }
}

TEST(SeatFormOutsideMmTest, IsZeroOnTheSixAxisPointsOfEitherGlute) {
    for (suit::SuitType const suit : k_suits) {
        for (V3 const& p : axisPoints(seatForm(suit))) {
            EXPECT_NEAR(outside(suit, p), 0.0, 1e-6);
            EXPECT_NEAR(outside(suit, {-p[0], p[1], p[2]}), 0.0, 1e-6);
        }
    }
}

TEST(SeatFormOutsideMmTest, IsZeroOnEverySurfaceSample) {
    for (suit::SuitType const suit : k_suits) {
        for (V3 const& p : surfaceSamples(suit)) ASSERT_NEAR(outside(suit, p), 0.0, 1e-6);
    }
}

// A grid around both glutes: every point either side of the surface.
std::vector<V3> gridAround(suit::SuitType suit) {
    SeatBounds const b = seatFormBounds(suit);
    double const margin = 60.0;
    constexpr int k_steps = 14;
    std::vector<V3> out;
    for (int i = 0; i <= k_steps; ++i) {
        for (int j = 0; j <= k_steps; ++j) {
            for (int k = 0; k <= k_steps; ++k) {
                V3 p{};
                std::array<int, 3> const step{i, j, k};
                for (std::size_t a = 0; a < 3; ++a) {
                    double const lo = b.low[a] - margin;
                    double const hi = b.high[a] + margin;
                    p[a] = lo + ((hi - lo) * step[a] / k_steps);
                }
                out.push_back(p);
            }
        }
    }
    return out;
}

TEST(SeatFormOutsideMmTest, IsPositiveOutsideAndNeverAboveTheDistanceToTheSurface) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        SeatForm const s = seatForm(suit);
        std::vector<V3> const surface = surfaceSamples(suit);
        int checked = 0;
        for (V3 const& p : gridAround(suit)) {
            V3 const q{(std::fabs(p[0]) - s.center[0]) / s.radii[0],
                       (p[1] - s.center[1]) / s.radii[1], (p[2] - s.center[2]) / s.radii[2]};
            if (std::hypot(q[0], q[1], q[2]) <= 1.0 + 1e-3) continue;
            ++checked;
            double nearest = std::numeric_limits<double>::infinity();
            for (V3 const& x : surface) nearest = std::min(nearest, dist(p, x));
            double const value = outside(suit, p);
            EXPECT_GT(value, 0.0);
            // The sampled nearest distance is never below the true one.
            EXPECT_LE(value, nearest + 1e-9);
        }
        EXPECT_GT(checked, 0);
    }
}

TEST(SeatFormOutsideMmTest, IsEvenInRight) {
    for (suit::SuitType const suit : k_suits) {
        for (V3 const& p : gridAround(suit)) {
            ASSERT_DOUBLE_EQ(outside(suit, p), outside(suit, {-p[0], p[1], p[2]}));
        }
    }
}

// --- seatFormBounds ---

TEST(SeatFormBoundsTest, HoldsEverySurfaceSampleOfBothGlutes) {
    for (suit::SuitType const suit : k_suits) {
        SeatBounds const b = seatFormBounds(suit);
        for (V3 const& p : surfaceSamples(suit)) {
            for (std::size_t k = 0; k < 3; ++k) {
                ASSERT_GE(p[k], b.low[k] - 1e-9);
                ASSERT_LE(p[k], b.high[k] + 1e-9);
            }
        }
    }
}

TEST(SeatFormBoundsTest, IsSymmetricInRight) {
    for (suit::SuitType const suit : k_suits) {
        SeatBounds const b = seatFormBounds(suit);
        EXPECT_DOUBLE_EQ(b.low[0], -b.high[0]);
        EXPECT_LT(b.low[0], b.high[0]);
    }
}

TEST(SeatFormBoundsTest, IsTheRightGlutesExtentJoinedWithItsMirror) {
    for (suit::SuitType const suit : k_suits) {
        SeatForm const s = seatForm(suit);
        SeatBounds const b = seatFormBounds(suit);
        double const outer = std::fabs(s.center[0]) + s.radii[0];
        EXPECT_DOUBLE_EQ(b.high[0], outer);
        for (std::size_t k = 1; k < 3; ++k) {
            EXPECT_DOUBLE_EQ(b.low[k], s.center[k] - s.radii[k]);
            EXPECT_DOUBLE_EQ(b.high[k], s.center[k] + s.radii[k]);
        }
    }
}

// --- seatJoinOutsideMm, seatJoinBounds ---

double join(suit::SuitType suit, V3 const& p) { return seatJoinOutsideMm(suit, p[0], p[1], p[2]); }

// `B` of the header: the signed distance to the hip ball as the plated suits draw it.
double hipBallMm(suit::SuitType suit, V3 const& p) {
    V3 const h = hipCentre(suit);
    double const b = std::min(mmOf(rightPart(suit, BodyPartKind::k_hip_joint).radius),
                              mmOf(rightPart(suit, BodyPartKind::k_thigh).radius));
    return dist({std::fabs(p[0]), p[1], p[2]}, h) - b;
}

// A grid around the join's bounds, both sides.
std::vector<V3> gridAroundJoin(suit::SuitType suit) {
    SeatBounds const b = seatJoinBounds(suit);
    double const margin = 40.0;
    constexpr int k_steps = 16;
    std::vector<V3> out;
    for (int i = 0; i <= k_steps; ++i) {
        for (int j = 0; j <= k_steps; ++j) {
            for (int k = 0; k <= k_steps; ++k) {
                std::array<int, 3> const step{i, j, k};
                V3 p{};
                for (std::size_t a = 0; a < 3; ++a) {
                    double const lo = b.low[a] - margin;
                    double const hi = b.high[a] + margin;
                    p[a] = lo + ((hi - lo) * step[a] / k_steps);
                }
                out.push_back(p);
            }
        }
    }
    return out;
}

TEST(SeatJoinOutsideMmTest, IsNeverAboveTheSeatFormsValue) {
    for (suit::SuitType const suit : k_suits) {
        for (V3 const& p : gridAroundJoin(suit)) ASSERT_LE(join(suit, p), outside(suit, p) + 1e-9);
    }
}

TEST(SeatJoinOutsideMmTest, FillsTheCreaseByAtMostAQuarterOfTheHipBlend) {
    for (suit::SuitType const suit : k_suits) {
        for (V3 const& p : gridAroundJoin(suit)) {
            ASSERT_LE(outside(suit, p) - join(suit, p), (k_seat_hip_blend_mm / 4.0) + 1e-9);
        }
    }
}

TEST(SeatJoinOutsideMmTest, EqualsTheSeatFormAwayFromTheCrease) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        int away = 0;
        for (V3 const& p : gridAroundJoin(suit)) {
            double const s = outside(suit, p);
            if (std::fabs(s - hipBallMm(suit, p)) < k_seat_hip_blend_mm) continue;
            ++away;
            ASSERT_DOUBLE_EQ(join(suit, p), s);
        }
        EXPECT_GT(away, 0);
    }
}

TEST(SeatJoinOutsideMmTest, IsEvenInRight) {
    for (suit::SuitType const suit : k_suits) {
        for (V3 const& p : gridAroundJoin(suit)) {
            ASSERT_DOUBLE_EQ(join(suit, p), join(suit, {-p[0], p[1], p[2]}));
        }
    }
}

TEST(SeatJoinBoundsTest, IsTheSeatFormsBoundsGrownByTheAxisShareOfAQuarterOfTheHipBlend) {
    for (suit::SuitType const suit : k_suits) {
        SeatForm const s = seatForm(suit);
        double const m = std::min({s.radii[0], s.radii[1], s.radii[2]});
        SeatBounds const form = seatFormBounds(suit);
        SeatBounds const b = seatJoinBounds(suit);
        for (std::size_t k = 0; k < 3; ++k) {
            double const grow = s.radii[k] * k_seat_hip_blend_mm / (4.0 * m);
            EXPECT_DOUBLE_EQ(b.low[k], form.low[k] - grow) << k;
            EXPECT_DOUBLE_EQ(b.high[k], form.high[k] + grow) << k;
        }
        EXPECT_DOUBLE_EQ(b.low[0], -b.high[0]);
    }
}

TEST(SeatJoinBoundsTest, HoldsEverySampleOfTheJoinOnRaysFromEitherGlutesCentre) {
    constexpr int k_polar_steps = 24;
    constexpr int k_azimuth_steps = 48;
    constexpr double k_step_mm = 0.25;
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        SeatForm const s = seatForm(suit);
        SeatBounds const b = seatJoinBounds(suit);
        double const reach = 2.0 * std::max({s.radii[0], s.radii[1], s.radii[2]});
        for (double const side : {1.0, -1.0}) {
            V3 const centre{side * s.center[0], s.center[1], s.center[2]};
            for (int i = 0; i <= k_polar_steps; ++i) {
                double const polar = std::numbers::pi * i / k_polar_steps;
                for (int j = 0; j < k_azimuth_steps; ++j) {
                    double const azimuth = 2.0 * std::numbers::pi * j / k_azimuth_steps;
                    V3 const dir{std::sin(polar) * std::cos(azimuth),
                                 std::sin(polar) * std::sin(azimuth), std::cos(polar)};
                    for (double t = 0.0; t <= reach; t += k_step_mm) {
                        V3 const p{centre[0] + (t * dir[0]), centre[1] + (t * dir[1]),
                                   centre[2] + (t * dir[2])};
                        if (join(suit, p) > 0.0) continue;
                        for (std::size_t k = 0; k < 3; ++k) {
                            ASSERT_GE(p[k], b.low[k]) << k;
                            ASSERT_LE(p[k], b.high[k]) << k;
                        }
                    }
                }
            }
        }
    }
}

TEST(SeatJoinBoundsTest, HoldsEveryGridPointInsideTheJoin) {
    for (suit::SuitType const suit : k_suits) {
        SeatBounds const b = seatJoinBounds(suit);
        for (V3 const& p : gridAroundJoin(suit)) {
            if (join(suit, p) > 0.0) continue;
            for (std::size_t k = 0; k < 3; ++k) {
                ASSERT_GE(p[k], b.low[k] - 1e-9);
                ASSERT_LE(p[k], b.high[k] + 1e-9);
            }
        }
    }
}

}  // namespace
}  // namespace unbound::render3d
