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
#include "src/unbound/animation/thruster_housing.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"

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
constexpr auto k_sphere_ring_points =
    static_cast<std::size_t>(k_suit_sphere_rings * k_loft_segments);
// The vertices and the lip vertices of one suit-mesh chevron (`k_chevron_facets` per wing).
constexpr std::size_t k_chevron_vertices = 72 * static_cast<std::size_t>(k_chevron_facets);
constexpr std::size_t k_chevron_lips = 12 * static_cast<std::size_t>(k_chevron_facets);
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

TEST_P(BuildSuitMeshesTest, EveryVertexLiesWithinTheArmourReachOfItsPartsPrimitive) {
    ArmorLayout const layout = armorLayout(GetParam());
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        FrameOffsetMm const joint = jointOf(part);
        double const reach = mmOf(armorReach(layout, part.kind));
        for (EntityVertex const& v : m_meshes[i].vertices) {
            EXPECT_LE(
                outside(part, bodyFramePoint(v, joint), armorOvershoot(GetParam(), part.kind)),
                reach + k_suit_mesh_envelope_tolerance_mm)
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

TEST_P(BuildSuitMeshesTest, TheHelmetOpticsAndPackKeepTheirTones) {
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
            EXPECT_EQ(toneCount(m, MeshTone::k_primary), m.vertices.size());
            EXPECT_EQ(componentCount(m), 4u + layout.helmet_crest_plates);
        } else if (part.kind == BodyPartKind::k_backpack) {
            EXPECT_GT(toneCount(m, MeshTone::k_primary), 0u);
            EXPECT_GT(toneCount(m, MeshTone::k_emissive), 0u);
        }
    }
}

TEST_P(BuildSuitMeshesTest, EveryLoftedPartStartsWithAClosedUndersuitLoft) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (!startsWithLoft(body()[i].kind) || isJointSphere(body()[i].kind)) continue;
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
            case BodyPartKind::k_thigh:
                EXPECT_EQ(armour > 0u, layout.scale_mail);
                EXPECT_EQ(toneCount(m, MeshTone::k_primary), armour);
                break;
            case BodyPartKind::k_forearm:
                EXPECT_GT(armour, 0u);
                EXPECT_EQ(toneCount(m, MeshTone::k_primary), armour);
                break;
            default:
                EXPECT_EQ(toneCount(m, MeshTone::k_emissive),
                          k_chevron_lips * (layout.shin_chevrons - 1u));
                EXPECT_GE(armour, k_chevron_vertices * layout.shin_chevrons);
                break;
        }
    }
}

// The drawn radius of a joint sphere of `part` on `suit`: the hip as thick as the thigh, every
// other joint its draw share.
double drawnJointRadius(suit::SuitType suit, BodyPart const& part) {
    double const r = mmOf(part.radius);
    if (part.kind == BodyPartKind::k_hip_joint) {
        for (BodyPart const& thigh : suitBody(suit)) {
            if (thigh.kind == BodyPartKind::k_thigh) return std::min(r, mmOf(thigh.radius));
        }
    }
    return k_joint_draw_share * r;
}

