#include "src/unbound/animation/thruster_firing.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/animation/thruster_clearance.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"

namespace unbound {
namespace {

// --- PLAN-thruster-pods test contract ---

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

void expectDirNear(Vec3<double> const& expected, Vec3<double> const& actual, double tol = 1e-9) {
    EXPECT_NEAR(expected.x, actual.x, tol);
    EXPECT_NEAR(expected.y, actual.y, tol);
    EXPECT_NEAR(expected.z, actual.z, tol);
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

}  // namespace
}  // namespace unbound
