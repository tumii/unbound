#include "src/unbound/render/suit_mesh.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <numbers>
#include <optional>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

// PLAN-suit-mesh-pipeline test contract: buildLoft, buildFacetedSolid and buildSuitMeshes against
// suit_mesh.hpp's documented relations (closed, outward, unit normals, the envelope of each part's
// primitive, the mirror of the left side). No literal geometry beyond the header's closed forms.
namespace unbound::render3d {
namespace {

using V3 = std::array<double, 3>;

V3 v3(std::array<float, 3> const& a) { return {a[0], a[1], a[2]}; }
V3 add(V3 const& a, V3 const& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
V3 sub(V3 const& a, V3 const& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
V3 scale(V3 const& a, double k) { return {a[0] * k, a[1] * k, a[2] * k}; }
double dot(V3 const& a, V3 const& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
V3 cross(V3 const& a, V3 const& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
double len(V3 const& a) { return std::sqrt(dot(a, a)); }
V3 unit(V3 const& a) { return scale(a, 1.0 / len(a)); }
double dist(V3 const& a, V3 const& b) { return len(sub(a, b)); }

std::size_t triangleCount(EntityMeshData const& m) { return m.indices.size() / 3; }

V3 pos(EntityMeshData const& m, std::uint32_t i) { return v3(m.vertices[i].position); }

// Six times the signed enclosed volume (divergence theorem over the triangles).
double signedVolume6(EntityMeshData const& m) {
    double v = 0.0;
    for (std::size_t t = 0; t < triangleCount(m); ++t) {
        V3 const p0 = pos(m, m.indices[3 * t]);
        V3 const p1 = pos(m, m.indices[3 * t + 1]);
        V3 const p2 = pos(m, m.indices[3 * t + 2]);
        v += dot(p0, cross(p1, p2));
    }
    return v;
}

// Closed by index: every directed edge appears exactly once and its reverse exactly once.
void expectClosedByIndex(EntityMeshData const& m) {
    std::map<std::pair<std::uint32_t, std::uint32_t>, int> edges;
    for (std::size_t t = 0; t < triangleCount(m); ++t) {
        for (int k = 0; k < 3; ++k) {
            ++edges[{m.indices[3 * t + k], m.indices[3 * t + (k + 1) % 3]}];
        }
    }
    for (auto const& [edge, count] : edges) {
        EXPECT_EQ(count, 1) << edge.first << "->" << edge.second;
        auto const reverse = edges.find({edge.second, edge.first});
        EXPECT_TRUE(reverse != edges.end() && reverse->second == 1)
            << edge.first << "->" << edge.second << " has no single reverse";
    }
}

// Closed by geometry (vertices not shared): every directed edge between positions (rounded to
// 1e-3 mm) is matched by its reverse.
void expectClosedByPosition(EntityMeshData const& m) {
    using Key = std::tuple<long long, long long, long long>;
    auto const key = [&](std::uint32_t i) {
        V3 const p = pos(m, i);
        return Key{std::llround(p[0] * 1000.0), std::llround(p[1] * 1000.0),
                   std::llround(p[2] * 1000.0)};
    };
    std::map<std::pair<Key, Key>, int> edges;
    for (std::size_t t = 0; t < triangleCount(m); ++t) {
        for (int k = 0; k < 3; ++k) {
            ++edges[{key(m.indices[3 * t + k]), key(m.indices[3 * t + (k + 1) % 3])}];
        }
    }
    for (auto const& [edge, count] : edges) {
        auto const reverse = edges.find({edge.second, edge.first});
        ASSERT_TRUE(reverse != edges.end()) << "an open edge";
        EXPECT_EQ(reverse->second, count);
    }
}

void expectIndicesValid(EntityMeshData const& m) {
    ASSERT_EQ(m.indices.size() % 3, 0u);
    for (std::uint32_t const i : m.indices) ASSERT_LT(i, m.vertices.size());
}

void expectUnitNormals(EntityMeshData const& m) {
    for (std::size_t i = 0; i < m.vertices.size(); ++i) {
        EXPECT_NEAR(len(v3(m.vertices[i].normal)), 1.0, 1e-5) << "vertex " << i;
    }
}

// Positive volume, and each triangle's geometric normal agrees in sign with its vertex normals.
void expectOutward(EntityMeshData const& m) {
    EXPECT_GT(signedVolume6(m), 0.0);
    for (std::size_t t = 0; t < triangleCount(m); ++t) {
        V3 const p0 = pos(m, m.indices[3 * t]);
        V3 const geometric =
            cross(sub(pos(m, m.indices[3 * t + 1]), p0), sub(pos(m, m.indices[3 * t + 2]), p0));
        for (int k = 0; k < 3; ++k) {
            EXPECT_GT(dot(geometric, v3(m.vertices[m.indices[3 * t + k]].normal)), 0.0)
                << "triangle " << t << " corner " << k;
        }
    }
}

LoftRing circle(V3 const& c, double r) {
    return LoftRing{
        .center = {static_cast<float>(c[0]), static_cast<float>(c[1]), static_cast<float>(c[2])},
        .axis_a = {static_cast<float>(r), 0.0f, 0.0f},
        .axis_b = {0.0f, static_cast<float>(r), 0.0f}};
}

// Rings along +z.
std::vector<LoftRing> straightTube(int rings, double radius) {
    std::vector<LoftRing> out;
    for (int r = 0; r < rings; ++r) out.push_back(circle({0.0, 0.0, 100.0 * r}, radius));
    return out;
}

void expectLoftCounts(EntityMeshData const& m, std::size_t rings, int segments) {
    auto const s = static_cast<std::size_t>(segments);
    EXPECT_EQ(m.vertices.size(), rings * s + 2);
    EXPECT_EQ(triangleCount(m), 2 * s * (rings - 1) + 2 * s);
}

void expectWellFormedLoft(std::vector<LoftRing> const& rings, int segments) {
    EntityMeshData const m = buildLoft(rings, segments, MeshTone::k_secondary);
    expectLoftCounts(m, rings.size(), segments);
    expectIndicesValid(m);
    expectClosedByIndex(m);
    expectUnitNormals(m);
    expectOutward(m);
    for (EntityVertex const& v : m.vertices) {
        EXPECT_EQ(v.tone, static_cast<std::uint32_t>(MeshTone::k_secondary));
    }
}

// --- buildLoft ---

TEST(BuildLoftTest, TwoRingsGiveAClosedOutwardTube) {
    expectWellFormedLoft(straightTube(2, 50.0), 3);
}

TEST(BuildLoftTest, ManyRingsGiveAClosedOutwardTube) {
    expectWellFormedLoft(straightTube(7, 40.0), 16);
}

TEST(BuildLoftTest, ATaperingTubeIsClosedAndOutward) {
    std::vector<LoftRing> rings;
    for (int r = 0; r < 5; ++r) rings.push_back(circle({0.0, 0.0, 80.0 * r}, 60.0 - 10.0 * r));
    expectWellFormedLoft(rings, 12);
}

TEST(BuildLoftTest, AnEllipticalTubeIsClosedAndOutward) {
    std::vector<LoftRing> rings;
    for (int r = 0; r < 4; ++r) {
        rings.push_back(LoftRing{.center = {0.0f, 0.0f, 70.0f * r},
                                 .axis_a = {90.0f, 0.0f, 0.0f},
                                 .axis_b = {0.0f, 30.0f, 0.0f}});
    }
    expectWellFormedLoft(rings, 12);
}

TEST(BuildLoftTest, ReversedRingWindingIsStillOutward) {
    std::vector<LoftRing> rings = straightTube(4, 50.0);
    for (LoftRing& ring : rings) ring.axis_b[1] = -ring.axis_b[1];
    expectWellFormedLoft(rings, 12);
}

TEST(BuildLoftTest, ARingPointIsItsDocumentedVertexAndTheCentresFollow) {
    std::vector<LoftRing> const rings = straightTube(3, 50.0);
    int const segments = 8;
    EntityMeshData const m = buildLoft(rings, segments, MeshTone::k_primary);
    ASSERT_EQ(m.vertices.size(), rings.size() * segments + 2);
    for (std::size_t r = 0; r < rings.size(); ++r) {
        for (int j = 0; j < segments; ++j) {
            double const t = 2.0 * std::numbers::pi * j / segments;
            V3 const expected =
                add(v3(rings[r].center), add(scale(v3(rings[r].axis_a), std::cos(t)),
                                             scale(v3(rings[r].axis_b), std::sin(t))));
            EXPECT_LT(dist(expected, pos(m, static_cast<std::uint32_t>(r * segments + j))), 1e-3)
                << r << " " << j;
        }
    }
    EXPECT_LT(
        dist(v3(rings.front().center), pos(m, static_cast<std::uint32_t>(rings.size() * segments))),
        1e-4);
    EXPECT_LT(dist(v3(rings.back().center),
                   pos(m, static_cast<std::uint32_t>(rings.size() * segments + 1))),
              1e-4);
}

TEST(BuildLoftTest, AStraightCircularTubesInnerRingNormalsAreRadial) {
    std::vector<LoftRing> const rings = straightTube(5, 50.0);
    int const segments = 12;
    EntityMeshData const m = buildLoft(rings, segments, MeshTone::k_primary);
    ASSERT_EQ(m.vertices.size(), rings.size() * segments + 2);
    for (std::size_t r = 1; r + 1 < rings.size(); ++r) {
        for (int j = 0; j < segments; ++j) {
            auto const i = static_cast<std::uint32_t>(r * segments + j);
            V3 const radial = unit(sub(pos(m, i), v3(rings[r].center)));
            V3 const n = v3(m.vertices[i].normal);
            EXPECT_LT(dist(radial, n), 1e-4) << r << " " << j;
        }
    }
}

TEST(BuildLoftTest, TooFewRingsTooFewSegmentsOrAZeroAxisGiveAnEmptyMesh) {
    std::vector<LoftRing> const one = straightTube(1, 50.0);
    EntityMeshData const no_rings = buildLoft(one, 12, MeshTone::k_primary);
    EXPECT_TRUE(no_rings.vertices.empty());
    EXPECT_TRUE(no_rings.indices.empty());

    std::vector<LoftRing> const two = straightTube(2, 50.0);
    EntityMeshData const no_segments = buildLoft(two, 2, MeshTone::k_primary);
    EXPECT_TRUE(no_segments.vertices.empty());
    EXPECT_TRUE(no_segments.indices.empty());

    for (int which = 0; which < 2; ++which) {
        std::vector<LoftRing> zero = straightTube(3, 50.0);
        (which == 0 ? zero[1].axis_a : zero[1].axis_b) = {0.0f, 0.0f, 0.0f};
        EntityMeshData const flat = buildLoft(zero, 12, MeshTone::k_primary);
        EXPECT_TRUE(flat.vertices.empty()) << which;
        EXPECT_TRUE(flat.indices.empty()) << which;
    }
}

// --- buildFacetedSolid ---

using P = std::array<float, 3>;

// An axis-aligned box [lo, hi], six faces counter-clockwise seen from outside, one tone each.
std::vector<FacetedFace> boxFaces(P lo, P hi) {
    P const c000{lo[0], lo[1], lo[2]}, c100{hi[0], lo[1], lo[2]}, c010{lo[0], hi[1], lo[2]},
        c110{hi[0], hi[1], lo[2]}, c001{lo[0], lo[1], hi[2]}, c101{hi[0], lo[1], hi[2]},
        c011{lo[0], hi[1], hi[2]}, c111{hi[0], hi[1], hi[2]};
    return {
        FacetedFace{{c100, c110, c111, c101}, MeshTone::k_primary},    // +x
        FacetedFace{{c000, c001, c011, c010}, MeshTone::k_secondary},  // -x
        FacetedFace{{c010, c011, c111, c110}, MeshTone::k_undersuit},  // +y
        FacetedFace{{c000, c100, c101, c001}, MeshTone::k_emissive},   // -y
        FacetedFace{{c001, c101, c111, c011}, MeshTone::k_primary},    // +z
        FacetedFace{{c000, c010, c110, c100}, MeshTone::k_secondary},  // -z
    };
}

constexpr std::array<V3, 6> k_box_normals = {V3{1, 0, 0},  V3{-1, 0, 0}, V3{0, 1, 0},
                                             V3{0, -1, 0}, V3{0, 0, 1},  V3{0, 0, -1}};

TEST(BuildFacetedSolidTest, EachFaceGivesItsCornersAsVerticesWithItsNormalAndTone) {
    std::vector<FacetedFace> const faces = boxFaces({-10, -20, -30}, {40, 50, 60});
    EntityMeshData const m = buildFacetedSolid(faces);
    ASSERT_EQ(m.vertices.size(), 6u * 4u);
    ASSERT_EQ(triangleCount(m), 6u * 2u);
    for (std::size_t f = 0; f < faces.size(); ++f) {
        for (std::size_t c = 0; c < 4; ++c) {
            EntityVertex const& v = m.vertices[f * 4 + c];
            EXPECT_LT(dist(v3(v.position), v3(faces[f].corners[c])), 1e-6) << f << " " << c;
            EXPECT_LT(dist(v3(v.normal), k_box_normals[f]), 1e-6) << f << " " << c;
            EXPECT_EQ(v.tone, static_cast<std::uint32_t>(faces[f].tone)) << f << " " << c;
        }
        for (std::size_t k = 0; k < 2; ++k) {
            std::size_t const t = f * 2 + k;
            auto const base = static_cast<std::uint32_t>(f * 4);
            EXPECT_EQ(m.indices[3 * t], base);
            EXPECT_EQ(m.indices[3 * t + 1], base + k + 1);
            EXPECT_EQ(m.indices[3 * t + 2], base + k + 2);
        }
    }
}

TEST(BuildFacetedSolidTest, ABoxOfSixFacesIsClosedAndOutward) {
    EntityMeshData const m = buildFacetedSolid(boxFaces({-10, -20, -30}, {40, 50, 60}));
    expectIndicesValid(m);
    expectClosedByPosition(m);
    expectUnitNormals(m);
    expectOutward(m);
}

TEST(BuildFacetedSolidTest, APentagonFansFromItsFirstCorner) {
    std::vector<FacetedFace> faces{FacetedFace{
        {P{0, 0, 0}, P{10, 0, 0}, P{14, 8, 0}, P{5, 14, 0}, P{-4, 8, 0}}, MeshTone::k_emissive}};
    EntityMeshData const m = buildFacetedSolid(faces);
    ASSERT_EQ(m.vertices.size(), 5u);
    ASSERT_EQ(triangleCount(m), 3u);
    for (std::uint32_t k = 1; k <= 3; ++k) {
        EXPECT_EQ(m.indices[3 * (k - 1)], 0u);
        EXPECT_EQ(m.indices[3 * (k - 1) + 1], k);
        EXPECT_EQ(m.indices[3 * (k - 1) + 2], k + 1);
    }
    for (EntityVertex const& v : m.vertices) {
        EXPECT_LT(dist(v3(v.normal), V3{0, 0, 1}), 1e-6);
    }
}

TEST(BuildFacetedSolidTest, AFaceWithFewerThanThreeCornersAddsNothing) {
    std::vector<FacetedFace> const box = boxFaces({0, 0, 0}, {10, 10, 10});
    std::vector<FacetedFace> with_degenerate;
    with_degenerate.push_back(FacetedFace{{P{1, 2, 3}, P{4, 5, 6}}, MeshTone::k_emissive});
    with_degenerate.insert(with_degenerate.end(), box.begin(), box.begin() + 3);
    with_degenerate.push_back(FacetedFace{{}, MeshTone::k_emissive});
    with_degenerate.push_back(FacetedFace{{P{7, 7, 7}}, MeshTone::k_emissive});
    with_degenerate.insert(with_degenerate.end(), box.begin() + 3, box.end());
    EntityMeshData const expected = buildFacetedSolid(box);
    EntityMeshData const actual = buildFacetedSolid(with_degenerate);
    ASSERT_EQ(actual.vertices.size(), expected.vertices.size());
    EXPECT_EQ(actual.indices, expected.indices);
    for (std::size_t i = 0; i < expected.vertices.size(); ++i) {
        EXPECT_EQ(actual.vertices[i].position, expected.vertices[i].position) << i;
        EXPECT_EQ(actual.vertices[i].normal, expected.vertices[i].normal) << i;
        EXPECT_EQ(actual.vertices[i].tone, expected.vertices[i].tone) << i;
    }
}

// --- buildSuitMeshes ---

// Body-frame (right, forward, up) mm of a mesh vertex moved back by the bone's rest joint.
V3 bodyFramePoint(EntityVertex const& v, FrameOffsetMm const& joint) {
    return {v.position[0] + static_cast<double>(joint.right.numerical_value_in(mm)),
            v.position[2] + static_cast<double>(joint.forward.numerical_value_in(mm)),
            v.position[1] + static_cast<double>(joint.up.numerical_value_in(mm))};
}

V3 rfu(FrameOffsetMm const& o) {
    return {static_cast<double>(o.right.numerical_value_in(mm)),
            static_cast<double>(o.forward.numerical_value_in(mm)),
            static_cast<double>(o.up.numerical_value_in(mm))};
}

double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

double distanceToLine(V3 const& p, V3 const& a, V3 const& b) {
    V3 const d = unit(sub(b, a));
    V3 const off = sub(p, a);
    return len(sub(off, scale(d, dot(off, d))));
}

double distanceToSegment(V3 const& p, V3 const& a, V3 const& b) {
    V3 const ab = sub(b, a);
    double const t = std::clamp(dot(sub(p, a), ab) / dot(ab, ab), 0.0, 1.0);
    return dist(p, add(a, scale(ab, t)));
}

// How far `p` (body frame) lies outside `part`'s primitive solid (<= 0 inside); a capsule's
// start is moved `overshoot` back against its segment direction.
double outside(BodyPart const& part, V3 const& p, double overshoot = 0.0) {
    V3 a = rfu(part.a);
    if (part.shape == BodyPartShape::k_capsule && overshoot > 0.0) {
        a = sub(a, scale(unit(sub(rfu(part.b), a)), overshoot));
    }
    double const r = mmOf(part.radius);
    switch (part.shape) {
        case BodyPartShape::k_sphere:
            return dist(p, a) - r;
        case BodyPartShape::k_capsule:
            return distanceToSegment(p, a, rfu(part.b)) - r;
        case BodyPartShape::k_cylinder: {
            V3 const b = rfu(part.b);
            double const l = dist(a, b);
            double const t = dot(sub(p, a), unit(sub(b, a)));
            return std::max({distanceToLine(p, a, b) - r, -t, t - l});
        }
        case BodyPartShape::k_box: {
            V3 const h = rfu(part.half_extents);
            V3 const d = sub(p, a);
            double half_right = h[0];
            if (mmOf(part.taper_bottom_half_right) > 0.0) {
                double const above_bottom = std::clamp((d[2] + h[2]) / (2.0 * h[2]), 0.0, 1.0);
                double const bottom = mmOf(part.taper_bottom_half_right);
                half_right = bottom + (h[0] - bottom) * above_bottom;
            }
            return std::max(
                {std::abs(d[0]) - half_right, std::abs(d[1]) - h[1], std::abs(d[2]) - h[2]});
        }
    }
    return 0.0;
}

bool isJointSphere(BodyPartKind k) {
    return k == BodyPartKind::k_shoulder_joint || k == BodyPartKind::k_elbow_joint ||
           k == BodyPartKind::k_wrist_joint || k == BodyPartKind::k_hip_joint ||
           k == BodyPartKind::k_knee_joint;
}

bool isLimbSegment(BodyPartKind k) {
    return k == BodyPartKind::k_upper_arm || k == BodyPartKind::k_forearm ||
           k == BodyPartKind::k_thigh || k == BodyPartKind::k_shin;
}

bool isFaceted(BodyPartKind k) {
    return k == BodyPartKind::k_visor || k == BodyPartKind::k_backpack;
}

bool startsWithLoft(BodyPartKind k) {
    return !isFaceted(k) && k != BodyPartKind::k_head && k != BodyPartKind::k_foot;
}

constexpr auto k_ring_points = static_cast<std::size_t>(k_loft_rings * k_loft_segments);
constexpr double k_tol = 1e-2;  // mm: float rounding of positions of a few hundred mm
constexpr std::size_t k_loft_triangles =
    2 * static_cast<std::size_t>(k_loft_segments) * static_cast<std::size_t>(k_loft_rings - 1) +
    2 * static_cast<std::size_t>(k_loft_segments);

// The leading loft of a mesh that starts with one (its vertices and triangles).
EntityMeshData loftPrefix(EntityMeshData const& m) {
    EntityMeshData out;
    out.vertices.assign(m.vertices.begin(),
                        m.vertices.begin() + static_cast<std::ptrdiff_t>(k_ring_points + 2));
    out.indices.assign(m.indices.begin(),
                       m.indices.begin() + static_cast<std::ptrdiff_t>(3 * k_loft_triangles));
    return out;
}

// The body-frame points of loft ring `r` of `m`, and its two cap centres.
std::vector<V3> ringPoints(EntityMeshData const& m, FrameOffsetMm const& joint, std::size_t r) {
    std::vector<V3> out;
    for (std::size_t j = 0; j < static_cast<std::size_t>(k_loft_segments); ++j) {
        out.push_back(bodyFramePoint(m.vertices[r * k_loft_segments + j], joint));
    }
    return out;
}

V3 mean(std::vector<V3> const& ps) {
    V3 c{0, 0, 0};
    for (V3 const& p : ps) c = add(c, p);
    return scale(c, 1.0 / static_cast<double>(ps.size()));
}

class BuildSuitMeshesTest : public ::testing::TestWithParam<suit::SuitType> {
   protected:
    void SetUp() override { m_meshes = buildSuitMeshes(GetParam()); }
    std::span<BodyPart const> body() const { return suitBody(GetParam()); }
    FrameOffsetMm jointOf(BodyPart const& part) const {
        return suitSkeleton(GetParam())
            .joint[static_cast<std::size_t>(bodyPartBones(part.kind, part.side).bone)];
    }
    std::array<EntityMeshData, k_body_part_max> m_meshes;
};

INSTANTIATE_TEST_SUITE_P(EverySuit, BuildSuitMeshesTest,
                         ::testing::Values(suit::SuitType::k_light, suit::SuitType::k_medium,
                                           suit::SuitType::k_heavy));

TEST_P(BuildSuitMeshesTest, EveryPartIsANonEmptyOutwardMeshWithinTheVertexMaximum) {
    ASSERT_EQ(body().size(), k_body_part_max);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        EntityMeshData const& m = m_meshes[i];
        ASSERT_FALSE(m.vertices.empty());
        ASSERT_FALSE(m.indices.empty());
        EXPECT_LE(m.vertices.size(), k_suit_mesh_vertex_max);
        expectIndicesValid(m);
        expectUnitNormals(m);
        expectOutward(m);
        for (EntityVertex const& v : m.vertices) {
            EXPECT_LE(v.tone, static_cast<std::uint32_t>(MeshTone::k_emissive));
        }
    }
}

TEST_P(BuildSuitMeshesTest, EveryVertexLiesWithinItsPartsPrimitive) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        FrameOffsetMm const joint = jointOf(part);
        for (EntityVertex const& v : m_meshes[i].vertices) {
            EXPECT_LE(
                outside(part, bodyFramePoint(v, joint), armorOvershoot(GetParam(), part.kind)),
                k_suit_mesh_envelope_tolerance_mm)
                << "part " << i;
        }
    }
}

void expectHardEdged(EntityMeshData const& m) {
    for (std::size_t t = 0; t < triangleCount(m); ++t) {
        V3 const p0 = pos(m, m.indices[3 * t]);
        V3 const face = unit(
            cross(sub(pos(m, m.indices[3 * t + 1]), p0), sub(pos(m, m.indices[3 * t + 2]), p0)));
        for (int k = 0; k < 3; ++k) {
            EXPECT_LT(dist(face, v3(m.vertices[m.indices[3 * t + k]].normal)), 1e-3)
                << "triangle " << t;
        }
    }
}

std::size_t toneCount(EntityMeshData const& m, MeshTone tone) {
    return static_cast<std::size_t>(std::count_if(
        m.vertices.begin(), m.vertices.end(),
        [tone](EntityVertex const& v) { return v.tone == static_cast<std::uint32_t>(tone); }));
}

// Connected components of the triangles, joined where they share a position (1e-3 mm).
std::size_t componentCount(EntityMeshData const& m) {
    using Key = std::tuple<long long, long long, long long>;
    std::map<Key, std::size_t> ids;
    std::vector<std::size_t> parent;
    auto const find = [&parent](std::size_t x) {
        while (parent[x] != x) x = parent[x] = parent[parent[x]];
        return x;
    };
    auto const id = [&](std::uint32_t i) {
        V3 const p = pos(m, i);
        Key const k{std::llround(p[0] * 1000.0), std::llround(p[1] * 1000.0),
                    std::llround(p[2] * 1000.0)};
        auto const [it, inserted] = ids.emplace(k, parent.size());
        if (inserted) parent.push_back(parent.size());
        return it->second;
    };
    for (std::size_t t = 0; t < triangleCount(m); ++t) {
        std::size_t const a = find(id(m.indices[3 * t]));
        parent[find(id(m.indices[3 * t + 1]))] = a;
        parent[find(id(m.indices[3 * t + 2]))] = a;
    }
    std::size_t roots = 0;
    for (std::size_t x = 0; x < parent.size(); ++x) roots += find(x) == x ? 1 : 0;
    return roots;
}

TEST_P(BuildSuitMeshesTest, TheHelmetOpticsAndPackAreHardEdgedInTheirTones) {
    ArmorLayout const layout = armorLayout(GetParam());
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        SCOPED_TRACE(i);
        EntityMeshData const& m = m_meshes[i];
        if (part.kind == BodyPartKind::k_visor) {
            expectHardEdged(m);
            expectClosedByPosition(m);
            EXPECT_EQ(toneCount(m, MeshTone::k_emissive), m.vertices.size());
            EXPECT_EQ(componentCount(m), layout.helmet_optics);
        } else if (part.kind == BodyPartKind::k_head) {
            expectHardEdged(m);
            EXPECT_EQ(toneCount(m, MeshTone::k_primary), m.vertices.size());
            EXPECT_EQ(componentCount(m), 4u + layout.helmet_crest_plates);
        } else if (part.kind == BodyPartKind::k_backpack) {
            expectHardEdged(m);
            EXPECT_GT(toneCount(m, MeshTone::k_primary), 0u);
            EXPECT_GT(toneCount(m, MeshTone::k_emissive), 0u);
        }
    }
}

TEST_P(BuildSuitMeshesTest, EveryLoftedPartStartsWithAClosedUndersuitLoft) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (!startsWithLoft(body()[i].kind)) continue;
        SCOPED_TRACE(i);
        ASSERT_GE(m_meshes[i].vertices.size(), k_ring_points + 2);
        EntityMeshData const m = loftPrefix(m_meshes[i]);
        expectClosedByIndex(m);
        for (EntityVertex const& v : m.vertices) {
            EXPECT_EQ(v.tone, static_cast<std::uint32_t>(MeshTone::k_undersuit));
        }
    }
}

