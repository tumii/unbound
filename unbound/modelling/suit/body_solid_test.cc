/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// bodyPartOutsideMm (body_solid.hpp) against its Doxygen, per shape:
// inside, on the surface at a documented surface point, just outside and far outside; the exact
// distance of the sphere, capsule and box; the ellipsoid's lower-bound property; the conic
// capsule's interpolated radius; the degenerate capsule; the tapered box; and the mirror
// invariance. Every part here is hand-made, so no table value is read.
#include "unbound/modelling/suit/body_solid.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <random>
#include <vector>

#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"

namespace unbound {
namespace {

constexpr double k_exact = 1e-9;

struct P {
    double r;
    double f;
    double u;
};

double outside(BodyPart const& part, P p) { return bodyPartOutsideMm(part, p.r, p.f, p.u); }

FrameOffsetMm at(int r, int f, int u) { return {.right = r * mm, .forward = f * mm, .up = u * mm}; }

BodyPart sphere(FrameOffsetMm center, int radius) {
    return BodyPart{.kind = BodyPartKind::k_knee_joint,
                    .side = BodySide::k_right,
                    .shape = BodyPartShape::k_sphere,
                    .a = center,
                    .b = {},
                    .radius = radius * mm};
}

BodyPart capsule(FrameOffsetMm a, FrameOffsetMm b, int radius, int end_radius) {
    return BodyPart{.kind = BodyPartKind::k_thigh,
                    .side = BodySide::k_right,
                    .shape = BodyPartShape::k_capsule,
                    .a = a,
                    .b = b,
                    .radius = radius * mm,
                    .end_radius = end_radius * mm};
}

BodyPart ellipsoid(FrameOffsetMm center, FrameOffsetMm semi_axes) {
    return BodyPart{.kind = BodyPartKind::k_hand,
                    .side = BodySide::k_right,
                    .shape = BodyPartShape::k_ellipsoid,
                    .a = center,
                    .b = {},
                    .radius = 0 * mm,
                    .half_extents = semi_axes};
}

BodyPart box(FrameOffsetMm center, FrameOffsetMm half, int bottom_half_right, int rounding) {
    return BodyPart{.kind = BodyPartKind::k_chest,
                    .side = BodySide::k_center,
                    .shape = BodyPartShape::k_box,
                    .a = center,
                    .b = {},
                    .radius = 0 * mm,
                    .half_extents = half,
                    .taper_bottom_half_right = bottom_half_right * mm,
                    .rounding = rounding * mm};
}

// --- sphere ---

TEST(BodyPartOutsideMmSphereTest, IsTheExactSignedDistanceFromCentreToFarOutside) {
    BodyPart const s = sphere(at(10, 20, 30), 50);
    EXPECT_NEAR(outside(s, {10, 20, 30}), -50.0, k_exact);
    EXPECT_NEAR(outside(s, {10, 20, 80}), 0.0, k_exact);
    EXPECT_NEAR(outside(s, {10, -30, 30}), 0.0, k_exact);
    EXPECT_NEAR(outside(s, {10, 20, 81}), 1.0, k_exact);
    EXPECT_NEAR(outside(s, {10, 20, 1080}), 1000.0, k_exact);
    EXPECT_NEAR(outside(s, {10 + 30, 20 + 40, 30}), 0.0, k_exact);
    EXPECT_NEAR(outside(s, {10 + 60, 20 + 80, 30}), 50.0, k_exact);
}

// --- capsule ---

TEST(BodyPartOutsideMmCapsuleTest, APlainCapsuleIsTheExactDistanceToItsSegmentLessItsRadius) {
    BodyPart const c = capsule(at(0, 0, 0), at(0, 0, 200), 40, 40);
    EXPECT_NEAR(outside(c, {0, 0, 100}), -40.0, k_exact);
    EXPECT_NEAR(outside(c, {0, 0, 240}), 0.0, k_exact);
    EXPECT_NEAR(outside(c, {0, 0, -40}), 0.0, k_exact);
    EXPECT_NEAR(outside(c, {40, 0, 100}), 0.0, k_exact);
    EXPECT_NEAR(outside(c, {0, 0, 241}), 1.0, k_exact);
    EXPECT_NEAR(outside(c, {100, 0, 100}), 60.0, k_exact);
    EXPECT_NEAR(outside(c, {0, 0, 1240}), 1000.0, k_exact);
    EXPECT_NEAR(outside(c, {30, 40, 250}), std::hypot(50.0, 50.0) - 40.0, k_exact);
}

TEST(BodyPartOutsideMmCapsuleTest, TheEndCapsAreTheirOwnSpheres) {
    BodyPart const c = capsule(at(0, 0, 0), at(0, 0, 400), 50, 30);
    EXPECT_NEAR(outside(c, {0, 0, -50}), 0.0, k_exact);
    EXPECT_NEAR(outside(c, {0, 0, 430}), 0.0, k_exact);
    EXPECT_NEAR(outside(c, {0, 0, -60}), 10.0, k_exact);
    EXPECT_NEAR(outside(c, {0, 0, 440}), 10.0, k_exact);
}

TEST(BodyPartOutsideMmCapsuleTest, AGentleConeInterpolatesItsRadiusAlongTheSegment) {
    // Radius difference 20 mm on a 400 mm segment (at most a tenth of its length).
    BodyPart const c = capsule(at(0, 0, 0), at(0, 0, 400), 50, 30);
    double const mid_radius = 40.0;
    for (double const angle : {0.0, 1.0, 2.5, 4.0}) {
        double const x = std::cos(angle);
        double const y = std::sin(angle);
        EXPECT_LT(outside(c, {(mid_radius - 0.5) * x, (mid_radius - 0.5) * y, 200}), 0.0) << angle;
        EXPECT_GT(outside(c, {(mid_radius + 0.5) * x, (mid_radius + 0.5) * y, 200}), 0.0) << angle;
    }
    EXPECT_LT(outside(c, {0, 0, 200}), 0.0);
    EXPECT_GT(outside(c, {mid_radius + 200.0, 0, 200}), 199.0);
}

TEST(BodyPartOutsideMmCapsuleTest, ADegenerateCapsuleIsTheSphereOfTheLargerRadius) {
    for (auto const& [r_a, r_b] : {std::array<int, 2>{30, 50}, std::array<int, 2>{50, 30}}) {
        BodyPart const c = capsule(at(5, -7, 100), at(5, -7, 100), r_a, r_b);
        BodyPart const s = sphere(at(5, -7, 100), 50);
        for (P const p : {P{5, -7, 100}, P{55, -7, 100}, P{5, 33, 100}, P{5, -7, 61},
                          P{80, 20, 160}, P{-300, 2, 9}}) {
            EXPECT_NEAR(outside(c, p), outside(s, p), k_exact) << r_a << " " << r_b;
        }
    }
}

TEST(BodyPartOutsideMmCapsuleTest, ACapsuleInsideItsLargerEndSphereIsThatSphere) {
    // |b - a| = 10 <= |radius - end_radius| = 30.
    BodyPart const c = capsule(at(0, 0, 0), at(0, 0, 10), 60, 30);
    BodyPart const s = sphere(at(0, 0, 0), 60);
    for (P const p : {P{0, 0, 0}, P{0, 0, 60}, P{0, 0, 75}, P{100, 0, 5}, P{-40, 40, -40}}) {
        EXPECT_NEAR(outside(c, p), outside(s, p), k_exact);
    }
}

// --- ellipsoid ---

TEST(BodyPartOutsideMmEllipsoidTest, IsTheDocumentedScaledValueInsideOnItsTipsAndOutside) {
    BodyPart const e = ellipsoid(at(10, 0, -20), at(30, 60, 90));
    EXPECT_NEAR(outside(e, {10, 0, -20}), -30.0, k_exact);
    EXPECT_NEAR(outside(e, {40, 0, -20}), 0.0, k_exact);
    EXPECT_NEAR(outside(e, {-20, 0, -20}), 0.0, k_exact);
    EXPECT_NEAR(outside(e, {10, 60, -20}), 0.0, k_exact);
    EXPECT_NEAR(outside(e, {10, 0, 70}), 0.0, k_exact);
    EXPECT_NEAR(outside(e, {10, 0, -110}), 0.0, k_exact);
    EXPECT_GT(outside(e, {10, 0, 71}), 0.0);
    EXPECT_GT(outside(e, {10, 0, 2000}), 0.0);
    // The documented formula at an arbitrary point.
    double const k =
        std::sqrt(std::pow(25.0 / 30.0, 2) + std::pow(-50.0 / 60.0, 2) + std::pow(70.0 / 90.0, 2));
    EXPECT_NEAR(outside(e, {35, -50, 50}), (k - 1.0) * 30.0, k_exact);
}

TEST(BodyPartOutsideMmEllipsoidTest, APositiveValueNeverExceedsTheDistanceToTheSurface) {
    BodyPart const e = ellipsoid(at(0, 0, 0), at(30, 60, 90));
    // Surface samples, dense enough that their nearest one is within a fraction of a mm of the
    // true nearest surface point; the sampled minimum is never below the true distance.
    std::vector<P> surface;
    int const n = 180;
    for (int i = 0; i <= n; ++i) {
        double const theta = std::numbers::pi * i / n;
        for (int j = 0; j < 2 * n; ++j) {
            double const phi = std::numbers::pi * j / n;
            surface.push_back({30.0 * std::sin(theta) * std::cos(phi),
                               60.0 * std::sin(theta) * std::sin(phi), 90.0 * std::cos(theta)});
        }
    }
    int checked = 0;
    for (P const p : {P{40, 0, 0}, P{0, 0, 120}, P{50, 50, 50}, P{-35, 10, -80}, P{200, -100, 30},
                      P{5, 70, 5}, P{31, 1, 1}}) {
        double const value = outside(e, p);
        if (value <= 0.0) continue;
        ++checked;
        double nearest = std::numeric_limits<double>::infinity();
        for (P const& s : surface) {
            nearest = std::min(nearest, std::hypot(p.r - s.r, p.f - s.f, p.u - s.u));
        }
        EXPECT_LE(value, nearest + k_exact) << p.r << " " << p.f << " " << p.u;
    }
    EXPECT_EQ(checked, 7);
}

// --- box ---

TEST(BodyPartOutsideMmBoxTest, ASharpBoxIsTheExactSignedDistance) {
    BodyPart const b = box(at(0, 0, 100), at(50, 40, 30), 0, 0);
    EXPECT_NEAR(outside(b, {0, 0, 100}), -30.0, k_exact);
    EXPECT_NEAR(outside(b, {50, 0, 100}), 0.0, k_exact);
    EXPECT_NEAR(outside(b, {0, -40, 100}), 0.0, k_exact);
    EXPECT_NEAR(outside(b, {0, 0, 130}), 0.0, k_exact);
    EXPECT_NEAR(outside(b, {0, 0, 70}), 0.0, k_exact);
    EXPECT_NEAR(outside(b, {60, 0, 100}), 10.0, k_exact);
    EXPECT_NEAR(outside(b, {60, 50, 140}), std::sqrt(300.0), k_exact);
    EXPECT_NEAR(outside(b, {0, 1040, 100}), 1000.0, k_exact);
}

TEST(BodyPartOutsideMmBoxTest, ARoundedBoxKeepsItsOuterFacesAndRoundsItsCorners) {
    int const rho = 10;
    BodyPart const b = box(at(0, 0, 0), at(50, 40, 30), 0, rho);
    EXPECT_NEAR(outside(b, {50, 0, 0}), 0.0, k_exact);
    EXPECT_NEAR(outside(b, {0, 40, 0}), 0.0, k_exact);
    EXPECT_NEAR(outside(b, {0, 0, -30}), 0.0, k_exact);
    EXPECT_NEAR(outside(b, {0, 0, 0}), -30.0, k_exact);
    // The rounded corner: the inner box's corner pushed rho out along the diagonal.
    double const d = rho / std::sqrt(3.0);
    EXPECT_NEAR(outside(b, {40 + d, 30 + d, 20 + d}), 0.0, k_exact);
    EXPECT_NEAR(outside(b, {40 + 2 * d, 30 + 2 * d, 20 + 2 * d}), rho, k_exact);
    // The sharp corner lies outside the rounded solid.
    EXPECT_GT(outside(b, {49.9, 39.9, 29.9}), 0.0);
}

TEST(BodyPartOutsideMmBoxTest, ATaperedBoxHasItsTopAndBottomHalfWidthsAtThoseFaces) {
    // Top half width 50 at up = +30, bottom 20 at up = -30.
    BodyPart const b = box(at(0, 0, 0), at(50, 40, 30), 20, 0);
    EXPECT_NEAR(outside(b, {50, 0, 30}), 0.0, k_exact);
    EXPECT_NEAR(outside(b, {-50, 0, 30}), 0.0, k_exact);
    EXPECT_NEAR(outside(b, {20, 0, -30}), 0.0, k_exact);
    EXPECT_NEAR(outside(b, {-20, 0, -30}), 0.0, k_exact);
    EXPECT_NEAR(outside(b, {35, 0, 0}), 0.0, k_exact);
    EXPECT_LT(outside(b, {45, 0, 25}), 0.0);
    EXPECT_GT(outside(b, {45, 0, -25}), 0.0);
    // Exact distance off the slanted side, along its outward normal (2, -1) / sqrt(5) in (r, u).
    double const n_r = 2.0 / std::sqrt(5.0);
    double const n_u = -1.0 / std::sqrt(5.0);
    EXPECT_NEAR(outside(b, {35 + 7 * n_r, 0, 7 * n_u}), 7.0, k_exact);
}

TEST(BodyPartOutsideMmBoxTest, AYokeStyleBoxIsWiderAtTheBottomThanAtTheTop) {
    // Top half width 20 at up = +30, bottom 50 at up = -30.
    BodyPart const b = box(at(0, 0, 0), at(20, 40, 30), 50, 0);
    EXPECT_NEAR(outside(b, {20, 0, 30}), 0.0, k_exact);
    EXPECT_NEAR(outside(b, {50, 0, -30}), 0.0, k_exact);
    EXPECT_NEAR(outside(b, {35, 0, 0}), 0.0, k_exact);
    EXPECT_LT(outside(b, {45, 0, -25}), 0.0);
    EXPECT_GT(outside(b, {45, 0, 25}), 0.0);
}

TEST(BodyPartOutsideMmBoxTest, AZeroTaperIsTheUntaperedBox) {
    BodyPart const tapered = box(at(3, 4, 5), at(50, 40, 30), 50, 8);
    BodyPart const plain = box(at(3, 4, 5), at(50, 40, 30), 0, 8);
    for (P const p : {P{0, 0, 0}, P{60, 4, 5}, P{53, 44, 35}, P{-80, 100, -60}, P{10, 10, 34}}) {
        EXPECT_NEAR(outside(tapered, p), outside(plain, p), k_exact);
    }
}

// --- box with a forward taper ---

// A box centred on `center` with outer top sizes `half`, bottom half width `bottom_r` and bottom
// half depth `bottom_f` (0: equal to the top's), edges rounded by `rounding`.
BodyPart depthBox(FrameOffsetMm center, FrameOffsetMm half, int bottom_r, int bottom_f,
                  int rounding) {
    BodyPart part = box(center, half, bottom_r, rounding);
    part.taper_bottom_half_forward = bottom_f * mm;
    return part;
}

double mmValue(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

// The documented inner polytope `P` of a box: `|u| <= half_up`, `|r| <= R(u)`, `|f| <= F(u)`,
// `R` and `F` linear from the bottom to the top value (outer sizes less the rounding).
struct Polytope {
    double bottom_r;
    double top_r;
    double bottom_f;
    double top_f;
    double half_up;
    double rho;
};

Polytope polytopeOf(BodyPart const& part) {
    double const rho = mmValue(part.rounding);
    double const top_r = mmValue(part.half_extents.right);
    double const top_f = mmValue(part.half_extents.forward);
    double const bottom_r =
        part.taper_bottom_half_right > 0 * mm ? mmValue(part.taper_bottom_half_right) : top_r;
    double const bottom_f =
        part.taper_bottom_half_forward > 0 * mm ? mmValue(part.taper_bottom_half_forward) : top_f;
    return {.bottom_r = bottom_r - rho,
            .top_r = top_r - rho,
            .bottom_f = bottom_f - rho,
            .top_f = top_f - rho,
            .half_up = mmValue(part.half_extents.up) - rho,
            .rho = rho};
}

// The point relative to the part's centre.
P relative(BodyPart const& part, P p) {
    return {p.r - mmValue(part.a.right), p.f - mmValue(part.a.forward), p.u - mmValue(part.a.up)};
}

// The largest signed distance of `q` (relative) to the six face planes of `P`.
double largestPlaneDistance(Polytope const& k, P q) {
    double const sr = (k.top_r - k.bottom_r) / (2.0 * k.half_up);
    double const sf = (k.top_f - k.bottom_f) / (2.0 * k.half_up);
    double const side =
        (std::fabs(q.r) - ((k.top_r + k.bottom_r) / 2.0) - (sr * q.u)) / std::sqrt(1.0 + (sr * sr));
    double const front =
        (std::fabs(q.f) - ((k.top_f + k.bottom_f) / 2.0) - (sf * q.u)) / std::sqrt(1.0 + (sf * sf));
    return std::max({side, front, q.u - k.half_up, -q.u - k.half_up});
}

std::vector<double> gridTo(double extent) {
    std::vector<double> out;
    for (double x = 0.0; x < extent; x += 0.25) out.push_back(x);
    out.push_back(extent);
    return out;
}

// The brute-force Euclidean distance from `q` (relative) to `P`: the four faces of `P` in the
// folded octant (top, bottom, side, front) sampled on a 0.25 mm grid, edges included.
double bruteDistance(Polytope const& k, P q) {
    double const r = std::fabs(q.r);
    double const f = std::fabs(q.f);
    double best = std::numeric_limits<double>::infinity();
    auto const visit = [&](double x, double y, double z) {
        best = std::min(best, ((r - x) * (r - x)) + ((f - y) * (f - y)) + ((q.u - z) * (q.u - z)));
    };
    for (double const z : {-k.half_up, k.half_up}) {
        double const rr = z > 0.0 ? k.top_r : k.bottom_r;
        double const ff = z > 0.0 ? k.top_f : k.bottom_f;
        for (double const x : gridTo(rr)) {
            for (double const y : gridTo(ff)) visit(x, y, z);
        }
    }
    for (double const t : gridTo(2.0 * k.half_up)) {
        double const z = t - k.half_up;
        double const w = t / (2.0 * k.half_up);
        double const rr = k.bottom_r + ((k.top_r - k.bottom_r) * w);
        double const ff = k.bottom_f + ((k.top_f - k.bottom_f) * w);
        for (double const y : gridTo(ff)) visit(rr, y, z);
        for (double const x : gridTo(rr)) visit(x, ff, z);
    }
    return std::sqrt(best);
}

// The exact 2D signed distance from `(x, y)` to the convex polygon `corners` (counter-clockwise).
double polygonDistance(std::vector<std::array<double, 2>> const& corners, double x, double y) {
    double edge = std::numeric_limits<double>::infinity();
    bool inside = true;
    for (std::size_t i = 0; i < corners.size(); ++i) {
        std::array<double, 2> const& a = corners[i];
        std::array<double, 2> const& b = corners[(i + 1) % corners.size()];
        double const ex = b[0] - a[0];
        double const ey = b[1] - a[1];
        double const t =
            std::clamp((((x - a[0]) * ex) + ((y - a[1]) * ey)) / ((ex * ex) + (ey * ey)), 0.0, 1.0);
        double const dx = x - (a[0] + (ex * t));
        double const dy = y - (a[1] + (ey * t));
        edge = std::min(edge, std::sqrt((dx * dx) + (dy * dy)));
        if ((ex * (y - a[1])) - (ey * (x - a[0])) < 0.0) inside = false;
    }
    return inside ? -edge : edge;
}

// The documented product formula of a box untapered in depth, computed by the test.
double productFormula(BodyPart const& part, P p) {
    Polytope const k = polytopeOf(part);
    P const q = relative(part, p);
    double const d_trap = polygonDistance({{-k.bottom_r, -k.half_up},
                                           {k.bottom_r, -k.half_up},
                                           {k.top_r, k.half_up},
                                           {-k.top_r, k.half_up}},
                                          q.r, q.u);
    double const d_slab = std::fabs(q.f) - k.top_f;
    if (d_trap <= 0.0 && d_slab <= 0.0) return std::max(d_trap, d_slab) - k.rho;
    double const a = std::max(d_trap, 0.0);
    double const b = std::max(d_slab, 0.0);
    return std::sqrt((a * a) + (b * b)) - k.rho;
}

// Probe points of a box (absolute): the centre, a point inside near each face, one beyond each
// face, edge and corner (every non-zero sign triple), and a far point.
std::vector<P> probesOf(BodyPart const& part) {
    Polytope const k = polytopeOf(part);
    P const c{mmValue(part.a.right), mmValue(part.a.forward), mmValue(part.a.up)};
    double const r_max = std::max(k.top_r, k.bottom_r) + k.rho;
    double const f_max = std::max(k.top_f, k.bottom_f) + k.rho;
    double const u_max = k.half_up + k.rho;
    double const r_min = std::min(k.top_r, k.bottom_r);
    double const f_min = std::min(k.top_f, k.bottom_f);
    std::vector<P> out = {c};
    for (double const s : {-1.0, 1.0}) {
        out.push_back({c.r + (s * (r_min - 2.0)), c.f, c.u});
        out.push_back({c.r, c.f + (s * (f_min - 2.0)), c.u});
        out.push_back({c.r, c.f, c.u + (s * (u_max - 2.0))});
    }
    for (int sr = -1; sr <= 1; ++sr) {
        for (int sf = -1; sf <= 1; ++sf) {
            for (int su = -1; su <= 1; ++su) {
                if (sr == 0 && sf == 0 && su == 0) continue;
                out.push_back({c.r + (sr * (r_max + 7.0)), c.f + (sf * (f_max + 5.0)),
                               c.u + (su * (u_max + 6.0))});
            }
        }
    }
    out.push_back({c.r + 400.0, c.f - 250.0, c.u + 900.0});
    return out;
}

// The box classes of the test contract, each hand-made.
struct BoxClass {
    char const* name;
    BodyPart part;
};

std::vector<BoxClass> untaperedInDepthClasses() {
    return {{"untapered", depthBox(at(5, -3, 200), at(40, 30, 50), 0, 0, 6)},
            {"right taper only", depthBox(at(5, -3, 200), at(40, 30, 50), 25, 0, 6)},
            {"forward taper equal to the top", depthBox(at(5, -3, 200), at(40, 30, 50), 25, 30, 6)},
            {"rounding 0", depthBox(at(5, -3, 200), at(40, 30, 50), 25, 0, 0)}};
}

std::vector<BoxClass> taperedInDepthClasses() {
    return {{"forward narrower at the bottom", depthBox(at(5, -3, 200), at(40, 30, 50), 0, 18, 6)},
            {"forward wider at the bottom", depthBox(at(5, -3, 200), at(40, 30, 50), 0, 42, 6)},
            {"both tapers", depthBox(at(5, -3, 200), at(40, 30, 50), 25, 18, 6)},
            {"both tapers, rounding 0", depthBox(at(5, -3, 200), at(40, 30, 50), 52, 20, 0)}};
}

std::vector<BoxClass> everyBoxClass() {
    std::vector<BoxClass> all = untaperedInDepthClasses();
    for (BoxClass const& c : taperedInDepthClasses()) all.push_back(c);
    return all;
}

TEST(BodyPartOutsideMmBoxTest, UntaperedInDepthIsTheDocumentedProductFormula) {
    for (BoxClass const& c : untaperedInDepthClasses()) {
        for (P const p : probesOf(c.part)) {
            EXPECT_NEAR(outside(c.part, p), productFormula(c.part, p), k_exact)
                << c.name << " at " << p.r << ", " << p.f << ", " << p.u;
        }
    }
}

TEST(BodyPartOutsideMmBoxTest, AForwardTaperEqualToTheTopIsTheZeroForwardTaper) {
    BodyPart const zero = depthBox(at(5, -3, 200), at(40, 30, 50), 25, 0, 6);
    BodyPart const equal = depthBox(at(5, -3, 200), at(40, 30, 50), 25, 30, 6);
    for (P const p : probesOf(zero)) EXPECT_EQ(outside(zero, p), outside(equal, p));
}

TEST(BodyPartOutsideMmBoxTest, TaperedInDepthOutsideItsPolytopeIsTheDistanceToItLessTheRounding) {
    for (BoxClass const& c : taperedInDepthClasses()) {
        Polytope const k = polytopeOf(c.part);
        int checked = 0;
        for (P const p : probesOf(c.part)) {
            P const q = relative(c.part, p);
            if (largestPlaneDistance(k, q) <= 0.0) continue;
            double const brute = bruteDistance(k, q);
            double const exact = outside(c.part, p) + k.rho;
            EXPECT_LE(exact, brute + k_exact)
                << c.name << " at " << q.r << ", " << q.f << ", " << q.u;
            EXPECT_NEAR(exact, brute, 0.3) << c.name << " at " << q.r << ", " << q.f << ", " << q.u;
            ++checked;
        }
        EXPECT_GT(checked, 20) << c.name;
    }
}

TEST(BodyPartOutsideMmBoxTest, TaperedInDepthInsideItsPolytopeIsTheLargestFacePlaneDistance) {
    for (BoxClass const& c : taperedInDepthClasses()) {
        Polytope const k = polytopeOf(c.part);
        int checked = 0;
        for (P const p : probesOf(c.part)) {
            double const plane = largestPlaneDistance(k, relative(c.part, p));
            if (plane > 0.0) continue;
            EXPECT_NEAR(outside(c.part, p), plane - k.rho, k_exact) << c.name;
            ++checked;
        }
        EXPECT_GT(checked, 0) << c.name;
    }
}

TEST(BodyPartOutsideMmBoxTest, TheTopAndBottomFaceCentresAreOnTheSurfaceInEveryClass) {
    for (BoxClass const& c : everyBoxClass()) {
        double const r = mmValue(c.part.a.right);
        double const f = mmValue(c.part.a.forward);
        double const u = mmValue(c.part.a.up);
        double const h = mmValue(c.part.half_extents.up);
        EXPECT_NEAR(outside(c.part, {r, f, u + h}), 0.0, k_exact) << c.name;
        EXPECT_NEAR(outside(c.part, {r, f, u - h}), 0.0, k_exact) << c.name;
        EXPECT_LT(outside(c.part, {r, f, u}), 0.0) << c.name;
    }
}

// Sharp boxes, top half depth 30: the bottom face's half depth is the taper, the top keeps 30, and
// the width is untouched.
TEST(BodyPartOutsideMmBoxTest, AForwardTaperNarrowsOrWidensTheBottomInDepthOnly) {
    BodyPart const plain = depthBox(at(0, 0, 0), at(40, 30, 50), 0, 0, 0);
    BodyPart const narrower = depthBox(at(0, 0, 0), at(40, 30, 50), 0, 18, 0);
    BodyPart const wider = depthBox(at(0, 0, 0), at(40, 30, 50), 0, 42, 0);
    EXPECT_LT(outside(plain, {0, 28, -45}), 0.0);
    EXPECT_GT(outside(narrower, {0, 28, -45}), 0.0);
    EXPECT_GT(outside(plain, {0, 36, -45}), 0.0);
    EXPECT_LT(outside(wider, {0, 36, -45}), 0.0);
    EXPECT_NEAR(outside(narrower, {0, 30, 50}), 0.0, k_exact);
    EXPECT_NEAR(outside(narrower, {0, 18, -50}), 0.0, k_exact);
    EXPECT_NEAR(outside(wider, {0, 42, -50}), 0.0, k_exact);
    EXPECT_NEAR(outside(narrower, {40, 0, 0}), 0.0, k_exact);
    EXPECT_NEAR(outside(wider, {-40, 0, 0}), 0.0, k_exact);
}

TEST(BodyPartOutsideMmBoxTest, EveryClassIsSymmetricInRightAndForward) {
    for (BoxClass const& c : everyBoxClass()) {
        double const r0 = mmValue(c.part.a.right);
        double const f0 = mmValue(c.part.a.forward);
        for (P const p : probesOf(c.part)) {
            double const v = outside(c.part, p);
            EXPECT_NEAR(outside(c.part, {(2.0 * r0) - p.r, p.f, p.u}), v, k_exact) << c.name;
            EXPECT_NEAR(outside(c.part, {p.r, (2.0 * f0) - p.f, p.u}), v, k_exact) << c.name;
        }
    }
}

TEST(BodyPartOutsideMmBoxTest, EveryClassIsOneLipschitz) {
    std::mt19937 rng(20261011U);
    std::uniform_real_distribution<double> coord(-90.0, 90.0);
    std::uniform_real_distribution<double> step(-15.0, 15.0);
    for (BoxClass const& c : everyBoxClass()) {
        for (int i = 0; i < 400; ++i) {
            P const p{5.0 + coord(rng), -3.0 + coord(rng), 200.0 + coord(rng)};
            P const q{p.r + step(rng), p.f + step(rng), p.u + step(rng)};
            double const dist =
                std::sqrt(((p.r - q.r) * (p.r - q.r)) + ((p.f - q.f) * (p.f - q.f)) +
                          ((p.u - q.u) * (p.u - q.u)));
            EXPECT_LE(std::fabs(outside(c.part, p) - outside(c.part, q)), dist + k_exact) << c.name;
        }
    }
}

TEST(BodyPartOutsideMmBoxTest, InflatingLowersEveryOutsideValueByTheDeltaForEveryClass) {
    for (BoxClass const& c : everyBoxClass()) {
        for (int const delta : {1, 9}) {
            BodyPart const grown = inflatedPart(c.part, delta * mm);
            for (P const p : probesOf(c.part)) {
                double const v = outside(c.part, p);
                if (v <= 0.0) continue;
                EXPECT_NEAR(outside(grown, p), v - delta, k_exact) << c.name;
            }
        }
    }
}

// --- every shape ---

BodyPart mirrored(BodyPart part) {
    part.a = mirroredAcrossRight(part.a);
    part.b = mirroredAcrossRight(part.b);
    return part;
}

TEST(BodyPartOutsideMmTest, MirroringThePartAndThePointLeavesTheValue) {
    std::array<BodyPart, 6> const parts = {sphere(at(30, 5, 100), 40),
                                           capsule(at(20, 10, 0), at(90, -30, 300), 50, 35),
                                           ellipsoid(at(70, 15, 1400), at(30, 60, 90)),
                                           box(at(40, -10, 900), at(50, 40, 30), 0, 10),
                                           box(at(25, 0, 1200), at(50, 40, 30), 20, 6),
                                           box(at(60, 5, 1300), at(20, 40, 30), 50, 0)};
    std::array<P, 5> const points = {P{0, 0, 0}, P{55, 10, 120}, P{-40, 30, 950}, P{80, -20, 1410},
                                     P{30, 30, 1210}};
    for (std::size_t i = 0; i < parts.size(); ++i) {
        for (P const p : points) {
            EXPECT_NEAR(outside(parts[i], p), outside(mirrored(parts[i]), {-p.r, p.f, p.u}),
                        k_exact)
                << i;
        }
    }
}

TEST(BodyPartOutsideMmTest, IsDeterministicAndFinite) {
    BodyPart const parts[] = {sphere(at(0, 0, 0), 40), capsule(at(0, 0, 0), at(0, 0, 100), 30, 20),
                              ellipsoid(at(0, 0, 0), at(10, 20, 30)),
                              box(at(0, 0, 0), at(30, 20, 10), 15, 4)};
    for (BodyPart const& part : parts) {
        for (P const p : {P{0, 0, 0}, P{1e6, -1e6, 1e6}, P{3, 1, 2}}) {
            double const v = outside(part, p);
            EXPECT_TRUE(std::isfinite(v));
            EXPECT_EQ(v, outside(part, p));
        }
    }
}

}  // namespace
}  // namespace unbound