TEST_P(BuildSuitMeshesTest, JointSphereRingPointsLieOnTheDrawnSphere) {
    std::size_t const pauldron = armorLayout(GetParam()).shoulder_chevrons;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (!isJointSphere(part.kind)) continue;
        SCOPED_TRACE(i);
        bool const armoured = part.kind == BodyPartKind::k_shoulder_joint;
        EntityMeshData const& m = m_meshes[i];
        ASSERT_EQ(m.vertices.size(),
                  k_sphere_ring_points + 2 + (armoured ? k_chevron_vertices * pauldron : 0u));
        FrameOffsetMm const joint = jointOf(part);
        double const drawn = drawnJointRadius(GetParam(), part);
        for (std::size_t j = 0; j < k_sphere_ring_points; ++j) {
            double const d = dist(bodyFramePoint(m.vertices[j], joint), rfu(part.a));
            EXPECT_NEAR(d, drawn, k_tol) << j;
        }
        EXPECT_EQ(toneCount(m, MeshTone::k_undersuit), k_sphere_ring_points + 2);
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
        ASSERT_GE(m.vertices.size(), k_ring_points + 2);
        EXPECT_EQ(toneCount(m, MeshTone::k_undersuit), k_ring_points + 2);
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

// --- buildChevron ---

ChevronShape testChevron(float drop) {
    return ChevronShape{.half = {100.0f, 150.0f, 60.0f},
                        .top_y = 100.0f,
                        .drop = drop,
                        .height = 20.0f,
                        .thickness = 6.0f,
                        .lift = 12.0f,
                        .tone = MeshTone::k_emissive,
                        .lip_tone = MeshTone::k_emissive};
}

constexpr std::size_t k_wing_vertices = 36;
constexpr std::size_t k_wing_triangles = 12;

// buildChevron's documented corner `k` (0 on the centre line, `facets` at the end) of the right
// wing: its inner lower edge point, moved `lift` out on the upper edge and `thickness` further out
// on the outer surface.
V3 documentedCorner(ChevronShape const& c, int k, bool upper, bool outer) {
    double const end_angle = std::asin(static_cast<double>(c.span));
    double const step = end_angle / c.facets;
    double const sag = 1.0 - std::cos(step / 2.0);
    double gap = 0.0;
    for (int const piece : {k - 1, k}) {
        if (piece < 0 || piece >= c.facets) continue;
        gap = std::max(gap, sag / std::cos((piece + 0.5) * step));
    }
    double const x = c.half[0] * std::sin(k * step);
    double const end_x = c.half[0] * std::sin(end_angle);
    double const lower = (c.top_y - c.drop - c.height) + (c.drop * x / end_x);
    double const z = (c.half[2] * (std::cos(k * step) + gap)) + (upper ? c.lift : 0.0f) +
                     (outer ? c.thickness : 0.0f);
    return {x, lower + (upper ? c.height : 0.0f), z};
}

// buildChevron's documented bound on `z`: `half.z (1 + max_k g_k) + lift + thickness`.
double documentedMaxZ(ChevronShape const& c) {
    double top = 0.0;
    for (int k = 0; k <= c.facets; ++k) {
        V3 const corner = documentedCorner(c, k, false, false);
        top = std::max(top, corner[2] - (c.half[2] * std::cos(std::asin(corner[0] / c.half[0]))));
    }
    return c.half[2] + top + c.lift + c.thickness;
}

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
        for (int k = 0; k < 2; ++k) EXPECT_LE(std::abs(v.position[k]), c.half[k] + 1e-3) << k;
        EXPECT_LE(v.position[2], documentedMaxZ(c) + 1e-3);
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

TEST(BuildChevronTest, TwoMirroredClosedOutwardWingsWithinTheirBounds) {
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

// --- appendMesh ---

void expectSameVertex(EntityVertex const& a, EntityVertex const& b) {
    EXPECT_EQ(a.position, b.position);
    EXPECT_EQ(a.normal, b.normal);
    EXPECT_EQ(a.tone, b.tone);
}

TEST(AppendMeshTest, CountsAddAndTheAppendedIndicesAreOffset) {
    EntityMeshData const first = buildThrusterPod(40.0f);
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

TEST_P(BuildSuitMeshesTest, ArmouredTrianglesAreHardEdged) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPartKind const kind = body()[i].kind;
        if (kind == BodyPartKind::k_head || kind == BodyPartKind::k_backpack) continue;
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

// --- PLAN-thruster-pods: buildThrusterPod, thrusterPodOutlet; buildThrusterHousing ---

constexpr std::array<float, 3> k_pod_radii = {12.5f, 35.0f, 45.0f};

TEST(BuildThrusterPodTest, EveryVertexLiesWithinItsDocumentedBounds) {
    for (float const r : k_pod_radii) {
        SCOPED_TRACE(r);
        EntityMeshData const m = buildThrusterPod(r);
        ASSERT_FALSE(m.vertices.empty());
        expectIndicesValid(m);
        expectUnitNormals(m);
        for (EntityVertex const& v : m.vertices) {
            EXPECT_LE(len(v3(v.position)), r + 1e-3);
            EXPECT_LE(v.position[2], 0.8 * r + 1e-3);
        }
    }
}

TEST(BuildThrusterPodTest, SecondaryVerticesLieOnlyOnTheCutOutFloor) {
    for (float const r : k_pod_radii) {
        SCOPED_TRACE(r);
        EntityMeshData const m = buildThrusterPod(r);
        NozzleOutlet const outlet = thrusterPodOutlet(r);
        std::size_t secondary = 0;
        for (EntityVertex const& v : m.vertices) {
            if (v.tone != static_cast<std::uint32_t>(MeshTone::k_secondary)) continue;
            ++secondary;
            EXPECT_NEAR(v.position[2], k_pod_outlet_depth_share * r, 1e-3);
            EXPECT_NEAR(v.normal[2], 1.0f, 1e-3);
            EXPECT_LE(dist(v3(v.position), v3(outlet.center)), outlet.radius + 1e-3);
        }
        EXPECT_GT(secondary, 0u);
    }
}

TEST(BuildThrusterPodTest, IsClosedAndOutward) {
    for (float const r : k_pod_radii) {
        SCOPED_TRACE(r);
        EntityMeshData const m = buildThrusterPod(r);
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

TEST(ThrusterPodOutletTest, IsTheCutOutFloor) {
    for (float const r : k_pod_radii) {
        SCOPED_TRACE(r);
        NozzleOutlet const outlet = thrusterPodOutlet(r);
        EXPECT_LT(dist(v3(outlet.center), V3{0.0, 0.0, k_pod_outlet_depth_share * r}), 1e-4);
        EXPECT_NEAR(outlet.radius, k_pod_outlet_radius_share * r, 1e-4);
    }
}

// The flame's outlet radius is the pod outlet disc's radius.
TEST(ThrusterPodOutletTest, TheFlameLeavesTheOutletExactlyAsWideAsTheDisc) {
    for (float const r : k_pod_radii) {
        if (r != std::floor(r)) continue;
        SCOPED_TRACE(r);
        EXPECT_NEAR(thrusterFlameRadiusMm(static_cast<int>(r) * mm, 0.0, 300.0),
                    thrusterPodOutlet(r).radius, 1e-4);
    }
}

constexpr std::array<suit::SuitType, 3> k_pod_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

TEST(BuildThrusterHousingTest, NoBoneWithoutAPodHasAHousing) {
    for (suit::SuitType const suit : k_pod_suits) {
        expectEmpty(buildThrusterHousing(suit, Bone::k_head));
    }
    expectEmpty(buildThrusterHousing(suit::SuitType::k_light, Bone::k_left_shin));
    expectEmpty(buildThrusterHousing(suit::SuitType::k_light, Bone::k_right_shin));
}

// Body-frame (right, forward, up) as mesh axes (right, up, forward).
V3 meshAxes(V3 const& rfu_vec) { return {rfu_vec[0], rfu_vec[2], rfu_vec[1]}; }

std::array<float, 3> f3(V3 const& a) {
    return {static_cast<float>(a[0]), static_cast<float>(a[1]), static_cast<float>(a[2])};
}

// The housing of `bone` is primary, closed, encloses a positive volume, and no vertex lies inside
// the recess of one of the bone's pods (no housing inside an orb).
void expectHousingOf(suit::SuitType suit, Bone bone) {
    EntityMeshData const m = buildThrusterHousing(suit, bone);
    ASSERT_FALSE(m.vertices.empty());
    expectIndicesValid(m);
    EXPECT_EQ(toneCount(m, MeshTone::k_primary), m.vertices.size());
    expectClosedByPosition(m);
    EXPECT_GT(signedVolume6(m), 0.0);
    V3 const joint = rfu(suitSkeleton(suit).joint[static_cast<std::size_t>(bone)]);
    for (EntityVertex const& v : m.vertices) {
        for (ThrusterGeometry const& pod : suitThrusters(suit)) {
            if (thrusterBone(pod) != bone) continue;
            V3 const centre = meshAxes(sub(rfu(pod.center), joint));
            EXPECT_GE(dist(v3(v.position), centre),
                      (k_housing_recess_share * mmOf(pod.radius)) - 0.5);
        }
    }
}

TEST(BuildThrusterHousingTest, TheChestCarriesAPrimaryHousingForItsPackPods) {
    for (suit::SuitType const suit : k_pod_suits) {
        SCOPED_TRACE(suit::name(suit));
        expectHousingOf(suit, Bone::k_chest);
    }
}

TEST(BuildThrusterHousingTest, EachShinWithBootPodsCarriesItsHousing) {
    for (suit::SuitType const suit : {suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        for (Bone const shin : {Bone::k_left_shin, Bone::k_right_shin}) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " " << static_cast<int>(shin));
            expectHousingOf(suit, shin);
        }
    }
}

// A housing vertex in the body frame (right, forward, up).
V3 housingBodyPoint(EntityVertex const& v, V3 const& joint) {
    V3 const p = v3(v.position);
    return add(joint, V3{p[0], p[2], p[1]});
}

std::vector<Bone> housingBones(suit::SuitType suit) {
    if (suit == suit::SuitType::k_light) return {Bone::k_chest};
    return {Bone::k_chest, Bone::k_left_shin, Bone::k_right_shin};
}

// Every vertex lies within the documented reach of some pod centre on the bone.
TEST(BuildThrusterHousingTest, EveryVertexIsWithinReachOfAPodOnTheBone) {
    double const share =
        k_housing_collar_share + k_housing_collar_depth_share + k_housing_blend_share;
    for (suit::SuitType const suit : k_pod_suits) {
        for (Bone const bone : housingBones(suit)) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " " << static_cast<int>(bone));
            ThrusterHousingSolid const solid = thrusterHousingSolid(suit, bone);
            EntityMeshData const m = buildThrusterHousing(suit, bone);
            ASSERT_FALSE(m.vertices.empty());
            V3 const joint = rfu(suitSkeleton(suit).joint[static_cast<std::size_t>(bone)]);
            for (EntityVertex const& v : m.vertices) {
                V3 const p = housingBodyPoint(v, joint);
                bool within = false;
                for (ThrusterHousingComponent const& c : solid.components) {
                    double const bridge = c.bridge_end ? magnitude(*c.bridge_end - c.center) : 0.0;
                    double const reach = (share * c.radius) + (2.0 * k_housing_cell_mm) + bridge;
                    within =
                        within || dist(p, V3{c.center.x, c.center.y, c.center.z}) <= reach + 1e-3;
                }
                EXPECT_TRUE(within);
            }
        }
    }
}

// Each embedded pod's housing enters its mount part and each holder pod's enters the pack.
TEST(BuildThrusterHousingTest, EachPodsHousingEntersItsMountOrThePack) {
    for (suit::SuitType const suit : k_pod_suits) {
        std::span<BodyPart const> const body = suitBody(suit);
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (Bone const bone : housingBones(suit)) {
            EntityMeshData const m = buildThrusterHousing(suit, bone);
            V3 const joint = rfu(suitSkeleton(suit).joint[static_cast<std::size_t>(bone)]);
            for (ThrusterGeometry const& pod : pods) {
                if (thrusterBone(pod) != bone) continue;
                SCOPED_TRACE(::testing::Message()
                             << suit::name(suit) << " role " << static_cast<int>(pod.role)
                             << " side " << static_cast<int>(pod.side));
                Vec3<double> const c{mmOf(pod.center.right), mmOf(pod.center.forward),
                                     mmOf(pod.center.up)};
                BodyPart const* mount = nullptr;
                if (thrusterHousingKind(pod.role) == ThrusterHousingKind::k_embedded) {
                    double best = 0.0;
                    for (BodyPart const& part : body) {
                        if (bodyPartBones(part.kind, part.side).bone != bone) continue;
                        double const o = detail::thrusterOutsideOf(part, c);
                        if (mount == nullptr || o < best) {
                            mount = &part;
                            best = o;
                        }
                    }
                } else {
                    for (BodyPart const& part : body) {
                        if (part.kind == BodyPartKind::k_backpack) mount = &part;
                    }
                }
                ASSERT_NE(mount, nullptr);
                bool entered = false;
                for (EntityVertex const& v : m.vertices) {
                    V3 const p = housingBodyPoint(v, joint);
                    entered = entered || detail::thrusterOutsideOf(
                                             *mount, Vec3<double>{p[0], p[1], p[2]}) < 0.0;
                }
                EXPECT_TRUE(entered);
            }
        }
    }
}

TEST(BuildThrusterHousingTest, TheLeftAndRightShinHousingsMirrorEachOther) {
    for (suit::SuitType const suit : {suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        SCOPED_TRACE(suit::name(suit));
        EntityMeshData const left = buildThrusterHousing(suit, Bone::k_left_shin);
        EntityMeshData const right = buildThrusterHousing(suit, Bone::k_right_shin);
        ASSERT_EQ(left.vertices.size(), right.vertices.size());
        V3 const lj = rfu(suitSkeleton(suit).joint[static_cast<std::size_t>(Bone::k_left_shin)]);
        V3 const rj = rfu(suitSkeleton(suit).joint[static_cast<std::size_t>(Bone::k_right_shin)]);
        std::vector<V3> right_points;
        for (EntityVertex const& v : right.vertices)
            right_points.push_back(housingBodyPoint(v, rj));
        for (EntityVertex const& v : left.vertices) {
            V3 const p = housingBodyPoint(v, lj);
            V3 const mirror{-p[0], p[1], p[2]};
            double nearest = 1e9;
            for (V3 const& q : right_points) nearest = std::min(nearest, dist(mirror, q));
            EXPECT_LT(nearest, 1e-2);
        }
    }
}

// Strictly closed: for every suit and bone, every edge (between positions rounded to 1e-3 mm) has
// exactly two triangles, one along it and one against it.
TEST(BuildThrusterHousingTest, EveryEdgeHasExactlyTwoOppositelyWoundTriangles) {
    using Key = std::tuple<long long, long long, long long>;
    for (suit::SuitType const suit : k_pod_suits) {
        for (std::size_t b = 0; b < k_bone_count; ++b) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << b);
            EntityMeshData const m = buildThrusterHousing(suit, static_cast<Bone>(b));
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
            int bad = 0;
            for (auto const& [edge, count] : edges) {
                auto const reverse = edges.find({edge.second, edge.first});
                if (count != 1 || reverse == edges.end() || reverse->second != 1) ++bad;
            }
            EXPECT_EQ(bad, 0);
        }
    }
}

TEST(BuildThrusterHousingTest, IsDeterministic) {
    for (suit::SuitType const suit : k_pod_suits) {
        EntityMeshData const a = buildThrusterHousing(suit, Bone::k_chest);
        EntityMeshData const b = buildThrusterHousing(suit, Bone::k_chest);
        ASSERT_EQ(a.vertices.size(), b.vertices.size());
        EXPECT_EQ(a.indices, b.indices);
        for (std::size_t i = 0; i < a.vertices.size(); ++i) {
            EXPECT_EQ(a.vertices[i].position, b.vertices[i].position);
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

std::size_t scaleVertices(suit::SuitType suit, std::size_t i);

// No shin plate vertex lies inside one of its shin's `podKeepOuts` spheres and no scale vertex
// inside one of its `podScaleKeepOuts` spheres. The shin mesh is the undersuit loft, the scale
// mail, then the plates.
TEST_P(BuildSuitMeshesTest, NoShinArmourVertexLiesInsideAPodKeepOut) {
    int checked = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_shin) continue;
        Bone const bone = bodyPartBones(part.kind, part.side).bone;
        std::vector<KeepOutSphere> const plate_spheres = podKeepOuts(GetParam(), bone);
        std::vector<KeepOutSphere> const scale_spheres = podScaleKeepOuts(GetParam(), bone);
        if (plate_spheres.empty()) continue;
        ++checked;
        SCOPED_TRACE(i);
        std::size_t const scales_begin = k_ring_points + 2;
        std::size_t const scales_end = scales_begin + scaleVertices(GetParam(), i);
        for (std::size_t v = 0; v < m_meshes[i].vertices.size(); ++v) {
            EntityVertex const& vertex = m_meshes[i].vertices[v];
            if (vertex.tone == static_cast<std::uint32_t>(MeshTone::k_undersuit)) continue;
            bool const scale = v >= scales_begin && v < scales_end;
            for (KeepOutSphere const& sphere : scale ? scale_spheres : plate_spheres) {
                EXPECT_GE(dist(v3(vertex.position), v3(sphere.center)), sphere.radius - k_tol) << v;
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

TEST(BuildChevronTest, EverySpanAndDropSignGivesTwoMirroredClosedOutwardWingsWithinBounds) {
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

TEST(BuildChevronTest, TheInnerLowerEdgeRunsFromTheCentreLineToTheSpanClearOfTheEllipse) {
    for (float const span : k_spans) {
        for (float const drop : k_drops) {
            SCOPED_TRACE(::testing::Message() << "span " << span << " drop " << drop);
            ChevronShape const c = spanChevron(drop, span);
            EntityMeshData const m = buildChevron(c);
            ASSERT_EQ(m.vertices.size(), 2 * k_wing_vertices);
            EXPECT_TRUE(rightWingHas(m, documentedCorner(c, 1, false, false)));
            EXPECT_TRUE(rightWingHas(m, documentedCorner(c, 0, false, false)));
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

TEST(BuildChevronTest, ADistinctLipToneMarksExactlyTheTwoUpwardFacingTopFaces) {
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
                EXPECT_GT(v.normal[1], 0.0f) << i;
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

// The lowest along-coordinate (y) of each slab of `m` among its first `slabs` slabs.
std::vector<double> slabLows(EntityMeshData const& m, std::size_t slabs) {
    std::vector<double> lows;
    for (std::size_t k = 0; k < slabs; ++k) {
        double lo = 1e9;
        for (std::size_t i = 0; i < k_slab_vertices; ++i) {
            lo = std::min(lo,
                          static_cast<double>(m.vertices[(k * k_slab_vertices) + i].position[1]));
        }
        lows.push_back(lo);
    }
    return lows;
}

// A sphere crossing facet 0 mid-length splits that facet into strips, the reached ones cut in two
// clear of the sphere; facet 1, which it does not reach, stays one slab.
TEST(BuildTubeShellTest, ASphereCrossingOneFacetMidLengthSplitsItIntoStripsClearOfTheSphere) {
    TubeShellShape const s = testShell(0.5f, 2, 20.0f);
    // Just inside facet 0's outer face, far from facet 1.
    std::array<KeepOutSphere, 1> const crossing = {
        sphereAt(shellPoint(k_facet0_mid, 40.0, k_shell_length / 2.0), 10.0)};
    EntityMeshData const m = buildTubeShell(s, crossing);
    expectWellFormedShell(s, crossing);
    std::size_t const slabs = m.vertices.size() / k_slab_vertices;
    EXPECT_GT(slabs - 1, static_cast<std::size_t>(k_tube_keep_out_strips));
    // The untouched facet, emitted last, is its slab without keep-out.
    EntityMeshData const plain = buildTubeShell(s, {});
    std::size_t const last = m.vertices.size() - k_slab_vertices;
    for (std::size_t i = 0; i < k_slab_vertices; ++i) {
        EXPECT_EQ(m.vertices[last + i].position, plain.vertices[k_slab_vertices + i].position) << i;
    }
}

// A sphere holding all of facet 0's slab removes that facet; only facet 1 (x >= 0) keeps
// vertices, cut where the sphere reaches it.
TEST(BuildTubeShellTest, ASphereHoldingAFacetsWholeSlabRemovesThatFacet) {
    TubeShellShape const s = testShell(0.5f, 2, 20.0f);
    std::array<KeepOutSphere, 1> const holding = {
        sphereAt(shellPoint(k_facet0_mid, 30.0, k_shell_length / 2.0), 160.0)};
    EntityMeshData const m = buildTubeShell(s, holding);
    expectWellFormedShell(s, holding);
    for (EntityVertex const& v : m.vertices) EXPECT_GE(v.position[0], -1e-3);
}

// A sphere reaching into facet 0's start profile drops the profile piece of every strip it reaches
// below its centre, so those strips start past the sphere's centre, at most at its upper bound.
TEST(BuildTubeShellTest, ASphereReachingIntoTheStartProfileMakesTheReachedStripsStartPastIt) {
    TubeShellShape const s = testShell(0.5f, 2, 20.0f);
    double const c = 5.0;
    double const rho = 10.0;
    std::array<KeepOutSphere, 1> const at_start = {
        sphereAt(shellPoint(k_facet0_mid, 40.0, c), rho)};
    EntityMeshData const m = buildTubeShell(s, at_start);
    expectWellFormedShell(s, at_start);
    std::vector<double> const lows = slabLows(m, (m.vertices.size() / k_slab_vertices) - 1);
    ASSERT_FALSE(lows.empty());
    double const highest = *std::max_element(lows.begin(), lows.end());
    EXPECT_GT(highest, c);
    EXPECT_LE(highest, c + rho + 1e-3);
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

TEST(PodKeepOutsTest, OneSphereOfThePodsBallRadiusPerPodOfTheBoneInSuitOrder) {
    for (suit::SuitType const suit : k_pod_suits) {
        for (std::size_t b = 0; b < k_bone_count; ++b) {
            auto const bone = static_cast<Bone>(b);
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << b);
            V3 const joint = rfu(suitSkeleton(suit).joint[b]);
            std::vector<KeepOutSphere> expected;
            for (ThrusterGeometry const& pod : suitThrusters(suit)) {
                if (thrusterBone(pod) != bone) continue;
                expected.push_back(
                    sphereAt(meshAxes(sub(rfu(pod.center), joint)), mmOf(pod.radius)));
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

// Per pod of the bone, in suit order: the sphere of radius sqrt(2) r about the point r out from
// the pod's centre along its idle axis (the sphere through the orb's lip circle).
TEST(PodKeepOutsTest, ScaleKeepOutsAreOneLipSpherePerPodOfTheBoneInSuitOrder) {
    for (suit::SuitType const suit : k_pod_suits) {
        for (std::size_t b = 0; b < k_bone_count; ++b) {
            auto const bone = static_cast<Bone>(b);
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << b);
            V3 const joint = rfu(suitSkeleton(suit).joint[b]);
            std::vector<KeepOutSphere> expected;
            for (ThrusterGeometry const& pod : suitThrusters(suit)) {
                if (thrusterBone(pod) != bone) continue;
                Vec3<double> const axis = thrusterIdleAxis(pod.role, pod.side);
                V3 const n = meshAxes(V3{axis.x, axis.y, axis.z});
                V3 const c = meshAxes(sub(rfu(pod.center), joint));
                double const r = mmOf(pod.radius);
                expected.push_back(
                    sphereAt(V3{c[0] + (r * n[0]), c[1] + (r * n[1]), c[2] + (r * n[2])},
                             std::numbers::sqrt2 * r));
            }
            std::vector<KeepOutSphere> const actual = podScaleKeepOuts(suit, bone);
            ASSERT_EQ(actual.size(), expected.size());
            for (std::size_t i = 0; i < actual.size(); ++i) {
                EXPECT_LT(dist(v3(actual[i].center), v3(expected[i].center)), 1e-3) << i;
                EXPECT_NEAR(actual[i].radius, expected[i].radius, 1e-3) << i;
            }
        }
    }
}

// Each scale keep-out holds every point of its orb's exhaust half (sampled on the surface).
TEST(PodKeepOutsTest, EachScaleKeepOutHoldsItsOrbsWholeExhaustHalf) {
    for (suit::SuitType const suit : k_pod_suits) {
        for (Bone const bone : {Bone::k_left_shin, Bone::k_right_shin, Bone::k_chest}) {
            SCOPED_TRACE(::testing::Message()
                         << suit::name(suit) << " bone " << static_cast<int>(bone));
            std::vector<KeepOutSphere> const balls = podKeepOuts(suit, bone);
            std::vector<KeepOutSphere> const scales = podScaleKeepOuts(suit, bone);
            ASSERT_EQ(balls.size(), scales.size());
            for (std::size_t i = 0; i < balls.size(); ++i) {
                V3 const c = v3(balls[i].center);
                V3 const s = v3(scales[i].center);
                double const r = balls[i].radius;
                V3 const n = {(s[0] - c[0]) / r, (s[1] - c[1]) / r, (s[2] - c[2]) / r};
                // Sample the hemisphere surface {|p - c| = r, (p - c) . n >= 0} on a grid of
                // directions; the interior lies within it too since the sphere is convex.
                for (int a = -10; a <= 10; ++a) {
                    for (int e = -10; e <= 10; ++e) {
                        for (int f = -10; f <= 10; ++f) {
                            V3 d = {a / 10.0, e / 10.0, f / 10.0};
                            double const len = std::sqrt(dot(d, d));
                            if (len < 1e-9) continue;
                            if (dot(d, n) < 0.0) continue;
                            V3 const p = {c[0] + (r * d[0] / len), c[1] + (r * d[1] / len),
                                          c[2] + (r * d[2] / len)};
                            EXPECT_LE(dist(p, s), scales[i].radius + 1e-3);
                        }
                    }
                }
            }
        }
    }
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

// How far the plates sit outside the undersuit: S of buildSuitMeshes' Doxygen.
double plateSurface(suit::SuitType suit) {
    ArmorLayout const layout = armorLayout(suit);
    return layout.scale_mail ? 4.0 * mmOf(layout.scale_thickness) : 0.0;
}

// The scale mail vertex count of part `i` of `suit` as buildSuitMeshes' Doxygen builds it.
std::size_t scaleVertices(suit::SuitType suit, std::size_t i) {
    ArmorLayout const layout = armorLayout(suit);
    BodyPart const& part = suitBody(suit)[i];
    if (!layout.scale_mail || !scaleMailCovers(part.kind)) return 0;
    std::vector<KeepOutSphere> const keep_out =
        part.kind == BodyPartKind::k_shin
            ? podScaleKeepOuts(suit, bodyPartBones(part.kind, part.side).bone)
            : std::vector<KeepOutSphere>{};
    return buildScaleMail(
               ScaleMailShape{.rings = undersuitRings(suit, i),
                              .width = static_cast<float>(mmOf(layout.scale_width)),
                              .length = static_cast<float>(mmOf(layout.scale_length)),
                              .overlap = static_cast<float>(layout.scale_overlap_percent / 100.0),
                              .thickness = static_cast<float>(mmOf(layout.scale_thickness)),
                              .tone = MeshTone::k_primary},
               keep_out)
        .vertices.size();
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
            .radius = static_cast<float>(r + plateSurface(GetParam()) + t),
            .arc = 0.5f,
            .facets = 6,
            .thickness = static_cast<float>(t),
            .start_point = static_cast<float>(r_elbow),
            .tone = MeshTone::k_primary};
        EntityMeshData const shell = buildTubeShell(documented, {});
        ASSERT_FALSE(shell.vertices.empty());
        std::size_t const scales = scaleVertices(GetParam(), i);
        EXPECT_EQ(m.vertices.size(), k_ring_points + 2 + scales + shell.vertices.size());
        EXPECT_EQ(toneCount(m, MeshTone::k_primary), scales + shell.vertices.size());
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
        std::size_t const loft = k_ring_points + 2 + scaleVertices(GetParam(), i);
        ASSERT_GT(m.vertices.size(), loft + (k_chevron_vertices * n));
        std::size_t const tube = m.vertices.size() - loft - (k_chevron_vertices * n);
        EXPECT_EQ(tube % k_slab_vertices, 0u);
        EXPECT_EQ(toneCount(m, MeshTone::k_emissive), k_chevron_lips * (n - 1));
        EXPECT_EQ(toneCount(m, MeshTone::k_primary),
                  m.vertices.size() - (k_ring_points + 2) - (k_chevron_lips * (n - 1)));
        // The chevrons reach past `a`, at most L / 6.
        FrameOffsetMm const joint = jointOf(part);
        V3 const a = rfu(part.a);
        V3 const u = unit(sub(rfu(part.b), a));
        double least = 1e9;
        for (std::size_t k = loft; k < loft + (k_chevron_vertices * n); ++k) {
            least = std::min(least, dot(sub(bodyFramePoint(m.vertices[k], joint), a), u));
        }
        EXPECT_LT(least, 0.0);
        EXPECT_GE(least, -armorOvershoot(GetParam(), BodyPartKind::k_shin) - k_tol);
    }
}

TEST_P(BuildSuitMeshesTest, AJointSpheresRingsLieOnItsDrawnRadius) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (!isJointSphere(part.kind)) continue;
        SCOPED_TRACE(i);
        FrameOffsetMm const joint = jointOf(part);
        double const drawn = drawnJointRadius(GetParam(), part);
        for (std::size_t j = 0; j < k_sphere_ring_points; ++j) {
            EXPECT_NEAR(dist(bodyFramePoint(m_meshes[i].vertices[j], joint), rfu(part.a)), drawn,
                        k_tol)
                << j;
        }
        if (part.kind == BodyPartKind::k_shoulder_joint) continue;
        EXPECT_EQ(m_meshes[i].vertices.size(), k_sphere_ring_points + 2);
    }
}

TEST_P(BuildSuitMeshesTest, ThePauldronSitsHighAndOutboardWithGlowingLipsOnItsLowerChevrons) {
    std::size_t const n = armorLayout(GetParam()).shoulder_chevrons;
    if (n == 0) GTEST_SKIP() << "no pauldron";
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_shoulder_joint || part.side != BodySide::k_right) continue;
        EntityMeshData const& m = m_meshes[i];
        ASSERT_EQ(m.vertices.size(), k_sphere_ring_points + 2 + (k_chevron_vertices * n));
        EXPECT_EQ(toneCount(m, MeshTone::k_emissive), k_chevron_lips * (n - 1));
        EXPECT_EQ(toneCount(m, MeshTone::k_primary),
                  (k_chevron_vertices * n) - (k_chevron_lips * (n - 1)));
        double const r = mmOf(part.radius);
        FrameOffsetMm const joint = jointOf(part);
        V3 const c = rfu(part.a);
        for (std::size_t k = k_sphere_ring_points + 2; k < m.vertices.size(); ++k) {
            V3 const p = bodyFramePoint(m.vertices[k], joint);
            EXPECT_GE(p[2], c[2] - (r / 5.0) - k_tol) << k;
            EXPECT_GE(p[0], c[0] - (r / 5.0) - k_tol) << k;
        }
        return;
    }
    ADD_FAILURE() << "no right shoulder";
}

TEST_P(BuildSuitMeshesTest, TheAbdomenCarriesTwoGlutealSpheresAfterItsLoft) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_abdomen) continue;
        EntityMeshData const& m = m_meshes[i];
        std::size_t const loft = k_ring_points + 2;
        std::size_t const glute = k_sphere_ring_points + 2;
        ASSERT_GE(m.vertices.size(), loft + (2 * glute));
        V3 const h = rfu(part.half_extents);
        double const rho = std::min({h[0], h[1], h[2]}) / 2.0;
        V3 const c = rfu(part.a);
        FrameOffsetMm const joint = jointOf(part);
        for (std::size_t side = 0; side < 2; ++side) {
            SCOPED_TRACE(side);
            double const sign = side == 0 ? 1.0 : -1.0;
            V3 const centre = add(c, V3{sign * h[0] / 2.0, -h[1] + rho, -h[2] + rho});
            std::size_t const first = loft + (glute * side);
            for (std::size_t k = first; k < first + glute; ++k) {
                EXPECT_EQ(m.vertices[k].tone, static_cast<std::uint32_t>(MeshTone::k_undersuit));
            }
            for (std::size_t k = first; k < first + k_sphere_ring_points; ++k) {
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

// The upper edge (highest y) and the lower edge (lowest y) of a chevron folded onto x >= 0, at
// across-coordinate `x`.
struct ChevronEdges {
    double upper;
    double outer_lower;
};

ChevronEdges edgesAt(std::vector<V3> const& wing, double x) {
    double upper = -1e9;
    double lower = 1e9;
    for (V3 const& q : wing) {
        if (std::abs(q[0] - x) > k_tol) continue;
        upper = std::max(upper, q[1]);
        lower = std::min(lower, q[1]);
    }
    EXPECT_GT(upper, -1e9) << "no vertex at x " << x;
    return {upper, lower};
}

TEST_P(BuildSuitMeshesTest, TheShinChevronsLapByAThirdOfTheirHeightAtEveryXWithGlowingLips) {
    std::size_t const n = armorLayout(GetParam()).shin_chevrons;
    double const overshoot = armorOvershoot(GetParam(), BodyPartKind::k_shin);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_shin) continue;
        SCOPED_TRACE(i);
        EntityMeshData const& m = m_meshes[i];
        std::size_t const loft = k_ring_points + 2 + scaleVertices(GetParam(), i);
        ASSERT_GE(n, 1u);
        ASSERT_GT(m.vertices.size(), loft + (k_chevron_vertices * n));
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
            std::size_t const first = loft + (k_chevron_vertices * k);
            std::vector<V3> wing;
            std::size_t lips = 0;
            for (std::size_t v = first; v < first + k_chevron_vertices; ++v) {
                V3 const q = box.of(v3(m.vertices[v].position));
                EXPECT_GT(q[2], 0.0) << "chevron vertex behind the shin's axis";
                // Both wings folded onto |x| (they are mirror images).
                wing.push_back({std::abs(q[0]), q[1], q[2]});
                lips += m.vertices[v].tone == static_cast<std::uint32_t>(MeshTone::k_emissive) ? 1u
                                                                                               : 0u;
            }
            EXPECT_EQ(lips, k > 0 ? k_chevron_lips : 0u);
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
        TubeShellShape const documented{
            .start = f3(add(a, scale(u, big_r))),
            .end = f3(b),
            .side = f3(orthogonalTo(V3{0.0, 0.0, -1.0}, u)),
            .radius = static_cast<float>(big_r + plateSurface(GetParam()) + t),
            .arc = static_cast<float>(k_shin_tube_arc),
            .facets = k_shin_tube_facets,
            .thickness = static_cast<float>(t),
            .start_point = static_cast<float>(-big_r),
            .tone = MeshTone::k_primary};
        EntityMeshData const tube = buildTubeShell(
            documented, podKeepOuts(GetParam(), bodyPartBones(part.kind, part.side).bone));
        ASSERT_FALSE(tube.vertices.empty());
        EXPECT_EQ(m.vertices.size(), k_ring_points + 2 + scaleVertices(GetParam(), i) +
                                         (k_chevron_vertices * n) + tube.vertices.size());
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
        ASSERT_GE(m.vertices.size(), k_chevron_vertices * spans.size());
        V3 const centre = meshLocal(rfu(part.a), jointOf(part));
        double const half_x = rfu(part.half_extents)[0] + plateSurface(GetParam()) +
                              (layout.scale_mail ? plateThickness(GetParam()) : 0.0);
        std::size_t const first = m.vertices.size() - (k_chevron_vertices * spans.size());
        for (std::size_t k = 0; k < spans.size(); ++k) {
            double reach = 0.0;
            for (std::size_t v = first + (k_chevron_vertices * k);
                 v < first + (k_chevron_vertices * (k + 1)); ++v) {
                reach = std::max(reach, std::abs(m.vertices[v].position[0] - centre[0]));
            }
            EXPECT_NEAR(reach, spans[k] * half_x, k_tol) << k;
        }
    }
}

// --- PLAN-plate-redesign-second-pass: buildChevron's lift ---

TEST(BuildChevronTest, TheUpperEdgeIsLiftFurtherOutAndTheOuterSurfaceThicknessFurther) {
    for (float const span : k_spans) {
        for (float const drop : k_drops) {
            SCOPED_TRACE(::testing::Message() << "span " << span << " drop " << drop);
            ChevronShape const c = spanChevron(drop, span);
            EntityMeshData const m = buildChevron(c);
            ASSERT_EQ(m.vertices.size(), 2 * k_wing_vertices);
            for (int const k : {0, 1}) {
                for (bool const upper : {false, true}) {
                    for (bool const outer : {false, true}) {
                        EXPECT_TRUE(rightWingHas(m, documentedCorner(c, k, upper, outer)))
                            << k << upper << outer;
                    }
                }
            }
        }
    }
}

TEST(BuildChevronTest, TheLipVerticesAreTheTopFacesUpperEdges) {
    ChevronShape c = spanChevron(30.0f, 0.8f);
    c.lip_tone = MeshTone::k_emissive;
    EntityMeshData const m = buildChevron(c);
    ASSERT_EQ(m.vertices.size(), 2 * k_wing_vertices);
    V3 const centre = documentedCorner(c, 0, false, false);
    V3 const end = documentedCorner(c, 1, false, false);
    for (EntityVertex const& v : m.vertices) {
        if (v.tone != static_cast<std::uint32_t>(MeshTone::k_emissive)) continue;
        // On the upper edge: at the end height or the point height, between inner and outer.
        double const x = std::abs(v.position[0]);
        double const share = x / end[0];
        double const top = c.top_y - (c.drop * (1.0 - share));
        EXPECT_NEAR(v.position[1], top, 1e-3);
        double const inner_lower = centre[2] + ((end[2] - centre[2]) * share);
        EXPECT_GE(v.position[2], inner_lower + c.lift - 1e-3);
        EXPECT_LE(v.position[2], inner_lower + c.lift + c.thickness + 1e-3);
    }
}

TEST(BuildChevronTest, ANegativeLiftIsEmptyAndAZeroLiftIsNot) {
    ChevronShape c = spanChevron(30.0f, 0.8f);
    c.lift = -1.0f;
    expectEmpty(buildChevron(c));
    c.lift = 0.0f;
    EXPECT_EQ(buildChevron(c).vertices.size(), 2 * k_wing_vertices);
}

// --- buildSurfaceChevron ---

SurfaceChevron testSurfaceChevron() {
    return SurfaceChevron{.tip = {10.0f, -20.0f, 30.0f},
                          .toward = {0.0f, 1.0f, 0.0f},
                          .normal = {0.0f, 0.0f, 1.0f},
                          .width = 50.0f,
                          .length = 80.0f,
                          .thickness = 3.0f,
                          .lift = 6.0f,
                          .tone = MeshTone::k_primary,
                          .lip_tone = MeshTone::k_emissive};
}

// (across, along, normal) coordinates of `p` in the chevron's tip frame.
V3 tipFrame(SurfaceChevron const& c, V3 const& p) {
    V3 const d = sub(p, v3(c.tip));
    V3 const across = cross(v3(c.normal), v3(c.toward));
    return {dot(d, across), dot(d, v3(c.toward)), dot(d, v3(c.normal))};
}

TEST(BuildSurfaceChevronTest, ANonPositiveSizeOrNegativeLiftIsEmpty) {
    for (int k = 0; k < 4; ++k) {
        SurfaceChevron c = testSurfaceChevron();
        if (k == 0) c.width = 0.0f;
        if (k == 1) c.length = -1.0f;
        if (k == 2) c.thickness = 0.0f;
        if (k == 3) c.lift = -0.5f;
        expectEmpty(buildSurfaceChevron(c));
    }
    SurfaceChevron c = testSurfaceChevron();
    c.lift = 0.0f;
    EXPECT_EQ(buildSurfaceChevron(c).vertices.size(), 48u);
}

TEST(BuildSurfaceChevronTest, TwoClosedHardEdgedWingsWithEightLipVertices) {
    SurfaceChevron const c = testSurfaceChevron();
    EntityMeshData const m = buildSurfaceChevron(c);
    ASSERT_EQ(m.vertices.size(), 48u);
    ASSERT_EQ(triangleCount(m), 24u);
    expectIndicesValid(m);
    expectUnitNormals(m);
    EXPECT_EQ(toneCount(m, MeshTone::k_emissive), 8u);
    EXPECT_EQ(toneCount(m, MeshTone::k_primary), 40u);
    for (std::size_t w = 0; w < 2; ++w) {
        SCOPED_TRACE(w);
        EntityMeshData const wing = slice(m, 24 * w, 24, 12 * w, 12);
        expectClosedByPosition(wing);
        expectOutward(wing);
        expectHardEdged(wing);
        EXPECT_EQ(toneCount(wing, MeshTone::k_emissive), 4u);
    }
    // The +A wing first.
    for (std::size_t i = 0; i < 24; ++i) {
        EXPECT_GE(tipFrame(c, pos(m, static_cast<std::uint32_t>(i)))[0], -1e-3) << i;
    }
}

TEST(BuildSurfaceChevronTest, LiesInItsExtentWithTheInnerFaceRisingToLiftAtTheTrailingEnds) {
    SurfaceChevron const c = testSurfaceChevron();
    EntityMeshData const m = buildSurfaceChevron(c);
    ASSERT_EQ(m.vertices.size(), 48u);
    double min_along = 1e9;
    double max_along = -1e9;
    double max_across = 0.0;
    for (std::size_t i = 0; i < m.vertices.size(); ++i) {
        V3 const f = tipFrame(c, pos(m, static_cast<std::uint32_t>(i)));
        min_along = std::min(min_along, f[1]);
        max_along = std::max(max_along, f[1]);
        max_across = std::max(max_across, std::abs(f[0]));
        EXPECT_GE(f[2], -1e-3) << i;
        EXPECT_LE(f[2], c.lift + c.thickness + 1e-3) << i;
        // Every vertex is on the inner face or the outer face of its along-coordinate.
        double const inner = c.lift * (-f[1] / c.length);
        bool const on_inner = std::abs(f[2] - inner) < 1e-3;
        bool const on_outer = std::abs(f[2] - inner - c.thickness) < 1e-3;
        EXPECT_TRUE(on_inner || on_outer) << i;
    }
    EXPECT_NEAR(min_along, -c.length, 1e-3);
    EXPECT_NEAR(max_along, 0.0, 1e-3);
    EXPECT_NEAR(max_across, c.width / 2.0, 1e-3);
    // The tip itself is an inner vertex.
    bool tip = false;
    for (std::size_t i = 0; i < m.vertices.size(); ++i) {
        tip = tip || dist(pos(m, static_cast<std::uint32_t>(i)), v3(c.tip)) < 1e-3;
    }
    EXPECT_TRUE(tip);
}

TEST(BuildSurfaceChevronTest, IsMirrorSymmetricAcrossItsCentrePlane) {
    SurfaceChevron const c = testSurfaceChevron();
    EntityMeshData const m = buildSurfaceChevron(c);
    ASSERT_EQ(m.vertices.size(), 48u);
    for (std::size_t i = 0; i < m.vertices.size(); ++i) {
        V3 const f = tipFrame(c, pos(m, static_cast<std::uint32_t>(i)));
        bool found = false;
        for (std::size_t j = 0; j < m.vertices.size() && !found; ++j) {
            V3 const g = tipFrame(c, pos(m, static_cast<std::uint32_t>(j)));
            found = dist(g, V3{-f[0], f[1], f[2]}) < 1e-3;
        }
        EXPECT_TRUE(found) << i;
    }
}

// --- buildScaleMail ---

ScaleMailShape tubeMail(int rings, double ring_step, double radius) {
    ScaleMailShape s;
    for (int r = 0; r < rings; ++r) s.rings.push_back(circle({0.0, 0.0, ring_step * r}, radius));
    s.width = 20.0f;
    s.length = 40.0f;
    s.overlap = 0.4f;
    s.thickness = 2.0f;
    s.tone = MeshTone::k_secondary;
    return s;
}

double pitchOf(ScaleMailShape const& s) {
    return static_cast<double>(s.length) * (1.0 - static_cast<double>(s.overlap));
}

// The documented column count of a ring of mean radius `rho`.
std::size_t columnsAt(ScaleMailShape const& s, double rho) {
    double const t = s.thickness;
    double const by_width = std::round(2.0 * std::numbers::pi * rho / s.width);
    double const by_seat = std::ceil(std::numbers::pi / std::acos(rho / (rho + t)));
    return static_cast<std::size_t>(std::max({3.0, by_width, by_seat}));
}

TEST(BuildScaleMailTest, BadInputsGiveAnEmptyMesh) {
    std::vector<ScaleMailShape> bad;
    ScaleMailShape one = tubeMail(1, 100.0, 50.0);
    bad.push_back(one);
    for (int k = 0; k < 5; ++k) {
        ScaleMailShape s = tubeMail(4, 100.0, 50.0);
        if (k == 0) s.width = 0.0f;
        if (k == 1) s.length = -1.0f;
        if (k == 2) s.thickness = 0.0f;
        if (k == 3) s.overlap = -0.1f;
        if (k == 4) s.overlap = 0.6f;
        bad.push_back(s);
    }
    for (std::size_t i = 0; i < bad.size(); ++i) {
        SCOPED_TRACE(i);
        expectEmpty(buildScaleMail(bad[i], {}));
    }
    ScaleMailShape edge = tubeMail(4, 100.0, 50.0);
    edge.overlap = 0.5f;
    EXPECT_FALSE(buildScaleMail(edge, {}).vertices.empty());
    edge.overlap = 0.0f;
    EXPECT_FALSE(buildScaleMail(edge, {}).vertices.empty());
}

TEST(BuildScaleMailTest, RowCountFollowsTheTubeLengthAtItsBoundaries) {
    ScaleMailShape const proto = tubeMail(2, 1.0, 50.0);
    double const length = proto.length;
    double const p = pitchOf(proto);
    std::size_t const n = columnsAt(proto, 50.0);
    struct Case {
        double tube;
        std::size_t rows;
    };
    for (Case const& c : {Case{length - 1.0, 0}, Case{length, 1}, Case{length + p, 2}}) {
        SCOPED_TRACE(c.tube);
        ScaleMailShape const s = tubeMail(2, c.tube, 50.0);
        EXPECT_EQ(buildScaleMail(s, {}).vertices.size(), 48u * n * c.rows);
    }
}

TEST(BuildScaleMailTest, VertexCountIsFortyEightPerScaleOnStraightAndTaperedTubes) {
    ScaleMailShape const straight = tubeMail(5, 100.0, 50.0);
    double const p = pitchOf(straight);
    double const s_len = 400.0;
    double const steps = std::round((s_len - straight.length) / p);
    double const f = s_len / (straight.length + (steps * p));
    auto const rows = static_cast<std::size_t>(steps) + 1;
    EXPECT_EQ(buildScaleMail(straight, {}).vertices.size(), 48u * rows * columnsAt(straight, 50.0));

    // A tapered tube: radius 60 at z = 0 to 30 at z = 400, rings every 100 mm.
    ScaleMailShape tapered = straight;
    tapered.rings.clear();
    auto const radius_at = [](double z) { return 60.0 - (30.0 * z / 400.0); };
    for (int r = 0; r < 5; ++r)
        tapered.rings.push_back(circle({0, 0, 100.0 * r}, radius_at(100.0 * r)));
    std::size_t expected = 0;
    for (std::size_t i = 0; i < rows; ++i) {
        double const tip = f * (tapered.length + (static_cast<double>(i) * p));
        double const mid = tip - (f * tapered.length / 2.0);
        expected += columnsAt(tapered, radius_at(mid));
    }
    EXPECT_EQ(buildScaleMail(tapered, {}).vertices.size(), 48u * expected);
}

TEST(BuildScaleMailTest, OnAStraightTubeEveryVertexLiesInTheDocumentedRadialBand) {
    ScaleMailShape const s = tubeMail(5, 100.0, 50.0);
    EntityMeshData const m = buildScaleMail(s, {});
    ASSERT_FALSE(m.vertices.empty());
    double const n = static_cast<double>(columnsAt(s, 50.0));
    double const outer = (50.0 / std::cos(std::numbers::pi / n)) + (3.0 * s.thickness);
    for (std::size_t i = 0; i < m.vertices.size(); ++i) {
        double const r = std::hypot(m.vertices[i].position[0], m.vertices[i].position[1]);
        EXPECT_GE(r, 50.0 - 1e-3) << i;
        EXPECT_LE(r, outer + 1e-3) << i;
    }
}

TEST(BuildScaleMailTest, OddRowsAreOffsetByHalfAColumn) {
    ScaleMailShape const s = tubeMail(5, 100.0, 50.0);
    EntityMeshData const m = buildScaleMail(s, {});
    double const n = static_cast<double>(columnsAt(s, 50.0));
    double const p = pitchOf(s);
    auto const has = [&](V3 const& q) {
        for (std::size_t i = 0; i < m.vertices.size(); ++i) {
            if (dist(pos(m, static_cast<std::uint32_t>(i)), q) < 1e-3) return true;
        }
        return false;
    };
    for (int row = 0; row < 2; ++row) {
        double const z = s.length + (row * p);
        for (double const shift : {0.0, 0.5}) {
            double const t = 2.0 * std::numbers::pi * shift / n;
            bool const expected = (row == 1) == (shift == 0.5);
            EXPECT_EQ(has(V3{50.0 * std::cos(t), 50.0 * std::sin(t), z}), expected)
                << "row " << row << " shift " << shift;
        }
    }
}

TEST(BuildScaleMailTest, AKeepOutRemovesWholeScalesAndLeavesNoneInside) {
    ScaleMailShape const s = tubeMail(5, 100.0, 50.0);
    std::size_t const all = buildScaleMail(s, {}).vertices.size();
    std::array<KeepOutSphere, 1> const keep{
        KeepOutSphere{.center = {50.0f, 0.0f, 200.0f}, .radius = 30.0f}};
    EntityMeshData const m = buildScaleMail(s, keep);
    EXPECT_LT(m.vertices.size(), all);
    EXPECT_EQ((all - m.vertices.size()) % 48, 0u);
    EXPECT_EQ(m.vertices.size() % 48, 0u);
    for (std::size_t i = 0; i < m.vertices.size(); ++i) {
        EXPECT_GE(dist(pos(m, static_cast<std::uint32_t>(i)), v3(keep[0].center)),
                  keep[0].radius - 1e-3)
            << i;
    }
    // A sphere far away removes nothing.
    std::array<KeepOutSphere, 1> const far{
        KeepOutSphere{.center = {0.0f, 0.0f, 5000.0f}, .radius = 30.0f}};
    EXPECT_EQ(buildScaleMail(s, far).vertices.size(), all);
}

TEST(BuildScaleMailTest, RingsInAPlaneGiveAMirrorSymmetricMeshOfOneTone) {
    ScaleMailShape const s = tubeMail(5, 100.0, 50.0);
    EntityMeshData const m = buildScaleMail(s, {});
    ASSERT_FALSE(m.vertices.empty());
    expectAllTone(m, s.tone);
    // Centres and axis_a in the plane y = 0, axis_b along y: mirror y -> -y.
    for (std::size_t i = 0; i < m.vertices.size(); ++i) {
        V3 const p = pos(m, static_cast<std::uint32_t>(i));
        bool found = false;
        for (std::size_t j = 0; j < m.vertices.size() && !found; ++j) {
            found = dist(pos(m, static_cast<std::uint32_t>(j)), V3{p[0], -p[1], p[2]}) < 1e-3;
        }
        EXPECT_TRUE(found) << i;
    }
}

TEST(BuildScaleMailTest, IsDeterministic) {
    ScaleMailShape const s = tubeMail(5, 100.0, 50.0);
    EntityMeshData const a = buildScaleMail(s, {});
    EntityMeshData const b = buildScaleMail(s, {});
    ASSERT_EQ(a.vertices.size(), b.vertices.size());
    EXPECT_EQ(a.indices, b.indices);
    for (std::size_t i = 0; i < a.vertices.size(); ++i) {
        EXPECT_EQ(a.vertices[i].position, b.vertices[i].position);
    }
}

// --- undersuitRings ---

bool hasUndersuitRings(BodyPartKind k) {
    return k == BodyPartKind::k_neck || k == BodyPartKind::k_chest ||
           k == BodyPartKind::k_abdomen || isLimbSegment(k);
}

// A ring's centre and axes in the body frame (right, forward, up).
V3 ringCentre(LoftRing const& r, FrameOffsetMm const& joint) {
    return add(rfu(joint), V3{r.center[0], r.center[2], r.center[1]});
}
V3 bodyAxis(std::array<float, 3> const& a) { return {a[0], a[2], a[1]}; }

TEST_P(BuildSuitMeshesTest, UndersuitRingsExistExactlyForTheLoftedKindsInDecreasingHeight) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        SCOPED_TRACE(i);
        std::vector<LoftRing> const rings = undersuitRings(GetParam(), i);
        if (!hasUndersuitRings(part.kind)) {
            EXPECT_TRUE(rings.empty());
            continue;
        }
        ASSERT_EQ(rings.size(), static_cast<std::size_t>(k_loft_rings));
        for (std::size_t r = 1; r < rings.size(); ++r) {
            EXPECT_LE(rings[r].center[1], rings[r - 1].center[1] + 1e-3) << r;
        }
    }
}

TEST_P(BuildSuitMeshesTest, LimbAndNeckUndersuitRingsAreFullGirthCirclesOnTheSegment) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (!isLimbSegment(part.kind) && part.kind != BodyPartKind::k_neck) continue;
        SCOPED_TRACE(i);
        std::vector<LoftRing> const rings = undersuitRings(GetParam(), i);
        ASSERT_EQ(rings.size(), static_cast<std::size_t>(k_loft_rings));
        FrameOffsetMm const joint = jointOf(part);
        V3 const a = rfu(part.a);
        V3 const b = rfu(part.b);
        V3 const u = unit(sub(b, a));
        double const l = dist(a, b);
        double const r = mmOf(part.radius);
        std::vector<double> alongs;
        for (LoftRing const& ring : rings) {
            V3 const c = ringCentre(ring, joint);
            EXPECT_LT(distanceToLine(c, a, b), 1e-3);
            double const along = dot(sub(c, a), u) / l;
            alongs.push_back(along);
            double const expected = part.kind == BodyPartKind::k_neck
                                        ? r
                                        : r * (1.0 - ((1.0 - k_limb_taper) * along * along));
            for (V3 const& axis : {bodyAxis(ring.axis_a), bodyAxis(ring.axis_b)}) {
                EXPECT_NEAR(len(axis), expected, 1e-3);
                EXPECT_NEAR(dot(axis, u), 0.0, 1e-3);
            }
            EXPECT_NEAR(dot(bodyAxis(ring.axis_a), bodyAxis(ring.axis_b)), 0.0, 1e-2);
        }
        // Evenly spaced from a to b (in either order).
        std::sort(alongs.begin(), alongs.end());
        for (std::size_t k = 0; k < alongs.size(); ++k) {
            EXPECT_NEAR(alongs[k], static_cast<double>(k) / (k_loft_rings - 1), 1e-5) << k;
        }
    }
}

TEST_P(BuildSuitMeshesTest, TheChestsLowestUndersuitRingIsTheAbdomensHighest) {
    std::optional<std::size_t> chest;
    std::optional<std::size_t> abdomen;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body()[i].kind == BodyPartKind::k_chest) chest = i;
        if (body()[i].kind == BodyPartKind::k_abdomen) abdomen = i;
    }
    ASSERT_TRUE(chest && abdomen);
    std::vector<LoftRing> const c = undersuitRings(GetParam(), *chest);
    std::vector<LoftRing> const a = undersuitRings(GetParam(), *abdomen);
    ASSERT_FALSE(c.empty());
    ASSERT_FALSE(a.empty());
    LoftRing const& low = c.back();
    LoftRing const& high = a.front();
    EXPECT_LT(
        dist(ringCentre(low, jointOf(body()[*chest])), ringCentre(high, jointOf(body()[*abdomen]))),
        1e-3);
    EXPECT_LT(dist(bodyAxis(low.axis_a), bodyAxis(high.axis_a)), 1e-3);
    EXPECT_LT(dist(bodyAxis(low.axis_b), bodyAxis(high.axis_b)), 1e-3);
}

TEST_P(BuildSuitMeshesTest, ALeftPartsUndersuitRingsAreItsRightTwinsMirrored) {
    for (std::size_t l = 0; l < k_body_part_max; ++l) {
        if (body()[l].side != BodySide::k_left) continue;
        for (std::size_t r = 0; r < k_body_part_max; ++r) {
            if (body()[r].side != BodySide::k_right || body()[r].kind != body()[l].kind) continue;
            SCOPED_TRACE(l);
            std::vector<LoftRing> const left = undersuitRings(GetParam(), l);
            std::vector<LoftRing> const right = undersuitRings(GetParam(), r);
            ASSERT_EQ(left.size(), right.size());
            for (std::size_t k = 0; k < left.size(); ++k) {
                for (auto const& [lv, rv] : {std::pair{left[k].center, right[k].center},
                                             std::pair{left[k].axis_a, right[k].axis_a},
                                             std::pair{left[k].axis_b, right[k].axis_b}}) {
                    EXPECT_FLOAT_EQ(lv[0], -rv[0]);
                    EXPECT_FLOAT_EQ(lv[1], rv[1]);
                    EXPECT_FLOAT_EQ(lv[2], rv[2]);
                }
            }
        }
    }
}

// --- buildSuitMeshes: undersuit prefix, scale mail segment, emissive counts ---

void expectSameVerticesAt(EntityMeshData const& whole, std::size_t offset,
                          EntityMeshData const& part) {
    ASSERT_LE(offset + part.vertices.size(), whole.vertices.size());
    for (std::size_t v = 0; v < part.vertices.size(); ++v) {
        EXPECT_EQ(whole.vertices[offset + v].position, part.vertices[v].position) << v;
        EXPECT_EQ(whole.vertices[offset + v].normal, part.vertices[v].normal) << v;
        EXPECT_EQ(whole.vertices[offset + v].tone, part.vertices[v].tone) << v;
    }
}

TEST_P(BuildSuitMeshesTest, EveryUndersuitLoftIsTheLoftOfItsUndersuitRings) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        std::vector<LoftRing> const rings = undersuitRings(GetParam(), i);
        if (rings.empty()) continue;
        SCOPED_TRACE(i);
        EntityMeshData const loft = buildLoft(rings, k_loft_segments, MeshTone::k_undersuit);
        expectSameVerticesAt(m_meshes[i], 0, loft);
        ASSERT_GE(m_meshes[i].indices.size(), loft.indices.size());
        for (std::size_t k = 0; k < loft.indices.size(); ++k) {
            EXPECT_EQ(m_meshes[i].indices[k], loft.indices[k]) << k;
        }
    }
}