TEST_P(BuildSuitMeshesTest, ALimbSegmentCarriesItsArmour) {
    ArmorLayout const layout = armorLayout(GetParam());
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (!isLimbSegment(part.kind)) continue;
        SCOPED_TRACE(i);
        EntityMeshData const& m = m_meshes[i];
        std::size_t const armour = m.vertices.size() - (k_ring_points + 2);
        switch (part.kind) {
            case BodyPartKind::k_upper_arm:
            case BodyPartKind::k_forearm:
                EXPECT_GT(armour, 0u);
                EXPECT_EQ(toneCount(m, MeshTone::k_primary), armour);
                break;
            case BodyPartKind::k_thigh:
                EXPECT_EQ(toneCount(m, MeshTone::k_primary),
                          36u * layout.thigh.rows * layout.thigh.plates);
                break;
            default:
                EXPECT_EQ(toneCount(m, MeshTone::k_emissive), 12u * (layout.shin_chevrons - 1u));
                EXPECT_GE(armour, 72u * layout.shin_chevrons);
                break;
        }
    }
}

TEST_P(BuildSuitMeshesTest, JointSphereRingPointsLieOnTheDrawnSphere) {
    std::size_t const pauldron = armorLayout(GetParam()).shoulder_chevrons;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (!isJointSphere(part.kind)) continue;
        SCOPED_TRACE(i);
        bool const armoured = pauldron > 0 && part.kind == BodyPartKind::k_shoulder_joint;
        EntityMeshData const& m = m_meshes[i];
        ASSERT_EQ(m.vertices.size(), k_ring_points + 2 + (armoured ? 72u * pauldron : 0u));
        FrameOffsetMm const joint = jointOf(part);
        double const r = mmOf(part.radius);
        double const first = dist(bodyFramePoint(m.vertices[0], joint), rfu(part.a));
        EXPECT_LE(first, k_joint_draw_share * r + k_tol);
        for (std::size_t j = 0; j < k_ring_points; ++j) {
            double const d = dist(bodyFramePoint(m.vertices[j], joint), rfu(part.a));
            EXPECT_NEAR(d, first, k_tol) << j;
        }
        EXPECT_EQ(toneCount(m, MeshTone::k_undersuit), k_ring_points + 2);
        for (std::size_t j = k_ring_points + 2; j < m.vertices.size(); ++j) {
            EXPECT_LE(dist(bodyFramePoint(m.vertices[j], joint), rfu(part.a)), r + k_tol) << j;
        }
    }
}

TEST_P(BuildSuitMeshesTest, LimbSegmentRingsAreCirclesAboutTheSegmentTaperingFromAToB) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (!isLimbSegment(part.kind)) continue;
        SCOPED_TRACE(i);
        EntityMeshData const& m = m_meshes[i];
        ASSERT_GE(m.vertices.size(), k_ring_points + 2);
        FrameOffsetMm const joint = jointOf(part);
        V3 const a = rfu(part.a);
        V3 const b = rfu(part.b);
        double const r = mmOf(part.radius);
        V3 const first_cap = bodyFramePoint(m.vertices[k_ring_points], joint);
        V3 const last_cap = bodyFramePoint(m.vertices[k_ring_points + 1], joint);
        bool const forward = dist(first_cap, a) < dist(first_cap, b);
        EXPECT_LT(dist(forward ? first_cap : last_cap, a), k_tol);
        EXPECT_LT(dist(forward ? last_cap : first_cap, b), k_tol);
        std::optional<double> radius_at_a;
        std::optional<double> radius_at_b;
        for (std::size_t ring = 0; ring < static_cast<std::size_t>(k_loft_rings); ++ring) {
            std::vector<V3> const pts = ringPoints(m, joint, ring);
            V3 const c = mean(pts);
            double const rr = dist(pts[0], c);
            EXPECT_LT(distanceToLine(c, a, b), k_tol) << ring;
            for (V3 const& p : pts) {
                EXPECT_NEAR(dist(p, c), rr, k_tol) << ring;
                EXPECT_NEAR(dot(sub(p, c), unit(sub(b, a))), 0.0, k_tol) << ring;
                EXPECT_LE(distanceToLine(p, a, b), r + k_tol) << ring;
            }
            if (dist(c, a) < k_tol) radius_at_a = rr;
            if (dist(c, b) < k_tol) radius_at_b = rr;
        }
        ASSERT_TRUE(radius_at_a.has_value());
        ASSERT_TRUE(radius_at_b.has_value());
        EXPECT_GT(*radius_at_a, 0.0);
        EXPECT_LE(*radius_at_a, r + k_tol);
        EXPECT_GT(*radius_at_b, 0.0);
        EXPECT_LE(*radius_at_b, r * k_limb_taper + k_tol);
    }
}

TEST_P(BuildSuitMeshesTest, TheNeckIsAStraightCircularLoftOfItsRadiusFromAToB) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_neck) continue;
        EntityMeshData const& m = m_meshes[i];
        ASSERT_EQ(m.vertices.size(), k_ring_points + 2);
        EXPECT_EQ(toneCount(m, MeshTone::k_undersuit), m.vertices.size());
        double const radius = mmOf(part.radius);
        FrameOffsetMm const joint = jointOf(part);
        V3 const a = rfu(part.a);
        V3 const b = rfu(part.b);
        for (std::size_t j = 0; j < k_ring_points; ++j) {
            EXPECT_NEAR(distanceToLine(bodyFramePoint(m.vertices[j], joint), a, b), radius, k_tol)
                << j;
        }
        V3 const c0 = bodyFramePoint(m.vertices[k_ring_points], joint);
        V3 const c1 = bodyFramePoint(m.vertices[k_ring_points + 1], joint);
        EXPECT_LT(std::min(dist(c0, a) + dist(c1, b), dist(c0, b) + dist(c1, a)), 2 * k_tol);
        return;
    }
    ADD_FAILURE() << "no neck";
}

