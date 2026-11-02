// render/thruster_stalk.hpp against its Doxygen: the stalk's socket, nozzle and curve for every
// relation of the exhaust axis to the rest direction, and the DEEP antenna's capped rings.
#include "src/unbound/render/thruster_stalk.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

#include "src/unbound/render/tube_path.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/thruster.hpp"

namespace unbound::render {
namespace {

using V = Vec3<double>;

constexpr double k_exact_tol = 1e-9;
constexpr double k_position_rounding_mm = 1e-12;
// A handle can be 1e-8 mm long, so the coordinates' rounding sets its direction's error.
constexpr auto k_handle_tol = [](double handle_mm) {
    return k_exact_tol + (k_position_rounding_mm / handle_mm);
};
constexpr int k_curve_points = 64;
constexpr V k_center{1200.0, -800.0, 450.0};
constexpr V k_rest{1.0 / 3.0, 2.0 / 3.0, 2.0 / 3.0};
constexpr V k_orthogonal{2.0 / 3.0, 1.0 / 3.0, -2.0 / 3.0};

V plus(V const& a, V const& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V minus(V const& a, V const& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V scaled(V const& a, double s) { return {a.x * s, a.y * s, a.z * s}; }
double length(V const& a) { return std::sqrt((a.x * a.x) + (a.y * a.y) + (a.z * a.z)); }
V unit(V const& a) { return scaled(a, 1.0 / length(a)); }

void expectNear(V const& got, V const& want, double tol = k_exact_tol) {
    EXPECT_NEAR(got.x, want.x, tol);
    EXPECT_NEAR(got.y, want.y, tol);
    EXPECT_NEAR(got.z, want.z, tol);
}

// The exhaust axes against the rest direction: equal, orthogonal, opposite, arbitrary.
std::array<V, 4> exhaustAxes() {
    return {k_rest, k_orthogonal, scaled(k_rest, -1.0), unit(V{-3.0, 1.0, 4.0})};
}

// Runs `check` over every axis, two orb radii and the outlet depths at 0, the shipped share and
// just below the radius.
template <typename Check>
void forEveryStalkClass(Check const& check) {
    for (V const& axis : exhaustAxes()) {
        for (double const orb_radius : {40.0, 7.5}) {
            for (double const depth :
                 {0.0, k_pod_outlet_depth_share * orb_radius, orb_radius * (1.0 - 1e-9)}) {
                SCOPED_TRACE(::testing::Message()
                             << "axis " << axis.x << " " << axis.y << " " << axis.z << " r "
                             << orb_radius << " z_o " << depth);
                check(axis, orb_radius, depth);
            }
        }
    }
}

TEST(ThrusterStalkTest, TheSocketIsTheBackOfTheOrbAlongTheRestDirection) {
    forEveryStalkClass([](V const& axis, double r, double depth) {
        ThrusterStalk const stalk = thrusterStalk(k_center, k_rest, axis, r, depth, 25.0);
        expectNear(stalk.socket_mm, minus(k_center, scaled(k_rest, r)));
    });
}

TEST(ThrusterStalkTest, TheNozzleIsTheOutletAlongTheCurrentAxis) {
    forEveryStalkClass([](V const& axis, double r, double depth) {
        ThrusterStalk const stalk = thrusterStalk(k_center, k_rest, axis, r, depth, 25.0);
        expectNear(stalk.nozzle_mm, plus(k_center, scaled(axis, depth)));
    });
}

TEST(ThrusterStalkTest, TheCurveRunsFromSocketToNozzleWithThirdLengthHandles) {
    forEveryStalkClass([](V const& axis, double r, double depth) {
        ThrusterStalk const stalk = thrusterStalk(k_center, k_rest, axis, r, depth, 25.0);
        double const third = length(minus(stalk.nozzle_mm, stalk.socket_mm)) / 3.0;
        expectNear(stalk.curve.control_mm[0], stalk.socket_mm);
        expectNear(stalk.curve.control_mm[1], plus(stalk.socket_mm, scaled(k_rest, third)));
        expectNear(stalk.curve.control_mm[2], minus(stalk.nozzle_mm, scaled(axis, third)));
        expectNear(stalk.curve.control_mm[3], stalk.nozzle_mm);
    });
}

TEST(ThrusterStalkTest, TheCurveLeavesAlongTheRestDirectionAndArrivesAlongTheAxis) {
    forEveryStalkClass([](V const& axis, double r, double depth) {
        auto const& control =
            thrusterStalk(k_center, k_rest, axis, r, depth, 25.0).curve.control_mm;
        V const leaving = minus(control[1], control[0]);
        V const arriving = minus(control[3], control[2]);
        ASSERT_GT(length(leaving), 0.0);
        ASSERT_GT(length(arriving), 0.0);
        expectNear(unit(leaving), k_rest, k_handle_tol(length(leaving)));
        expectNear(unit(arriving), axis, k_handle_tol(length(arriving)));
    });
}

TEST(ThrusterStalkTest, EveryControlPointAndCurvePointStaysInsideTheOrb) {
    forEveryStalkClass([](V const& axis, double r, double depth) {
        CubicSpan const curve = thrusterStalk(k_center, k_rest, axis, r, depth, 25.0).curve;
        for (V const& control : curve.control_mm) {
            EXPECT_LE(length(minus(control, k_center)), r + k_exact_tol);
        }
        for (int i = 0; i <= k_curve_points; ++i) {
            V const point = cubicSpanPoint(curve, static_cast<double>(i) / k_curve_points);
            EXPECT_LE(length(minus(point, k_center)), r + k_exact_tol);
        }
    });
}

TEST(ThrusterStalkTest, AxisAndRadiusComeBackUnchanged) {
    forEveryStalkClass([](V const& axis, double r, double depth) {
        for (double const radius : {25.0, 3.0}) {
            ThrusterStalk const stalk = thrusterStalk(k_center, k_rest, axis, r, depth, radius);
            expectNear(stalk.axis, axis, 0.0);
            EXPECT_EQ(stalk.radius_mm, radius);
        }
    });
}

TEST(ThrusterStalkTest, AtRestTheCurveIsTheStraightSegmentThroughTheCentre) {
    double const r = 40.0;
    double const depth = k_pod_outlet_depth_share * r;
    CubicSpan const curve = thrusterStalk(k_center, k_rest, k_rest, r, depth, 25.0).curve;
    double previous = -r - k_exact_tol;
    for (int i = 0; i <= k_curve_points; ++i) {
        V const offset =
            minus(cubicSpanPoint(curve, static_cast<double>(i) / k_curve_points), k_center);
        double const along = (offset.x * k_rest.x) + (offset.y * k_rest.y) + (offset.z * k_rest.z);
        expectNear(offset, scaled(k_rest, along));
        EXPECT_GE(along, previous);
        EXPECT_LE(along, depth + k_exact_tol);
        previous = along;
    }
}

TEST(ThrusterStalkTest, TheNozzleMovesContinuouslyWithTheAxis) {
    double const r = 40.0;
    double const depth = k_pod_outlet_depth_share * r;
    double const angle = 1e-3;
    V const turned = plus(scaled(k_rest, std::cos(angle)), scaled(k_orthogonal, std::sin(angle)));
    V const before = thrusterStalk(k_center, k_rest, k_rest, r, depth, 25.0).nozzle_mm;
    V const after = thrusterStalk(k_center, k_rest, turned, r, depth, 25.0).nozzle_mm;
    EXPECT_LT(length(minus(after, before)), r * 1e-2);
    EXPECT_NEAR(length(minus(after, k_center)), depth, k_exact_tol);
}

TEST(ThrusterStalkTest, TheSameInputsGiveTheSameStalk) {
    V const axis = exhaustAxes()[3];
    ThrusterStalk const first = thrusterStalk(k_center, k_rest, axis, 40.0, 22.0, 25.0);
    ThrusterStalk const second = thrusterStalk(k_center, k_rest, axis, 40.0, 22.0, 25.0);
    for (std::size_t i = 0; i < first.curve.control_mm.size(); ++i) {
        expectNear(first.curve.control_mm[i], second.curve.control_mm[i], 0.0);
    }
}

// --- thrusterAntenna ---

// A straight tube path `length_mm` long of a constant radius.
std::vector<TubeSample> straightPath(double length_mm, double radius_mm = 25.0) {
    std::array<CubicSpan, 1> const spans{
        CubicSpan{.control_mm = {V{}, V{length_mm / 3.0, 0.0, 0.0},
                                 V{2.0 * length_mm / 3.0, 0.0, 0.0}, V{length_mm, 0.0, 0.0}}}};
    return sampleTube(spans, k_thruster_stalk_samples, radius_mm, radius_mm);
}

double ringCap(std::vector<TubeSample> const& path) {
    return k_thruster_ring_max_spacing_share * path.back().arc_mm /
           static_cast<double>(k_thruster_antenna_sleeves);
}

void expectSameGeometryButTheHalfWidth(TelescopeTube const& got, TelescopeTube const& want) {
    ASSERT_EQ(got.sleeves.size(), want.sleeves.size());
    ASSERT_EQ(got.rings.size(), want.rings.size());
    for (std::size_t i = 0; i < want.sleeves.size(); ++i) {
        expectNear(got.sleeves[i].start_mm, want.sleeves[i].start_mm, 0.0);
        expectNear(got.sleeves[i].end_mm, want.sleeves[i].end_mm, 0.0);
        EXPECT_EQ(got.sleeves[i].start_radius_mm, want.sleeves[i].start_radius_mm);
        EXPECT_EQ(got.sleeves[i].end_radius_mm, want.sleeves[i].end_radius_mm);
    }
    for (std::size_t i = 0; i < want.rings.size(); ++i) {
        expectNear(got.rings[i].center_mm, want.rings[i].center_mm, 0.0);
        expectNear(got.rings[i].axis, want.rings[i].axis, 0.0);
        EXPECT_EQ(got.rings[i].radius_mm, want.rings[i].radius_mm);
    }
}

TEST(ThrusterAntennaTest, HasTheShippedSleeveCountAndARingBetweenEachPair) {
    TelescopeTube const tube = thrusterAntenna(straightPath(62.0));
    EXPECT_EQ(tube.sleeves.size(), k_thruster_antenna_sleeves);
    EXPECT_EQ(tube.rings.size(), k_thruster_antenna_sleeves - 1);
}

TEST(ThrusterAntennaTest, ALongPathIsThePlainTelescopeBecauseNoRingReachesTheCap) {
    std::vector<TubeSample> const path = straightPath(1e6);
    TelescopeTube const plain = telescopeTube(path, k_thruster_antenna_sleeves);
    TelescopeTube const antenna = thrusterAntenna(path);
    expectSameGeometryButTheHalfWidth(antenna, plain);
    ASSERT_EQ(antenna.rings.size(), plain.rings.size());
    for (std::size_t i = 0; i < plain.rings.size(); ++i) {
        ASSERT_LT(plain.rings[i].half_width_mm, ringCap(path));
        EXPECT_EQ(antenna.rings[i].half_width_mm, plain.rings[i].half_width_mm);
    }
}

TEST(ThrusterAntennaTest, AShortPathCapsEveryRingAtTheShareOfTheSpacingAndNothingElse) {
    std::vector<TubeSample> const path = straightPath(1.0);
    TelescopeTube const plain = telescopeTube(path, k_thruster_antenna_sleeves);
    TelescopeTube const antenna = thrusterAntenna(path);
    expectSameGeometryButTheHalfWidth(antenna, plain);
    ASSERT_EQ(antenna.rings.size(), plain.rings.size());
    for (std::size_t i = 0; i < plain.rings.size(); ++i) {
        ASSERT_GT(plain.rings[i].half_width_mm, ringCap(path));
        EXPECT_DOUBLE_EQ(antenna.rings[i].half_width_mm, ringCap(path));
    }
}

TEST(ThrusterAntennaTest, EveryRingIsTheSmallerOfItsPlainWidthAndTheCapAtAnyLength) {
    for (double const length_mm : {0.5, 5.0, 30.0, 62.0, 200.0, 2000.0}) {
        SCOPED_TRACE(length_mm);
        std::vector<TubeSample> const path = straightPath(length_mm);
        TelescopeTube const plain = telescopeTube(path, k_thruster_antenna_sleeves);
        TelescopeTube const antenna = thrusterAntenna(path);
        ASSERT_EQ(antenna.rings.size(), plain.rings.size());
        for (std::size_t i = 0; i < plain.rings.size(); ++i) {
            EXPECT_DOUBLE_EQ(antenna.rings[i].half_width_mm,
                             std::min(plain.rings[i].half_width_mm, ringCap(path)));
        }
    }
}

TEST(ThrusterAntennaTest, EveryBandStaysClearOfBothEndsOfTheStalkAtAnyLength) {
    double const spacing_share = 1.0 / static_cast<double>(k_thruster_antenna_sleeves);
    for (double const length_mm : {0.5, 5.0, 30.0, 62.0, 200.0, 2000.0}) {
        SCOPED_TRACE(length_mm);
        TelescopeTube const tube = thrusterAntenna(straightPath(length_mm));
        double const clear = (1.0 - k_thruster_ring_max_spacing_share) * length_mm * spacing_share;
        ASSERT_GT(clear, 0.0);
        ASSERT_FALSE(tube.rings.empty());
        for (TelescopeRing const& ring : tube.rings) {
            EXPECT_GE(ring.center_mm.x - ring.half_width_mm, clear - k_exact_tol);
            EXPECT_GE(length_mm - (ring.center_mm.x + ring.half_width_mm), clear - k_exact_tol);
        }
    }
}

TEST(ThrusterAntennaTest, AFoldedStalkKeepsItsRingsUnderTheCap) {
    double const r = 40.0;
    ThrusterStalk const stalk =
        thrusterStalk(k_center, k_rest, scaled(k_rest, -1.0), r, k_pod_outlet_depth_share * r,
                      k_thruster_stalk_radius_mm);
    std::array<CubicSpan, 1> const spans{stalk.curve};
    std::vector<TubeSample> const path =
        sampleTube(spans, k_thruster_stalk_samples, stalk.radius_mm, stalk.radius_mm);
    TelescopeTube const tube = thrusterAntenna(path);
    ASSERT_EQ(tube.rings.size(), k_thruster_antenna_sleeves - 1);
    for (TelescopeRing const& ring : tube.rings) {
        EXPECT_LE(ring.half_width_mm, ringCap(path) * (1.0 + 1e-12));
    }
}

TEST(ThrusterAntennaTest, APathThatGivesTheTelescopeNothingGivesAnEmptyTube) {
    std::vector<std::vector<TubeSample>> const paths = {{}, {TubeSample{}}, straightPath(0.0)};
    for (std::vector<TubeSample> const& path : paths) {
        TelescopeTube const tube = thrusterAntenna(path);
        EXPECT_TRUE(tube.sleeves.empty());
        EXPECT_TRUE(tube.rings.empty());
    }
}

// --- thrusterTentaclePath ---

// The arc kept of `path`: its length less the last radius and the end clearance.
double keptArc(std::vector<TubeSample> const& path) {
    return path.back().arc_mm - path.back().radius_mm - k_thruster_tentacle_end_clearance_mm;
}

void expectSameSample(TubeSample const& got, TubeSample const& want) {
    expectNear(got.center_mm, want.center_mm, 0.0);
    expectNear(got.tangent, want.tangent, 0.0);
    expectNear(got.normal, want.normal, 0.0);
    expectNear(got.across, want.across, 0.0);
    EXPECT_EQ(got.radius_mm, want.radius_mm);
    EXPECT_EQ(got.arc_mm, want.arc_mm);
}

// Checks the cut against `path`: the samples before the kept arc, then the sample at it.
void expectCutAtTheKeptArc(std::vector<TubeSample> const& path) {
    double const kept = keptArc(path);
    ASSERT_GT(kept, 0.0);
    std::vector<TubeSample> const cut = thrusterTentaclePath(path);
    auto const before = static_cast<std::size_t>(
        std::ranges::count_if(path, [&](TubeSample const& s) { return s.arc_mm < kept; }));
    ASSERT_EQ(cut.size(), before + 1);
    for (std::size_t i = 0; i < before; ++i) expectSameSample(cut[i], path[i]);
    expectSameSample(cut.back(), tubeSampleAt(path, kept));
    EXPECT_DOUBLE_EQ(path.back().arc_mm - cut.back().arc_mm,
                     path.back().radius_mm + k_thruster_tentacle_end_clearance_mm);
}

TEST(ThrusterTentaclePathTest, AStraightPathLosesTheBallAndTheClearanceFromItsEnd) {
    for (double const length_mm : {29.0, 62.0, 200.0, 2000.0}) {
        SCOPED_TRACE(length_mm);
        expectCutAtTheKeptArc(straightPath(length_mm));
    }
}

TEST(ThrusterTentaclePathTest, ATaperedPathIsCutByItsLastRadius) {
    std::array<CubicSpan, 1> const spans{
        CubicSpan{.control_mm = {V{}, V{70.0, 0.0, 0.0}, V{140.0, 0.0, 0.0}, V{210.0, 0.0, 0.0}}}};
    expectCutAtTheKeptArc(sampleTube(spans, k_thruster_stalk_samples, 30.0, 12.0));
}

TEST(ThrusterTentaclePathTest, ABentStalkStartsOnItsSocketAndEndsOnItsOwnCurve) {
    double const r = 400.0;
    ThrusterStalk const stalk =
        thrusterStalk(k_center, k_rest, k_orthogonal, r, k_pod_outlet_depth_share * r, 25.0);
    std::array<CubicSpan, 1> const spans{stalk.curve};
    std::vector<TubeSample> const path = sampleTube(spans, 6, 25.0, 25.0);
    expectCutAtTheKeptArc(path);
    expectNear(thrusterTentaclePath(path).front().center_mm, stalk.socket_mm, 0.0);
}

TEST(ThrusterTentaclePathTest, ACutOnASampleKeepsThatSampleOnce) {
    double const spacing = 25.0 + k_thruster_tentacle_end_clearance_mm;
    std::vector<TubeSample> path(7);
    for (std::size_t i = 0; i < path.size(); ++i) {
        double const arc = spacing * static_cast<double>(i);
        path[i] = TubeSample{.center_mm = {arc, 0.0, 0.0},
                             .tangent = {1.0, 0.0, 0.0},
                             .normal = {0.0, 0.0, 1.0},
                             .across = {0.0, -1.0, 0.0},
                             .radius_mm = 25.0,
                             .arc_mm = arc};
    }
    std::vector<TubeSample> const cut = thrusterTentaclePath(path);
    ASSERT_EQ(cut.size(), path.size() - 1);
    expectSameSample(cut.back(), path[path.size() - 2]);
}

TEST(ThrusterTentaclePathTest, APathNoLongerThanTheBallAndClearanceGivesNothing) {
    double const exact = 25.0 + k_thruster_tentacle_end_clearance_mm;
    std::vector<TubeSample> const at_the_boundary = {
        TubeSample{.radius_mm = 25.0},
        TubeSample{.center_mm = {exact, 0.0, 0.0}, .radius_mm = 25.0, .arc_mm = exact}};
    EXPECT_TRUE(thrusterTentaclePath(at_the_boundary).empty());
    EXPECT_TRUE(thrusterTentaclePath(straightPath(exact / 2.0)).empty());
    EXPECT_TRUE(thrusterTentaclePath(straightPath(0.0)).empty());
}

}  // namespace
}  // namespace unbound::render
