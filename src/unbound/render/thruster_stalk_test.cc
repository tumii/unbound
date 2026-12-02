/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// render/thruster_stalk.hpp against its Doxygen: the stalk's root, bell and curve for every
// relation of the exhaust axis to the root's tangent, and the DEEP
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

double dotOf(V const& a, V const& b) { return (a.x * b.x) + (a.y * b.y) + (a.z * b.z); }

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

TEST(ThrusterStalkTest, TheBellsBackMovesContinuouslyOverTheWholeTurn) {
    double const step = 1e-3;
    for (double angle = 0.0; angle + step <= 2.0 * std::numbers::pi; angle += step) {
        V const before = thrusterStalk(k_root, k_rest, k_center, axisAt(angle), 22.0, 25.0).bell_mm;
        V const after =
            thrusterStalk(k_root, k_rest, k_center, axisAt(angle + step), 22.0, 25.0).bell_mm;
        EXPECT_LE(length(minus(after, before)), 2.0 * step * (k_thruster_nozzle_length_mm + 22.0))
            << angle;
    }
}

TEST(ThrusterStalkTest, AStraightCurveHasItsPointsInOrderAlongTheChord) {
    V const chord = unit(V{3.0, -2.0, 6.0});
    double const depth = 22.0;
    V const center = plus(k_root, scaled(chord, 400.0 - depth));
    ThrusterStalk const stalk = thrusterStalk(k_root, chord, center, chord, depth, 25.0);
    double previous = -1.0;
    for (V const& control : stalk.curve.control_mm) {
        double const along = dotOf(minus(control, k_root), chord);
        EXPECT_GT(along, previous);
        previous = along;
    }
}

TEST(ThrusterStalkTest, AnOutletDeeperThanTheBellPutsTheBellsBackAheadOfTheCentre) {
    for (V const& axis : exhaustAxes()) {
        for (double const depth : {0.0, 2.0 * k_thruster_nozzle_length_mm}) {
            ThrusterStalk const stalk = thrusterStalk(k_root, k_rest, k_center, axis, depth, 25.0);
            double const ahead = dotOf(minus(stalk.bell_mm, k_center), axis);
            if (depth > k_thruster_nozzle_length_mm) {
                EXPECT_GT(ahead, 0.0);
            } else {
                EXPECT_LT(ahead, 0.0);
            }
            expectNear(stalk.curve.control_mm[3], stalk.bell_mm);
            expectNear(stalk.bell_mm,
                       minus(stalk.nozzle_mm, scaled(axis, k_thruster_nozzle_length_mm)));
        }
    }
}