TEST_P(BuildSuitMeshesTest, TheFootRunsRearToFrontWithEveryRingsLowestPointOnTheSole) {
    int feet = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_foot) continue;
        ++feet;
        SCOPED_TRACE(i);
        EntityMeshData const& m = m_meshes[i];
        FrameOffsetMm const joint = jointOf(part);
        V3 const a = rfu(part.a);
        V3 const h = rfu(part.half_extents);
        double const sole = a[2] - h[2];
        EXPECT_EQ(toneCount(m, MeshTone::k_primary), m.vertices.size());
        expectHardEdged(m);
        expectClosedByPosition(m);
        double lowest = 1e9;
        for (EntityVertex const& v : m.vertices) {
            lowest = std::min(lowest, bodyFramePoint(v, joint)[2]);
        }
        EXPECT_NEAR(lowest, sole, k_suit_mesh_envelope_tolerance_mm);
    }
    EXPECT_EQ(feet, 2);
}

TEST_P(BuildSuitMeshesTest, ALeftPartIsItsRightTwinMirroredInX) {
    int pairs = 0;
    for (std::size_t l = 0; l < k_body_part_max; ++l) {
        if (body()[l].side != BodySide::k_left) continue;
        for (std::size_t r = 0; r < k_body_part_max; ++r) {
            if (body()[r].side != BodySide::k_right || body()[r].kind != body()[l].kind) continue;
            ++pairs;
            SCOPED_TRACE(l);
            EntityMeshData const& left = m_meshes[l];
            EntityMeshData const& right = m_meshes[r];
            ASSERT_EQ(left.vertices.size(), right.vertices.size());
            ASSERT_EQ(left.indices.size(), right.indices.size());
            for (std::size_t i = 0; i < left.vertices.size(); ++i) {
                EntityVertex const& lv = left.vertices[i];
                EntityVertex const& rv = right.vertices[i];
                EXPECT_FLOAT_EQ(lv.position[0], -rv.position[0]);
                EXPECT_FLOAT_EQ(lv.position[1], rv.position[1]);
                EXPECT_FLOAT_EQ(lv.position[2], rv.position[2]);
                EXPECT_FLOAT_EQ(lv.normal[0], -rv.normal[0]);
                EXPECT_FLOAT_EQ(lv.normal[1], rv.normal[1]);
                EXPECT_FLOAT_EQ(lv.normal[2], rv.normal[2]);
                EXPECT_EQ(lv.tone, rv.tone);
            }
            for (std::size_t t = 0; t < triangleCount(left); ++t) {
                EXPECT_EQ(left.indices[3 * t], right.indices[3 * t]);
                EXPECT_EQ(left.indices[3 * t + 1], right.indices[3 * t + 2]);
                EXPECT_EQ(left.indices[3 * t + 2], right.indices[3 * t + 1]);
            }
        }
    }
    EXPECT_EQ(pairs, static_cast<int>(k_body_side_part_count));
}

TEST_P(BuildSuitMeshesTest, TheChestsLowestRingIsTheAbdomensHighestRing) {
    auto const rings_of = [&](BodyPartKind kind) {
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (body()[i].kind != kind) continue;
            std::vector<std::vector<V3>> rings;
            for (std::size_t r = 0; r < static_cast<std::size_t>(k_loft_rings); ++r) {
                rings.push_back(ringPoints(m_meshes[i], jointOf(body()[i]), r));
            }
            return rings;
        }
        return std::vector<std::vector<V3>>{};
    };
    std::vector<std::vector<V3>> const chest = rings_of(BodyPartKind::k_chest);
    std::vector<std::vector<V3>> const abdomen = rings_of(BodyPartKind::k_abdomen);
    ASSERT_FALSE(chest.empty());
    ASSERT_FALSE(abdomen.empty());
    auto const lowest =
        *std::min_element(chest.begin(), chest.end(),
                          [](auto const& x, auto const& y) { return mean(x)[2] < mean(y)[2]; });
    auto const highest =
        *std::max_element(abdomen.begin(), abdomen.end(),
                          [](auto const& x, auto const& y) { return mean(x)[2] < mean(y)[2]; });
    for (std::size_t j = 0; j < lowest.size(); ++j) {
        EXPECT_LT(dist(lowest[j], highest[j]), k_tol) << j;
    }
}

TEST_P(BuildSuitMeshesTest, TwoCallsGiveIdenticalMeshes) {
    std::array<EntityMeshData, k_body_part_max> const again = buildSuitMeshes(GetParam());
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        ASSERT_EQ(again[i].vertices.size(), m_meshes[i].vertices.size()) << i;
        EXPECT_EQ(again[i].indices, m_meshes[i].indices) << i;
        for (std::size_t v = 0; v < again[i].vertices.size(); ++v) {
            EXPECT_EQ(again[i].vertices[v].position, m_meshes[i].vertices[v].position);
            EXPECT_EQ(again[i].vertices[v].normal, m_meshes[i].vertices[v].normal);
            EXPECT_EQ(again[i].vertices[v].tone, m_meshes[i].vertices[v].tone);
        }
    }
}

// --- PLAN-deep-plates: the armour generators ---

EntityMeshData emptyMesh() { return {}; }

void expectEmpty(EntityMeshData const& m) {
    EXPECT_TRUE(m.vertices.empty());
    EXPECT_TRUE(m.indices.empty());
}

// Vertices [v0, v0 + vn) and triangles [t0, t0 + tn) of `m` as their own mesh (indices rebased).
EntityMeshData slice(EntityMeshData const& m, std::size_t v0, std::size_t vn, std::size_t t0,
                     std::size_t tn) {
    EntityMeshData out;
    out.vertices.assign(m.vertices.begin() + static_cast<std::ptrdiff_t>(v0),
                        m.vertices.begin() + static_cast<std::ptrdiff_t>(v0 + vn));
    for (std::size_t k = 3 * t0; k < 3 * (t0 + tn); ++k) {
        EXPECT_GE(m.indices[k], v0);
        EXPECT_LT(m.indices[k], v0 + vn);
        out.indices.push_back(static_cast<std::uint32_t>(m.indices[k] - v0));
    }
    return out;
}

void expectAllTone(EntityMeshData const& m, MeshTone tone) {
    for (EntityVertex const& v : m.vertices) EXPECT_EQ(v.tone, static_cast<std::uint32_t>(tone));
}

// --- buildFacetedLoft ---

TEST(BuildFacetedLoftTest, CountsFollowTheLoftsTriangles) {
    for (auto const [rings, segments] : {std::pair{2, 3}, std::pair{4, 8}, std::pair{6, 12}}) {
        SCOPED_TRACE(rings);
        std::vector<LoftRing> const tube = straightTube(rings, 40.0);
        EntityMeshData const m = buildFacetedLoft(tube, segments, MeshTone::k_primary);
        auto const s = static_cast<std::size_t>(segments);
        std::size_t const triangles = 2 * s * (tube.size() - 1) + 2 * s;
        EXPECT_EQ(triangleCount(m), triangles);
        EXPECT_EQ(m.vertices.size(), 3 * triangles);
    }
}

TEST(BuildFacetedLoftTest, TrianglesAreTheLoftsInOrderWithFlatNormals) {
    std::vector<LoftRing> rings;
    for (int r = 0; r < 4; ++r) rings.push_back(circle({0.0, 0.0, 60.0 * r}, 50.0 - 8.0 * r));
    EntityMeshData const smooth = buildLoft(rings, 10, MeshTone::k_emissive);
    EntityMeshData const flat = buildFacetedLoft(rings, 10, MeshTone::k_emissive);
    ASSERT_EQ(triangleCount(flat), triangleCount(smooth));
    for (std::size_t k = 0; k < smooth.indices.size(); ++k) {
        EXPECT_LT(dist(pos(flat, flat.indices[k]), pos(smooth, smooth.indices[k])), 1e-4) << k;
    }
    expectIndicesValid(flat);
    expectHardEdged(flat);
    expectUnitNormals(flat);
    expectAllTone(flat, MeshTone::k_emissive);
}

TEST(BuildFacetedLoftTest, IsClosedAndOutwardForEitherRingWinding) {
    for (bool const reversed : {false, true}) {
        SCOPED_TRACE(reversed);
        std::vector<LoftRing> rings = straightTube(5, 45.0);
        if (reversed) {
            for (LoftRing& ring : rings) ring.axis_b[1] = -ring.axis_b[1];
        }
        EntityMeshData const m = buildFacetedLoft(rings, 8, MeshTone::k_primary);
        expectClosedByPosition(m);
        expectOutward(m);
    }
}

TEST(BuildFacetedLoftTest, IsEmptyExactlyWhenTheLoftIs) {
    expectEmpty(buildFacetedLoft(straightTube(1, 50.0), 12, MeshTone::k_primary));
    expectEmpty(buildFacetedLoft(straightTube(2, 50.0), 2, MeshTone::k_primary));
    std::vector<LoftRing> zero = straightTube(3, 50.0);
    zero[1].axis_a = {0.0f, 0.0f, 0.0f};
    expectEmpty(buildFacetedLoft(zero, 12, MeshTone::k_primary));
    EXPECT_FALSE(buildFacetedLoft(straightTube(2, 50.0), 3, MeshTone::k_primary).vertices.empty());
}

// --- buildPlateBand ---

// A band along +z from the origin, `side` +x (so `cross(u, side)` is +y).
PlateBandShape zBand(int rows, int plates, float arc, float overlap) {
    return PlateBandShape{.start = {0.0f, 0.0f, 0.0f},
                          .end = {0.0f, 0.0f, 300.0f},
                          .side = {1.0f, 0.0f, 0.0f},
                          .radius = 50.0f,
                          .rows = rows,
                          .plates = plates,
                          .arc = arc,
                          .overlap = overlap,
                          .thickness = 5.0f,
                          .tone = MeshTone::k_secondary};
}

constexpr std::size_t k_plate_vertices = 36;
constexpr std::size_t k_plate_triangles = 20;

double radialOf(V3 const& p) { return std::hypot(p[0], p[1]); }

// The angle of a plate's centre about +z from +x toward +y.
double plateAngle(EntityMeshData const& plate) {
    V3 c{0, 0, 0};
    for (EntityVertex const& v : plate.vertices) c = add(c, v3(v.position));
    return std::atan2(c[1], c[0]);
}

double wrapAngle(double a) { return std::remainder(a, 2.0 * std::numbers::pi); }

void expectWellFormedBand(PlateBandShape const& band) {
    EntityMeshData const m = buildPlateBand(band);
    auto const n = static_cast<std::size_t>(band.rows * band.plates);
    ASSERT_EQ(m.vertices.size(), k_plate_vertices * n);
    ASSERT_EQ(triangleCount(m), k_plate_triangles * n);
    expectIndicesValid(m);
    expectUnitNormals(m);
    expectAllTone(m, band.tone);
    double const length = dist(v3(band.start), v3(band.end));
    for (EntityVertex const& v : m.vertices) {
        V3 const p = v3(v.position);
        EXPECT_LE(radialOf(p), band.radius + 1e-3);
        EXPECT_GE(p[2], -1e-3);
        EXPECT_LE(p[2], length + 1e-3);
    }
    double const half_arc = std::numbers::pi * band.arc;
    for (std::size_t k = 0; k < n; ++k) {
        SCOPED_TRACE(k);
        EntityMeshData const plate = slice(m, k_plate_vertices * k, k_plate_vertices,
                                           k_plate_triangles * k, k_plate_triangles);
        expectClosedByPosition(plate);
        expectOutward(plate);
        if (band.arc < 1.0f) EXPECT_LE(std::abs(plateAngle(plate)), half_arc + 1e-4);
    }
}

TEST(BuildPlateBandTest, ManyRowsAllAroundAreClosedOutwardPlatesInsideTheEnvelope) {
    expectWellFormedBand(zBand(3, 6, 1.0f, 0.4f));
}

TEST(BuildPlateBandTest, OneRowOfThreePlatesWithoutOverlap) {
    expectWellFormedBand(zBand(1, 3, 1.0f, 0.0f));
}

TEST(BuildPlateBandTest, APartialArcKeepsEveryPlateWithinHalfTheArcOfTheSide) {
    expectWellFormedBand(zBand(2, 5, 0.6f, 0.4f));
    expectWellFormedBand(zBand(3, 3, 0.25f, 0.0f));
}

TEST(BuildPlateBandTest, ATiltedSegmentKeepsItsPlatesWithinTheRadiusAndEndPlanes) {
    PlateBandShape band = zBand(2, 4, 0.8f, 0.3f);
    band.start = {10.0f, 20.0f, 30.0f};
    band.end = {10.0f + 120.0f, 20.0f - 160.0f, 30.0f};  // length 200 along (0.6, -0.8, 0)
    band.side = {0.0f, 0.0f, 1.0f};
    EntityMeshData const m = buildPlateBand(band);
    ASSERT_EQ(m.vertices.size(), k_plate_vertices * 8);
    V3 const a = v3(band.start);
    V3 const b = v3(band.end);
    for (EntityVertex const& v : m.vertices) {
        V3 const p = v3(v.position);
        EXPECT_LE(distanceToLine(p, a, b), band.radius + 1e-3);
        double const along = dot(sub(p, a), unit(sub(b, a)));
        EXPECT_GE(along, -1e-3);
        EXPECT_LE(along, dist(a, b) + 1e-3);
    }
}

// The outermost radial distance of the row's vertices at its near (min) or far (max) end.
double rowEdgeRadius(EntityMeshData const& m, int row, int plates, bool far) {
    std::size_t const v0 = k_plate_vertices * static_cast<std::size_t>(row * plates);
    std::size_t const vn = k_plate_vertices * static_cast<std::size_t>(plates);
    double end = far ? -1e9 : 1e9;
    for (std::size_t i = v0; i < v0 + vn; ++i) {
        double const z = m.vertices[i].position[2];
        end = far ? std::max(end, z) : std::min(end, z);
    }
    double r = 0.0;
    for (std::size_t i = v0; i < v0 + vn; ++i) {
        if (std::abs(m.vertices[i].position[2] - end) < 1e-3) {
            r = std::max(r, radialOf(v3(m.vertices[i].position)));
        }
    }
    return r;
}

TEST(BuildPlateBandTest, EachRowsNearEdgeLiesUnderTheFarEdgeOfTheRowBefore) {
    for (float const overlap : {0.0f, 0.4f}) {
        SCOPED_TRACE(overlap);
        PlateBandShape const band = zBand(3, 6, 1.0f, overlap);
        EntityMeshData const m = buildPlateBand(band);
        ASSERT_EQ(m.vertices.size(), k_plate_vertices * 18);
        for (int row = 1; row < band.rows; ++row) {
            EXPECT_LT(rowEdgeRadius(m, row, band.plates, false),
                      rowEdgeRadius(m, row - 1, band.plates, true))
                << row;
        }
    }
}

TEST(BuildPlateBandTest, OddRowsAreStaggeredByHalfAStep) {
    for (float const arc : {1.0f, 0.6f}) {
        SCOPED_TRACE(arc);
        PlateBandShape const band = zBand(3, 5, arc, 0.2f);
        EntityMeshData const m = buildPlateBand(band);
        ASSERT_EQ(m.vertices.size(), k_plate_vertices * 15);
        double const step = 2.0 * std::numbers::pi * arc / band.plates;
        auto const angle = [&](int row, int j) {
            auto const k = static_cast<std::size_t>(row * band.plates + j);
            return plateAngle(slice(m, k_plate_vertices * k, k_plate_vertices,
                                    k_plate_triangles * k, k_plate_triangles));
        };
        for (int j = 0; j < band.plates; ++j) {
            EXPECT_NEAR(wrapAngle(angle(1, j) - angle(0, j)), step / 2.0, 1e-3) << j;
            EXPECT_NEAR(wrapAngle(angle(2, j) - angle(0, j)), 0.0, 1e-3) << j;
            if (j > 0) EXPECT_NEAR(wrapAngle(angle(0, j) - angle(0, j - 1)), step, 1e-3) << j;
        }
    }
}