TEST_P(BuildSuitMeshesTest, ScaleMailFollowsTheUndersuitExactlyWhereTheSuitWearsIt) {
    ArmorLayout const a = armorLayout(GetParam());
    std::size_t covered = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.side == BodySide::k_left || !scaleMailCovers(part.kind)) continue;
        SCOPED_TRACE(i);
        std::vector<LoftRing> const rings = undersuitRings(GetParam(), i);
        std::size_t offset = k_ring_points + 2;
        if (part.kind == BodyPartKind::k_abdomen) offset += 2 * (k_sphere_ring_points + 2);
        std::vector<KeepOutSphere> const keep =
            part.kind == BodyPartKind::k_shin
                ? podScaleKeepOuts(GetParam(), bodyPartBones(part.kind, part.side).bone)
                : std::vector<KeepOutSphere>{};
        EntityMeshData const mail = buildScaleMail(
            ScaleMailShape{.rings = rings,
                           .width = static_cast<float>(mmOf(a.scale_width)),
                           .length = static_cast<float>(mmOf(a.scale_length)),
                           .overlap = static_cast<float>(a.scale_overlap_percent) / 100.0f,
                           .thickness = static_cast<float>(mmOf(a.scale_thickness)),
                           .tone = MeshTone::k_primary},
            keep);
        if (!a.scale_mail) {
            // The light: whatever follows the undersuit is not this scale mail.
            ASSERT_FALSE(mail.vertices.empty());
            bool same = m_meshes[i].vertices.size() >= offset + mail.vertices.size();
            for (std::size_t v = 0; same && v < mail.vertices.size(); ++v) {
                same = m_meshes[i].vertices[offset + v].position == mail.vertices[v].position;
            }
            EXPECT_FALSE(same);
            continue;
        }
        ++covered;
        ASSERT_FALSE(mail.vertices.empty());
        expectSameVerticesAt(m_meshes[i], offset, mail);
        for (std::size_t v = 0; v < mail.vertices.size(); ++v) {
            EXPECT_NE(m_meshes[i].vertices[offset + v].tone,
                      static_cast<std::uint32_t>(MeshTone::k_emissive));
        }
    }
    if (a.scale_mail) EXPECT_GT(covered, 0u);
}