TEST(ThrusterStalkTest, TheRootComesBackUnchanged) {
    forEveryStalkClass([](V const& axis, double, double depth) {
        expectNear(thrusterStalk(k_root, k_rest, k_center, axis, depth, 25.0).root_mm, k_root, 0.0);
    });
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

// --- the arrival reach cap ---

// The uncapped handle `s L` of a stalk.
double handleOf(ThrusterStalk const& stalk) {
    return k_thruster_stiffness * length(minus(stalk.bell_mm, stalk.root_mm));
}

void expectSameStalk(ThrusterStalk const& got, ThrusterStalk const& want) {
    for (std::size_t i = 0; i < 4; ++i)
        expectNear(got.curve.control_mm[i], want.curve.control_mm[i]);
    expectNear(got.root_mm, want.root_mm, 0.0);
    expectNear(got.bell_mm, want.bell_mm, 0.0);
    expectNear(got.nozzle_mm, want.nozzle_mm, 0.0);
    expectNear(got.axis, want.axis, 0.0);
    EXPECT_EQ(got.radius_mm, want.radius_mm);
}

TEST(ThrusterStalkTest, AReachAtOrPastTheHandleGivesTheUncappedStalk) {
    forEveryStalkClass([](V const& axis, double, double depth) {
        ThrusterStalk const plain = thrusterStalk(k_root, k_rest, k_center, axis, depth, 25.0);
        double const handle = handleOf(plain);
        for (double const reach : {handle, handle * 1.5, handle + 1000.0}) {
            SCOPED_TRACE(reach);
            expectSameStalk(thrusterStalk(k_root, k_rest, k_center, axis, depth, 25.0, reach),
                            plain);
        }
    });
}

TEST(ThrusterStalkTest, AShorterReachShortensOnlyTheArrivalHandleAlongTheSameArrival) {
    forEveryStalkClass([](V const& axis, double, double depth) {
        ThrusterStalk const plain = thrusterStalk(k_root, k_rest, k_center, axis, depth, 25.0);
        double const handle = handleOf(plain);
        for (double const reach : {handle * 0.5, handle * 0.01, handle - 1e-3}) {
            SCOPED_TRACE(reach);
            ThrusterStalk const capped =
                thrusterStalk(k_root, k_rest, k_center, axis, depth, 25.0, reach);
            V const arrival = minus(capped.curve.control_mm[3], capped.curve.control_mm[2]);
            EXPECT_NEAR(length(arrival), reach, k_exact_tol);
            expectNear(unit(arrival), arrivalOf(plain));
            expectNear(capped.curve.control_mm[0], plain.curve.control_mm[0]);
            expectNear(capped.curve.control_mm[1], plain.curve.control_mm[1]);
            expectNear(capped.curve.control_mm[3], plain.curve.control_mm[3]);
            expectNear(capped.bell_mm, plain.bell_mm, 0.0);
            expectNear(capped.nozzle_mm, plain.nozzle_mm, 0.0);
            expectNear(capped.axis, plain.axis, 0.0);
            EXPECT_EQ(capped.radius_mm, plain.radius_mm);
        }
    });
}

TEST(ThrusterStalkTest, ARootOnTheBellsBackGivesFourEqualPointsAtAnyReach) {
    for (V const& axis : exhaustAxes()) {
        double const depth = 22.0;
        V const root = plus(k_center, scaled(axis, depth - k_thruster_nozzle_length_mm));
        for (double const reach : {1.0, 35.0}) {
            ThrusterStalk const stalk =
                thrusterStalk(root, k_rest, k_center, axis, depth, 25.0, reach);
            for (V const& control : stalk.curve.control_mm) expectNear(control, root);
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

// --- thrusterLeadIn ---

TEST(ThrusterLeadInTest, StartsLeadDirectionBesideTheRootAndEndsOnItAlongItsTangent) {
    V const lead = unit(V{1.0, -2.0, 0.0});
    for (V const& tangent : exhaustAxes()) {
        CubicSpan const span = thrusterLeadIn(k_root, tangent, lead);
        double const l = k_thruster_lead_in_mm;
        V const start = plus(k_root, scaled(lead, l));
        expectNear(span.control_mm[0], start);
        expectNear(span.control_mm[1], minus(start, scaled(lead, l / 3.0)));
        expectNear(span.control_mm[2], minus(k_root, scaled(tangent, l / 3.0)));
        expectNear(span.control_mm[3], k_root, 0.0);
    }
}

TEST(ThrusterLeadInTest, JoinsTheStalkWithoutAKink) {
    V const up{0.0, 0.0, 1.0};
    V const forward{0.0, 1.0, 0.0};
    for (V const& axis : exhaustAxes()) {
        ThrusterStalk const stalk = thrusterStalk(k_root, k_rest, k_center, axis, 10.0, 25.0);
        CubicSpan const lead =
            thrusterLeadIn(k_root, k_rest, thrusterLeadDirection(k_rest, up, forward));
        V const in = unit(minus(lead.control_mm[3], lead.control_mm[2]));
        V const out = unit(minus(stalk.curve.control_mm[1], stalk.curve.control_mm[0]));
        expectNear(in, out);
    }
}

// --- thrusterRingClearArcMm ---

// A straight sampled path from `from` to `to`.
std::vector<TubeSample> pathFrom(V const& from, V const& to) {
    std::array<CubicSpan, 1> const spans{
        CubicSpan{.control_mm = {from, plus(from, scaled(minus(to, from), 1.0 / 3.0)),
                                 plus(from, scaled(minus(to, from), 2.0 / 3.0)), to}}};
    return sampleTube(spans, k_thruster_stalk_samples, 25.0, 25.0);
}

bool clearOf(TubeSample const& s, std::span<std::vector<TubeSample> const> others) {
    for (std::vector<TubeSample> const& other : others) {
        for (TubeSample const& o : other) {
            if (length(minus(s.center_mm, o.center_mm)) < k_thruster_ring_clearance_mm) {
                return false;
            }
        }
    }
    return true;
}

TEST(ThrusterRingClearArcTest, AnEmptyPathGivesZeroAndNoOthersTheStart) {
    std::vector<std::vector<TubeSample>> const none;
    std::vector<TubeSample> const empty;
    EXPECT_EQ(thrusterRingClearArcMm(empty, none), 0.0);
    std::vector<TubeSample> const path = pathFrom(V{}, V{300.0, 0.0, 0.0});
    EXPECT_EQ(thrusterRingClearArcMm(path, none), path.front().arc_mm);
}

TEST(ThrusterRingClearArcTest, AFarOtherGivesTheStartAndOneOnTheEndGivesTheLength) {
    std::vector<TubeSample> const path = pathFrom(V{}, V{300.0, 0.0, 0.0});
    std::vector<std::vector<TubeSample>> const far{
        pathFrom(V{0.0, 1000.0, 0.0}, V{300.0, 1000.0, 0.0})};
    EXPECT_EQ(thrusterRingClearArcMm(path, far), path.front().arc_mm);
    std::vector<std::vector<TubeSample>> const at_end{
        pathFrom(V{300.0, 5.0, 0.0}, V{300.0, 500.0, 0.0})};
    EXPECT_EQ(thrusterRingClearArcMm(path, at_end), path.back().arc_mm);
}

// Two trunks leaving one root apart: the arc is the first sample from which every later one clears
// the other, and the sample before it does not.
TEST(ThrusterRingClearArcTest, IsTheFirstSampleFromWhichEverySampleClearsTheOthers) {
    std::vector<TubeSample> const path = pathFrom(V{}, V{300.0, 0.0, 0.0});
    std::vector<std::vector<TubeSample>> const others{pathFrom(V{}, V{0.0, 300.0, 0.0})};
    double const arc = thrusterRingClearArcMm(path, others);
    EXPECT_GT(arc, path.front().arc_mm);
    EXPECT_LT(arc, path.back().arc_mm);
    std::size_t first = path.size();
    for (std::size_t i = 0; i < path.size(); ++i) {
        if (path[i].arc_mm == arc) first = i;
    }
    ASSERT_LT(first, path.size()) << "the arc is a sample's";
    for (std::size_t i = first; i < path.size(); ++i) EXPECT_TRUE(clearOf(path[i], others)) << i;
    EXPECT_FALSE(clearOf(path[first - 1], others));
}

// --- thrusterAntennaFrom ---

void expectSameTube(TelescopeTube const& got, TelescopeTube const& want) {
    expectSameGeometryButTheHalfWidth(got, want);
    for (std::size_t i = 0; i < std::min(got.rings.size(), want.rings.size()); ++i) {
        EXPECT_EQ(got.rings[i].half_width_mm, want.rings[i].half_width_mm);
    }
}

TEST(ThrusterAntennaFromTest, AnEmptyPathGivesAnEmptyTube) {
    std::vector<TubeSample> const empty;
    TelescopeTube const tube = thrusterAntennaFrom(empty, 10.0);
    EXPECT_TRUE(tube.sleeves.empty());
    EXPECT_TRUE(tube.rings.empty());
}

TEST(ThrusterAntennaFromTest, FromTheStartOrBeforeItIsThePlainAntenna) {
    std::vector<TubeSample> const path = straightPath(400.0);
    for (double const from : {0.0, -5.0}) {
        expectSameTube(thrusterAntennaFrom(path, from), thrusterAntenna(path));
    }
}

TEST(ThrusterAntennaFromTest, FromTheEndOrPastItKeepsTheSleevesAndNoRing) {
    std::vector<TubeSample> const path = straightPath(400.0);
    TelescopeTube const plain = thrusterAntenna(path);
    for (double const from : {path.back().arc_mm, path.back().arc_mm + 50.0}) {
        TelescopeTube const tube = thrusterAntennaFrom(path, from);
        EXPECT_TRUE(tube.rings.empty());
        ASSERT_EQ(tube.sleeves.size(), plain.sleeves.size());
        for (std::size_t i = 0; i < plain.sleeves.size(); ++i) {
            expectNear(tube.sleeves[i].start_mm, plain.sleeves[i].start_mm, 0.0);
            expectNear(tube.sleeves[i].end_mm, plain.sleeves[i].end_mm, 0.0);
        }
    }
}

TEST(ThrusterAntennaFromTest, BetweenItIsOnePlainSleeveThenTheAntennaOfTheRest) {
    for (double const from : {37.0, 200.0, 333.3}) {
        SCOPED_TRACE(from);
        // A bent path, so the rest is not a mere shift of the whole.
        ThrusterStalk const stalk =
            thrusterStalk(k_root, k_rest, k_center, k_orthogonal, 10.0, 25.0);
        std::array<CubicSpan, 1> const spans{stalk.curve};
        std::vector<TubeSample> const path =
            sampleTube(spans, k_thruster_stalk_samples, 25.0, 25.0);
        double const total = path.back().arc_mm;
        if (from >= total) continue;
        TubeSample const k = tubeSampleAt(path, from);
        std::vector<TubeSample> rest{k};
        for (TubeSample const& s : path) {
            if (s.arc_mm > from) rest.push_back(s);
        }
        for (TubeSample& s : rest) s.arc_mm -= from;
        TelescopeTube const want = thrusterAntenna(rest);
        TelescopeTube const tube = thrusterAntennaFrom(path, from);
        ASSERT_EQ(tube.sleeves.size(), want.sleeves.size() + 1);
        expectNear(tube.sleeves[0].start_mm, path.front().center_mm, 0.0);
        expectNear(tube.sleeves[0].end_mm, k.center_mm, 0.0);
        EXPECT_EQ(tube.sleeves[0].start_radius_mm, path.front().radius_mm);
        EXPECT_EQ(tube.sleeves[0].end_radius_mm, k.radius_mm);
        for (std::size_t i = 0; i < want.sleeves.size(); ++i) {
            expectNear(tube.sleeves[i + 1].start_mm, want.sleeves[i].start_mm, 0.0);
            expectNear(tube.sleeves[i + 1].end_mm, want.sleeves[i].end_mm, 0.0);
        }
        expectNear(tube.sleeves.back().end_mm, path.back().center_mm, k_exact_tol);
        ASSERT_EQ(tube.rings.size(), want.rings.size());
        for (std::size_t i = 0; i < want.rings.size(); ++i) {
            expectNear(tube.rings[i].center_mm, want.rings[i].center_mm, 0.0);
            EXPECT_EQ(tube.rings[i].half_width_mm, want.rings[i].half_width_mm);
        }
    }
}

TEST(ThrusterLeadDirectionTest, IsUnitLevelAndTurnsLessThanARightAngleFromBehindTheTangent) {
    V const up = unit(V{0.2, -0.1, 1.0});
    V const forward = unit(minus(V{0.0, 1.0, 0.0}, scaled(up, dotOf(V{0.0, 1.0, 0.0}, up))));
    for (V const& tangent : exhaustAxes()) {
        V const d = thrusterLeadDirection(tangent, up, forward);
        EXPECT_NEAR(length(d), 1.0, k_exact_tol);
        EXPECT_NEAR(dotOf(d, up), 0.0, k_exact_tol);
        EXPECT_GT(dotOf(d, scaled(tangent, -1.0)), 0.0);
        CubicSpan const lead = thrusterLeadIn(k_root, tangent, d);
        EXPECT_NEAR(dotOf(minus(lead.control_mm[0], k_root), up), 0.0, k_exact_tol);
    }
}

TEST(ThrusterLeadDirectionTest, ATangentAlongUpLeadsInFromForward) {
    V const up{0.0, 0.0, 1.0};
    V const forward{0.0, 1.0, 0.0};
    for (V const& tangent : {up, scaled(up, -1.0)}) {
        expectNear(thrusterLeadDirection(tangent, up, forward), forward, 0.0);
    }
}

TEST(ThrusterRingClearArcTest, TheViewOverloadGivesTheVectorOverloadsResult) {
    std::vector<TubeSample> const path = pathFrom(V{}, V{300.0, 0.0, 0.0});
    std::vector<std::vector<TubeSample>> const others{
        pathFrom(V{}, V{0.0, 300.0, 0.0}), pathFrom(V{0.0, 1000.0, 0.0}, V{300.0, 1000.0, 0.0})};
    std::vector<std::span<TubeSample const>> views(others.begin(), others.end());
    EXPECT_EQ(thrusterRingClearArcMm(path, std::span<std::span<TubeSample const> const>(views)),
              thrusterRingClearArcMm(path, others));
    std::vector<std::span<TubeSample const>> const none;
    EXPECT_EQ(thrusterRingClearArcMm(path, std::span<std::span<TubeSample const> const>(none)),
              path.front().arc_mm);
}

}  // namespace
}  // namespace unbound::render
