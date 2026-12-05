/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// render/tube_skin.hpp against its Doxygen: the grid mesh's counts, tones and index ownership per
// ring prefix, the placement and winding of the skin on sampled tube paths, and the uniform block
// with its camera-relative clip-space relation.
#include "src/unbound/render/tube_skin.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <numbers>
#include <random>
#include <set>
#include <span>
#include <sstream>
#include <string>
#include <vector>

#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/tube_path.hpp"
#include "unbound/common/vec3.hpp"

namespace unbound::render3d {
namespace {

using PathV = unbound::Vec3<double>;

std::size_t ringOf(EntityVertex const& v) {
    return static_cast<std::size_t>(std::lround(v.position[2]));
}

Vec3 toV(PathV const& p) { return {p.x, p.y, p.z}; }

/// Rings `{center, across * r * across_scale, normal * r * normal_scale}` of a sampled path.
std::vector<TubeRing> ringsOf(std::vector<render::TubeSample> const& path,
                              double across_scale = 1.0, double normal_scale = 1.0) {
    std::vector<TubeRing> rings;
    for (auto const& s : path) {
        rings.push_back({toV(s.center_mm), toV(s.across) * (s.radius_mm * across_scale),
                         toV(s.normal) * (s.radius_mm * normal_scale)});
    }
    return rings;
}

std::vector<TubeRing> pathRings(std::vector<PathV> const& knots, std::size_t per_span,
                                double root_r, double tip_r, double across_scale = 1.0,
                                double normal_scale = 1.0) {
    auto const spans = render::knotSpline(knots);
    return ringsOf(render::sampleTube(spans, per_span, root_r, tip_r), across_scale, normal_scale);
}

/// Every triangle among the first `tubeSkinIndexCount(rings.size())` indices faces away from its
/// segment's axis midpoint.
void expectOutward(EntityMeshData const& mesh, std::vector<TubeRing> const& rings) {
    ASSERT_GE(rings.size(), 2U);
    ASSERT_LE(rings.size(), k_tube_skin_max_rings);
    std::span<TubeRing const> const span{rings};
    std::size_t const n = tubeSkinIndexCount(rings.size());
    for (std::size_t seg = 0; seg + 1 < rings.size(); ++seg) {
        Vec3 const mid = (rings[seg].center_mm + rings[seg + 1].center_mm) * 0.5;
        for (std::size_t i = tubeSkinIndexCount(seg + 1); i < tubeSkinIndexCount(seg + 2) && i < n;
             i += 3) {
            Vec3 const a = tubeSkinPoint(span, mesh.vertices[mesh.indices[i]]);
            Vec3 const b = tubeSkinPoint(span, mesh.vertices[mesh.indices[i + 1]]);
            Vec3 const c = tubeSkinPoint(span, mesh.vertices[mesh.indices[i + 2]]);
            Vec3 const normal = cross(b - a, c - a);
            Vec3 const centroid = (a + b + c) * (1.0 / 3.0);
            ASSERT_GT(dot(normal, centroid - mid), 0.0) << "segment " << seg << " index " << i;
        }
    }
}

TEST(TubeSkinMesh, CountsFollowTheConstants) {
    auto const mesh = buildTubeSkinMesh();
    EXPECT_EQ(mesh.vertices.size(), 2 * k_tube_skin_sides * k_tube_skin_max_rings);
    EXPECT_EQ(mesh.indices.size(), tubeSkinIndexCount(k_tube_skin_max_rings));
    for (auto const idx : mesh.indices) {
        ASSERT_LT(idx, mesh.vertices.size());
    }
}

TEST(TubeSkinMesh, IndexCountIsZeroBelowTwoRingsAndStepsBySixSidesPerRing) {
    EXPECT_EQ(tubeSkinIndexCount(0), 0U);
    EXPECT_EQ(tubeSkinIndexCount(1), 0U);
    EXPECT_GT(tubeSkinIndexCount(2), 0U);
    for (std::size_t n = 3; n <= k_tube_skin_max_rings; ++n) {
        EXPECT_EQ(tubeSkinIndexCount(n) - tubeSkinIndexCount(n - 1), 6 * k_tube_skin_sides);
    }
    EXPECT_EQ(tubeSkinIndexCount(2), 6 * k_tube_skin_sides);
}

TEST(TubeSkinMesh, EveryTriangleHasOneToneAndStripesAreAdjacentSidesEvenlySpacedPerSegment) {
    auto const mesh = buildTubeSkinMesh();
    std::size_t const per_segment = 6 * k_tube_skin_sides;
    std::size_t const gap = k_tube_skin_sides / k_tube_skin_stripe_count;
    ASSERT_LE(k_tube_skin_stripe_sides, gap);
    std::set<std::size_t> first_sides;
    for (std::size_t seg = 0; seg + 1 < k_tube_skin_max_rings; ++seg) {
        std::set<std::size_t> sides;
        for (std::size_t t = 0; t < per_segment / 3; ++t) {
            std::size_t const i = (seg * per_segment) + (t * 3);
            auto const tone = mesh.vertices[mesh.indices[i]].tone;
            ASSERT_EQ(mesh.vertices[mesh.indices[i + 1]].tone, tone);
            ASSERT_EQ(mesh.vertices[mesh.indices[i + 2]].tone, tone);
            if (tone == static_cast<std::uint32_t>(MeshTone::k_emissive)) {
                sides.insert(t / 2);
            } else {
                ASSERT_EQ(tone, static_cast<std::uint32_t>(MeshTone::k_primary));
            }
        }
        ASSERT_EQ(sides.size(), k_tube_skin_stripe_count * k_tube_skin_stripe_sides)
            << "segment " << seg;
        for (std::size_t k = 0; k < k_tube_skin_sides; ++k) {
            EXPECT_EQ(sides.contains(k), k % gap < k_tube_skin_stripe_sides)
                << "segment " << seg << " side " << k;
        }
        if (seg == 0) {
            first_sides = sides;
        } else {
            EXPECT_EQ(sides, first_sides) << "segment " << seg;
        }
    }
}

TEST(TubeSkinMesh, IndexPrefixReferencesOnlyRingsBelowTheCount) {
    auto const mesh = buildTubeSkinMesh();
    for (std::size_t const n :
         {std::size_t{2}, std::size_t{3}, std::size_t{7}, std::size_t{13}, k_tube_skin_max_rings}) {
        for (std::size_t i = 0; i < tubeSkinIndexCount(n); ++i) {
            ASSERT_LT(ringOf(mesh.vertices[mesh.indices[i]]), n) << "n " << n << " index " << i;
        }
    }
}

TEST(TubeSkinMesh, SegmentIndicesSpanItsTwoRings) {
    auto const mesh = buildTubeSkinMesh();
    for (std::size_t seg = 0; seg + 1 < k_tube_skin_max_rings; ++seg) {
        for (std::size_t i = tubeSkinIndexCount(seg + 1); i < tubeSkinIndexCount(seg + 2); ++i) {
            auto const r = ringOf(mesh.vertices[mesh.indices[i]]);
            ASSERT_TRUE(r == seg || r == seg + 1) << "segment " << seg << " index " << i;
        }
    }
}

TEST(TubeSkinWinding, StraightTubeFacesOutward) {
    auto const mesh = buildTubeSkinMesh();
    expectOutward(mesh, pathRings({{0, 0, 0}, {1000, 0, 0}}, 6, 40.0, 40.0));
}

TEST(TubeSkinWinding, VerticalTubeFacesOutward) {
    auto const mesh = buildTubeSkinMesh();
    expectOutward(mesh, pathRings({{0, 0, 0}, {0, 0, 800}}, 6, 30.0, 30.0));
    expectOutward(mesh, pathRings({{0, 0, 800}, {0, 0, 0}}, 6, 30.0, 30.0));
}

TEST(TubeSkinWinding, BentTaperingTubeFacesOutward) {
    auto const mesh = buildTubeSkinMesh();
    auto const rings =
        pathRings({{0, 0, 0}, {300, 0, 100}, {450, 250, 300}, {300, 500, 350}}, 7, 50.0, 20.0);
    ASSERT_GT(rings.size(), 2U);
    ASSERT_LE(rings.size(), k_tube_skin_max_rings);
    expectOutward(mesh, rings);
}

TEST(TubeSkinWinding, FlattenedRingsFaceOutward) {
    auto const mesh = buildTubeSkinMesh();
    expectOutward(mesh, pathRings({{0, 0, 0}, {1000, 0, 0}}, 6, 40.0, 40.0, 1.0, 0.3));
    expectOutward(mesh, pathRings({{0, 0, 0}, {0, 0, 800}}, 6, 30.0, 30.0, 0.4, 1.0));
    expectOutward(mesh, pathRings({{0, 0, 0}, {300, 0, 100}, {450, 250, 300}, {300, 500, 350}}, 7,
                                  50.0, 20.0, 1.0, 0.5));
}

TEST(TubeSkinPlacement, VerticesLieOnTheirRingEllipseAndBeyondTheCountOnTheLastRing) {
    auto const mesh = buildTubeSkinMesh();
    auto const rings =
        pathRings({{0, 0, 0}, {300, 0, 100}, {450, 250, 300}}, 4, 50.0, 20.0, 1.0, 0.5);
    ASSERT_EQ(rings.size(), 9U);
    std::span<TubeRing const> const span{rings};
    for (auto const& v : mesh.vertices) {
        std::size_t const j = std::min(ringOf(v), rings.size() - 1);
        TubeRing const& ring = rings[j];
        Vec3 const off = tubeSkinPoint(span, v) - ring.center_mm;
        double const x = dot(off, ring.across_mm) / dot(ring.across_mm, ring.across_mm);
        double const y = dot(off, ring.normal_mm) / dot(ring.normal_mm, ring.normal_mm);
        Vec3 const back = off - ((ring.across_mm * x) + (ring.normal_mm * y));
        ASSERT_NEAR(length(back), 0.0, 1e-6);
        ASSERT_NEAR((x * x) + (y * y), 1.0, 1e-5);
    }
}

TEST(TubeSkinPlacement, SingleRingPlacesEverythingOnIt) {
    auto const mesh = buildTubeSkinMesh();
    std::vector<TubeRing> const rings{{{5, 6, 7}, {10, 0, 0}, {0, 0, 4}}};
    for (auto const& v : mesh.vertices) {
        Vec3 const off = tubeSkinPoint(rings, v) - rings[0].center_mm;
        EXPECT_NEAR(std::pow(off.x / 10.0, 2) + std::pow(off.z / 4.0, 2), 1.0, 1e-5);
        EXPECT_NEAR(off.y, 0.0, 1e-9);
    }
}

TEST(TubeVertUniforms, FieldsCopyTheRingsRelativeToTheFirstAndZeroBeyond) {
    std::vector<TubeRing> const rings{{{100, 200, 300}, {1, 2, 3}, {4, 5, 6}},
                                      {{110, 190, 330}, {7, 8, 9}, {10, 11, 12}},
                                      {{150, 250, 280}, {13, 14, 15}, {16, 17, 18}}};
    auto const u = tubeVertUniforms(Mat4::identity(), rings);
    EXPECT_FLOAT_EQ(u.ring_count[0], 3.0F);
    EXPECT_FLOAT_EQ(u.ring_count[1], 0.0F);
    EXPECT_FLOAT_EQ(u.ring_count[2], 0.0F);
    EXPECT_FLOAT_EQ(u.ring_count[3], 0.0F);
    for (std::size_t j = 0; j < rings.size(); ++j) {
        Vec3 const d = rings[j].center_mm - rings[0].center_mm;
        EXPECT_FLOAT_EQ(u.center[j][0], static_cast<float>(d.x));
        EXPECT_FLOAT_EQ(u.center[j][1], static_cast<float>(d.y));
        EXPECT_FLOAT_EQ(u.center[j][2], static_cast<float>(d.z));
        EXPECT_FLOAT_EQ(u.across[j][0], static_cast<float>(rings[j].across_mm.x));
        EXPECT_FLOAT_EQ(u.across[j][1], static_cast<float>(rings[j].across_mm.y));
        EXPECT_FLOAT_EQ(u.across[j][2], static_cast<float>(rings[j].across_mm.z));
        EXPECT_FLOAT_EQ(u.normal[j][0], static_cast<float>(rings[j].normal_mm.x));
        EXPECT_FLOAT_EQ(u.normal[j][1], static_cast<float>(rings[j].normal_mm.y));
        EXPECT_FLOAT_EQ(u.normal[j][2], static_cast<float>(rings[j].normal_mm.z));
        EXPECT_FLOAT_EQ(u.center[j][3], 0.0F);
        EXPECT_FLOAT_EQ(u.across[j][3], 0.0F);
        EXPECT_FLOAT_EQ(u.normal[j][3], 0.0F);
    }
    for (std::size_t j = rings.size(); j < k_tube_skin_max_rings; ++j) {
        for (std::size_t c = 0; c < 4; ++c) {
            EXPECT_EQ(u.center[j][c], 0.0F);
            EXPECT_EQ(u.across[j][c], 0.0F);
            EXPECT_EQ(u.normal[j][c], 0.0F);
        }
    }
}

TEST(TubeVertUniforms, CameraRelativeMvpMatchesViewProjOfThePlacedPointFarFromTheOrigin) {
    PathV const base{400'000.0, -350'000.0, 120'000.0};
    std::vector<PathV> knots{{0, 0, 0}, {300, 0, 100}, {450, 250, 300}};
    for (auto& k : knots) {
        k = {k.x + base.x, k.y + base.y, k.z + base.z};
    }
    auto const rings = pathRings(knots, 4, 50.0, 20.0, 1.0, 0.6);
    Camera3D camera;
    camera.position = {base.x - 2000.0, base.y - 1500.0, base.z + 800.0};
    camera.yaw = 0.6;
    camera.pitch = -0.2;
    Mat4 const view_proj = projectionMatrix(camera, 16.0 / 9.0) * viewMatrix(camera);
    auto const u = tubeVertUniforms(view_proj, rings);
    Mat4 mvp;
    for (std::size_t i = 0; i < 16; ++i) {
        mvp.data[i] = u.mvp[i];
    }
    auto const mesh = buildTubeSkinMesh();
    for (auto const& v : mesh.vertices) {
        std::size_t const j = std::min(ringOf(v), rings.size() - 1);
        double const x = v.position[0];
        double const y = v.position[1];
        Vec4 const local{u.center[j][0] + (u.across[j][0] * x) + (u.normal[j][0] * y),
                         u.center[j][1] + (u.across[j][1] * x) + (u.normal[j][1] * y),
                         u.center[j][2] + (u.across[j][2] * x) + (u.normal[j][2] * y), 1.0};
        Vec4 const got = mvp * local;
        Vec3 const p = tubeSkinPoint(rings, v);
        Vec4 const want = view_proj * Vec4{p.x, p.y, p.z, 1.0};
        double const mag =
            std::max({std::abs(want.x), std::abs(want.y), std::abs(want.z), std::abs(want.w)});
        double const tol = 1e-4 * mag;
        ASSERT_NEAR(got.x, want.x, tol);
        ASSERT_NEAR(got.y, want.y, tol);
        ASSERT_NEAR(got.z, want.z, tol);
        ASSERT_NEAR(got.w, want.w, tol);
    }
}

double distanceToSegment(Vec3 const& p, Vec3 const& a, Vec3 const& b) {
    Vec3 const ab = b - a;
    double const t = std::clamp(dot(p - a, ab) / dot(ab, ab), 0.0, 1.0);
    return length(p - (a + (ab * t)));
}

TEST(TubeSkinSmoke, StalkPathFormsAnOutwardSurfaceHuggingItsAxis) {
    PathV const p0{0, 0, 0};
    PathV const p1{20, 0, 60};
    PathV const p2{80, 30, 120};
    PathV const p3{140, 30, 150};
    std::vector<render::CubicSpan> const spans{render::CubicSpan{{p0, p1, p2, p3}}};
    auto const path = render::sampleTube(spans, 12, 25.0, 25.0);
    auto const rings = ringsOf(path);
    ASSERT_EQ(rings.size(), 13U);
    auto const mesh = buildTubeSkinMesh();
    std::span<TubeRing const> const span{rings};
    double max_r = 0.0;
    for (auto const& s : path) {
        max_r = std::max(max_r, s.radius_mm);
    }
    for (std::size_t i = 0; i < tubeSkinIndexCount(13); ++i) {
        Vec3 const p = tubeSkinPoint(span, mesh.vertices[mesh.indices[i]]);
        double best = 1e300;
        for (std::size_t k = 0; k + 1 < rings.size(); ++k) {
            best = std::min(best, distanceToSegment(p, rings[k].center_mm, rings[k + 1].center_mm));
        }
        ASSERT_LE(best, max_r + 1e-6) << "index " << i;
    }
    expectOutward(mesh, rings);
}

TEST(TubeStripeEdgeWeightTest, TheStripeWidthIsTheGridsStripeArc) {
    EXPECT_DOUBLE_EQ(k_tube_stripe_width_rad, 2.0 * std::numbers::pi *
                                                  static_cast<double>(k_tube_skin_stripe_sides) /
                                                  static_cast<double>(k_tube_skin_sides));
}

TEST(TubeStripeEdgeWeightTest, TheWidthIsTheStripeArcOverTheFootprint) {
    for (double const footprint : {0.01, 0.1, 1.0}) {
        EXPECT_DOUBLE_EQ(tubeStripeWidthPx(footprint), k_tube_stripe_width_rad / footprint)
            << footprint;
    }
    EXPECT_GT(tubeStripeWidthPx(0.01), tubeStripeWidthPx(0.1));
    EXPECT_GT(tubeStripeWidthPx(0.1), tubeStripeWidthPx(1.0));
    EXPECT_DOUBLE_EQ(tubeStripeWidthPx(k_tube_stripe_width_rad), 1.0);
}

TEST(TubeStripeEdgeWeightTest, NoMeasuredChangeIsAnInfiniteWidth) {
    EXPECT_EQ(tubeStripeWidthPx(0.0), std::numeric_limits<double>::infinity());
    EXPECT_EQ(tubeStripeWidthPx(-1.0), std::numeric_limits<double>::infinity());
}

TEST(TubeStripeEdgeWeightTest, TheFadeEndsAreOrdered) {
    EXPECT_GT(k_tube_stripe_fade_start_px, 0.0);
    EXPECT_LT(k_tube_stripe_fade_start_px, k_tube_stripe_fade_end_px);
}

TEST(TubeStripeEdgeWeightTest, AtAndBelowTheFadeStartNoStripeShows) {
    static_assert(tubeStripeEdgeWeight(0.0) == 0.0);
    for (double const px : {0.0, 0.5 * k_tube_stripe_fade_start_px, k_tube_stripe_fade_start_px}) {
        EXPECT_EQ(tubeStripeEdgeWeight(px), 0.0) << px;
    }
}

TEST(TubeStripeEdgeWeightTest, AtAndAboveTheFadeEndTheStripeShowsInFull) {
    for (double const px : {k_tube_stripe_fade_end_px, 2.0 * k_tube_stripe_fade_end_px,
                            std::numeric_limits<double>::infinity()}) {
        EXPECT_EQ(tubeStripeEdgeWeight(px), 1.0) << px;
    }
}

TEST(TubeStripeEdgeWeightTest, JustInsideEachEndTheWeightIsStrictlyBetween) {
    double const inner_start = std::nextafter(k_tube_stripe_fade_start_px, 1e9);
    double const inner_end = k_tube_stripe_fade_end_px * (1.0 - 1e-6);
    EXPECT_GT(tubeStripeEdgeWeight(inner_start), 0.0);
    EXPECT_LT(tubeStripeEdgeWeight(inner_start), 1.0);
    EXPECT_GT(tubeStripeEdgeWeight(inner_end), 0.0);
    EXPECT_LT(tubeStripeEdgeWeight(inner_end), 1.0);
}

TEST(TubeStripeEdgeWeightTest, BetweenItIsTheSmoothstepOfTheLinearShare) {
    for (double const share : {0.1, 0.25, 0.5, 0.75, 0.9}) {
        double const px = k_tube_stripe_fade_start_px +
                          (share * (k_tube_stripe_fade_end_px - k_tube_stripe_fade_start_px));
        EXPECT_NEAR(tubeStripeEdgeWeight(px), share * share * (3.0 - (2.0 * share)), 1e-12)
            << share;
    }
}

TEST(TubeStripeEdgeWeightTest, IsMonotoneOverASweepToTwiceTheEnd) {
    constexpr int k_steps = 400;
    double previous = tubeStripeEdgeWeight(0.0);
    for (int i = 1; i <= k_steps; ++i) {
        double const w = tubeStripeEdgeWeight(2.0 * k_tube_stripe_fade_end_px *
                                              static_cast<double>(i) / k_steps);
        EXPECT_GE(w, previous) << i;
        EXPECT_GE(w, 0.0);
        EXPECT_LE(w, 1.0);
        previous = w;
    }
}

TEST(TubeStripeEdgeWeightTest, FaceOnNearShowsAndEdgeOnOrFarFades) {
    EXPECT_EQ(tubeStripeEdgeWeight(tubeStripeWidthPx(0.0)), 1.0);
    EXPECT_EQ(tubeStripeEdgeWeight(tubeStripeWidthPx(1e-6)), 1.0);
    double const fade_footprint = k_tube_stripe_width_rad / k_tube_stripe_fade_start_px;
    EXPECT_EQ(tubeStripeEdgeWeight(tubeStripeWidthPx(1.01 * fade_footprint)), 0.0);
    EXPECT_EQ(tubeStripeEdgeWeight(tubeStripeWidthPx(10.0 * fade_footprint)), 0.0);
}

// The shader's `k_tube_stripe` branch reads its own copy of the stripe arc and the fade's ends.
TEST(TubeStripeEdgeWeightTest, TheShaderMirrorsTheFadeConstants) {
    char const* const root = std::getenv("TEST_SRCDIR");
    ASSERT_NE(root, nullptr);
    std::ifstream file(std::string(root) + "/_main/src/unbound/render/shaders/entity.frag");
    ASSERT_TRUE(file.good());
    std::stringstream source;
    source << file.rdbuf();
    std::string const text = source.str();
    auto const mirrored = [&](std::string const& name) {
        std::string const declaration = "const float " + name + " = ";
        std::size_t const at = text.find(declaration);
        EXPECT_NE(at, std::string::npos) << name;
        if (at == std::string::npos) return -1.0f;
        return std::strtof(text.c_str() + at + declaration.size(), nullptr);
    };
    EXPECT_FLOAT_EQ(mirrored("k_tube_stripe_width_rad"),
                    static_cast<float>(k_tube_stripe_width_rad));
    EXPECT_FLOAT_EQ(mirrored("k_tube_stripe_fade_start_px"),
                    static_cast<float>(k_tube_stripe_fade_start_px));
    EXPECT_FLOAT_EQ(mirrored("k_tube_stripe_fade_end_px"),
                    static_cast<float>(k_tube_stripe_fade_end_px));
    EXPECT_EQ(text.find("k_tube_stripe_edge_fade_"), std::string::npos);
    EXPECT_FLOAT_EQ(mirrored("k_tube_stripe_facing_start"),
                    static_cast<float>(k_tube_stripe_facing_start));
    EXPECT_FLOAT_EQ(mirrored("k_tube_stripe_facing_end"),
                    static_cast<float>(k_tube_stripe_facing_end));
}

using V3 = std::array<double, 3>;

V3 scaled(V3 const& v, double s) { return {v[0] * s, v[1] * s, v[2] * s}; }

/// Rotation of `v` about the unit axis `k` by `angle` (Rodrigues).
V3 rotated(V3 const& v, V3 const& k, double angle) {
    double const c = std::cos(angle);
    double const s = std::sin(angle);
    double const kv = (k[0] * v[0]) + (k[1] * v[1]) + (k[2] * v[2]);
    V3 const kxv{(k[1] * v[2]) - (k[2] * v[1]), (k[2] * v[0]) - (k[0] * v[2]),
                 (k[0] * v[1]) - (k[1] * v[0])};
    V3 out{};
    for (std::size_t i = 0; i < 3; ++i) {
        out[i] = (v[i] * c) + (kxv[i] * s) + (k[i] * kv * (1.0 - c));
    }
    return out;
}

TEST(TubeFacetFacingTest, OrthogonalDerivativesOfEqualLengthFaceSquarely) {
    EXPECT_NEAR(tubeFacetFacing({2.0, 0.0, 0.0}, {0.0, 2.0, 0.0}), 1.0, 1e-12);
    EXPECT_NEAR(tubeFacetFacing({0.0, 0.0, 0.3}, {0.3, 0.0, 0.0}), 1.0, 1e-12);
}

TEST(TubeFacetFacingTest, AStretchOfOneOverCAlongTheTiltGivesC) {
    for (double const c : {0.1, 0.2588, 0.5, 0.9}) {
        V3 const dx{1.5, 0.0, 0.0};
        V3 const dy{0.0, 0.0, 1.5 / c};
        EXPECT_NEAR(tubeFacetFacing(dx, dy), c, 1e-9) << c;
        EXPECT_NEAR(tubeFacetFacing(dy, dx), c, 1e-9) << c;
    }
}

TEST(TubeFacetFacingTest, ParallelOrOneZeroDerivativeIsEdgeOn) {
    EXPECT_EQ(tubeFacetFacing({1.0, 2.0, 3.0}, {2.0, 4.0, 6.0}), 0.0);
    EXPECT_EQ(tubeFacetFacing({1.0, 2.0, 3.0}, {-0.5, -1.0, -1.5}), 0.0);
    EXPECT_EQ(tubeFacetFacing({0.0, 0.0, 0.0}, {0.0, 1.0, 0.0}), 0.0);
    EXPECT_EQ(tubeFacetFacing({0.4, 0.0, 0.0}, {0.0, 0.0, 0.0}), 0.0);
}

TEST(TubeFacetFacingTest, BothZeroFacesSquarely) {
    EXPECT_EQ(tubeFacetFacing({0.0, 0.0, 0.0}, {0.0, 0.0, 0.0}), 1.0);
}

TEST(TubeFacetFacingTest, RandomPairsStayInTheUnitInterval) {
    std::mt19937 rng(12345);
    std::uniform_real_distribution<double> d(-10.0, 10.0);
    for (int i = 0; i < 2000; ++i) {
        V3 const a{d(rng), d(rng), d(rng)};
        V3 const b{d(rng), d(rng), d(rng)};
        double const f = tubeFacetFacing(a, b);
        ASSERT_GE(f, 0.0) << i;
        ASSERT_LE(f, 1.0) << i;
    }
}

TEST(TubeFacetFacingTest, SymmetricAndInvariantUnderNegationRotationAndScale) {
    std::mt19937 rng(777);
    std::uniform_real_distribution<double> d(-5.0, 5.0);
    double const len_axis = std::sqrt(1.0 + 4.0 + 9.0);
    V3 const axis{1.0 / len_axis, 2.0 / len_axis, 3.0 / len_axis};
    for (int i = 0; i < 200; ++i) {
        V3 const a{d(rng), d(rng), d(rng)};
        V3 const b{d(rng), d(rng), d(rng)};
        double const f = tubeFacetFacing(a, b);
        EXPECT_NEAR(tubeFacetFacing(b, a), f, 1e-9) << i;
        EXPECT_NEAR(tubeFacetFacing(scaled(a, -1.0), b), f, 1e-9) << i;
        EXPECT_NEAR(tubeFacetFacing(a, scaled(b, -1.0)), f, 1e-9) << i;
        EXPECT_NEAR(tubeFacetFacing(rotated(a, axis, 0.7), rotated(b, axis, 0.7)), f, 1e-9) << i;
        EXPECT_NEAR(tubeFacetFacing(scaled(a, 1e-3), scaled(b, 1e-3)), f, 1e-9) << i;
        EXPECT_NEAR(tubeFacetFacing(scaled(a, 1e3), scaled(b, 1e3)), f, 1e-9) << i;
    }
}

TEST(TubeStripeFacingWeightTest, TheFacingEndsAreTheSinesOfOneAndTwoSides) {
    double const sides = static_cast<double>(k_tube_skin_sides);
    EXPECT_NEAR(k_tube_stripe_facing_start, std::sin(2.0 * std::numbers::pi / sides), 1e-12);
    EXPECT_NEAR(k_tube_stripe_facing_end, std::sin(4.0 * std::numbers::pi / sides), 1e-12);
    EXPECT_GT(k_tube_stripe_facing_start, 0.0);
    EXPECT_LT(k_tube_stripe_facing_start, k_tube_stripe_facing_end);
    EXPECT_LT(k_tube_stripe_facing_end, 1.0);
}

TEST(TubeStripeFacingWeightTest, AtAndBelowTheStartNoStripeShows) {
    for (double const f :
         {0.0, std::nextafter(k_tube_stripe_facing_start, 0.0), k_tube_stripe_facing_start}) {
        EXPECT_EQ(tubeStripeFacingWeight(f), 0.0) << f;
    }
}

TEST(TubeStripeFacingWeightTest, AtAndAboveTheEndTheStripeShowsInFull) {
    for (double const f :
         {k_tube_stripe_facing_end, std::nextafter(k_tube_stripe_facing_end, 1.0), 1.0}) {
        EXPECT_EQ(tubeStripeFacingWeight(f), 1.0) << f;
    }
}

TEST(TubeStripeFacingWeightTest, JustInsideEachEndTheWeightIsStrictlyBetween) {
    double const inner_start = std::nextafter(k_tube_stripe_facing_start, 1.0);
    // The smoothstep is flat at its top, so one ulp below the end rounds to 1; step in by a share.
    double const inner_end = k_tube_stripe_facing_end * (1.0 - 1e-6);
    EXPECT_GT(tubeStripeFacingWeight(inner_start), 0.0);
    EXPECT_LT(tubeStripeFacingWeight(inner_start), 1.0);
    EXPECT_GT(tubeStripeFacingWeight(inner_end), 0.0);
    EXPECT_LT(tubeStripeFacingWeight(inner_end), 1.0);
}

TEST(TubeStripeFacingWeightTest, BetweenItIsTheSmoothstepOfTheLinearShare) {
    for (double const share : {0.1, 0.25, 0.5, 0.75, 0.9}) {
        double const f = k_tube_stripe_facing_start +
                         (share * (k_tube_stripe_facing_end - k_tube_stripe_facing_start));
        EXPECT_NEAR(tubeStripeFacingWeight(f), share * share * (3.0 - (2.0 * share)), 1e-12)
            << share;
    }
}

TEST(TubeStripeFacingWeightTest, IsMonotoneOverTheUnitInterval) {
    constexpr int k_steps = 1000;
    double previous = tubeStripeFacingWeight(0.0);
    for (int i = 1; i <= k_steps; ++i) {
        double const w = tubeStripeFacingWeight(static_cast<double>(i) / k_steps);
        EXPECT_GE(w, previous) << i;
        previous = w;
    }
}

TEST(TubeStripeFacingWeightTest, AnEdgeOnFacetHidesTheStripeAndAFaceOnOneKeepsTheWidthRule) {
    for (double const footprint : {0.0, 1e-6, 0.1, k_tube_stripe_width_rad, 1.0, 10.0}) {
        double const width = tubeStripeEdgeWeight(tubeStripeWidthPx(footprint));
        for (double const f : {0.0, 0.5 * k_tube_stripe_facing_start, k_tube_stripe_facing_start}) {
            EXPECT_EQ(width * tubeStripeFacingWeight(f), 0.0) << footprint << " " << f;
        }
        for (double const f : {k_tube_stripe_facing_end, 0.75, 1.0}) {
            EXPECT_EQ(width * tubeStripeFacingWeight(f), width) << footprint << " " << f;
        }
    }
    // Through the facing measure itself: a facet stretched 1/0.1 is hidden, a square one is not.
    double const square = tubeFacetFacing({1.0, 0.0, 0.0}, {0.0, 1.0, 0.0});
    double const tilted = tubeFacetFacing({1.0, 0.0, 0.0}, {0.0, 10.0, 0.0});
    EXPECT_EQ(tubeStripeFacingWeight(tilted), 0.0);
    EXPECT_EQ(tubeStripeFacingWeight(square), 1.0);
}

}  // namespace
}  // namespace unbound::render3d