TEST(BuildPlateBandTest, ANonPositiveCountRadiusOrThicknessOrADegenerateSegmentIsEmpty) {
    PlateBandShape band = zBand(2, 4, 1.0f, 0.2f);
    band.rows = 0;
    expectEmpty(buildPlateBand(band));
    band = zBand(2, 2, 1.0f, 0.2f);
    expectEmpty(buildPlateBand(band));
    band = zBand(2, 4, 1.0f, 0.2f);
    band.radius = 0.0f;
    expectEmpty(buildPlateBand(band));
    band = zBand(2, 4, 1.0f, 0.2f);
    band.thickness = 0.0f;
    expectEmpty(buildPlateBand(band));
    band = zBand(2, 4, 1.0f, 0.2f);
    band.end = band.start;
    expectEmpty(buildPlateBand(band));
}

// --- buildChevron ---

ChevronShape testChevron(float drop) {
    return ChevronShape{.half = {100.0f, 150.0f, 60.0f},
                        .top_y = 100.0f,
                        .drop = drop,
                        .height = 20.0f,
                        .thickness = 6.0f,
                        .tone = MeshTone::k_emissive,
                        .lip_tone = MeshTone::k_emissive};
}

constexpr std::size_t k_wing_vertices = 36;
constexpr std::size_t k_wing_triangles = 12;

void expectWellFormedChevron(ChevronShape const& c) {
    EntityMeshData const m = buildChevron(c);
    ASSERT_EQ(m.vertices.size(), 2 * k_wing_vertices);
    ASSERT_EQ(triangleCount(m), 2 * k_wing_triangles);
    expectIndicesValid(m);
    expectUnitNormals(m);
    expectAllTone(m, c.tone);
    for (std::size_t w = 0; w < 2; ++w) {
        SCOPED_TRACE(w);
        EntityMeshData const wing =
            slice(m, k_wing_vertices * w, k_wing_vertices, k_wing_triangles * w, k_wing_triangles);
        expectClosedByPosition(wing);
        expectOutward(wing);
        expectHardEdged(wing);
    }
    for (EntityVertex const& v : m.vertices) {
        for (int k = 0; k < 3; ++k) EXPECT_LE(std::abs(v.position[k]), c.half[k] + 1e-3) << k;
    }
    // The right wing first; the left the right mirrored in x.
    for (std::size_t i = 0; i < k_wing_vertices; ++i) {
        EXPECT_GE(m.vertices[i].position[0], -1e-3);
        V3 const p = v3(m.vertices[i].position);
        V3 const n = v3(m.vertices[i].normal);
        bool found = false;
        for (std::size_t j = k_wing_vertices; j < 2 * k_wing_vertices && !found; ++j) {
            found = dist(v3(m.vertices[j].position), V3{-p[0], p[1], p[2]}) < 1e-4 &&
                    dist(v3(m.vertices[j].normal), V3{-n[0], n[1], n[2]}) < 1e-4;
        }
        EXPECT_TRUE(found) << "right vertex " << i << " has no mirror";
    }
}

TEST(BuildChevronTest, TwoMirroredClosedOutwardWingsInsideTheBox) {
    expectWellFormedChevron(testChevron(30.0f));
}

TEST(BuildChevronTest, AFlatChevronWithoutDropIsWellFormed) {
    expectWellFormedChevron(testChevron(0.0f));
}

// The highest y of the right wing's vertices at x == `x`.
double topAt(EntityMeshData const& m, double x) {
    double top = -1e9;
    for (std::size_t i = 0; i < k_wing_vertices; ++i) {
        if (std::abs(m.vertices[i].position[0] - x) < 1e-3) {
            top = std::max(top, static_cast<double>(m.vertices[i].position[1]));
        }
    }
    return top;
}

TEST(BuildChevronTest, ThePointIsLowerThanTheEndsByTheDrop) {
    for (float const drop : {0.0f, 30.0f}) {
        SCOPED_TRACE(drop);
        ChevronShape const c = testChevron(drop);
        EntityMeshData const m = buildChevron(c);
        ASSERT_EQ(m.vertices.size(), 2 * k_wing_vertices);
        double end_x = 0.0;
        for (std::size_t i = 0; i < k_wing_vertices; ++i) {
            end_x = std::max(end_x, static_cast<double>(m.vertices[i].position[0]));
        }
        EXPECT_NEAR(topAt(m, end_x) - topAt(m, 0.0), drop, 1e-3);
        EXPECT_NEAR(topAt(m, end_x), c.top_y, 1e-3);
    }
}

TEST(BuildChevronTest, TheUpperEdgeIsFurtherInThanTheLower) {
    ChevronShape const c = testChevron(30.0f);
    EntityMeshData const m = buildChevron(c);
    ASSERT_EQ(m.vertices.size(), 2 * k_wing_vertices);
    // At the centre line: the outermost z overall (the outer lower edge; the inner lower edge
    // sits lower behind it as a lip) against the outermost z at the highest height.
    double high_y = -1e9;
    for (std::size_t i = 0; i < k_wing_vertices; ++i) {
        if (std::abs(m.vertices[i].position[0]) > 1e-3) continue;
        high_y = std::max(high_y, static_cast<double>(m.vertices[i].position[1]));
    }
    double low_z = -1e9;
    double high_z = -1e9;
    for (std::size_t i = 0; i < k_wing_vertices; ++i) {
        if (std::abs(m.vertices[i].position[0]) > 1e-3) continue;
        double const y = m.vertices[i].position[1];
        double const z = m.vertices[i].position[2];
        low_z = std::max(low_z, z);
        if (std::abs(y - high_y) < 1e-3) high_z = std::max(high_z, z);
    }
    EXPECT_LT(high_z, low_z);
}

TEST(BuildChevronTest, ANonPositiveHalfExtentHeightOrThicknessIsEmpty) {
    for (int k = 0; k < 3; ++k) {
        ChevronShape c = testChevron(30.0f);
        c.half[static_cast<std::size_t>(k)] = 0.0f;
        expectEmpty(buildChevron(c));
    }
    ChevronShape c = testChevron(30.0f);
    c.height = 0.0f;
    expectEmpty(buildChevron(c));
    c = testChevron(30.0f);
    c.thickness = -1.0f;
    expectEmpty(buildChevron(c));
}

// --- buildNozzle, nozzleOutlet ---

NozzleShape testNozzle(V3 const& axis) {
    return NozzleShape{.center = {10.0f, -20.0f, 30.0f},
                       .axis = {static_cast<float>(axis[0]), static_cast<float>(axis[1]),
                                static_cast<float>(axis[2])},
                       .radius = 24.0f,
                       .depth = 12.0f,
                       .segments = 8,
                       .ring_tone = MeshTone::k_primary,
                       .floor_tone = MeshTone::k_emissive};
}

std::vector<V3> const k_nozzle_axes = {{1, 0, 0},
                                       {-1, 0, 0},
                                       {0, 1, 0},
                                       {0, -1, 0},
                                       {0, 0, 1},
                                       {0, 0, -1},
                                       {1.0 / 3, 2.0 / 3, -2.0 / 3}};

TEST(BuildNozzleTest, AlongEveryAxisClosedOutwardAndWithinItsCylinder) {
    for (V3 const& axis : k_nozzle_axes) {
        SCOPED_TRACE(axis[0] + 10 * axis[1] + 100 * axis[2]);
        NozzleShape const n = testNozzle(axis);
        EntityMeshData const m = buildNozzle(n);
        ASSERT_FALSE(m.vertices.empty());
        expectIndicesValid(m);
        expectUnitNormals(m);
        expectClosedByPosition(m);
        expectOutward(m);
        expectHardEdged(m);
        V3 const c = v3(n.center);
        V3 const far = add(c, axis);
        for (EntityVertex const& v : m.vertices) {
            V3 const p = v3(v.position);
            EXPECT_LE(distanceToLine(p, c, far), n.radius + 1e-3);
            double const along = dot(sub(p, c), axis);
            EXPECT_LE(along, 1e-3);
            EXPECT_GE(along, -n.depth - 1e-3);
            EXPECT_TRUE(v.tone == static_cast<std::uint32_t>(n.ring_tone) ||
                        v.tone == static_cast<std::uint32_t>(n.floor_tone));
        }
    }
}

TEST(BuildNozzleTest, TheFloorFacesAlongTheAxisAndIsTheOutlet) {
    for (V3 const& axis : k_nozzle_axes) {
        SCOPED_TRACE(axis[0] + 10 * axis[1] + 100 * axis[2]);
        NozzleShape const n = testNozzle(axis);
        EntityMeshData const m = buildNozzle(n);
        NozzleOutlet const outlet = nozzleOutlet(n);
        EXPECT_LT(dist(v3(outlet.center), sub(v3(n.center), scale(axis, n.depth))), 1e-4);
        EXPECT_NEAR(outlet.radius, n.radius * 3.0 / 4.0, 1e-5);
        std::vector<V3> floor;
        for (EntityVertex const& v : m.vertices) {
            if (v.tone != static_cast<std::uint32_t>(n.floor_tone)) continue;
            floor.push_back(v3(v.position));
            EXPECT_LT(dist(v3(v.normal), axis), 1e-4);
            EXPECT_NEAR(dist(v3(v.position), v3(outlet.center)), outlet.radius, 1e-3);
        }
        ASSERT_GE(floor.size(), 3u);
        EXPECT_LT(dist(mean(floor), v3(outlet.center)), 1e-3);
    }
}

TEST(BuildNozzleTest, ANonPositiveRadiusOrDepthOrTooFewSegmentsIsEmpty) {
    NozzleShape n = testNozzle({0, 0, 1});
    n.radius = 0.0f;
    expectEmpty(buildNozzle(n));
    n = testNozzle({0, 0, 1});
    n.depth = -1.0f;
    expectEmpty(buildNozzle(n));
    n = testNozzle({0, 0, 1});
    n.segments = 2;
    expectEmpty(buildNozzle(n));
    n.segments = 3;
    EXPECT_FALSE(buildNozzle(n).vertices.empty());
}

// --- appendMesh ---

void expectSameVertex(EntityVertex const& a, EntityVertex const& b) {
    EXPECT_EQ(a.position, b.position);
    EXPECT_EQ(a.normal, b.normal);
    EXPECT_EQ(a.tone, b.tone);
}

TEST(AppendMeshTest, CountsAddAndTheAppendedIndicesAreOffset) {
    EntityMeshData const first = buildNozzle(testNozzle({0, 1, 0}));
    EntityMeshData const second = buildChevron(testChevron(20.0f));
    EntityMeshData into = first;
    appendMesh(into, second);
    ASSERT_EQ(into.vertices.size(), first.vertices.size() + second.vertices.size());
    ASSERT_EQ(into.indices.size(), first.indices.size() + second.indices.size());
    for (std::size_t i = 0; i < first.vertices.size(); ++i) {
        expectSameVertex(into.vertices[i], first.vertices[i]);
    }
    for (std::size_t i = 0; i < second.vertices.size(); ++i) {
        expectSameVertex(into.vertices[first.vertices.size() + i], second.vertices[i]);
    }
    for (std::size_t k = 0; k < first.indices.size(); ++k) {
        EXPECT_EQ(into.indices[k], first.indices[k]);
    }
    for (std::size_t k = 0; k < second.indices.size(); ++k) {
        EXPECT_EQ(into.indices[first.indices.size() + k],
                  second.indices[k] + first.vertices.size());
    }
}

TEST(AppendMeshTest, AppendingToAnEmptyMeshCopies) {
    EntityMeshData const mesh = buildChevron(testChevron(20.0f));
    EntityMeshData into = emptyMesh();
    appendMesh(into, mesh);
    ASSERT_EQ(into.vertices.size(), mesh.vertices.size());
    EXPECT_EQ(into.indices, mesh.indices);
    for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
        expectSameVertex(into.vertices[i], mesh.vertices[i]);
    }
}

TEST_P(BuildSuitMeshesTest, TheUpperArmsScaleMailSitsInsideTheSegment) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_upper_arm || part.side != BodySide::k_right) continue;
        SCOPED_TRACE(i);
        EntityMeshData const& m = m_meshes[i];
        ASSERT_GT(m.vertices.size(), k_ring_points + 2);
        FrameOffsetMm const joint = jointOf(part);
        V3 const a = rfu(part.a);
        V3 const b = rfu(part.b);
        double const length = dist(a, b);
        double const inset = std::min(mmOf(part.radius) / 2.0, length / 3.0);
        V3 const u = unit(sub(b, a));
        for (std::size_t k = k_ring_points + 2; k < m.vertices.size(); ++k) {
            V3 const q = bodyFramePoint(m.vertices[k], joint);
            double const along = dot(sub(q, a), u);
            EXPECT_GE(along, inset - k_tol);
            EXPECT_LE(along, length - inset + k_tol);
        }
    }
}

TEST_P(BuildSuitMeshesTest, ArmouredTrianglesAreHardEdged) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        EntityMeshData const& m = m_meshes[i];
        for (std::size_t t = 0; t < triangleCount(m); ++t) {
            bool armoured = true;
            for (int k = 0; k < 3; ++k) {
                armoured = armoured && m.vertices[m.indices[3 * t + k]].tone !=
                                           static_cast<std::uint32_t>(MeshTone::k_undersuit);
            }
            if (!armoured) continue;
            V3 const p0 = pos(m, m.indices[3 * t]);
            V3 const face = unit(cross(sub(pos(m, m.indices[3 * t + 1]), p0),
                                       sub(pos(m, m.indices[3 * t + 2]), p0)));
            for (int k = 0; k < 3; ++k) {
                EXPECT_LT(dist(face, v3(m.vertices[m.indices[3 * t + k]].normal)), 1e-3) << t;
            }
        }
    }
}

// The triangles of `m` whose corners all have `tone`, as their own mesh.
EntityMeshData toneTriangles(EntityMeshData const& m, MeshTone tone) {
    EntityMeshData out;
    out.vertices = m.vertices;
    for (std::size_t t = 0; t < triangleCount(m); ++t) {
        bool all = true;
        for (int k = 0; k < 3; ++k) {
            all = all && m.vertices[m.indices[3 * t + k]].tone == static_cast<std::uint32_t>(tone);
        }
        if (!all) continue;
        for (int k = 0; k < 3; ++k) out.indices.push_back(m.indices[3 * t + k]);
    }
    return out;
}

TEST_P(BuildSuitMeshesTest, TheTorsoCarriesItsArmourWithGlowingLipsOnlyUnderChevronLaps) {
    ArmorLayout const layout = armorLayout(GetParam());
    int torso = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_chest && part.kind != BodyPartKind::k_abdomen) continue;
        ++torso;
        SCOPED_TRACE(i);
        EntityMeshData const& m = m_meshes[i];
        bool const chest = part.kind == BodyPartKind::k_chest;
        std::size_t const chevrons = chest ? layout.chest_chevrons : layout.abdomen_chevrons;
        std::size_t const lips = chevrons > 0 ? 12u * (chevrons - 1) : 0u;
        EXPECT_EQ(toneCount(m, MeshTone::k_emissive), lips);
        if (chest && layout.chest_scales) {
            EXPECT_GT(toneCount(m, MeshTone::k_primary), 0u);
        } else {
            EXPECT_EQ(toneCount(m, MeshTone::k_primary) + lips, 72u * chevrons);
        }
    }
    EXPECT_EQ(torso, 2);
}

TEST_P(BuildSuitMeshesTest, ThePackHasOneSlitOnEachLobe) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body()[i].kind != BodyPartKind::k_backpack) continue;
        EntityMeshData const slits = toneTriangles(m_meshes[i], MeshTone::k_emissive);
        EXPECT_EQ(componentCount(slits), 2u);
        return;
    }
    ADD_FAILURE() << "no backpack";
}

// --- PLAN-thruster-pods: buildThrusterPod, thrusterPodOutlet, buildThrusterSockets ---

constexpr std::array<float, 3> k_pod_radii = {12.5f, 35.0f, 45.0f};

