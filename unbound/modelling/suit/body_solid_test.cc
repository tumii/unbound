// PLAN-mannequin-skeleton: bodyPartOutsideMm (body_solid.hpp) against its Doxygen, per shape:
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