// The dorsal ridge's run over the pack: its chevron count and the scale of its lengths.
struct RidgeRun {
    std::size_t count;
    double scale;
};

RidgeRun ridgeRunOf(ArmorLayout const& a, BodyPart const& pack) {
    double const length = mmOf(a.scale_length);
    double const p_s = length * (1.0 - (a.scale_overlap_percent / 100.0));
    double const span = std::max(2.0 * 0.8 * mmOf(pack.half_extents.up), length);
    double const steps = std::round((span - length) / p_s);
    return {static_cast<std::size_t>(steps) + 1, span / (length + (steps * p_s))};
}

TEST_P(BuildSuitMeshesTest, EmissiveVerticesAreExactlyTheDocumentedLips) {
    ArmorLayout const a = armorLayout(GetParam());
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        SCOPED_TRACE(i);
        std::size_t const emissive = toneCount(m_meshes[i], MeshTone::k_emissive);
        switch (part.kind) {
            case BodyPartKind::k_neck:
            case BodyPartKind::k_upper_arm:
            case BodyPartKind::k_thigh:
            case BodyPartKind::k_forearm:
            case BodyPartKind::k_head:
            case BodyPartKind::k_foot:
            case BodyPartKind::k_elbow_joint:
            case BodyPartKind::k_wrist_joint:
            case BodyPartKind::k_hip_joint:
            case BodyPartKind::k_knee_joint:
                EXPECT_EQ(emissive, 0u);
                break;
            case BodyPartKind::k_shoulder_joint:
                EXPECT_EQ(emissive, k_chevron_lips * (a.shoulder_chevrons - 1u));
                break;
            case BodyPartKind::k_abdomen:
                EXPECT_EQ(emissive,
                          a.abdomen_chevrons > 0 ? k_chevron_lips * (a.abdomen_chevrons - 1u) : 0u);
                break;
            case BodyPartKind::k_backpack:
                EXPECT_EQ(emissive, 8u * (ridgeRunOf(a, part).count - 1u));
                break;
            default:
                break;
        }
    }
}