TEST(BuildThrusterPodTest, EveryVertexLiesWithinItsDocumentedBounds) {
    for (float const r : k_pod_radii) {
        SCOPED_TRACE(r);
        EntityMeshData const m = buildThrusterPod(r);
        ASSERT_FALSE(m.vertices.empty());
        expectIndicesValid(m);
        expectUnitNormals(m);
        for (EntityVertex const& v : m.vertices) {
            EXPECT_LE(len(v3(v.position)), 1.7 * r + 1e-3);
            EXPECT_LE(v.position[2], 1.5 * r + 1e-3);
        }
    }
}

TEST(BuildThrusterPodTest, SecondaryVerticesLieOnlyOnTheBellFloorOutsideTheBall) {
    for (float const r : k_pod_radii) {
        SCOPED_TRACE(r);
        EntityMeshData const m = buildThrusterPod(r);
        NozzleOutlet const outlet = thrusterPodOutlet(r);
        std::size_t secondary = 0;
        for (EntityVertex const& v : m.vertices) {
            if (v.tone != static_cast<std::uint32_t>(MeshTone::k_secondary)) continue;
            ++secondary;
            EXPECT_NEAR(v.position[2], 0.9 * r, 1e-3);
            EXPECT_GT(len(v3(v.position)), r);
            EXPECT_LE(dist(v3(v.position), v3(outlet.center)), outlet.radius + 1e-3);
        }
        EXPECT_GT(secondary, 0u);
    }
}

TEST(BuildThrusterPodTest, IsHardEdgedClosedAndOutward) {
    for (float const r : k_pod_radii) {
        SCOPED_TRACE(r);
        EntityMeshData const m = buildThrusterPod(r);
        expectHardEdged(m);
        expectClosedByPosition(m);
        expectOutward(m);
    }
}

TEST(BuildThrusterPodTest, ANonPositiveRadiusGivesAnEmptyMesh) {
    expectEmpty(buildThrusterPod(0.0f));
    expectEmpty(buildThrusterPod(-10.0f));
}

TEST(BuildThrusterPodTest, IsDeterministic) {
    EntityMeshData const a = buildThrusterPod(40.0f);
    EntityMeshData const b = buildThrusterPod(40.0f);
    ASSERT_EQ(a.vertices.size(), b.vertices.size());
    EXPECT_EQ(a.indices, b.indices);
    for (std::size_t i = 0; i < a.vertices.size(); ++i)
        expectSameVertex(a.vertices[i], b.vertices[i]);
}

TEST(ThrusterPodOutletTest, IsTheBellsNozzleOutlet) {
    for (float const r : k_pod_radii) {
        SCOPED_TRACE(r);
        NozzleOutlet const bell = nozzleOutlet(NozzleShape{.center = {0.0f, 0.0f, 1.5f * r},
                                                           .axis = {0.0f, 0.0f, 1.0f},
                                                           .radius = 0.7f * r,
                                                           .depth = 0.6f * r,
                                                           .segments = 8,
                                                           .ring_tone = MeshTone::k_primary,
                                                           .floor_tone = MeshTone::k_secondary});
        NozzleOutlet const outlet = thrusterPodOutlet(r);
        EXPECT_LT(dist(v3(outlet.center), v3(bell.center)), 1e-4);
        EXPECT_NEAR(outlet.radius, bell.radius, 1e-4);
        EXPECT_LT(dist(v3(outlet.center), V3{0.0, 0.0, 0.9 * r}), 1e-4);
        EXPECT_NEAR(outlet.radius, 0.525 * r, 1e-4);
    }
}

// The flame's outlet radius is the pod outlet disc's radius (k_thruster_flame_outlet_radius_share).
TEST(ThrusterPodOutletTest, TheFlameLeavesTheOutletExactlyAsWideAsTheDisc) {
    for (float const r : k_pod_radii) {
        if (r != std::floor(r)) continue;
        SCOPED_TRACE(r);
        EXPECT_NEAR(k_thruster_flame_outlet_radius_share * r, thrusterPodOutlet(r).radius, 1e-4);
        EXPECT_NEAR(thrusterFlameRadiusMm(static_cast<int>(r) * mm, 0.0, 300.0),
                    thrusterPodOutlet(r).radius, 1e-4);
    }
}

constexpr std::array<suit::SuitType, 3> k_pod_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

// Body-frame (right, forward, up) as mesh axes (right, up, forward).
V3 meshAxes(V3 const& rfu_vec) { return {rfu_vec[0], rfu_vec[2], rfu_vec[1]}; }

std::array<float, 3> f3(V3 const& a) {
    return {static_cast<float>(a[0]), static_cast<float>(a[1]), static_cast<float>(a[2])};
}

// The sockets of `bone` as buildThrusterSockets' Doxygen assembles them.
EntityMeshData documentedSockets(suit::SuitType suit, Bone bone) {
    EntityMeshData out = emptyMesh();
    V3 const joint = rfu(suitSkeleton(suit).joint[static_cast<std::size_t>(bone)]);
    for (ThrusterGeometry const& pod : suitThrusters(suit)) {
        if (thrusterBone(pod) != bone) continue;
        Vec3<double> const idle = thrusterIdleAxis(pod.role, pod.side);
        V3 const axis = meshAxes({idle.x, idle.y, idle.z});
        double const r = mmOf(pod.radius);
        double const s = pod.role == ThrusterRole::k_main ? 0.0 : -0.5;
        V3 const centre = add(meshAxes(sub(rfu(pod.center), joint)), scale(axis, s * r));
        appendMesh(out, buildNozzle(NozzleShape{.center = f3(centre),
                                                .axis = f3(axis),
                                                .radius = static_cast<float>(1.25 * r),
                                                .depth = static_cast<float>(r),
                                                .segments = 8,
                                                .ring_tone = MeshTone::k_primary,
                                                .floor_tone = MeshTone::k_primary}));
    }
    return out;
}

void expectSameMeshNear(EntityMeshData const& expected, EntityMeshData const& actual) {
    ASSERT_EQ(actual.vertices.size(), expected.vertices.size());
    EXPECT_EQ(actual.indices, expected.indices);
    for (std::size_t i = 0; i < expected.vertices.size(); ++i) {
        EXPECT_LT(dist(v3(actual.vertices[i].position), v3(expected.vertices[i].position)), k_tol)
            << i;
        EXPECT_LT(dist(v3(actual.vertices[i].normal), v3(expected.vertices[i].normal)), 1e-4) << i;
        EXPECT_EQ(actual.vertices[i].tone, expected.vertices[i].tone) << i;
    }
}

TEST(BuildThrusterSocketsTest, NoBoneWithoutAPodHasASocket) {
    for (suit::SuitType const suit : k_pod_suits) {
        expectEmpty(buildThrusterSockets(suit, Bone::k_head));
    }
    expectEmpty(buildThrusterSockets(suit::SuitType::k_light, Bone::k_left_shin));
    expectEmpty(buildThrusterSockets(suit::SuitType::k_light, Bone::k_right_shin));
}

TEST(BuildThrusterSocketsTest, TheChestCarriesOnePrimaryCollarPerPackPodAtItsDocumentedPlace) {
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(suit::name(suit));
        EntityMeshData const m = buildThrusterSockets(suit, Bone::k_chest);
        std::size_t pack_pods = 0;
        for (ThrusterGeometry const& pod : suitThrusters(suit)) {
            pack_pods += thrusterBone(pod) == Bone::k_chest ? 1u : 0u;
        }
        ASSERT_GT(pack_pods, 0u);
        EXPECT_EQ(m.vertices.size(), pack_pods * 14u * 8u);
        EXPECT_EQ(toneCount(m, MeshTone::k_primary), m.vertices.size());
        expectSameMeshNear(documentedSockets(suit, Bone::k_chest), m);
    }
}

TEST(BuildThrusterSocketsTest, EachShinWithBootPodsCarriesItsCollarsAtTheirDocumentedPlaces) {
    for (suit::SuitType const suit : {suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        for (Bone const shin : {Bone::k_left_shin, Bone::k_right_shin}) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " " << static_cast<int>(shin));
            EntityMeshData const m = buildThrusterSockets(suit, shin);
            ASSERT_FALSE(m.vertices.empty());
            EXPECT_EQ(toneCount(m, MeshTone::k_primary), m.vertices.size());
            expectSameMeshNear(documentedSockets(suit, shin), m);
        }
    }
}

// --- buildSuitMeshes with pods: no nozzles in the pack or the shins; shin plates clear ---

TEST_P(BuildSuitMeshesTest, NeitherThePackNorAShinHasASecondaryVertex) {
    int checked = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPartKind const kind = body()[i].kind;
        if (kind != BodyPartKind::k_backpack && kind != BodyPartKind::k_shin) continue;
        ++checked;
        EXPECT_EQ(toneCount(m_meshes[i], MeshTone::k_secondary), 0u) << i;
    }
    EXPECT_EQ(checked, 3);
}

// No shin vertex lies inside one of its shin's pod keep-out spheres.
TEST_P(BuildSuitMeshesTest, NoShinVertexLiesInsideAPodKeepOut) {
    int checked = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_shin) continue;
        Bone const bone = bodyPartBones(part.kind, part.side).bone;
        std::vector<KeepOutSphere> const spheres = podKeepOuts(GetParam(), bone);
        if (spheres.empty()) continue;
        ++checked;
        SCOPED_TRACE(i);
        for (EntityVertex const& v : m_meshes[i].vertices) {
            for (KeepOutSphere const& sphere : spheres) {
                EXPECT_GE(dist(v3(v.position), v3(sphere.center)), sphere.radius - k_tol);
            }
        }
    }
    if (checked == 0) GTEST_SKIP() << "no shin carries a pod";
}

// --- PLAN-plate-redesign-first-pass: buildChevron span, lip tone and upward point ---

ChevronShape spanChevron(float drop, float span) {
    ChevronShape c = testChevron(drop);
    c.span = span;
    c.tone = MeshTone::k_primary;
    c.lip_tone = MeshTone::k_primary;
    return c;
}

constexpr std::array<float, 3> k_spans = {0.8f, 0.5f, 0.95f};
constexpr std::array<float, 3> k_drops = {30.0f, 0.0f, -30.0f};

TEST(BuildChevronTest, EverySpanAndDropSignGivesTwoMirroredClosedOutwardWingsInsideTheBox) {
    for (float const span : k_spans) {
        for (float const drop : k_drops) {
            SCOPED_TRACE(::testing::Message() << "span " << span << " drop " << drop);
            expectWellFormedChevron(spanChevron(drop, span));
        }
    }
}

// Whether the right wing has a vertex within 1e-3 mm of `p`.
bool rightWingHas(EntityMeshData const& m, V3 const& p) {
    for (std::size_t i = 0; i < k_wing_vertices; ++i) {
        if (dist(v3(m.vertices[i].position), p) < 1e-3) return true;
    }
    return false;
}

TEST(BuildChevronTest, TheOuterLowerEdgeRunsFromTheFrontFaceToTheEllipseAtTheSpan) {
    for (float const span : k_spans) {
        for (float const drop : k_drops) {
            SCOPED_TRACE(::testing::Message() << "span " << span << " drop " << drop);
            ChevronShape const c = spanChevron(drop, span);
            EntityMeshData const m = buildChevron(c);
            ASSERT_EQ(m.vertices.size(), 2 * k_wing_vertices);
            double const e = std::sqrt(1.0 - (static_cast<double>(span) * span));
            EXPECT_TRUE(rightWingHas(
                m, V3{static_cast<double>(span) * c.half[0], c.top_y - c.height, e * c.half[2]}));
            EXPECT_TRUE(rightWingHas(m, V3{0.0, c.top_y - c.drop - c.height, c.half[2]}));
            double max_x = 0.0;
            for (std::size_t i = 0; i < k_wing_vertices; ++i) {
                max_x = std::max(max_x, static_cast<double>(m.vertices[i].position[0]));
            }
            EXPECT_NEAR(max_x, static_cast<double>(span) * c.half[0], 1e-3);
        }
    }
}

TEST(BuildChevronTest, ANegativeDropRaisesThePointAboveTheEnds) {
    for (float const span : k_spans) {
        SCOPED_TRACE(span);
        ChevronShape const c = spanChevron(-30.0f, span);
        EntityMeshData const m = buildChevron(c);
        ASSERT_EQ(m.vertices.size(), 2 * k_wing_vertices);
        double const end_x = static_cast<double>(span) * c.half[0];
        EXPECT_NEAR(topAt(m, end_x), c.top_y, 1e-3);
        EXPECT_NEAR(topAt(m, 0.0), c.top_y - c.drop, 1e-3);
        EXPECT_GT(topAt(m, 0.0), topAt(m, end_x));
    }
}

TEST(BuildChevronTest, ADistinctLipToneMarksExactlyTheTwoDownAndForwardFacingLips) {
    for (float const span : k_spans) {
        for (float const drop : k_drops) {
            SCOPED_TRACE(::testing::Message() << "span " << span << " drop " << drop);
            ChevronShape c = spanChevron(drop, span);
            c.lip_tone = MeshTone::k_emissive;
            EntityMeshData const m = buildChevron(c);
            ASSERT_EQ(m.vertices.size(), 2 * k_wing_vertices);
            EXPECT_EQ(toneCount(m, MeshTone::k_emissive), 12u);
            EXPECT_EQ(toneCount(m, MeshTone::k_primary), m.vertices.size() - 12u);
            std::size_t right = 0;
            for (std::size_t i = 0; i < m.vertices.size(); ++i) {
                EntityVertex const& v = m.vertices[i];
                if (v.tone != static_cast<std::uint32_t>(MeshTone::k_emissive)) continue;
                right += i < k_wing_vertices ? 1u : 0u;
                EXPECT_LT(v.normal[1], 0.0f) << i;
                EXPECT_GT(v.normal[2], 0.0f) << i;
            }
            EXPECT_EQ(right, 6u);
            // Lip triangles are whole: every triangle is all lip or no lip.
            for (std::size_t t = 0; t < triangleCount(m); ++t) {
                int lip = 0;
                for (int k = 0; k < 3; ++k) {
                    bool const is_lip = m.vertices[m.indices[3 * t + k]].tone ==
                                        static_cast<std::uint32_t>(MeshTone::k_emissive);
                    lip += is_lip ? 1 : 0;
                }
                EXPECT_TRUE(lip == 0 || lip == 3) << t;
            }
        }
    }
}

TEST(BuildChevronTest, TheLipToneChangesOnlyTonesNotGeometry) {
    ChevronShape const same = spanChevron(30.0f, 0.8f);
    ChevronShape lit = same;
    lit.lip_tone = MeshTone::k_emissive;
    EntityMeshData const a = buildChevron(same);
    EntityMeshData const b = buildChevron(lit);
    ASSERT_EQ(a.vertices.size(), b.vertices.size());
    EXPECT_EQ(a.indices, b.indices);
    for (std::size_t i = 0; i < a.vertices.size(); ++i) {
        EXPECT_EQ(a.vertices[i].position, b.vertices[i].position) << i;
        EXPECT_EQ(a.vertices[i].normal, b.vertices[i].normal) << i;
    }
}

TEST(BuildChevronTest, ASpanOutsideTheOpenUnitIntervalIsEmpty) {
    for (float const span : {0.0f, 1.0f, -0.5f, 1.5f}) {
        SCOPED_TRACE(span);
        expectEmpty(buildChevron(spanChevron(30.0f, span)));
    }
}

// --- buildTubeShell ---

constexpr double k_shell_length = 300.0;
constexpr std::size_t k_slab_vertices = 24;
constexpr std::size_t k_slab_triangles = 12;

// A shell along +y, `side` +z: the mirror plane is x = 0, and angle theta (from +z toward
// cross(u, side) = +x) is the point (r sin theta, y, r cos theta).
TubeShellShape testShell(float arc, int facets, float start_point) {
    return TubeShellShape{.start = {0.0f, 0.0f, 0.0f},
                          .end = {0.0f, static_cast<float>(k_shell_length), 0.0f},
                          .side = {0.0f, 0.0f, 1.0f},
                          .radius = 50.0f,
                          .arc = arc,
                          .facets = facets,
                          .thickness = 5.0f,
                          .start_point = start_point,
                          .tone = MeshTone::k_secondary};
}

V3 shellPoint(double theta, double r, double y) {
    return {r * std::sin(theta), y, r * std::cos(theta)};
}

