#include "src/unbound/render/suit_mesh.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <numbers>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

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

// How far `p` (body frame) lies outside `part`'s primitive solid (<= 0 inside).
double outside(BodyPart const& part, V3 const& p) {
    V3 const a = rfu(part.a);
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

bool hasBootThrusters(suit::SuitType suit) {
    return std::ranges::any_of(suitThrusters(suit), [](ThrusterGeometry const& t) {
        return t.side == ThrusterSide::k_down;
    });
}

bool startsWithLoft(BodyPartKind k, suit::SuitType suit) {
    if (k == BodyPartKind::k_foot) return !armorLayout(suit).boots;
    return !isFaceted(k) && k != BodyPartKind::k_head;
}

constexpr auto k_ring_points = static_cast<std::size_t>(k_loft_rings * k_loft_segments);
constexpr double k_tol = 1e-2;  // mm: float rounding of positions of a few hundred mm
constexpr std::size_t k_loft_triangles =
    2 * static_cast<std::size_t>(k_loft_segments) * static_cast<std::size_t>(k_loft_rings - 1) +
    2 * static_cast<std::size_t>(k_loft_segments);

// The band armorLayout puts on a limb segment kind (rows == 0 for any other kind).
PlateBand bandOf(suit::SuitType suit, BodyPartKind kind) {
    ArmorLayout const a = armorLayout(suit);
    switch (kind) {
        case BodyPartKind::k_upper_arm:
            return a.upper_arm;
        case BodyPartKind::k_forearm:
            return a.forearm;
        case BodyPartKind::k_thigh:
            return a.thigh;
        case BodyPartKind::k_shin:
            return a.shin;
        default:
            return PlateBand{0, 0, 0};
    }
}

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
            EXPECT_LE(outside(part, bodyFramePoint(v, joint)), k_suit_mesh_envelope_tolerance_mm)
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
            EXPECT_EQ(toneCount(m, MeshTone::k_secondary), m.vertices.size());
            EXPECT_EQ(componentCount(m), layout.helmet_optics);
        } else if (part.kind == BodyPartKind::k_head) {
            expectHardEdged(m);
            EXPECT_GT(toneCount(m, MeshTone::k_primary), 0u);
            EXPECT_GT(toneCount(m, MeshTone::k_undersuit), 0u);
            EXPECT_EQ(toneCount(m, MeshTone::k_primary) + toneCount(m, MeshTone::k_undersuit),
                      m.vertices.size());
        } else if (part.kind == BodyPartKind::k_backpack) {
            expectHardEdged(m);
            EXPECT_GT(toneCount(m, MeshTone::k_primary), 0u);
            EXPECT_GT(toneCount(m, MeshTone::k_emissive), 0u);
        }
    }
}

TEST_P(BuildSuitMeshesTest, EveryLoftedPartStartsWithAClosedUndersuitLoft) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (!startsWithLoft(body()[i].kind, GetParam())) continue;
        SCOPED_TRACE(i);
        ASSERT_GE(m_meshes[i].vertices.size(), k_ring_points + 2);
        EntityMeshData const m = loftPrefix(m_meshes[i]);
        expectClosedByIndex(m);
        for (EntityVertex const& v : m.vertices) {
            EXPECT_EQ(v.tone, static_cast<std::uint32_t>(MeshTone::k_undersuit));
        }
    }
}

TEST_P(BuildSuitMeshesTest, ALimbSegmentCarriesItsBandsPlates) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (!isLimbSegment(body()[i].kind)) continue;
        SCOPED_TRACE(i);
        PlateBand const band = bandOf(GetParam(), body()[i].kind);
        bool const boot = body()[i].kind == BodyPartKind::k_shin && hasBootThrusters(GetParam());
        std::size_t const nozzle_ring = boot ? 13u * 8u : 0u;
        EXPECT_EQ(toneCount(m_meshes[i], MeshTone::k_primary),
                  36u * band.rows * band.plates + nozzle_ring);
    }
}