TEST_P(BuildSuitMeshesTest, TheHipIsAsThickAsTheThighOrItsOwnRadius) {
    double thigh = 0.0;
    for (BodyPart const& part : body()) {
        if (part.kind == BodyPartKind::k_thigh) thigh = mmOf(part.radius);
    }
    ASSERT_GT(thigh, 0.0);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_hip_joint) continue;
        double const expected = std::min(mmOf(part.radius), thigh);
        FrameOffsetMm const joint = jointOf(part);
        for (std::size_t j = 0; j < k_sphere_ring_points; ++j) {
            EXPECT_NEAR(dist(bodyFramePoint(m_meshes[i].vertices[j], joint), rfu(part.a)), expected,
                        k_tol)
                << j;
        }
    }
}

// --- PLAN-plate-redesign-second-pass round 1: faceted chevrons, the surface chevron's point,
// scales along the surface, the chest's and pack's counts, smooth and hard clauses ---

// Whether some vertex of `m` in [v0, v0 + n) lies within 1e-3 mm of `p`.
bool hasAmong(EntityMeshData const& m, std::size_t v0, std::size_t n, V3 const& p) {
    for (std::size_t i = v0; i < v0 + n; ++i) {
        if (dist(pos(m, static_cast<std::uint32_t>(i)), p) < 1e-3) return true;
    }
    return false;
}