void expectWellFormedShell(TubeShellShape const& s, std::span<KeepOutSphere const> keep_out) {
    EntityMeshData const m = buildTubeShell(s, keep_out);
    ASSERT_FALSE(m.vertices.empty());
    ASSERT_EQ(m.vertices.size() % k_slab_vertices, 0u);
    ASSERT_EQ(triangleCount(m), m.vertices.size() / k_slab_vertices * k_slab_triangles);
    expectIndicesValid(m);
    expectUnitNormals(m);
    expectAllTone(m, s.tone);
    for (std::size_t k = 0; k < m.vertices.size() / k_slab_vertices; ++k) {
        SCOPED_TRACE(k);
        EntityMeshData const slab =
            slice(m, k_slab_vertices * k, k_slab_vertices, k_slab_triangles * k, k_slab_triangles);
        expectClosedByPosition(slab);
        expectOutward(slab);
        expectHardEdged(slab);
    }
    double const lo = std::min(0.0, -static_cast<double>(s.start_point));
    for (EntityVertex const& v : m.vertices) {
        V3 const p = v3(v.position);
        EXPECT_LE(std::hypot(p[0], p[2]), s.radius + 1e-3);
        EXPECT_GE(p[1], lo - 1e-3);
        EXPECT_LE(p[1], k_shell_length + 1e-3);
        for (KeepOutSphere const& sphere : keep_out) {
            EXPECT_GE(dist(p, v3(sphere.center)), sphere.radius - 1e-3);
        }
    }
    // Mirror-symmetric in x = 0 (positions and normals); a one-sided keep-out breaks that.
    if (!keep_out.empty()) return;
    for (std::size_t i = 0; i < m.vertices.size(); ++i) {
        V3 const p = v3(m.vertices[i].position);
        V3 const n = v3(m.vertices[i].normal);
        bool found = false;
        for (std::size_t j = 0; j < m.vertices.size() && !found; ++j) {
            found = dist(v3(m.vertices[j].position), V3{-p[0], p[1], p[2]}) < 1e-3 &&
                    dist(v3(m.vertices[j].normal), V3{-n[0], n[1], n[2]}) < 1e-4;
        }
        EXPECT_TRUE(found) << "vertex " << i << " has no mirror";
    }
}

struct ShellCase {
    float arc;
    int facets;
    float start_point;
};

constexpr std::array<ShellCase, 6> k_shell_cases = {{{0.75f, 6, 20.0f},
                                                     {0.75f, 6, 0.0f},
                                                     {0.75f, 6, -20.0f},
                                                     {1.0f, 8, 30.0f},
                                                     {0.5f, 2, 20.0f},
                                                     {1.0f, 4, -10.0f}}};

TEST(BuildTubeShellTest, WithoutKeepOutEachFacetIsOneClosedOutwardSlabWithinTheShell) {
    for (ShellCase const& c : k_shell_cases) {
        SCOPED_TRACE(::testing::Message()
                     << "arc " << c.arc << " facets " << c.facets << " start " << c.start_point);
        TubeShellShape const s = testShell(c.arc, c.facets, c.start_point);
        EntityMeshData const m = buildTubeShell(s, {});
        EXPECT_EQ(m.vertices.size(), k_slab_vertices * static_cast<std::size_t>(c.facets));
        EXPECT_EQ(triangleCount(m), k_slab_triangles * static_cast<std::size_t>(c.facets));
        expectWellFormedShell(s, {});
    }
}

TEST(BuildTubeShellTest, TheStartProfileReachesMinusStartPointOnTheCentreLineAndZeroAtTheEdges) {
    for (ShellCase const& c : k_shell_cases) {
        SCOPED_TRACE(::testing::Message()
                     << "arc " << c.arc << " facets " << c.facets << " start " << c.start_point);
        TubeShellShape const s = testShell(c.arc, c.facets, c.start_point);
        EntityMeshData const m = buildTubeShell(s, {});
        double const h = std::numbers::pi * c.arc;
        double centre_lo = 1e9;
        double centre_hi = -1e9;
        double edge_lo = 1e9;
        for (EntityVertex const& v : m.vertices) {
            V3 const p = v3(v.position);
            V3 const across{p[0], 0.0, p[2]};
            if (dist(across, shellPoint(0.0, s.radius, 0.0)) < 1e-3) {
                centre_lo = std::min(centre_lo, p[1]);
                centre_hi = std::max(centre_hi, p[1]);
            }
            for (double const theta : {-h, h}) {
                if (dist(across, shellPoint(theta, s.radius, 0.0)) < 1e-3) {
                    edge_lo = std::min(edge_lo, p[1]);
                }
            }
        }
        EXPECT_NEAR(centre_lo, -c.start_point, 1e-3);
        EXPECT_NEAR(centre_hi, k_shell_length, 1e-3);
        EXPECT_NEAR(edge_lo, 0.0, 1e-3);
    }
}

void expectSameMesh(EntityMeshData const& a, EntityMeshData const& b) {
    ASSERT_EQ(a.vertices.size(), b.vertices.size());
    EXPECT_EQ(a.indices, b.indices);
    for (std::size_t i = 0; i < a.vertices.size(); ++i) {
        EXPECT_EQ(a.vertices[i].position, b.vertices[i].position) << i;
        EXPECT_EQ(a.vertices[i].normal, b.vertices[i].normal) << i;
        EXPECT_EQ(a.vertices[i].tone, b.vertices[i].tone) << i;
    }
}

// Two facets of a quarter turn each (arc 1/2): facet 0 spans theta in [-pi/2, 0] (centred at
// -pi/4, on the -x side), facet 1 [0, pi/2].
constexpr double k_facet0_mid = -std::numbers::pi / 4.0;

KeepOutSphere sphereAt(V3 const& c, double r) {
    return {.center = f3(c), .radius = static_cast<float>(r)};
}

TEST(BuildTubeShellTest, AFarSphereOrOnePastTheEndLeavesTheMeshAsWithoutKeepOut) {
    TubeShellShape const s = testShell(0.5f, 2, 20.0f);
    EntityMeshData const plain = buildTubeShell(s, {});
    std::array<KeepOutSphere, 1> const far = {sphereAt({1000.0, 150.0, 1000.0}, 50.0)};
    expectSameMesh(plain, buildTubeShell(s, far));
    std::array<KeepOutSphere, 1> const past = {
        sphereAt(shellPoint(k_facet0_mid, 40.0, k_shell_length + 20.0), 10.0)};
    expectSameMesh(plain, buildTubeShell(s, past));
}

TEST(BuildTubeShellTest, ASphereCrossingOneFacetMidLengthSplitsItIntoTwoSlabsClearOfTheSphere) {
    TubeShellShape const s = testShell(0.5f, 2, 20.0f);
    // Just inside facet 0's outer face, far from facet 1.
    std::array<KeepOutSphere, 1> const crossing = {
        sphereAt(shellPoint(k_facet0_mid, 40.0, k_shell_length / 2.0), 10.0)};
    EntityMeshData const m = buildTubeShell(s, crossing);
    ASSERT_EQ(m.vertices.size(), 3 * k_slab_vertices);
    expectWellFormedShell(s, crossing);
    // The untouched facet, emitted last, is its slab without keep-out.
    EntityMeshData const plain = buildTubeShell(s, {});
    for (std::size_t i = 0; i < k_slab_vertices; ++i) {
        EXPECT_EQ(m.vertices[(2 * k_slab_vertices) + i].position,
                  plain.vertices[k_slab_vertices + i].position)
            << i;
    }
}

TEST(BuildTubeShellTest, ASphereCoveringAFacetsWholeLengthRemovesThatFacet) {
    TubeShellShape const s = testShell(0.5f, 2, 20.0f);
    // Far out on facet 0's side: reaches facet 0's outer chord (214.6 mm off) but not facet 1's
    // nearest corner (216.8 mm off), and covers the whole length along.
    std::array<KeepOutSphere, 1> const covering = {
        sphereAt(shellPoint(k_facet0_mid, 250.0, k_shell_length / 2.0), 215.5)};
    EntityMeshData const m = buildTubeShell(s, covering);
    ASSERT_EQ(m.vertices.size(), k_slab_vertices);
    expectWellFormedShell(s, covering);
}

TEST(BuildTubeShellTest, ASphereReachingIntoTheStartProfileMakesTheFacetStartAtItsUpperBound) {
    TubeShellShape const s = testShell(0.5f, 2, 20.0f);
    double const c = 5.0;
    double const rho = 10.0;
    std::array<KeepOutSphere, 1> const at_start = {
        sphereAt(shellPoint(k_facet0_mid, 40.0, c), rho)};
    EntityMeshData const m = buildTubeShell(s, at_start);
    ASSERT_EQ(m.vertices.size(), 2 * k_slab_vertices);
    expectWellFormedShell(s, at_start);
    double lo = 1e9;
    for (std::size_t i = 0; i < k_slab_vertices; ++i) {
        lo = std::min(lo, static_cast<double>(m.vertices[i].position[1]));
    }
    EXPECT_NEAR(lo, c + rho, 1e-3);
}

TEST(BuildTubeShellTest, BadFacetsANonPositiveRadiusOrThicknessOrADegenerateSegmentIsEmpty) {
    for (int const facets : {0, 1, 3, 7, -2}) {
        SCOPED_TRACE(facets);
        expectEmpty(buildTubeShell(testShell(0.75f, facets, 20.0f), {}));
    }
    TubeShellShape s = testShell(0.75f, 6, 20.0f);
    s.radius = 0.0f;
    expectEmpty(buildTubeShell(s, {}));
    s = testShell(0.75f, 6, 20.0f);
    s.thickness = 0.0f;
    expectEmpty(buildTubeShell(s, {}));
    s = testShell(0.75f, 6, 20.0f);
    s.thickness = -1.0f;
    expectEmpty(buildTubeShell(s, {}));
    s = testShell(0.75f, 6, 20.0f);
    s.end = s.start;
    expectEmpty(buildTubeShell(s, {}));
}

// --- podKeepOuts, armorOvershoot ---

TEST(PodKeepOutsTest, OneSphereOfTwiceThePodsRadiusPerPodOfTheBoneInSuitOrder) {
    for (suit::SuitType const suit : k_pod_suits) {
        for (std::size_t b = 0; b < k_bone_count; ++b) {
            auto const bone = static_cast<Bone>(b);
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << b);
            V3 const joint = rfu(suitSkeleton(suit).joint[b]);
            std::vector<KeepOutSphere> expected;
            for (ThrusterGeometry const& pod : suitThrusters(suit)) {
                if (thrusterBone(pod) != bone) continue;
                expected.push_back(
                    sphereAt(meshAxes(sub(rfu(pod.center), joint)), 2.0 * mmOf(pod.radius)));
            }
            std::vector<KeepOutSphere> const actual = podKeepOuts(suit, bone);
            ASSERT_EQ(actual.size(), expected.size());
            for (std::size_t i = 0; i < actual.size(); ++i) {
                EXPECT_LT(dist(v3(actual[i].center), v3(expected[i].center)), 1e-3) << i;
                EXPECT_NEAR(actual[i].radius, expected[i].radius, 1e-3) << i;
            }
        }
    }
}

TEST(PodKeepOutsTest, AnArmBoneOrTheLightsShinHasNone) {
    for (suit::SuitType const suit : k_pod_suits) {
        for (Bone const arm : {Bone::k_left_upper_arm, Bone::k_right_upper_arm,
                               Bone::k_left_forearm, Bone::k_right_forearm}) {
            EXPECT_TRUE(podKeepOuts(suit, arm).empty());
        }
    }
    EXPECT_TRUE(podKeepOuts(suit::SuitType::k_light, Bone::k_left_shin).empty());
    EXPECT_TRUE(podKeepOuts(suit::SuitType::k_light, Bone::k_right_shin).empty());
}

BodyPart const& rightPart(suit::SuitType suit, BodyPartKind kind) {
    for (BodyPart const& part : suitBody(suit)) {
        if (part.kind == kind && part.side == BodySide::k_right) return part;
    }
    ADD_FAILURE() << "no right part";
    return suitBody(suit)[0];
}

TEST(ArmorOvershootTest, TheShinReachesASixthOfItsLengthTheForearmTheElbowsRadiusOthersNothing) {
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(suit::name(suit));
        BodyPart const& shin = rightPart(suit, BodyPartKind::k_shin);
        EXPECT_NEAR(armorOvershoot(suit, BodyPartKind::k_shin),
                    dist(rfu(shin.a), rfu(shin.b)) / 6.0, 1e-3);
        EXPECT_NEAR(armorOvershoot(suit, BodyPartKind::k_forearm),
                    mmOf(rightPart(suit, BodyPartKind::k_elbow_joint).radius), 1e-3);
        for (int k = 0; k <= static_cast<int>(BodyPartKind::k_foot); ++k) {
            auto const kind = static_cast<BodyPartKind>(k);
            if (kind == BodyPartKind::k_shin || kind == BodyPartKind::k_forearm) continue;
            EXPECT_EQ(armorOvershoot(suit, kind), 0.0f) << k;
        }
    }
}

// --- buildSuitMeshes: the per-part armour clauses ---

// The shin tube's arc and facet count as buildSuitMeshes' k_shin clause states them.
constexpr double k_shin_tube_arc = 0.75;
constexpr int k_shin_tube_facets = 8;

double plateThickness(suit::SuitType suit) { return mmOf(armorLayout(suit).plate_thickness); }

// The shin guard's inner clearance g of buildSuitMeshes' Doxygen.
double shinClearance(suit::SuitType suit) {
    double const big_r = mmOf(rightPart(suit, BodyPartKind::k_shin).radius);
    return (2.0 * big_r / std::sqrt(5.0)) - (2.0 * plateThickness(suit)) - 1.0;
}

TEST_P(BuildSuitMeshesTest, TheUpperArmsScaleMailHasItsDocumentedRowsAndPlates) {
    ArmorLayout const layout = armorLayout(GetParam());
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_upper_arm) continue;
        SCOPED_TRACE(i);
        double const r = mmOf(part.radius);
        double const length = dist(rfu(part.a), rfu(part.b));
        double const band = length - (2.0 * std::min(r / 2.0, length / 3.0));
        double const overlap = layout.scale_overlap_percent / 100.0;
        auto const plates = static_cast<std::size_t>(
            std::max(3.0, std::round(2.0 * std::numbers::pi * r / mmOf(layout.scale_width))));
        auto const rows = static_cast<std::size_t>(
            std::max(1.0, std::round(band * (1.0 + overlap) / mmOf(layout.scale_length))));
        EntityMeshData const& m = m_meshes[i];
        EXPECT_EQ(m.vertices.size(), k_ring_points + 2 + (36 * rows * plates));
        EXPECT_EQ(toneCount(m, MeshTone::k_primary), 36 * rows * plates);
        EXPECT_EQ(toneCount(m, MeshTone::k_emissive), 0u);
    }
}

// `v` (unit or not) made orthogonal to the unit `u`, normalised.
V3 orthogonalTo(V3 const& v, V3 const& u) { return unit(sub(v, scale(u, dot(v, u)))); }

// A body-frame point as a vector in the bone's mesh frame (origin on `joint`).
V3 meshLocal(V3 const& body_point, FrameOffsetMm const& joint) {
    return meshAxes(sub(body_point, rfu(joint)));
}

// The trailing `n` vertices of `m` as their own mesh (indices dropped).
EntityMeshData tail(EntityMeshData const& m, std::size_t n) {
    EntityMeshData out;
    out.vertices.assign(m.vertices.end() - static_cast<std::ptrdiff_t>(n), m.vertices.end());
    return out;
}

void expectSameVerticesNear(EntityMeshData const& expected, EntityMeshData const& actual) {
    ASSERT_EQ(actual.vertices.size(), expected.vertices.size());
    for (std::size_t i = 0; i < expected.vertices.size(); ++i) {
        EXPECT_LT(dist(v3(actual.vertices[i].position), v3(expected.vertices[i].position)), k_tol)
            << i;
        EXPECT_LT(dist(v3(actual.vertices[i].normal), v3(expected.vertices[i].normal)), 1e-4) << i;
        EXPECT_EQ(actual.vertices[i].tone, expected.vertices[i].tone) << i;
    }
}

