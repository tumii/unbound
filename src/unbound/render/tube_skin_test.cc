/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// render/tube_skin.hpp against its Doxygen: the grid mesh's counts, tones and index ownership per
// ring prefix, the placement and winding of the skin on sampled tube paths, and the uniform block
// with its camera-relative clip-space relation.
#include "src/unbound/render/tube_skin.hpp"

#include <gtest/gtest.h>

#include <algorithm>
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
#include <utility>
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

// The shader's `k_tube_stripe` branch reads its own copy of the face-on width fade's ends, the
// face chord and the facing fade's ends.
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
    EXPECT_FLOAT_EQ(mirrored("k_tube_stripe_fade_start_px"),
                    static_cast<float>(k_tube_stripe_fade_start_px));
    EXPECT_FLOAT_EQ(mirrored("k_tube_stripe_fade_end_px"),
                    static_cast<float>(k_tube_stripe_fade_end_px));
    EXPECT_EQ(text.find("k_tube_stripe_edge_fade_"), std::string::npos);
    EXPECT_FLOAT_EQ(mirrored("k_tube_stripe_face_chord"),
                    static_cast<float>(k_tube_stripe_face_chord));
    EXPECT_FLOAT_EQ(mirrored("k_tube_stripe_facing_start"),
                    static_cast<float>(k_tube_stripe_facing_start));
    EXPECT_FLOAT_EQ(mirrored("k_tube_stripe_facing_end"),
                    static_cast<float>(k_tube_stripe_facing_end));
    EXPECT_EQ(text.find("tubeFacetFacing"), std::string::npos);
    EXPECT_EQ(text.find("tubeStripeWidthPx"), std::string::npos);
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

double deg(double d) { return d * std::numbers::pi / 180.0; }

void expectVecNear(Vec3 const& got, Vec3 const& want, double tol) {
    EXPECT_NEAR(got.x, want.x, tol);
    EXPECT_NEAR(got.y, want.y, tol);
    EXPECT_NEAR(got.z, want.z, tol);
}

TEST(TubeStripeFaceChordTest, IsTheChordOfTheStripesArc) {
    EXPECT_NEAR(k_tube_stripe_face_chord,
                2.0 * std::sin(std::numbers::pi * static_cast<double>(k_tube_skin_stripe_sides) /
                               static_cast<double>(k_tube_skin_sides)),
                1e-12);
}

TEST(TubeStripeFacingWeightTest, TheFacingEndsAreTheSinesOfFiftyAndSixtyFiveDegrees) {
    EXPECT_NEAR(k_tube_stripe_facing_start, std::sin(deg(50.0)), 1e-12);
    EXPECT_NEAR(k_tube_stripe_facing_end, std::sin(deg(65.0)), 1e-12);
    EXPECT_GT(k_tube_stripe_facing_start, 0.0);
    EXPECT_LT(k_tube_stripe_facing_start, k_tube_stripe_facing_end);
    EXPECT_LT(k_tube_stripe_facing_end, 1.0);
}

