/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/paint_outline.hpp"

#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/terrain_paint.hpp"

namespace unbound {
namespace {

constexpr double k_pi = 3.14159265358979323846;

using Outline = std::vector<PaintVertex>;

struct Probe {
    double x;
    double y;
};

// Counter-clockwise 1000 mm square with its south-west corner at the origin.
Outline square() { return {{0, 0, 0}, {1000, 0, 0}, {1000, 1000, 0}, {0, 1000, 0}}; }

// Concave L: the 2000 mm square minus its north-east quarter.
Outline lShape() {
    return {{0, 0, 0},       {2000, 0, 0},    {2000, 1000, 0},
            {1000, 1000, 0}, {1000, 2000, 0}, {0, 2000, 0}};
}

// The header's full circle of radius r about the origin.
Outline circle(double r) { return {{r, 0, 180}, {-r, 0, 180}}; }

// CCW square, the east edge an outward semicircle (+180), the north edge an inward arc (-90).
Outline squareWithArcs() { return {{0, 0, 0}, {1000, 0, 180}, {1000, 1000, -90}, {0, 1000, 0}}; }

// CCW square whose east edge is a major (+270) arc bulging east.
Outline squareWithMajorArc() { return {{0, 0, 0}, {1000, 0, 270}, {1000, 1000, 0}, {0, 1000, 0}}; }

// A self-intersecting bow-tie with nonzero signed area; its two lobes cross at (2000/3, 2000/3).
Outline bowTie() { return {{0, 0, 0}, {1000, 1000, 0}, {1000, 0, 0}, {0, 2000, 0}}; }

// The same boundary walked the other way: order reversed, every sweep negated.
Outline reversed(Outline const& o) {
    std::size_t const n = o.size();
    Outline r(n);
    for (std::size_t k = 0; k < n; ++k) {
        r[k] = o[n - 1 - k];
        r[k].sweep_deg = -o[(2 * n - 2 - k) % n].sweep_deg;
    }
    return r;
}

bool inside(Outline const& o, Probe p) { return pointInPaintOutline(o, p.x, p.y); }

// Points on edge `i`'s arc, from its start through its sweep, `steps + 1` of them.
std::vector<Probe> arcPoints(Outline const& o, std::size_t i, int steps) {
    PaintVertex const& a = o[i];
    PaintVertex const& b = o[(i + 1) % o.size()];
    PaintArcCircle const c = paintEdgeArc(a, b);
    double const start = std::atan2(a.y_mm - c.center_y_mm, a.x_mm - c.center_x_mm);
    double const sweep = a.sweep_deg * k_pi / 180.0;
    std::vector<Probe> out;
    for (int k = 0; k <= steps; ++k) {
        double const t = start + sweep * k / steps;
        out.push_back(
            {c.center_x_mm + c.radius_mm * std::cos(t), c.center_y_mm + c.radius_mm * std::sin(t)});
    }
    return out;
}

// --- paintEdgeArc ----------------------------------------------------------------------------

struct Chord {
    double ax, ay, bx, by;
};

std::vector<Chord> chords() {
    return {{0, 0, 1000, 0}, {0, 0, 0, 1000}, {100, 200, -300, 700}, {500, -500, -250, -1250}};
}

std::vector<double> sweeps() { return {90, -90, 180, -180, 270, -270}; }

TEST(PaintEdgeArc, BothEndpointsLieOnTheCircle) {
    for (Chord const& ch : chords()) {
        for (double s : sweeps()) {
            PaintArcCircle const c = paintEdgeArc({ch.ax, ch.ay, s}, {ch.bx, ch.by, 0});
            double const ra = std::hypot(ch.ax - c.center_x_mm, ch.ay - c.center_y_mm);
            double const rb = std::hypot(ch.bx - c.center_x_mm, ch.by - c.center_y_mm);
            EXPECT_NEAR(ra, c.radius_mm, 1e-9 * c.radius_mm) << "sweep " << s;
            EXPECT_NEAR(rb, c.radius_mm, 1e-9 * c.radius_mm) << "sweep " << s;
        }
    }
}

TEST(PaintEdgeArc, SemicircleCentresOnTheChordMidpoint) {
    for (Chord const& ch : chords()) {
        for (double s : {180.0, -180.0}) {
            PaintArcCircle const c = paintEdgeArc({ch.ax, ch.ay, s}, {ch.bx, ch.by, 0});
            EXPECT_NEAR(c.center_x_mm, (ch.ax + ch.bx) / 2, 1e-6) << "sweep " << s;
            EXPECT_NEAR(c.center_y_mm, (ch.ay + ch.by) / 2, 1e-6) << "sweep " << s;
        }
    }
}

// The arc's midpoint (centre + radius along the chord's right normal for +sweep, left for
// -sweep) is on the boundary, and the inside test puts the side towards the centre inside the
// bulge and the side away from it outside. The probe outline closes the arc with a 1 degree
// return arc that bulges the other way, so the shape is essentially the arc's segment.
TEST(PaintEdgeArc, ArcMidpointIsOnTheSideTheInsideTestTreatsAsTheBulge) {
    for (Chord const& ch : chords()) {
        for (double s : sweeps()) {
            double const sign = s > 0 ? 1.0 : -1.0;
            Outline const o = {{ch.ax, ch.ay, s}, {ch.bx, ch.by, sign * 1.0}};
            ASSERT_FALSE(paintOutlineError(o).has_value());
            PaintArcCircle const c = paintEdgeArc(o[0], o[1]);
            double const len = std::hypot(ch.bx - ch.ax, ch.by - ch.ay);
            double const dx = (ch.bx - ch.ax) / len;
            double const dy = (ch.by - ch.ay) / len;
            // Right normal (dy, -dx); left normal (-dy, dx).
            double const nx = sign * dy;
            double const ny = sign * -dx;
            double const mx = c.center_x_mm + c.radius_mm * nx;
            double const my = c.center_y_mm + c.radius_mm * ny;
            EXPECT_NEAR(paintOutlineDistanceMm(o, mx, my), 0.0, 1e-6) << "sweep " << s;
            EXPECT_TRUE(pointInPaintOutline(o, mx - 5 * nx, my - 5 * ny)) << "sweep " << s;
            EXPECT_FALSE(pointInPaintOutline(o, mx + 5 * nx, my + 5 * ny)) << "sweep " << s;
        }
    }
}

// --- pointInPaintOutline ---------------------------------------------------------------------

void expectClassified(Outline const& o, std::vector<Probe> const& in,
                      std::vector<Probe> const& out) {
    ASSERT_FALSE(paintOutlineError(o).has_value());
    for (Outline const& v : {o, reversed(o)}) {
        for (Probe p : in) {
            ASSERT_GE(paintOutlineDistanceMm(v, p.x, p.y), 1.0 - 1e-6);
            EXPECT_TRUE(inside(v, p)) << p.x << ", " << p.y;
        }
        for (Probe p : out) {
            ASSERT_GE(paintOutlineDistanceMm(v, p.x, p.y), 1.0 - 1e-6);
            EXPECT_FALSE(inside(v, p)) << p.x << ", " << p.y;
        }
        EXPECT_FALSE(inside(v, {1e7, -1e7}));
    }
}

TEST(PointInPaintOutline, AxisAlignedSquare) {
    expectClassified(square(), {{500, 500}, {1, 1}, {999, 999}},
                     {{-10, 500}, {1010, 500}, {500, -10}, {500, 1010}, {1500, 1500}});
}

TEST(PointInPaintOutline, ConcaveLPolygon) {
    expectClassified(lShape(), {{500, 1500}, {1500, 500}, {500, 500}},
                     {{1500, 1500}, {1010, 1010}, {-10, 1000}, {2010, 500}});
}

TEST(PointInPaintOutline, TwoArcCircle) {
    double const r = 1000;
    std::vector<Probe> in = {{0, 0}};
    std::vector<Probe> out = {{r + 1, 0}, {-r - 1, 0}, {0, r + 1}, {0, -r - 1}};
    for (int k = 0; k < 12; ++k) {
        double const t = 2 * k_pi * k / 12 + 0.1;
        in.push_back({(r - 1) * std::cos(t), (r - 1) * std::sin(t)});
        out.push_back({(r + 1) * std::cos(t), (r + 1) * std::sin(t)});
    }
    expectClassified(circle(r), in, out);
}

TEST(PointInPaintOutline, SquareWithOutwardAndInwardArc) {
    // East semicircle about (1000, 500), radius 500: (1400, 500) is in the bulge.
    // North arc dips into the square: (500, 900) is cut out, (500, 700) stays inside.
    expectClassified(squareWithArcs(), {{500, 500}, {1400, 500}, {1200, 900}, {500, 700}},
                     {{1600, 500}, {500, 900}, {100, 950}, {500, 1010}});
}

TEST(PointInPaintOutline, MajorArcEdge) {
    // The +270 arc's circle is centred east of the chord and reaches below and above the square.
    expectClassified(squareWithMajorArc(),
                     {{500, 500}, {2100, 500}, {1500, -150}, {1500, 1100}, {900, 500}},
                     {{2300, 500}, {1500, 1300}, {1500, -300}, {-10, 500}});
}

// A point on an arc edge's chord line is not on the boundary; it is classified like its
// neighbours (here: the chord of an inward arc lies outside the outline).
TEST(PointInPaintOutline, PointOnAnArcChordIsClassifiedByTheArc) {
    Outline const dent = {{0, 0, 0}, {3000, 500, 90}, {2500, 2500, 0}, {-500, 1500, -45}};
    // (-250, 750) is the midpoint of the -45 edge's chord from (-500, 1500) to (0, 0).
    expectClassified(dent, {{1000, 1000}}, {{-250, 750}, {-260, 750}, {-240, 750}});
    // The full circle's chord runs through its centre along the x axis.
    expectClassified(circle(1000), {{0, 0}, {500, 0}, {-500, 0}}, {{1500, 0}});
}

// The chord-line tie: a point exactly on an arc's chord line gets the answer of a point nudged
// towards +x (towards +y on a horizontal chord), like the crossing parity's edge rule.
TEST(PointInPaintOutline, ChordLinePointsAgreeWithTheirTieNudge) {
    for (Outline const& o :
         {circle(1000), squareWithArcs(), squareWithMajorArc(),
          Outline{{0, 0, 0}, {3000, 500, 90}, {2500, 2500, 0}, {-500, 1500, -45}},
          Outline{{0, 0, 60}, {1000, 700, -120}, {-300, 1200, 200}}}) {
        ASSERT_FALSE(paintOutlineError(o).has_value());
        for (Outline const& v : {o, reversed(o)}) {
            for (std::size_t i = 0; i < v.size(); ++i) {
                PaintVertex const& a = v[i];
                PaintVertex const& b = v[(i + 1) % v.size()];
                if (a.sweep_deg == 0) {
                    continue;
                }
                bool const horizontal = b.y_mm == a.y_mm;
                for (double t = -0.5; t <= 1.5; t += 0.0625) {
                    double const x = a.x_mm + t * (b.x_mm - a.x_mm);
                    double const y = a.y_mm + t * (b.y_mm - a.y_mm);
                    if (paintOutlineDistanceMm(v, x, y) < 1.0) {
                        continue;
                    }
                    double const nx = horizontal ? x : x + 1e-3;
                    double const ny = horizontal ? y + 1e-3 : y;
                    EXPECT_EQ(pointInPaintOutline(v, x, y), pointInPaintOutline(v, nx, ny))
                        << "edge " << i << " t " << t;
                }
            }
        }
    }
}

TEST(PointInPaintOutline, PositiveSweepBulgesOutwardOnCcwAndInwardOnCw) {
    // CCW square, every edge a +90 arc: points just beyond each edge midpoint are inside.
    Outline ccw = square();
    for (PaintVertex& v : ccw) {
        v.sweep_deg = 90;
    }
    for (Probe p : {Probe{500, -100}, Probe{1100, 500}, Probe{500, 1100}, Probe{-100, 500}}) {
        EXPECT_TRUE(inside(ccw, p)) << p.x << ", " << p.y;
    }
    // The same square walked clockwise with +90 arcs: the arcs cut into it.
    Outline cw = {{0, 0, 90}, {0, 1000, 90}, {1000, 1000, 90}, {1000, 0, 90}};
    for (Probe p : {Probe{500, 100}, Probe{900, 500}, Probe{500, 900}, Probe{100, 500}}) {
        EXPECT_FALSE(inside(cw, p)) << p.x << ", " << p.y;
    }
    EXPECT_TRUE(inside(cw, {500, 500}));
}

TEST(PointInPaintOutline, SelfIntersectingBowTieIsEvenOdd) {
    expectClassified(bowTie(), {{200, 800}, {900, 500}}, {{500, 200}, {500, 1500}});
}

// --- paintOutlineDistanceMm ------------------------------------------------------------------

TEST(PaintOutlineDistanceMm, ZeroAtEveryVertex) {
    for (Outline const& o : {square(), lShape(), circle(1000), squareWithArcs(), bowTie()}) {
        for (PaintVertex const& v : o) {
            EXPECT_NEAR(paintOutlineDistanceMm(o, v.x_mm, v.y_mm), 0.0, 1e-9);
        }
    }
}

TEST(PaintOutlineDistanceMm, ZeroAtAnArcMidpoint) {
    // The circle's first arc runs over the top: its midpoint is (0, r).
    EXPECT_NEAR(paintOutlineDistanceMm(circle(1000), 0, 1000), 0.0, 1e-6);
    EXPECT_NEAR(paintOutlineDistanceMm(circle(1000), 0, -1000), 0.0, 1e-6);
    // The square's east semicircle peaks at (1500, 500).
    EXPECT_NEAR(paintOutlineDistanceMm(squareWithArcs(), 1500, 500), 0.0, 1e-6);
}

TEST(PaintOutlineDistanceMm, IsRadialGapOnTheCircleWithinTheSpan) {
    double const r = 1000;
    for (double d : {250.0, 900.0, 1100.0, 3000.0}) {
        for (int k = 0; k < 8; ++k) {
            double const t = 2 * k_pi * k / 8 + 0.3;
            EXPECT_NEAR(paintOutlineDistanceMm(circle(r), d * std::cos(t), d * std::sin(t)),
                        std::abs(d - r), 1e-6)
                << "d " << d << " k " << k;
        }
    }
}

TEST(PaintOutlineDistanceMm, IsEndpointDistanceOutsideTheArcSpan) {
    // A lens of two +90 arcs on the chord (0,0)-(1000,0). (-500, 0) lies outside both arcs'
    // angular spans, so the nearest boundary point is the endpoint (0, 0), not the circle.
    Outline const lens = {{0, 0, 90}, {1000, 0, 90}};
    ASSERT_FALSE(paintOutlineError(lens).has_value());
    EXPECT_NEAR(paintOutlineDistanceMm(lens, -500, 0), 500.0, 1e-6);
    EXPECT_NEAR(paintOutlineDistanceMm(lens, 1500, 0), 500.0, 1e-6);
}

TEST(PaintOutlineDistanceMm, StraightEdgeIsSymmetricInsideAndOutside) {
    for (double d : {1.0, 10.0, 200.0}) {
        EXPECT_NEAR(paintOutlineDistanceMm(square(), 500, d), d, 1e-9);
        EXPECT_NEAR(paintOutlineDistanceMm(square(), 500, -d), d, 1e-9);
    }
}

// --- paintOutlineBounds ----------------------------------------------------------------------

TEST(PaintOutlineBounds, HoldsEveryInsideAndBoundaryPoint) {
    std::mt19937 rng(12345);
    for (Outline const& o : {square(), lShape(), circle(1000), squareWithArcs(),
                             squareWithMajorArc(), bowTie(), reversed(squareWithMajorArc())}) {
        PaintBoundsMm const b = paintOutlineBounds(o);
        auto const holds = [&b](Probe p) {
            return p.x >= b.min_x_mm - 1e-6 && p.x <= b.max_x_mm + 1e-6 &&
                   p.y >= b.min_y_mm - 1e-6 && p.y <= b.max_y_mm + 1e-6;
        };
        std::uniform_real_distribution<double> u(-4000.0, 4000.0);
        int inside_count = 0;
        for (int k = 0; k < 4000; ++k) {
            Probe const p{u(rng), u(rng)};
            if (inside(o, p)) {
                ++inside_count;
                EXPECT_TRUE(holds(p)) << p.x << ", " << p.y;
            }
        }
        EXPECT_GT(inside_count, 0);
        for (std::size_t i = 0; i < o.size(); ++i) {
            EXPECT_TRUE(holds({o[i].x_mm, o[i].y_mm}));
            if (o[i].sweep_deg != 0) {
                for (Probe p : arcPoints(o, i, 16)) {
                    EXPECT_TRUE(holds(p)) << p.x << ", " << p.y;
                }
            }
        }
    }
}

// --- paintOutlineError -----------------------------------------------------------------------

std::optional<std::string> err(Outline const& o) { return paintOutlineError(o); }

TEST(PaintOutlineError, FewerThanTwoPoints) {
    EXPECT_EQ(err({}), "needs at least 2 points");
    EXPECT_EQ(err({{0, 0, 0}}), "needs at least 2 points");
    double const nan = std::numeric_limits<double>::quiet_NaN();
    EXPECT_EQ(err({{nan, 0, 0}}), "needs at least 2 points");  // first failure wins
}

TEST(PaintOutlineError, NonFinitePoint) {
    double const nan = std::numeric_limits<double>::quiet_NaN();
    double const inf = std::numeric_limits<double>::infinity();
    Outline o = square();
    o[1].x_mm = nan;
    EXPECT_EQ(err(o), "point 1 is not finite");
    o = square();
    o[2].y_mm = -inf;
    EXPECT_EQ(err(o), "point 2 is not finite");
    o = square();
    o[3].sweep_deg = inf;
    EXPECT_EQ(err(o), "point 3 is not finite");
    // Wins over a coincidence later on.
    o = square();
    o[0].y_mm = nan;
    o[2] = o[3];
    EXPECT_EQ(err(o), "point 0 is not finite");
}

TEST(PaintOutlineError, SweepOutsideTheAllowedBand) {
    for (double s : {0.999, -0.999, 359.001, -359.001, 720.0}) {
        Outline o = square();
        o[2].sweep_deg = s;
        EXPECT_EQ(err(o), "point 2 has sweep_deg outside +-[1, 359]") << s;
    }
    // Wins over a coincidence.
    Outline o = square();
    o[3].sweep_deg = 0.5;
    o[1] = {o[0].x_mm, o[0].y_mm, 0};
    EXPECT_EQ(err(o), "point 3 has sweep_deg outside +-[1, 359]");
}

// One pass in index order checks each vertex for non-finite, then for its sweep band.
TEST(PaintOutlineError, VertexFaultsReportInIndexOrder) {
    double const nan = std::numeric_limits<double>::quiet_NaN();
    Outline o = square();
    o[0].sweep_deg = 400;
    o[1].x_mm = nan;
    EXPECT_EQ(err(o), "point 0 has sweep_deg outside +-[1, 359]");
    o = square();
    o[0].y_mm = nan;
    o[1].sweep_deg = 0.5;
    EXPECT_EQ(err(o), "point 0 is not finite");
    o = square();
    o[2].sweep_deg = nan;
    o[3].sweep_deg = 400;
    EXPECT_EQ(err(o), "point 2 is not finite");
    // The coincidence pass runs only after every vertex passed.
    o = square();
    o[1] = {o[0].x_mm, o[0].y_mm, 0};
    o[3].x_mm = nan;
    EXPECT_EQ(err(o), "point 3 is not finite");
}

TEST(PaintOutlineError, SweepBandEdgesAndZeroAreAccepted) {
    for (double s : {k_min_paint_sweep_deg, -k_min_paint_sweep_deg, k_max_paint_sweep_deg,
                     -k_max_paint_sweep_deg, 0.0}) {
        Outline o = square();
        o[2].sweep_deg = s;
        EXPECT_FALSE(err(o).has_value()) << s;
    }
}

TEST(PaintOutlineError, ConsecutiveCoincidentPoints) {
    Outline o = {{0, 0, 0}, {1000, 0, 0}, {1000, 0, 0}, {0, 1000, 0}};
    EXPECT_EQ(err(o), "points 1 and 2 coincide");
    o = {{0, 0, 0}, {1000, 0, 0}, {1000, 1000, 0}, {0, 0, 0}};
    EXPECT_EQ(err(o), "points 3 and 0 coincide");
    // Wins over the two-point rule.
    o = {{5, 5, 0}, {5, 5, 0}};
    EXPECT_EQ(err(o), "points 0 and 1 coincide");
}

TEST(PaintOutlineError, TwoPointOutlineNeedsTwoArcs) {
    EXPECT_EQ(err({{0, 0, 90}, {1000, 0, 0}}), "a two-point outline needs two arcs");
    EXPECT_EQ(err({{0, 0, 0}, {1000, 0, -90}}), "a two-point outline needs two arcs");
    EXPECT_EQ(err({{0, 0, 0}, {1000, 0, 0}}), "a two-point outline needs two arcs");
    EXPECT_FALSE(err(circle(1000)).has_value());
}

TEST(PaintOutlineError, StraightOutlineEnclosingNoArea) {
    EXPECT_EQ(err({{0, 0, 0}, {1000, 0, 0}, {2000, 0, 0}}), "encloses no area");
    // A symmetric bow-tie's lobes cancel to zero signed area.
    EXPECT_EQ(err({{0, 0, 0}, {1000, 1000, 0}, {1000, 0, 0}, {0, 1000, 0}}), "encloses no area");
    // One arc makes the same collinear points a valid outline.
    EXPECT_FALSE(err({{0, 0, 0}, {1000, 0, 0}, {2000, 0, 90}}).has_value());
}

TEST(PaintOutlineError, ValidOutlinesAreAccepted) {
    for (Outline const& o :
         {square(), lShape(), circle(1000), squareWithArcs(), squareWithMajorArc(), bowTie()}) {
        EXPECT_FALSE(err(o).has_value());
        EXPECT_FALSE(err(reversed(o)).has_value());
    }
}

}  // namespace
}  // namespace unbound