TEST_P(BuildSuitMeshesTest, TheForearmHullIsItsDocumentedShellWithItsTipBehindTheElbow) {
    double const t = plateThickness(GetParam());
    double const r_elbow = mmOf(rightPart(GetParam(), BodyPartKind::k_elbow_joint).radius);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_forearm || part.side != BodySide::k_right) continue;
        SCOPED_TRACE(i);
        EntityMeshData const& m = m_meshes[i];
        FrameOffsetMm const joint = jointOf(part);
        double const r = mmOf(part.radius);
        double const length = dist(rfu(part.a), rfu(part.b));
        V3 const a = meshLocal(rfu(part.a), joint);
        V3 const b = meshLocal(rfu(part.b), joint);
        V3 const u = unit(sub(b, a));
        TubeShellShape const documented{
            .start = f3(a),
            .end = f3(sub(b, scale(u, std::min(r / 2.0, length / 3.0)))),
            .side = f3(orthogonalTo(V3{1.0, -1.0, 0.0}, u)),
            .radius = static_cast<float>(r),
            .arc = 0.5f,
            .facets = 6,
            .thickness = static_cast<float>(t),
            .start_point = static_cast<float>(r_elbow),
            .tone = MeshTone::k_primary};
        EntityMeshData const shell = buildTubeShell(documented, {});
        ASSERT_FALSE(shell.vertices.empty());
        EXPECT_EQ(m.vertices.size(), k_ring_points + 2 + shell.vertices.size());
        EXPECT_EQ(toneCount(m, MeshTone::k_primary), shell.vertices.size());
        expectSameVerticesNear(shell, tail(m, shell.vertices.size()));
        double least = 1e9;
        for (EntityVertex const& v : m.vertices) {
            least = std::min(least, dot(sub(v3(v.position), a), u));
        }
        EXPECT_NEAR(least, -r_elbow, k_tol);
    }
}

TEST_P(BuildSuitMeshesTest, TheShinCarriesItsChevronStackOverTheKneeAndItsRearTube) {
    std::size_t const n = armorLayout(GetParam()).shin_chevrons;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_shin) continue;
        SCOPED_TRACE(i);
        EntityMeshData const& m = m_meshes[i];
        std::size_t const loft = k_ring_points + 2;
        ASSERT_GT(m.vertices.size(), loft + (72 * n));
        std::size_t const tube = m.vertices.size() - loft - (72 * n);
        EXPECT_EQ(tube % k_slab_vertices, 0u);
        EXPECT_EQ(toneCount(m, MeshTone::k_emissive), 12 * (n - 1));
        EXPECT_EQ(toneCount(m, MeshTone::k_primary), m.vertices.size() - loft - (12 * (n - 1)));
        // The chevrons reach past `a`, at most L / 6.
        FrameOffsetMm const joint = jointOf(part);
        V3 const a = rfu(part.a);
        V3 const u = unit(sub(rfu(part.b), a));
        double least = 1e9;
        for (std::size_t k = loft; k < loft + (72 * n); ++k) {
            least = std::min(least, dot(sub(bodyFramePoint(m.vertices[k], joint), a), u));
        }
        EXPECT_LT(least, 0.0);
        EXPECT_GE(least, -armorOvershoot(GetParam(), BodyPartKind::k_shin) - k_tol);
    }
}

TEST_P(BuildSuitMeshesTest, ShinRingsStayInsideTheGuardsAndOneMillimetreClearOfThePods) {
    double const t = plateThickness(GetParam());
    double const g = shinClearance(GetParam());
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_shin) continue;
        SCOPED_TRACE(i);
        double const big_r = mmOf(part.radius);
        // The shin tube's documented arc 3/4 over 8 facets: half its angular step D / 2.
        double const half_step = std::numbers::pi * k_shin_tube_arc / k_shin_tube_facets;
        double const limit = std::min(g, ((big_r - (2.0 * t)) * std::cos(half_step)) - (2.0 * t));
        std::vector<KeepOutSphere> const spheres =
            podKeepOuts(GetParam(), bodyPartBones(part.kind, part.side).bone);
        FrameOffsetMm const joint = jointOf(part);
        for (std::size_t ring = 0; ring < static_cast<std::size_t>(k_loft_rings); ++ring) {
            std::vector<V3> const pts = ringPoints(m_meshes[i], joint, ring);
            V3 const c = mean(pts);
            for (std::size_t j = 0; j < pts.size(); ++j) {
                EXPECT_LE(dist(pts[j], c), limit + k_tol) << ring;
                V3 const local = v3(m_meshes[i].vertices[(ring * k_loft_segments) + j].position);
                for (KeepOutSphere const& s : spheres) {
                    EXPECT_GE(dist(local, v3(s.center)), s.radius + 1.0 - k_tol) << ring;
                }
            }
        }
    }
}

TEST_P(BuildSuitMeshesTest, ThighRingsUpToOneBeyondTheGuardsReachAndTheKneeSphereClearTheGuard) {
    double const g = shinClearance(GetParam());
    double const reach = armorOvershoot(GetParam(), BodyPartKind::k_shin);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        FrameOffsetMm const joint = jointOf(part);
        if (part.kind == BodyPartKind::k_thigh) {
            SCOPED_TRACE(i);
            V3 const b = rfu(part.b);
            double const length = dist(rfu(part.a), b);
            // Every ring closer to b than the guard's reach plus one ring spacing: the rings
            // within the reach and the first one beyond it.
            double const held = reach + (length / (k_loft_rings - 1));
            int within_reach = 0;
            int held_rings = 0;
            for (std::size_t ring = 0; ring < static_cast<std::size_t>(k_loft_rings); ++ring) {
                std::vector<V3> const pts = ringPoints(m_meshes[i], joint, ring);
                V3 const c = mean(pts);
                if (dist(c, b) >= held - k_tol) continue;
                ++held_rings;
                within_reach += dist(c, b) <= reach + k_tol ? 1 : 0;
                for (V3 const& p : pts) EXPECT_LE(dist(p, c), g + k_tol) << ring;
            }
            EXPECT_GT(within_reach, 0);
            if (reach < length) EXPECT_GT(held_rings, within_reach);
        } else if (part.kind == BodyPartKind::k_knee_joint) {
            SCOPED_TRACE(i);
            double const drawn = std::min(k_joint_draw_share * mmOf(part.radius), g);
            for (std::size_t j = 0; j < k_ring_points; ++j) {
                EXPECT_NEAR(dist(bodyFramePoint(m_meshes[i].vertices[j], joint), rfu(part.a)),
                            drawn, k_tol)
                    << j;
            }
        }
    }
}

TEST_P(BuildSuitMeshesTest, AJointSpheresRingsLieOnItsDrawnShareOfTheRadius) {
    std::size_t const pauldron = armorLayout(GetParam()).shoulder_chevrons;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (!isJointSphere(part.kind) || part.kind == BodyPartKind::k_knee_joint) continue;
        SCOPED_TRACE(i);
        FrameOffsetMm const joint = jointOf(part);
        double const drawn = k_joint_draw_share * mmOf(part.radius);
        for (std::size_t j = 0; j < k_ring_points; ++j) {
            EXPECT_NEAR(dist(bodyFramePoint(m_meshes[i].vertices[j], joint), rfu(part.a)), drawn,
                        k_tol)
                << j;
        }
        if (part.kind == BodyPartKind::k_shoulder_joint && pauldron > 0) continue;
        EXPECT_EQ(m_meshes[i].vertices.size(), k_ring_points + 2);
    }
}

TEST_P(BuildSuitMeshesTest, ThePauldronSitsHighAndOutboardWithGlowingLipsUnderItsLaps) {
    std::size_t const n = armorLayout(GetParam()).shoulder_chevrons;
    if (n == 0) GTEST_SKIP() << "no pauldron";
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_shoulder_joint || part.side != BodySide::k_right) continue;
        EntityMeshData const& m = m_meshes[i];
        ASSERT_EQ(m.vertices.size(), k_ring_points + 2 + (72 * n));
        EXPECT_EQ(toneCount(m, MeshTone::k_emissive), 12 * (n - 1));
        EXPECT_EQ(toneCount(m, MeshTone::k_primary), (72 * n) - (12 * (n - 1)));
        double const r = mmOf(part.radius);
        FrameOffsetMm const joint = jointOf(part);
        V3 const c = rfu(part.a);
        for (std::size_t k = k_ring_points + 2; k < m.vertices.size(); ++k) {
            V3 const p = bodyFramePoint(m.vertices[k], joint);
            EXPECT_LE(dist(p, c), r + k_tol) << k;
            EXPECT_GE(p[2], c[2] - (r / 5.0) - k_tol) << k;
            EXPECT_GE(p[0], c[0] - (r / 5.0) - k_tol) << k;
        }
        return;
    }
    ADD_FAILURE() << "no right shoulder";
}

TEST_P(BuildSuitMeshesTest, TheChestsScaleMailHasItsDocumentedCountAndStaysInItsEllipse) {
    ArmorLayout const layout = armorLayout(GetParam());
    if (!layout.chest_scales) GTEST_SKIP() << "no scale mail";
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_chest) continue;
        V3 const h = rfu(part.half_extents);  // (right, forward, up)
        double const t = mmOf(layout.plate_thickness);
        auto const plates = static_cast<std::size_t>(
            std::max(3.0, std::round(std::numbers::pi * h[0] / mmOf(layout.scale_width))));
        double const height = (2.0 * h[2]) - (4.0 * t);
        auto const rows = static_cast<std::size_t>(
            std::max(1.0, std::round(height * (1.0 + (layout.scale_overlap_percent / 100.0)) /
                                     mmOf(layout.scale_length))));
        EntityMeshData const& m = m_meshes[i];
        EXPECT_EQ(toneCount(m, MeshTone::k_primary), 36 * rows * plates);
        EXPECT_EQ(toneCount(m, MeshTone::k_emissive), 0u);
        FrameOffsetMm const joint = jointOf(part);
        V3 const centre = rfu(part.a);
        for (EntityVertex const& v : m.vertices) {
            if (v.tone != static_cast<std::uint32_t>(MeshTone::k_primary)) continue;
            V3 const d = sub(bodyFramePoint(v, joint), centre);
            if (d[1] <= 0.0) continue;
            double const x = d[0] / (h[0] + 0.5);
            double const z = d[1] / (h[1] + 0.5);
            EXPECT_LE((x * x) + (z * z), 1.0 + 1e-6);
        }
        return;
    }
    ADD_FAILURE() << "no chest";
}

TEST_P(BuildSuitMeshesTest, TheAbdomenCarriesTwoGlutealSpheresAfterItsLoft) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_abdomen) continue;
        EntityMeshData const& m = m_meshes[i];
        std::size_t const loft = k_ring_points + 2;
        ASSERT_GE(m.vertices.size(), 3 * loft);
        V3 const h = rfu(part.half_extents);  // (right, forward, up)
        double const rho = std::min({h[0], h[1], h[2]}) / 2.0;
        V3 const c = rfu(part.a);
        FrameOffsetMm const joint = jointOf(part);
        for (std::size_t side = 0; side < 2; ++side) {
            SCOPED_TRACE(side);
            double const sign = side == 0 ? 1.0 : -1.0;
            V3 const centre = add(c, V3{sign * h[0] / 2.0, -h[1] + rho, -h[2] + rho});
            std::size_t const first = loft * (1 + side);
            for (std::size_t k = first; k < first + loft; ++k) {
                EXPECT_EQ(m.vertices[k].tone, static_cast<std::uint32_t>(MeshTone::k_undersuit));
            }
            for (std::size_t k = first; k < first + k_ring_points; ++k) {
                EXPECT_NEAR(dist(bodyFramePoint(m.vertices[k], joint), centre), rho, k_tol) << k;
            }
        }
        return;
    }
    ADD_FAILURE() << "no abdomen";
}

// --- PLAN-plate-redesign-first-pass round 1: tube radius bound and symmetry ---

void expectMirroredInX(EntityMeshData const& m) {
    for (std::size_t i = 0; i < m.vertices.size(); ++i) {
        V3 const p = v3(m.vertices[i].position);
        V3 const n = v3(m.vertices[i].normal);
        bool found = false;
        for (std::size_t j = 0; j < m.vertices.size() && !found; ++j) {
            found = dist(v3(m.vertices[j].position), V3{-p[0], p[1], p[2]}) < 1e-3 &&
                    dist(v3(m.vertices[j].normal), V3{-n[0], n[1], n[2]}) < 1e-4;
        }
        EXPECT_TRUE(found) << "vertex " << i << " has no mirror";
    }
}

struct ShellBoundCase {
    float arc;
    int facets;
    float thickness;
};

// Thin and thick shells on both sides of `thickness <= 2 radius cos(D / 2)`, including the
// struct's defaults (facets 2, arc 1), where no positive thickness is within the bound.
constexpr std::array<ShellBoundCase, 6> k_shell_bound_cases = {{{0.75f, 8, 5.0f},
                                                                {1.0f, 4, 30.0f},
                                                                {0.75f, 2, 5.0f},
                                                                {0.75f, 2, 45.0f},
                                                                {1.0f, 2, 5.0f},
                                                                {1.0f, 2, 40.0f}}};

TEST(BuildTubeShellTest, OuterVerticesLieOnTheRadiusInnerOnesAtTheDocumentedDistance) {
    for (ShellBoundCase const& c : k_shell_bound_cases) {
        SCOPED_TRACE(::testing::Message()
                     << "arc " << c.arc << " facets " << c.facets << " t " << c.thickness);
        TubeShellShape s = testShell(c.arc, c.facets, 20.0f);
        s.thickness = c.thickness;
        EntityMeshData const m = buildTubeShell(s, {});
        ASSERT_FALSE(m.vertices.empty());
        double const r = s.radius;
        double const t = s.thickness;
        double const half_step = std::numbers::pi * c.arc / c.facets;  // D / 2
        double const inner = std::sqrt((r * r) - (2.0 * r * t * std::cos(half_step)) + (t * t));
        std::size_t outer_count = 0;
        std::size_t inner_count = 0;
        double farthest = 0.0;
        for (EntityVertex const& v : m.vertices) {
            double const d = std::hypot(v.position[0], v.position[2]);
            farthest = std::max(farthest, d);
            bool const on_outer = std::abs(d - r) < 1e-3;
            bool const on_inner = std::abs(d - inner) < 1e-3;
            EXPECT_TRUE(on_outer || on_inner) << d;
            outer_count += on_outer ? 1u : 0u;
            inner_count += on_inner ? 1u : 0u;
        }
        EXPECT_GT(outer_count, 0u);
        EXPECT_GT(inner_count, 0u);
        bool const within_bound = t <= 2.0 * r * std::cos(half_step);
        EXPECT_EQ(farthest <= r + 1e-3, within_bound) << farthest;
    }
}

TEST(BuildTubeShellTest, TheDefaultTwoFacetsOverTheWholeTurnPutTheInnerCornersOutside) {
    TubeShellShape s = testShell(1.0f, 2, 20.0f);
    s.arc = TubeShellShape{}.arc;
    s.facets = TubeShellShape{}.facets;
    EntityMeshData const m = buildTubeShell(s, {});
    ASSERT_FALSE(m.vertices.empty());
    double const expected = std::hypot(static_cast<double>(s.radius), s.thickness);
    double farthest = 0.0;
    for (EntityVertex const& v : m.vertices) {
        farthest = std::max(farthest, std::hypot(static_cast<double>(v.position[0]),
                                                 static_cast<double>(v.position[2])));
    }
    EXPECT_NEAR(farthest, expected, 1e-3);
    EXPECT_GT(farthest, s.radius);
}

TEST(BuildTubeShellTest, AMirrorSymmetricKeepOutSetKeepsTheMeshMirrorSymmetric) {
    TubeShellShape const s = testShell(0.5f, 2, 20.0f);
    // A mirrored pair cutting both facets, and one sphere on the mirror plane.
    std::array<KeepOutSphere, 2> const pair = {
        sphereAt(shellPoint(k_facet0_mid, 40.0, k_shell_length / 2.0), 10.0),
        sphereAt(shellPoint(-k_facet0_mid, 40.0, k_shell_length / 2.0), 10.0)};
    std::array<KeepOutSphere, 1> const on_plane = {
        sphereAt(shellPoint(0.0, 45.0, k_shell_length / 3.0), 12.0)};
    for (std::span<KeepOutSphere const> const keep_out :
         {std::span<KeepOutSphere const>(pair), std::span<KeepOutSphere const>(on_plane)}) {
        SCOPED_TRACE(keep_out.size());
        EntityMeshData const m = buildTubeShell(s, keep_out);
        ASSERT_GT(m.vertices.size(), buildTubeShell(s, {}).vertices.size());
        expectWellFormedShell(s, keep_out);
        expectMirroredInX(m);
    }
}