std::vector<Camera3D> someCameras() {
    std::vector<Camera3D> cams;
    Camera3D a;
    a.position = {1500.0, -4700.0, 2000.0};
    a.yaw = 0.3;
    a.pitch = -0.4;
    cams.push_back(a);
    Camera3D b;
    b.position = {-250.0, 80.0, 1100.0};
    b.yaw = 2.5;
    b.pitch = 0.2;
    b.vertical_fov = 1.3;
    cams.push_back(b);
    Camera3D far;
    far.position = {400'000.0, -350'000.0, 120'000.0};
    far.yaw = -1.1;
    far.pitch = -0.2;
    cams.push_back(far);
    return cams;
}

TEST(TubeCameraPositionTest, OfAViewProjectionIsTheCameraPosition) {
    for (Camera3D const& camera : someCameras()) {
        for (double const aspect : {16.0 / 9.0, 4.0 / 3.0}) {
            Mat4 const vp = projectionMatrix(camera, aspect) * viewMatrix(camera);
            double const tol = 1e-6 * std::max(1.0, length(camera.position));
            expectVecNear(tubeCameraPosition(vp), camera.position, tol);
        }
    }
}

TEST(TubeCameraPositionTest, ATranslatedModelSeesTheCameraMinusTheTranslation) {
    Vec3 const t{320.0, -75.0, 910.0};
    for (Camera3D const& camera : someCameras()) {
        Mat4 const vp = projectionMatrix(camera, 16.0 / 9.0) * viewMatrix(camera);
        double const tol = 1e-6 * std::max(1.0, length(camera.position));
        expectVecNear(tubeCameraPosition(vp * translation(t)), camera.position - t, tol);
    }
}

TEST(TubeCameraPositionTest, OfTheTubeUniformsMvpIsTheCameraRelativeToTheFirstRing) {
    PathV const base{400'000.0, -350'000.0, 120'000.0};
    std::vector<PathV> knots{{0, 0, 0}, {300, 0, 100}, {450, 250, 300}};
    for (auto& k : knots) {
        k = {k.x + base.x, k.y + base.y, k.z + base.z};
    }
    auto const rings = pathRings(knots, 4, 50.0, 20.0);
    for (Vec3 const off : {Vec3{-2000.0, -1500.0, 800.0}, Vec3{12000.0, 9000.0, -6000.0},
                           Vec3{0.0, -5000.0, 1000.0}}) {
        double const dist = length(off);
        ASSERT_GE(dist, 2000.0);
        ASSERT_LE(dist, 20000.0);
        Camera3D camera;
        camera.position = toV(base) + off;
        camera.yaw = 0.6;
        camera.pitch = -0.2;
        Mat4 const vp = projectionMatrix(camera, 16.0 / 9.0) * viewMatrix(camera);
        auto const u = tubeVertUniforms(vp, rings);
        Mat4 mvp;
        for (std::size_t i = 0; i < 16; ++i) {
            mvp.data[i] = u.mvp[i];
        }
        expectVecNear(tubeCameraPosition(mvp), camera.position - rings.front().center_mm, 1.0);
    }
}

// The model rotates about z by `angle`, scales by `s` and translates by `t`, so the camera in
// its frame is (R s)^-1 d = R^T d / s with d the camera minus `t`.
TEST(TubeCameraPositionTest, ARotatedScaledModelSeesTheCameraInItsFrame) {
    Camera3D camera;
    camera.position = {1500.0, -4700.0, 2000.0};
    camera.yaw = 0.3;
    camera.pitch = -0.4;
    Mat4 const vp = projectionMatrix(camera, 4.0 / 3.0) * viewMatrix(camera);
    double const angle = 0.7;
    double const s = 2.5;
    Vec3 const t{100.0, 200.0, -50.0};
    Mat4 model = Mat4::identity();
    model.at(0, 0) = s * std::cos(angle);
    model.at(0, 1) = -s * std::sin(angle);
    model.at(1, 0) = s * std::sin(angle);
    model.at(1, 1) = s * std::cos(angle);
    model.at(2, 2) = s;
    model.at(0, 3) = t.x;
    model.at(1, 3) = t.y;
    model.at(2, 3) = t.z;
    Vec3 const d = camera.position - t;
    Vec3 const want{((std::cos(angle) * d.x) + (std::sin(angle) * d.y)) / s,
                    ((-std::sin(angle) * d.x) + (std::cos(angle) * d.y)) / s, d.z / s};
    expectVecNear(tubeCameraPosition(vp * model), want, 1e-6 * length(want));
}

TEST(TubeStripeFacingTest, ParallelIsOneAndPerpendicularIsZero) {
    Vec3 const p{10.0, 20.0, 30.0};
    Vec3 const c{10.0, 20.0, 530.0};
    EXPECT_NEAR(tubeStripeFacing({0.0, 0.0, 1.0}, p, c), 1.0, 1e-12);
    EXPECT_NEAR(tubeStripeFacing({0.0, 0.0, -0.04}, p, c), 1.0, 1e-12);
    EXPECT_NEAR(tubeStripeFacing({1.0, 0.0, 0.0}, p, c), 0.0, 1e-12);
    EXPECT_NEAR(tubeStripeFacing({0.0, 3.0, 0.0}, p, c), 0.0, 1e-12);
}

TEST(TubeStripeFacingTest, AtAnAngleItIsTheAbsoluteCosine) {
    Vec3 const p{-40.0, 5.0, 12.0};
    Vec3 const c = p + Vec3{0.0, 0.0, 3000.0};
    for (double const a : {0.0, 30.0, 60.0, 90.0, 120.0}) {
        Vec3 const n{std::sin(deg(a)), 0.0, std::cos(deg(a))};
        EXPECT_NEAR(tubeStripeFacing(n, p, c), std::abs(std::cos(deg(a))), 1e-12) << a;
    }
}

TEST(TubeStripeFacingTest, IndependentOfNormalLengthAndSignAndOfACommonTranslation) {
    Vec3 const n{0.3, -0.2, 0.9};
    Vec3 const p{100.0, -50.0, 1200.0};
    Vec3 const c{-1800.0, -4000.0, 2500.0};
    double const f = tubeStripeFacing(n, p, c);
    EXPECT_NEAR(tubeStripeFacing(n * 1e-3, p, c), f, 1e-12);
    EXPECT_NEAR(tubeStripeFacing(n * 1e3, p, c), f, 1e-12);
    EXPECT_NEAR(tubeStripeFacing(n * -1.0, p, c), f, 1e-12);
    Vec3 const shift{5000.0, -7000.0, 300.0};
    EXPECT_NEAR(tubeStripeFacing(n, p + shift, c + shift), f, 1e-12);
}

TEST(TubeStripeFacingTest, ZeroNormalOrCameraAtThePositionIsOne) {
    Vec3 const p{1.0, 2.0, 3.0};
    EXPECT_EQ(tubeStripeFacing({0.0, 0.0, 0.0}, p, {100.0, 0.0, 0.0}), 1.0);
    EXPECT_EQ(tubeStripeFacing({1.0, 0.0, 0.0}, p, p), 1.0);
}

TEST(TubeStripeFacingTest, RandomInputsStayInTheUnitInterval) {
    std::mt19937 rng(4242);
    std::uniform_real_distribution<double> d(-1000.0, 1000.0);
    for (int i = 0; i < 2000; ++i) {
        Vec3 const n{d(rng), d(rng), d(rng)};
        Vec3 const p{d(rng), d(rng), d(rng)};
        Vec3 const c{d(rng), d(rng), d(rng)};
        double const f = tubeStripeFacing(n, p, c);
        ASSERT_GE(f, 0.0) << i;
        ASSERT_LE(f, 1.0) << i;
    }
}

/// A unit view direction and two unit vectors spanning the plane across it.
struct ViewFrame {
    Vec3 view;
    Vec3 u;
    Vec3 v;
};

ViewFrame viewFrame() {
    Vec3 const view = normalized({1.0, 2.0, 2.0});
    Vec3 const u = normalized(cross(view, {0.0, 0.0, 1.0}));
    return {view, u, cross(view, u)};
}

TEST(TubeStripeFaceOnPxTest, IsTheChordOverNormalLengthAndTheAcrossDerivativesMean) {
    ViewFrame const f = viewFrame();
    Vec3 const p{30.0, -20.0, 1000.0};
    Vec3 const c = p + (f.view * 4000.0);
    Vec3 const n{0.2, 0.1, -0.3};
    for (auto const& [a, b] : {std::pair{2.0, 2.0}, std::pair{0.5, 8.0}, std::pair{7.8, 3.1}}) {
        double const want = k_tube_stripe_face_chord / (length(n) * std::sqrt(a * b));
        EXPECT_NEAR(tubeStripeFaceOnPx(n, p, c, f.u * a, f.v * b), want, 1e-12 * want);
    }
}

TEST(TubeStripeFaceOnPxTest, ATiltAlongTheViewRayLeavesItUnchanged) {
    ViewFrame const f = viewFrame();
    Vec3 const p{30.0, -20.0, 1000.0};
    Vec3 const c = p + (f.view * 4000.0);
    Vec3 const n{0.0, 0.04, 0.0};
    Vec3 const dx = f.u * 3.0;
    Vec3 const dy = (f.u * 0.5) + (f.v * 2.0);
    double const base = tubeStripeFaceOnPx(n, p, c, dx, dy);
    for (double const k : {-50.0, -1.0, 0.3, 4.0, 200.0}) {
        EXPECT_NEAR(tubeStripeFaceOnPx(n, p, c, dx + (f.view * k), dy), base, 1e-9 * base) << k;
        EXPECT_NEAR(tubeStripeFaceOnPx(n, p, c, dx, dy + (f.view * k)), base, 1e-9 * base) << k;
    }
}

TEST(TubeStripeFaceOnPxTest, ARoundTubeAtADistanceIsTheChordTimesRadiusFocalOverDistance) {
    ViewFrame const f = viewFrame();
    double const r = 25.0;
    double const focal = 640.0;
    double const d = 5000.0;
    Vec3 const p{0.0, 0.0, 0.0};
    Vec3 const c = f.view * d;
    double const mm_per_px = d / focal;
    double const got =
        tubeStripeFaceOnPx(f.view * (1.0 / r), p, c, f.u * mm_per_px, f.v * mm_per_px);
    double const want = k_tube_stripe_face_chord * r * focal / d;
    EXPECT_NEAR(got, want, 1e-12 * want);
    EXPECT_NEAR(got, 2.0 * std::sin(deg(15.0)) * 3.2, 1e-9);
}

TEST(TubeStripeFaceOnPxTest, DoublingNormalLengthOrBothDerivativesHalvesIt) {
    ViewFrame const f = viewFrame();
    Vec3 const p{5.0, 5.0, 5.0};
    Vec3 const c = p + (f.view * 3000.0);
    Vec3 const n{0.01, 0.03, 0.0};
    Vec3 const dx = f.u * 4.0;
    Vec3 const dy = f.v * 6.0;
    double const base = tubeStripeFaceOnPx(n, p, c, dx, dy);
    EXPECT_NEAR(tubeStripeFaceOnPx(n * 2.0, p, c, dx, dy), base / 2.0, 1e-12 * base);
    EXPECT_NEAR(tubeStripeFaceOnPx(n, p, c, dx * 2.0, dy * 2.0), base / 2.0, 1e-12 * base);
}

TEST(TubeStripeFaceOnPxTest, AZeroDerivativeOrNormalIsInfinite) {
    ViewFrame const f = viewFrame();
    Vec3 const p{0.0, 0.0, 0.0};
    Vec3 const c = f.view * 2000.0;
    Vec3 const n{0.04, 0.0, 0.0};
    Vec3 const zero{};
    double const inf = std::numeric_limits<double>::infinity();
    EXPECT_EQ(tubeStripeFaceOnPx(n, p, c, zero, f.v), inf);
    EXPECT_EQ(tubeStripeFaceOnPx(n, p, c, f.u, zero), inf);
    EXPECT_EQ(tubeStripeFaceOnPx(zero, p, c, f.u, f.v), inf);
}

TEST(TubeStripeFaceOnPxTest, ACameraAtThePositionUsesTheDerivativesWhole) {
    Vec3 const p{7.0, 8.0, 9.0};
    Vec3 const n{0.0, 0.0, 0.05};
    Vec3 const dx{3.0, 0.0, 1.0};
    Vec3 const dy{0.0, 2.0, 0.0};
    double const want = k_tube_stripe_face_chord / (length(n) * std::sqrt(length(dx) * length(dy)));
    EXPECT_NEAR(tubeStripeFaceOnPx(n, p, p, dx, dy), want, 1e-12 * want);
}

/// The per-fragment stripe weight `shaders/entity.frag` applies, from the public functions.
double stripeWeight(Vec3 const& n, Vec3 const& p, Vec3 const& c, Vec3 const& dx, Vec3 const& dy) {
    return tubeStripeEdgeWeight(tubeStripeFaceOnPx(n, p, c, dx, dy)) *
           tubeStripeFacingWeight(tubeStripeFacing(n, p, c));
}

TEST(TubeStripeWeightCompositionTest, FacingHidesBelowTheStartAndKeepsTheWidthRuleAboveTheEnd) {
    for (double const px :
         {0.0, 1.0, k_tube_stripe_fade_end_px, 100.0, std::numeric_limits<double>::infinity()}) {
        for (double const f : {0.0, 0.5 * k_tube_stripe_facing_start, k_tube_stripe_facing_start}) {
            EXPECT_EQ(tubeStripeEdgeWeight(px) * tubeStripeFacingWeight(f), 0.0) << px << " " << f;
        }
        for (double const f : {k_tube_stripe_facing_end, 0.95, 1.0}) {
            EXPECT_EQ(tubeStripeEdgeWeight(px) * tubeStripeFacingWeight(f),
                      tubeStripeEdgeWeight(px))
                << px << " " << f;
        }
    }
}

// The screen is 1280x720 with a 90 degree horizontal view: a 640 px focal length.
TEST(TubeStripeWeightCompositionTest, AFaceOnTubeShowsAtFiveMetresAndFadesAtFourteen) {
    double const focal = 640.0;
    double const r = 25.0;
    Vec3 const n{0.0, 0.0, 1.0 / r};
    Vec3 const p{0.0, 0.0, 0.0};
    Vec3 const u{1.0, 0.0, 0.0};
    Vec3 const v{0.0, 1.0, 0.0};
    {
        double const d = 5000.0;
        Vec3 const c{0.0, 0.0, d};
        double const k = d / focal;
        EXPECT_GE(tubeStripeFaceOnPx(n, p, c, u * k, v * k), k_tube_stripe_fade_end_px);
        EXPECT_EQ(stripeWeight(n, p, c, u * k, v * k), 1.0);
    }
    {
        double const d = 14000.0;
        Vec3 const c{0.0, 0.0, d};
        double const k = d / focal;
        EXPECT_LE(tubeStripeFaceOnPx(n, p, c, u * k, v * k), k_tube_stripe_fade_start_px);
        EXPECT_EQ(stripeWeight(n, p, c, u * k, v * k), 0.0);
    }
}

}  // namespace
}  // namespace unbound::render3d
