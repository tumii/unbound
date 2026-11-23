// animation/tube_shape.hpp: the classes of `tubeShapeBetween`'s rule (straight, U, root further to
// the side, root on the end's line, root near it), its invariants, its continuity through a side
// flip, and `tubeShapePoint`'s ends and knee.
#include "src/unbound/animation/tube_shape.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <string>
#include <vector>

#include "unbound/common/vec3.hpp"

namespace unbound {
namespace {

using V = Vec3<double>;

constexpr double k_pi = std::numbers::pi;
constexpr double k_rho = 20.0;
constexpr double k_eps = 1e-6;

void expectNear(V const& want, V const& got, double tol = k_eps) {
    EXPECT_NEAR(want.x, got.x, tol);
    EXPECT_NEAR(want.y, got.y, tol);
    EXPECT_NEAR(want.z, got.z, tol);
}

// Distance from `p` to the line through `a` along unit `u`.
double offLine(V const& p, V const& a, V const& u) {
    V const rel = p - a;
    return magnitude(rel - (u * dot(rel, u)));
}

V knee(TubeShape const& s) { return s.leg_mm[3]; }

struct Case {
    std::string name;
    V root;
    V root_tangent;
    V end;
    V end_tangent;
};

// One case per class plus oblique ones; every tangent unit.
std::vector<Case> cases() {
    V const x{1, 0, 0};
    V const z{0, 0, 1};
    return {
        {"straight", {0, 0, 0}, x, {300, 0, 0}, x},
        {"U", {-200, 0, 2 * k_rho}, x, {0, 0, 0}, -x},
        {"further to the side", {50, 0, 100}, z, {0, 0, 0}, x},
        {"on the line, behind", {-200, 0, 0}, x, {0, 0, 0}, x},
        {"on the line, ahead", {200, 0, 0}, -x, {0, 0, 0}, x},
        {"near the line", {-150, 0, k_rho / 2}, x, {0, 0, 0}, x},
        {"oblique", {30, -80, 140}, normalized(V{1, 1, 0}), {-40, 10, 5}, normalized(V{0, 1, 1})},
    };
}

// --- classes ---

TEST(TubeShapeBetweenTest, StraightHasNoBendAndTheLegOnTheSegment) {
    V const root{0, 0, 0};
    V const t{1, 0, 0};
    V const end{300, 0, 0};
    TubeShape const s = tubeShapeBetween(root, t, end, t, k_rho);
    EXPECT_NEAR(s.bend_rad, 0.0, 1e-12);
    EXPECT_DOUBLE_EQ(s.leg_share, 1.0);
    for (V const& p : s.bend_mm) expectNear(end, p);
    for (V const& p : s.leg_mm) {
        EXPECT_NEAR(offLine(p, root, t), 0.0, k_eps);
        EXPECT_GE(p.x, -k_eps);
        EXPECT_LE(p.x, 300.0 + k_eps);
    }
}

TEST(TubeShapeBetweenTest, AnExactUBendsByPiWithTheKneeTwoRadiiAcross) {
    for (double const l : {3 * k_rho, 200.0}) {
        SCOPED_TRACE(l);
        V const t1{-1, 0, 0};
        V const n{0, 0, 1};
        V const end{10, -5, 7};
        // The root `l` back along the arrival line from the end, two radii across: a full U. (The
        // header's class reads `-l end_tangent`; see the tester's report.)
        V const root = end + (t1 * l) + (n * (2 * k_rho));
        TubeShape const s = tubeShapeBetween(root, -t1, end, t1, k_rho);
        EXPECT_NEAR(s.bend_rad, k_pi, 1e-9);
        expectNear(end + (n * (2 * k_rho)), knee(s));
        V const leg_dir = normalized(knee(s) - root);
        for (V const& p : s.leg_mm) EXPECT_NEAR(offLine(p, root, leg_dir), 0.0, k_eps);
    }
}

TEST(TubeShapeBetweenTest, ARootFurtherToTheSideBendsBetweenZeroAndPi) {
    V const t1{1, 0, 0};
    for (V const& root : {V{50, 0, 100}, V{10, 30, 3 * k_rho}}) {
        TubeShape const s = tubeShapeBetween(root, V{0, 0, 1}, V{0, 0, 0}, t1, k_rho);
        EXPECT_GT(s.bend_rad, 0.0);
        EXPECT_LT(s.bend_rad, k_pi);
    }
}

TEST(TubeShapeBetweenTest, ARootOnTheEndsLineHasNoBendAndArrivesAlongTheEndTangent) {
    V const t1{1, 0, 0};
    V const end{0, 0, 0};
    for (V const& root : {V{-200, 0, 0}, V{200, 0, 0}}) {
        SCOPED_TRACE(root.x);
        TubeShape const s = tubeShapeBetween(root, normalized(end - root), end, t1, k_rho);
        EXPECT_NEAR(s.bend_rad, 0.0, 1e-12);
        V const arrive = s.leg_mm[3] - s.leg_mm[2];
        ASSERT_GT(magnitude(arrive), 1e-9);
        EXPECT_NEAR(dot(normalized(arrive), t1), 1.0, 1e-9);
    }
}

// Within `rho` of the end's line the bend is the folded angle shrunk by the smoothstep of `b / rho`
// (the documented rule), so below the unshrunk angle.
TEST(TubeShapeBetweenTest, ARootWithinOneRadiusOfTheEndsLineShrinksTheBend) {
    V const t1{1, 0, 0};
    V const end{0, 0, 0};
    for (double const b : {0.25 * k_rho, 0.5 * k_rho, 0.9 * k_rho}) {
        SCOPED_TRACE(b);
        V const root{-150, 0, b};
        TubeShape const s = tubeShapeBetween(root, t1, end, t1, k_rho);
        double const a = -dot(root - end, t1);
        double const o = b - k_rho;
        double const m = std::hypot(a, o);
        double const raw = std::atan2(o, a) + std::asin(m > k_rho ? k_rho / m : 1.0);
        double const folded = k_pi * (1 - std::cos(raw)) / 2;
        double const sr = b / k_rho;
        EXPECT_GT(s.bend_rad, 0.0);
        EXPECT_LT(s.bend_rad, folded);
        EXPECT_NEAR(s.bend_rad, folded * sr * sr * (3 - (2 * sr)), 1e-9);
    }
}

// --- invariants ---

TEST(TubeShapeBetweenTest, EveryShapeKeepsItsEndsTangentsKneeChordAndLegShare) {
    for (Case const& c : cases()) {
        SCOPED_TRACE(c.name);
        TubeShape const s = tubeShapeBetween(c.root, c.root_tangent, c.end, c.end_tangent, k_rho);
        expectNear(c.root, s.leg_mm[0]);
        expectNear(c.end, s.bend_mm[3]);
        expectNear(s.leg_mm[3], s.bend_mm[0]);
        V const out = s.leg_mm[1] - s.leg_mm[0];
        EXPECT_NEAR(magnitude(out - (c.root_tangent * dot(out, c.root_tangent))), 0.0, k_eps);
        EXPECT_GE(dot(out, c.root_tangent), -k_eps);
        // The last non-degenerate control leg arrives along the end tangent.
        V arrive = s.bend_mm[3] - s.bend_mm[2];
        if (magnitude(arrive) < 1e-9) arrive = s.leg_mm[3] - s.leg_mm[2];
        if (magnitude(arrive) > 1e-9) {
            EXPECT_NEAR(dot(normalized(arrive), c.end_tangent), 1.0, 1e-9);
        }
        EXPECT_NEAR(magnitude(knee(s) - c.end), 2 * k_rho * std::sin(s.bend_rad / 2), k_eps);
        EXPECT_GT(s.leg_share, 0.0);
        EXPECT_LE(s.leg_share, 1.0);
        EXPECT_GE(s.bend_rad, 0.0);
        EXPECT_LE(s.bend_rad, k_pi);
    }
}

TEST(TubeShapeBetweenTest, IsDeterministic) {
    for (Case const& c : cases()) {
        TubeShape const a = tubeShapeBetween(c.root, c.root_tangent, c.end, c.end_tangent, k_rho);
        TubeShape const b = tubeShapeBetween(c.root, c.root_tangent, c.end, c.end_tangent, k_rho);
        for (std::size_t i = 0; i < 4; ++i) {
            expectNear(a.leg_mm[i], b.leg_mm[i], 0.0);
            expectNear(a.bend_mm[i], b.bend_mm[i], 0.0);
        }
        EXPECT_EQ(a.leg_share, b.leg_share);
        EXPECT_EQ(a.bend_rad, b.bend_rad);
    }
}

// --- continuity ---

std::vector<V> polyline(TubeShape const& s) {
    std::vector<V> out;
    for (int i = 0; i <= 32; ++i) out.push_back(tubeShapePoint(s, i / 32.0));
    return out;
}

double toPolyline(V const& p, std::vector<V> const& line) {
    double best = magnitude(p - line.front());
    for (std::size_t i = 1; i < line.size(); ++i) {
        V const a = line[i - 1];
        V const ab = line[i] - a;
        double const len2 = dot(ab, ab);
        double const t = len2 < 1e-18 ? 0.0 : std::clamp(dot(p - a, ab) / len2, 0.0, 1.0);
        best = std::min(best, magnitude(p - (a + (ab * t))));
    }
    return best;
}

double hausdorff(std::vector<V> const& a, std::vector<V> const& b) {
    double d = 0.0;
    for (V const& p : a) d = std::max(d, toPolyline(p, b));
    for (V const& p : b) d = std::max(d, toPolyline(p, a));
    return d;
}

// The end moves in 1 mm steps on a smooth path that carries the root across the end's line: the
// shape moves by at most a small multiple of the step.
TEST(TubeShapeBetweenTest, ASmoothEndPathThroughASideFlipGivesASmoothShape) {
    V const root{-150, 0, 0};
    V const t_root{1, 0, 0};
    V const t1{1, 0, 0};
    std::vector<V> last;
    double worst = 0.0;
    for (int i = -80; i <= 80; ++i) {
        V const end{0, 0, static_cast<double>(i)};
        std::vector<V> const line = polyline(tubeShapeBetween(root, t_root, end, t1, k_rho));
        if (!last.empty()) worst = std::max(worst, hausdorff(last, line));
        last = line;
    }
    EXPECT_LE(worst, 5.0);
}

// --- tubeShapePoint ---

TEST(TubeShapePointTest, StartsAtTheRootEndsAtTheEndAndPassesTheKneeAtTheLegShare) {
    for (Case const& c : cases()) {
        SCOPED_TRACE(c.name);
        TubeShape const s = tubeShapeBetween(c.root, c.root_tangent, c.end, c.end_tangent, k_rho);
        expectNear(c.root, tubeShapePoint(s, 0.0));
        expectNear(c.end, tubeShapePoint(s, 1.0));
        expectNear(knee(s), tubeShapePoint(s, s.leg_share));
    }
}

TEST(TubeShapePointTest, WithTheWholeShareOnTheLegEveryPointIsOnTheLeg) {
    V const root{0, 0, 0};
    V const t{0, 1, 0};
    V const end{0, 250, 0};
    TubeShape const s = tubeShapeBetween(root, t, end, t, k_rho);
    ASSERT_DOUBLE_EQ(s.leg_share, 1.0);
    for (int i = 0; i <= 20; ++i) {
        double const u = i / 20.0;
        V const p = tubeShapePoint(s, u);
        double const w = 1 - u;
        V const bezier = (s.leg_mm[0] * (w * w * w)) + (s.leg_mm[1] * (3 * w * w * u)) +
                         (s.leg_mm[2] * (3 * w * u * u)) + (s.leg_mm[3] * (u * u * u));
        expectNear(bezier, p);
        EXPECT_NEAR(offLine(p, root, t), 0.0, k_eps);
    }
}

}  // namespace
}  // namespace unbound