// --- buildSuitMeshes round 1: the shin stack, the shin tube, the visor, the torso fronts ---

// Points in a virtual chevron box's axes: x across, y up, z forward, from `origin`.
struct BoxAxes {
    V3 origin;
    V3 x;
    V3 y;
    V3 z;
    V3 of(V3 const& p) const {
        V3 const d = sub(p, origin);
        return {dot(d, x), dot(d, y), dot(d, z)};
    }
};

// The upper edge (highest y) and the outer lower edge (the front-most vertex's y) of a chevron
// folded onto x >= 0, at across-coordinate `x`.
struct ChevronEdges {
    double upper;
    double outer_lower;
};

ChevronEdges edgesAt(std::vector<V3> const& wing, double x) {
    double upper = -1e9;
    double front = -1e9;
    double outer_lower = 1e9;
    for (V3 const& q : wing) {
        if (std::abs(q[0] - x) > k_tol) continue;
        upper = std::max(upper, q[1]);
        if (q[2] > front + k_tol) {
            front = q[2];
            outer_lower = q[1];
        } else if (std::abs(q[2] - front) <= k_tol) {
            outer_lower = std::min(outer_lower, q[1]);
        }
    }
    EXPECT_GT(upper, -1e9) << "no vertex at x " << x;
    return {upper, outer_lower};
}

TEST_P(BuildSuitMeshesTest, TheShinChevronsLapByAThirdOfTheirHeightAtEveryXUnderGlowingLips) {
    std::size_t const n = armorLayout(GetParam()).shin_chevrons;
    double const overshoot = armorOvershoot(GetParam(), BodyPartKind::k_shin);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_shin) continue;
        SCOPED_TRACE(i);
        EntityMeshData const& m = m_meshes[i];
        std::size_t const loft = k_ring_points + 2;
        ASSERT_GE(n, 1u);
        ASSERT_GT(m.vertices.size(), loft + (72 * n));
        FrameOffsetMm const joint = jointOf(part);
        V3 const a = meshLocal(rfu(part.a), joint);
        V3 const b = meshLocal(rfu(part.b), joint);
        double const length = dist(a, b);
        V3 const u = unit(sub(b, a));
        V3 const up = scale(u, -1.0);
        V3 const fwd = orthogonalTo(V3{0.0, 0.0, 1.0}, u);
        BoxAxes const box{a, cross(up, fwd), up, fwd};
        std::vector<ChevronEdges> centre;
        std::vector<ChevronEdges> ends;
        for (std::size_t k = 0; k < n; ++k) {
            SCOPED_TRACE(k);
            std::size_t const first = loft + (72 * k);
            std::vector<V3> wing;
            std::size_t lips = 0;
            for (std::size_t v = first; v < first + 72; ++v) {
                V3 const q = box.of(v3(m.vertices[v].position));
                EXPECT_GT(q[2], 0.0) << "chevron vertex behind the shin's axis";
                // Both wings folded onto |x| (they are mirror images).
                wing.push_back({std::abs(q[0]), q[1], q[2]});
                lips += m.vertices[v].tone == static_cast<std::uint32_t>(MeshTone::k_emissive) ? 1u
                                                                                               : 0u;
            }
            EXPECT_EQ(lips, k + 1 < n ? 12u : 0u);
            double end_x = 0.0;
            for (V3 const& q : wing) end_x = std::max(end_x, q[0]);
            centre.push_back(edgesAt(wing, 0.0));
            ends.push_back(edgesAt(wing, end_x));
        }
        double const l = centre[0].upper - centre[0].outer_lower;
        ASSERT_GT(l, 0.0);
        // The stack's top is a sixth of the shin above the knee.
        EXPECT_NEAR(centre[0].upper, overshoot, k_tol);
        for (std::size_t k = 0; k < n; ++k) {
            SCOPED_TRACE(k);
            // Each chevron is l tall, its point l / 2 above its ends, spanning 3l/2 along the shin.
            EXPECT_NEAR(centre[k].upper - centre[k].outer_lower, l, k_tol);
            EXPECT_NEAR(ends[k].upper - ends[k].outer_lower, l, k_tol);
            EXPECT_NEAR(centre[k].upper - ends[k].upper, l / 2.0, k_tol);
            EXPECT_NEAR(centre[k].upper - ends[k].outer_lower, 1.5 * l, k_tol);
            if (k + 1 == n) continue;
            // Pitch 2l/3; the higher laps over the lower by l / 3 at the point and at the ends
            // (both edges are straight between them, so at every x).
            EXPECT_NEAR(centre[k].upper - centre[k + 1].upper, 2.0 * l / 3.0, k_tol);
            EXPECT_NEAR(centre[k + 1].upper - centre[k].outer_lower, l / 3.0, k_tol);
            EXPECT_NEAR(ends[k + 1].upper - ends[k].outer_lower, l / 3.0, k_tol);
        }
        // l = S / (3/2 + (n - 1) 2/3), S from the stack's top to its bottom, which is b raised by
        // a whole millimetre count (none when no pod rides the shin).
        double const bottom = ends[n - 1].outer_lower;
        double const stack = centre[0].upper - bottom;
        EXPECT_NEAR(l, stack / (1.5 + ((static_cast<double>(n) - 1.0) * 2.0 / 3.0)), k_tol);
        double const raise = bottom + length;
        EXPECT_GE(raise, -k_tol);
        EXPECT_NEAR(raise, std::round(raise), k_tol);
        if (podKeepOuts(GetParam(), bodyPartBones(part.kind, part.side).bone).empty()) {
            EXPECT_NEAR(raise, 0.0, k_tol);
        }
    }
}

TEST_P(BuildSuitMeshesTest, TheShinEndsWithItsDocumentedRearTubeAroundThePods) {
    std::size_t const n = armorLayout(GetParam()).shin_chevrons;
    double const t = plateThickness(GetParam());
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_shin || part.side != BodySide::k_right) continue;
        SCOPED_TRACE(i);
        EntityMeshData const& m = m_meshes[i];
        FrameOffsetMm const joint = jointOf(part);
        double const big_r = mmOf(part.radius);
        V3 const a = meshLocal(rfu(part.a), joint);
        V3 const b = meshLocal(rfu(part.b), joint);
        V3 const u = unit(sub(b, a));
        TubeShellShape const documented{.start = f3(add(a, scale(u, big_r))),
                                        .end = f3(b),
                                        .side = f3(orthogonalTo(V3{0.0, 0.0, -1.0}, u)),
                                        .radius = static_cast<float>(big_r - (2.0 * t)),
                                        .arc = static_cast<float>(k_shin_tube_arc),
                                        .facets = k_shin_tube_facets,
                                        .thickness = static_cast<float>(t),
                                        .start_point = static_cast<float>(-big_r),
                                        .tone = MeshTone::k_primary};
        EntityMeshData const tube = buildTubeShell(
            documented, podKeepOuts(GetParam(), bodyPartBones(part.kind, part.side).bone));
        ASSERT_FALSE(tube.vertices.empty());
        EXPECT_EQ(m.vertices.size(), k_ring_points + 2 + (72 * n) + tube.vertices.size());
        expectSameVerticesNear(tube, tail(m, tube.vertices.size()));
        return;
    }
    ADD_FAILURE() << "no right shin";
}

// The vertex groups of `m`'s connected components (joined where triangles share a position).
std::vector<std::vector<std::size_t>> components(EntityMeshData const& m) {
    std::vector<std::size_t> parent(m.vertices.size());
    for (std::size_t v = 0; v < parent.size(); ++v) parent[v] = v;
    auto const find = [&parent](std::size_t x) {
        while (parent[x] != x) x = parent[x] = parent[parent[x]];
        return x;
    };
    using Key = std::tuple<long long, long long, long long>;
    std::map<Key, std::size_t> first_at;
    for (std::size_t v = 0; v < m.vertices.size(); ++v) {
        V3 const p = v3(m.vertices[v].position);
        Key const k{std::llround(p[0] * 1000.0), std::llround(p[1] * 1000.0),
                    std::llround(p[2] * 1000.0)};
        auto const [it, inserted] = first_at.emplace(k, v);
        if (!inserted) parent[find(v)] = find(it->second);
    }
    for (std::size_t t = 0; t < triangleCount(m); ++t) {
        std::size_t const r = find(m.indices[3 * t]);
        parent[find(m.indices[3 * t + 1])] = r;
        parent[find(m.indices[3 * t + 2])] = r;
    }
    std::map<std::size_t, std::vector<std::size_t>> groups;
    for (std::size_t v = 0; v < m.vertices.size(); ++v) groups[find(v)].push_back(v);
    std::vector<std::vector<std::size_t>> out;
    for (auto& [root, members] : groups) out.push_back(std::move(members));
    return out;
}

// The mean of a group's distinct positions.
V3 centroid(EntityMeshData const& m, std::vector<std::size_t> const& group) {
    std::vector<V3> distinct;
    for (std::size_t const v : group) {
        V3 const p = v3(m.vertices[v].position);
        bool seen = false;
        for (V3 const& q : distinct) seen = seen || dist(p, q) < 1e-3;
        if (!seen) distinct.push_back(p);
    }
    return mean(distinct);
}

TEST_P(BuildSuitMeshesTest, TheVisorOpticsCentroidsLieOnOneRisingLinePerSide) {
    std::size_t const optics = armorLayout(GetParam()).helmet_optics;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body()[i].kind != BodyPartKind::k_visor) continue;
        EntityMeshData const& m = m_meshes[i];
        std::vector<V3> right;
        std::vector<V3> left;
        for (std::vector<std::size_t> const& g : components(m)) {
            V3 const c = centroid(m, g);
            (c[0] > 0.0 ? right : left).push_back(c);
        }
        ASSERT_EQ(right.size() + left.size(), optics);
        EXPECT_EQ(right.size(), left.size());
        for (std::vector<V3>* side : {&right, &left}) {
            SCOPED_TRACE(side == &right ? "right" : "left");
            std::sort(side->begin(), side->end(),
                      [](V3 const& p, V3 const& q) { return std::abs(p[0]) < std::abs(q[0]); });
            for (std::size_t k = 1; k < side->size(); ++k) {
                EXPECT_GT((*side)[k][1], (*side)[k - 1][1]) << k;
                EXPECT_GT(std::abs((*side)[k][0]), std::abs((*side)[k - 1][0])) << k;
            }
            if (side->size() < 3) continue;
            V3 const p0 = side->front();
            V3 const p1 = side->back();
            for (V3 const& c : *side) EXPECT_LE(distanceToLine(c, p0, p1), 1.0);
        }
        return;
    }
    ADD_FAILURE() << "no visor";
}

// A torso part's chevron spans, chevron 0 first, as buildSuitMeshes' Doxygen states them.
std::vector<double> torsoChevronSpans(ArmorLayout const& layout, BodyPartKind kind) {
    std::vector<double> out;
    if (kind == BodyPartKind::k_chest) {
        for (std::size_t k = 0; k < layout.chest_chevrons; ++k) {
            out.push_back(
                (k == 0 ? layout.neck_chevron_span_percent : layout.chest_chevron_span_percent) /
                100.0);
        }
        return out;
    }
    std::size_t const n = layout.abdomen_chevrons;
    double const top = layout.abdomen_top_span_percent / 100.0;
    double const bottom = layout.abdomen_bottom_span_percent / 100.0;
    for (std::size_t k = 0; k < n; ++k) {
        double const share = n > 1 ? static_cast<double>(k) / static_cast<double>(n - 1) : 0.0;
        out.push_back(top + ((bottom - top) * share));
    }
    return out;
}

TEST_P(BuildSuitMeshesTest, EachTorsoChevronReachesItsDocumentedSpan) {
    ArmorLayout const layout = armorLayout(GetParam());
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_chest && part.kind != BodyPartKind::k_abdomen) continue;
        SCOPED_TRACE(i);
        std::vector<double> const spans = torsoChevronSpans(layout, part.kind);
        EntityMeshData const& m = m_meshes[i];
        ASSERT_GE(m.vertices.size(), 72 * spans.size());
        V3 const centre = meshLocal(rfu(part.a), jointOf(part));
        double const half_x = rfu(part.half_extents)[0];
        std::size_t const first = m.vertices.size() - (72 * spans.size());
        for (std::size_t k = 0; k < spans.size(); ++k) {
            double reach = 0.0;
            for (std::size_t v = first + (72 * k); v < first + (72 * (k + 1)); ++v) {
                reach = std::max(reach, std::abs(m.vertices[v].position[0] - centre[0]));
            }
            EXPECT_NEAR(reach, spans[k] * half_x, k_tol) << k;
        }
    }
}

// The loft rings of a torso part but the one it shares with the other torso part, as offsets
// (right, up, forward) from the box's centre.
std::vector<std::vector<V3>> unsharedTorsoRings(EntityMeshData const& m, BodyPart const& part,
                                                FrameOffsetMm const& joint) {
    V3 const centre = meshLocal(rfu(part.a), joint);
    std::vector<std::vector<V3>> rings;
    for (std::size_t r = 0; r < static_cast<std::size_t>(k_loft_rings); ++r) {
        std::vector<V3> ring;
        for (std::size_t j = 0; j < static_cast<std::size_t>(k_loft_segments); ++j) {
            ring.push_back(sub(v3(m.vertices[(r * k_loft_segments) + j].position), centre));
        }
        rings.push_back(ring);
    }
    auto const lower = [](std::vector<V3> const& x, std::vector<V3> const& y) {
        return mean(x)[1] < mean(y)[1];
    };
    bool const chest = part.kind == BodyPartKind::k_chest;
    rings.erase(chest ? std::min_element(rings.begin(), rings.end(), lower)
                      : std::max_element(rings.begin(), rings.end(), lower));
    return rings;
}

TEST_P(BuildSuitMeshesTest, TorsoLoftFrontsStayTwoPlatesBehindEveryChevronsOuterChord) {
    ArmorLayout const layout = armorLayout(GetParam());
    double const t = plateThickness(GetParam());
    int checked = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_chest && part.kind != BodyPartKind::k_abdomen) continue;
        std::vector<double> const spans = torsoChevronSpans(layout, part.kind);
        if (spans.empty()) continue;
        ++checked;
        SCOPED_TRACE(i);
        V3 const h = rfu(part.half_extents);  // (right, forward, up)
        for (std::vector<V3> const& ring : unsharedTorsoRings(m_meshes[i], part, jointOf(part))) {
            for (V3 const& p : ring) {
                if (p[2] <= 0.0) continue;
                for (double const span : spans) {
                    double const wing = span * h[0];
                    if (std::abs(p[0]) > wing) continue;
                    double const end_z = h[1] * std::sqrt(1.0 - (span * span));
                    double const chord = h[1] - ((h[1] - end_z) * std::abs(p[0]) / wing);
                    EXPECT_LE(p[2], chord - (2.0 * t) + k_tol) << "span " << span;
                }
            }
        }
    }
    if (checked == 0) GTEST_SKIP() << "no torso chevrons";
}

TEST_P(BuildSuitMeshesTest, AScaledChestsUndersuitFrontStaysInsideTheShrunkenEllipse) {
    ArmorLayout const layout = armorLayout(GetParam());
    if (!layout.chest_scales) GTEST_SKIP() << "no scale mail";
    double const t = plateThickness(GetParam());
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_chest) continue;
        V3 const h = rfu(part.half_extents);  // (right, forward, up)
        double const plates =
            std::max(3.0, std::round(std::numbers::pi * h[0] / mmOf(layout.scale_width)));
        double const f = std::cos(std::numbers::pi / (2.0 * plates)) - (3.0 * t / h[0]);
        ASSERT_GT(f, 0.0);
        for (std::vector<V3> const& ring : unsharedTorsoRings(m_meshes[i], part, jointOf(part))) {
            for (V3 const& p : ring) {
                if (p[2] <= 0.0) continue;
                double const x = p[0] / ((f * h[0]) + k_suit_mesh_envelope_tolerance_mm);
                double const z = p[2] / ((f * h[1]) + k_suit_mesh_envelope_tolerance_mm);
                EXPECT_LE((x * x) + (z * z), 1.0);
            }
        }
        return;
    }
    ADD_FAILURE() << "no chest";
}

}  // namespace
}  // namespace unbound::render3d