std::array<float, 3> toF3(V3 const& v) {
    return {static_cast<float>(v[0]), static_cast<float>(v[1]), static_cast<float>(v[2])};
}

// Vertices [v0, v0 + n) of `m` as their own mesh (indices dropped).
EntityMeshData vertexRange(EntityMeshData const& m, std::size_t v0, std::size_t n) {
    EntityMeshData out;
    out.vertices.assign(m.vertices.begin() + static_cast<std::ptrdiff_t>(v0),
                        m.vertices.begin() + static_cast<std::ptrdiff_t>(v0 + n));
    return out;
}

TEST(BuildChevronTest, KFacetsGiveKPiecesPerWingThroughTheDocumentedCorners) {
    for (int const k : {1, 2, 4, 7}) {
        for (float const span : k_spans) {
            for (float const drop : k_drops) {
                SCOPED_TRACE(::testing::Message()
                             << "K " << k << " span " << span << " drop " << drop);
                ChevronShape c = spanChevron(drop, span);
                c.facets = k;
                c.lip_tone = MeshTone::k_emissive;
                EntityMeshData const m = buildChevron(c);
                auto const kk = static_cast<std::size_t>(k);
                ASSERT_EQ(m.vertices.size(), 72 * kk);
                ASSERT_EQ(triangleCount(m), 24 * kk);
                EXPECT_EQ(toneCount(m, MeshTone::k_emissive), 12 * kk);
                expectIndicesValid(m);
                expectUnitNormals(m);
                expectHardEdged(m);
                expectClosedByPosition(m);
                expectOutward(m);
                std::size_t const wing = 36 * kk;
                for (int corner = 0; corner <= k; ++corner) {
                    for (bool const upper : {false, true}) {
                        for (bool const outer : {false, true}) {
                            EXPECT_TRUE(
                                hasAmong(m, 0, wing, documentedCorner(c, corner, upper, outer)))
                                << corner << upper << outer;
                        }
                    }
                }
                // The left wing is the right mirrored in x.
                for (std::size_t i = 0; i < wing; ++i) {
                    V3 const r = pos(m, static_cast<std::uint32_t>(i));
                    EXPECT_LT(
                        dist(pos(m, static_cast<std::uint32_t>(wing + i)), V3{-r[0], r[1], r[2]}),
                        1e-3)
                        << i;
                }
            }
        }
    }
}

TEST(BuildChevronTest, NoPointOfAFacetedWingLiesInsideTheEllipseOrPastItsBounds) {
    for (int const k : {1, 2, 4, 7}) {
        for (float const span : k_spans) {
            SCOPED_TRACE(::testing::Message() << "K " << k << " span " << span);
            ChevronShape c = spanChevron(30.0f, span);
            c.facets = k;
            EntityMeshData const m = buildChevron(c);
            ASSERT_FALSE(m.vertices.empty());
            for (EntityVertex const& v : m.vertices) {
                double const ex = v.position[0] / c.half[0];
                double const ez = v.position[2] / c.half[2];
                EXPECT_GE((ex * ex) + (ez * ez), 1.0 - 1e-4);
                EXPECT_LE(std::abs(v.position[0]), (span * c.half[0]) + 1e-3);
                EXPECT_LE(std::abs(v.position[1]), c.half[1] + 1e-3);
                EXPECT_LE(v.position[2], documentedMaxZ(c) + 1e-3);
            }
        }
    }
}

TEST(BuildChevronTest, FewerThanOneFacetIsEmpty) {
    for (int const k : {0, -1}) {
        ChevronShape c = testChevron(30.0f);
        c.facets = k;
        expectEmpty(buildChevron(c));
    }
}

TEST(BuildSurfaceChevronTest, ThePointIsItsShareOfTheLengthDeepAndTheTrailingVSitsTheRestBack) {
    SurfaceChevron const c = testSurfaceChevron();
    EntityMeshData const m = buildSurfaceChevron(c);
    ASSERT_EQ(m.vertices.size(), 48u);
    double const d = k_surface_chevron_point_share * c.length;
    std::vector<double> centre;
    std::vector<double> ends;
    for (std::size_t i = 0; i < m.vertices.size(); ++i) {
        V3 const f = tipFrame(c, pos(m, static_cast<std::uint32_t>(i)));
        bool const inner = std::abs(f[2] - (c.lift * (-f[1] / c.length))) < 1e-3;
        if (!inner) continue;
        if (std::abs(f[0]) < 1e-3) {
            centre.push_back(f[1]);
        } else if (std::abs(std::abs(f[0]) - (c.width / 2.0)) < 1e-3) {
            ends.push_back(f[1]);
        } else {
            ADD_FAILURE() << "an inner corner off the centre line and the ends: " << i;
        }
    }
    auto const expect_only = [](std::vector<double> const& got, double a, double b) {
        bool seen_a = false;
        bool seen_b = false;
        for (double const y : got) {
            bool const is_a = std::abs(y - a) < 1e-3;
            bool const is_b = std::abs(y - b) < 1e-3;
            EXPECT_TRUE(is_a || is_b) << y;
            seen_a = seen_a || is_a;
            seen_b = seen_b || is_b;
        }
        EXPECT_TRUE(seen_a && seen_b) << a << " " << b;
    };
    expect_only(centre, 0.0, -(c.length - d));
    expect_only(ends, -d, -c.length);
}

// The share leaves every real scale mail lapping: length (1 - 2 share) is more than the pitch.
TEST(BuildSurfaceChevronTest, ThePointShareLeavesEveryRealScaleMailLapping) {
    EXPECT_GT(k_surface_chevron_point_share, 0.0);
    EXPECT_LT(k_surface_chevron_point_share, 0.5);
    for (suit::SuitType const s :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        ArmorLayout const a = armorLayout(s);
        double const length = mmOf(a.scale_length);
        double const pitch = length * (1.0 - (a.scale_overlap_percent / 100.0));
        EXPECT_LT(pitch, length * (1.0 - (2.0 * k_surface_chevron_point_share))) << suit::name(s);
    }
}

// On a cone (radius 60 to 30 over 410 mm, not a whole number of pitches, so the rows are scaled to
// fill it), scale j of row i is buildSurfaceChevron of its documented tip, along-surface toward and
// length.
TEST(BuildScaleMailTest, EachScaleIsItsDocumentedSurfaceChevronLaidAlongTheSurface) {
    double const s_len = 410.0;
    auto const radius_at = [&](double z) { return 60.0 - (30.0 * z / s_len); };
    ScaleMailShape cone = tubeMail(2, s_len, 60.0);
    cone.rings[1] = circle({0.0, 0.0, s_len}, radius_at(s_len));
    double const p = pitchOf(cone);
    double const length = cone.length;
    double const steps = std::round((s_len - length) / p);
    double const f = s_len / (length + (steps * p));
    ASSERT_NE(f, 1.0);
    auto const rows = static_cast<std::size_t>(steps) + 1;
    double const scaled_length = f * length;
    double const scaled_pitch = f * p;
    auto const point = [&](double s, double t) {
        return V3{radius_at(s) * std::cos(t), radius_at(s) * std::sin(t), s};
    };
    EntityMeshData const m = buildScaleMail(cone, {});
    std::size_t offset = 0;
    double last_tip = 0.0;
    for (std::size_t i = 0; i < rows; ++i) {
        double const tip_s =
            std::min(scaled_length + (static_cast<double>(i) * scaled_pitch), s_len);
        std::size_t const n = columnsAt(cone, radius_at(tip_s - (scaled_length / 2.0)));
        for (std::size_t j = 0; j < n; ++j) {
            SCOPED_TRACE(::testing::Message() << "row " << i << " column " << j);
            double const t = 2.0 * std::numbers::pi *
                             (static_cast<double>(j) + (i % 2 == 1 ? 0.5 : 0.0)) /
                             static_cast<double>(n);
            V3 const tip = point(tip_s, t);
            V3 const trailing = point(tip_s - scaled_length, t);
            V3 const toward = unit(sub(tip, trailing));
            V3 const normal = orthogonalTo(unit(sub(tip, V3{0.0, 0.0, tip_s})), toward);
            EntityMeshData const scale = buildSurfaceChevron(SurfaceChevron{
                .tip = toF3(tip),
                .toward = toF3(toward),
                .normal = toF3(normal),
                .width = static_cast<float>(2.0 * radius_at(tip_s) *
                                            std::tan(std::numbers::pi / static_cast<double>(n))),
                .length = static_cast<float>(dist(tip, trailing)),
                .thickness = cone.thickness,
                .lift = i > 0 ? 2.0f * cone.thickness : 0.0f,
                .tone = cone.tone,
                .lip_tone = cone.tone});
            ASSERT_EQ(scale.vertices.size(), 48u);
            ASSERT_LE(offset + 48, m.vertices.size());
            expectSameVerticesNear(scale, vertexRange(m, offset, 48));
            offset += 48;
        }
        last_tip = tip_s;
    }
    EXPECT_EQ(offset, m.vertices.size());
    EXPECT_NEAR(last_tip, s_len, 1e-9);
}

// The chest's documented strap runs, breast band or cascade: vertex and emissive counts.
TEST_P(BuildSuitMeshesTest, TheChestCarriesItsDocumentedStrapBandOrCascadeCounts) {
    ArmorLayout const a = armorLayout(GetParam());
    double const t = mmOf(a.plate_thickness);
    double const length = mmOf(a.scale_length);
    double const p_s = length * (1.0 - (a.scale_overlap_percent / 100.0));
    double const s_off = plateSurface(GetParam());
    double neck_radius = 0.0;
    for (BodyPart const& part : body()) {
        if (part.kind == BodyPartKind::k_neck) neck_radius = mmOf(part.radius);
    }
    ASSERT_GT(neck_radius, 0.0);
    double const shoulder_x =
        std::abs(rfu(rightPart(GetParam(), BodyPartKind::k_shoulder_joint).a)[0]);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_chest) continue;
        V3 const h = rfu(part.half_extents);
        double const hx = h[0] + s_off;
        double const hz = h[1] + s_off;
        double const hy = h[2];
        double const x_s = (neck_radius + shoulder_x) / 2.0;
        double const e = std::sqrt(1.0 - ((x_s / hx) * (x_s / hx)));
        auto const n_top = static_cast<std::size_t>(
            std::max(1.0, std::floor(((2.0 * e * hz) - length) / p_s) + 1.0));
        double const y_end = a.strap_band_rows > 0 ? hy / 2.0 : hy - t;
        std::size_t const n_front =
            (hy - y_end) >= length
                ? static_cast<std::size_t>(std::floor((hy - y_end - length) / p_s) + 1.0)
                : 0;
        std::size_t surface = 2 * (n_top + n_front);
        std::size_t lips = 2 * ((8 * (n_top - 1)) + (n_front > 0 ? 8 * (n_front - 1) : 0));
        std::size_t cascade = 0;
        if (a.strap_band_rows > 0) {
            auto const n_c =
                static_cast<std::size_t>(std::max(1.0, std::round(1.6 * hx / mmOf(a.scale_width))));
            surface += a.strap_band_rows * n_c;
            lips += 8 * n_c * (a.strap_band_rows - 1);
        } else if (a.chest_chevrons > 0) {
            cascade = k_chevron_vertices * a.chest_chevrons;
            lips += k_chevron_lips * (a.chest_chevrons - 1);
        }
        EntityMeshData const& m = m_meshes[i];
        EXPECT_EQ(m.vertices.size(),
                  k_ring_points + 2 + scaleVertices(GetParam(), i) + (48 * surface) + cascade);
        EXPECT_EQ(toneCount(m, MeshTone::k_emissive), lips);
        return;
    }
    ADD_FAILURE() << "no chest";
}