TEST_P(BuildSuitMeshesTest, JointSphereRingPointsLieOnTheSphere) {
    bool const caps = armorLayout(GetParam()).shoulder_caps;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (!isJointSphere(part.kind)) continue;
        SCOPED_TRACE(i);
        bool const capped = caps && part.kind == BodyPartKind::k_shoulder_joint;
        if (!capped) {
            ASSERT_EQ(m_meshes[i].vertices.size(), k_ring_points + 2);
        }
        FrameOffsetMm const joint = jointOf(part);
        double const first = dist(bodyFramePoint(m_meshes[i].vertices[0], joint), rfu(part.a));
        for (std::size_t j = 0; j < k_ring_points; ++j) {
            double const d = dist(bodyFramePoint(m_meshes[i].vertices[j], joint), rfu(part.a));
            EXPECT_NEAR(d, capped ? first : mmOf(part.radius), k_tol) << j;
        }
        if (capped) {
            EXPECT_LT(first, mmOf(part.radius));
            std::size_t primaries = 0;
            for (EntityVertex const& v : m_meshes[i].vertices) {
                if (v.tone != static_cast<std::uint32_t>(MeshTone::k_primary)) continue;
                ++primaries;
                EXPECT_GE(bodyFramePoint(v, joint)[2], rfu(part.a)[2] - k_tol);
            }
            EXPECT_GT(primaries, 0u);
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
        bool const banded = bandOf(GetParam(), part.kind).rows > 0;
        V3 const first_cap = bodyFramePoint(m.vertices[k_ring_points], joint);
        V3 const last_cap = bodyFramePoint(m.vertices[k_ring_points + 1], joint);
        bool const forward = dist(first_cap, a) < dist(first_cap, b);
        EXPECT_LT(dist(forward ? first_cap : last_cap, a), k_tol);
        EXPECT_LT(dist(forward ? last_cap : first_cap, b), k_tol);
        double radius_at_a = -1.0;
        double radius_at_b = -1.0;
        bool const boot = part.kind == BodyPartKind::k_shin && hasBootThrusters(GetParam());
        for (std::size_t ring = 0; ring < static_cast<std::size_t>(k_loft_rings); ++ring) {
            std::vector<V3> const pts = ringPoints(m, joint, ring);
            V3 const c = mean(pts);
            double const rr = dist(pts[0], c);
            bool const centred = distanceToLine(c, a, b) < k_tol;
            if (!boot) EXPECT_TRUE(centred) << ring;
            for (V3 const& p : pts) {
                EXPECT_NEAR(dist(p, c), rr, k_tol) << ring;
                EXPECT_NEAR(dot(sub(p, c), unit(sub(b, a))), 0.0, k_tol) << ring;
                EXPECT_LE(distanceToLine(p, a, b), r + k_tol) << ring;
            }
            if (dist(c, a) < k_tol) radius_at_a = rr;
            if (dist(c, b) < k_tol) radius_at_b = rr;
        }
        if (banded) {
            EXPECT_GT(radius_at_a, 0.0);
            EXPECT_LE(radius_at_a, r + k_tol);
            EXPECT_GT(radius_at_b, 0.0);
            EXPECT_LE(radius_at_b, r * k_limb_taper + k_tol);
        } else {
            EXPECT_NEAR(radius_at_a, r, k_tol);
            EXPECT_NEAR(radius_at_b, r * k_limb_taper, k_tol);
        }
    }
}

TEST_P(BuildSuitMeshesTest, TheNeckIsAStraightCircularLoftOfItsRadiusFromAToB) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_neck) continue;
        EntityMeshData const& m = m_meshes[i];
        ArmorLayout const layout = armorLayout(GetParam());
        bool const ringed = layout.neck_rings > 0;
        if (!ringed) {
            ASSERT_EQ(m.vertices.size(), k_ring_points + 2);
        }
        EXPECT_EQ(toneCount(m, MeshTone::k_primary) > 0, ringed);
        double const radius = mmOf(part.radius) - (ringed ? mmOf(layout.plate_thickness) : 0.0);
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
        if (armorLayout(GetParam()).boots) {
            EXPECT_EQ(toneCount(m, MeshTone::k_primary), m.vertices.size());
            expectHardEdged(m);
            expectClosedByPosition(m);
            double lowest = 1e9;
            for (EntityVertex const& v : m.vertices) {
                lowest = std::min(lowest, bodyFramePoint(v, joint)[2]);
            }
            EXPECT_NEAR(lowest, sole, k_suit_mesh_envelope_tolerance_mm);
            continue;
        }
        ASSERT_EQ(m.vertices.size(), k_ring_points + 2);
        V3 const rear_cap = bodyFramePoint(m.vertices[k_ring_points], joint);
        V3 const front_cap = bodyFramePoint(m.vertices[k_ring_points + 1], joint);
        EXPECT_NEAR(rear_cap[1], a[1] - h[1], k_suit_mesh_envelope_tolerance_mm);
        EXPECT_NEAR(front_cap[1], a[1] + h[1], k_suit_mesh_envelope_tolerance_mm);
        for (std::size_t ring = 0; ring < static_cast<std::size_t>(k_loft_rings); ++ring) {
            // Ring point j sits at t = 2 pi j / segments: the half axes are the points at t = 0
            // and t = pi / 2 less the centre, and the ellipse's lowest point is centre.up -
            // |(axis_a.up, axis_b.up)|.
            static_assert(k_loft_segments % 4 == 0);
            std::vector<V3> const pts = ringPoints(m, joint, ring);
            V3 const c = mean(pts);
            V3 const axis_a = sub(pts[0], c);
            V3 const axis_b = sub(pts[k_loft_segments / 4], c);
            double const lowest = c[2] - std::hypot(axis_a[2], axis_b[2]);
            EXPECT_NEAR(lowest, sole, k_suit_mesh_envelope_tolerance_mm) << ring;
        }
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

}  // namespace
}  // namespace unbound::render3d
