/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// render/tube_path.hpp against its Doxygen: the Bezier span, the knot spline's relations, the
// sampled tube path's samples, arcs, radii and frames, the lookup by arc length, the mitred
// surface point and the telescope cut.
#include "src/unbound/render/tube_path.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>
#include <vector>

#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/detail_level.hpp"
#include "unbound/common/vec3.hpp"

namespace unbound::render {
namespace {

using V = Vec3<double>;

constexpr double k_exact_tol = 1e-9;

V add(V const& a, V const& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V sub(V const& a, V const& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V scale(V const& a, double s) { return {a.x * s, a.y * s, a.z * s}; }
double dot(V const& a, V const& b) { return (a.x * b.x) + (a.y * b.y) + (a.z * b.z); }
V cross(V const& a, V const& b) {
    return {(a.y * b.z) - (a.z * b.y), (a.z * b.x) - (a.x * b.z), (a.x * b.y) - (a.y * b.x)};
}
double norm(V const& a) { return std::sqrt(dot(a, a)); }
V unit(V const& a) { return scale(a, 1.0 / norm(a)); }

void expectNear(V const& got, V const& want, double tol = k_exact_tol) {
    EXPECT_NEAR(got.x, want.x, tol);
    EXPECT_NEAR(got.y, want.y, tol);
    EXPECT_NEAR(got.z, want.z, tol);
}

void expectSameDirection(V const& a, V const& b) { expectNear(unit(a), unit(b)); }

void expectSameSpans(std::vector<CubicSpan> const& got, std::vector<CubicSpan> const& want) {
    ASSERT_EQ(got.size(), want.size());
    for (std::size_t s = 0; s < got.size(); ++s) {
        for (std::size_t c = 0; c < 4; ++c) expectNear(got[s].control_mm[c], want[s].control_mm[c]);
    }
}

void expectSameSample(TubeSample const& got, TubeSample const& want) {
    expectNear(got.center_mm, want.center_mm);
    expectNear(got.tangent, want.tangent);
    expectNear(got.normal, want.normal);
    expectNear(got.across, want.across);
    EXPECT_NEAR(got.radius_mm, want.radius_mm, k_exact_tol);
    EXPECT_NEAR(got.arc_mm, want.arc_mm, k_exact_tol);
}

double distanceToSegment(V const& p, V const& a, V const& b) {
    V const ab = sub(b, a);
    double const t = std::fmin(1.0, std::fmax(0.0, dot(sub(p, a), ab) / dot(ab, ab)));
    return norm(sub(p, add(a, scale(ab, t))));
}

// The straight span from `a` to `b` with evenly spaced controls.
CubicSpan straight(V const& a, V const& b) {
    return {{a, add(a, scale(sub(b, a), 1.0 / 3.0)), add(a, scale(sub(b, a), 2.0 / 3.0)), b}};
}

std::vector<V> const k_bent_three{{0, 0, 0}, {300, 40, 120}, {420, 260, 90}};
std::vector<V> const k_bent_four{{0, 0, 0}, {300, 40, 120}, {420, 260, 90}, {380, 500, -60}};

std::vector<CubicSpan> bentSpans() { return knotSpline(k_bent_four); }

void expectFrameOrthonormal(TubeSample const& s) {
    EXPECT_NEAR(norm(s.tangent), 1.0, k_exact_tol);
    EXPECT_NEAR(norm(s.normal), 1.0, k_exact_tol);
    EXPECT_NEAR(norm(s.across), 1.0, k_exact_tol);
    EXPECT_NEAR(dot(s.tangent, s.normal), 0.0, k_exact_tol);
    EXPECT_NEAR(dot(s.tangent, s.across), 0.0, k_exact_tol);
    EXPECT_NEAR(dot(s.normal, s.across), 0.0, k_exact_tol);
    expectNear(s.across, cross(s.tangent, s.normal));
}

TEST(CubicSpanPointTest, TheEndsAreTheFirstAndLastControl) {
    CubicSpan const span{{V{1, 2, 3}, V{40, -5, 6}, V{-7, 80, 9}, V{10, 11, 120}}};
    expectNear(cubicSpanPoint(span, 0.0), span.control_mm[0]);
    expectNear(cubicSpanPoint(span, 1.0), span.control_mm[3]);
}

TEST(CubicSpanPointTest, TheMidpointIsTheBernsteinWeightedControls) {
    CubicSpan const span{{V{0, 0, 0}, V{8, 0, 0}, V{0, 16, 0}, V{0, 0, 8}}};
    expectNear(cubicSpanPoint(span, 0.5), {3, 6, 1});
}

TEST(CubicSpanPointTest, EvenCollinearControlsInterpolateLinearlyAndExtrapolateOutside) {
    V const a{10, -20, 30};
    V const b{70, 40, -30};
    CubicSpan const span = straight(a, b);
    for (double const t : {-0.5, 0.0, 0.1, 0.25, 0.5, 0.9, 1.0, 1.5}) {
        SCOPED_TRACE(t);
        expectNear(cubicSpanPoint(span, t), add(a, scale(sub(b, a), t)));
    }
}

TEST(KnotSplineTest, NoKnotOrOneKnotIsEmpty) {
    EXPECT_TRUE(knotSpline({}).empty());
    std::array<V, 1> const one{V{1, 2, 3}};
    EXPECT_TRUE(knotSpline(one).empty());
}

TEST(KnotSplineTest, TwoKnotsGiveOneStraightSpanWithControlsAtTheThirds) {
    std::array<V, 2> const knots{V{10, 0, 5}, V{100, 60, -40}};
    expectSameSpans(knotSpline(knots), {straight(knots[0], knots[1])});
}

TEST(KnotSplineTest, BentKnotsGiveOneSpanPerPairFromKnotToKnot) {
    for (std::vector<V> const* knots : {&k_bent_three, &k_bent_four}) {
        SCOPED_TRACE(knots->size());
        std::vector<CubicSpan> const spans = knotSpline(*knots);
        ASSERT_EQ(spans.size(), knots->size() - 1);
        for (std::size_t i = 0; i < spans.size(); ++i) {
            expectNear(spans[i].control_mm[0], (*knots)[i]);
            expectNear(spans[i].control_mm[3], (*knots)[i + 1]);
        }
    }
}

TEST(KnotSplineTest, AtEveryInteriorKnotBothSpansLeaveInTheSameDirection) {
    for (std::vector<V> const* knots : {&k_bent_three, &k_bent_four}) {
        SCOPED_TRACE(knots->size());
        std::vector<CubicSpan> const spans = knotSpline(*knots);
        ASSERT_EQ(spans.size(), knots->size() - 1);
        for (std::size_t i = 1; i < spans.size(); ++i) {
            SCOPED_TRACE(i);
            expectSameDirection(sub(spans[i - 1].control_mm[3], spans[i - 1].control_mm[2]),
                                sub(spans[i].control_mm[1], spans[i].control_mm[0]));
        }
    }
}

TEST(KnotSplineTest, TheInteriorTangentIsTheChordDirectionsWeightedByTheOtherChordsLength) {
    std::vector<CubicSpan> const spans = knotSpline(k_bent_three);
    ASSERT_EQ(spans.size(), 2u);
    V const before = sub(k_bent_three[1], k_bent_three[0]);
    V const after = sub(k_bent_three[2], k_bent_three[1]);
    double const before_mm = norm(before);
    double const after_mm = norm(after);
    V const weighted{(before.x * after_mm / before_mm) + (after.x * before_mm / after_mm),
                     (before.y * after_mm / before_mm) + (after.y * before_mm / after_mm),
                     (before.z * after_mm / before_mm) + (after.z * before_mm / after_mm)};
    expectSameDirection(sub(spans[1].control_mm[1], spans[1].control_mm[0]), weighted);
}

TEST(KnotSplineTest, AKnotFoldingBackOnItsNeighbourKeepsTheIncomingTangent) {
    std::array<V, 3> const knots{V{0, 0, 0}, V{100, 0, 0}, V{0, 0, 0}};
    std::vector<CubicSpan> const spans = knotSpline(knots);
    ASSERT_EQ(spans.size(), 2u);
    expectSameDirection(sub(spans[1].control_mm[1], spans[1].control_mm[0]), V{1, 0, 0});
}

TEST(KnotSplineTest, EverySpanStaysWithinAThirdOfItsChordOfTheChordSegment) {
    std::vector<CubicSpan> const spans = bentSpans();
    ASSERT_EQ(spans.size(), k_bent_four.size() - 1);
    for (std::size_t i = 0; i < spans.size(); ++i) {
        V const a = k_bent_four[i];
        V const b = k_bent_four[i + 1];
        double const limit = norm(sub(b, a)) / 3.0;
        for (int k = 0; k <= 64; ++k) {
            V const p = cubicSpanPoint(spans[i], k / 64.0);
            EXPECT_LE(distanceToSegment(p, a, b), limit + k_exact_tol);
        }
    }
}

TEST(KnotSplineTest, ARepeatedKnotIsDroppedWhereverItSits) {
    std::vector<CubicSpan> const want = knotSpline(k_bent_three);
    V const k0 = k_bent_three[0];
    V const k1 = k_bent_three[1];
    V const k2 = k_bent_three[2];
    expectSameSpans(knotSpline(std::vector<V>{k0, k0, k1, k2}), want);
    expectSameSpans(knotSpline(std::vector<V>{k0, k1, k1, k1, k2}), want);
    expectSameSpans(knotSpline(std::vector<V>{k0, k1, k2, k2}), want);
}

TEST(KnotSplineTest, AllKnotsEqualIsEmpty) {
    EXPECT_TRUE(knotSpline(std::vector<V>{{5, 5, 5}, {5, 5, 5}, {5, 5, 5}}).empty());
}

TEST(KnotSplineTest, KnotsAreDroppedOnlyBelowTheMinimumDistance) {
    EXPECT_TRUE(knotSpline(std::vector<V>{{0, 0, 0}, {5e-7, 0, 0}}).empty());
    EXPECT_EQ(knotSpline(std::vector<V>{{0, 0, 0}, {2e-6, 0, 0}}).size(), 1u);
}

TEST(KnotSplineTest, TheDropDistanceIsMeasuredFromThePreviousKeptKnot) {
    std::vector<V> const creeping{{0, 0, 0}, {6e-7, 0, 0}, {1.2e-6, 0, 0}};
    std::vector<CubicSpan> const spans = knotSpline(creeping);
    ASSERT_EQ(spans.size(), 1u);
    EXPECT_NEAR(spans[0].control_mm[3].x, creeping[2].x, 1e-12);
}

TEST(SampleTubeTest, NoSpansIsEmpty) { EXPECT_TRUE(sampleTube({}, 4, 10.0, 8.0).empty()); }

TEST(SampleTubeTest, OneSpanOnePieceIsItsTwoEnds) {
    std::array<CubicSpan, 1> const spans{straight({1, 2, 3}, {50, 2, 3})};
    std::vector<TubeSample> const path = sampleTube(spans, 1, 10.0, 8.0);
    ASSERT_EQ(path.size(), 2u);
    expectNear(path[0].center_mm, {1, 2, 3});
    expectNear(path[1].center_mm, {50, 2, 3});
}

TEST(SampleTubeTest, SamplesWalkEverySpanAtEvenParametersThenTheLastEnd) {
    std::vector<CubicSpan> const spans = bentSpans();
    constexpr std::size_t k_n = 5;
    std::vector<TubeSample> const path = sampleTube(spans, k_n, 10.0, 8.0);
    ASSERT_EQ(path.size(), (k_n * spans.size()) + 1);
    for (std::size_t s = 0; s < spans.size(); ++s) {
        for (std::size_t j = 0; j < k_n; ++j) {
            expectNear(path[(s * k_n) + j].center_mm,
                       cubicSpanPoint(spans[s], static_cast<double>(j) / k_n));
        }
    }
    expectNear(path.front().center_mm, spans.front().control_mm[0]);
    expectNear(path.back().center_mm, spans.back().control_mm[3]);
}

TEST(SampleTubeTest, ArcStartsAtZeroAndIsTheRunningChordSum) {
    std::vector<TubeSample> const path = sampleTube(bentSpans(), 6, 10.0, 8.0);
    ASSERT_FALSE(path.empty());
    EXPECT_DOUBLE_EQ(path[0].arc_mm, 0.0);
    double sum = 0.0;
    for (std::size_t j = 1; j < path.size(); ++j) {
        sum += norm(sub(path[j].center_mm, path[j - 1].center_mm));
        EXPECT_GE(path[j].arc_mm, path[j - 1].arc_mm);
        EXPECT_NEAR(path[j].arc_mm, sum, k_exact_tol);
    }
}

TEST(SampleTubeTest, RadiusRunsFromRootToTipLinearlyInArc) {
    constexpr double k_root = 12.0;
    constexpr double k_tip = 7.0;
    std::vector<TubeSample> const path = sampleTube(bentSpans(), 6, k_root, k_tip);
    ASSERT_FALSE(path.empty());
    double const total = path.back().arc_mm;
    EXPECT_NEAR(path.front().radius_mm, k_root, k_exact_tol);
    EXPECT_NEAR(path.back().radius_mm, k_tip, k_exact_tol);
    for (TubeSample const& s : path) {
        EXPECT_NEAR(s.radius_mm, k_root + ((k_tip - k_root) * s.arc_mm / total), k_exact_tol);
    }
}

TEST(SampleTubeTest, EqualRootAndTipGiveAConstantRadius) {
    for (TubeSample const& s : sampleTube(bentSpans(), 4, 9.0, 9.0)) {
        EXPECT_NEAR(s.radius_mm, 9.0, k_exact_tol);
    }
}

TEST(SampleTubeTest, APointPathKeepsTheRootRadiusAndTheDefaultFrame) {
    V const p{0, 0, 0};
    std::array<CubicSpan, 1> const spans{CubicSpan{{p, p, p, p}}};
    std::vector<TubeSample> const path = sampleTube(spans, 3, 10.0, 2.0);
    ASSERT_EQ(path.size(), 4u);
    for (TubeSample const& s : path) {
        EXPECT_DOUBLE_EQ(s.radius_mm, 10.0);
        EXPECT_DOUBLE_EQ(s.arc_mm, 0.0);
        expectNear(s.tangent, {1, 0, 0});
        expectNear(s.normal, {0, 0, 1});
        expectFrameOrthonormal(s);
    }
}

TEST(SampleTubeTest, TangentIsTheUnitChordToTheNextSampleAndTheLastFromThePrevious) {
    std::vector<TubeSample> const path = sampleTube(bentSpans(), 4, 10.0, 8.0);
    ASSERT_GE(path.size(), 2u);
    for (std::size_t j = 0; j + 1 < path.size(); ++j) {
        expectNear(path[j].tangent, unit(sub(path[j + 1].center_mm, path[j].center_mm)));
    }
    std::size_t const last = path.size() - 1;
    expectNear(path[last].tangent, unit(sub(path[last].center_mm, path[last - 1].center_mm)));
}

TEST(SampleTubeTest, AZeroChordKeepsThePreviousTangent) {
    V const corner{10, 0, 0};
    std::array<CubicSpan, 3> const spans{straight({0, 0, 0}, corner),
                                         CubicSpan{{corner, corner, corner, corner}},
                                         straight(corner, {10, 10, 0})};
    std::vector<TubeSample> const path = sampleTube(spans, 1, 5.0, 5.0);
    ASSERT_EQ(path.size(), 4u);
    expectNear(path[1].tangent, {1, 0, 0});
    expectNear(path[2].tangent, {0, 1, 0});
    EXPECT_DOUBLE_EQ(path[2].arc_mm, path[1].arc_mm);
}

TEST(SampleTubeTest, EveryFrameIsOrthonormalAndRightHanded) {
    for (TubeSample const& s : sampleTube(bentSpans(), 8, 10.0, 8.0)) expectFrameOrthonormal(s);
}

TEST(SampleTubeTest, TheFirstNormalIsWorldUpOrthogonalToTheTangent) {
    std::array<CubicSpan, 1> const spans{straight({0, 0, 0}, {300, 0, 400})};
    std::vector<TubeSample> const path = sampleTube(spans, 2, 5.0, 5.0);
    ASSERT_FALSE(path.empty());
    expectNear(path[0].normal, {-0.8, 0, 0.6});
}

TEST(SampleTubeTest, AVerticalStartTakesWorldXAsItsNormal) {
    std::array<CubicSpan, 1> const spans{straight({0, 0, 0}, {0, 0, 100})};
    std::vector<TubeSample> const path = sampleTube(spans, 2, 5.0, 5.0);
    ASSERT_FALSE(path.empty());
    expectNear(path[0].normal, {1, 0, 0});
    expectNear(path[0].across, {0, 1, 0});
}

TEST(SampleTubeTest, AStraightPathKeepsOneFrame) {
    std::array<CubicSpan, 2> const spans{straight({0, 0, 0}, {120, 50, 30}),
                                         straight({120, 50, 30}, {240, 100, 60})};
    std::vector<TubeSample> const path = sampleTube(spans, 4, 5.0, 3.0);
    ASSERT_FALSE(path.empty());
    for (TubeSample const& s : path) {
        expectNear(s.tangent, path[0].tangent);
        expectNear(s.normal, path[0].normal);
        expectNear(s.across, path[0].across);
    }
}

TEST(SampleTubeTest, APathThroughAVerticalTangentKeepsAFiniteTransportedFrame) {
    std::vector<V> const knots{{0, 0, 0}, {100, 0, 100}, {100, 0, 300}, {200, 0, 400}};
    std::vector<CubicSpan> const spans = knotSpline(knots);
    std::vector<TubeSample> const path = sampleTube(spans, 8, 5.0, 4.0);
    ASSERT_FALSE(path.empty());
    for (std::size_t j = 0; j < path.size(); ++j) {
        expectFrameOrthonormal(path[j]);
        if (j > 0) EXPECT_GT(dot(path[j].normal, path[j - 1].normal), 0.0);
    }
}

TEST(SampleTubeTest, ATangentTurningOntoThePreviousNormalTakesThePreviousAcross) {
    std::array<CubicSpan, 2> const spans{straight({0, 0, 0}, {100, 0, 0}),
                                         straight({100, 0, 0}, {100, 0, 100})};
    std::vector<TubeSample> const path = sampleTube(spans, 1, 5.0, 5.0);
    ASSERT_EQ(path.size(), 3u);
    expectNear(path[0].normal, {0, 0, 1});
    expectNear(path[1].tangent, {0, 0, 1});
    expectNear(path[1].normal, path[0].across);
    expectFrameOrthonormal(path[1]);
}

TEST(TubeSampleAtTest, ArcOutsideThePathClampsToItsEnds) {
    std::vector<TubeSample> const path = sampleTube(bentSpans(), 4, 10.0, 8.0);
    ASSERT_FALSE(path.empty());
    expectSameSample(tubeSampleAt(path, -50.0), path.front());
    expectSameSample(tubeSampleAt(path, path.back().arc_mm + 50.0), path.back());
}

TEST(TubeSampleAtTest, ASamplesOwnArcReturnsThatSample) {
    std::vector<TubeSample> const path = sampleTube(bentSpans(), 4, 10.0, 8.0);
    for (TubeSample const& s : path) expectSameSample(tubeSampleAt(path, s.arc_mm), s);
}

TEST(TubeSampleAtTest, MidwayIsTheAverageWithTheLowerSamplesFrameAndTheAskedArc) {
    std::vector<TubeSample> const path = sampleTube(bentSpans(), 4, 10.0, 8.0);
    ASSERT_GE(path.size(), 2u);
    for (std::size_t j = 0; j + 1 < path.size(); ++j) {
        TubeSample const& lo = path[j];
        TubeSample const& hi = path[j + 1];
        double const arc = (lo.arc_mm + hi.arc_mm) / 2.0;
        TubeSample const got = tubeSampleAt(path, arc);
        expectNear(got.center_mm, scale(add(lo.center_mm, hi.center_mm), 0.5));
        EXPECT_NEAR(got.radius_mm, (lo.radius_mm + hi.radius_mm) / 2.0, k_exact_tol);
        expectNear(got.tangent, lo.tangent);
        expectNear(got.normal, lo.normal);
        expectNear(got.across, lo.across);
        EXPECT_NEAR(got.arc_mm, arc, k_exact_tol);
    }
}

TEST(TubeSampleAtTest, OfSeveralSamplesAtOneArcTheLastIsReturned) {
    std::vector<TubeSample> path(3);
    path[1].arc_mm = 5.0;
    path[1].radius_mm = 1.0;
    path[2].arc_mm = 5.0;
    path[2].radius_mm = 2.0;
    EXPECT_DOUBLE_EQ(tubeSampleAt(path, 5.0).radius_mm, 2.0);
}

TEST(TubeSampleAtTest, ASingleSamplePathReturnsItForAnyArc) {
    TubeSample const only{.center_mm = {1, 2, 3},
                          .tangent = {1, 0, 0},
                          .normal = {0, 0, 1},
                          .across = {0, -1, 0},
                          .radius_mm = 4.0,
                          .arc_mm = 0.0};
    std::array<TubeSample, 1> const path{only};
    for (double const arc : {-1.0, 0.0, 1.0}) expectSameSample(tubeSampleAt(path, arc), only);
}

// A path whose centres are exactly `points`: every span is sampled at its two ends only.
std::vector<TubeSample> polylinePath(std::vector<V> const& points) {
    std::vector<CubicSpan> spans;
    for (std::size_t i = 0; i + 1 < points.size(); ++i) {
        spans.push_back({{points[i], points[i], points[i + 1], points[i + 1]}});
    }
    return sampleTube(spans, 1, 10.0, 10.0);
}

// Three points in the plane z = 0 turning by `degrees` at the middle one.
std::vector<TubeSample> bentBy(double degrees) {
    double const radians = degrees * std::numbers::pi / 180.0;
    return polylinePath(
        {{0, 0, 0}, {100, 0, 0}, {100 + (100 * std::cos(radians)), 100 * std::sin(radians), 0}});
}

V ownFrameDirection(TubeSample const& s, double angle) {
    return add(scale(s.across, std::cos(angle)), scale(s.normal, std::sin(angle)));
}

V ownFramePoint(TubeSample const& s, double angle, double offset_mm) {
    return add(s.center_mm, scale(ownFrameDirection(s, angle), offset_mm));
}

double distanceToLine(V const& p, V const& a, V const& b) {
    V const along = unit(sub(b, a));
    V const rel = sub(p, a);
    return norm(sub(rel, scale(along, dot(rel, along))));
}

std::array<double, 6> const k_angles{0.0, 0.7, std::numbers::pi / 2.0, 2.5, std::numbers::pi, 5.0};
constexpr double k_offset_mm = 12.0;

std::vector<TubeSample> curvedPath() {
    std::vector<CubicSpan> const spans = bentSpans();
    return sampleTube(spans, 4, 30.0, 20.0);
}

TEST(TubeMitredPointTest, TheFirstAndLastSampleUseTheirOwnFrame) {
    std::vector<TubeSample> const path = curvedPath();
    for (double const angle : k_angles) {
        expectNear(tubeMitredPoint(path, 0, angle, k_offset_mm),
                   ownFramePoint(path.front(), angle, k_offset_mm));
        expectNear(tubeMitredPoint(path, path.size() - 1, angle, k_offset_mm),
                   ownFramePoint(path.back(), angle, k_offset_mm));
    }
}

TEST(TubeMitredPointTest, OnAStraightPathEveryPointUsesItsOwnFrame) {
    std::vector<TubeSample> const path = polylinePath({{0, 0, 0}, {50, 20, 10}, {100, 40, 20}});
    for (double const angle : k_angles) {
        expectNear(tubeMitredPoint(path, 1, angle, k_offset_mm),
                   ownFramePoint(path[1], angle, k_offset_mm));
    }
}

TEST(TubeMitredPointTest, AnInteriorPointIsTheDocumentedShiftAlongTheTangent) {
    std::vector<TubeSample> const path = curvedPath();
    for (std::size_t i = 1; i + 1 < path.size(); ++i) {
        V const m = unit(add(path[i].tangent, path[i - 1].tangent));
        for (double const angle : k_angles) {
            V const d = ownFrameDirection(path[i], angle);
            V const shifted = sub(d, scale(path[i].tangent, dot(d, m) / dot(path[i].tangent, m)));
            expectNear(tubeMitredPoint(path, i, angle, k_offset_mm),
                       add(path[i].center_mm, scale(shifted, k_offset_mm)));
        }
    }
}

TEST(TubeMitredPointTest, AnInteriorPointIsOnTheBisectingPlaneAtTheOffsetFromBothChords) {
    std::vector<V> const points{{0, 0, 0}, {100, 10, 20}, {170, 90, 30}, {180, 190, -40}};
    std::vector<TubeSample> const path = polylinePath(points);
    for (std::size_t i = 1; i + 1 < path.size(); ++i) {
        V const m = unit(add(path[i].tangent, path[i - 1].tangent));
        for (double const angle : k_angles) {
            V const got = tubeMitredPoint(path, i, angle, k_offset_mm);
            EXPECT_NEAR(dot(sub(got, points[i]), m), 0.0, k_exact_tol);
            EXPECT_NEAR(distanceToLine(got, points[i - 1], points[i]), k_offset_mm, k_exact_tol);
            EXPECT_NEAR(distanceToLine(got, points[i], points[i + 1]), k_offset_mm, k_exact_tol);
        }
    }
}

TEST(TubeMitredPointTest, AChordBetweenConsecutivePointsKeepsTheOffsetFromTheTubesChord) {
    std::vector<V> const points{{0, 0, 0}, {100, 0, 0}, {170, 70, 0}, {170, 170, 0}};
    std::vector<TubeSample> const path = polylinePath(points);
    for (double const angle : k_angles) {
        for (std::size_t i = 0; i + 1 < path.size(); ++i) {
            V const a = tubeMitredPoint(path, i, angle, k_offset_mm);
            V const b = tubeMitredPoint(path, i + 1, angle, k_offset_mm);
            for (double const t : {0.0, 0.25, 0.5, 0.75, 1.0}) {
                V const on_chord = add(a, scale(sub(b, a), t));
                EXPECT_NEAR(distanceToLine(on_chord, points[i], points[i + 1]), k_offset_mm,
                            k_exact_tol);
            }
        }
    }
}

TEST(TubeMitredPointTest, TheInsideOfABendStaysOutOfTheTubeWhereTheOwnFramePointCutsIn) {
    std::vector<TubeSample> const path = bentBy(60.0);
    // The path turns towards +y, so the inside of the bend is the side facing +y on the first
    // chord: the sample's in-plane frame direction with the positive +y component.
    double const inside = path[1].across.y > 0.0 ? 0.0 : std::numbers::pi;
    V const own = ownFramePoint(path[1], inside, k_offset_mm);
    V const mitred = tubeMitredPoint(path, 1, inside, k_offset_mm);
    EXPECT_LT(distanceToSegment(own, path[1].center_mm, path[0].center_mm), k_offset_mm);
    EXPECT_NEAR(distanceToLine(mitred, path[0].center_mm, path[1].center_mm), k_offset_mm,
                k_exact_tol);
}

TEST(TubeMitredPointTest, ABendJustBelowTheLimitIsMitred) {
    std::vector<TubeSample> const path = bentBy(119.0);
    V const got = tubeMitredPoint(path, 1, 0.0, k_offset_mm);
    V const own = ownFramePoint(path[1], 0.0, k_offset_mm);
    EXPECT_GT(norm(sub(got, own)), 1.0);
}

TEST(TubeMitredPointTest, ABendSharperThanTheLimitUsesTheOwnFrame) {
    for (double const degrees : {121.0, 150.0, 180.0}) {
        SCOPED_TRACE(degrees);
        std::vector<TubeSample> const path = bentBy(degrees);
        for (double const angle : k_angles) {
            expectNear(tubeMitredPoint(path, 1, angle, k_offset_mm),
                       ownFramePoint(path[1], angle, k_offset_mm));
        }
    }
}

TEST(TubeMitredPointTest, NoPointIsNearerItsCentreThanTheOffset) {
    std::vector<TubeSample> const path = curvedPath();
    for (std::size_t i = 0; i < path.size(); ++i) {
        for (double const angle : k_angles) {
            V const got = tubeMitredPoint(path, i, angle, k_offset_mm);
            EXPECT_GE(norm(sub(got, path[i].center_mm)), k_offset_mm - k_exact_tol);
        }
    }
}

TEST(TubeMitredPointTest, AZeroOffsetIsTheCentre) {
    std::vector<TubeSample> const path = curvedPath();
    for (std::size_t i = 0; i < path.size(); ++i) {
        expectNear(tubeMitredPoint(path, i, 0.7, 0.0), path[i].center_mm);
    }
}

// Two samples on the straight line from the origin along `direction` for `length_mm`.
std::vector<TubeSample> straightPath(V const& direction, double length_mm, double radius_mm) {
    std::array<CubicSpan, 1> const spans{straight({0, 0, 0}, scale(direction, length_mm))};
    return sampleTube(spans, 1, radius_mm, radius_mm);
}

std::vector<TubeSample> telescopePath() {
    std::vector<CubicSpan> const spans = knotSpline(k_bent_four);
    return sampleTube(spans, k_tentacle_samples_per_span, 30.0, 24.0);
}

double chord(TelescopeSleeve const& sleeve) { return norm(sub(sleeve.end_mm, sleeve.start_mm)); }

std::array<std::size_t, 4> const k_sleeve_counts{1, 2, 5, 9};

TEST(TelescopeTubeTest, AnEmptyPathIsEmpty) {
    TelescopeTube const tube = telescopeTube({}, 4);
    EXPECT_TRUE(tube.sleeves.empty());
    EXPECT_TRUE(tube.rings.empty());
}

TEST(TelescopeTubeTest, OneSampleIsEmpty) {
    std::vector<TubeSample> const path = straightPath({1, 0, 0}, 100.0, 10.0);
    TelescopeTube const tube = telescopeTube(std::span(path).first(1), 4);
    EXPECT_TRUE(tube.sleeves.empty());
    EXPECT_TRUE(tube.rings.empty());
}

TEST(TelescopeTubeTest, AZeroLengthPathIsEmpty) {
    V const point{5, 6, 7};
    std::array<CubicSpan, 2> const spans{straight(point, point), straight(point, point)};
    std::vector<TubeSample> const path = sampleTube(spans, 4, 10.0, 10.0);
    ASSERT_GE(path.size(), 2u);
    TelescopeTube const tube = telescopeTube(path, 4);
    EXPECT_TRUE(tube.sleeves.empty());
    EXPECT_TRUE(tube.rings.empty());
}

TEST(TelescopeTubeTest, OneSleeveSpansThePathWithNoRing) {
    std::vector<TubeSample> const path = telescopePath();
    TelescopeTube const tube = telescopeTube(path, 1);
    ASSERT_EQ(tube.sleeves.size(), 1u);
    EXPECT_TRUE(tube.rings.empty());
    expectNear(tube.sleeves[0].start_mm, path.front().center_mm);
    expectNear(tube.sleeves[0].end_mm, path.back().center_mm);
}

TEST(TelescopeTubeTest, ThereAreNSleevesAndNMinusOneRings) {
    std::vector<TubeSample> const straight_path = straightPath({0, 1, 0}, 200.0, 10.0);
    std::vector<TubeSample> const curved_path = telescopePath();
    for (std::size_t const n : k_sleeve_counts) {
        SCOPED_TRACE(n);
        for (auto const& path : {straight_path, curved_path}) {
            TelescopeTube const tube = telescopeTube(path, n);
            EXPECT_EQ(tube.sleeves.size(), n);
            EXPECT_EQ(tube.rings.size(), n - 1);
        }
    }
}

TEST(TelescopeTubeTest, EverySleeveAndRingIsTheDocumentedCutOfThePath) {
    std::vector<TubeSample> const path = telescopePath();
    double const length = path.back().arc_mm;
    constexpr std::size_t k_n = 5;
    TelescopeTube const tube = telescopeTube(path, k_n);
    ASSERT_EQ(tube.sleeves.size(), k_n);
    ASSERT_EQ(tube.rings.size(), k_n - 1);
    auto const at = [&](std::size_t k) {
        return tubeSampleAt(path, static_cast<double>(k) * length / static_cast<double>(k_n));
    };
    for (std::size_t k = 0; k < k_n; ++k) {
        SCOPED_TRACE(k);
        TelescopeSleeve const& sleeve = tube.sleeves[k];
        expectNear(sleeve.start_mm, at(k).center_mm);
        expectNear(sleeve.end_mm, at(k + 1).center_mm);
        EXPECT_NEAR(sleeve.start_radius_mm, at(k).radius_mm, k_exact_tol);
        EXPECT_NEAR(sleeve.end_radius_mm, k_telescope_cone_share * at(k).radius_mm, k_exact_tol);
    }
    for (std::size_t k = 1; k < k_n; ++k) {
        SCOPED_TRACE(k);
        TelescopeRing const& ring = tube.rings[k - 1];
        expectNear(ring.center_mm, at(k).center_mm);
        expectNear(ring.axis, at(k).tangent);
        EXPECT_NEAR(ring.radius_mm, k_telescope_ring_radius_share * at(k).radius_mm, k_exact_tol);
        double const spacing_mm = path.back().arc_mm / static_cast<double>(k_n);
        double const floor_mm = std::min(k_telescope_ring_min_half_width_mm, spacing_mm / 2.0);
        EXPECT_NEAR(ring.half_width_mm,
                    std::max(k_telescope_ring_half_width_share * at(k).radius_mm, floor_mm),
                    k_exact_tol);
    }
}

TEST(TelescopeTubeTest, TheEndsLieOnThePathsFirstAndLastCentre) {
    std::vector<TubeSample> const path = telescopePath();
    for (std::size_t const n : k_sleeve_counts) {
        SCOPED_TRACE(n);
        TelescopeTube const tube = telescopeTube(path, n);
        ASSERT_EQ(tube.sleeves.size(), n);
        expectNear(tube.sleeves.front().start_mm, path.front().center_mm);
        expectNear(tube.sleeves.back().end_mm, path.back().center_mm);
    }
}

TEST(TelescopeTubeTest, EachSleeveEndsWhereTheNextStartsOnTheRingBetweenThem) {
    std::vector<TubeSample> const path = telescopePath();
    TelescopeTube const tube = telescopeTube(path, 6);
    ASSERT_EQ(tube.sleeves.size(), 6u);
    ASSERT_EQ(tube.rings.size(), 5u);
    for (std::size_t k = 0; k + 1 < tube.sleeves.size(); ++k) {
        SCOPED_TRACE(k);
        expectNear(tube.sleeves[k].end_mm, tube.sleeves[k + 1].start_mm);
        expectNear(tube.sleeves[k].end_mm, tube.rings[k].center_mm);
    }
}

TEST(TelescopeTubeTest, OnAStraightPathChordsEqualTheShareAndRingsAreEvenlySpaced) {
    constexpr double k_length = 300.0;
    constexpr std::size_t k_n = 6;
    V const direction = unit({1, 2, -2});
    std::vector<TubeSample> const path = straightPath(direction, k_length, 10.0);
    TelescopeTube const tube = telescopeTube(path, k_n);
    ASSERT_EQ(tube.sleeves.size(), k_n);
    ASSERT_EQ(tube.rings.size(), k_n - 1);
    double const share = k_length / static_cast<double>(k_n);
    for (TelescopeSleeve const& sleeve : tube.sleeves)
        EXPECT_NEAR(chord(sleeve), share, k_exact_tol);
    for (std::size_t r = 0; r + 1 < tube.rings.size(); ++r) {
        EXPECT_NEAR(norm(sub(tube.rings[r + 1].center_mm, tube.rings[r].center_mm)), share,
                    k_exact_tol);
    }
    for (TelescopeRing const& ring : tube.rings) expectSameDirection(ring.axis, direction);
}

TEST(TelescopeTubeTest, OnACurvedPathNoChordExceedsTheArcShare) {
    std::vector<TubeSample> const path = telescopePath();
    for (std::size_t const n : k_sleeve_counts) {
        SCOPED_TRACE(n);
        TelescopeTube const tube = telescopeTube(path, n);
        double const share = path.back().arc_mm / static_cast<double>(n);
        for (TelescopeSleeve const& sleeve : tube.sleeves) {
            EXPECT_LE(chord(sleeve), share + k_exact_tol);
            EXPECT_GT(chord(sleeve), 0.0);
        }
    }
}

TEST(TelescopeTubeTest, DoublingAStraightPathDoublesTheSpacingAndKeepsTheCounts) {
    constexpr std::size_t k_n = 5;
    std::vector<TubeSample> const short_path = straightPath({0, 0, 1}, 120.0, 10.0);
    std::vector<TubeSample> const long_path = straightPath({0, 0, 1}, 240.0, 10.0);
    TelescopeTube const short_tube = telescopeTube(short_path, k_n);
    TelescopeTube const long_tube = telescopeTube(long_path, k_n);
    ASSERT_EQ(short_tube.sleeves.size(), long_tube.sleeves.size());
    ASSERT_EQ(short_tube.rings.size(), long_tube.rings.size());
    for (std::size_t k = 0; k < short_tube.sleeves.size(); ++k) {
        EXPECT_NEAR(chord(long_tube.sleeves[k]), 2.0 * chord(short_tube.sleeves[k]), k_exact_tol);
    }
}

TEST(TelescopeTubeTest, EachSleeveNarrowsByTheConeShare) {
    TelescopeTube const tube = telescopeTube(telescopePath(), 6);
    ASSERT_FALSE(tube.sleeves.empty());
    for (TelescopeSleeve const& sleeve : tube.sleeves) {
        EXPECT_NEAR(sleeve.end_radius_mm, k_telescope_cone_share * sleeve.start_radius_mm,
                    k_exact_tol);
        EXPECT_LT(sleeve.end_radius_mm, sleeve.start_radius_mm);
    }
}

TEST(TelescopeTubeTest, EachRingIsWiderThanBothSleeveEndsItCovers) {
    TelescopeTube const tube = telescopeTube(telescopePath(), 6);
    ASSERT_EQ(tube.rings.size() + 1, tube.sleeves.size());
    for (std::size_t r = 0; r < tube.rings.size(); ++r) {
        SCOPED_TRACE(r);
        EXPECT_GT(tube.rings[r].radius_mm, tube.sleeves[r].end_radius_mm);
        EXPECT_GT(tube.rings[r].radius_mm, tube.sleeves[r + 1].start_radius_mm);
    }
}

// A straight tube of `sleeve_count * spacing_mm` along +x at constant radius, the radius giving
// the bare share half width `share_width_mm`.
TelescopeTube tubeOfShareWidth(double share_width_mm, double spacing_mm, std::size_t sleeve_count) {
    std::vector<TubeSample> const path =
        straightPath({1, 0, 0}, spacing_mm * static_cast<double>(sleeve_count),
                     share_width_mm / k_telescope_ring_half_width_share);
    return telescopeTube(path, sleeve_count);
}

void expectRingHalfWidths(TelescopeTube const& tube, std::size_t ring_count, double want_mm) {
    ASSERT_EQ(tube.rings.size(), ring_count);
    for (TelescopeRing const& ring : tube.rings) {
        EXPECT_NEAR(ring.half_width_mm, want_mm, k_exact_tol);
    }
}

TEST(TelescopeTubeTest, AThinTubesRingsAreRaisedToTheFloor) {
    double const floor_mm = k_telescope_ring_min_half_width_mm;
    expectRingHalfWidths(tubeOfShareWidth(floor_mm / 2.0, floor_mm * 8.0, 4), 3, floor_mm);
}

TEST(TelescopeTubeTest, AThickTubesRingsKeepTheShareAboveTheFloor) {
    double const floor_mm = k_telescope_ring_min_half_width_mm;
    expectRingHalfWidths(tubeOfShareWidth(floor_mm * 2.0, floor_mm * 8.0, 4), 3, floor_mm * 2.0);
}

TEST(TelescopeTubeTest, AShareExactlyAtTheFloorIsTheFloor) {
    double const floor_mm = k_telescope_ring_min_half_width_mm;
    expectRingHalfWidths(tubeOfShareWidth(floor_mm, floor_mm * 8.0, 4), 3, floor_mm);
}

TEST(TelescopeTubeTest, OnATaperAcrossTheFloorOnlyTheThinRingsAreRaised) {
    double const floor_mm = k_telescope_ring_min_half_width_mm;
    constexpr std::size_t k_n = 8;
    double const length = floor_mm * 4.0 * static_cast<double>(k_n);
    std::array<CubicSpan, 1> const spans{straight({0, 0, 0}, {length, 0, 0})};
    double const root = floor_mm * 2.0 / k_telescope_ring_half_width_share;
    std::vector<TubeSample> const path = sampleTube(spans, 1, root, root / 8.0);
    TelescopeTube const tube = telescopeTube(path, k_n);
    ASSERT_EQ(tube.rings.size(), k_n - 1);
    EXPECT_GT(tube.rings.front().half_width_mm, floor_mm);
    EXPECT_NEAR(tube.rings.back().half_width_mm, floor_mm, k_exact_tol);
    for (std::size_t r = 0; r + 1 < tube.rings.size(); ++r) {
        EXPECT_GE(tube.rings[r].half_width_mm, tube.rings[r + 1].half_width_mm);
    }
}

TEST(TelescopeTubeTest, OnAShortThinTubeTheFloorStopsWhereBandsTouch) {
    double const floor_mm = k_telescope_ring_min_half_width_mm;
    double const spacing_mm = floor_mm;
    TelescopeTube const tube = tubeOfShareWidth(floor_mm / 8.0, spacing_mm, 4);
    expectRingHalfWidths(tube, 3, spacing_mm / 2.0);
    ASSERT_EQ(tube.rings.size(), 3u);
    for (std::size_t r = 0; r + 1 < tube.rings.size(); ++r) {
        TelescopeRing const& near_ring = tube.rings[r];
        TelescopeRing const& far_ring = tube.rings[r + 1];
        EXPECT_NEAR(near_ring.center_mm.x + near_ring.half_width_mm,
                    far_ring.center_mm.x - far_ring.half_width_mm, k_exact_tol);
    }
}

TEST(TelescopeTubeTest, TheFloorIsReachedExactlyWhereHalfTheSpacingEqualsIt) {
    double const floor_mm = k_telescope_ring_min_half_width_mm;
    expectRingHalfWidths(tubeOfShareWidth(floor_mm / 8.0, floor_mm * 2.0, 4), 3, floor_mm);
}

TEST(TelescopeTubeTest, OnAShortTubeAShareAboveHalfTheSpacingButBelowTheFloorIsKept) {
    double const floor_mm = k_telescope_ring_min_half_width_mm;
    double const share_mm = floor_mm * 0.75;
    expectRingHalfWidths(tubeOfShareWidth(share_mm, floor_mm, 4), 3, share_mm);
}

TEST(TelescopeTubeTest, AShareWiderThanTheSpacingIsKeptAndThoseRingsOverlap) {
    double const floor_mm = k_telescope_ring_min_half_width_mm;
    double const spacing_mm = floor_mm;
    double const share_mm = floor_mm * 2.0;
    TelescopeTube const tube = tubeOfShareWidth(share_mm, spacing_mm, 4);
    expectRingHalfWidths(tube, 3, share_mm);
    ASSERT_EQ(tube.rings.size(), 3u);
    EXPECT_GT(tube.rings[0].center_mm.x + tube.rings[0].half_width_mm,
              tube.rings[1].center_mm.x - tube.rings[1].half_width_mm);
}

// The tip-over-root share the contract states for a linear taper, from the constants its formula
// uses, so it follows a retune of either.
double taperBound(std::size_t sleeve_count) {
    double const q = ((2.0 * k_telescope_cone_share) - k_telescope_ring_radius_share) /
                     (k_telescope_ring_radius_share - k_telescope_cone_share);
    return q / (static_cast<double>(sleeve_count) + q);
}

TelescopeTube taperedTube(double tip_share, std::size_t sleeve_count) {
    constexpr double k_root = 100.0;
    std::array<CubicSpan, 1> const spans{straight({0, 0, 0}, {900, 0, 0})};
    std::vector<TubeSample> const path = sampleTube(spans, 1, k_root, tip_share * k_root);
    return telescopeTube(path, sleeve_count);
}

std::array<std::size_t, 4> const k_ringed_sleeve_counts{2, 3, 5, 9};
constexpr double k_taper_margin = 0.01;

TEST(TelescopeTubeTest, WithinTheTaperBoundEachRingIsWiderThanBothSleeveEnds) {
    for (std::size_t const n : k_ringed_sleeve_counts) {
        SCOPED_TRACE(n);
        TelescopeTube const tube = taperedTube(taperBound(n) + k_taper_margin, n);
        ASSERT_EQ(tube.rings.size(), n - 1);
        for (std::size_t r = 0; r < tube.rings.size(); ++r) {
            SCOPED_TRACE(r);
            EXPECT_GT(tube.rings[r].radius_mm, tube.sleeves[r].end_radius_mm);
            EXPECT_GT(tube.rings[r].radius_mm, tube.sleeves[r + 1].start_radius_mm);
        }
    }
}

TEST(TelescopeTubeTest, BeyondTheTaperBoundARingIsStillWiderThanTheSleeveAfterIt) {
    for (std::size_t const n : k_ringed_sleeve_counts) {
        SCOPED_TRACE(n);
        TelescopeTube const tube = taperedTube(taperBound(n) - k_taper_margin, n);
        ASSERT_EQ(tube.rings.size(), n - 1);
        for (std::size_t r = 0; r < tube.rings.size(); ++r) {
            SCOPED_TRACE(r);
            EXPECT_GT(tube.rings[r].radius_mm, tube.sleeves[r + 1].start_radius_mm);
        }
    }
}

TEST(TelescopeTubeTest, BeyondTheTaperBoundTheLastRingFailsToCoverTheSleeveBeforeIt) {
    for (std::size_t const n : k_ringed_sleeve_counts) {
        SCOPED_TRACE(n);
        TelescopeTube const tube = taperedTube(taperBound(n) - k_taper_margin, n);
        ASSERT_EQ(tube.sleeves.size(), n);
        ASSERT_EQ(tube.rings.size(), n - 1);
        EXPECT_LT(tube.rings.back().radius_mm, tube.sleeves[n - 2].end_radius_mm);
    }
}

TEST(TelescopeTubeTest, RingAxesAreUnit) {
    TelescopeTube const tube = telescopeTube(telescopePath(), 9);
    ASSERT_FALSE(tube.rings.empty());
    for (TelescopeRing const& ring : tube.rings) {
        EXPECT_NEAR(norm(ring.axis), 1.0, k_exact_tol);
    }
}

TEST(TelescopeTubeTest, AJunctionOnASpotWhereThePathStallsStaysOnThePath) {
    V const a{0, 0, 0};
    V const b{100, 0, 0};
    V const c{200, 0, 0};
    std::array<CubicSpan, 3> const spans{straight(a, b), straight(b, b), straight(b, c)};
    std::vector<TubeSample> const path = sampleTube(spans, 2, 10.0, 10.0);
    TelescopeTube const tube = telescopeTube(path, 2);
    ASSERT_EQ(tube.sleeves.size(), 2u);
    ASSERT_EQ(tube.rings.size(), 1u);
    expectNear(tube.rings[0].center_mm, b);
    EXPECT_NEAR(norm(tube.rings[0].axis), 1.0, k_exact_tol);
}

TEST(TelescopeTubeTest, TheSameInputGivesTheSameTube) {
    std::vector<TubeSample> const path = telescopePath();
    std::vector<TubeSample> const rebuilt_path = telescopePath();
    TelescopeTube const first = telescopeTube(path, 6);
    TelescopeTube const second = telescopeTube(rebuilt_path, 6);
    auto const expect_same = [](V const& got, V const& want) {
        EXPECT_EQ(got.x, want.x);
        EXPECT_EQ(got.y, want.y);
        EXPECT_EQ(got.z, want.z);
    };
    ASSERT_EQ(first.sleeves.size(), 6u);
    ASSERT_EQ(second.sleeves.size(), 6u);
    ASSERT_EQ(first.rings.size(), 5u);
    ASSERT_EQ(second.rings.size(), 5u);
    for (std::size_t k = 0; k < first.sleeves.size(); ++k) {
        SCOPED_TRACE(k);
        expect_same(first.sleeves[k].start_mm, second.sleeves[k].start_mm);
        expect_same(first.sleeves[k].end_mm, second.sleeves[k].end_mm);
        EXPECT_EQ(first.sleeves[k].start_radius_mm, second.sleeves[k].start_radius_mm);
        EXPECT_EQ(first.sleeves[k].end_radius_mm, second.sleeves[k].end_radius_mm);
    }
    for (std::size_t k = 0; k < first.rings.size(); ++k) {
        SCOPED_TRACE(k);
        expect_same(first.rings[k].center_mm, second.rings[k].center_mm);
        expect_same(first.rings[k].axis, second.rings[k].axis);
        EXPECT_EQ(first.rings[k].radius_mm, second.rings[k].radius_mm);
        EXPECT_EQ(first.rings[k].half_width_mm, second.rings[k].half_width_mm);
    }
}

// ---- thinnedTubePath ----

std::vector<TubeSample> straightPath(std::size_t samples) {
    std::vector<TubeSample> path;
    for (std::size_t i = 0; i < samples; ++i) {
        double const x = 10.0 * static_cast<double>(i);
        path.push_back(TubeSample{.center_mm = {x, 0.5 * x, -x},
                                  .tangent = {1.0, 0.0, 0.0},
                                  .normal = {0.0, 0.0, 1.0},
                                  .across = {0.0, -1.0, 0.0},
                                  .radius_mm = 30.0 - static_cast<double>(i),
                                  .arc_mm = x});
    }
    return path;
}

bool sameSample(TubeSample const& a, TubeSample const& b) {
    auto same = [](V const& p, V const& q) { return p.x == q.x && p.y == q.y && p.z == q.z; };
    return same(a.center_mm, b.center_mm) && same(a.tangent, b.tangent) &&
           same(a.normal, b.normal) && same(a.across, b.across) && a.radius_mm == b.radius_mm &&
           a.arc_mm == b.arc_mm;
}

std::size_t thinnedCount(std::size_t n, std::size_t stride) {
    return ((n - 1 + stride - 1) / stride) + 1;
}

// First and last equal the input's, every kept sample is an input sample bit for bit and the
// indices strictly increase.
void expectSubsequence(std::vector<TubeSample> const& path, std::vector<TubeSample> const& thin) {
    ASSERT_FALSE(thin.empty());
    EXPECT_TRUE(sameSample(thin.front(), path.front()));
    EXPECT_TRUE(sameSample(thin.back(), path.back()));
    std::size_t next = 0;
    for (TubeSample const& kept : thin) {
        while (next < path.size() && !sameSample(path[next], kept)) ++next;
        ASSERT_LT(next, path.size()) << "kept sample not found in order";
        ++next;
    }
}

TEST(ThinnedTubePath, EmptyOneAndTwoSamplesAreCopies) {
    for (std::size_t n : {0U, 1U, 2U}) {
        auto const path = straightPath(n);
        for (std::size_t stride : {1U, 2U, 4U, 9U}) {
            auto const thin = thinnedTubePath(path, stride);
            ASSERT_EQ(thin.size(), path.size()) << n << " " << stride;
            for (std::size_t i = 0; i < n; ++i) EXPECT_TRUE(sameSample(thin[i], path[i]));
        }
    }
}

TEST(ThinnedTubePath, StrideOneIsACopy) {
    auto const path = straightPath(7);
    auto const thin = thinnedTubePath(path, 1);
    ASSERT_EQ(thin.size(), path.size());
    for (std::size_t i = 0; i < path.size(); ++i) EXPECT_TRUE(sameSample(thin[i], path[i]));
}

TEST(ThinnedTubePath, LengthAMultipleOfTheStrideKeepsEveryStrideThWithoutDuplicate) {
    auto const path = straightPath(9);  // n - 1 = 8
    for (std::size_t stride : {2U, 4U}) {
        auto const thin = thinnedTubePath(path, stride);
        ASSERT_EQ(thin.size(), thinnedCount(9, stride));
        for (std::size_t k = 0; k < thin.size(); ++k) {
            EXPECT_TRUE(sameSample(thin[k], path[k * stride]));
        }
        expectSubsequence(path, thin);
    }
}

TEST(ThinnedTubePath, LengthNotAMultipleAppendsTheLastSample) {
    auto const path = straightPath(8);  // n - 1 = 7
    for (std::size_t stride : {2U, 3U, 4U}) {
        auto const thin = thinnedTubePath(path, stride);
        ASSERT_EQ(thin.size(), thinnedCount(8, stride));
        for (std::size_t k = 0; k + 1 < thin.size(); ++k) {
            EXPECT_TRUE(sameSample(thin[k], path[k * stride]));
        }
        EXPECT_TRUE(sameSample(thin.back(), path.back()));
        expectSubsequence(path, thin);
    }
}

TEST(ThinnedTubePath, StrideLargerThanThePathKeepsFirstAndLastOnly) {
    auto const path = straightPath(5);
    auto const thin = thinnedTubePath(path, 10);
    ASSERT_EQ(thin.size(), 2U);
    EXPECT_TRUE(sameSample(thin[0], path.front()));
    EXPECT_TRUE(sameSample(thin[1], path.back()));
}

TEST(ThinnedTubePath, DocumentedCountForManyLengthsAndStrides) {
    for (std::size_t n = 2; n <= 20; ++n) {
        auto const path = straightPath(n);
        for (std::size_t stride = 1; stride <= 6; ++stride) {
            auto const thin = thinnedTubePath(path, stride);
            EXPECT_EQ(thin.size(), thinnedCount(n, stride)) << n << " " << stride;
            expectSubsequence(path, thin);
        }
    }
}

// Smoke: a sampled knot-spline path thinned at the stride of every level keeps its ends, and a
// tube's radius on a 1080-pixel, 59-degree scale picks near, mid and far at three distances.
TEST(TubeDetailSmoke, SampledSplineThinnedPerLevelAtThreeDistances) {
    using render3d::DetailLevel;
    constexpr double k_radius_mm = 40.0;
    auto const spans = knotSpline(k_bent_four);
    auto const path = sampleTube(spans, k_tentacle_samples_per_span, k_radius_mm, k_radius_mm);
    ASSERT_GE(path.size(), 3U);
    for (DetailLevel level : {DetailLevel::k_near, DetailLevel::k_mid, DetailLevel::k_far}) {
        auto const thin = thinnedTubePath(path, render3d::tubeDetailStride(level));
        ASSERT_GE(thin.size(), 2U);
        expectNear(thin.front().center_mm, path.front().center_mm, 0.0);
        expectNear(thin.back().center_mm, path.back().center_mm, 0.0);
        EXPECT_LE(thin.size(), path.size());
    }

    render3d::DetailScale const scale{.px_per_radian = 1080.0 / (59.0 * std::numbers::pi / 180.0),
                                      .ortho_px_per_mm = 0.0};
    render3d::Vec3 const cam{0.0, 0.0, 0.0};
    // The distance at which the radius covers exactly `px`.
    auto distance_for = [&](double px) { return k_radius_mm * scale.px_per_radian / px; };
    auto level_at = [&](double distance_mm) {
        return render3d::tubeDetailLevel(render3d::projectedSizePx(
            scale, cam, render3d::Vec3{distance_mm, 0.0, 0.0}, k_radius_mm));
    };
    EXPECT_EQ(level_at(distance_for(2.0 * render3d::k_tube_near_radius_px)), DetailLevel::k_near);
    EXPECT_EQ(level_at(distance_for(
                  0.5 * (render3d::k_tube_mid_radius_px + render3d::k_tube_near_radius_px))),
              DetailLevel::k_mid);
    EXPECT_EQ(level_at(distance_for(0.5 * render3d::k_tube_mid_radius_px)), DetailLevel::k_far);
}

}  // namespace
}  // namespace unbound::render