// The pack ends with its dorsal ridge: n documented surface chevrons down the cushion's centre
// line, laid along it.
TEST_P(BuildSuitMeshesTest, ThePackEndsWithItsDocumentedDorsalRidge) {
    ArmorLayout const a = armorLayout(GetParam());
    double const t = mmOf(a.plate_thickness);
    double const length = mmOf(a.scale_length);
    double const p_s = length * (1.0 - (a.scale_overlap_percent / 100.0));
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_backpack) continue;
        V3 const c = rfu(part.a);
        V3 const h = rfu(part.half_extents);
        RidgeRun const run = ridgeRunOf(a, part);
        double const front = c[1] + h[1];
        double const depth = front - (c[1] - h[1] + (4.0 * t));
        auto const cushion = [](double v) {
            return std::pow(std::max(0.0, 1.0 - std::pow(std::abs(v), 4.0)), 0.25);
        };
        FrameOffsetMm const joint = jointOf(part);
        auto const centre_line = [&](double up) {
            return meshLocal(V3{c[0], front - (depth * cushion((up - c[2]) / h[2])), up}, joint);
        };
        EntityMeshData const& m = m_meshes[i];
        std::size_t const n = run.count;
        ASSERT_GT(m.vertices.size(), 48 * n);
        std::size_t const first = m.vertices.size() - (48 * n);
        double const top = c[2] + (0.8 * h[2]);
        for (std::size_t k = 0; k < n; ++k) {
            SCOPED_TRACE(k);
            double const tip_up = top - (run.scale * (length + (static_cast<double>(k) * p_s)));
            V3 const tip = centre_line(tip_up);
            V3 const tail = centre_line(tip_up + (run.scale * length));
            V3 const toward = unit(sub(tip, tail));
            EntityMeshData const chevron = buildSurfaceChevron(
                SurfaceChevron{.tip = toF3(tip),
                               .toward = toF3(toward),
                               .normal = toF3(orthogonalTo(V3{0.0, 0.0, -1.0}, toward)),
                               .width = static_cast<float>(mmOf(a.scale_width)),
                               .length = static_cast<float>(dist(tip, tail)),
                               .thickness = static_cast<float>(t),
                               .lift = k > 0 ? static_cast<float>(2.0 * t) : 0.0f,
                               .tone = MeshTone::k_primary,
                               .lip_tone = k > 0 ? MeshTone::k_emissive : MeshTone::k_primary,
                               .point_share = static_cast<float>(k_run_chevron_point_share)});
            expectSameVerticesNear(chevron, vertexRange(m, first + (48 * k), 48));
        }
        // Nothing before the ridge glows.
        for (std::size_t v = 0; v < first; ++v) {
            EXPECT_NE(m.vertices[v].tone, static_cast<std::uint32_t>(MeshTone::k_emissive)) << v;
        }
        return;
    }
    ADD_FAILURE() << "no pack";
}

// Smooth: the triangles [t0, t0 + tn) use only vertices [v0, v0 + vn), each at least `min_use`
// times (shared between neighbouring triangles, unlike a hard-edged plate's own vertices).
void expectSmooth(EntityMeshData const& m, std::size_t v0, std::size_t vn, std::size_t t0,
                  std::size_t tn, int min_use) {
    ASSERT_LE(v0 + vn, m.vertices.size());
    ASSERT_LE(t0 + tn, triangleCount(m));
    std::vector<int> uses(vn, 0);
    for (std::size_t k = 3 * t0; k < 3 * (t0 + tn); ++k) {
        ASSERT_GE(m.indices[k], v0);
        ASSERT_LT(m.indices[k], v0 + vn);
        ++uses[m.indices[k] - v0];
    }
    for (std::size_t v = 0; v < vn; ++v) EXPECT_GE(uses[v], min_use) << v0 + v;
}

constexpr std::size_t loftVertices(int rings) {
    return (static_cast<std::size_t>(rings) * static_cast<std::size_t>(k_loft_segments)) + 2;
}
constexpr std::size_t loftTriangles(int rings) {
    return (2 * static_cast<std::size_t>(k_loft_segments) * static_cast<std::size_t>(rings - 1)) +
           (2 * static_cast<std::size_t>(k_loft_segments));
}

TEST_P(BuildSuitMeshesTest, TheHelmetDomeIsSmoothAndTheHelmetPlatesHardEdged) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body()[i].kind != BodyPartKind::k_head) continue;
        EntityMeshData const& m = m_meshes[i];
        std::size_t const dv = loftVertices(k_helmet_rings);
        std::size_t const dt = loftTriangles(k_helmet_rings);
        expectSmooth(m, 0, dv, 0, dt, 3);
        expectHardEdged(slice(m, dv, m.vertices.size() - dv, dt, triangleCount(m) - dt));
        return;
    }
    ADD_FAILURE() << "no head";
}

TEST_P(BuildSuitMeshesTest, JointSpheresAndGlutealsAreSmooth) {
    std::size_t const sv = loftVertices(k_suit_sphere_rings);
    std::size_t const st = loftTriangles(k_suit_sphere_rings);
    int abdomens = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPartKind const kind = body()[i].kind;
        SCOPED_TRACE(i);
        EntityMeshData const& m = m_meshes[i];
        if (isJointSphere(kind)) {
            expectSmooth(m, 0, sv, 0, st, 3);
            if (kind != BodyPartKind::k_shoulder_joint) {
                EXPECT_EQ(m.vertices.size(), sv);
                EXPECT_EQ(triangleCount(m), st);
            } else {
                // The pauldron after the sphere is hard-edged.
                expectHardEdged(slice(m, sv, m.vertices.size() - sv, st, triangleCount(m) - st));
            }
        } else if (kind == BodyPartKind::k_abdomen) {
            ++abdomens;
            for (std::size_t g = 0; g < 2; ++g) {
                expectSmooth(m, k_ring_points + 2 + (g * sv), sv, k_loft_triangles + (g * st), st,
                             3);
            }
        }
    }
    EXPECT_EQ(abdomens, 1);
}

constexpr std::size_t k_cushion_columns = 17;
constexpr std::size_t k_cushion_rows = 9;
constexpr std::size_t k_cushion_vertices = k_cushion_columns * k_cushion_rows;
constexpr std::size_t k_cushion_triangles = 256;
constexpr std::size_t k_front_face_vertices = 49;
constexpr std::size_t k_front_face_triangles = 48;

// The pack's shell starts with its smooth 17 x 9 cushion; its front face is flat and the ridge
// hard-edged.
TEST_P(BuildSuitMeshesTest, ThePacksRearSurfaceIsSmoothAndItsRimAndRidgeHardEdged) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body()[i].kind != BodyPartKind::k_backpack) continue;
        EntityMeshData const& m = m_meshes[i];
        expectSmooth(m, 0, k_cushion_vertices, 0, k_cushion_triangles, 1);
        for (std::size_t v = k_cushion_vertices; v < k_cushion_vertices + k_front_face_vertices;
             ++v) {
            EXPECT_LT(dist(v3(m.vertices[v].normal), V3{0.0, 0.0, 1.0}), 1e-6) << v;
        }
        std::size_t const plates_v = k_cushion_vertices + k_front_face_vertices;
        std::size_t const plates_t = k_cushion_triangles + k_front_face_triangles;
        expectHardEdged(slice(m, plates_v, m.vertices.size() - plates_v, plates_t,
                              triangleCount(m) - plates_t));
        return;
    }
    ADD_FAILURE() << "no pack";
}

TEST(BuildThrusterPodTest, EveryBallVertexsNormalIsItsUnitPosition) {
    for (float const r : k_pod_radii) {
        SCOPED_TRACE(r);
        EntityMeshData const m = buildThrusterPod(r);
        std::size_t ball = 0;
        for (EntityVertex const& v : m.vertices) {
            V3 const p = v3(v.position);
            // Below the cut every vertex on the sphere is a ball vertex.
            if (std::abs(len(p) - r) > 1e-3 || p[2] > (0.8 * r) - 1e-3) continue;
            ++ball;
            EXPECT_LT(dist(v3(v.normal), unit(p)), 1e-3);
            EXPECT_EQ(v.tone, static_cast<std::uint32_t>(MeshTone::k_undersuit));
        }
        // Every ring but the cut ring, and the lower pole.
        EXPECT_GE(ball, static_cast<std::size_t>(k_pod_segments * (k_pod_rings - 1)) + 1);
    }
}

// --- PLAN-plate-redesign-second-pass round 2: the even run, the flush first row, the lower row
// outside, the point share, the pack's cushion and front face ---

// The documented even run of scale-mail rows over a run of length `run`.
struct EvenRun {
    std::size_t rows;
    double scaled_length;
    double scaled_pitch;
};

EvenRun evenRun(double run, double length, double pitch) {
    if (run < length) return {0, 0.0, 0.0};
    double const m = std::round((run - length) / pitch);
    double const f = run / (length + (m * pitch));
    return {static_cast<std::size_t>(m) + 1, f * length, f * pitch};
}

// Straight 50 mm tubes: a millimetre past one scale, 1.4 and 3 pitches past it, 400 mm and 410 mm
// (the last not a whole number of pitches past one scale).
std::vector<double> runLengths(ScaleMailShape const& s) {
    double const l = s.length;
    double const p = pitchOf(s);
    return {l + 1.0, l + (1.4 * p), l + (3.0 * p), 400.0, 410.0};
}

// Scale `j` of row `i` on a straight tube along z of radius `rho`: its documented surface chevron.
SurfaceChevron straightScale(ScaleMailShape const& s, EvenRun const& run, double rho, std::size_t n,
                             std::size_t i, std::size_t j) {
    double const tip_s = run.scaled_length + (static_cast<double>(i) * run.scaled_pitch);
    double const t = 2.0 * std::numbers::pi * (static_cast<double>(j) + (i % 2 == 1 ? 0.5 : 0.0)) /
                     static_cast<double>(n);
    return SurfaceChevron{.tip = toF3(V3{rho * std::cos(t), rho * std::sin(t), tip_s}),
                          .toward = {0.0f, 0.0f, 1.0f},
                          .normal = toF3(V3{std::cos(t), std::sin(t), 0.0}),
                          .width = static_cast<float>(
                              2.0 * rho * std::tan(std::numbers::pi / static_cast<double>(n))),
                          .length = static_cast<float>(run.scaled_length),
                          .thickness = s.thickness,
                          .lift = i > 0 ? 2.0f * s.thickness : 0.0f};
}

TEST(BuildScaleMailTest, RowsFillTheRunExactlyWithEveryStepTheScaledPitch) {
    ScaleMailShape const proto = tubeMail(2, 100.0, 50.0);
    double const p = pitchOf(proto);
    std::size_t const n = columnsAt(proto, 50.0);
    for (double const run_len : runLengths(proto)) {
        SCOPED_TRACE(run_len);
        ScaleMailShape const s = tubeMail(2, run_len, 50.0);
        EvenRun const run = evenRun(run_len, s.length, p);
        EntityMeshData const m = buildScaleMail(s, {});
        ASSERT_EQ(m.vertices.size(), 48 * n * run.rows);
        std::vector<double> lo(run.rows, 1e9);
        std::vector<double> hi(run.rows, -1e9);
        for (std::size_t v = 0; v < m.vertices.size(); ++v) {
            std::size_t const row = v / (48 * n);
            lo[row] = std::min(lo[row], static_cast<double>(m.vertices[v].position[2]));
            hi[row] = std::max(hi[row], static_cast<double>(m.vertices[v].position[2]));
        }
        for (std::size_t i = 0; i < run.rows; ++i) {
            SCOPED_TRACE(i);
            double const tip = run.scaled_length + (static_cast<double>(i) * run.scaled_pitch);
            EXPECT_NEAR(hi[i], tip, k_tol);
            EXPECT_NEAR(hi[i] - lo[i], run.scaled_length, k_tol);
            if (i > 0) EXPECT_NEAR((hi[i] - hi[i - 1]) / (hi[i] - lo[i]), p / s.length, 1e-4);
            SurfaceChevron const first = straightScale(s, run, 50.0, n, i, 0);
            EXPECT_TRUE(hasAmong(m, 48 * n * i, 48 * n, v3(first.tip)));
        }
        EXPECT_NEAR(lo.front(), 0.0, k_tol);
        EXPECT_NEAR(hi.back(), run_len, k_tol);
    }
    expectEmpty(buildScaleMail(tubeMail(2, proto.length - 1.0, 50.0), {}));
}

