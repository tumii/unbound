// render/thruster_stalk.hpp against its Doxygen: the stalk's root, bell and curve for every
// relation of the exhaust axis to the root's tangent, the drop span to a knee, and the DEEP
// antenna's capped rings.
#include "src/unbound/render/thruster_stalk.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>
#include <vector>

#include "src/unbound/render/tube_path.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/thruster.hpp"

namespace unbound::render {
namespace {

using V = Vec3<double>;

constexpr double k_exact_tol = 1e-9;
constexpr V k_center{1200.0, -800.0, 450.0};
constexpr V k_root{1000.0, -900.0, 300.0};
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

// The direction the documented curve arrives at its bell's back.
V arrivalOf(ThrusterStalk const& stalk) {
    V const chord = unit(minus(stalk.bell_mm, stalk.root_mm));
    double const c = (stalk.axis.x * chord.x) + (stalk.axis.y * chord.y) + (stalk.axis.z * chord.z);
    if (c >= 0.0) return stalk.axis;
    return unit(minus(stalk.axis, scaled(chord, c * (1.0 + k_thruster_arrival_lead))));
}

TEST(ThrusterStalkTest, TheNozzleIsTheOutletAlongTheCurrentAxis) {
    forEveryStalkClass([](V const& axis, double, double depth) {
        ThrusterStalk const stalk = thrusterStalk(k_root, k_rest, k_center, axis, depth, 25.0);
        expectNear(stalk.nozzle_mm, plus(k_center, scaled(axis, depth)));
    });
}

TEST(ThrusterStalkTest, TheCurveRunsFromRootToTheBellsBackWithStiffnessHandles) {
    forEveryStalkClass([](V const& axis, double, double depth) {
        ThrusterStalk const stalk = thrusterStalk(k_root, k_rest, k_center, axis, depth, 25.0);
        double const handle = k_thruster_stiffness * length(minus(stalk.bell_mm, stalk.root_mm));
        expectNear(stalk.curve.control_mm[0], stalk.root_mm);
        expectNear(stalk.curve.control_mm[1], plus(stalk.root_mm, scaled(k_rest, handle)));
        expectNear(stalk.curve.control_mm[2],
                   minus(stalk.bell_mm, scaled(arrivalOf(stalk), handle)));
        expectNear(stalk.curve.control_mm[3], stalk.bell_mm);
        expectNear(stalk.bell_mm,
                   minus(stalk.nozzle_mm, scaled(axis, k_thruster_nozzle_length_mm)));
    });
}

TEST(ThrusterStalkTest, AxisAndRadiusComeBackUnchanged) {
    forEveryStalkClass([](V const& axis, double, double depth) {
        ThrusterStalk const stalk = thrusterStalk(k_root, k_rest, k_center, axis, depth, 12.5);
        expectNear(stalk.axis, axis, 0.0);
        EXPECT_EQ(stalk.radius_mm, 12.5);
    });
}

TEST(ThrusterStalkTest, TheNozzleMovesContinuouslyWithTheAxis) {
    double const depth = 22.0;
    V const turned = unit(plus(k_rest, scaled(k_orthogonal, 1e-3)));
    V const before = thrusterStalk(k_root, k_rest, k_center, k_rest, depth, 25.0).nozzle_mm;
    V const after = thrusterStalk(k_root, k_rest, k_center, turned, depth, 25.0).nozzle_mm;
    EXPECT_LE(length(minus(after, before)), depth * 2e-3);
}

TEST(ThrusterStalkTest, TheSameInputsGiveTheSameStalk) {
    V const axis = unit(V{-3.0, 1.0, 4.0});
    ThrusterStalk const first = thrusterStalk(k_root, k_rest, k_center, axis, 22.0, 25.0);
    ThrusterStalk const second = thrusterStalk(k_root, k_rest, k_center, axis, 22.0, 25.0);
    for (std::size_t i = 0; i < first.curve.control_mm.size(); ++i) {
        expectNear(first.curve.control_mm[i], second.curve.control_mm[i], 0.0);
    }
}

TEST(ThrusterStalkTest, TheCurveLeavesAlongTheTangentAndNeverArrivesBackward) {
    forEveryStalkClass([](V const& axis, double, double depth) {
        ThrusterStalk const stalk = thrusterStalk(k_root, k_rest, k_center, axis, depth, 25.0);
        auto const& control = stalk.curve.control_mm;
        expectNear(unit(minus(control[1], control[0])), k_rest);
        V const arrival = unit(minus(control[3], control[2]));
        expectNear(arrival, arrivalOf(stalk));
        V const chord = unit(minus(stalk.bell_mm, stalk.root_mm));
        double const c = (axis.x * chord.x) + (axis.y * chord.y) + (axis.z * chord.z);
        if (c >= 0.0) {
            expectNear(arrival, axis);
        } else {
            EXPECT_GT((arrival.x * chord.x) + (arrival.y * chord.y) + (arrival.z * chord.z), 0.0);
        }
    });
}

// A chord `u` from the root to a bell's back, and the unit `w` across it.
constexpr V k_chord{3.0 / 7.0, -2.0 / 7.0, 6.0 / 7.0};
constexpr V k_across{6.0 / 7.0, 3.0 / 7.0, -2.0 / 7.0};

// The unit axis at `angle` from the chord, in the plane of `u` and `w`.
V axisAt(double angle) {
    return plus(scaled(k_chord, std::cos(angle)), scaled(k_across, std::sin(angle)));
}

V arrivalAt(double angle) {
    V const axis = axisAt(angle);
    V const center =
        plus(plus(k_root, scaled(k_chord, 400.0)), scaled(axis, k_thruster_nozzle_length_mm));
    ThrusterStalk const stalk = thrusterStalk(k_root, k_rest, center, axis, 0.0, 25.0);
    return unit(minus(stalk.curve.control_mm[3], stalk.curve.control_mm[2]));
}

double alongChord(V const& a) { return (a.x * k_chord.x) + (a.y * k_chord.y) + (a.z * k_chord.z); }

TEST(ThrusterStalkTest, AnExhaustPointingBackArrivesForwardAlongTheChord) {
    for (int degrees = 91; degrees <= 180; ++degrees) {
        SCOPED_TRACE(degrees);
        EXPECT_GT(alongChord(arrivalAt(degrees * std::numbers::pi / 180.0)), 0.0);
    }
}

TEST(ThrusterStalkTest, TheArrivalIsTheAxisUpToThePerpendicular) {
    for (int degrees = 0; degrees <= 90; degrees += 15) {
        SCOPED_TRACE(degrees);
        double const angle = degrees * std::numbers::pi / 180.0;
        expectNear(arrivalAt(angle), axisAt(angle));
    }
}

TEST(ThrusterStalkTest, TheArrivalIsContinuousAcrossThePerpendicular) {
    double const half_turn = std::numbers::pi / 2.0;
    double const step = 1e-6;
    V const at = arrivalAt(half_turn);
    EXPECT_LE(length(minus(arrivalAt(half_turn - step), at)), 4.0 * step);
    EXPECT_LE(length(minus(arrivalAt(half_turn + step), at)), 4.0 * step);
}

TEST(ThrusterStalkTest, TheArrivalVariesContinuouslyOverTheWholeTurn) {
    double const step = 1e-3;
    for (double angle = 0.0; angle + step <= std::numbers::pi; angle += step) {
        EXPECT_LE(length(minus(arrivalAt(angle + step), arrivalAt(angle))), 0.05) << angle;
    }
}

TEST(ThrusterStalkTest, AnAxisAlongTheChordGivesAStraightCurve) {
    V const chord = unit(V{3.0, -2.0, 6.0});
    double const depth = 22.0;
    V const center = plus(k_root, scaled(chord, 400.0 - depth));
    ThrusterStalk const stalk = thrusterStalk(k_root, chord, center, chord, depth, 25.0);
    for (V const& control : stalk.curve.control_mm) {
        V const off = minus(control, k_root);
        expectNear(off, scaled(chord, length(off)), 1e-6);
    }
}

TEST(ThrusterStalkTest, ARootOnTheBellsBackGivesFourEqualFinitePoints) {
    for (V const& axis : exhaustAxes()) {
        double const depth = 22.0;
        V const root = plus(k_center, scaled(axis, depth - k_thruster_nozzle_length_mm));
        ThrusterStalk const stalk = thrusterStalk(root, k_rest, k_center, axis, depth, 25.0);
        for (V const& control : stalk.curve.control_mm) {
            EXPECT_TRUE(std::isfinite(control.x));
            EXPECT_TRUE(std::isfinite(control.y));
            EXPECT_TRUE(std::isfinite(control.z));
            expectNear(control, root);
        }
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
        thrusterStalk(k_root, k_rest, k_center, scaled(k_rest, -1.0), k_pod_outlet_depth_share * r,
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
    for (double const length_mm : {38.0, 62.0, 200.0, 2000.0}) {
        SCOPED_TRACE(length_mm);
        expectCutAtTheKeptArc(straightPath(length_mm));
    }
}

TEST(ThrusterTentaclePathTest, ATaperedPathIsCutByItsLastRadius) {
    std::array<CubicSpan, 1> const spans{
        CubicSpan{.control_mm = {V{}, V{70.0, 0.0, 0.0}, V{140.0, 0.0, 0.0}, V{210.0, 0.0, 0.0}}}};
    expectCutAtTheKeptArc(sampleTube(spans, k_thruster_stalk_samples, 30.0, 12.0));
}

TEST(ThrusterTentaclePathTest, ABentStalkStartsOnItsRootAndEndsOnItsOwnCurve) {
    double const r = 400.0;
    ThrusterStalk const stalk =
        thrusterStalk(k_root, k_rest, k_center, k_orthogonal, k_pod_outlet_depth_share * r, 25.0);
    std::array<CubicSpan, 1> const spans{stalk.curve};
    std::vector<TubeSample> const path = sampleTube(spans, 6, 25.0, 25.0);
    expectCutAtTheKeptArc(path);
    expectNear(thrusterTentaclePath(path).front().center_mm, stalk.root_mm, 0.0);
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

// --- thrusterDropSpan ---

constexpr V k_knee{1030.0, -870.0, 120.0};
constexpr V k_down{0.0, 0.0, -1.0};

double dotOf(V const& a, V const& b) { return (a.x * b.x) + (a.y * b.y) + (a.z * b.z); }

// The tangent pairs at the root and the knee: equal, orthogonal, arbitrary.
std::array<std::array<V, 2>, 3> dropTangents() {
    return {{{k_down, k_down}, {k_rest, k_orthogonal}, {unit(V{-3.0, 1.0, 4.0}), k_down}}};
}

TEST(ThrusterDropSpanTest, RunsFromTheRootToTheKneeWithStiffnessHandlesAlongTheTangents) {
    for (auto const& [root_tangent, knee_tangent] : dropTangents()) {
        CubicSpan const span = thrusterDropSpan(k_root, root_tangent, k_knee, knee_tangent);
        double const handle = k_thruster_stiffness * length(minus(k_knee, k_root));
        expectNear(span.control_mm[0], k_root);
        expectNear(span.control_mm[1], plus(k_root, scaled(root_tangent, handle)));
        expectNear(span.control_mm[2], minus(k_knee, scaled(knee_tangent, handle)));
        expectNear(span.control_mm[3], k_knee);
    }
}

TEST(ThrusterDropSpanTest, LeavesAlongTheRootTangentAndArrivesAlongTheKneeTangent) {
    for (auto const& [root_tangent, knee_tangent] : dropTangents()) {
        auto const& control =
            thrusterDropSpan(k_root, root_tangent, k_knee, knee_tangent).control_mm;
        V const leave = minus(control[1], control[0]);
        V const arrive = minus(control[3], control[2]);
        EXPECT_GT(dotOf(leave, root_tangent), 0.0);
        EXPECT_GT(dotOf(arrive, knee_tangent), 0.0);
        expectNear(unit(leave), root_tangent);
        expectNear(unit(arrive), knee_tangent);
    }
}

TEST(ThrusterDropSpanTest, TheStalkFromTheKneeContinuesInTheSameDirection) {
    for (auto const& [root_tangent, knee_tangent] : dropTangents()) {
        for (V const& axis : exhaustAxes()) {
            auto const& drop =
                thrusterDropSpan(k_root, root_tangent, k_knee, knee_tangent).control_mm;
            auto const& stalk =
                thrusterStalk(k_knee, knee_tangent, k_center, axis, 22.0, 25.0).curve.control_mm;
            expectNear(stalk[0], drop[3]);
            expectNear(unit(minus(stalk[1], stalk[0])), unit(minus(drop[3], drop[2])));
        }
    }
}

TEST(ThrusterDropSpanTest, TangentsAlongTheChordGiveAStraightSpanInOrder) {
    V const chord = unit(minus(k_knee, k_root));
    auto const& control = thrusterDropSpan(k_root, chord, k_knee, chord).control_mm;
    double previous = -1.0;
    for (V const& point : control) {
        V const off = minus(point, k_root);
        double const along = dotOf(off, chord);
        expectNear(off, scaled(chord, along), 1e-6);
        EXPECT_GT(along, previous);
        previous = along;
    }
}

TEST(ThrusterDropSpanTest, ARootOnTheKneeGivesFourEqualPoints) {
    for (auto const& [root_tangent, knee_tangent] : dropTangents()) {
        for (V const& point :
             thrusterDropSpan(k_knee, root_tangent, k_knee, knee_tangent).control_mm) {
            expectNear(point, k_knee, 0.0);
        }
    }
}

TEST(ThrusterDropSpanTest, TheSameInputsGiveTheSameSpan) {
    CubicSpan const first = thrusterDropSpan(k_root, k_rest, k_knee, k_down);
    CubicSpan const second = thrusterDropSpan(k_root, k_rest, k_knee, k_down);
    for (std::size_t i = 0; i < first.control_mm.size(); ++i) {
        expectNear(first.control_mm[i], second.control_mm[i], 0.0);
    }
}

// --- thrusterKneeAntenna ---

// The path past the knee, rebased: the sample on the knee, then every later one, arcs from it.
std::vector<TubeSample> pastTheKnee(std::vector<TubeSample> const& path, double knee_arc_mm) {
    std::vector<TubeSample> rest{tubeSampleAt(path, knee_arc_mm)};
    for (TubeSample const& sample : path) {
        if (sample.arc_mm > knee_arc_mm) rest.push_back(sample);
    }
    for (TubeSample& sample : rest) sample.arc_mm -= knee_arc_mm;
    return rest;
}

void expectSameTube(TelescopeTube const& got, TelescopeTube const& want) {
    expectSameGeometryButTheHalfWidth(got, want);
    for (std::size_t i = 0; i < std::min(got.rings.size(), want.rings.size()); ++i) {
        EXPECT_EQ(got.rings[i].half_width_mm, want.rings[i].half_width_mm);
    }
}

TEST(ThrusterKneeAntennaTest, AnEmptyPathGivesAnEmptyTube) {
    TelescopeTube const tube = thrusterKneeAntenna({}, 10.0);
    EXPECT_TRUE(tube.sleeves.empty());
    EXPECT_TRUE(tube.rings.empty());
}

TEST(ThrusterKneeAntennaTest, AKneeOnOrOutsideThePathGivesThePlainAntenna) {
    std::vector<TubeSample> const path = straightPath(300.0);
    TelescopeTube const plain = thrusterAntenna(path);
    for (double const knee : {-5.0, 0.0, 300.0, 400.0}) {
        SCOPED_TRACE(knee);
        expectSameTube(thrusterKneeAntenna(path, knee), plain);
    }
}

TEST(ThrusterKneeAntennaTest, OneSleeveToTheKneeThenTheAntennaOfTheRebasedRest) {
    std::array<CubicSpan, 1> const spans{
        CubicSpan{.control_mm = {V{}, V{100.0, 0.0, 0.0}, V{200.0, 0.0, 0.0}, V{300.0, 0.0, 0.0}}}};
    std::vector<TubeSample> const path = sampleTube(spans, k_thruster_stalk_samples, 18.0, 25.0);
    for (double const knee : {1.0, 110.0, 150.0, 299.0}) {
        SCOPED_TRACE(knee);
        TubeSample const at = tubeSampleAt(path, knee);
        TelescopeTube const rest = thrusterAntenna(pastTheKnee(path, knee));
        TelescopeTube const tube = thrusterKneeAntenna(path, knee);
        ASSERT_EQ(tube.sleeves.size(), rest.sleeves.size() + 1);
        expectNear(tube.sleeves[0].start_mm, path.front().center_mm, 0.0);
        expectNear(tube.sleeves[0].end_mm, at.center_mm);
        EXPECT_EQ(tube.sleeves[0].start_radius_mm, path.front().radius_mm);
        EXPECT_NEAR(tube.sleeves[0].end_radius_mm, at.radius_mm, k_exact_tol);
        TelescopeTube after = tube;
        after.sleeves.erase(after.sleeves.begin());
        expectSameTube(after, rest);
        if (!rest.sleeves.empty()) {
            EXPECT_NEAR(tube.sleeves[1].start_radius_mm, tube.sleeves[0].end_radius_mm,
                        k_exact_tol);
            expectNear(tube.sleeves.back().end_mm, path.back().center_mm, 1e-6);
        }
        double const clear = (300.0 - knee) / static_cast<double>(k_thruster_antenna_sleeves);
        for (TelescopeRing const& ring : tube.rings) {
            EXPECT_GE(ring.center_mm.x - knee, clear - 1e-6);
        }
    }
}

}  // namespace
}  // namespace unbound::render