TEST(BuildScaleMailTest, TheFirstRowLiesFlushAndTheNextRisesToThreeThicknesses) {
    ScaleMailShape const s = tubeMail(2, 400.0, 50.0);
    EvenRun const run = evenRun(400.0, s.length, pitchOf(s));
    ASSERT_GE(run.rows, 2u);
    std::size_t const n = columnsAt(s, 50.0);
    EntityMeshData const m = buildScaleMail(s, {});
    ASSERT_EQ(m.vertices.size(), 48 * n * run.rows);
    for (std::size_t i = 0; i < 2; ++i) {
        double highest = -1e9;
        for (std::size_t j = 0; j < n; ++j) {
            SurfaceChevron const c = straightScale(s, run, 50.0, n, i, j);
            for (std::size_t v = 0; v < 48; ++v) {
                V3 const f =
                    tipFrame(c, pos(m, static_cast<std::uint32_t>((48 * (i * n + j)) + v)));
                EXPECT_GE(f[2], -1e-3);
                highest = std::max(highest, f[2]);
            }
        }
        double const expected = i == 0 ? s.thickness : 3.0 * s.thickness;
        EXPECT_NEAR(highest, expected, 1e-3) << "row " << i;
    }
}

// In every overlap the lower row (larger s) lies outside: each trailing-edge inner vertex of row
// i + 1 that lies over a scale of row i stands farther out than that scale's outer face there.
TEST(BuildScaleMailTest, InEveryOverlapTheLowerRowLiesOutside) {
    ScaleMailShape const proto = tubeMail(2, 100.0, 50.0);
    double const p = pitchOf(proto);
    double const share = k_surface_chevron_point_share;
    std::size_t const n = columnsAt(proto, 50.0);
    for (double const run_len : runLengths(proto)) {
        ScaleMailShape const s = tubeMail(2, run_len, 50.0);
        EvenRun const run = evenRun(run_len, s.length, p);
        if (run.rows < 2) continue;
        SCOPED_TRACE(run_len);
        EntityMeshData const m = buildScaleMail(s, {});
        ASSERT_EQ(m.vertices.size(), 48 * n * run.rows);
        double const length = run.scaled_length;
        double const d = share * length;
        for (std::size_t i = 0; i + 1 < run.rows; ++i) {
            std::size_t covered = 0;
            for (std::size_t j = 0; j < n; ++j) {
                SurfaceChevron const lower = straightScale(s, run, 50.0, n, i + 1, j);
                for (std::size_t v = 0; v < 48; ++v) {
                    V3 const q = pos(m, static_cast<std::uint32_t>((48 * ((i + 1) * n + j)) + v));
                    V3 const own = tipFrame(lower, q);
                    bool const inner = std::abs(own[2] - (lower.lift * (-own[1] / length))) < 1e-3;
                    if (!inner || own[1] > -(length - d) + 1e-3) continue;
                    for (std::size_t k = 0; k < n; ++k) {
                        SurfaceChevron const upper = straightScale(s, run, 50.0, n, i, k);
                        V3 const f = tipFrame(upper, q);
                        double const half = upper.width / 2.0;
                        if (dot(V3{q[0], q[1], 0.0}, v3(upper.normal)) <= 0.0) continue;
                        if (std::abs(f[0]) > half) continue;
                        double const lead = -d * std::abs(f[0]) / half;
                        if (f[1] > lead || f[1] < lead - (length - d)) continue;
                        ++covered;
                        double const outer = (upper.lift * (-f[1] / length)) + upper.thickness;
                        EXPECT_GT(f[2], outer) << "row " << i + 1 << " scale " << j << " vertex "
                                               << v << " over row " << i << " scale " << k;
                    }
                }
            }
            EXPECT_GT(covered, 0u) << "row " << i;
        }
    }
}

// The V's depth in the tip frame: inner corners on the centre line at 0 and -(length - d), at the
// ends at -d and -length, d = share * length.
void expectPointDepth(SurfaceChevron const& c, double share) {
    EntityMeshData const m = buildSurfaceChevron(c);
    ASSERT_EQ(m.vertices.size(), 48u);
    double const d = share * c.length;
    for (std::size_t i = 0; i < m.vertices.size(); ++i) {
        V3 const f = tipFrame(c, pos(m, static_cast<std::uint32_t>(i)));
        if (std::abs(f[2] - (c.lift * (-f[1] / c.length))) > 1e-3) continue;
        double const lead = std::abs(f[0]) < 1e-3 ? 0.0 : -d;
        EXPECT_TRUE(std::abs(f[1] - lead) < 1e-3 || std::abs(f[1] - (lead - (c.length - d))) < 1e-3)
            << "vertex " << i << " at " << f[0] << ", " << f[1];
        if (std::abs(f[0]) >= 1e-3) EXPECT_NEAR(std::abs(f[0]), c.width / 2.0, 1e-3) << i;
    }
    double const rise = c.lift * d / c.length;
    EXPECT_TRUE(hasAmong(m, 0, 48, add(v3(c.tip), V3{c.width / 2.0, -d, rise})));
    EXPECT_TRUE(hasAmong(m, 0, 48, add(v3(c.tip), V3{-c.width / 2.0, -d, rise})));
}

TEST(BuildSurfaceChevronTest, ThePointShareSetsTheVsDepthAcrossItsRange) {
    for (double const share : {0.0, 0.25, 0.5, k_run_chevron_point_share}) {
        SCOPED_TRACE(share);
        SurfaceChevron c = testSurfaceChevron();
        ASSERT_EQ(c.toward[1], 1.0f);
        c.point_share = static_cast<float>(share);
        expectPointDepth(c, share);
    }
}

TEST(BuildSurfaceChevronTest, APointShareOutsideZeroToAHalfIsEmpty) {
    for (float const share : {-0.01f, 0.51f, 1.0f}) {
        SCOPED_TRACE(share);
        SurfaceChevron c = testSurfaceChevron();
        c.point_share = share;
        expectEmpty(buildSurfaceChevron(c));
    }
}

TEST(BuildSurfaceChevronTest, TheDefaultPointShareIsTheSurfaceChevronShare) {
    EXPECT_EQ(SurfaceChevron{}.point_share, static_cast<float>(k_surface_chevron_point_share));
    EXPECT_GE(k_run_chevron_point_share, 0.0);
    EXPECT_LE(k_run_chevron_point_share, 0.5);
}

// A single-column run only needs length (1 - share) of cover per pitch: every suit's pitch fits.
TEST(BuildSurfaceChevronTest, TheRunShareStillCoversAPitchForEverySuit) {
    for (suit::SuitType const s :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        ArmorLayout const a = armorLayout(s);
        double const length = mmOf(a.scale_length);
        double const pitch = length * (1.0 - (a.scale_overlap_percent / 100.0));
        EXPECT_LT(pitch, length * (1.0 - k_run_chevron_point_share)) << suit::name(s);
    }
}

// The pack's cushion grid point (j, k) as a body-frame point, j = -8 .. 8, k = -4 .. 4.
std::size_t cushionIndex(int j, int k) {
    return (static_cast<std::size_t>(k + 4) * k_cushion_columns) + static_cast<std::size_t>(j + 8);
}

// The drawn pack's half width at body-frame height `up` (body_proportions.hpp backpackHalfRightAt,
// continuous; the integer one truncates within 1 mm).
double packHalfWidthAt(BodyPart const& pack, double up) {
    V3 const c = rfu(pack.a);
    V3 const h = rfu(pack.half_extents);
    double const bottom = mmOf(pack.taper_bottom_half_right);
    if (bottom <= 0.0) return h[0];
    double const above = std::clamp((up - (c[2] - h[2])) / (2.0 * h[2]), 0.0, 1.0);
    return bottom + ((h[0] - bottom) * above);
}

TEST_P(BuildSuitMeshesTest, ThePacksCushionIsItsDocumentedGridCurvingToTheFrontRim) {
    double const t = plateThickness(GetParam());
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_backpack) continue;
        EntityMeshData const& m = m_meshes[i];
        ASSERT_GE(m.vertices.size(), k_cushion_vertices + k_front_face_vertices);
        FrameOffsetMm const joint = jointOf(part);
        V3 const c = rfu(part.a);
        V3 const h = rfu(part.half_extents);
        double const front = c[1] + h[1];
        double const rear = c[1] - h[1];
        double const depth = front - rear - (4.0 * t);
        auto const curve = [](double s) {
            return std::pow(std::max(0.0, 1.0 - std::pow(std::abs(s), 4.0)), 0.25);
        };
        auto const at = [&](int j, int k) {
            return bodyFramePoint(m.vertices[cushionIndex(j, k)], joint);
        };
        for (int k = -4; k <= 4; ++k) {
            double const v = std::sin(std::numbers::pi * k / 8.0);
            double const up = c[2] + (v * h[2]);
            double const rim_x = at(8, k)[0] - c[0];
            EXPECT_NEAR(rim_x, packHalfWidthAt(part, up), 1.0) << "row " << k;
            for (int j = -8; j <= 8; ++j) {
                SCOPED_TRACE(::testing::Message() << "j " << j << " k " << k);
                double const u = std::sin(std::numbers::pi * j / 16.0);
                V3 const p = at(j, k);
                EXPECT_NEAR(p[2], up, k_tol);
                EXPECT_NEAR(p[0] - c[0], u * rim_x, k_tol);
                EXPECT_NEAR(p[1], front - (depth * curve(u) * curve(v)), k_tol);
                EXPECT_GE(p[1], rear + (4.0 * t) - k_tol);
                EXPECT_LE(p[1], front + k_tol);
                if (std::abs(j) == 8 || std::abs(k) == 4) EXPECT_NEAR(p[1], front, k_tol);
            }
        }
        EXPECT_NEAR(at(0, 0)[1], rear + (4.0 * t), k_tol);
        return;
    }
    ADD_FAILURE() << "no pack";
}

TEST_P(BuildSuitMeshesTest, ThePacksCushionNormalsAreTheSumsOfItsTriangleNormals) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body()[i].kind != BodyPartKind::k_backpack) continue;
        EntityMeshData const& m = m_meshes[i];
        ASSERT_GE(triangleCount(m), k_cushion_triangles);
        std::vector<V3> sum(k_cushion_vertices, V3{0.0, 0.0, 0.0});
        for (std::size_t tri = 0; tri < k_cushion_triangles; ++tri) {
            std::array<std::uint32_t, 3> const ix{m.indices[3 * tri], m.indices[(3 * tri) + 1],
                                                  m.indices[(3 * tri) + 2]};
            for (std::uint32_t const x : ix) ASSERT_LT(x, k_cushion_vertices);
            V3 const nrm =
                unit(cross(sub(pos(m, ix[1]), pos(m, ix[0])), sub(pos(m, ix[2]), pos(m, ix[0]))));
            for (std::uint32_t const x : ix) sum[x] = add(sum[x], nrm);
        }
        for (std::size_t v = 0; v < k_cushion_vertices; ++v) {
            EXPECT_LT(dist(v3(m.vertices[v].normal), unit(sum[v])), 1e-3) << v;
        }
        EXPECT_LT(m.vertices[cushionIndex(0, 0)].normal[2], 0.0f);
        return;
    }
    ADD_FAILURE() << "no pack";
}

TEST_P(BuildSuitMeshesTest, ThePacksFrontFaceCoversTheCushionRimFlatOnTheFrontPlane) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_backpack) continue;
        EntityMeshData const& m = m_meshes[i];
        ASSERT_GE(m.vertices.size(), k_cushion_vertices + k_front_face_vertices);
        ASSERT_GE(triangleCount(m), k_cushion_triangles + k_front_face_triangles);
        FrameOffsetMm const joint = jointOf(part);
        V3 const c = rfu(part.a);
        double const front = c[1] + rfu(part.half_extents)[1];
        std::size_t const v0 = k_cushion_vertices;
        for (std::size_t v = v0; v < v0 + k_front_face_vertices; ++v) {
            EXPECT_NEAR(bodyFramePoint(m.vertices[v], joint)[1], front, k_tol) << v;
            EXPECT_LT(dist(v3(m.vertices[v].normal), V3{0.0, 0.0, 1.0}), 1e-6) << v;
        }
        std::size_t rim = 0;
        for (int k = -4; k <= 4; ++k) {
            for (int j = -8; j <= 8; ++j) {
                if (std::abs(j) != 8 && std::abs(k) != 4) continue;
                ++rim;
                EXPECT_TRUE(hasAmong(m, v0, k_front_face_vertices,
                                     pos(m, static_cast<std::uint32_t>(cushionIndex(j, k)))))
                    << "rim " << j << ", " << k;
            }
        }
        EXPECT_EQ(rim, 48u);
        V3 const centre = meshLocal(V3{c[0], front, c[2]}, joint);
        bool found = false;
        for (std::size_t v = v0; v < v0 + k_front_face_vertices; ++v) {
            found = found || dist(pos(m, static_cast<std::uint32_t>(v)), centre) < k_tol;
        }
        EXPECT_TRUE(found);
        for (std::size_t tri = k_cushion_triangles;
             tri < k_cushion_triangles + k_front_face_triangles; ++tri) {
            std::array<std::uint32_t, 3> const ix{m.indices[3 * tri], m.indices[(3 * tri) + 1],
                                                  m.indices[(3 * tri) + 2]};
            for (std::uint32_t const x : ix) {
                EXPECT_GE(x, v0);
                EXPECT_LT(x, v0 + k_front_face_vertices);
            }
            V3 const nrm =
                cross(sub(pos(m, ix[1]), pos(m, ix[0])), sub(pos(m, ix[2]), pos(m, ix[0])));
            EXPECT_GT(nrm[2], 0.0) << tri;
        }
        return;
    }
    ADD_FAILURE() << "no pack";
}

}  // namespace
}  // namespace unbound::render3d
