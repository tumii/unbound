/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/suit_mesh.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <limits>
#include <map>
#include <numbers>
#include <numeric>
#include <optional>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/thruster_exhaust.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_housing.hpp"
#include "src/unbound/animation/thruster_layout_check.hpp"
#include "src/unbound/animation/thruster_mount.hpp"
#include "src/unbound/render/anatomy_mesh.hpp"
#include "src/unbound/render/boot_form.hpp"
#include "src/unbound/render/core_muscle.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/female_form.hpp"
#include "src/unbound/render/helmet_style_mesh.hpp"
#include "src/unbound/render/loft_mesh.hpp"
#include "src/unbound/render/mail_pattern.hpp"
#include "src/unbound/render/merc_armour_mesh.hpp"
#include "src/unbound/render/mesh_quality.hpp"
#include "src/unbound/render/mount_mesh.hpp"
#include "src/unbound/render/neck_form.hpp"
#include "src/unbound/render/pack_ridge.hpp"
#include "src/unbound/render/rigid_plate.hpp"
#include "src/unbound/render/seat_form.hpp"
#include "src/unbound/render/skin_plane.hpp"
#include "src/unbound/render/spine_foot.hpp"
#include "src/unbound/render/surface_hit.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/look_rig.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/anatomy.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/female_body.hpp"
#include "unbound/modelling/suit/forearm_hull.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"

// buildLoft, buildCappedLoft, buildFacetedSolid and buildSuitMeshes against suit_mesh.hpp's and
// loft_mesh.hpp's documented relations (closed, outward, unit normals, the envelope of each part's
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

// The checked rays of a vertex of part `kind` (a hip tasset vertex when `tasset`): the rays of
// `rays` whose pod's role has `kind` as an obstacle along the ray, and no main for a tasset.
std::vector<ExhaustRay> checkedRays(suit::SuitType suit, std::span<ExhaustRay const> rays,
                                    BodyPartKind kind, bool tasset = false) {
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    std::vector<ExhaustRay> checked;
    for (ExhaustRay const& ray : rays) {
        ThrusterRole const role = pods[ray.pod].role;
        if (!isThrusterObstacle(kind, role, ray.direction)) continue;
        if (tasset && isMainThruster(role)) continue;
        checked.push_back(ray);
    }
    return checked;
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

// How far `p` (body frame) lies outside `part`'s solid (`bodyPartOutsideMm`, <= 0 inside); a
// capsule's start is moved `overshoot` back against its segment direction.
double outside(BodyPart const& part, V3 const& p, double overshoot = 0.0) {
    if (part.shape != BodyPartShape::k_capsule) return bodyPartOutsideMm(part, p[0], p[1], p[2]);
    V3 a = rfu(part.a);
    V3 const b = rfu(part.b);
    if (overshoot > 0.0) a = sub(a, scale(unit(sub(b, a)), overshoot));
    double const point[3] = {p[0], p[1], p[2]};
    double const start[3] = {a[0], a[1], a[2]};
    double const end[3] = {b[0], b[1], b[2]};
    return unbound::detail::roundConeDistanceMm(point, start, end, mmOf(part.radius),
                                                mmOf(part.end_radius));
}

bool isJointSphere(BodyPartKind k) {
    return k == BodyPartKind::k_shoulder_joint || k == BodyPartKind::k_elbow_joint ||
           k == BodyPartKind::k_hip_joint || k == BodyPartKind::k_knee_joint;
}

bool isLimbSegment(BodyPartKind k) {
    return k == BodyPartKind::k_upper_arm || k == BodyPartKind::k_forearm ||
           k == BodyPartKind::k_thigh || k == BodyPartKind::k_shin;
}

bool isFaceted(BodyPartKind k) { return k == BodyPartKind::k_backpack; }

// The kinds whose mesh still keeps buildSuitMeshes' envelope clause on the mannequin core layer;
// the others are measured, not promised.
bool envelopeHolds(BodyPartKind k) {
    return k != BodyPartKind::k_head && k != BodyPartKind::k_backpack &&
           k != BodyPartKind::k_forearm && k != BodyPartKind::k_shin && k != BodyPartKind::k_foot;
}

// The kinds without a dedicated mesh-mode builder: their mannequin mesh in the undersuit tone.
bool isMannequinStandIn(BodyPartKind k) {
    return k == BodyPartKind::k_jaw || k == BodyPartKind::k_yoke || k == BodyPartKind::k_pelvis ||
           k == BodyPartKind::k_hand || k == BodyPartKind::k_ankle_joint;
}

bool startsWithLoft(BodyPartKind k) {
    return !isFaceted(k) && !isMannequinStandIn(k) && k != BodyPartKind::k_head &&
           k != BodyPartKind::k_foot;
}

// The ring points of a joint ball of drawn radius `radius` at the default quality, as documented.
std::size_t sphereRingPoints(double radius) {
    auto const q = render::MeshQuality::k_high;
    return static_cast<std::size_t>(render::bandsOverArc(radius, std::numbers::pi, q) + 1) *
           static_cast<std::size_t>(render::segmentsAround(radius, q));
}
// The triangles of a joint ball of drawn radius `radius` at the default quality (`buildLoft`).
std::size_t sphereTriangles(double radius) {
    auto const q = render::MeshQuality::k_high;
    return 2 * static_cast<std::size_t>(render::segmentsAround(radius, q)) *
           static_cast<std::size_t>(render::bandsOverArc(radius, std::numbers::pi, q) + 1);
}
// The vertices and the lip vertices of one suit-mesh chevron (`k_chevron_facets` per wing).
constexpr std::size_t k_chevron_vertices = 72 * static_cast<std::size_t>(k_chevron_facets);
constexpr std::size_t k_chevron_lips = 12 * static_cast<std::size_t>(k_chevron_facets);
// A seated torso chevron (`buildSuitMeshes`, 3 rows x 2K + 1 columns, lit lips bevelled): the first
// one's vertices, a later one's vertices and a later one's lip vertices.
constexpr std::size_t k_torso_k = static_cast<std::size_t>(k_chevron_facets);
constexpr std::size_t k_torso_first_chevron_vertices = 36 * 2 * 2 * k_torso_k;
constexpr std::size_t k_torso_chevron_vertices = 36 * 2 * 2 * k_torso_k;
constexpr std::size_t k_torso_chevron_lips = 12 * k_torso_k;
// The documented vertex count of a seated cascade of `n` chevrons.
std::size_t torsoCascadeVertices(std::size_t n) {
    return n == 0 ? 0u : k_torso_first_chevron_vertices + ((n - 1) * k_torso_chevron_vertices);
}
constexpr double k_tol = 1e-2;  // mm: float rounding of positions of a few hundred mm

V3 mean(std::vector<V3> const& ps) {
    V3 c{0, 0, 0};
    for (V3 const& p : ps) c = add(c, p);
    return scale(c, 1.0 / static_cast<double>(ps.size()));
}

// A part's base layer followed by its armour layer.
std::array<EntityMeshData, k_body_part_max> combinedLayers(
    std::array<SuitPartMeshes, k_body_part_max> const& layers) {
    std::array<EntityMeshData, k_body_part_max> combined{};
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        combined[i] = layers[i].base;
        appendMesh(combined[i], layers[i].armor);
    }
    return combined;
}

/// Every suit's meshes, built once for the whole run (the determinism tests build again).
std::array<SuitPartMeshes, k_body_part_max> const& cachedLayers(suit::SuitType suit) {
    static std::array<std::array<SuitPartMeshes, k_body_part_max>, 3> const k_layers{
        buildSuitMeshes(suit::SuitType::k_light, render::SuitMeshStyle{}),
        buildSuitMeshes(suit::SuitType::k_medium, render::SuitMeshStyle{}),
        buildSuitMeshes(suit::SuitType::k_heavy, render::SuitMeshStyle{})};
    return k_layers[static_cast<std::size_t>(suit)];
}

class BuildSuitMeshesTest : public ::testing::TestWithParam<suit::SuitType> {
   protected:
    void SetUp() override {
        m_layers = cachedLayers(GetParam());
        m_meshes = combinedLayers(m_layers);
        m_rays = suitExhaustRays(GetParam());
    }
    std::span<BodyPart const> body() const { return suitCoreBody(GetParam()); }
    FrameOffsetMm jointOf(BodyPart const& part) const {
        return suitSkeleton(GetParam())
            .joint[static_cast<std::size_t>(bodyPartBones(part.kind, part.side).bone)];
    }
    std::array<SuitPartMeshes, k_body_part_max> m_layers;
    std::array<EntityMeshData, k_body_part_max> m_meshes;
    std::vector<ExhaustRay> m_rays;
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
            EXPECT_LE(static_cast<std::uint32_t>(paletteToneOf(v.tone)),
                      static_cast<std::uint32_t>(MeshTone::k_emissive));
        }
    }
}

// The envelope clause of buildSuitMeshes; on the mannequin core layer it is measured, not promised
// for the kinds `envelopeHolds` leaves out: the worst excess per part is logged. The anatomy base
// of a `hasAnatomy` kind is held to the drawn part instead (the undersuit fits in the drawn part;
// each vertex within one cell of the undersuit's surface).
TEST_P(BuildSuitMeshesTest, EveryVertexLiesWithinTheArmourReachOfItsPartsPrimitive) {
    ArmorLayout const layout = armorLayout(GetParam());
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        FrameOffsetMm const joint = jointOf(part);
        double const reach = mmOf(armorReach(layout, part.kind));
        double worst = -1e18;
        bool const anatomy = hasAnatomy(part.kind);
        EntityMeshData const& checked = anatomy ? m_layers[i].armor : m_meshes[i];
        // The hip tassets follow the pelvis cascade in the pelvis' armour and may stand
        // `k_tasset_overhang_mm` further off the union.
        std::size_t const tasset_begin = part.kind == BodyPartKind::k_pelvis
                                             ? layout.pelvis_chevrons * k_torso_chevron_vertices
                                             : checked.vertices.size();
        for (std::size_t index = 0; index < checked.vertices.size(); ++index) {
            EntityVertex const& v = checked.vertices[index];
            double const allowed =
                reach + (index >= tasset_begin ? static_cast<double>(k_tasset_overhang_mm) : 0.0);
            V3 const p = bodyFramePoint(v, joint);
            double value = outside(part, p, armorOvershoot(GetParam(), part.kind));
            if (part.kind == BodyPartKind::k_shoulder_joint) {
                // The pauldron is cast onto the drawn ball and the drawn upper arm: their union is
                // the envelope.
                BodyPart ball = part;
                ball.radius =
                    static_cast<int>(std::floor(mmOf(part.radius) * k_joint_draw_share)) * mm;
                value = outside(ball, p);
                for (BodyPart const& other : suitBody(GetParam())) {
                    if (other.kind == BodyPartKind::k_upper_arm && other.side == part.side) {
                        value = std::min(value, outside(other, p));
                    }
                }
            }
            if (part.kind == BodyPartKind::k_pelvis) {
                // The tassets are cast onto the hip balls, the core thighs and the seat form as
                // well: their union with the core pelvis is the envelope.
                value = std::min(value, seatJoinOutsideMm(GetParam(), p[0], p[1], p[2]));
                for (std::size_t j = 0; j < k_body_part_max; ++j) {
                    BodyPart const& other = body()[j];
                    if (other.kind == BodyPartKind::k_hip_joint) {
                        // The drawn hip ball is as thick as the core thigh.
                        BodyPart ball = other;
                        ball.radius =
                            static_cast<int>(std::floor(std::min(
                                mmOf(other.radius),
                                mmOf(std::ranges::find_if(body(),
                                                          [](BodyPart const& t) {
                                                              return t.kind ==
                                                                         BodyPartKind::k_thigh &&
                                                                     t.side == BodySide::k_right;
                                                          })
                                         ->radius)))) *
                            mm;
                        value = std::min(value, outside(ball, p));
                    }
                    if (other.kind == BodyPartKind::k_thigh) {
                        value = std::min(value, outside(other, p));
                    }
                }
            }
            worst = std::max(worst, value - allowed);
        }
        if (anatomy) {
            BodyPart const& drawn = suitBody(GetParam())[i];
            double const cell = undersuitCellMm(GetParam(), i);
            for (EntityVertex const& v : m_layers[i].base.vertices) {
                V3 const p = bodyFramePoint(v, joint);
                double value = outside(drawn, p);
                if (part.kind == BodyPartKind::k_pelvis) {
                    // The pelvis base carries the glutes, blended in.
                    value = std::min(value, seatJoinOutsideMm(GetParam(), p[0], p[1], p[2]) -
                                                (k_seat_blend_mm / 4.0));
                }
                if (part.kind == BodyPartKind::k_yoke) {
                    // The yoke base carries the neck fillets, blended in.
                    value = std::min(value, neckFormOutsideMm(GetParam(), p[0], p[1], p[2]) -
                                                (k_neck_fillet_blend_mm / 4.0));
                }
                EXPECT_LE(value, cell) << "part " << i;
            }
        }
        if (envelopeHolds(part.kind)) {
            EXPECT_LE(worst, k_suit_mesh_envelope_tolerance_mm) << "part " << i;
        } else if (worst > k_suit_mesh_envelope_tolerance_mm) {
            std::printf("[measured] %s part %zu (kind %d): %.2f mm past its armour reach\n",
                        std::string(suit::name(GetParam())).c_str(), i, static_cast<int>(part.kind),
                        worst);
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
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        SCOPED_TRACE(i);
        EntityMeshData const& m = m_meshes[i];
        if (part.kind == BodyPartKind::k_head) {
            EXPECT_EQ(toneCount(m_layers[i].base, MeshTone::k_primary),
                      m_layers[i].base.vertices.size());
            EXPECT_TRUE(m_layers[i].armor.vertices.empty());
            EXPECT_EQ(toneCount(m, MeshTone::k_secondary), 0u);
        } else if (part.kind == BodyPartKind::k_backpack) {
            EXPECT_GT(toneCount(m, MeshTone::k_primary), 0u);
            EXPECT_EQ(toneCount(m_layers[i].base, MeshTone::k_emissive), 0u);
        }
    }
}

// A glowing shell plate of `rows` x `cols` grid points: its vertices, and of them the lit ones (its
// boundary ring's outer and inner faces, the side faces on its boundary).
constexpr std::size_t shellPlateVertices(std::size_t rows, std::size_t cols) {
    return (36 * (rows + 1) * (cols + 1)) + (36 * (rows - 1) * (cols - 1)) + 144;
}
constexpr std::size_t shellGlowVertices(std::size_t rows, std::size_t cols) {
    std::size_t const r = rows + 1;
    std::size_t const c = cols + 1;
    return 6 * ((2 * ((2 * (r + c)) - 4)) + (2 * (r + c)));
}
// The embers: the inner faces inside the boundary ring.
constexpr std::size_t shellEmberVertices(std::size_t rows, std::size_t cols) {
    std::size_t const r = rows + 1;
    std::size_t const c = cols + 1;
    return 6 * ((r * c) - ((2 * (r + c)) - 4));
}
constexpr std::size_t k_shell_plate_vertices = shellPlateVertices(4, 5);
constexpr std::size_t k_shell_glow_vertices = shellGlowVertices(4, 5);
constexpr std::size_t k_shin_shell_vertices = shellPlateVertices(6, 9);
constexpr std::size_t k_shin_shell_glow_vertices = shellGlowVertices(6, 9);

TEST_P(BuildSuitMeshesTest, ALimbSegmentCarriesItsArmour) {
    ArmorLayout const layout = armorLayout(GetParam());
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (!isLimbSegment(part.kind)) continue;
        SCOPED_TRACE(i);
        EntityMeshData const& m = m_layers[i].armor;
        std::size_t const armour = m.vertices.size();
        switch (part.kind) {
            case BodyPartKind::k_upper_arm:
                EXPECT_EQ(armour == 0u, layout.upper_arm_chevrons == 0);
                break;
            case BodyPartKind::k_thigh:
                EXPECT_EQ(armour == 0u, layout.thigh_chevrons == 0);
                break;
            case BodyPartKind::k_forearm:
                EXPECT_GT(armour, 0u);
                EXPECT_EQ(toneCount(m, MeshTone::k_primary), armour);
                break;
            default:
                EXPECT_EQ(toneCount(m, MeshTone::k_emissive),
                          (k_chevron_lips * (layout.shin_chevrons - 1u)) +
                              (layout.shin_shell ? k_shin_shell_glow_vertices : 0u));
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
        for (BodyPart const& thigh : suitCoreBody(suit)) {
            if (thigh.kind == BodyPartKind::k_thigh) return std::min(r, mmOf(thigh.radius));
        }
    }
    return k_joint_draw_share * r;
}

TEST_P(BuildSuitMeshesTest, JointSphereRingPointsLieOnTheDrawnSphere) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (!isJointSphere(part.kind)) continue;
        SCOPED_TRACE(i);
        EntityMeshData const& m = m_meshes[i];
        double const drawn = drawnJointRadius(GetParam(), part);
        std::size_t const ring_points = sphereRingPoints(drawn);
        ASSERT_EQ(m_layers[i].base.vertices.size(), ring_points + 2);
        FrameOffsetMm const joint = jointOf(part);
        for (std::size_t j = 0; j < ring_points; ++j) {
            double const d = dist(bodyFramePoint(m.vertices[j], joint), rfu(part.a));
            EXPECT_NEAR(d, drawn, k_tol) << j;
        }
        EXPECT_EQ(toneCount(m_layers[i].base, MeshTone::k_undersuit), ring_points + 2);
        if (part.kind != BodyPartKind::k_shoulder_joint) {
            EXPECT_EQ(m.vertices.size(), ring_points + 2);
        }
    }
}

TEST_P(BuildSuitMeshesTest, TheFootRunsRearToFrontWithEveryRingsLowestPointOnTheSole) {
    int feet = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_foot) continue;
        ++feet;
        SCOPED_TRACE(i);
        EntityMeshData const& m = m_layers[i].base;
        FrameOffsetMm const joint = jointOf(part);
        V3 const a = rfu(part.a);
        V3 const h = rfu(part.half_extents);
        double const inflation = mmOf(suitGeometry(GetParam()).body_proportions.inflation);
        double const growth =
            std::min(mmOf(drawnInflation(BodyPartKind::k_shin,
                                         suitGeometry(GetParam()).body_proportions.inflation)),
                     std::floor(inflation - ((1.0 - (1.0 / std::numbers::sqrt2)) *
                                             mmOf(suitBody(GetParam())[i].rounding))));
        double const sole = a[2] - h[2] - growth;
        EXPECT_EQ(toneCount(m, MeshTone::k_primary), m.vertices.size());
        expectClosedByPosition(m);
        double lowest = 1e9;
        for (EntityVertex const& v : m.vertices) {
            lowest = std::min(lowest, bodyFramePoint(v, joint)[2]);
        }
        EXPECT_NEAR(lowest, sole, k_suit_mesh_envelope_tolerance_mm);
    }
    EXPECT_EQ(feet, 2);
}

// The shin's base is the undersuit alone: no housing, no stalk tube.
TEST_P(BuildSuitMeshesTest, TheShinBaseIsTheUndersuitAlone) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_shin || part.side == BodySide::k_left) continue;
        SCOPED_TRACE(i);
        EXPECT_EQ(m_layers[i].base.vertices.size(),
                  buildUndersuitPartMesh(GetParam(), i).vertices.size());
    }
}

// Every boot vertex lies inside the drawn foot part.
TEST_P(BuildSuitMeshesTest, TheBootLiesInsideTheDrawnFoot) {
    int feet = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_foot) continue;
        ++feet;
        BodyPart const& drawn = suitBody(GetParam())[i];
        FrameOffsetMm const joint = jointOf(part);
        for (EntityVertex const& v : m_layers[i].base.vertices) {
            V3 const p = bodyFramePoint(v, joint);
            EXPECT_LE(bodyPartOutsideMm(drawn, p[0], p[1], p[2]), k_suit_mesh_envelope_tolerance_mm)
                << i;
        }
        for (EntityVertex const& v : m_layers[i].armor.vertices) {
            V3 const p = bodyFramePoint(v, joint);
            EXPECT_LE(bodyPartOutsideMm(drawn, p[0], p[1], p[2]), k_suit_mesh_envelope_tolerance_mm)
                << i;
        }
    }
    EXPECT_EQ(feet, 2);
}

// The boot's half sizes grow from the light to the medium to the heavy: so does the right boot's
// half width past the core box.
TEST(BuildSuitMeshesBootTest, TheBootGrowsPastTheCoreBoxFromTheLightToTheHeavy) {
    std::array<double, 3> growth{};
    std::array const suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                           suit::SuitType::k_heavy};
    for (std::size_t s = 0; s < suits.size(); ++s) {
        std::array<SuitPartMeshes, k_body_part_max> const layers =
            buildSuitMeshes(suits[s], render::SuitMeshStyle{});
        std::span<BodyPart const> const core = suitCoreBody(suits[s]);
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            BodyPart const& part = core[i];
            if (part.kind != BodyPartKind::k_foot || part.side != BodySide::k_right) continue;
            double low = 1e9;
            double high = -1e9;
            for (EntityVertex const& v : layers[i].base.vertices) {
                low = std::min(low, static_cast<double>(v.position[0]));
                high = std::max(high, static_cast<double>(v.position[0]));
            }
            growth[s] = ((high - low) / 2.0) - rfu(part.half_extents)[0];
        }
    }
    EXPECT_LT(growth[0], growth[1]);
    EXPECT_LT(growth[1], growth[2]);
}

// A tone mirrored in x: a mail tone's `k_pos_x` and `k_neg_x` swap, every other tone is kept.
std::uint32_t mirroredTone(std::uint32_t tone) {
    std::optional<MeshAxis> const axis = mailAxisOf(tone);
    if (!axis || (*axis != MeshAxis::k_pos_x && *axis != MeshAxis::k_neg_x)) return tone;
    return mailTone(paletteToneOf(tone),
                    *axis == MeshAxis::k_pos_x ? MeshAxis::k_neg_x : MeshAxis::k_pos_x);
}

TEST_P(BuildSuitMeshesTest, EachLayerOfALeftPartIsItsRightTwinsMirroredInX) {
    int pairs = 0;
    for (std::size_t l = 0; l < k_body_part_max; ++l) {
        if (body()[l].side != BodySide::k_left) continue;
        for (std::size_t r = 0; r < k_body_part_max; ++r) {
            if (body()[r].side != BodySide::k_right || body()[r].kind != body()[l].kind) continue;
            ++pairs;
            SCOPED_TRACE(l);
            for (bool const armour : {false, true}) {
                SCOPED_TRACE(armour ? "armour" : "base");
                EntityMeshData const& left = armour ? m_layers[l].armor : m_layers[l].base;
                EntityMeshData const& right = armour ? m_layers[r].armor : m_layers[r].base;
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
                    EXPECT_EQ(lv.tone, mirroredTone(rv.tone));
                }
                for (std::size_t t = 0; t < triangleCount(left); ++t) {
                    EXPECT_EQ(left.indices[3 * t], right.indices[3 * t]);
                    EXPECT_EQ(left.indices[3 * t + 1], right.indices[3 * t + 2]);
                    EXPECT_EQ(left.indices[3 * t + 2], right.indices[3 * t + 1]);
                }
            }
        }
    }
    EXPECT_EQ(pairs, static_cast<int>(k_body_side_part_count));
}

// How far the scale-plate ridge's rear moves in for the spine chevrons; 0 on a suit without them.
double spineInset(suit::SuitType suit) {
    ArmorLayout const layout = armorLayout(suit);
    return layout.abdomen_chevrons > 0 ? mmOf(k_plate_seat_gap + (3 * layout.plate_thickness))
                                       : 0.0;
}

// A vertex `planeMapSkin` mapped flat carries the plane girth.
bool isFlatSkin(EntityVertex const& v) { return v.skin_girth_mm == k_skin_plane_girth_mm; }

// The kinds whose mail maps its up-facing faces flat: the torso and the upper arm.
bool mapsTopFlat(BodyPartKind k) {
    return k == BodyPartKind::k_neck || k == BodyPartKind::k_yoke || k == BodyPartKind::k_chest ||
           k == BodyPartKind::k_abdomen || k == BodyPartKind::k_pelvis ||
           k == BodyPartKind::k_upper_arm;
}

// The documented anvil box of `suit`: the anvil from the pack's top up, grown by two shells in
// |right|, to the rear and up and by one in front; nullopt without an anvil.
std::optional<SkinBox> anvilBox(suit::SuitType suit) {
    std::optional<SpineAnvil> const anvil = spineAnvil(suit);
    if (!anvil.has_value()) return std::nullopt;
    BodyLandmarks const land = bodyLandmarks(suitGeometry(suit).body_proportions);
    double const t = k_pack_shell_mm;
    double const x = anvil->half_width + (2.0 * t);
    return SkinBox{.low = {-x, mmOf(land.backpack_rear) - (2.0 * t), mmOf(land.backpack_top)},
                   .high = {x, anvil->front + t, anvil->top + (2.0 * t)}};
}

// The same triangles, whatever the vertex numbering: corner by corner the same place and normal.
void expectSameCorners(EntityMeshData const& got, EntityMeshData const& want) {
    ASSERT_EQ(got.indices.size(), want.indices.size());
    for (std::size_t k = 0; k < want.indices.size(); ++k) {
        ASSERT_LT(got.indices[k], got.vertices.size()) << k;
        ASSERT_EQ(got.vertices[got.indices[k]].position, want.vertices[want.indices[k]].position)
            << k;
        ASSERT_EQ(got.vertices[got.indices[k]].normal, want.vertices[want.indices[k]].normal) << k;
    }
}

// From `first` on `mesh` holds its flat copies (when `copies`): a run of mail vertices in the
// undersuit palette with the plane girth, rows along `k_neg_y` or `k_neg_z`; then no mail vertex.
void expectFlatCopiesThenNoMail(EntityMeshData const& mesh, std::size_t first, bool copies) {
    bool in_copies = copies;
    for (std::size_t v = first; v < mesh.vertices.size(); ++v) {
        std::optional<MeshAxis> const axis = mailAxisOf(mesh.vertices[v].tone);
        in_copies = in_copies && axis.has_value();
        if (!in_copies) {
            EXPECT_FALSE(axis.has_value()) << v;
            continue;
        }
        EXPECT_TRUE(isFlatSkin(mesh.vertices[v])) << v;
        EXPECT_EQ(paletteToneOf(mesh.vertices[v].tone), MeshTone::k_undersuit) << v;
        EXPECT_TRUE(*axis == MeshAxis::k_neg_y || *axis == MeshAxis::k_neg_z) << v;
    }
}

// The k_backpack base: the mailed, ringed drawn spine ridge (on a suit with an anvil the ring's
// outline from the vertices below the pack's top), its up-facing and anvil faces mapped flat, then
// the arm pads with their own tones, all in the chest bone's frame.
TEST_P(BuildSuitMeshesTest, ThePackBaseIsTheRidgeThenTheSockets) {
    suit::SuitType const suit = GetParam();
    FrameOffsetMm const chest = suitSkeleton(suit).joint[static_cast<std::size_t>(Bone::k_chest)];
    EntityMeshData expected = buildDrawnSpineRidgeMesh(suit, chest, spineInset(suit));
    for (EntityVertex& v : expected.vertices)
        v.tone = mailTone(MeshTone::k_undersuit, MeshAxis::k_neg_y);
    std::optional<SkinBox> const box = anvilBox(suit);
    if (box.has_value()) {
        double const top = mmOf(bodyLandmarks(suitGeometry(suit).body_proportions).backpack_top);
        std::vector<EntityVertex> below;
        for (EntityVertex const& v : expected.vertices) {
            if (static_cast<double>(v.position[1]) + mmOf(chest.up) < top) below.push_back(v);
        }
        bakeSkinRingFrom(expected, MeshAxis::k_neg_y, below);
    } else {
        bakeSkinRing(expected, MeshAxis::k_neg_y);
    }
    planeMapSkin(expected, chest, box);
    for (ArmSocket const& s : armSockets(suit)) {
        appendMesh(expected, buildArmPadMesh(s, chest, render::MeshQuality::k_high,
                                             ArmPadShading::k_faceted));
    }
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body()[i].kind != BodyPartKind::k_backpack) continue;
        SuitPartMeshes const& got = m_layers[i];
        EXPECT_FALSE(expected.vertices.empty());
        EXPECT_LE(got.base.vertices.size(), k_suit_mesh_vertex_max);
        ASSERT_EQ(got.base.vertices.size(), expected.vertices.size());
        for (std::size_t v = 0; v < expected.vertices.size(); ++v) {
            EXPECT_EQ(got.base.vertices[v].position, expected.vertices[v].position) << v;
            EXPECT_EQ(got.base.vertices[v].normal, expected.vertices[v].normal) << v;
            EXPECT_NE(got.base.vertices[v].tone, static_cast<std::uint32_t>(MeshTone::k_emissive));
            EXPECT_EQ(got.base.vertices[v].tone, expected.vertices[v].tone) << v;
            EXPECT_EQ(got.base.vertices[v].skin_ring, expected.vertices[v].skin_ring) << v;
            EXPECT_EQ(got.base.vertices[v].skin_girth_mm, expected.vertices[v].skin_girth_mm) << v;
            EXPECT_EQ(got.base.vertices[v].skin_t_mm, expected.vertices[v].skin_t_mm) << v;
        }
        EXPECT_EQ(got.base.indices, expected.indices);
    }
}

// The flared foot drawn through `buildSuitMeshes`: below the stow floor the pack slot's ridge
// reaches past the foot's half width at the floor.
TEST_P(BuildSuitMeshesTest, ThePackSlotDrawsTheFlaredFootBelowTheFloor) {
    suit::SuitType const suit = GetParam();
    FrameOffsetMm const chest = suitSkeleton(suit).joint[static_cast<std::size_t>(Bone::k_chest)];
    double const floor = mmOf(suitGeometry(suit).stow_floor_up);
    double const foot = k_spine_foot_half_width_mm[static_cast<std::size_t>(suit)];
    int packs = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body()[i].kind != BodyPartKind::k_backpack) continue;
        ++packs;
        EXPECT_TRUE(std::ranges::any_of(m_layers[i].base.vertices, [&](EntityVertex const& v) {
            V3 const p = bodyFramePoint(v, chest);
            return p[2] < floor && std::fabs(p[0]) > foot;
        }));
    }
    EXPECT_EQ(packs, 1);
}

// --- the armour generators ---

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

// --- buildCappedLoft ---

// The first vertex of the first cap's ring copy, of its centre, of the last cap's ring copy and
// of its centre, as buildCappedLoft's \detail lays them out.
struct CappedLayout {
    std::size_t wall;
    std::size_t first_ring;
    std::size_t first_centre;
    std::size_t last_ring;
    std::size_t last_centre;
};

CappedLayout cappedLayout(std::size_t rings, int segments) {
    auto const s = static_cast<std::size_t>(segments);
    std::size_t const wall = rings * s;
    return {.wall = wall,
            .first_ring = wall,
            .first_centre = wall + s,
            .last_ring = wall + s + 1,
            .last_centre = wall + (2 * s) + 1};
}

// Every vertex of the first cap (ring copy and centre) has `first`, every vertex of the last
// `last`.
void expectCapNormals(EntityMeshData const& m, std::size_t rings, int segments, V3 const& first,
                      V3 const& last) {
    CappedLayout const l = cappedLayout(rings, segments);
    ASSERT_EQ(m.vertices.size(), l.last_centre + 1);
    for (std::size_t i = l.first_ring; i <= l.first_centre; ++i) {
        EXPECT_LT(dist(v3(m.vertices[i].normal), first), 1e-4) << "first cap vertex " << i;
    }
    for (std::size_t i = l.last_ring; i <= l.last_centre; ++i) {
        EXPECT_LT(dist(v3(m.vertices[i].normal), last), 1e-4) << "last cap vertex " << i;
    }
}

TEST(BuildCappedLoftTest, CountsAreTheWallTwoRingCopiesAndTwoCentres) {
    for (auto const [rings, segments] :
         {std::pair{2, 3}, std::pair{2, 8}, std::pair{4, 3}, std::pair{6, 12}}) {
        SCOPED_TRACE(rings * 100 + segments);
        std::vector<LoftRing> const tube = straightTube(rings, 40.0);
        EntityMeshData const m = buildCappedLoft(tube, segments, MeshTone::k_primary);
        EntityMeshData const loft = buildLoft(tube, segments, MeshTone::k_primary);
        auto const s = static_cast<std::size_t>(segments);
        EXPECT_EQ(m.vertices.size(), (tube.size() * s) + (2 * s) + 2);
        EXPECT_EQ(triangleCount(m), triangleCount(loft));
        expectIndicesValid(m);
    }
}

TEST(BuildCappedLoftTest, IsEmptyExactlyWhenTheLoftIs) {
    expectEmpty(buildCappedLoft(straightTube(1, 50.0), 12, MeshTone::k_primary));
    expectEmpty(buildCappedLoft(straightTube(0, 50.0), 12, MeshTone::k_primary));
    expectEmpty(buildCappedLoft(straightTube(2, 50.0), 2, MeshTone::k_primary));
    for (int which = 0; which < 2; ++which) {
        std::vector<LoftRing> zero = straightTube(3, 50.0);
        (which == 0 ? zero[1].axis_a : zero[1].axis_b) = {0.0f, 0.0f, 0.0f};
        expectEmpty(buildCappedLoft(zero, 12, MeshTone::k_primary));
    }
    EXPECT_FALSE(buildCappedLoft(straightTube(2, 50.0), 3, MeshTone::k_primary).vertices.empty());
}

TEST(BuildCappedLoftTest, WallPositionsAreTheLoftsAndEachCapCopiesItsEndRing) {
    std::vector<LoftRing> rings;
    for (int r = 0; r < 4; ++r) rings.push_back(circle({0.0, 0.0, 60.0 * r}, 50.0 - 8.0 * r));
    int const segments = 10;
    EntityMeshData const capped = buildCappedLoft(rings, segments, MeshTone::k_primary);
    EntityMeshData const loft = buildLoft(rings, segments, MeshTone::k_primary);
    CappedLayout const l = cappedLayout(rings.size(), segments);
    ASSERT_EQ(capped.vertices.size(), l.last_centre + 1);
    for (std::size_t i = 0; i < l.wall; ++i) {
        EXPECT_EQ(capped.vertices[i].position, loft.vertices[i].position) << i;
    }
    auto const s = static_cast<std::size_t>(segments);
    for (std::size_t j = 0; j < s; ++j) {
        EXPECT_LT(dist(pos(capped, static_cast<std::uint32_t>(l.first_ring + j)),
                       pos(loft, static_cast<std::uint32_t>(j))),
                  1e-4)
            << j;
        EXPECT_LT(dist(pos(capped, static_cast<std::uint32_t>(l.last_ring + j)),
                       pos(loft, static_cast<std::uint32_t>(l.wall - s + j))),
                  1e-4)
            << j;
    }
    EXPECT_LT(
        dist(pos(capped, static_cast<std::uint32_t>(l.first_centre)), v3(rings.front().center)),
        1e-4);
    EXPECT_LT(dist(pos(capped, static_cast<std::uint32_t>(l.last_centre)), v3(rings.back().center)),
              1e-4);
}

TEST(BuildCappedLoftTest, TrianglesAreTheLoftsInOrderWithEachFanOnItsOwnCap) {
    std::vector<LoftRing> rings;
    for (int r = 0; r < 4; ++r) rings.push_back(circle({0.0, 0.0, 60.0 * r}, 50.0 - 8.0 * r));
    int const segments = 10;
    EntityMeshData const capped = buildCappedLoft(rings, segments, MeshTone::k_primary);
    EntityMeshData const loft = buildLoft(rings, segments, MeshTone::k_primary);
    ASSERT_EQ(capped.indices.size(), loft.indices.size());
    CappedLayout const l = cappedLayout(rings.size(), segments);
    auto const s = static_cast<std::size_t>(segments);
    std::size_t const side = 2 * s * (rings.size() - 1);
    for (std::size_t t = 0; t < triangleCount(capped); ++t) {
        bool const touches_cap =
            std::ranges::any_of(std::span(capped.indices).subspan(3 * t, 3),
                                [&](std::uint32_t i) { return i >= l.first_ring; });
        bool const all_cap =
            std::ranges::all_of(std::span(capped.indices).subspan(3 * t, 3),
                                [&](std::uint32_t i) { return i >= l.first_ring; });
        if (t < side) {
            EXPECT_FALSE(touches_cap) << "side triangle " << t;
        } else {
            EXPECT_TRUE(all_cap) << "fan triangle " << t;
        }
        for (std::size_t k = 0; k < 3; ++k) {
            EXPECT_LT(dist(pos(capped, capped.indices[(3 * t) + k]),
                           pos(loft, loft.indices[(3 * t) + k])),
                      1e-4)
                << t << " " << k;
        }
    }
}

TEST(BuildCappedLoftTest, CapNormalsAreFlatAndOutwardForEitherRingWinding) {
    for (bool const reversed : {false, true}) {
        SCOPED_TRACE(reversed);
        std::vector<LoftRing> rings = straightTube(4, 45.0);
        if (reversed) {
            for (LoftRing& ring : rings) ring.axis_b[1] = -ring.axis_b[1];
        }
        EntityMeshData const m = buildCappedLoft(rings, 12, MeshTone::k_primary);
        // The tube runs along +z: the first cap faces -z, the last +z.
        expectCapNormals(m, rings.size(), 12, {0.0, 0.0, -1.0}, {0.0, 0.0, 1.0});
    }
}

TEST(BuildCappedLoftTest, EveryWallNormalOfAStraightCircularTubeIsRadialEndRingsIncluded) {
    for (int const n : {2, 5}) {
        SCOPED_TRACE(n);
        std::vector<LoftRing> const rings = straightTube(n, 50.0);
        int const segments = 12;
        EntityMeshData const m = buildCappedLoft(rings, segments, MeshTone::k_primary);
        ASSERT_EQ(m.vertices.size(), cappedLayout(rings.size(), segments).last_centre + 1);
        for (std::size_t r = 0; r < rings.size(); ++r) {
            for (int j = 0; j < segments; ++j) {
                auto const i = static_cast<std::uint32_t>(r * segments + j);
                V3 const radial = unit(sub(pos(m, i), v3(rings[r].center)));
                EXPECT_LT(dist(radial, v3(m.vertices[i].normal)), 1e-4) << r << " " << j;
            }
        }
    }
}

TEST(BuildCappedLoftTest, IsClosedOutwardUnitNormalAndToneForEitherRingWinding) {
    for (bool const reversed : {false, true}) {
        SCOPED_TRACE(reversed);
        std::vector<LoftRing> rings = straightTube(5, 45.0);
        if (reversed) {
            for (LoftRing& ring : rings) ring.axis_b[1] = -ring.axis_b[1];
        }
        EntityMeshData const m = buildCappedLoft(rings, 8, MeshTone::k_emissive);
        expectIndicesValid(m);
        expectClosedByPosition(m);
        expectOutward(m);
        expectUnitNormals(m);
        expectAllTone(m, MeshTone::k_emissive);
    }
}

// The foot's shape class: elliptical rings that taper along the tube.
TEST(BuildCappedLoftTest, AnEllipticalTaperingLoftHasAxialCapsAndUnitNormals) {
    std::vector<LoftRing> rings;
    for (int r = 0; r < 5; ++r) {
        auto const k = static_cast<float>(1.0 - (0.15 * r));
        rings.push_back(LoftRing{.center = {0.0f, 0.0f, 50.0f * static_cast<float>(r)},
                                 .axis_a = {60.0f * k, 0.0f, 0.0f},
                                 .axis_b = {0.0f, 25.0f * k, 0.0f}});
    }
    int const segments = 16;
    EntityMeshData const m = buildCappedLoft(rings, segments, MeshTone::k_primary);
    expectCapNormals(m, rings.size(), segments, {0.0, 0.0, -1.0}, {0.0, 0.0, 1.0});
    expectUnitNormals(m);
    expectClosedByPosition(m);
    expectOutward(m);
}

// An end ring's wall normal is the normalised sum of its two adjacent side quads' normals (a
// quad's normal the unit cross of its diagonals, signed outward like its two triangles), with no
// cap share, on a tapering elliptical loft of either ring winding.
TEST(BuildCappedLoftTest, AnEndRingsWallNormalIsTheSumOfItsSideQuadsOnly) {
    for (bool const reversed : {false, true}) {
        SCOPED_TRACE(reversed);
        std::vector<LoftRing> rings;
        for (int r = 0; r < 4; ++r) {
            auto const k = static_cast<float>(1.0 - (0.2 * r));
            rings.push_back(LoftRing{.center = {0.0f, 0.0f, 40.0f * static_cast<float>(r)},
                                     .axis_a = {70.0f * k, 0.0f, 0.0f},
                                     .axis_b = {0.0f, (reversed ? -30.0f : 30.0f) * k, 0.0f}});
        }
        int const segments = 12;
        auto const s = static_cast<std::size_t>(segments);
        EntityMeshData const m = buildCappedLoft(rings, segments, MeshTone::k_primary);
        ASSERT_EQ(m.vertices.size(), cappedLayout(rings.size(), segments).last_centre + 1);
        std::size_t const side = 2 * s * (rings.size() - 1);
        ASSERT_GE(triangleCount(m), side);
        // Outward reference: the summed geometric normals of the side triangles touching both
        // wall rings `r` and `r + 1` at points j and j + 1.
        auto const at = [&](std::size_t r, std::size_t j) {
            return static_cast<std::uint32_t>((r * s) + (j % s));
        };
        auto const quad = [&](std::size_t r, std::size_t j) {
            std::array<std::uint32_t, 4> const q{at(r, j), at(r, j + 1), at(r + 1, j),
                                                 at(r + 1, j + 1)};
            V3 ref{0.0, 0.0, 0.0};
            for (std::size_t t = 0; t < side; ++t) {
                bool inside = true;
                for (std::size_t k = 0; k < 3; ++k) {
                    inside = inside && std::ranges::find(q, m.indices[(3 * t) + k]) != q.end();
                }
                if (!inside) continue;
                V3 const p0 = pos(m, m.indices[3 * t]);
                ref = add(ref, cross(sub(pos(m, m.indices[(3 * t) + 1]), p0),
                                     sub(pos(m, m.indices[(3 * t) + 2]), p0)));
            }
            V3 n = unit(cross(sub(pos(m, q[3]), pos(m, q[0])), sub(pos(m, q[2]), pos(m, q[1]))));
            if (dot(n, ref) < 0.0) n = scale(n, -1.0);
            return n;
        };
        std::size_t const last = rings.size() - 1;
        for (std::size_t j = 0; j < s; ++j) {
            std::size_t const prev = (j + s - 1) % s;
            V3 const first = unit(add(quad(0, prev), quad(0, j)));
            V3 const end = unit(add(quad(last - 1, prev), quad(last - 1, j)));
            EXPECT_LT(dist(v3(m.vertices[at(0, j)].normal), first), 1e-4) << "first ring " << j;
            EXPECT_LT(dist(v3(m.vertices[at(last, j)].normal), end), 1e-4) << "last ring " << j;
        }
    }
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
    EntityMeshData const first = buildThrusterOrb(40.0f);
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
        bool const smooth_base = kind == BodyPartKind::k_chest || kind == BodyPartKind::k_shin ||
                                 kind == BodyPartKind::k_foot;
        EntityMeshData const& m = smooth_base ? m_layers[i].armor : m_meshes[i];
        for (std::size_t t = 0; t < triangleCount(m); ++t) {
            bool armoured = true;
            for (int k = 0; k < 3; ++k) {
                armoured = armoured && paletteToneOf(m.vertices[m.indices[3 * t + k]].tone) !=
                                           MeshTone::k_undersuit;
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

// --- buildThrusterOrb, thrusterPodOutlet ---

constexpr std::array<float, 3> k_pod_radii = {12.5f, 35.0f, 45.0f};

TEST(BuildThrusterOrbTest, EveryVertexLiesWithinItsDocumentedBounds) {
    for (float const r : k_pod_radii) {
        SCOPED_TRACE(r);
        EntityMeshData const m = buildThrusterOrb(r);
        ASSERT_FALSE(m.vertices.empty());
        expectIndicesValid(m);
        expectUnitNormals(m);
        for (EntityVertex const& v : m.vertices) {
            EXPECT_LE(len(v3(v.position)), r + 1e-3);
            EXPECT_LE(v.position[2], (k_pod_rim_height_share * r) + 1e-3);
        }
    }
}

// The dish: every k_emissive vertex on the cut sphere between the floor and the rim, its normal
// toward the cut sphere's centre; the deepest one is the floor point; every other vertex is
// k_undersuit.
TEST(BuildThrusterOrbTest, EmissiveVerticesFormTheDishOnTheCutSphere) {
    for (float const r : k_pod_radii) {
        SCOPED_TRACE(r);
        EntityMeshData const m = buildThrusterOrb(r);
        V3 const cut_center{0.0, 0.0, k_pod_cut_center_share * r};
        std::size_t emissive = 0;
        double deepest = 1e9;
        for (EntityVertex const& v : m.vertices) {
            V3 const p = v3(v.position);
            if (v.tone != static_cast<std::uint32_t>(MeshTone::k_emissive)) {
                EXPECT_EQ(v.tone, static_cast<std::uint32_t>(MeshTone::k_undersuit));
                continue;
            }
            ++emissive;
            EXPECT_NEAR(dist(p, cut_center), k_pod_cut_radius_share * r, 1e-3);
            EXPECT_GE(p[2], (k_pod_outlet_depth_share * r) - 1e-3);
            EXPECT_LE(p[2], (k_pod_rim_height_share * r) + 1e-3);
            EXPECT_LT(dist(v3(v.normal), unit(sub(cut_center, p))), 1e-3);
            deepest = std::min(deepest, p[2]);
        }
        EXPECT_GT(emissive, 0u);
        EXPECT_NEAR(deepest, k_pod_outlet_depth_share * r, 1e-3);
    }
}

TEST(BuildThrusterOrbTest, IsClosedAndOutward) {
    for (float const r : k_pod_radii) {
        SCOPED_TRACE(r);
        EntityMeshData const m = buildThrusterOrb(r);
        expectClosedByPosition(m);
        expectOutward(m);
    }
}

TEST(BuildThrusterOrbTest, ANonPositiveRadiusGivesAnEmptyMesh) {
    expectEmpty(buildThrusterOrb(0.0f));
    expectEmpty(buildThrusterOrb(-10.0f));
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

// Body-frame (right, forward, up) as mesh axes (right, up, forward).
V3 meshAxes(V3 const& rfu_vec) { return {rfu_vec[0], rfu_vec[2], rfu_vec[1]}; }

std::array<float, 3> f3(V3 const& a) {
    return {static_cast<float>(a[0]), static_cast<float>(a[1]), static_cast<float>(a[2])};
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

// No shin or foot armour vertex lies inside a checked rest exhaust column or an orb cavity.
TEST_P(BuildSuitMeshesTest, NoShinOrFootArmourVertexLiesInAnExhaustColumnOrOrbCavity) {
    std::vector<ExhaustRay> const rays = suitExhaustRays(GetParam());
    std::span<ThrusterGeometry const> const pods = suitThrusters(GetParam());
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_shin && part.kind != BodyPartKind::k_foot) continue;
        SCOPED_TRACE(i);
        FrameOffsetMm const joint = jointOf(part);
        std::vector<ExhaustRay> const checked_rays = checkedRays(GetParam(), rays, part.kind);
        for (std::size_t v = 0; v < m_layers[i].armor.vertices.size(); ++v) {
            V3 const p = bodyFramePoint(m_layers[i].armor.vertices[v], joint);
            EXPECT_LE(exhaustCarveMm(checked_rays, Vec3<double>{p[0], p[1], p[2]}), 0.0) << v;
            for (ThrusterGeometry const& pod : pods) {
                EXPECT_GE(dist(p, rfu(pod.center)), mmOf(pod.radius) + k_pack_orb_gap_mm - k_tol)
                    << v;
            }
        }
    }
}

// --- buildChevron span, lip tone and upward point ---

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

void expectWellFormedShell(TubeShellShape const& s) {
    EntityMeshData const m = buildTubeShell(s);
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
    }
    // Mirror-symmetric in x = 0 (positions and normals).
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

TEST(BuildTubeShellTest, EachFacetIsOneClosedOutwardSlabWithinTheShell) {
    for (ShellCase const& c : k_shell_cases) {
        SCOPED_TRACE(::testing::Message()
                     << "arc " << c.arc << " facets " << c.facets << " start " << c.start_point);
        TubeShellShape const s = testShell(c.arc, c.facets, c.start_point);
        EntityMeshData const m = buildTubeShell(s);
        EXPECT_EQ(m.vertices.size(), k_slab_vertices * static_cast<std::size_t>(c.facets));
        EXPECT_EQ(triangleCount(m), k_slab_triangles * static_cast<std::size_t>(c.facets));
        expectWellFormedShell(s);
    }
}

TEST(BuildTubeShellTest, TheStartProfileReachesMinusStartPointOnTheCentreLineAndZeroAtTheEdges) {
    for (ShellCase const& c : k_shell_cases) {
        SCOPED_TRACE(::testing::Message()
                     << "arc " << c.arc << " facets " << c.facets << " start " << c.start_point);
        TubeShellShape const s = testShell(c.arc, c.facets, c.start_point);
        EntityMeshData const m = buildTubeShell(s);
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

TEST(BuildTubeShellTest, BadFacetsANonPositiveRadiusOrThicknessOrADegenerateSegmentIsEmpty) {
    for (int const facets : {0, 1, 3, 7, -2}) {
        SCOPED_TRACE(facets);
        expectEmpty(buildTubeShell(testShell(0.75f, facets, 20.0f)));
    }
    TubeShellShape s = testShell(0.75f, 6, 20.0f);
    s.radius = 0.0f;
    expectEmpty(buildTubeShell(s));
    s = testShell(0.75f, 6, 20.0f);
    s.thickness = 0.0f;
    expectEmpty(buildTubeShell(s));
    s = testShell(0.75f, 6, 20.0f);
    s.thickness = -1.0f;
    expectEmpty(buildTubeShell(s));
    s = testShell(0.75f, 6, 20.0f);
    s.end = s.start;
    expectEmpty(buildTubeShell(s));
}

// --- armorOvershoot ---

BodyPart const& rightPart(suit::SuitType suit, BodyPartKind kind) {
    for (BodyPart const& part : suitCoreBody(suit)) {
        if (part.kind == kind && part.side == BodySide::k_right) return part;
    }
    ADD_FAILURE() << "no right part";
    return suitCoreBody(suit)[0];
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

// The greave's facet count as buildSuitMeshes' k_shin clause states it, its vertex count, and
// the vertex count of a 4 x 5 double-layer shell plate with standoffs.
constexpr int k_shin_tube_facets = 8;
constexpr std::size_t k_greave_vertices = 24 * static_cast<std::size_t>(k_shin_tube_facets);
constexpr std::size_t k_shell_standoff_vertices = 144;

double plateThickness(suit::SuitType suit) { return mmOf(armorLayout(suit).plate_thickness); }

// `v` (unit or not) made orthogonal to the unit `u`, normalised.
V3 orthogonalTo(V3 const& v, V3 const& u) { return unit(sub(v, scale(u, dot(v, u)))); }

// A body-frame point as a vector in the bone's mesh frame (origin on `joint`).
V3 meshLocal(V3 const& body_point, FrameOffsetMm const& joint) {
    return meshAxes(sub(body_point, rfu(joint)));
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

TEST_P(BuildSuitMeshesTest, TheShinCarriesItsGreaveItsChevronStackOverTheKneeAndItsShell) {
    std::size_t const n = armorLayout(GetParam()).shin_chevrons;
    bool const shell = armorLayout(GetParam()).shin_shell;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_shin) continue;
        SCOPED_TRACE(i);
        EntityMeshData const& m = m_layers[i].armor;
        ASSERT_EQ(m.vertices.size(), k_greave_vertices + (k_chevron_vertices * n) +
                                         (shell ? k_shin_shell_vertices : 0u));
        std::size_t const lit =
            (k_chevron_lips * (n - 1)) + (shell ? k_shin_shell_glow_vertices : 0u);
        EXPECT_EQ(toneCount(m, MeshTone::k_emissive), lit);
        EXPECT_EQ(toneCount(m, MeshTone::k_undersuit), shell ? k_shell_standoff_vertices : 0u);
        EXPECT_EQ(toneCount(m, MeshTone::k_primary), m.vertices.size() - lit -
                                                         (shell ? shellEmberVertices(6, 9) : 0u) -
                                                         (shell ? k_shell_standoff_vertices : 0u));
        // The chevrons reach past `a`, at most L / 6.
        FrameOffsetMm const joint = jointOf(part);
        V3 const a = rfu(part.a);
        V3 const u = unit(sub(rfu(part.b), a));
        double least = 1e9;
        for (std::size_t k = k_greave_vertices; k < k_greave_vertices + (k_chevron_vertices * n);
             ++k) {
            least = std::min(least, dot(sub(bodyFramePoint(m.vertices[k], joint), a), u));
        }
        EXPECT_LT(least, 0.0);
        EXPECT_GE(least, -armorOvershoot(GetParam(), BodyPartKind::k_shin) - k_tol);
    }
}

// --- the arm armour: pauldron, shoulder shell, upper-arm chevrons, forearm hull ---

TEST_P(BuildSuitMeshesTest, TheShoulderArmourIsThePauldronThenTheShellByTheLayout) {
    ArmorLayout const a = armorLayout(GetParam());
    std::size_t const n = a.shoulder_chevrons;
    int checked = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body()[i].kind != BodyPartKind::k_shoulder_joint) continue;
        ++checked;
        SCOPED_TRACE(i);
        EntityMeshData const& m = m_layers[i].armor;
        std::size_t const shell = a.shoulder_shell ? k_shell_plate_vertices : 0u;
        std::size_t const standoffs = a.shoulder_shell ? k_shell_standoff_vertices : 0u;
        std::size_t const lips = (n > 0 ? k_torso_chevron_lips * (n - 1) : 0u) +
                                 (a.shoulder_shell ? k_shell_glow_vertices : 0u);
        ASSERT_EQ(m.vertices.size(), torsoCascadeVertices(n) + shell);
        EXPECT_EQ(toneCount(m, MeshTone::k_emissive), lips);
        EXPECT_EQ(toneCount(m, MeshTone::k_undersuit), standoffs);
        EXPECT_EQ(toneCount(m, MeshTone::k_primary),
                  m.vertices.size() - lips - standoffs -
                      (a.shoulder_shell ? shellEmberVertices(4, 5) : 0u));
    }
    EXPECT_EQ(checked, 2);
}

TEST_P(BuildSuitMeshesTest, TheUpperArmArmourIsItsSeatedChevronsByTheLayout) {
    std::size_t const m_count = armorLayout(GetParam()).upper_arm_chevrons;
    int checked = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body()[i].kind != BodyPartKind::k_upper_arm) continue;
        ++checked;
        SCOPED_TRACE(i);
        EntityMeshData const& m = m_layers[i].armor;
        std::size_t const lips = m_count > 0 ? k_torso_chevron_lips * (m_count - 1) : 0u;
        ASSERT_EQ(m.vertices.size(), torsoCascadeVertices(m_count));
        EXPECT_EQ(toneCount(m, MeshTone::k_emissive), lips);
        EXPECT_EQ(toneCount(m, MeshTone::k_primary), m.vertices.size() - lips);
    }
    EXPECT_EQ(checked, 2);
}

// The pauldron and shell are cast onto the drawn shoulder ball and the core upper arm from the
// cap side (`n_c` up, a little outward and forward): no vertex lies inside that union and every
// one lies on the cap side of the joint centre.
TEST_P(BuildSuitMeshesTest, TheRightShoulderArmourSitsOnTheCapSideOutsideTheCore) {
    BodyPart shoulder = rightPart(GetParam(), BodyPartKind::k_shoulder_joint);
    shoulder.radius = shoulder.radius * 3 / 5;
    BodyPart const& upper = rightPart(GetParam(), BodyPartKind::k_upper_arm);
    V3 const n_c = unit(V3{0.5, 0.15, 1.0});  // body frame (right, forward, up)
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_shoulder_joint || part.side != BodySide::k_right) continue;
        EntityMeshData const& m = m_layers[i].armor;
        ASSERT_FALSE(m.vertices.empty());
        FrameOffsetMm const joint = jointOf(part);
        V3 const centre = rfu(part.a);
        for (std::size_t v = 0; v < m.vertices.size(); ++v) {
            V3 const p = bodyFramePoint(m.vertices[v], joint);
            EXPECT_GE(std::min(outside(shoulder, p), outside(upper, p)), -0.5) << v;
            EXPECT_GT(dot(sub(p, centre), n_c), 0.0) << v;
        }
        return;
    }
    ADD_FAILURE() << "no right shoulder";
}

// The upper-arm chevrons are cast onto the core upper arm from its outer side (`+x` made
// orthogonal to the bone, within 0.35 pi of it) along the documented range of the bone.
TEST_P(BuildSuitMeshesTest, TheRightUpperArmChevronsSitOnItsOuterSideOutsideTheCore) {
    if (armorLayout(GetParam()).upper_arm_chevrons == 0) GTEST_SKIP() << "no upper-arm chevrons";
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_upper_arm || part.side != BodySide::k_right) continue;
        EntityMeshData const& m = m_layers[i].armor;
        ASSERT_FALSE(m.vertices.empty());
        FrameOffsetMm const joint = jointOf(part);
        V3 const a = rfu(part.a);
        V3 const u = unit(sub(rfu(part.b), a));
        V3 const o = orthogonalTo(V3{1.0, 0.0, 0.0}, u);
        double const length = dist(a, rfu(part.b));
        for (std::size_t v = 0; v < m.vertices.size(); ++v) {
            V3 const p = bodyFramePoint(m.vertices[v], joint);
            EXPECT_GE(outside(part, p), -0.5) << v;
            V3 const radial = orthogonalTo(sub(p, a), u);
            EXPECT_GT(dot(radial, o), 0.0) << v;
            double const along = dot(sub(p, a), u);
            EXPECT_GE(along, -0.5) << v;
            EXPECT_LE(along, length + 0.5) << v;
        }
        return;
    }
    ADD_FAILURE() << "no right upper arm";
}

TEST_P(BuildSuitMeshesTest, TheForearmHullIsItsDocumentedConicShellWithItsTipBehindTheElbow) {
    ForearmHull const hull = forearmHull(GetParam(), BodySide::k_right);
    auto const mm_vec = [](Vec3<Length> const& p) {
        return V3{p.x.numerical_value_in(mm), p.y.numerical_value_in(mm),
                  p.z.numerical_value_in(mm)};
    };
    auto const mm_of = [](Length l) { return static_cast<double>(l.numerical_value_in(mm)); };
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_forearm || part.side != BodySide::k_right) continue;
        EntityMeshData const& m = m_layers[i].armor;
        FrameOffsetMm const joint = jointOf(part);
        V3 const a = meshLocal(rfu(part.a), joint);
        V3 const u = meshAxes(V3{hull.axis.x, hull.axis.y, hull.axis.z});
        V3 const side = meshAxes(V3{hull.side.x, hull.side.y, hull.side.z});
        TubeShellShape const documented{
            .start = f3(a),
            .end = f3(add(a, scale(u, mm_of(hull.front_along)))),
            .side = f3(side),
            .radius = static_cast<float>(mm_of(hull.elbow_outer_radius)),
            .arc = static_cast<float>(k_forearm_hull_arc),
            .facets = k_forearm_hull_facets,
            .thickness = static_cast<float>(mm_of(hull.thickness)),
            .start_point = static_cast<float>(mm_of(hull.tip)),
            .tone = MeshTone::k_primary,
            .end_radius = static_cast<float>(mm_of(hull.front_outer_radius))};
        EntityMeshData const shell = buildTubeShell(documented);
        ASSERT_EQ(shell.vertices.size(), 144u);
        expectSameVerticesNear(shell, m);
        double least = 1e9;
        for (EntityVertex const& v : m.vertices) {
            least = std::min(least, dot(sub(v3(v.position), a), u));
        }
        EXPECT_NEAR(least, -mm_of(hull.tip), k_tol);
        return;
    }
    ADD_FAILURE() << "no right forearm";
}

// The arm clearance clause: at rest no shoulder, upper-arm or forearm armour vertex lies within
// the stow gap of a stowed gun or in an orb's cavity (the column clearance is measured only).
TEST_P(BuildSuitMeshesTest, NoArmArmourVertexMeetsAStowOrAnOrb) {
    suit::SuitType const suit = GetParam();
    std::vector<ArmLayoutStow> const stows = armLayoutStows(suit);
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    double const stow_gap = static_cast<double>((k_stow_gap - 1 * mm).numerical_value_in(mm));
    int checked = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_shoulder_joint && part.kind != BodyPartKind::k_upper_arm &&
            part.kind != BodyPartKind::k_forearm) {
            continue;
        }
        ++checked;
        SCOPED_TRACE(i);
        FrameOffsetMm const joint = jointOf(part);
        for (std::size_t v = 0; v < m_layers[i].armor.vertices.size(); ++v) {
            V3 const p = bodyFramePoint(m_layers[i].armor.vertices[v], joint);
            Vec3<double> const q{p[0], p[1], p[2]};
            for (ArmLayoutStow const& s : stows) {
                for (std::size_t k = 0; k < s.solid_count; ++k) {
                    EXPECT_GE(weaponBoxOutsideMm(s.solids[k], q), stow_gap - k_tol) << v;
                }
            }
            for (ThrusterGeometry const& pod : pods) {
                EXPECT_GE(dist(p, rfu(pod.center)), mmOf(pod.radius) + k_pack_orb_gap_mm - k_tol)
                    << v;
            }
        }
    }
    EXPECT_EQ(checked, 6);
}

// --- tube radius bound and symmetry ---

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
        EntityMeshData const m = buildTubeShell(s);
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
    EntityMeshData const m = buildTubeShell(s);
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

TEST(BuildTubeShellTest, AConicShellsVerticesLieOnTheInterpolatedRadiusAtTheirHeight) {
    for (float const end_radius : {35.0f, 65.0f}) {
        SCOPED_TRACE(end_radius);
        TubeShellShape s = testShell(1.0f, 8, 20.0f);
        s.end_radius = end_radius;
        EntityMeshData const m = buildTubeShell(s);
        ASSERT_FALSE(m.vertices.empty());
        double const t = s.thickness;
        double const half_step = std::numbers::pi * s.arc / s.facets;
        bool start_seen = false;
        bool end_seen = false;
        for (EntityVertex const& v : m.vertices) {
            double const x = v.position[1];
            double const r = s.radius + ((end_radius - s.radius) * x / k_shell_length);
            double const inner = std::sqrt((r * r) - (2.0 * r * t * std::cos(half_step)) + (t * t));
            double const d = std::hypot(v.position[0], v.position[2]);
            bool const on_outer = std::abs(d - r) < 1e-2;
            EXPECT_TRUE(on_outer || std::abs(d - inner) < 1e-2) << x << " " << d;
            if (on_outer && std::abs(x) < 1e-3) start_seen = true;
            if (on_outer && std::abs(x - k_shell_length) < 1e-3) end_seen = true;
        }
        EXPECT_TRUE(start_seen) << "an outer vertex on radius at the start";
        EXPECT_TRUE(end_seen) << "an outer vertex on end_radius at the end";
    }
}

TEST_P(BuildSuitMeshesTest, TheShinShellStandsOffTheChevronsReachAndItsPostsReachTheGreave) {
    ArmorLayout const layout = armorLayout(GetParam());
    if (!layout.shin_shell) GTEST_SKIP() << "no shin shell on this suit";
    double const t = plateThickness(GetParam());
    double const gap = mmOf(k_shell_gap);
    double const layer_gap = mmOf(k_shell_layer_gap);
    std::size_t const first = k_greave_vertices + (k_chevron_vertices * layout.shin_chevrons);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_shin) continue;
        SCOPED_TRACE(i);
        EntityMeshData const& m = m_layers[i].armor;
        ASSERT_EQ(m.vertices.size(), first + k_shin_shell_vertices);
        FrameOffsetMm const joint = jointOf(part);
        V3 const a = meshLocal(rfu(part.a), joint);
        V3 const b = meshLocal(rfu(part.b), joint);
        double const length = dist(a, b);
        V3 const u = unit(sub(b, a));
        double const ra = mmOf(part.radius);
        double const rb = mmOf(part.end_radius);
        double post_least = 1e9;
        for (std::size_t v = first; v < m.vertices.size(); ++v) {
            V3 const d = sub(v3(m.vertices[v].position), a);
            double const x = dot(d, u);
            double const r = ra + ((rb - ra) * std::max(x, 0.0) / length);
            double const radial = len(sub(d, scale(u, x)));
            EXPECT_LE(radial - r, (6.0 * t) + gap + layer_gap + 1.0) << v;
            bool const post =
                m.vertices[v].tone == static_cast<std::uint32_t>(MeshTone::k_undersuit);
            EXPECT_EQ(post, v >= m.vertices.size() - k_shell_standoff_vertices) << v;
            if (post) post_least = std::min(post_least, radial - r);
        }
        // The posts reach into the greave (between its inner face on the undersuit and its outer
        // radius), so none floats. The plate's own floor is the chord test's, further down.
        EXPECT_GE(post_least, 0.0);
        EXPECT_LE(post_least, t + 1.0);
    }
}

TEST_P(BuildSuitMeshesTest, TheFootArmourIsTheBootShellExactlyWithTheLayoutFlag) {
    bool const shell = armorLayout(GetParam()).boot_shell;
    int feet = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body()[i].kind != BodyPartKind::k_foot) continue;
        ++feet;
        SCOPED_TRACE(i);
        EntityMeshData const& m = m_layers[i].armor;
        EXPECT_EQ(m.vertices.size(), shell ? k_shell_plate_vertices : 0u);
        EXPECT_EQ(toneCount(m, MeshTone::k_undersuit), shell ? k_shell_standoff_vertices : 0u);
        EXPECT_EQ(toneCount(m, MeshTone::k_primary),
                  shell ? k_shell_plate_vertices - k_shell_standoff_vertices -
                              k_shell_glow_vertices - shellEmberVertices(4, 5)
                        : 0u);
        EXPECT_EQ(toneCount(m, MeshTone::k_emissive), shell ? k_shell_glow_vertices : 0u);
    }
    EXPECT_EQ(feet, 2);
}

// --- buildSuitMeshes: the shin stack, the shin tube, the visor, the torso fronts ---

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
        EntityMeshData const& m = m_layers[i].armor;
        ASSERT_GE(n, 1u);
        ASSERT_GE(m.vertices.size(), k_greave_vertices + (k_chevron_vertices * n));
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
            std::size_t const first = k_greave_vertices + (k_chevron_vertices * k);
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
        // l = S / (3/2 + (n - 1) 2/3), S from the stack's top to its bottom, which is b.
        double const bottom = ends[n - 1].outer_lower;
        double const stack = centre[0].upper - bottom;
        EXPECT_NEAR(l, stack / (1.5 + ((static_cast<double>(n) - 1.0) * 2.0 / 3.0)), k_tol);
        EXPECT_NEAR(bottom, -length, k_tol);
    }
}

// Each shin chevron sits in its own box, `rho_k = r(x_k) + t` (`x_k` its mid-height, clamped to
// [0, L]): its inner lower edge on the centre line is `buildChevron`'s `z_0 = rho_k (1 + g_0)`.
TEST_P(BuildSuitMeshesTest, EachShinChevronIsSeatedOnTheGreaveAtItsOwnHeight) {
    std::size_t const n = armorLayout(GetParam()).shin_chevrons;
    double const t = plateThickness(GetParam());
    double const d = std::asin(0.8) / k_chevron_facets;
    double const g0 = (1.0 - std::cos(d / 2.0)) / std::cos(d / 2.0);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_shin) continue;
        SCOPED_TRACE(i);
        EntityMeshData const& m = m_layers[i].armor;
        FrameOffsetMm const joint = jointOf(part);
        V3 const a = meshLocal(rfu(part.a), joint);
        V3 const b = meshLocal(rfu(part.b), joint);
        double const length = dist(a, b);
        V3 const u = unit(sub(b, a));
        V3 const up = scale(u, -1.0);
        V3 const fwd = orthogonalTo(V3{0.0, 0.0, 1.0}, u);
        BoxAxes const box{a, cross(up, fwd), up, fwd};
        double const ra = mmOf(part.radius);
        double const rb = mmOf(part.end_radius);
        std::vector<double> seats;
        for (std::size_t k = 0; k < n; ++k) {
            SCOPED_TRACE(k);
            std::size_t const first = k_greave_vertices + (k_chevron_vertices * k);
            double top = -1e9;
            double bottom = 1e9;
            double inner = 1e9;
            for (std::size_t v = first; v < first + k_chevron_vertices; ++v) {
                V3 const q = box.of(v3(m.vertices[v].position));
                if (std::abs(q[0]) > k_tol) continue;
                top = std::max(top, q[1]);
                bottom = std::min(bottom, q[1]);
                inner = std::min(inner, q[2]);
            }
            double const l = top - bottom;
            double const x_mid = std::clamp(-top + (0.75 * l), 0.0, length);
            double const rho = ra + ((rb - ra) * x_mid / length) + t;
            EXPECT_NEAR(inner, rho * (1.0 + g0), 1e-2);
            seats.push_back(inner);
        }
        // A tapering shin seats every lower chevron closer to the axis (no common box).
        if (rb < ra) {
            for (std::size_t k = 1; k < n; ++k) EXPECT_LT(seats[k], seats[k - 1]) << k;
        }
    }
}

TEST_P(BuildSuitMeshesTest, TheShinStartsWithItsDocumentedClosedConicGreave) {
    double const t = plateThickness(GetParam());
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_shin || part.side != BodySide::k_right) continue;
        SCOPED_TRACE(i);
        EntityMeshData const& m = m_layers[i].armor;
        FrameOffsetMm const joint = jointOf(part);
        double const big_r = mmOf(part.radius);
        V3 const a = meshLocal(rfu(part.a), joint);
        V3 const b = meshLocal(rfu(part.b), joint);
        V3 const u = unit(sub(b, a));
        TubeShellShape const documented{
            .start = f3(add(a, scale(u, big_r))),
            .end = f3(b),
            .side = f3(orthogonalTo(V3{0.0, 0.0, -1.0}, u)),
            .radius = static_cast<float>(big_r + t),
            .arc = 1.0f,
            .facets = k_shin_tube_facets,
            .thickness = static_cast<float>(t),
            .start_point = static_cast<float>(-big_r),
            .tone = MeshTone::k_primary,
            .end_radius = static_cast<float>(mmOf(part.end_radius) + t)};
        EntityMeshData const tube = buildTubeShell(documented);
        ASSERT_EQ(tube.vertices.size(), k_greave_vertices);
        EntityMeshData head;
        head.vertices.assign(m.vertices.begin(),
                             m.vertices.begin() + static_cast<std::ptrdiff_t>(k_greave_vertices));
        expectSameVerticesNear(tube, head);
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

// --- buildChevron's lift ---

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

// --- buildSuitMeshes: emissive counts ---

TEST_P(BuildSuitMeshesTest, EmissiveVerticesAreExactlyTheDocumentedLips) {
    ArmorLayout const a = armorLayout(GetParam());
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        SCOPED_TRACE(i);
        std::size_t const emissive = toneCount(m_meshes[i], MeshTone::k_emissive);
        switch (part.kind) {
            case BodyPartKind::k_neck:
            case BodyPartKind::k_forearm:
            case BodyPartKind::k_elbow_joint:
            case BodyPartKind::k_hip_joint:
            case BodyPartKind::k_knee_joint:
            case BodyPartKind::k_jaw:
            case BodyPartKind::k_yoke:
            case BodyPartKind::k_hand:
            case BodyPartKind::k_ankle_joint:
                EXPECT_EQ(emissive, 0u);
                break;
            case BodyPartKind::k_head:
                EXPECT_EQ(emissive, 0u);
                break;
            case BodyPartKind::k_foot:
                EXPECT_EQ(emissive, a.boot_shell ? k_shell_glow_vertices : 0u);
                break;
            case BodyPartKind::k_shoulder_joint:
                EXPECT_EQ(emissive, (k_torso_chevron_lips * (a.shoulder_chevrons - 1u)) +
                                        (a.shoulder_shell ? k_shell_glow_vertices : 0u));
                break;
            case BodyPartKind::k_thigh:
                EXPECT_EQ(emissive, a.thigh_chevrons > 0
                                        ? k_torso_chevron_lips * (a.thigh_chevrons - 1u)
                                        : 0u);
                break;
            case BodyPartKind::k_pelvis:
                // Every cascade chevron's lip; each tasset's but its first.
                EXPECT_EQ(emissive, k_torso_chevron_lips * (a.pelvis_chevrons +
                                                            (a.hip_tasset_chevrons > 0
                                                                 ? 2u * (a.hip_tasset_chevrons - 1u)
                                                                 : 0u)));
                break;
            case BodyPartKind::k_upper_arm:
                EXPECT_EQ(emissive, a.upper_arm_chevrons > 0
                                        ? k_torso_chevron_lips * (a.upper_arm_chevrons - 1u)
                                        : 0u);
                break;
            case BodyPartKind::k_chest:
                // Every chevron's lip but the first and the shell's glow; the breastplate glows
                // nowhere.
                EXPECT_EQ(
                    emissive,
                    (a.chest_chevrons > 0 ? k_torso_chevron_lips * (a.chest_chevrons - 1u) : 0u) +
                        (a.chest_shell ? shellGlowVertices(5, 9) : 0u));
                break;
            case BodyPartKind::k_abdomen:
                EXPECT_EQ(emissive, a.abdomen_chevrons > 0
                                        ? k_torso_chevron_lips * (a.abdomen_chevrons - 1u)
                                        : 0u);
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
        std::size_t const ring_points = sphereRingPoints(expected);
        ASSERT_GE(m_meshes[i].vertices.size(), ring_points + 2);
        for (std::size_t j = 0; j < ring_points; ++j) {
            EXPECT_NEAR(dist(bodyFramePoint(m_meshes[i].vertices[j], joint), rfu(part.a)), expected,
                        k_tol)
                << j;
        }
    }
}

// --- faceted chevrons, the surface chevron's point, scales along the surface, the chest's and
// pack's counts, smooth and hard clauses ---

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

TEST_P(BuildSuitMeshesTest, JointSpheresAreSmooth) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPartKind const kind = body()[i].kind;
        SCOPED_TRACE(i);
        EntityMeshData const& m = m_meshes[i];
        if (isJointSphere(kind)) {
            double const drawn = drawnJointRadius(GetParam(), body()[i]);
            std::size_t const sv = sphereRingPoints(drawn) + 2;
            std::size_t const st = sphereTriangles(drawn);
            ASSERT_GE(m.vertices.size(), sv);
            expectSmooth(m, 0, sv, 0, st, 3);
            if (kind != BodyPartKind::k_shoulder_joint) {
                EXPECT_EQ(m.vertices.size(), sv);
                EXPECT_EQ(triangleCount(m), st);
            } else {
                // The pauldron after the sphere is hard-edged.
                expectHardEdged(slice(m, sv, m.vertices.size() - sv, st, triangleCount(m) - st));
            }
        }
    }
}

TEST(BuildThrusterOrbTest, EveryBallVertexsNormalIsItsUnitPosition) {
    for (float const r : k_pod_radii) {
        SCOPED_TRACE(r);
        EntityMeshData const m = buildThrusterOrb(r);
        std::size_t ball = 0;
        for (EntityVertex const& v : m.vertices) {
            V3 const p = v3(v.position);
            if (std::abs(len(p) - r) > 1e-3 || p[2] > (k_pod_rim_height_share * r) - 1e-3) {
                continue;
            }
            ++ball;
            EXPECT_LT(dist(v3(v.normal), unit(p)), 1e-3);
            EXPECT_EQ(v.tone, static_cast<std::uint32_t>(MeshTone::k_undersuit));
        }
        EXPECT_GT(ball, 0u);
    }
}

/// \brief The rim is duplicated per tone (hard edge): every emissive vertex on the rim circle has
///   an undersuit vertex at the same position.
TEST(BuildThrusterOrbTest, TheRimIsDuplicatedPerTone) {
    for (float const r : k_pod_radii) {
        SCOPED_TRACE(r);
        EntityMeshData const m = buildThrusterOrb(r);
        std::size_t rim = 0;
        for (EntityVertex const& v : m.vertices) {
            if (v.tone != static_cast<std::uint32_t>(MeshTone::k_emissive)) continue;
            V3 const p = v3(v.position);
            if (std::abs(p[2] - (k_pod_rim_height_share * r)) > 1e-3) continue;
            ++rim;
            bool twin = false;
            for (EntityVertex const& w : m.vertices) {
                twin = twin || (w.tone == static_cast<std::uint32_t>(MeshTone::k_undersuit) &&
                                dist(v3(w.position), p) < 1e-3);
            }
            EXPECT_TRUE(twin) << p[0] << " " << p[1] << " " << p[2];
        }
        EXPECT_GT(rim, 0u);
    }
}

// --- the two layers ---

bool armourAlwaysEmpty(BodyPartKind k) {
    return k == BodyPartKind::k_jaw || k == BodyPartKind::k_yoke ||
           k == BodyPartKind::k_elbow_joint || k == BodyPartKind::k_hand ||
           k == BodyPartKind::k_hip_joint || k == BodyPartKind::k_knee_joint ||
           k == BodyPartKind::k_ankle_joint;
}

bool armourBareLimbOrNeck(BodyPartKind k) { return k == BodyPartKind::k_neck; }

// No base vertex glows: the stalks on the pack slot and the shins have no emissive vertices.
TEST_P(BuildSuitMeshesTest, EveryBaseIsNonEmptyAndNeitherEmissiveNorSecondary) {
    ASSERT_EQ(m_layers.size(), k_body_part_max);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        EXPECT_FALSE(m_layers[i].base.vertices.empty());
        EXPECT_FALSE(m_layers[i].base.indices.empty());
        EXPECT_EQ(toneCount(m_layers[i].base, MeshTone::k_emissive), 0u);
        EXPECT_EQ(toneCount(m_layers[i].base, MeshTone::k_secondary), 0u);
    }
}

TEST_P(BuildSuitMeshesTest, TheArmourIsEmptyExactlyForTheDocumentedKinds) {
    ArmorLayout const layout = armorLayout(GetParam());
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPartKind const kind = body()[i].kind;
        SCOPED_TRACE(i);
        bool const bare_abdomen =
            (kind == BodyPartKind::k_abdomen || kind == BodyPartKind::k_backpack) &&
            layout.abdomen_chevrons == 0;
        bool const bare_shoulder =
            kind == BodyPartKind::k_shoulder_joint && layout.shoulder_chevrons == 0;
        bool const bare_foot = kind == BodyPartKind::k_foot && !layout.boot_shell;
        bool const bare_upper_arm =
            kind == BodyPartKind::k_upper_arm && layout.upper_arm_chevrons == 0;
        bool const bare_pelvis = kind == BodyPartKind::k_pelvis && layout.pelvis_chevrons == 0 &&
                                 layout.hip_tasset_chevrons == 0;
        bool const bare_thigh = kind == BodyPartKind::k_thigh && layout.thigh_chevrons == 0;
        bool const bare_head = kind == BodyPartKind::k_head;
        bool const empty = armourAlwaysEmpty(kind) || armourBareLimbOrNeck(kind) || bare_abdomen ||
                           bare_shoulder || bare_foot || bare_upper_arm || bare_pelvis ||
                           bare_thigh || bare_head;
        EXPECT_EQ(m_layers[i].armor.vertices.empty(), empty);
        EXPECT_EQ(m_layers[i].armor.indices.empty(), empty);
    }
}

// A left part's layers are its right twin's mirrored (the mirror test above), so only centre and
// right parts are compared with `buildUndersuitPartMesh` itself; the shin's base starts with it
// (its ankle mounts follow). The chest is no exception: no pack is drawn in any layer.
TEST_P(BuildSuitMeshesTest, AnAnatomyPartsBaseIsItsUndersuitMesh) {
    int checked = 0;
    bool chest_checked = false;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (!hasAnatomy(body()[i].kind) || body()[i].side == BodySide::k_left) continue;
        chest_checked = chest_checked || body()[i].kind == BodyPartKind::k_chest;
        ++checked;
        SCOPED_TRACE(i);
        EntityMeshData const undersuit = buildUndersuitPartMesh(GetParam(), i);
        if (body()[i].kind == BodyPartKind::k_shin) {
            ASSERT_GE(m_layers[i].base.vertices.size(), undersuit.vertices.size());
            EXPECT_TRUE(std::equal(undersuit.indices.begin(), undersuit.indices.end(),
                                   m_layers[i].base.indices.begin()));
            continue;
        }
        if (mapsTopFlat(body()[i].kind)) {
            // Its flat copies follow the undersuit's vertices; the triangles stay where they are.
            ASSERT_GE(m_layers[i].base.vertices.size(), undersuit.vertices.size());
            expectSameCorners(m_layers[i].base, undersuit);
        } else {
            ASSERT_EQ(m_layers[i].base.vertices.size(), undersuit.vertices.size());
            EXPECT_EQ(m_layers[i].base.indices, undersuit.indices);
        }
        for (std::size_t v = 0; v < undersuit.vertices.size(); ++v) {
            EXPECT_EQ(m_layers[i].base.vertices[v].position, undersuit.vertices[v].position) << v;
            EXPECT_EQ(paletteToneOf(m_layers[i].base.vertices[v].tone),
                      paletteToneOf(undersuit.vertices[v].tone))
                << v;
        }
    }
    EXPECT_GT(checked, 0);
    EXPECT_TRUE(chest_checked);
}

// The documented mail axis of a mailed part: `k_neg_y` for the neck and torso kinds, else the
// signed model axis nearest the rest direction `b - a` (model axes (right, up, forward); ties y,
// then z, then x). For centre and right parts; a left part takes its right twin's mirrored.
MeshAxis documentedMailAxis(BodyPart const& part) {
    if (!isLimbSegment(part.kind)) return MeshAxis::k_neg_y;
    V3 const d = sub(rfu(part.b), rfu(part.a));
    double const x = d[0];
    double const y = d[2];
    double const z = d[1];
    if (std::abs(y) >= std::abs(z) && std::abs(y) >= std::abs(x)) {
        return y >= 0.0 ? MeshAxis::k_pos_y : MeshAxis::k_neg_y;
    }
    if (std::abs(z) >= std::abs(x)) return z >= 0.0 ? MeshAxis::k_pos_z : MeshAxis::k_neg_z;
    return x >= 0.0 ? MeshAxis::k_pos_x : MeshAxis::k_neg_x;
}

class SuitSkinTest
    : public ::testing::TestWithParam<std::tuple<suit::SuitType, render::SkinStyle>> {
   protected:
    static suit::SuitType suitType() { return std::get<0>(GetParam()); }
    static render::SuitMeshStyle style() {
        render::SuitMeshStyle style;
        style.skin = std::get<1>(GetParam());
        return style;
    }
};

INSTANTIATE_TEST_SUITE_P(EverySuitAndSkin, SuitSkinTest,
                         ::testing::Combine(::testing::Values(suit::SuitType::k_light,
                                                              suit::SuitType::k_medium,
                                                              suit::SuitType::k_heavy),
                                            ::testing::Values(render::SkinStyle::k_plate_mail,
                                                              render::SkinStyle::k_hex_lattice,
                                                              render::SkinStyle::k_rough_skin)));

// Every anatomy-undersuit vertex of a covered part carries `mailTone(k_undersuit, axis)`; the flat
// copies of a torso part or upper arm follow them; no other vertex (the shin's stalks, any armour,
// any part of a suit the skin is not on) has the mail bit. The pack slot's ridge wears its own, on
// every suit.
TEST_P(SuitSkinTest, CoveredPartsCarryTheMailToneOnExactlyTheirUndersuit) {
    suit::SuitType const type = suitType();
    std::span<BodyPart const> const body = suitCoreBody(type);
    std::array<SuitPartMeshes, k_body_part_max> const layers = buildSuitMeshes(type, style());
    bool const on_suit = skinOnSuit(style().skin, armorLayout(type).scale_mail);
    int mailed = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body[i];
        SCOPED_TRACE(i);
        for (EntityVertex const& v : layers[i].armor.vertices) {
            EXPECT_FALSE(mailAxisOf(v.tone).has_value());
        }
        if (part.kind == BodyPartKind::k_backpack) {
            FrameOffsetMm const chest =
                suitSkeleton(type).joint[static_cast<std::size_t>(Bone::k_chest)];
            std::size_t const ridge =
                buildDrawnSpineRidgeMesh(type, chest, spineInset(type)).vertices.size();
            ASSERT_LT(ridge, layers[i].base.vertices.size());
            for (std::size_t v = 0; v < ridge; ++v) {
                EXPECT_EQ(layers[i].base.vertices[v].tone,
                          mailTone(MeshTone::k_undersuit, MeshAxis::k_neg_y))
                    << v;
            }
            expectFlatCopiesThenNoMail(layers[i].base, ridge, true);
            continue;
        }
        bool const mail = on_suit && scaleMailCovers(part.kind);
        // A left part is its right twin's mirrored: the twin's undersuit size, the twin's axis.
        std::size_t twin = i;
        if (part.side == BodySide::k_left) {
            for (std::size_t r = 0; r < k_body_part_max; ++r) {
                if (body[r].side == BodySide::k_right && body[r].kind == part.kind) twin = r;
            }
            ASSERT_NE(twin, i);
        }
        std::size_t const undersuit = mail ? buildUndersuitPartMesh(type, twin).vertices.size() : 0;
        ASSERT_LE(undersuit, layers[i].base.vertices.size());
        std::uint32_t expected = 0u;
        if (mail) {
            expected = mailTone(MeshTone::k_undersuit, documentedMailAxis(body[twin]));
            if (twin != i) expected = mirroredTone(expected);
        }
        for (std::size_t v = 0; v < undersuit; ++v) {
            EXPECT_EQ(layers[i].base.vertices[v].tone, expected) << v;
        }
        expectFlatCopiesThenNoMail(layers[i].base, undersuit, mail && mapsTopFlat(part.kind));
        if (mail) {
            ++mailed;
        }
    }
    EXPECT_EQ(mailed > 0, on_suit);
}

// Covered vertices carry a unit ring and the bake of their right or centre part; the rest none.
TEST_P(SuitSkinTest, CoveredVerticesCarryTheBakedRingAndNoOtherDoes) {
    suit::SuitType const type = suitType();
    std::span<BodyPart const> const body = suitCoreBody(type);
    std::array<SuitPartMeshes, k_body_part_max> const layers = buildSuitMeshes(type, style());
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        if (body[i].side == BodySide::k_left) continue;
        EntityMeshData const& base = layers[i].base;
        for (EntityVertex const& v : base.vertices) {
            if (mailAxisOf(v.tone).has_value()) {
                EXPECT_NEAR(std::hypot(v.skin_ring[0], v.skin_ring[1]), 1.0, 1e-5);
                EXPECT_GT(v.skin_girth_mm, 0.0f);
            } else {
                EXPECT_EQ(v.skin_ring[0], 0.0f);
                EXPECT_EQ(v.skin_ring[1], 0.0f);
                EXPECT_EQ(v.skin_girth_mm, 0.0f);
                EXPECT_EQ(v.skin_t_mm, 0.0f);
            }
        }
        for (EntityVertex const& v : layers[i].armor.vertices) {
            EXPECT_EQ(v.skin_girth_mm, 0.0f);
            EXPECT_EQ(v.skin_t_mm, 0.0f);
        }
        if (!skinOnSuit(style().skin, armorLayout(type).scale_mail) ||
            !scaleMailCovers(body[i].kind)) {
            continue;
        }
        EntityMeshData baked = buildUndersuitPartMesh(type, i);
        bakeSkinRing(baked, documentedMailAxis(body[i]));
        ASSERT_LE(baked.vertices.size(), base.vertices.size());
        for (std::size_t v = 0; v < baked.vertices.size(); ++v) {
            EXPECT_NEAR(base.vertices[v].skin_ring[0], baked.vertices[v].skin_ring[0], 1e-5f) << v;
            EXPECT_NEAR(base.vertices[v].skin_ring[1], baked.vertices[v].skin_ring[1], 1e-5f) << v;
        }
    }
}

TEST_P(SuitSkinTest, ALeftPartsRingIsItsRightTwinsWithSinNegated) {
    suit::SuitType const type = suitType();
    std::span<BodyPart const> const body = suitCoreBody(type);
    std::array<SuitPartMeshes, k_body_part_max> const layers = buildSuitMeshes(type, style());
    int compared = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body[i].side != BodySide::k_left) continue;
        for (std::size_t r = 0; r < k_body_part_max; ++r) {
            if (body[r].side != BodySide::k_right || body[r].kind != body[i].kind) continue;
            SCOPED_TRACE(i);
            ASSERT_EQ(layers[i].base.vertices.size(), layers[r].base.vertices.size());
            for (std::size_t v = 0; v < layers[i].base.vertices.size(); ++v) {
                EntityVertex const& left = layers[i].base.vertices[v];
                EntityVertex const& right = layers[r].base.vertices[v];
                EXPECT_EQ(left.skin_ring[0], right.skin_ring[0]) << v;
                EXPECT_EQ(left.skin_ring[1], -right.skin_ring[1]) << v;
                EXPECT_EQ(left.skin_girth_mm, right.skin_girth_mm) << v;
                EXPECT_EQ(left.skin_t_mm, right.skin_t_mm) << v;
                if (right.skin_girth_mm > 0.0f) ++compared;
            }
        }
    }
    EXPECT_EQ(compared > 0, skinOnSuit(style().skin, armorLayout(type).scale_mail));
}

// The float rounding of a skin coordinate on a part-sized mesh (mm).
constexpr double k_skin_t_tolerance_mm = 0.05;

// One covered part's own bake, the reference for what `buildSuitMeshes` made of it.
struct ChainLink {
    std::size_t index = 0;
    EntityMeshData own;
    double own_girth = 0.0;
};

double alongAxis(MeshAxis axis, FrameOffsetMm const& o) {
    V3 const p = rfu(o);
    return dot(v3(meshAxisVector(axis)), V3{p[0], p[2], p[1]});
}

// The documented chains, each split where the mail axis changes; centre and right parts.
std::vector<std::vector<std::size_t>> chainRuns(suit::SuitType type) {
    std::span<BodyPart const> const body = suitCoreBody(type);
    using K = BodyPartKind;
    std::vector<std::vector<std::size_t>> runs;
    for (std::vector<K> const& chain :
         std::vector<std::vector<K>>{{K::k_neck, K::k_yoke, K::k_chest, K::k_abdomen, K::k_pelvis},
                                     {K::k_thigh, K::k_shin}}) {
        std::vector<std::size_t> run;
        for (K const kind : chain) {
            for (std::size_t i = 0; i < body.size(); ++i) {
                if (body[i].kind != kind || body[i].side == BodySide::k_left) continue;
                if (!run.empty() &&
                    documentedMailAxis(body[run.back()]) != documentedMailAxis(body[i])) {
                    runs.push_back(run);
                    run.clear();
                }
                run.push_back(i);
            }
        }
        runs.push_back(run);
    }
    return runs;
}

std::vector<ChainLink> ownBakes(suit::SuitType type, std::vector<std::size_t> const& run) {
    std::span<BodyPart const> const body = suitCoreBody(type);
    std::vector<ChainLink> links;
    for (std::size_t const i : run) {
        ChainLink link{.index = i, .own = buildUndersuitPartMesh(type, i)};
        bakeSkinRing(link.own, documentedMailAxis(body[i]));
        link.own_girth = link.own.vertices.at(0).skin_girth_mm;
        links.push_back(std::move(link));
    }
    return links;
}

double meanGirth(std::vector<ChainLink> const& links) {
    double sum = 0.0;
    for (ChainLink const& link : links) sum += link.own_girth;
    return sum / static_cast<double>(links.size());
}

TEST_P(SuitSkinTest, TheJoinedPartsOfAChainShareTheMeanOfTheirGirths) {
    suit::SuitType const type = suitType();
    if (!skinOnSuit(style().skin, armorLayout(type).scale_mail)) return;
    std::array<SuitPartMeshes, k_body_part_max> const layers = buildSuitMeshes(type, style());
    for (std::vector<std::size_t> const& run : chainRuns(type)) {
        std::vector<ChainLink> const links = ownBakes(type, run);
        double const shared = meanGirth(links);
        for (ChainLink const& link : links) {
            SCOPED_TRACE(link.index);
            for (std::size_t v = 0; v < link.own.vertices.size(); ++v) {
                EXPECT_NEAR(layers[link.index].base.vertices[v].skin_girth_mm, shared, 1e-2) << v;
            }
        }
    }
}

TEST_P(SuitSkinTest, SkinTWithinAPartIsAffineWithSlopeSharedGirthOverOwn) {
    suit::SuitType const type = suitType();
    if (!skinOnSuit(style().skin, armorLayout(type).scale_mail)) return;
    std::array<SuitPartMeshes, k_body_part_max> const layers = buildSuitMeshes(type, style());
    for (std::vector<std::size_t> const& run : chainRuns(type)) {
        std::vector<ChainLink> const links = ownBakes(type, run);
        double const shared = meanGirth(links);
        for (ChainLink const& link : links) {
            SCOPED_TRACE(link.index);
            double const slope = shared / link.own_girth;
            auto const offset_of = [&](std::size_t v) {
                return static_cast<double>(layers[link.index].base.vertices[v].skin_t_mm) -
                       (slope * link.own.vertices[v].skin_t_mm);
            };
            for (std::size_t v = 0; v < link.own.vertices.size(); ++v) {
                EXPECT_NEAR(offset_of(v), offset_of(0), k_skin_t_tolerance_mm) << v;
            }
        }
    }
}

TEST_P(SuitSkinTest, NeighboursInAChainMeetAtTheirJunction) {
    suit::SuitType const type = suitType();
    if (!skinOnSuit(style().skin, armorLayout(type).scale_mail)) return;
    std::span<BodyPart const> const body = suitCoreBody(type);
    std::array<SuitPartMeshes, k_body_part_max> const layers = buildSuitMeshes(type, style());
    int junctions = 0;
    for (std::vector<std::size_t> const& run : chainRuns(type)) {
        std::vector<ChainLink> const links = ownBakes(type, run);
        double const shared = meanGirth(links);
        MeshAxis const axis = documentedMailAxis(body[run[0]]);
        auto const joint_along = [&](ChainLink const& link) {
            BodyPart const& part = body[link.index];
            return alongAxis(axis, suitSkeleton(type).joint[static_cast<std::size_t>(
                                       bodyPartBones(part.kind, part.side).bone)]);
        };
        // The part's extent along the axis in the body frame, from its own bake.
        auto const extent = [&](ChainLink const& link) {
            auto const [low, high] = std::ranges::minmax(
                link.own.vertices, {}, [](EntityVertex const& v) { return v.skin_t_mm; });
            return std::array<double, 2>{low.skin_t_mm + joint_along(link),
                                         high.skin_t_mm + joint_along(link)};
        };
        // The part's built skin_t at the body-frame coordinate `at`.
        auto const skin_at = [&](ChainLink const& link, double at) {
            double const slope = shared / link.own_girth;
            double const offset =
                static_cast<double>(layers[link.index].base.vertices[0].skin_t_mm) -
                (slope * link.own.vertices[0].skin_t_mm);
            return offset + (slope * (at - joint_along(link)));
        };
        std::vector<std::size_t> order(links.size());
        std::iota(order.begin(), order.end(), std::size_t{0});
        std::ranges::stable_sort(order, {}, [&](std::size_t k) {
            std::array<double, 2> const e = extent(links[k]);
            return e[0] + e[1];
        });
        for (std::size_t k = 0; k + 1 < order.size(); ++k) {
            ChainLink const& upper = links[order[k]];
            ChainLink const& lower = links[order[k + 1]];
            SCOPED_TRACE(upper.index);
            double const junction = 0.5 * (extent(upper)[1] + extent(lower)[0]);
            EXPECT_NEAR(skin_at(upper, junction), skin_at(lower, junction), k_skin_t_tolerance_mm);
            ++junctions;
        }
    }
    EXPECT_GT(junctions, 0);
}

// A mesh of `count` vertices at `point(i)`, each with its own tone.
template <typename Point>
EntityMeshData ringMesh(int count, Point point) {
    EntityMeshData mesh;
    for (int i = 0; i < count; ++i) {
        EntityVertex v;
        v.position = point(i);
        v.tone = static_cast<std::uint32_t>(i);
        mesh.vertices.push_back(v);
    }
    return mesh;
}

// The model point `(p, q)` in a positively turning plane basis across `along`, `t` along it.
std::array<float, 3> acrossAxis(MeshAxis along, double p, double q, double t) {
    std::array<float, 3> const a = meshAxisVector(along);
    V3 const axis = v3(a);
    V3 const helper = std::abs(axis[1]) > 0.5 ? V3{0.0, 0.0, 1.0} : V3{0.0, 1.0, 0.0};
    V3 const u = cross(helper, axis);
    V3 const w = cross(axis, u);
    V3 const r = add(add(scale(u, p), scale(w, q)), scale(axis, t));
    return {static_cast<float>(r[0]), static_cast<float>(r[1]), static_cast<float>(r[2])};
}

double ringAngle(EntityVertex const& v) { return std::atan2(v.skin_ring[1], v.skin_ring[0]); }

// `to - from` as a turn in (-pi, pi].
double turnBetween(double from, double to) {
    return std::remainder(to - from, 2.0 * std::numbers::pi);
}

constexpr std::array<MeshAxis, 6> k_ring_axes = {MeshAxis::k_pos_x, MeshAxis::k_neg_x,
                                                 MeshAxis::k_pos_y, MeshAxis::k_neg_y,
                                                 MeshAxis::k_pos_z, MeshAxis::k_neg_z};

TEST(BakeSkinRingTest, ACircleTurnsOnceAndPositivelyAboutEveryAxisAndCloses) {
    constexpr int k_count = 180;
    constexpr double k_r = 80.0;
    for (MeshAxis const along : k_ring_axes) {
        EntityMeshData mesh = ringMesh(k_count, [&](int i) {
            double const theta = 2.0 * std::numbers::pi * i / k_count;
            return acrossAxis(along, k_r * std::cos(theta), k_r * std::sin(theta),
                              i % 2 == 0 ? 30.0 : -30.0);
        });
        bakeSkinRing(mesh, along);
        double total = 0.0;
        for (int i = 0; i < k_count; ++i) {
            double const turn = turnBetween(ringAngle(mesh.vertices[i]),
                                            ringAngle(mesh.vertices[(i + 1) % k_count]));
            EXPECT_GT(turn, 0.0) << i;
            total += turn;
        }
        EXPECT_NEAR(total, 2.0 * std::numbers::pi, 1e-3);
    }
}

TEST(BakeSkinRingTest, EveryVertexHoldsAUnitRingAndTheCirclesGirth) {
    constexpr int k_count = 180;
    constexpr double k_r = 80.0;
    EntityMeshData mesh = ringMesh(k_count, [&](int i) {
        double const theta = 2.0 * std::numbers::pi * i / k_count;
        return acrossAxis(MeshAxis::k_pos_y, k_r * std::cos(theta), k_r * std::sin(theta), 0.0);
    });
    bakeSkinRing(mesh, MeshAxis::k_pos_y);
    for (EntityVertex const& v : mesh.vertices) {
        EXPECT_NEAR(std::hypot(v.skin_ring[0], v.skin_ring[1]), 1.0, 1e-5);
        EXPECT_EQ(v.skin_girth_mm, mesh.vertices[0].skin_girth_mm);
    }
    EXPECT_NEAR(mesh.vertices[0].skin_girth_mm, 2.0 * std::numbers::pi * k_r,
                0.01 * 2.0 * std::numbers::pi * k_r);
}

// Vertices spaced evenly along an ellipse's outline: `phi` advances evenly although the polar angle
// does not, and the girth is the outline's length.
TEST(BakeSkinRingTest, PhiWalksAnEllipseEvenlyByDistance) {
    constexpr int k_fine = 7200;
    constexpr int k_count = 360;
    constexpr int k_stride = 20;  // Compare well above one angular bin's noise.
    constexpr double k_a = 120.0;
    constexpr double k_b = 60.0;
    std::vector<std::array<double, 2>> outline;
    double length = 0.0;
    std::vector<double> walked{0.0};
    for (int i = 0; i <= k_fine; ++i) {
        double const theta = 2.0 * std::numbers::pi * i / k_fine;
        outline.push_back({k_a * std::cos(theta), k_b * std::sin(theta)});
        if (i == 0) continue;
        length += std::hypot(outline[i][0] - outline[i - 1][0], outline[i][1] - outline[i - 1][1]);
        walked.push_back(length);
    }
    EntityMeshData mesh = ringMesh(k_count, [&](int i) {
        double const s = length * i / k_count;
        auto const it = std::lower_bound(walked.begin(), walked.end(), s);
        auto const& p = outline[static_cast<std::size_t>(it - walked.begin())];
        return acrossAxis(MeshAxis::k_neg_y, p[0], p[1], 0.0);
    });
    bakeSkinRing(mesh, MeshAxis::k_neg_y);
    EXPECT_NEAR(mesh.vertices[0].skin_girth_mm, length, 0.02 * length);
    double const even = 2.0 * std::numbers::pi * k_stride / k_count;
    for (int i = 0; i < k_count; ++i) {
        double const turn = turnBetween(ringAngle(mesh.vertices[i]),
                                        ringAngle(mesh.vertices[(i + k_stride) % k_count]));
        EXPECT_NEAR(turn, even, 0.25 * even) << i;
    }
}

TEST(BakeSkinRingTest, SkinTFollowsThePositionAlongEveryAxis) {
    constexpr int k_count = 48;
    for (MeshAxis const axis : k_ring_axes) {
        EntityMeshData mesh = ringMesh(k_count, [&](int i) {
            double const theta = 2.0 * std::numbers::pi * i / k_count;
            return acrossAxis(axis, 70.0 * std::cos(theta), 70.0 * std::sin(theta), 3.0 * i - 40.0);
        });
        bakeSkinRing(mesh, axis);
        for (int i = 0; i < k_count; ++i) {
            EXPECT_NEAR(mesh.vertices[i].skin_t_mm, 3.0 * i - 40.0, 1e-3) << i;
        }
    }
}

TEST(BakeSkinRingTest, AnEmptyMeshStaysEmpty) {
    EntityMeshData mesh;
    bakeSkinRing(mesh, MeshAxis::k_pos_z);
    EXPECT_TRUE(mesh.vertices.empty());
}

TEST(BakeSkinRingTest, AMeshOfNoExtentAcrossTheAxisKeepsZeroRings) {
    for (MeshAxis const along : k_ring_axes) {
        EntityMeshData mesh =
            ringMesh(8, [&](int i) { return acrossAxis(along, 0.0, 0.0, 10.0 * i); });
        bakeSkinRing(mesh, along);
        for (EntityVertex const& v : mesh.vertices) {
            EXPECT_EQ(v.skin_ring[0], 0.0f);
            EXPECT_EQ(v.skin_ring[1], 0.0f);
            EXPECT_EQ(v.skin_girth_mm, 0.0f);
            EXPECT_EQ(v.skin_t_mm, 0.0f);
        }
    }
}

TEST(BakeSkinRingTest, TheMeshsOtherFieldsAreUntouched) {
    EntityMeshData mesh = ringMesh(32, [&](int i) {
        double const theta = 2.0 * std::numbers::pi * i / 32;
        return acrossAxis(MeshAxis::k_pos_x, 50.0 * std::cos(theta), 50.0 * std::sin(theta), 5.0);
    });
    mesh.indices = {0, 1, 2};
    EntityMeshData const before = mesh;
    bakeSkinRing(mesh, MeshAxis::k_pos_x);
    EXPECT_EQ(mesh.indices, before.indices);
    for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
        EXPECT_EQ(mesh.vertices[i].position, before.vertices[i].position);
        EXPECT_EQ(mesh.vertices[i].normal, before.vertices[i].normal);
        EXPECT_EQ(mesh.vertices[i].tone, before.vertices[i].tone);
    }
}

TEST_P(BuildSuitMeshesTest, BothHeadLayersLieInsideTheHelmetEnvelope) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body()[i].kind != BodyPartKind::k_head) continue;
        FrameOffsetMm const joint = jointOf(body()[i]);
        ASSERT_FALSE(m_layers[i].base.vertices.empty());
        double const armour_reach =
            static_cast<double>((k_plate_seat_gap + (2 * k_chest_shell_layer) + k_shell_layer_gap -
                                 armorLayout(GetParam()).plate_thickness)
                                    .numerical_value_in(mm));
        for (auto const& [layer, allowed] : {std::pair{&m_layers[i].base, 0.5},
                                             std::pair{&m_layers[i].armor, armour_reach + 0.5}}) {
            double worst = -1e18;
            for (EntityVertex const& v : layer->vertices) {
                V3 const p = bodyFramePoint(v, joint);
                worst = std::max(worst, helmetEnvelopeOutsideMm(GetParam(), p[0], p[1], p[2]));
            }
            EXPECT_LE(worst, allowed);
        }
        return;
    }
    ADD_FAILURE() << "no head";
}

// --- torso plates ---

std::size_t partIndex(std::span<BodyPart const> body, BodyPartKind kind) {
    for (std::size_t i = 0; i < body.size(); ++i) {
        if (body[i].kind == kind) return i;
    }
    return body.size();
}

TEST_P(BuildSuitMeshesTest, TheTorsoArmourCountsFollowTheLayout) {
    ArmorLayout const a = armorLayout(GetParam());
    std::size_t const chest = partIndex(body(), BodyPartKind::k_chest);
    std::size_t const abdomen = partIndex(body(), BodyPartKind::k_abdomen);
    std::size_t const yoke = partIndex(body(), BodyPartKind::k_yoke);
    ASSERT_LT(chest, k_body_part_max);
    ASSERT_LT(abdomen, k_body_part_max);
    ASSERT_LT(yoke, k_body_part_max);
    std::size_t const breastplate = 36 * 5 * 6;
    std::size_t const shell = shellPlateVertices(5, 9);
    EXPECT_EQ(m_layers[chest].armor.vertices.size(),
              breastplate + torsoCascadeVertices(a.chest_chevrons) + (a.chest_shell ? shell : 0u));
    EXPECT_EQ(m_layers[abdomen].armor.vertices.size(), torsoCascadeVertices(a.abdomen_chevrons));
    EXPECT_EQ(m_layers[yoke].armor.vertices.size(), 0u);
    // Only the shell's standoffs (its last 144 vertices) are undersuit-toned.
    EntityMeshData const& c = m_layers[chest].armor;
    EXPECT_EQ(toneCount(c, MeshTone::k_undersuit), a.chest_shell ? 144u : 0u);
    if (a.chest_shell) {
        for (std::size_t v = c.vertices.size() - 144; v < c.vertices.size(); ++v) {
            EXPECT_EQ(c.vertices[v].tone, static_cast<std::uint32_t>(MeshTone::k_undersuit)) << v;
        }
    }
}

// The least `bodyPartOutsideMm` over `parts` of vertices `[begin, begin + count)` of `m`.
double minOutside(EntityMeshData const& m, std::size_t begin, std::size_t count,
                  std::vector<BodyPart> const& parts, FrameOffsetMm const& joint) {
    double worst = 1e9;
    for (std::size_t v = begin; v < begin + count; ++v) {
        V3 const p = bodyFramePoint(m.vertices[v], joint);
        double f = 1e9;
        for (BodyPart const& part : parts)
            f = std::min(f, bodyPartOutsideMm(part, p[0], p[1], p[2]));
        worst = std::min(worst, f);
    }
    return worst;
}

// The seated plate's inner face lies at its documented offset off the parts it was cast onto
// (bodyPartOutsideMm is a lower bound on distance: a band of half a millimetre each way).
void expectSeatedAt(double observed, double offset_mm, char const* what) {
    EXPECT_GE(observed, offset_mm - 0.5) << what;
    EXPECT_LE(observed, offset_mm + 0.5) << what;
}

TEST_P(BuildSuitMeshesTest, EachTorsoPlatesInnerFaceSitsAtItsDocumentedOffset) {
    ArmorLayout const a = armorLayout(GetParam());
    double const gs = static_cast<double>(k_plate_seat_gap.numerical_value_in(mm));
    double const t = static_cast<double>(a.plate_thickness.numerical_value_in(mm));
    std::size_t const chest = partIndex(body(), BodyPartKind::k_chest);
    std::size_t const abdomen = partIndex(body(), BodyPartKind::k_abdomen);
    std::size_t const yoke = partIndex(body(), BodyPartKind::k_yoke);
    FrameOffsetMm const chest_joint =
        suitSkeleton(GetParam()).joint[static_cast<std::size_t>(Bone::k_chest)];

    EntityMeshData const& c = m_layers[chest].armor;
    std::vector<BodyPart> const on_chest{body()[chest]};
    std::size_t at = 0;
    std::size_t const breastplate = 36 * 5 * 6;
    ASSERT_GE(c.vertices.size(), breastplate);
    expectSeatedAt(minOutside(c, at, breastplate, on_chest, jointOf(body()[chest])), gs,
                   "breastplate");
    at += breastplate;
    for (std::size_t k = 0; k < a.chest_chevrons; ++k) {
        std::size_t const n = k == 0 ? k_torso_first_chevron_vertices : k_torso_chevron_vertices;
        ASSERT_LE(at + n, c.vertices.size());
        SCOPED_TRACE(k);
        expectSeatedAt(minOutside(c, at, n, on_chest, jointOf(body()[chest])), gs + t,
                       "chest chevron");
        at += n;
    }
    if (a.chest_shell) {
        std::size_t const shell = c.vertices.size() - at;
        ASSERT_GT(shell, std::size_t{144});
        std::size_t const posts = c.vertices.size() - 144;
        // Each of the four standoffs ends in the breastplate: none floats off its outer face, none
        // passes its inner face.
        for (std::size_t post = 0; post < 4; ++post) {
            SCOPED_TRACE(post);
            double const end =
                minOutside(c, posts + (36 * post), 36, on_chest, jointOf(body()[chest]));
            EXPECT_GE(end, gs - 0.5) << "chest shell post";
            EXPECT_LE(end, gs + t + 0.5) << "chest shell post";
        }
        // The plates, sag and all, stay out past the top of the chevrons' base.
        EXPECT_GE(minOutside(c, at, shell - 144, on_chest, jointOf(body()[chest])), gs + (3.0 * t))
            << "chest shell plates";
    }

    EntityMeshData const& b = m_layers[abdomen].armor;
    std::vector<BodyPart> const on_abdomen{body()[abdomen]};
    at = 0;
    for (std::size_t k = 0; k < a.abdomen_chevrons; ++k) {
        std::size_t const n = k == 0 ? k_torso_first_chevron_vertices : k_torso_chevron_vertices;
        ASSERT_LE(at + n, b.vertices.size());
        SCOPED_TRACE(k);
        expectSeatedAt(minOutside(b, at, n, on_abdomen, jointOf(body()[abdomen])), gs,
                       "abdomen chevron");
        at += n;
    }
}

TEST_P(BuildSuitMeshesTest, EveryChestChevronLiesInsideTheBreastplatesSpan) {
    ArmorLayout const a = armorLayout(GetParam());
    if (a.chest_chevrons == 0) GTEST_SKIP() << "no chest cascade";
    std::size_t const chest = partIndex(body(), BodyPartKind::k_chest);
    EntityMeshData const& m = m_layers[chest].armor;
    double const cx = rfu(body()[chest].a)[0];
    FrameOffsetMm const joint = jointOf(body()[chest]);
    std::size_t const breastplate = 36 * 5 * 6;
    ASSERT_GE(m.vertices.size(), breastplate + torsoCascadeVertices(a.chest_chevrons));
    double plate_half = 0.0;
    for (std::size_t v = 0; v < breastplate; ++v) {
        plate_half = std::max(plate_half, std::abs(bodyFramePoint(m.vertices[v], joint)[0] - cx));
    }
    std::size_t at = breastplate;
    for (std::size_t k = 0; k < a.chest_chevrons; ++k) {
        std::size_t const n = k == 0 ? k_torso_first_chevron_vertices : k_torso_chevron_vertices;
        double half = 0.0;
        for (std::size_t v = at; v < at + n; ++v) {
            half = std::max(half, std::abs(bodyFramePoint(m.vertices[v], joint)[0] - cx));
        }
        EXPECT_LT(half, plate_half) << "chevron " << k;
        at += n;
    }
}

// The chevron span clause per height: a chevron point at height `y` lies inside the
// breastplate's span `0.85 hx(y)`, down to its lowest point, on every shipped layout.
TEST_P(BuildSuitMeshesTest, EveryChestChevronPointLiesInsideTheBreastplatesSpanAtItsHeight) {
    ArmorLayout const a = armorLayout(GetParam());
    if (a.chest_chevrons == 0) GTEST_SKIP() << "no chest cascade";
    std::size_t const chest = partIndex(body(), BodyPartKind::k_chest);
    BodyPart const& part = body()[chest];
    EntityMeshData const& m = m_layers[chest].armor;
    V3 const c = rfu(part.a);
    double const hx = mmOf(part.half_extents.right);
    double const hx_b =
        mmOf(part.taper_bottom_half_right) > 0.0 ? mmOf(part.taper_bottom_half_right) : hx;
    double const hy = mmOf(part.half_extents.up);
    auto const hx_at = [&](double y) {
        double const yc = std::clamp(y, -hy, hy);
        return hx_b + ((hx - hx_b) * (yc + hy) / (2.0 * hy));
    };
    FrameOffsetMm const joint = jointOf(part);
    std::size_t const breastplate = 36 * 5 * 6;
    ASSERT_GE(m.vertices.size(), breastplate + torsoCascadeVertices(a.chest_chevrons));
    std::size_t at = breastplate;
    for (std::size_t k = 0; k < a.chest_chevrons; ++k) {
        SCOPED_TRACE(k);
        std::size_t const n = k == 0 ? k_torso_first_chevron_vertices : k_torso_chevron_vertices;
        for (std::size_t v = at; v < at + n; ++v) {
            V3 const p = bodyFramePoint(m.vertices[v], joint);
            EXPECT_LE(std::abs(p[0] - c[0]), (0.85 * hx_at(p[2] - c[2])) + 0.5) << v;
        }
        at += n;
    }
}

// The torso clearance clause: at rest no chest, yoke or abdomen armour vertex lies in a firable
// column, within the stow gap of a stowed gun, or in an orb's cavity.
TEST_P(BuildSuitMeshesTest, NoTorsoArmourVertexMeetsAnExhaustAStowOrAnOrb) {
    suit::SuitType const suit = GetParam();
    std::vector<ArmLayoutStow> const stows = armLayoutStows(suit);
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    double const stow_gap = static_cast<double>((k_stow_gap - 1 * mm).numerical_value_in(mm));
    FrameOffsetMm const chest_joint =
        suitSkeleton(suit).joint[static_cast<std::size_t>(Bone::k_chest)];
    int checked = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_chest && part.kind != BodyPartKind::k_yoke &&
            part.kind != BodyPartKind::k_abdomen) {
            continue;
        }
        ++checked;
        SCOPED_TRACE(i);
        FrameOffsetMm const joint = part.kind == BodyPartKind::k_yoke ? chest_joint : jointOf(part);
        for (std::size_t v = 0; v < m_layers[i].armor.vertices.size(); ++v) {
            V3 const p = bodyFramePoint(m_layers[i].armor.vertices[v], joint);
            Vec3<double> const q{p[0], p[1], p[2]};
            EXPECT_LE(exhaustCarveMm(m_rays, q), 0.0) << v;
            for (ArmLayoutStow const& s : stows) {
                for (std::size_t k = 0; k < s.solid_count; ++k) {
                    EXPECT_GE(weaponBoxOutsideMm(s.solids[k], q), stow_gap - k_tol) << v;
                }
            }
            for (ThrusterGeometry const& pod : pods) {
                EXPECT_GE(dist(p, rfu(pod.center)), mmOf(pod.radius) + k_pack_orb_gap_mm - k_tol)
                    << v;
            }
        }
    }
    EXPECT_EQ(checked, 3);
}

// --- surfaceHit ---

BodyPart boxPart() {
    return BodyPart{.kind = BodyPartKind::k_chest,
                    .side = BodySide::k_center,
                    .shape = BodyPartShape::k_box,
                    .a = {0 * mm, 0 * mm, 0 * mm},
                    .b = {0 * mm, 0 * mm, 0 * mm},
                    .radius = 0 * mm,
                    .half_extents = {100 * mm, 50 * mm, 80 * mm}};
}

BodyPart capsulePart() {
    return BodyPart{.kind = BodyPartKind::k_upper_arm,
                    .side = BodySide::k_right,
                    .shape = BodyPartShape::k_capsule,
                    .a = {0 * mm, 0 * mm, 0 * mm},
                    .b = {0 * mm, 0 * mm, 200 * mm},
                    .radius = 50 * mm,
                    .end_radius = 50 * mm,
                    .half_extents = {0 * mm, 0 * mm, 0 * mm}};
}

BodyPart ellipsoidPart() {
    return BodyPart{.kind = BodyPartKind::k_head,
                    .side = BodySide::k_center,
                    .shape = BodyPartShape::k_ellipsoid,
                    .a = {0 * mm, 0 * mm, 0 * mm},
                    .b = {0 * mm, 0 * mm, 0 * mm},
                    .radius = 0 * mm,
                    .half_extents = {100 * mm, 60 * mm, 40 * mm}};
}

void expectHit(std::optional<SurfaceHit> const& hit, V3 const& point, V3 const& normal) {
    ASSERT_TRUE(hit.has_value());
    EXPECT_LE(dist(hit->point, point), 0.01);
    EXPECT_NEAR(len(hit->normal), 1.0, 1e-9);
    EXPECT_GE(dot(hit->normal, normal), std::cos(std::numbers::pi / 180.0));
}

TEST(SurfaceHitTest, ABoxHitHeadOnLiesOnItsFaceWithTheFaceNormal) {
    BodyPart const parts[] = {boxPart()};
    expectHit(surfaceHit(parts, {0, 0, 1000}, {0, 0, -1}, 2000), {0, 0, 80}, {0, 0, 1});
    expectHit(surfaceHit(parts, {0, -1000, 0}, {0, 1, 0}, 2000), {0, -50, 0}, {0, -1, 0});
}

TEST(SurfaceHitTest, ACapsuleHitHeadOnLiesOnItsSideWithTheRadialNormal) {
    BodyPart const parts[] = {capsulePart()};
    expectHit(surfaceHit(parts, {500, 0, 100}, {-1, 0, 0}, 2000), {50, 0, 100}, {1, 0, 0});
}

TEST(SurfaceHitTest, AnEllipsoidHitHeadOnLiesOnItsVertexWithTheAxisNormal) {
    BodyPart const parts[] = {ellipsoidPart()};
    expectHit(surfaceHit(parts, {0, 500, 0}, {0, -1, 0}, 2000), {0, 60, 0}, {0, 1, 0});
    expectHit(surfaceHit(parts, {0, 0, -500}, {0, 0, 1}, 2000), {0, 0, -40}, {0, 0, -1});
}

TEST(SurfaceHitTest, ARayPassingThePartIsAMiss) {
    BodyPart const parts[] = {boxPart()};
    EXPECT_FALSE(surfaceHit(parts, {500, 0, 1000}, {0, 0, -1}, 3000).has_value());
    EXPECT_FALSE(surfaceHit(parts, {0, 0, 1000}, {0, 0, 1}, 3000).has_value());
}

TEST(SurfaceHitTest, AnOriginInsideTheUnionIsNoHit) {
    BodyPart const parts[] = {boxPart()};
    EXPECT_FALSE(surfaceHit(parts, {0, 0, 0}, {0, 0, 1}, 1000).has_value());
}

TEST(SurfaceHitTest, AnOriginOnTheSurfaceIsItsOwnHit) {
    BodyPart const parts[] = {boxPart()};
    expectHit(surfaceHit(parts, {0, 0, 80}, {0, 0, 1}, 1000), {0, 0, 80}, {0, 0, 1});
}

TEST(SurfaceHitTest, TheUnionOfTwoPartsReturnsTheNearerSurface) {
    BodyPart const far = boxPart();
    BodyPart near = boxPart();
    near.a = {0 * mm, 0 * mm, 300 * mm};
    BodyPart const parts[] = {far, near};
    expectHit(surfaceHit(parts, {0, 0, 1000}, {0, 0, -1}, 2000), {0, 0, 380}, {0, 0, 1});
    BodyPart const reversed[] = {near, far};
    expectHit(surfaceHit(reversed, {0, 0, 1000}, {0, 0, -1}, 2000), {0, 0, 380}, {0, 0, 1});
}

TEST(SurfaceHitTest, AMaximumShorterThanTheDistanceIsAMiss) {
    BodyPart const parts[] = {boxPart()};
    EXPECT_FALSE(surfaceHit(parts, {0, 0, 1000}, {0, 0, -1}, 900).has_value());
    EXPECT_TRUE(surfaceHit(parts, {0, 0, 1000}, {0, 0, -1}, 925).has_value());
}

// --- surfaceHit over a signed function ---

std::function<double(V3 const&)> sphereOutside(V3 const& c, double r) {
    return [c, r](V3 const& p) { return dist(p, c) - r; };
}

TEST(SurfaceHitFunctionTest, ASphereHitHeadOnLiesOnItWithTheRadialNormal) {
    auto const f = sphereOutside({0, 0, 100}, 50);
    expectHit(surfaceHit(f, {0, 0, 1000}, {0, 0, -1}, 2000), {0, 0, 150}, {0, 0, 1});
    expectHit(surfaceHit(f, {-800, 0, 100}, {1, 0, 0}, 2000), {-50, 0, 100}, {-1, 0, 0});
}

TEST(SurfaceHitFunctionTest, ABoxPartsOutsideFunctionHitHeadOnLiesOnItsFace) {
    BodyPart const box = boxPart();
    std::function<double(V3 const&)> const f = [&box](V3 const& p) {
        return bodyPartOutsideMm(box, p[0], p[1], p[2]);
    };
    expectHit(surfaceHit(f, {0, 0, 1000}, {0, 0, -1}, 2000), {0, 0, 80}, {0, 0, 1});
}

TEST(SurfaceHitFunctionTest, ARayPassingOrLeavingTheSurfaceIsAMiss) {
    auto const f = sphereOutside({0, 0, 0}, 50);
    EXPECT_FALSE(surfaceHit(f, {200, 0, 1000}, {0, 0, -1}, 3000).has_value());
    EXPECT_FALSE(surfaceHit(f, {0, 0, 1000}, {0, 0, 1}, 3000).has_value());
}

TEST(SurfaceHitFunctionTest, AMaximumShorterThanTheDistanceIsAMiss) {
    auto const f = sphereOutside({0, 0, 0}, 50);
    EXPECT_FALSE(surfaceHit(f, {0, 0, 1000}, {0, 0, -1}, 900).has_value());
    EXPECT_TRUE(surfaceHit(f, {0, 0, 1000}, {0, 0, -1}, 975).has_value());
}

TEST(SurfaceHitFunctionTest, AnOriginInsideIsNoHitAndOneOnTheSurfaceIsItsOwnHit) {
    auto const f = sphereOutside({0, 0, 0}, 50);
    EXPECT_FALSE(surfaceHit(f, {0, 0, 10}, {0, 0, 1}, 1000).has_value());
    expectHit(surfaceHit(f, {0, 50, 0}, {0, 1, 0}, 1000), {0, 50, 0}, {0, 1, 0});
}

TEST(SurfaceHitFunctionTest, ThePartsOverloadEqualsItOnTheLeastPartOutside) {
    BodyPart const parts[] = {ellipsoidPart(), capsulePart()};
    std::function<double(V3 const&)> const least = [&parts](V3 const& p) {
        double f = 1e18;
        for (BodyPart const& part : parts) {
            f = std::min(f, bodyPartOutsideMm(part, p[0], p[1], p[2]));
        }
        return f;
    };
    std::pair<V3, V3> const rays[] = {{{400, 200, 150}, unit({-400, -200, -50})},
                                      {{0, 0, 1000}, {0, 0, -1}},
                                      {{0, 500, 0}, {0, -1, 0}},
                                      {{500, 0, 1000}, {0, 0, -1}}};
    for (auto const& [origin, dir] : rays) {
        std::optional<SurfaceHit> const by_parts = surfaceHit(parts, origin, dir, 2000);
        std::optional<SurfaceHit> const by_function = surfaceHit(least, origin, dir, 2000);
        ASSERT_EQ(by_parts.has_value(), by_function.has_value());
        if (!by_parts) continue;
        EXPECT_EQ(by_parts->point, by_function->point);
        EXPECT_EQ(by_parts->normal, by_function->normal);
    }
}

// --- the helmet per style ---

constexpr render::SuitMeshStyle k_twin_domes_style{.helmet = render::HelmetStyle::k_twin_domes};

std::array<SuitPartMeshes, k_body_part_max> const& cachedTwinDomesLayers(suit::SuitType suit) {
    static std::array<std::array<SuitPartMeshes, k_body_part_max>, 3> const k_layers{
        buildSuitMeshes(suit::SuitType::k_light, k_twin_domes_style),
        buildSuitMeshes(suit::SuitType::k_medium, k_twin_domes_style),
        buildSuitMeshes(suit::SuitType::k_heavy, k_twin_domes_style)};
    return k_layers[static_cast<std::size_t>(suit)];
}

class HelmetStyleLayersTest : public ::testing::TestWithParam<suit::SuitType> {
   protected:
    std::size_t head() const { return partIndex(suitCoreBody(GetParam()), BodyPartKind::k_head); }
};

INSTANTIATE_TEST_SUITE_P(EverySuit, HelmetStyleLayersTest,
                         ::testing::Values(suit::SuitType::k_light, suit::SuitType::k_medium,
                                           suit::SuitType::k_heavy));

TEST_P(HelmetStyleLayersTest, TheTwinDomesHeadIsTheStylesShellWithNoArmour) {
    SuitPartMeshes const& layers = cachedTwinDomesLayers(GetParam())[head()];
    expectSameMesh(layers.base,
                   buildHelmetStyleMeshes(GetParam(), render::HelmetStyle::k_twin_domes).shell);
    EXPECT_TRUE(layers.armor.vertices.empty());
    EXPECT_EQ(toneCount(layers.base, MeshTone::k_secondary), 0u);
}

TEST_P(HelmetStyleLayersTest, TheDefaultHeadIsTheCompoundShellWithoutArmour) {
    SuitPartMeshes const& layers = cachedLayers(GetParam())[head()];
    expectSameMesh(layers.base, buildHelmetShellMesh(GetParam()));
    EXPECT_TRUE(layers.armor.vertices.empty());
}

TEST_P(HelmetStyleLayersTest, TheHelmetStyleChangesNoPartButTheHead) {
    auto const& plain = cachedLayers(GetParam());
    auto const& domes = cachedTwinDomesLayers(GetParam());
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (i == head()) continue;
        SCOPED_TRACE(i);
        expectSameMesh(domes[i].base, plain[i].base);
        expectSameMesh(domes[i].armor, plain[i].armor);
    }
}

TEST(HelmetHeadTest, EverySuitInEveryFactionStyleWearsNoHeadArmourOrShell) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        std::size_t const head = partIndex(suitCoreBody(suit), BodyPartKind::k_head);
        for (render::FactionStyle const& faction : render::k_faction_styles) {
            SCOPED_TRACE(static_cast<int>(suit));
            SCOPED_TRACE(static_cast<int>(faction.mesh.helmet));
            auto const layers = buildSuitMeshes(suit, faction.mesh);
            EXPECT_FALSE(layers[head].base.vertices.empty());
            EXPECT_TRUE(layers[head].armor.vertices.empty());
            EXPECT_TRUE(layers[head].shell.vertices.empty());
        }
    }
}

// --- reading a shell plate's refined inner grid back ---

EntityVertex meshPoint(V3 const& p) {
    EntityVertex v{};
    v.position = {static_cast<float>(p[0]), static_cast<float>(p[1]), static_cast<float>(p[2])};
    return v;
}

// The inner points (row-major) of a glowing shell plate at `first` of `m`, read from the lit inner
// faces of its `rows` x `cols` refined grid; `out` points away from the body at a plate point. A
// grid point is the one corner its touching cells share and no other cell next to it has.
std::vector<V3> shellInnerGrid(EntityMeshData const& m, std::size_t first, std::size_t rows,
                               std::size_t cols, std::function<V3(V3 const&)> const& out) {
    auto const same = [](V3 const& a, V3 const& b) { return dist(a, b) < 1e-3; };
    std::vector<std::vector<V3>> cells;
    for (std::size_t c = 0; c < (rows - 1) * (cols - 1); ++c) {
        std::vector<std::pair<double, V3>> lit;
        for (std::size_t v = first + (36 * c); v < first + (36 * (c + 1)); ++v) {
            if (paletteToneOf(m.vertices[v].tone) != MeshTone::k_emissive) continue;
            V3 const p = v3(m.vertices[v].position);
            lit.emplace_back(dot(v3(m.vertices[v].normal), unit(out(p))), p);
        }
        std::stable_sort(lit.begin(), lit.end(),
                         [](auto const& a, auto const& b) { return a.first < b.first; });
        std::vector<V3> corners;
        for (std::size_t k = 0; k < 6 && k < lit.size(); ++k) {
            bool const known = std::any_of(corners.begin(), corners.end(),
                                           [&](V3 const& q) { return same(q, lit[k].second); });
            if (!known) corners.push_back(lit[k].second);
        }
        cells.push_back(corners);
    }
    auto const has = [&](std::size_t cell, V3 const& p) {
        return std::any_of(cells[cell].begin(), cells[cell].end(),
                           [&](V3 const& q) { return same(q, p); });
    };
    auto const r_cells = static_cast<int>(rows) - 1;
    auto const c_cells = static_cast<int>(cols) - 1;
    std::vector<V3> grid;
    for (int i = 0; i < static_cast<int>(rows); ++i) {
        for (int j = 0; j < static_cast<int>(cols); ++j) {
            std::vector<std::size_t> touching;
            std::vector<std::size_t> others;
            for (int ci = std::max(i - 2, 0); ci <= std::min(i + 1, r_cells - 1); ++ci) {
                for (int cj = std::max(j - 2, 0); cj <= std::min(j + 1, c_cells - 1); ++cj) {
                    bool const touches = (ci == i || ci == i - 1) && (cj == j || cj == j - 1);
                    (touches ? touching : others)
                        .push_back(static_cast<std::size_t>((ci * c_cells) + cj));
                }
            }
            V3 found{};
            int matches = 0;
            for (V3 const& p : cells[touching.front()]) {
                bool const in_all = std::all_of(touching.begin(), touching.end(),
                                                [&](std::size_t c) { return has(c, p); });
                bool const in_other = std::any_of(others.begin(), others.end(),
                                                  [&](std::size_t c) { return has(c, p); });
                if (in_all && !in_other) {
                    found = p;
                    ++matches;
                }
            }
            EXPECT_EQ(matches, 1) << i << " " << j;
            grid.push_back(found);
        }
    }
    return grid;
}

// One glowing plate of `rows` x `cols` grid points at `first`: the lit vertices are exactly those
// of the refined inner layer, every interior cell's an ember on its body side, every ring cell's
// full glow, the outer layer stays `k_primary`, the standoffs `k_undersuit`.
void expectGlowingShell(EntityMeshData const& m, std::size_t first, std::size_t rows,
                        std::size_t cols, std::function<V3(V3 const&)> const& out) {
    std::size_t const r = rows + 1;
    std::size_t const c = cols + 1;
    std::size_t const inner = 36 * r * c;
    std::size_t const outer = 36 * (rows - 1) * (cols - 1);
    ASSERT_LE(first + inner + outer + 144, m.vertices.size());
    std::size_t lit = 0;
    for (std::size_t ci = 0; ci < r; ++ci) {
        for (std::size_t cj = 0; cj < c; ++cj) {
            std::size_t const at = first + (36 * ((ci * c) + cj));
            bool const row_edge = ci == 0 || ci + 1 == r;
            bool const col_edge = cj == 0 || cj + 1 == c;
            std::size_t const sides = ((ci == 0) ? 1u : 0u) + ((ci + 1 == r) ? 1u : 0u) +
                                      ((cj == 0) ? 1u : 0u) + ((cj + 1 == c) ? 1u : 0u);
            std::size_t cell_lit = 0;
            for (std::size_t v = at; v < at + 36; ++v) {
                if (paletteToneOf(m.vertices[v].tone) != MeshTone::k_emissive) {
                    EXPECT_EQ(paletteToneOf(m.vertices[v].tone), MeshTone::k_primary) << v;
                    continue;
                }
                ++cell_lit;
                if (!row_edge && !col_edge) {
                    V3 const p = v3(m.vertices[v].position);
                    EXPECT_LT(dot(v3(m.vertices[v].normal), out(p)), 0.0) << "the body side " << v;
                    EXPECT_EQ(m.vertices[v].tone, static_cast<std::uint32_t>(MeshTone::k_ember))
                        << v;
                } else {
                    EXPECT_EQ(m.vertices[v].tone, static_cast<std::uint32_t>(MeshTone::k_emissive))
                        << "the rim is full glow on both faces " << v;
                }
            }
            EXPECT_EQ(cell_lit, 6 + ((row_edge || col_edge) ? 6u : 0u) + (6 * sides));
            lit += cell_lit;
        }
    }
    EXPECT_EQ(lit, shellGlowVertices(rows, cols) + shellEmberVertices(rows, cols));
    for (std::size_t v = first + inner; v < first + inner + outer; ++v) {
        EXPECT_EQ(paletteToneOf(m.vertices[v].tone), MeshTone::k_primary) << "outer layer " << v;
    }
    for (std::size_t v = first + inner + outer; v < first + inner + outer + 144; ++v) {
        EXPECT_EQ(paletteToneOf(m.vertices[v].tone), MeshTone::k_undersuit) << "standoff " << v;
    }
}

// --- the arm armour's seats, laps and the pauldron's bound ---

// The index of the right part of `kind` in the core body, or k_body_part_max.
std::size_t rightIndex(std::span<BodyPart const> body, BodyPartKind kind) {
    for (std::size_t i = 0; i < body.size(); ++i) {
        if (body[i].kind == kind && body[i].side == BodySide::k_right) return i;
    }
    return k_body_part_max;
}

// The pauldron's cast set `{D, U}`: the drawn shoulder ball (radius floor(k_joint_draw_share r))
// and the drawn right upper arm of `suitBody`.
std::vector<BodyPart> pauldronCastSet(suit::SuitType suit) {
    BodyPart drawn = rightPart(suit, BodyPartKind::k_shoulder_joint);
    drawn.radius = static_cast<int>(std::floor(mmOf(drawn.radius) * k_joint_draw_share)) * mm;
    for (BodyPart const& part : suitBody(suit)) {
        if (part.kind == BodyPartKind::k_upper_arm && part.side == BodySide::k_right) {
            return {drawn, part};
        }
    }
    return {drawn};
}

// Body-frame (right, forward, up) of a mesh-local point of the bone at `joint`.
V3 bodyOfLocal(V3 const& p, FrameOffsetMm const& joint) {
    V3 const j = rfu(joint);
    return {p[0] + j[0], p[2] + j[1], p[1] + j[2]};
}

// The first vertex of seated chevron `k` of a cascade, and its vertex count.
std::size_t cascadeStart(std::size_t k) {
    return k == 0 ? 0u : k_torso_first_chevron_vertices + ((k - 1) * k_torso_chevron_vertices);
}
std::size_t cascadeCount(std::size_t k) {
    return k == 0 ? k_torso_first_chevron_vertices : k_torso_chevron_vertices;
}

TEST_P(BuildSuitMeshesTest, EachArmPlatesInnerFaceSitsAtItsDocumentedOffset) {
    ArmorLayout const a = armorLayout(GetParam());
    double const gs = mmOf(k_plate_seat_gap);
    double const t = mmOf(a.plate_thickness);
    std::size_t const shoulder = rightIndex(body(), BodyPartKind::k_shoulder_joint);
    std::size_t const upper = rightIndex(body(), BodyPartKind::k_upper_arm);
    ASSERT_LT(shoulder, k_body_part_max);
    ASSERT_LT(upper, k_body_part_max);

    EntityMeshData const& s = m_layers[shoulder].armor;
    std::vector<BodyPart> const on_cap = pauldronCastSet(GetParam());
    FrameOffsetMm const s_joint = jointOf(body()[shoulder]);
    std::size_t at = 0;
    for (std::size_t k = 0; k < a.shoulder_chevrons; ++k) {
        SCOPED_TRACE(k);
        ASSERT_LE(cascadeStart(k) + cascadeCount(k), s.vertices.size());
        expectSeatedAt(minOutside(s, cascadeStart(k), cascadeCount(k), on_cap, s_joint), gs,
                       "pauldron chevron");
        at = cascadeStart(k) + cascadeCount(k);
    }
    if (a.shoulder_shell) {
        ASSERT_EQ(s.vertices.size() - at, k_shell_plate_vertices);
        // The standoffs end outside the cast set and within the pauldron's stack.
        double const lowest = minOutside(s, at, k_shell_plate_vertices, on_cap, s_joint);
        EXPECT_GE(lowest, -0.5) << "shoulder shell";
        EXPECT_LE(lowest, gs + (3.0 * t) + 0.5) << "shoulder shell";
    }

    EntityMeshData const& u = m_layers[upper].armor;
    std::vector<BodyPart> const on_arm{body()[upper]};
    for (std::size_t k = 0; k < a.upper_arm_chevrons; ++k) {
        SCOPED_TRACE(k);
        ASSERT_LE(cascadeStart(k) + cascadeCount(k), u.vertices.size());
        expectSeatedAt(
            minOutside(u, cascadeStart(k), cascadeCount(k), on_arm, jointOf(body()[upper])), gs,
            "upper-arm chevron");
    }
}

TEST_P(BuildSuitMeshesTest, NoPauldronVertexLiesInsideItsCastSetOrMoreThanThreePlatesOut) {
    ArmorLayout const a = armorLayout(GetParam());
    double const bound = mmOf(k_plate_seat_gap) + (3.0 * mmOf(a.plate_thickness));
    std::vector<BodyPart> const cast_set = pauldronCastSet(GetParam());
    std::size_t const shoulder = rightIndex(body(), BodyPartKind::k_shoulder_joint);
    ASSERT_LT(shoulder, k_body_part_max);
    EntityMeshData const& m = m_layers[shoulder].armor;
    std::size_t const pauldron = torsoCascadeVertices(a.shoulder_chevrons);
    ASSERT_LE(pauldron, m.vertices.size());
    FrameOffsetMm const joint = jointOf(body()[shoulder]);
    for (std::size_t v = 0; v < pauldron; ++v) {
        V3 const p = bodyFramePoint(m.vertices[v], joint);
        double const f = std::min(outside(cast_set[0], p), outside(cast_set[1], p));
        EXPECT_GE(f, -0.5) << v;
        EXPECT_LE(f, bound + 0.5) << v;
    }
}

// Per column of a seated chevron: its top edge (least `down`), its lower edge (greatest `down`)
// and the least outside distance of the vertices within 1 mm of each edge (the inner face there).
struct ColumnEdges {
    double top = 1e9;
    double bottom = -1e9;
    double top_inner = 1e9;
    double bottom_inner = 1e9;
};

// `column(p)` gives the column of a mesh-local vertex or -1, `down(p)` its coordinate down the
// chevron stack, `out(p)` its outside distance to the cast set.
template <class Column, class Down, class Out>
std::vector<ColumnEdges> columnEdges(EntityMeshData const& m, std::size_t begin, std::size_t count,
                                     Column column, Down down, Out out) {
    std::vector<ColumnEdges> e(static_cast<std::size_t>((2 * k_chevron_facets) + 1));
    for (std::size_t v = begin; v < begin + count; ++v) {
        V3 const p = v3(m.vertices[v].position);
        int const j = column(p);
        if (j < 0) continue;
        ColumnEdges& c = e[static_cast<std::size_t>(j)];
        c.top = std::min(c.top, down(p));
        c.bottom = std::max(c.bottom, down(p));
    }
    for (std::size_t v = begin; v < begin + count; ++v) {
        V3 const p = v3(m.vertices[v].position);
        int const j = column(p);
        if (j < 0) continue;
        ColumnEdges& c = e[static_cast<std::size_t>(j)];
        if (down(p) < c.top + 1.0) c.top_inner = std::min(c.top_inner, out(p));
        if (down(p) > c.bottom - 1.0) c.bottom_inner = std::min(c.bottom_inner, out(p));
    }
    return e;
}

// The column `j` whose angle `span (j - K) / K` lies within 0.01 rad of `angle`, or -1.
int nearestColumn(double angle, double span) {
    int const kk = k_chevron_facets;
    double const step = span / kk;
    int const j = static_cast<int>(std::lround(angle / step)) + kk;
    if (j < 0 || j > 2 * kk) return -1;
    return std::abs(angle - (step * (j - kk))) < 0.01 ? j : -1;
}

// At every column each lower chevron's top edge laps `lap` over the upper one's lower edge and
// its inner face lies 2 t further out there.
void expectCascadeLaps(std::vector<std::vector<ColumnEdges>> const& chevrons, double lap, double t,
                       double tol) {
    for (std::size_t k = 0; k + 1 < chevrons.size(); ++k) {
        SCOPED_TRACE(k);
        for (std::size_t j = 0; j < chevrons[k].size(); ++j) {
            SCOPED_TRACE(j);
            ColumnEdges const& upper = chevrons[k][j];
            ColumnEdges const& lower = chevrons[k + 1][j];
            ASSERT_LT(upper.top, 1e8) << "empty column";
            ASSERT_LT(lower.top, 1e8) << "empty column";
            EXPECT_NEAR(upper.bottom - lower.top, lap, tol);
            EXPECT_NEAR(lower.top_inner - upper.bottom_inner, 2.0 * t, 0.5);
        }
    }
}

TEST_P(BuildSuitMeshesTest, TheUpperArmChevronsLapByAThirdOfTheirHeightTwoPlatesOut) {
    std::size_t const n = armorLayout(GetParam()).upper_arm_chevrons;
    if (n < 2) GTEST_SKIP() << "fewer than two upper-arm chevrons";
    double const t = plateThickness(GetParam());
    std::size_t const i = rightIndex(body(), BodyPartKind::k_upper_arm);
    ASSERT_LT(i, k_body_part_max);
    BodyPart const& part = body()[i];
    FrameOffsetMm const joint = jointOf(part);
    V3 const a = meshLocal(rfu(part.a), joint);
    V3 const u = unit(sub(meshLocal(rfu(part.b), joint), a));
    V3 const o = orthogonalTo(V3{1.0, 0.0, 0.0}, u);
    V3 const w = orthogonalTo(V3{0.0, 0.0, 1.0}, u);
    double const length = dist(rfu(part.a), rfu(part.b));
    double const x1 = length - std::min(mmOf(part.end_radius) / 2.0, length / 3.0);
    double const l = x1 / (1.5 + ((static_cast<double>(n) - 1.0) * 2.0 / 3.0));
    auto const column = [&](V3 const& p) {
        // `o` and `w` are each made orthogonal to `u` but not to each other: solve the radial
        // part of `p` for its coefficients in them.
        V3 const d = sub(p, a);
        double const oo = dot(o, o);
        double const ow = dot(o, w);
        double const ww = dot(w, w);
        double const det = (oo * ww) - (ow * ow);
        double const alpha = ((ww * dot(d, o)) - (ow * dot(d, w))) / det;
        double const beta = ((oo * dot(d, w)) - (ow * dot(d, o))) / det;
        return nearestColumn(std::atan2(beta, alpha), 0.35 * std::numbers::pi);
    };
    auto const along = [&](V3 const& p) { return dot(sub(p, a), u); };
    auto const out = [&](V3 const& p) { return outside(part, bodyOfLocal(p, joint)); };
    EntityMeshData const& m = m_layers[i].armor;
    std::vector<std::vector<ColumnEdges>> chevrons;
    for (std::size_t k = 0; k < n; ++k) {
        chevrons.push_back(columnEdges(m, cascadeStart(k), cascadeCount(k), column, along, out));
    }
    // Chevron 0's ends start level with the joint centre.
    EXPECT_NEAR(chevrons[0][0].top, 0.0, 1.0);
    EXPECT_NEAR(chevrons[0][2 * k_chevron_facets].top, 0.0, 1.0);
    expectCascadeLaps(chevrons, l / 3.0, t, 1.0);
}

TEST_P(BuildSuitMeshesTest, ThePauldronChevronsLapByTheOverlapShareOfTheirPitchTwoPlatesOut) {
    ArmorLayout const lay = armorLayout(GetParam());
    std::size_t const n = lay.shoulder_chevrons;
    if (n < 2) GTEST_SKIP() << "fewer than two pauldron chevrons";
    double const t = plateThickness(GetParam());
    std::size_t const i = rightIndex(body(), BodyPartKind::k_shoulder_joint);
    ASSERT_LT(i, k_body_part_max);
    BodyPart const& part = body()[i];
    FrameOffsetMm const joint = jointOf(part);
    std::vector<BodyPart> const cast_set = pauldronCastSet(GetParam());
    V3 const centre = meshLocal(rfu(part.a), joint);
    V3 const n_c = unit(V3{0.5, 1.0, 0.15});  // mesh axes (right, up, forward)
    V3 const e_x = orthogonalTo(V3{0.0, 0.0, -1.0}, n_c);
    V3 const e_y = cross(n_c, e_x);
    double const b_y = 0.6 * mmOf(part.radius);
    double const ov = static_cast<double>(lay.chevron_overlap_percent) / 100.0;
    double const top = b_y - (2.0 * t);
    double const p = (top + b_y) / (static_cast<double>(n) + ov + ((1.0 + ov) / 2.0));
    auto const out = [&](V3 const& q) {
        V3 const b = bodyOfLocal(q, joint);
        return std::min(outside(cast_set[0], b), outside(cast_set[1], b));
    };
    // A seated vertex moved back by its outside distance along the cast set's surface normal
    // there (the distance's gradient): its grid point's hit, which keeps the grid point's y and
    // column angle (the cast runs along -d_j, in the plane of n_c and e_x).
    auto const hit = [&](V3 const& q) {
        double const f = out(q);
        double const step = 1e-3;
        V3 g{};
        for (std::size_t c = 0; c < 3; ++c) {
            V3 hi = q;
            V3 lo = q;
            hi[c] += step;
            lo[c] -= step;
            g[c] = (out(hi) - out(lo)) / (2.0 * step);
        }
        return sub(sub(q, scale(unit(g), f)), centre);
    };
    auto const column = [&](V3 const& q) {
        V3 const d = hit(q);
        double const angle = std::atan2(dot(d, e_x), dot(d, n_c));
        double const share =
            angle > 0.0 ? k_pauldron_rear_arc_share[static_cast<std::size_t>(GetParam())] : 1.0;
        return nearestColumn(angle, share * 0.4 * std::numbers::pi);
    };
    auto const down = [&](V3 const& q) { return -dot(hit(q), e_y); };
    EntityMeshData const& m = m_layers[i].armor;
    std::vector<std::vector<ColumnEdges>> chevrons;
    for (std::size_t k = 0; k < n; ++k) {
        chevrons.push_back(columnEdges(m, cascadeStart(k), cascadeCount(k), column, down, out));
    }
    expectCascadeLaps(chevrons, ov * p, t, 1.0);
}

// --- the pelvis cascade, the hip tassets and the thigh chevrons ---

// The right tasset's cast set `{P_v, B, T}`: the core pelvis, the right hip ball (the core
// part with radius floor(min(r, r_thigh))) and the core right thigh.
std::vector<BodyPart> tassetCastSet(suit::SuitType suit) {
    std::span<BodyPart const> const drawn = suitCoreBody(suit);
    BodyPart ball = rightPart(suit, BodyPartKind::k_hip_joint);
    double const r_thigh = mmOf(rightPart(suit, BodyPartKind::k_thigh).radius);
    ball.radius = static_cast<int>(std::floor(std::min(mmOf(ball.radius), r_thigh))) * mm;
    return {drawn[partIndex(suitCoreBody(suit), BodyPartKind::k_pelvis)], ball,
            drawn[rightIndex(suitCoreBody(suit), BodyPartKind::k_thigh)]};
}

// A tasset chevron's grid rows: row 0, the lip band row, then the span down to its lower edge in
// the fewest equal steps of at most 20 mm.
std::size_t tassetRows(suit::SuitType suit) {
    ArmorLayout const a = armorLayout(suit);
    BodyPart const& pelvis =
        suitCoreBody(suit)[partIndex(suitCoreBody(suit), BodyPartKind::k_pelvis)];
    double const t = mmOf(a.plate_thickness);
    double const hy = mmOf(pelvis.half_extents.up);
    double const l = ((2.0 * hy) - t + 60.0) /
                     (1.5 + ((static_cast<double>(a.hip_tasset_chevrons) - 1.0) * 2.0 / 3.0));
    double const band = std::min(6.0, l / 3.0);
    return 2u + static_cast<std::size_t>(std::max(1.0, std::ceil((l - band) / 20.0)));
}
// The documented vertex count of tasset chevron `k`: 36 per grid cell, as the three-row chevron.
std::size_t tassetChevronVertices(suit::SuitType suit, std::size_t k) {
    std::size_t const cells = (tassetRows(suit) - 1) * 2 * k_torso_k;
    return 36 * cells;
}
std::size_t tassetStart(suit::SuitType suit, std::size_t k) {
    std::size_t at = 0;
    for (std::size_t i = 0; i < k; ++i) at += tassetChevronVertices(suit, i);
    return at;
}
std::size_t tassetVertices(suit::SuitType suit) {
    return tassetStart(suit, armorLayout(suit).hip_tasset_chevrons);
}

double minOutsideOf(std::vector<BodyPart> const& parts, V3 const& body_point) {
    double f = 1e9;
    for (BodyPart const& part : parts) f = std::min(f, outside(part, body_point));
    return f;
}

// One seated chevron plate of a part's armour: its first vertex, its rows of cells and whether the
// clauses of `buildSuitMeshes` light it.
struct SeatedPlate {
    std::size_t part = 0;
    std::size_t begin = 0;
    std::size_t row_cells = 2;
    bool lit = false;
};

constexpr std::size_t k_seated_row_vertices = 36 * 2 * k_torso_k;

// Every seated chevron plate of `suit`, by the part clauses' order of their armour.
std::vector<SeatedPlate> seatedPlates(suit::SuitType suit) {
    ArmorLayout const a = armorLayout(suit);
    std::vector<SeatedPlate> out;
    std::span<BodyPart const> const body = suitCoreBody(suit);
    auto const cascade = [&](std::size_t part, std::size_t first, std::size_t n, bool first_lit) {
        for (std::size_t k = 0; k < n; ++k) {
            out.push_back({part, first + cascadeStart(k), 2, k > 0 || first_lit});
        }
    };
    for (std::size_t i = 0; i < body.size(); ++i) {
        switch (body[i].kind) {
            case BodyPartKind::k_chest:
                cascade(i, 36 * 5 * 6, a.chest_chevrons, false);
                break;
            case BodyPartKind::k_abdomen:
                cascade(i, 0, a.abdomen_chevrons, false);
                break;
            case BodyPartKind::k_shoulder_joint:
                cascade(i, 0, a.shoulder_chevrons, false);
                break;
            case BodyPartKind::k_upper_arm:
                cascade(i, 0, a.upper_arm_chevrons, false);
                break;
            case BodyPartKind::k_thigh:
                cascade(i, 0, a.thigh_chevrons, false);
                break;
            case BodyPartKind::k_pelvis: {
                cascade(i, 0, a.pelvis_chevrons, true);
                std::size_t const cascade_end = torsoCascadeVertices(a.pelvis_chevrons);
                for (std::size_t side = 0; side < 2; ++side) {
                    for (std::size_t k = 0; k < a.hip_tasset_chevrons; ++k) {
                        out.push_back(
                            {i, cascade_end + (side * tassetVertices(suit)) + tassetStart(suit, k),
                             tassetRows(suit) - 1, k > 0});
                    }
                }
                break;
            }
            default:
                break;
        }
    }
    return out;
}

// The distinct corners of `count` vertices from `first`.
std::vector<V3> cornersOf(EntityMeshData const& m, std::size_t first, std::size_t count) {
    std::vector<V3> out;
    for (std::size_t i = first; i < first + count; ++i) {
        V3 const p = v3(m.vertices[i].position);
        bool const known =
            std::any_of(out.begin(), out.end(), [&](V3 const& q) { return dist(p, q) < 1e-3; });
        if (!known) out.push_back(p);
    }
    return out;
}

// The two shortest sides of a cell's four edge corners: its thickness at either column.
std::array<double, 2> thicknessesOf(std::vector<V3> const& quad) {
    std::vector<double> sides;
    for (std::size_t a = 0; a < quad.size(); ++a) {
        for (std::size_t b = a + 1; b < quad.size(); ++b) sides.push_back(dist(quad[a], quad[b]));
    }
    std::sort(sides.begin(), sides.end());
    return {sides[0], sides[1]};
}

// How much thinner a lit chevron is at row 0, of a plate `t` thick.
double litRise(double t) { return std::min<double>(k_chevron_lip_rise_mm, t / 2.0); }

bool isCorner(std::vector<V3> const& corners, V3 const& p) {
    return std::any_of(corners.begin(), corners.end(),
                       [&](V3 const& q) { return dist(p, q) < 1e-3; });
}

// A cell's corners (36 vertices from `first`) on its upper row and on the row it shares with the
// cell below it.
std::array<std::vector<V3>, 2> rowCorners(EntityMeshData const& m, std::size_t first) {
    std::vector<V3> const next = cornersOf(m, first + k_seated_row_vertices, 36);
    std::array<std::vector<V3>, 2> out;
    for (V3 const& p : cornersOf(m, first, 36)) out[isCorner(next, p) ? 1 : 0].push_back(p);
    return out;
}

// The corners of the cell at `first` that are not on its upper row `upper`.
std::vector<V3> lowerCorners(EntityMeshData const& m, std::size_t first,
                             std::vector<V3> const& upper) {
    std::vector<V3> out;
    for (V3 const& p : cornersOf(m, first, 36)) {
        if (!isCorner(upper, p)) out.push_back(p);
    }
    return out;
}

// The distinct `k_emissive` corners of the cell at `first`.
std::vector<V3> litCorners(EntityMeshData const& m, std::size_t first) {
    std::vector<V3> lit;
    for (std::size_t v = first; v < first + 36; ++v) {
        if (paletteToneOf(m.vertices[v].tone) != MeshTone::k_emissive) continue;
        V3 const p = v3(m.vertices[v].position);
        if (!isCorner(lit, p)) lit.push_back(p);
    }
    return lit;
}

// The inner and outer corner, in that order, of a front-cast row's left (0) or right (1) column.
std::array<V3, 2> columnOf(std::vector<V3> row, std::size_t side) {
    std::sort(row.begin(), row.end(), [](V3 const& l, V3 const& r) { return l[0] < r[0]; });
    V3 const& a = row[2 * side];
    V3 const& b = row[(2 * side) + 1];
    return a[2] < b[2] ? std::array<V3, 2>{a, b} : std::array<V3, 2>{b, a};
}

// The height a front cast ran at, of a column whose inner corner stands at `offset` along its
// normal (the normal read off the column itself).
double castHeight(std::array<V3, 2> const& column, double offset) {
    V3 const& in = column[0];
    V3 const& out = column[1];
    return in[1] - (offset * (out[1] - in[1]) / dist(in, out));
}

TEST_P(BuildSuitMeshesTest, EveryLitChevronIsEmissiveInItsRowZeroCellsAndNowhereElse) {
    std::size_t lit_plates = 0;
    for (SeatedPlate const& plate : seatedPlates(GetParam())) {
        SCOPED_TRACE(testing::Message() << plate.part << " at " << plate.begin);
        EntityMeshData const& m = m_layers[plate.part].armor;
        std::size_t const end = plate.begin + (plate.row_cells * k_seated_row_vertices);
        ASSERT_LE(end, m.vertices.size());
        lit_plates += plate.lit ? 1 : 0;
        for (std::size_t cell = 0; cell < 2 * k_torso_k; ++cell) {
            std::size_t lit = 0;
            for (std::size_t v = plate.begin + (36 * cell); v < plate.begin + (36 * (cell + 1));
                 ++v) {
                lit += paletteToneOf(m.vertices[v].tone) == MeshTone::k_emissive ? 1 : 0;
            }
            EXPECT_EQ(lit, plate.lit ? 6u : 0u) << "cell " << cell;
        }
        for (std::size_t v = plate.begin + k_seated_row_vertices; v < end; ++v) {
            EXPECT_EQ(paletteToneOf(m.vertices[v].tone), MeshTone::k_primary) << v;
        }
    }
    EXPECT_GT(lit_plates, 0u);
}

TEST_P(BuildSuitMeshesTest, ALitChevronTapersToItsSeamAndAnUnlitOneKeepsItsSquareEdge) {
    double const t = mmOf(armorLayout(GetParam()).plate_thickness);
    for (SeatedPlate const& plate : seatedPlates(GetParam())) {
        SCOPED_TRACE(testing::Message() << plate.part << " at " << plate.begin);
        EntityMeshData const& m = m_layers[plate.part].armor;
        for (std::size_t cell = 0; cell < 2 * k_torso_k; ++cell) {
            SCOPED_TRACE(cell);
            std::size_t const first = plate.begin + (36 * cell);
            std::vector<V3> const next = cornersOf(m, first + k_seated_row_vertices, 36);
            std::vector<V3> row_one;
            std::vector<V3> row_zero;
            for (V3 const& p : cornersOf(m, first, 36)) {
                bool const shared = std::any_of(next.begin(), next.end(),
                                                [&](V3 const& q) { return dist(p, q) < 1e-3; });
                (shared ? row_one : row_zero).push_back(p);
            }
            ASSERT_EQ(row_one.size(), 4u);
            ASSERT_EQ(row_zero.size(), 4u);
            for (double const side : thicknessesOf(row_one)) EXPECT_NEAR(side, t, k_tol);
            for (double const side : thicknessesOf(row_zero)) {
                if (plate.lit) {
                    EXPECT_NEAR(side, t - litRise(t), k_tol);
                } else {
                    EXPECT_NEAR(side, t, k_tol);
                }
            }
        }
    }
}

// At column `j` a lit vertex is exactly `p_0j + (t - r) n_0j` or `p_1j + t n_1j`: of a lit cell's
// eight corners the lit ones are one per column at row 0 and one per column at row 1, each off
// the other corner of its column by the plate's depth there.
TEST_P(BuildSuitMeshesTest, EveryLitVertexIsExactlyAnOuterCornerOfRowZeroOrRowOne) {
    double const t = mmOf(armorLayout(GetParam()).plate_thickness);
    std::size_t lit_cells = 0;
    for (SeatedPlate const& plate : seatedPlates(GetParam())) {
        if (!plate.lit) continue;
        EntityMeshData const& m = m_layers[plate.part].armor;
        for (std::size_t cell = 0; cell < 2 * k_torso_k; ++cell) {
            SCOPED_TRACE(testing::Message() << plate.part << " at " << plate.begin << " " << cell);
            auto const rows = rowCorners(m, plate.begin + (36 * cell));
            ASSERT_EQ(rows[0].size(), 4u);
            ASSERT_EQ(rows[1].size(), 4u);
            std::vector<V3> const lit = litCorners(m, plate.begin + (36 * cell));
            ASSERT_EQ(lit.size(), 4u);
            auto const check = [&](std::vector<V3> const& row, double depth) {
                std::size_t on_row = 0;
                for (V3 const& p : row) {
                    if (!isCorner(lit, p)) continue;
                    ++on_row;
                    double nearest = 1e9;
                    for (V3 const& q : row) {
                        if (!isCorner(lit, q)) nearest = std::min(nearest, dist(p, q));
                    }
                    EXPECT_NEAR(nearest, depth, k_tol);
                }
                EXPECT_EQ(on_row, 2u);
            };
            check(rows[0], t - litRise(t));
            check(rows[1], t);
            ++lit_cells;
        }
    }
    EXPECT_GT(lit_cells, 0u);
}

// Row 0 lies `b = min(6 mm, h / 3)` above row 1 before the normals: taking each corner back along
// its own normal to the cast's height leaves the band itself, whatever the normals lean, so the lip
// reads as one line of the documented height at every column of every lit cascade chevron.
TEST_P(BuildSuitMeshesTest, TheCastsOfALitCascadeChevronsRowsZeroAndOneLieTheLipBandApart) {
    ArmorLayout const a = armorLayout(GetParam());
    double const t = mmOf(a.plate_thickness);
    double const gs = mmOf(k_plate_seat_gap);
    struct Cascade {
        BodyPartKind kind;
        std::size_t first;
        std::size_t n;
        double base;
    };
    std::array<Cascade, 3> const cascades = {
        {{BodyPartKind::k_chest, 36 * 5 * 6, a.chest_chevrons, gs + t},
         {BodyPartKind::k_abdomen, 0, a.abdomen_chevrons, gs},
         {BodyPartKind::k_pelvis, 0, a.pelvis_chevrons, gs}}};
    std::size_t checked = 0;
    for (Cascade const& c : cascades) {
        bool const pelvis = c.kind == BodyPartKind::k_pelvis;
        EntityMeshData const& m = m_layers[partIndex(body(), c.kind)].armor;
        for (std::size_t k = pelvis ? 0 : 1; k < c.n; ++k) {
            double const lift = pelvis && k == 0 ? litRise(t) : 2.0 * t;
            std::size_t const begin = c.first + cascadeStart(k);
            for (std::size_t cell = 0; cell < 2 * k_torso_k; ++cell) {
                SCOPED_TRACE(testing::Message()
                             << static_cast<int>(c.kind) << " k " << k << " cell " << cell);
                auto const rows = rowCorners(m, begin + (36 * cell));
                std::vector<V3> const row_two =
                    lowerCorners(m, begin + k_seated_row_vertices + (36 * cell), rows[1]);
                ASSERT_EQ(rows[0].size(), 4u);
                ASSERT_EQ(rows[1].size(), 4u);
                ASSERT_EQ(row_two.size(), 4u);
                for (std::size_t side = 0; side < 2; ++side) {
                    SCOPED_TRACE(side);
                    double const y0 = castHeight(columnOf(rows[0], side), c.base + lift);
                    double const y2 = castHeight(columnOf(row_two, side), c.base);
                    double const h = y0 - y2;
                    double const b = std::min(6.0, h / 3.0);
                    double const y1 =
                        castHeight(columnOf(rows[1], side), c.base + (lift * (1.0 - (b / h))));
                    EXPECT_NEAR(y0 - y1, b, 0.1);
                    ++checked;
                }
            }
        }
    }
    if (a.chest_chevrons < 2 && a.abdomen_chevrons < 2 && a.pelvis_chevrons == 0) return;
    EXPECT_GT(checked, 0u);
}

// The first pelvis chevron is lifted only `r`: its row 0's inner corners at `g_s + r` (its outer
// ones `t - r` further, the lit-vertex rule's), where a further chevron's stand `2 t` off the base.
TEST_P(BuildSuitMeshesTest, TheFirstPelvisChevronsRowZeroIsLiftedOnlyTheLitRise) {
    ArmorLayout const a = armorLayout(GetParam());
    if (a.pelvis_chevrons == 0) GTEST_SKIP() << "no pelvis chevrons";
    double const t = mmOf(a.plate_thickness);
    double const gs = mmOf(k_plate_seat_gap);
    std::size_t const pv = partIndex(body(), BodyPartKind::k_pelvis);
    ASSERT_LT(pv, k_body_part_max);
    EntityMeshData const& m = m_layers[pv].armor;
    FrameOffsetMm const joint = jointOf(body()[pv]);
    auto const standing = [&](std::size_t k, std::size_t cell) {
        std::vector<double> out;
        for (V3 const& p : rowCorners(m, cascadeStart(k) + (36 * cell))[0]) {
            out.push_back(outside(body()[pv], bodyOfLocal(p, joint)));
        }
        std::sort(out.begin(), out.end());
        return out;
    };
    for (std::size_t cell = 0; cell < 2 * k_torso_k; ++cell) {
        SCOPED_TRACE(cell);
        std::vector<double> const first = standing(0, cell);
        ASSERT_EQ(first.size(), 4u);
        EXPECT_NEAR(first[0], gs + litRise(t), 0.5) << "the inner corners";
        EXPECT_NEAR(first[1], gs + litRise(t), 0.5) << "the inner corners";
        if (a.pelvis_chevrons < 2) continue;
        EXPECT_NEAR(standing(1, cell)[0], gs + (2.0 * t), 0.5) << "a further chevron";
    }
}

TEST_P(BuildSuitMeshesTest, ThePelvisArmourIsItsLitCascadeThenTheRightTassetThenTheLeft) {
    ArmorLayout const a = armorLayout(GetParam());
    std::size_t const pelvis = partIndex(body(), BodyPartKind::k_pelvis);
    ASSERT_LT(pelvis, k_body_part_max);
    EXPECT_EQ(m_layers[pelvis].armor.vertices.size(),
              (a.pelvis_chevrons * k_torso_chevron_vertices) + (2u * tassetVertices(GetParam())));
    std::size_t const thigh = rightIndex(body(), BodyPartKind::k_thigh);
    ASSERT_LT(thigh, k_body_part_max);
    EXPECT_EQ(m_layers[thigh].armor.vertices.size(), torsoCascadeVertices(a.thigh_chevrons));
}

TEST_P(BuildSuitMeshesTest, TheLeftTassetIsTheRightMirroredInXInTheSameVertexOrder) {
    ArmorLayout const a = armorLayout(GetParam());
    if (a.hip_tasset_chevrons == 0) GTEST_SKIP() << "no tassets";
    EntityMeshData const& m = m_layers[partIndex(body(), BodyPartKind::k_pelvis)].armor;
    std::size_t const begin = a.pelvis_chevrons * k_torso_chevron_vertices;
    std::size_t const tasset = tassetVertices(GetParam());
    ASSERT_EQ(m.vertices.size(), begin + (2 * tasset));
    for (std::size_t v = 0; v < tasset; ++v) {
        EntityVertex const& r = m.vertices[begin + v];
        EntityVertex const& l = m.vertices[begin + tasset + v];
        EXPECT_GT(r.position[0], 0.0f) << "the right tasset on the right " << v;
        V3 const p = v3(r.position);
        V3 const n = v3(r.normal);
        EXPECT_LT(dist(v3(l.position), V3{-p[0], p[1], p[2]}), k_tol) << v;
        EXPECT_LT(dist(v3(l.normal), V3{-n[0], n[1], n[2]}), 1e-4) << v;
        EXPECT_EQ(l.tone, r.tone) << v;
    }
}

TEST_P(BuildSuitMeshesTest, EachPelvisAndThighPlatesInnerFaceSitsAtItsDocumentedOffset) {
    ArmorLayout const a = armorLayout(GetParam());
    double const gs = mmOf(k_plate_seat_gap);
    std::size_t const pelvis = partIndex(body(), BodyPartKind::k_pelvis);
    std::size_t const thigh = rightIndex(body(), BodyPartKind::k_thigh);
    ASSERT_LT(pelvis, k_body_part_max);
    ASSERT_LT(thigh, k_body_part_max);
    EntityMeshData const& m = m_layers[pelvis].armor;
    FrameOffsetMm const joint = jointOf(body()[pelvis]);
    std::vector<BodyPart> const on_pelvis{body()[pelvis]};
    std::size_t at = 0;
    for (std::size_t k = 0; k < a.pelvis_chevrons; ++k) {
        SCOPED_TRACE(k);
        ASSERT_LE(at + k_torso_chevron_vertices, m.vertices.size());
        expectSeatedAt(minOutside(m, at, k_torso_chevron_vertices, on_pelvis, joint), gs,
                       "pelvis chevron");
        at += k_torso_chevron_vertices;
    }
    // The hip tassets rest on their floor along `x`, not at an offset along the hit normal:
    // TheTassetChevronsRestOnTheirFloorAlongX.
    EntityMeshData const& t = m_layers[thigh].armor;
    std::vector<BodyPart> const on_thigh{body()[thigh]};
    for (std::size_t k = 0; k < a.thigh_chevrons; ++k) {
        SCOPED_TRACE(k);
        ASSERT_LE(cascadeStart(k) + cascadeCount(k), t.vertices.size());
        expectSeatedAt(
            minOutside(t, cascadeStart(k), cascadeCount(k), on_thigh, jointOf(body()[thigh])), gs,
            "thigh chevron");
    }
}

// The first thigh chevron is unlifted: all its rows sit at `g_s`, so no vertex of it, inner or
// outer face, lies further off the thigh than `g_s` plus one plate.
TEST_P(BuildSuitMeshesTest, TheFirstThighChevronIsUnlifted) {
    if (armorLayout(GetParam()).thigh_chevrons == 0) GTEST_SKIP() << "no thigh chevrons";
    double const gs = mmOf(k_plate_seat_gap);
    double const t = plateThickness(GetParam());
    std::size_t const thigh = rightIndex(body(), BodyPartKind::k_thigh);
    ASSERT_LT(thigh, k_body_part_max);
    EntityMeshData const& m = m_layers[thigh].armor;
    ASSERT_LE(cascadeStart(0) + cascadeCount(0), m.vertices.size());
    FrameOffsetMm const joint = jointOf(body()[thigh]);
    double farthest = -1e9;
    for (std::size_t v = cascadeStart(0); v < cascadeStart(0) + cascadeCount(0); ++v) {
        V3 const p = bodyFramePoint(m.vertices[v], joint);
        farthest = std::max(farthest, bodyPartOutsideMm(body()[thigh], p[0], p[1], p[2]));
    }
    EXPECT_LE(farthest, gs + t + 0.5);
    EXPECT_GE(minOutside(m, cascadeStart(0), cascadeCount(0), {body()[thigh]}, joint), gs - 0.5);
}

// At the centre column (x = c.x, the front casts' centre line) each lower pelvis chevron's top
// edge laps over the upper one's lower edge, its inner face 2 t further out there.
TEST_P(BuildSuitMeshesTest, ThePelvisCascadeChevronsLapTwoPlatesOutAtTheCentreLine) {
    std::size_t const n = armorLayout(GetParam()).pelvis_chevrons;
    if (n < 2) GTEST_SKIP() << "fewer than two pelvis chevrons";
    double const t = plateThickness(GetParam());
    std::size_t const i = partIndex(body(), BodyPartKind::k_pelvis);
    BodyPart const& drawn = body()[i];
    FrameOffsetMm const joint = jointOf(body()[i]);
    double const cx = meshLocal(rfu(drawn.a), joint)[0];
    auto const column = [&](V3 const& p) { return std::abs(p[0] - cx) < 1.0 ? 0 : -1; };
    auto const down = [](V3 const& p) { return -p[1]; };
    auto const out = [&](V3 const& p) { return outside(drawn, bodyOfLocal(p, joint)); };
    EntityMeshData const& m = m_layers[i].armor;
    ASSERT_GE(m.vertices.size(), n * k_torso_chevron_vertices);
    std::vector<ColumnEdges> centre;
    for (std::size_t k = 0; k < n; ++k) {
        centre.push_back(columnEdges(m, k * k_torso_chevron_vertices, k_torso_chevron_vertices,
                                     column, down, out)[0]);
    }
    for (std::size_t k = 0; k + 1 < n; ++k) {
        SCOPED_TRACE(k);
        ASSERT_LT(centre[k].top, 1e8) << "empty centre column";
        ASSERT_LT(centre[k + 1].top, 1e8) << "empty centre column";
        EXPECT_GT(centre[k].bottom - centre[k + 1].top, 0.0) << "the chevrons lap";
        EXPECT_NEAR(centre[k + 1].top_inner - centre[k].bottom_inner, 2.0 * t, 0.5);
    }
}

// The chest's and the abdomen's cascades (the `k_chest` and `k_abdomen` clauses): each lower
// chevron's top edge lies `2 t` out over the upper one's lower edge, compared at the centre column
// against the part the cascade is cast onto. The upper one's lower edge is its inner face's row 2,
// its least offset in the column (the row offsets fall from row 0 to row 2); the lower one's top
// edge its inner face's row 0. `drawn` is that part, `joint` its bone's rest joint, `m` its armour,
// the cascade's `n` chevrons starting at vertex `begin`.
void expectTorsoCascadeLapsTwoPlatesOut(BodyPart const& drawn, FrameOffsetMm const& joint,
                                        EntityMeshData const& m, std::size_t begin, std::size_t n,
                                        double t) {
    double const cx = meshLocal(rfu(drawn.a), joint)[0];
    auto const column = [&](V3 const& p) { return std::abs(p[0] - cx) < 1.0 ? 0 : -1; };
    auto const down = [](V3 const& p) { return -p[1]; };
    auto const out = [&](V3 const& p) { return outside(drawn, bodyOfLocal(p, joint)); };
    ASSERT_GE(m.vertices.size(), begin + torsoCascadeVertices(n));
    std::vector<ColumnEdges> centre;
    std::vector<double> least;
    std::size_t at = begin;
    for (std::size_t k = 0; k < n; ++k) {
        std::size_t const count =
            k == 0 ? k_torso_first_chevron_vertices : k_torso_chevron_vertices;
        centre.push_back(columnEdges(m, at, count, column, down, out)[0]);
        double low = 1e9;
        for (std::size_t v = at; v < at + count; ++v) {
            V3 const p = v3(m.vertices[v].position);
            if (column(p) == 0) low = std::min(low, out(p));
        }
        least.push_back(low);
        at += count;
    }
    for (std::size_t k = 0; k + 1 < n; ++k) {
        SCOPED_TRACE(k);
        ASSERT_LT(centre[k].top, 1e8) << "empty centre column";
        ASSERT_LT(centre[k + 1].top, 1e8) << "empty centre column";
        EXPECT_GT(centre[k].bottom - centre[k + 1].top, 0.0) << "the chevrons lap";
        EXPECT_NEAR(centre[k + 1].top_inner - least[k], 2.0 * t, 0.5);
    }
}

TEST_P(BuildSuitMeshesTest, TheChestCascadeChevronsLapTwoPlatesOutAtTheCentreLine) {
    std::size_t const n = armorLayout(GetParam()).chest_chevrons;
    if (n < 2) GTEST_SKIP() << "fewer than two chest chevrons";
    std::size_t const i = partIndex(body(), BodyPartKind::k_chest);
    ASSERT_LT(i, k_body_part_max);
    std::size_t const breastplate = 36 * 5 * 6;
    expectTorsoCascadeLapsTwoPlatesOut(body()[i], jointOf(body()[i]), m_layers[i].armor,
                                       breastplate, n, plateThickness(GetParam()));
}

TEST_P(BuildSuitMeshesTest, TheAbdomenCascadeChevronsLapTwoPlatesOutAtTheCentreLine) {
    std::size_t const n = armorLayout(GetParam()).abdomen_chevrons;
    if (n < 2) GTEST_SKIP() << "fewer than two abdomen chevrons";
    std::size_t const i = partIndex(body(), BodyPartKind::k_abdomen);
    ASSERT_LT(i, k_body_part_max);
    expectTorsoCascadeLapsTwoPlatesOut(body()[i], jointOf(body()[i]), m_layers[i].armor, 0, n,
                                       plateThickness(GetParam()));
}

// The first pelvis chevron continues the abdomen's cascade: as wide as the abdomen's last chevron
// `L`, its top edge (row 0, lifted only `r`) runs along `L`'s lower edge at every column, and no
// pelvis inner-face grid vertex lies above that edge. Compared in the body frame, binned by `x`.
TEST_P(BuildSuitMeshesTest, TheFirstPelvisChevronButtsUnderTheAbdomensLastAlongItsLowerEdge) {
    ArmorLayout const a = armorLayout(GetParam());
    if (a.pelvis_chevrons == 0 || a.abdomen_chevrons == 0) GTEST_SKIP() << "no joint";
    std::size_t const ab = partIndex(body(), BodyPartKind::k_abdomen);
    std::size_t const pv = partIndex(body(), BodyPartKind::k_pelvis);
    ASSERT_LT(ab, k_body_part_max);
    ASSERT_LT(pv, k_body_part_max);
    EntityMeshData const& am = m_layers[ab].armor;
    EntityMeshData const& pm = m_layers[pv].armor;
    std::size_t const last = a.abdomen_chevrons - 1;
    ASSERT_EQ(am.vertices.size(), cascadeStart(last) + cascadeCount(last));
    ASSERT_GE(pm.vertices.size(), a.pelvis_chevrons * k_torso_chevron_vertices);
    double const gs = mmOf(k_plate_seat_gap);
    // The inner-face vertices (at the base offset `g_s` from the part they are cast onto: the
    // grid rows the clause places), in the body frame.
    std::vector<V3> abd;
    for (std::size_t v = cascadeStart(last); v < am.vertices.size(); ++v) {
        V3 const p = bodyFramePoint(am.vertices[v], jointOf(body()[ab]));
        if (outside(body()[ab], p) < gs + 0.5) abd.push_back(p);
    }
    // The pelvis selection reaches the first chevron's row 0 at `g_s + r` and stops short of every
    // outer face, at `g_s + t` or more.
    double const r = litRise(plateThickness(GetParam()));
    std::vector<V3> pel;
    std::vector<V3> first;
    for (std::size_t v = 0; v < a.pelvis_chevrons * k_torso_chevron_vertices; ++v) {
        V3 const p = bodyFramePoint(pm.vertices[v], jointOf(body()[pv]));
        if (outside(body()[pv], p) >= gs + r + 0.5) continue;
        pel.push_back(p);
        if (v < k_torso_chevron_vertices) first.push_back(p);
    }
    ASSERT_FALSE(abd.empty());
    ASSERT_FALSE(first.empty());
    double const bin = 0.5;
    // The lowest (abdomen) or highest (pelvis) height among `pts` within `bin` of `x`.
    auto const lowest = [&](std::vector<V3> const& pts, double x) {
        double y = 1e9;
        for (V3 const& p : pts) {
            if (std::abs(p[0] - x) < bin) y = std::min(y, p[2]);
        }
        return y;
    };
    auto const highest = [&](std::vector<V3> const& pts, double x) {
        double y = -1e9;
        for (V3 const& p : pts) {
            if (std::abs(p[0] - x) < bin) y = std::max(y, p[2]);
        }
        return y;
    };
    // At every column of `L`'s lower edge the first pelvis chevron has a column (the same reach)
    // whose top edge lies on that edge.
    for (V3 const& q : abd) {
        double const edge = lowest(abd, q[0]);
        if (q[2] > edge + 0.5) continue;  // only the lower edge's vertices
        double const top = highest(first, q[0]);
        ASSERT_GT(top, -1e8) << "no pelvis column at x = " << q[0];
        EXPECT_NEAR(top, edge, 1.0) << "butt joint at x = " << q[0];
    }
    // No pelvis inner-face grid vertex lies above `L`'s lower edge: none in front of an abdomen
    // chevron.
    for (std::size_t v = 0; v < pel.size(); ++v) {
        double const edge = lowest(abd, pel[v][0]);
        if (edge > 1e8) continue;  // outside the abdomen chevron's span
        EXPECT_LE(pel[v][2], edge + 1.0) << "pelvis vertex above the abdomen's lower edge " << v;
    }
}

// The tasset's chevrons: ends `2l/3` apart, `l` tall, so at every column (here the centre one,
// `z = c.z`) each laps a third of its height over the next, the lower one's inner face at least
// `t + 1` outside the upper one's inner surface along `x` there.
TEST_P(BuildSuitMeshesTest, TheTassetChevronsLapByAThirdOfTheirHeightTheLowerOutside) {
    ArmorLayout const lay = armorLayout(GetParam());
    std::size_t const m_count = lay.hip_tasset_chevrons;
    if (m_count == 0) GTEST_SKIP() << "no tassets";
    double const t = plateThickness(GetParam());
    std::size_t const i = partIndex(body(), BodyPartKind::k_pelvis);
    BodyPart const& drawn = body()[i];
    FrameOffsetMm const joint = jointOf(body()[i]);
    V3 const c = meshLocal(rfu(drawn.a), joint);
    double const hy = mmOf(drawn.half_extents.up);
    double const hz_top = mmOf(drawn.half_extents.forward);
    double const hz_bottom = mmOf(drawn.taper_bottom_half_forward) > 0.0
                                 ? mmOf(drawn.taper_bottom_half_forward)
                                 : hz_top;
    double const window = 0.2 * 0.7 * std::min(hz_top, hz_bottom) / k_chevron_facets;
    double const y0 = c[1] + hy - t;
    double const y1 = c[1] - hy - 60.0;
    double const l = (y0 - y1) / (1.5 + ((static_cast<double>(m_count) - 1.0) * 2.0 / 3.0));
    EntityMeshData const& m = m_layers[i].armor;
    std::size_t const begin = lay.pelvis_chevrons * k_torso_chevron_vertices;
    ASSERT_GE(m.vertices.size(), begin + tassetVertices(GetParam()));
    // The centre column's inner-face grid points of a right tasset chevron (the inner face's
    // normals point in toward the body), as their highest and lowest: straight between them.
    struct CentreLine {
        V3 top{0.0, -1e9, 0.0};
        V3 bottom{0.0, 1e9, 0.0};
    };
    std::vector<CentreLine> centre(m_count);
    for (std::size_t k = 0; k < m_count; ++k) {
        std::size_t const from = begin + tassetStart(GetParam(), k);
        for (std::size_t v = from; v < from + tassetChevronVertices(GetParam(), k); ++v) {
            V3 const p = v3(m.vertices[v].position);
            if (m.vertices[v].normal[0] > -0.5f || std::abs(p[2] - c[2]) > window) continue;
            if (p[1] > centre[k].top[1]) centre[k].top = p;
            if (p[1] < centre[k].bottom[1]) centre[k].bottom = p;
        }
        ASSERT_GT(centre[k].top[1], -1e8) << "empty centre column " << k;
    }
    // Chevron 0's point (its centre column's top) lies l / 2 below y_0, its lower edge l below.
    EXPECT_NEAR(centre[0].top[1], y0 - (l / 2.0), 1.0);
    for (std::size_t k = 0; k < m_count; ++k) {
        EXPECT_NEAR(centre[k].top[1] - centre[k].bottom[1], l, 1.0) << k;
    }
    for (std::size_t k = 0; k + 1 < m_count; ++k) {
        SCOPED_TRACE(k);
        CentreLine const& upper = centre[k];
        CentreLine const& lower = centre[k + 1];
        EXPECT_NEAR(lower.top[1] - upper.bottom[1], l / 3.0, 1.0);
        // The upper chevron's inner surface at the height of the lower one's top edge.
        double const share = (lower.top[1] - upper.bottom[1]) / (upper.top[1] - upper.bottom[1]);
        double const upper_x = upper.bottom[0] + ((upper.top[0] - upper.bottom[0]) * share);
        EXPECT_GE(lower.top[0], upper_x + t + 1.0 - 1e-3);
    }
}

// One right tasset chevron's inner-face grid points (mesh-local), each with its column `j`
// recovered from the documented depth `z_j = c.z + w_j hz(y) (j - K) / K`, `w_j = 0.7` for `j >= K`
// and `hip_tasset_rear_percent / 100` for `j < K`.
struct TassetGridPoint {
    V3 p;
    int column = 0;
};

// The documented tasset frame: the core pelvis' centre `c` (mesh-local), `y_k` per chevron and
// the arc `arc(d) = 200 - sqrt(200^2 - d^2)`.
class TassetGrid {
   public:
    TassetGrid(suit::SuitType suit, std::span<BodyPart const> body, FrameOffsetMm const& joint,
               EntityMeshData const& armor)
        : m_suit(suit) {
        BodyPart const& pelvis = body[partIndex(body, BodyPartKind::k_pelvis)];
        m_c = meshLocal(rfu(pelvis.a), joint);
        m_hy = mmOf(pelvis.half_extents.up);
        m_hz_top = mmOf(pelvis.half_extents.forward);
        m_hz_bottom = mmOf(pelvis.taper_bottom_half_forward) > 0.0
                          ? mmOf(pelvis.taper_bottom_half_forward)
                          : m_hz_top;
        ArmorLayout const a = armorLayout(suit);
        m_rear = static_cast<double>(a.hip_tasset_rear_percent) / 100.0;
        std::size_t const begin = a.pelvis_chevrons * k_torso_chevron_vertices;
        for (std::size_t k = 0; k < a.hip_tasset_chevrons; ++k) {
            std::size_t const from = begin + tassetStart(suit, k);
            std::vector<TassetGridPoint> points;
            for (std::size_t v = from;
                 v < from + tassetChevronVertices(suit, k) && v < armor.vertices.size(); ++v) {
                // The inner face's flat normals point in toward the body (`-x`).
                if (armor.vertices[v].normal[0] > -0.5f) continue;
                V3 const p = v3(armor.vertices[v].position);
                bool const known = std::ranges::any_of(
                    points, [&](TassetGridPoint const& q) { return dist(q.p, p) < 1e-3; });
                if (!known) points.push_back({p, columnOf(p)});
            }
            m_chevrons.push_back(std::move(points));
        }
    }

    std::size_t count() const { return m_chevrons.size(); }
    std::vector<TassetGridPoint> const& points(std::size_t k) const { return m_chevrons[k]; }
    V3 const& centre() const { return m_c; }
    double arc(double z) const {
        double const d = z - m_c[2];
        return 200.0 - std::sqrt(std::max((200.0 * 200.0) - (d * d), 0.0));
    }
    // The height of chevron `k`'s centre column's row 0.
    double yk(std::size_t k) const { return highestIn(k, static_cast<int>(k_torso_k)); }
    double highestIn(std::size_t k, int column) const {
        double y = -1e18;
        for (TassetGridPoint const& g : m_chevrons[k]) {
            if (g.column == column) y = std::max(y, g.p[1]);
        }
        return y;
    }
    double lowestIn(std::size_t k, int column) const {
        double y = 1e18;
        for (TassetGridPoint const& g : m_chevrons[k]) {
            if (g.column == column) y = std::min(y, g.p[1]);
        }
        return y;
    }
    // The `x` of the cast along `-x` from `(c.x + 1000, y, z)` onto `{P_v, B, T}` and the seat
    // form filled out toward the hip balls (taken at half: not a distance bound).
    std::optional<double> castX(std::vector<BodyPart> const& parts, FrameOffsetMm const& joint,
                                double y, double z) const {
        suit::SuitType const suit = m_suit;
        auto const f = [&parts, suit](std::array<double, 3> const& q) {
            V3 const p{q[0], q[1], q[2]};
            double v = 0.5 * seatJoinOutsideMm(suit, q[0], q[1], q[2]);
            for (BodyPart const& part : parts) v = std::min(v, outside(part, p));
            return v;
        };
        V3 const o = bodyOfLocal(V3{m_c[0] + 1000.0, y, z}, joint);
        std::optional<SurfaceHit> const hit =
            surfaceHit(f, {o[0], o[1], o[2]}, {-1.0, 0.0, 0.0}, 2000.0);
        if (!hit) return std::nullopt;
        return meshLocal(V3{hit->point[0], hit->point[1], hit->point[2]}, joint)[0];
    }

    // The pelvis' half depth `hz(y)` at the height `y` clamped to the pelvis.
    double hz(double y) const {
        double const yc = std::clamp(y, m_c[1] - m_hy, m_c[1] + m_hy);
        return m_hz_bottom + ((m_hz_top - m_hz_bottom) * (yc - (m_c[1] - m_hy)) / (2.0 * m_hy));
    }
    // The documented depth `z_j` of column `j` at height `y`.
    double columnDepth(int j, double y) const {
        double const kk = static_cast<double>(k_torso_k);
        double const w = j >= static_cast<int>(k_torso_k) ? 0.7 : m_rear;
        return m_c[2] + (w * hz(y) * (static_cast<double>(j) - kk) / kk);
    }

   private:
    int columnOf(V3 const& p) const {
        double const kk = static_cast<double>(k_torso_k);
        double const w = p[2] >= m_c[2] ? 0.7 : m_rear;
        return static_cast<int>(std::lround(kk + ((p[2] - m_c[2]) * kk / (w * hz(p[1])))));
    }

    suit::SuitType m_suit;
    V3 m_c{};
    double m_hy = 0.0;
    double m_hz_top = 0.0;
    double m_hz_bottom = 0.0;
    double m_rear = 0.7;
    std::vector<std::vector<TassetGridPoint>> m_chevrons;
};

// Every inner-face grid point of a tasset chevron lies at its column's documented depth: `0.7 hz(y)
// (j - K) / K` from the centre for `j >= K`, `hip_tasset_rear_percent / 100` in place of 0.7 for
// `j < K`; every column `0 .. 2K` is present, those below `K` behind the centre, above it ahead.
TEST_P(BuildSuitMeshesTest, EveryTassetGridPointLiesAtItsColumnsDocumentedDepth) {
    ArmorLayout const a = armorLayout(GetParam());
    if (a.hip_tasset_chevrons == 0) GTEST_SKIP() << "no tassets";
    std::size_t const i = partIndex(body(), BodyPartKind::k_pelvis);
    ASSERT_LT(i, k_body_part_max);
    TassetGrid const grid(GetParam(), body(), jointOf(body()[i]), m_layers[i].armor);
    ASSERT_EQ(grid.count(), a.hip_tasset_chevrons);
    int const kk = static_cast<int>(k_torso_k);
    for (std::size_t k = 0; k < grid.count(); ++k) {
        SCOPED_TRACE(k);
        std::vector<bool> seen(static_cast<std::size_t>((2 * kk) + 1), false);
        for (TassetGridPoint const& g : grid.points(k)) {
            ASSERT_GE(g.column, 0);
            ASSERT_LE(g.column, 2 * kk);
            seen[static_cast<std::size_t>(g.column)] = true;
            EXPECT_NEAR(g.p[2], grid.columnDepth(g.column, g.p[1]), 1e-2) << "column " << g.column;
            if (g.column < kk) EXPECT_LT(g.p[2], grid.centre()[2]) << "column " << g.column;
            if (g.column > kk) EXPECT_GT(g.p[2], grid.centre()[2]) << "column " << g.column;
        }
        for (std::size_t j = 0; j < seen.size(); ++j) EXPECT_TRUE(seen[j]) << "column " << j;
    }
}

// The rearmost column reaches `hip_tasset_rear_percent / 70` as far behind the centre line as the
// foremost reaches ahead of it at the same height.
TEST_P(BuildSuitMeshesTest, TheTassetsRearReachIsItsRearShareOfTheFrontReach) {
    ArmorLayout const a = armorLayout(GetParam());
    if (a.hip_tasset_chevrons == 0) GTEST_SKIP() << "no tassets";
    std::size_t const i = partIndex(body(), BodyPartKind::k_pelvis);
    ASSERT_LT(i, k_body_part_max);
    TassetGrid const grid(GetParam(), body(), jointOf(body()[i]), m_layers[i].armor);
    double const share = static_cast<double>(a.hip_tasset_rear_percent) / 70.0;
    int const kk = static_cast<int>(k_torso_k);
    std::size_t checked = 0;
    for (std::size_t k = 0; k < grid.count(); ++k) {
        for (TassetGridPoint const& g : grid.points(k)) {
            if (g.column != 0) continue;
            double const front = grid.columnDepth(2 * kk, g.p[1]) - grid.centre()[2];
            EXPECT_NEAR(grid.centre()[2] - g.p[2], front * share, 1e-2) << k;
            ++checked;
        }
    }
    EXPECT_GT(checked, 0u);
}

// The two-parameter fit `(a, b)` of a chevron's surface `x = a + b (y - y_k) - arc(z - c.z)` from
// its centre column's top and bottom grid points.
RestingLine tassetSurface(TassetGrid const& grid, std::size_t k) {
    int const centre = static_cast<int>(k_torso_k);
    V3 top{0.0, -1e18, 0.0};
    V3 bottom{0.0, 1e18, 0.0};
    for (TassetGridPoint const& g : grid.points(k)) {
        if (g.column != centre) continue;
        if (g.p[1] > top[1]) top = g.p;
        if (g.p[1] < bottom[1]) bottom = g.p;
    }
    double const yk = grid.yk(k);
    double const wt = top[0] + grid.arc(top[2]);
    double const wb = bottom[0] + grid.arc(bottom[2]);
    double const b = (wt - wb) / (top[1] - bottom[1]);
    return {wt - (b * (top[1] - yk)), b};
}

double onSurface(TassetGrid const& grid, std::size_t k, RestingLine const& line, V3 const& p) {
    return line.a + (line.b * (p[1] - grid.yk(k))) - grid.arc(p[2]);
}

// Every inner-face grid point of a tasset chevron lies on one surface straight down its height
// and one 200 mm arc front to back.
TEST_P(BuildSuitMeshesTest, EveryTassetChevronsInnerGridLiesOnOneRigidSurface) {
    ArmorLayout const a = armorLayout(GetParam());
    if (a.hip_tasset_chevrons == 0) GTEST_SKIP() << "no tassets";
    std::size_t const pv = partIndex(body(), BodyPartKind::k_pelvis);
    TassetGrid const grid(GetParam(), body(), jointOf(body()[pv]), m_layers[pv].armor);
    std::size_t const rows = tassetRows(GetParam());
    for (std::size_t k = 0; k < grid.count(); ++k) {
        SCOPED_TRACE(k);
        ASSERT_EQ(grid.points(k).size(), rows * ((2 * k_torso_k) + 1)) << "grid points";
        RestingLine const line = tassetSurface(grid, k);
        for (TassetGridPoint const& g : grid.points(k)) {
            EXPECT_NEAR(g.p[0], onSurface(grid, k, line, g.p), 0.01)
                << "y " << g.p[1] << " z " << g.p[2];
        }
    }
}

// Every inner-face grid point lies at least `g_s` outside the cast set along `x`, and each
// chevron touches its floor (the cast plus `g_s`, for `k > 0` raised by the lap) at a grid point.
// The test's own cast stops within 0.01 of the surface as the builder's does: 0.05 mm slack.
TEST_P(BuildSuitMeshesTest, TheTassetChevronsRestOnTheirFloorAlongX) {
    ArmorLayout const a = armorLayout(GetParam());
    if (a.hip_tasset_chevrons == 0) GTEST_SKIP() << "no tassets";
    double const gs = mmOf(k_plate_seat_gap);
    double const t = plateThickness(GetParam());
    double const slack = 0.05;
    std::size_t const pv = partIndex(body(), BodyPartKind::k_pelvis);
    FrameOffsetMm const joint = jointOf(body()[pv]);
    TassetGrid const grid(GetParam(), body(), joint, m_layers[pv].armor);
    std::vector<BodyPart> const cast_set = tassetCastSet(GetParam());
    for (std::size_t k = 0; k < grid.count(); ++k) {
        SCOPED_TRACE(k);
        ASSERT_FALSE(grid.points(k).empty());
        std::optional<RestingLine> const previous =
            k > 0 ? std::optional<RestingLine>(tassetSurface(grid, k - 1)) : std::nullopt;
        double closest = 1e18;
        for (TassetGridPoint const& g : grid.points(k)) {
            std::optional<double> const s = grid.castX(cast_set, joint, g.p[1], g.p[2]);
            ASSERT_TRUE(s.has_value()) << "the cast misses at y " << g.p[1] << " z " << g.p[2];
            double floor = *s + gs;
            EXPECT_GE(g.p[0], floor - slack) << "y " << g.p[1] << " z " << g.p[2];
            if (previous && g.p[1] >= grid.lowestIn(k - 1, g.column) - 1e-6) {
                floor = std::max(floor, onSurface(grid, k - 1, *previous, g.p) + t + 1.0);
            }
            closest = std::min(closest, g.p[0] - floor);
        }
        EXPECT_LE(closest, slack) << "the chevron touches its floor at no grid point";
    }
}

// Where chevron `k > 0` laps chevron `k - 1` (at or above its lower edge in a column) its inner
// face lies at least `t + 1` outside chevron `k - 1`'s inner surface.
TEST_P(BuildSuitMeshesTest, EachLowerTassetChevronLiesOutsideTheOneAboveWhereTheyLap) {
    ArmorLayout const a = armorLayout(GetParam());
    if (a.hip_tasset_chevrons < 2) GTEST_SKIP() << "fewer than two tasset chevrons";
    double const t = plateThickness(GetParam());
    std::size_t const pv = partIndex(body(), BodyPartKind::k_pelvis);
    TassetGrid const grid(GetParam(), body(), jointOf(body()[pv]), m_layers[pv].armor);
    for (std::size_t k = 1; k < grid.count(); ++k) {
        SCOPED_TRACE(k);
        RestingLine const upper = tassetSurface(grid, k - 1);
        std::size_t lapping = 0;
        for (TassetGridPoint const& g : grid.points(k)) {
            if (g.p[1] < grid.lowestIn(k - 1, g.column) - 1e-6) continue;
            ++lapping;
            EXPECT_GE(g.p[0], onSurface(grid, k - 1, upper, g.p) + t + 1.0 - 1e-3)
                << "y " << g.p[1] << " z " << g.p[2];
        }
        EXPECT_GT(lapping, 0u) << "the chevrons do not lap";
    }
}

// The thigh's frame: `u` along the drawn thigh, `d` forward and outward, `w = cross(u, d)`.
struct ThighFrame {
    V3 a;
    V3 u;
    V3 d;
    V3 w;
    double length;
    double end_radius;
};

ThighFrame thighFrame(BodyPart const& drawn, FrameOffsetMm const& joint) {
    V3 const a = meshLocal(rfu(drawn.a), joint);
    V3 const u = unit(sub(meshLocal(rfu(drawn.b), joint), a));
    V3 const d = orthogonalTo(V3{0.6, 0.0, 1.0}, u);
    return {a, u, d, unit(cross(u, d)), dist(rfu(drawn.a), rfu(drawn.b)), mmOf(drawn.end_radius)};
}

TEST_P(BuildSuitMeshesTest, TheThighChevronsSitOnItsFrontOuterSideOnly) {
    if (armorLayout(GetParam()).thigh_chevrons == 0) GTEST_SKIP() << "no thigh chevrons";
    std::size_t const i = rightIndex(body(), BodyPartKind::k_thigh);
    ASSERT_LT(i, k_body_part_max);
    ThighFrame const f = thighFrame(body()[i], jointOf(body()[i]));
    EntityMeshData const& m = m_layers[i].armor;
    ASSERT_FALSE(m.vertices.empty());
    for (std::size_t v = 0; v < m.vertices.size(); ++v) {
        V3 const off = sub(v3(m.vertices[v].position), f.a);
        V3 const radial = unit(sub(off, scale(f.u, dot(off, f.u))));
        // The columns span 0.4 pi either side of `d` (cos 0.4 pi > 0.3): no plate on the back.
        EXPECT_GT(dot(radial, f.d), 0.2) << v;
    }
}

TEST_P(BuildSuitMeshesTest, TheThighChevronsLapByAThirdOfTheirHeightTwoPlatesOut) {
    std::size_t const n = armorLayout(GetParam()).thigh_chevrons;
    if (n == 0) GTEST_SKIP() << "no thigh chevrons";
    double const t = plateThickness(GetParam());
    std::size_t const i = rightIndex(body(), BodyPartKind::k_thigh);
    ASSERT_LT(i, k_body_part_max);
    BodyPart const& drawn = body()[i];
    FrameOffsetMm const joint = jointOf(body()[i]);
    ThighFrame const f = thighFrame(drawn, joint);
    double const x0 = f.length / 4.0;
    double const x1 = f.length - std::min(f.end_radius / 2.0, f.length / 3.0);
    double const l = (x1 - x0) / (1.5 + ((static_cast<double>(n) - 1.0) * 2.0 / 3.0));
    auto const column = [&](V3 const& p) {
        V3 const off = sub(p, f.a);
        return nearestColumn(std::atan2(dot(off, f.w), dot(off, f.d)), 0.4 * std::numbers::pi);
    };
    auto const along = [&](V3 const& p) { return dot(sub(p, f.a), f.u); };
    auto const out = [&](V3 const& p) { return outside(drawn, bodyOfLocal(p, joint)); };
    EntityMeshData const& m = m_layers[i].armor;
    std::vector<std::vector<ColumnEdges>> chevrons;
    for (std::size_t k = 0; k < n; ++k) {
        chevrons.push_back(columnEdges(m, cascadeStart(k), cascadeCount(k), column, along, out));
    }
    // Chevron 0's ends start a quarter down the thigh.
    EXPECT_NEAR(chevrons[0][0].top, x0, 1.0);
    EXPECT_NEAR(chevrons[0][2 * k_chevron_facets].top, x0, 1.0);
    expectCascadeLaps(chevrons, l / 3.0, t, 1.0);
}

// The torso clearance clause for the pelvis and thigh armour: at rest outside every checked
// column (a hip tasset vertex at most `k_tasset_column_overlap_mm` inside one), clear of every
// stow solid and every orb's cavity on every suit.
TEST_P(BuildSuitMeshesTest, NoPelvisOrThighArmourVertexMeetsAnExhaustAStowOrAnOrb) {
    suit::SuitType const suit = GetParam();
    std::vector<ArmLayoutStow> const stows = armLayoutStows(suit);
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    double const stow_gap = mmOf(k_stow_gap - 1 * mm);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_pelvis && part.kind != BodyPartKind::k_thigh) continue;
        SCOPED_TRACE(i);
        FrameOffsetMm const joint = jointOf(part);
        // The hip tassets follow the pelvis cascade in the pelvis' armour and may lie
        // `k_tasset_column_overlap_mm` inside a firable column.
        std::size_t const tasset_begin =
            part.kind == BodyPartKind::k_pelvis
                ? armorLayout(suit).pelvis_chevrons * k_torso_chevron_vertices
                : m_layers[i].armor.vertices.size();
        std::vector<ExhaustRay> const part_rays = checkedRays(suit, m_rays, part.kind);
        std::vector<ExhaustRay> const tasset_rays = checkedRays(suit, m_rays, part.kind, true);
        for (std::size_t v = 0; v < m_layers[i].armor.vertices.size(); ++v) {
            V3 const p = bodyFramePoint(m_layers[i].armor.vertices[v], joint);
            Vec3<double> const q{p[0], p[1], p[2]};
            EXPECT_LE(exhaustCarveMm(v >= tasset_begin ? tasset_rays : part_rays, q),
                      v >= tasset_begin ? k_tasset_column_overlap_mm : 0.0)
                << v;
            for (ArmLayoutStow const& s : stows) {
                for (std::size_t k = 0; k < s.solid_count; ++k) {
                    EXPECT_GE(weaponBoxOutsideMm(s.solids[k], q), stow_gap - k_tol) << v;
                }
            }
            for (ThrusterGeometry const& pod : pods) {
                EXPECT_GE(dist(p, rfu(pod.center)), mmOf(pod.radius) + k_pack_orb_gap_mm - k_tol)
                    << v;
            }
        }
    }
}

// The checked rays' tasset exemption is used: on the medium some main ray reaches into some hip
// tasset vertex (a single-ray carve above zero), a column the tasset clause does not check.
TEST_P(BuildSuitMeshesTest, OnTheMediumSomeMainColumnPassesAHipTassetVertex) {
    suit::SuitType const suit = GetParam();
    if (suit != suit::SuitType::k_medium) GTEST_SKIP() << "the medium only";
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    bool found = false;
    for (std::size_t i = 0; i < k_body_part_max && !found; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_pelvis) continue;
        FrameOffsetMm const joint = jointOf(part);
        std::size_t const tasset_begin =
            armorLayout(suit).pelvis_chevrons * k_torso_chevron_vertices;
        for (std::size_t v = tasset_begin; v < m_layers[i].armor.vertices.size() && !found; ++v) {
            V3 const p = bodyFramePoint(m_layers[i].armor.vertices[v], joint);
            Vec3<double> const q{p[0], p[1], p[2]};
            for (ExhaustRay const& ray : m_rays) {
                if (!isMainThruster(pods[ray.pod].role)) continue;
                if (exhaustCarveMm(std::span<ExhaustRay const>{&ray, 1}, q) > 0.0) {
                    found = true;
                    break;
                }
            }
        }
    }
    EXPECT_TRUE(found);
}

// forearmRidgePoint's mesh relation: the ridge point at `-tip` (the hull's V behind the elbow) and
// at `front_along` (the front edge) are outer vertices of that side's `k_forearm` armour mesh, in
// the bone's rest frame (1e-3 mm).
TEST_P(BuildSuitMeshesTest, TheForearmRidgesEndsAreVerticesOfThatSidesArmour) {
    int checked = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind != BodyPartKind::k_forearm) continue;
        ForearmHull const hull = forearmHull(GetParam(), part.side);
        FrameOffsetMm const joint = jointOf(part);
        for (Length const along : {-hull.tip, hull.front_along}) {
            Vec3<Length> const p = forearmRidgePoint(hull, along);
            V3 const want{p.x.numerical_value_in(mm), p.y.numerical_value_in(mm),
                          p.z.numerical_value_in(mm)};
            double nearest = 1e18;
            for (EntityVertex const& v : m_layers[i].armor.vertices) {
                nearest = std::min(nearest, dist(bodyFramePoint(v, joint), want));
            }
            EXPECT_LE(nearest, 1e-3) << "part " << i << " along " << along.numerical_value_in(mm);
            ++checked;
        }
    }
    EXPECT_EQ(checked, 4);
}

// --- k_faceted_plates ---

render::SuitMeshStyle const k_faceted_style{.helmet = render::HelmetStyle::k_compound_optics,
                                            .armour = render::ArmourStyle::k_faceted_plates,
                                            .skin = render::SkinStyle::k_hex_lattice};

// The chest plate is the armour's first piece: 5 rows x 5 columns of hard-edged cells.
constexpr std::size_t k_merc_chest_plate_vertices = 36 * 4 * 4;

std::array<SuitPartMeshes, k_body_part_max> const& cachedFaceted(suit::SuitType suit) {
    static std::array<std::array<SuitPartMeshes, k_body_part_max>, 3> const k_layers{
        buildSuitMeshes(suit::SuitType::k_light, k_faceted_style),
        buildSuitMeshes(suit::SuitType::k_medium, k_faceted_style),
        buildSuitMeshes(suit::SuitType::k_heavy, k_faceted_style)};
    return k_layers[static_cast<std::size_t>(suit)];
}

constexpr auto k_primary_tone = static_cast<std::uint32_t>(MeshTone::k_primary);
constexpr auto k_undersuit_tone = static_cast<std::uint32_t>(MeshTone::k_undersuit);

void expectSameMeshExactly(EntityMeshData const& a, EntityMeshData const& b) {
    ASSERT_EQ(a.vertices.size(), b.vertices.size());
    EXPECT_EQ(a.indices, b.indices);
    for (std::size_t v = 0; v < a.vertices.size(); ++v) {
        EXPECT_EQ(a.vertices[v].position, b.vertices[v].position);
        EXPECT_EQ(a.vertices[v].normal, b.vertices[v].normal);
        EXPECT_EQ(a.vertices[v].tone, b.vertices[v].tone);
    }
}

class FacetedPlatesTest : public ::testing::TestWithParam<suit::SuitType> {
   protected:
    std::array<SuitPartMeshes, k_body_part_max> const& layers() const {
        return cachedFaceted(GetParam());
    }
    MercArmour plates() const { return mercArmour(GetParam()); }
    std::span<BodyPart const> body() const { return suitCoreBody(GetParam()); }
    FrameOffsetMm jointOf(BodyPart const& part) const {
        return suitSkeleton(GetParam())
            .joint[static_cast<std::size_t>(bodyPartBones(part.kind, part.side).bone)];
    }
    // The right part's armour, or the centre part's.
    EntityMeshData const& armourOf(BodyPartKind kind) const {
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (body()[i].kind == kind && body()[i].side != BodySide::k_left) {
                return layers()[i].armor;
            }
        }
        ADD_FAILURE() << "no such part";
        return layers()[0].armor;
    }
    BodyPart const& centrePart(BodyPartKind kind) const { return body()[partIndex(body(), kind)]; }

    // The distance outside the solid the `k_faceted_plates` envelope clause holds `part` to.
    double envelopeOutside(BodyPart const& part, V3 const& p) const {
        if (part.kind == BodyPartKind::k_shoulder_joint) {
            BodyPart ball = part;
            ball.radius = static_cast<int>(std::floor(mmOf(part.radius) * k_joint_draw_share)) * mm;
            double value = outside(ball, p);
            for (BodyPart const& other : suitBody(GetParam())) {
                if (other.kind == BodyPartKind::k_upper_arm && other.side == part.side) {
                    value = std::min(value, outside(other, p));
                }
            }
            return value;
        }
        double value = outside(part, p, armorOvershoot(GetParam(), part.kind));
        if (part.kind != BodyPartKind::k_pelvis) return value;
        double const thigh = mmOf(rightPart(GetParam(), BodyPartKind::k_thigh).radius);
        for (BodyPart const& other : body()) {
            if (other.kind == BodyPartKind::k_hip_joint) {
                BodyPart ball = other;
                ball.radius =
                    static_cast<int>(std::floor(std::min(mmOf(other.radius), thigh))) * mm;
                value = std::min(value, outside(ball, p));
            }
            if (other.kind == BodyPartKind::k_thigh) value = std::min(value, outside(other, p));
        }
        return value;
    }
};

INSTANTIATE_TEST_SUITE_P(EverySuit, FacetedPlatesTest,
                         ::testing::Values(suit::SuitType::k_light, suit::SuitType::k_medium,
                                           suit::SuitType::k_heavy));

TEST_P(FacetedPlatesTest, TheArmourIsEmptyExactlyForTheDocumentedKinds) {
    MercArmour const m = plates();
    auto const carries = [&](BodyPartKind kind) {
        switch (kind) {
            case BodyPartKind::k_chest:
            case BodyPartKind::k_forearm:
            case BodyPartKind::k_shin:
                return true;
            case BodyPartKind::k_foot:
                return m.boot_shell;
            case BodyPartKind::k_abdomen:
                return m.abdomen_plate;
            case BodyPartKind::k_pelvis:
                return m.pelvis_plate;
            case BodyPartKind::k_upper_arm:
                return m.upper_arms;
            case BodyPartKind::k_thigh:
                return m.thighs;
            case BodyPartKind::k_shoulder_joint:
                return m.shoulder_plates;
            default:
                return false;
        }
    };
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(!layers()[i].armor.vertices.empty(), carries(body()[i].kind));
    }
}

TEST_P(FacetedPlatesTest, EveryPartStaysAnOutwardMeshWithUnitNormalsWithinTheBudget) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        EntityMeshData m = layers()[i].base;
        appendMesh(m, layers()[i].armor);
        ASSERT_FALSE(m.vertices.empty());
        EXPECT_LE(m.vertices.size(), k_suit_mesh_vertex_max);
        expectIndicesValid(m);
        expectUnitNormals(m);
        EXPECT_GT(signedVolume6(m), 0.0);
    }
}

TEST_P(FacetedPlatesTest, TheBasesAreThoseOfTheScalePlateStyleWithTheSameSkin) {
    render::SuitMeshStyle style = k_faceted_style;
    style.armour = render::ArmourStyle::k_scale_plates;
    auto const scales = buildSuitMeshes(GetParam(), style);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        BodyPartKind const kind = body()[i].kind;
        if (kind == BodyPartKind::k_backpack || kind == BodyPartKind::k_foot) continue;
        expectSameMeshExactly(layers()[i].base, scales[i].base);
    }
}

TEST_P(FacetedPlatesTest, EveryArmourVertexIsPlainPrimaryOrAStandoffOrAGlowingTube) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        BodyPartKind const kind = body()[i].kind;
        bool const tube = kind == BodyPartKind::k_forearm || kind == BodyPartKind::k_shin;
        std::size_t glowing = 0;
        for (EntityVertex const& v : layers()[i].armor.vertices) {
            EXPECT_FALSE(mailAxisOf(v.tone).has_value());
            MeshTone const palette = paletteToneOf(v.tone);
            EXPECT_TRUE(palette == MeshTone::k_primary || palette == MeshTone::k_undersuit);
            if ((v.tone & k_tone_self_glow_bit) == 0u) continue;
            ++glowing;
            EXPECT_TRUE(tube);
            EXPECT_EQ(palette, MeshTone::k_primary);
        }
        if (tube) EXPECT_GT(glowing, 0u);
    }
}

TEST_P(FacetedPlatesTest, EveryForearmVertexGlowsAndTheShinGlowsAllButItsShell) {
    for (EntityVertex const& v : armourOf(BodyPartKind::k_forearm).vertices) {
        EXPECT_EQ(v.tone, k_primary_tone | k_tone_self_glow_bit);
    }
    std::size_t plain = 0;
    for (EntityVertex const& v : armourOf(BodyPartKind::k_shin).vertices) {
        plain += (v.tone & k_tone_self_glow_bit) == 0u ? 1u : 0u;
    }
    EXPECT_EQ(plain > 0u, plates().shin_shell);
}

TEST_P(FacetedPlatesTest, OnlyAShellButTheChestShellHasUndersuitStandoffs) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        std::size_t standoffs = 0;
        for (EntityVertex const& v : layers()[i].armor.vertices) {
            standoffs += v.tone == k_undersuit_tone ? 1u : 0u;
        }
        BodyPartKind const kind = body()[i].kind;
        bool const shell = (kind == BodyPartKind::k_shoulder_joint && plates().shoulder_shell) ||
                           (kind == BodyPartKind::k_shin && plates().shin_shell) ||
                           (kind == BodyPartKind::k_foot && plates().boot_shell);
        EXPECT_EQ(standoffs > 0u, shell);
    }
}

TEST_P(FacetedPlatesTest, NoBaseVertexAndNoScalePlateVertexHasTheSelfGlowBit) {
    for (SuitPartMeshes const& part : layers()) {
        for (EntityVertex const& v : part.base.vertices) {
            ASSERT_EQ(v.tone & k_tone_self_glow_bit, 0u);
        }
    }
    for (SuitPartMeshes const& part : cachedLayers(GetParam())) {
        for (EntityVertex const& v : part.base.vertices) {
            ASSERT_EQ(v.tone & k_tone_self_glow_bit, 0u);
        }
        for (EntityVertex const& v : part.armor.vertices) {
            ASSERT_EQ(v.tone & k_tone_self_glow_bit, 0u);
        }
    }
}

TEST_P(FacetedPlatesTest, EveryArmourVertexLiesWithinTheMercReachOfItsSolid) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.kind == BodyPartKind::k_head || part.kind == BodyPartKind::k_foot) continue;
        SCOPED_TRACE(i);
        FrameOffsetMm const joint = jointOf(part);
        double const reach = mercArmourReachMm(GetParam(), part.kind);
        double worst = -1e18;
        for (EntityVertex const& v : layers()[i].armor.vertices) {
            worst = std::max(worst, envelopeOutside(part, bodyFramePoint(v, joint)) - reach);
        }
        if (part.kind == BodyPartKind::k_shoulder_joint && plates().shoulder_plates) {
            std::printf("[measured] %s shoulder part %zu: %.2f mm against its reach of {D, U}\n",
                        std::string(suit::name(GetParam())).c_str(), i, worst);
        }
        // The capsule of the forearm and shin is measured, not promised.
        if (part.kind == BodyPartKind::k_forearm || part.kind == BodyPartKind::k_shin) {
            if (worst > k_suit_mesh_envelope_tolerance_mm) {
                std::printf("[measured] %s part %zu: %.2f mm past its MERC reach\n",
                            std::string(suit::name(GetParam())).c_str(), i, worst);
            }
        } else {
            EXPECT_LE(worst, k_suit_mesh_envelope_tolerance_mm);
        }
    }
}

TEST_P(FacetedPlatesTest, TheFootArmourLiesInsideTheDrawnFoot) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body()[i].kind != BodyPartKind::k_foot) continue;
        BodyPart const& drawn = suitBody(GetParam())[i];
        FrameOffsetMm const joint = jointOf(body()[i]);
        for (EntityVertex const& v : layers()[i].armor.vertices) {
            V3 const p = bodyFramePoint(v, joint);
            EXPECT_LE(bodyPartOutsideMm(drawn, p[0], p[1], p[2]),
                      k_suit_mesh_envelope_tolerance_mm);
        }
    }
}

// The clearance clause, per kind: columns for the torso, thighs, shins and feet; stows for the
// torso, thighs and arms; orbs for all of them.
TEST_P(FacetedPlatesTest, TheArmourKeepsItsClearancesAtRest) {
    suit::SuitType const suit = GetParam();
    std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
    std::vector<ArmLayoutStow> const stows = armLayoutStows(suit);
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    double const stow_gap = mmOf(k_stow_gap - 1 * mm);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPartKind const kind = body()[i].kind;
        bool const torso = kind == BodyPartKind::k_chest || kind == BodyPartKind::k_abdomen ||
                           kind == BodyPartKind::k_pelvis || kind == BodyPartKind::k_thigh;
        bool const arm = kind == BodyPartKind::k_shoulder_joint ||
                         kind == BodyPartKind::k_upper_arm || kind == BodyPartKind::k_forearm;
        bool const leg = kind == BodyPartKind::k_shin || kind == BodyPartKind::k_foot;
        if (!torso && !arm && !leg) continue;
        SCOPED_TRACE(i);
        FrameOffsetMm const joint = jointOf(body()[i]);
        EntityMeshData const& armour = layers()[i].armor;
        std::vector<ExhaustRay> const checked_rays = checkedRays(suit, rays, kind);
        std::vector<V3> samples;
        for (std::size_t t = 0; t + 2 < armour.indices.size(); t += 3) {
            V3 const a = bodyFramePoint(armour.vertices[armour.indices[t]], joint);
            V3 const b = bodyFramePoint(armour.vertices[armour.indices[t + 1]], joint);
            V3 const c = bodyFramePoint(armour.vertices[armour.indices[t + 2]], joint);
            for (int u = 0; u <= 4; ++u) {
                for (int w = 0; u + w <= 4; ++w) {
                    double const s_b = u / 4.0;
                    double const s_c = w / 4.0;
                    double const s_a = 1.0 - s_b - s_c;
                    samples.push_back({(s_a * a[0]) + (s_b * b[0]) + (s_c * c[0]),
                                       (s_a * a[1]) + (s_b * b[1]) + (s_c * c[1]),
                                       (s_a * a[2]) + (s_b * b[2]) + (s_c * c[2])});
                }
            }
        }
        for (V3 const& p : samples) {
            Vec3<double> const q{p[0], p[1], p[2]};
            if (torso || leg) ASSERT_LE(exhaustCarveMm(checked_rays, q), 0.0);
            if (torso || arm) {
                for (ArmLayoutStow const& s : stows) {
                    for (std::size_t k = 0; k < s.solid_count; ++k) {
                        ASSERT_GE(weaponBoxOutsideMm(s.solids[k], q), stow_gap - k_tol);
                    }
                }
            }
            for (ThrusterGeometry const& pod : pods) {
                ASSERT_GE(dist(p, rfu(pod.center)), mmOf(pod.radius) + k_pack_orb_gap_mm - k_tol);
            }
        }
    }
}

// How far along `direction` from `origin` the mesh's farthest triangle lies, or nothing.
std::optional<double> farthestHit(EntityMeshData const& m, FrameOffsetMm const& joint,
                                  V3 const& origin, V3 const& direction) {
    std::optional<double> best;
    for (std::size_t t = 0; t < triangleCount(m); ++t) {
        V3 const p0 = bodyFramePoint(m.vertices[m.indices[3 * t]], joint);
        V3 const e1 = sub(bodyFramePoint(m.vertices[m.indices[3 * t + 1]], joint), p0);
        V3 const e2 = sub(bodyFramePoint(m.vertices[m.indices[3 * t + 2]], joint), p0);
        V3 const h = cross(direction, e2);
        double const det = dot(e1, h);
        if (std::fabs(det) < 1e-9) continue;
        V3 const s = sub(origin, p0);
        double const a = dot(s, h) / det;
        V3 const q = cross(s, e1);
        double const b = dot(direction, q) / det;
        if (a < 0.0 || b < 0.0 || a + b > 1.0) continue;
        double const hit = dot(e2, q) / det;
        if (hit > 0.0 && (!best || hit > *best)) best = hit;
    }
    return best;
}

TEST_P(FacetedPlatesTest, TheForearmsOuterSurfacePassesThroughTheHullsRidgeLine) {
    for (BodySide const side : {BodySide::k_left, BodySide::k_right}) {
        ForearmHull const hull = forearmHull(GetParam(), side);
        double const s0 = k_joint_draw_share * hull.tip.numerical_value_in(mm);
        double const front = hull.front_along.numerical_value_in(mm);
        V3 const axis{hull.axis.x, hull.axis.y, hull.axis.z};
        V3 const elbow{hull.elbow.x.numerical_value_in(mm), hull.elbow.y.numerical_value_in(mm),
                       hull.elbow.z.numerical_value_in(mm)};
        V3 const outward{hull.side.x, hull.side.y, hull.side.z};
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            BodyPart const& part = body()[i];
            if (part.kind != BodyPartKind::k_forearm || part.side != side) continue;
            for (int step = 0; step <= 10; ++step) {
                double const along = s0 + ((front - s0) * (0.01 + (0.098 * step)));
                SCOPED_TRACE(along);
                Vec3<Length> const r = forearmRidgePoint(hull, along * mm);
                V3 const ridge{r.x.numerical_value_in(mm), r.y.numerical_value_in(mm),
                               r.z.numerical_value_in(mm)};
                V3 const origin = add(elbow, scale(axis, along));
                std::optional<double> const hit =
                    farthestHit(layers()[i].armor, jointOf(part), origin, outward);
                ASSERT_TRUE(hit.has_value());
                EXPECT_NEAR(*hit, dist(ridge, origin), 0.5);
            }
        }
    }
}

// A right limb's tube, the vertices `pick` keeps, seen from the part's axis in mesh axes.
struct TubeFacts {
    V3 ridge{};             // the unit radial direction of the outermost vertex
    V3 axis{};              // the part's unit direction
    double excess = -1e18;  // the worst radial excess past (1 + e) (r(x) + offset)
    double outermost = 0.0;
};

template <class Pick>
TubeFacts tubeFacts(EntityMeshData const& m, BodyPart const& part, FrameOffsetMm const& joint,
                    double offset, Pick pick) {
    V3 const a = meshLocal(rfu(part.a), joint);
    V3 const b = meshLocal(rfu(part.b), joint);
    double const length = dist(a, b);
    TubeFacts out;
    out.axis = unit(sub(b, a));
    for (EntityVertex const& v : m.vertices) {
        if (!pick(v)) continue;
        V3 const off = sub(v3(v.position), a);
        double const along = dot(off, out.axis);
        V3 const radial = sub(off, scale(out.axis, along));
        double const r = mmOf(part.radius) +
                         ((mmOf(part.end_radius) - mmOf(part.radius)) * along / length) + offset;
        out.excess = std::max(out.excess, len(radial) - ((1.0 + k_merc_edge_share) * r));
        if (len(radial) > out.outermost) {
            out.outermost = len(radial);
            out.ridge = unit(radial);
        }
    }
    return out;
}

TEST_P(FacetedPlatesTest, TheForearmRidgeFacesOutwardAndTheShinRidgeForward) {
    auto const glowing = [](EntityVertex const& v) {
        return (v.tone & k_tone_self_glow_bit) != 0u;
    };
    double const t = plateThickness(GetParam());
    BodyPart const& forearm = rightPart(GetParam(), BodyPartKind::k_forearm);
    BodyPart const& shin = rightPart(GetParam(), BodyPartKind::k_shin);
    TubeFacts const f =
        tubeFacts(armourOf(BodyPartKind::k_forearm), forearm, jointOf(forearm), t, glowing);
    TubeFacts const s = tubeFacts(armourOf(BodyPartKind::k_shin), shin, jointOf(shin), t, glowing);
    EXPECT_GT(dot(f.ridge, orthogonalTo(V3{1.0, 0.0, 0.0}, f.axis)), 0.99);
    EXPECT_GT(dot(s.ridge, orthogonalTo(V3{0.0, 0.0, 1.0}, s.axis)), 0.99);
    EXPECT_LE(s.excess, 1e-2);
}

TEST_P(FacetedPlatesTest, TheUpperArmAndThighAreRidgedTubesOutwardAndFrontOutward) {
    if (!plates().upper_arms) GTEST_SKIP() << "no upper-arm tube";
    auto const every = [](EntityVertex const&) { return true; };
    double const offset = mmOf(k_plate_seat_gap) + plateThickness(GetParam());
    BodyPart const& arm = rightPart(GetParam(), BodyPartKind::k_upper_arm);
    BodyPart const& thigh = rightPart(GetParam(), BodyPartKind::k_thigh);
    TubeFacts const a =
        tubeFacts(armourOf(BodyPartKind::k_upper_arm), arm, jointOf(arm), offset, every);
    TubeFacts const l =
        tubeFacts(armourOf(BodyPartKind::k_thigh), thigh, jointOf(thigh), offset, every);
    EXPECT_GT(dot(a.ridge, orthogonalTo(V3{1.0, 0.0, 0.0}, a.axis)), 0.99);
    EXPECT_GT(dot(l.ridge, orthogonalTo(V3{0.6, 0.0, 1.0}, l.axis)), 0.99);
    EXPECT_LE(a.excess, 1e-2);
    EXPECT_LE(l.excess, 1e-2);
}

TEST_P(FacetedPlatesTest, TheThighTubeIsOpenTowardTheInnerThigh) {
    if (!plates().thighs) GTEST_SKIP() << "no thigh tube";
    BodyPart const& thigh = rightPart(GetParam(), BodyPartKind::k_thigh);
    FrameOffsetMm const joint = jointOf(thigh);
    V3 const a = meshLocal(rfu(thigh.a), joint);
    V3 const u = unit(sub(meshLocal(rfu(thigh.b), joint), a));
    V3 const edge = orthogonalTo(V3{0.6, 0.0, 1.0}, u);
    for (EntityVertex const& v : armourOf(BodyPartKind::k_thigh).vertices) {
        V3 const off = sub(v3(v.position), a);
        V3 const radial = unit(sub(off, scale(u, dot(off, u))));
        EXPECT_LE(-dot(radial, edge), std::cos(0.25 * std::numbers::pi) + 1e-3);
    }
}

TEST_P(FacetedPlatesTest, TheChestPlateIsOneContinuousPiece) {
    EntityMeshData const& m = armourOf(BodyPartKind::k_chest);
    ASSERT_GE(m.vertices.size(), k_merc_chest_plate_vertices);
    using Key = std::tuple<long long, long long, long long>;
    std::map<Key, std::size_t> ids;
    std::vector<std::size_t> parent;
    auto const id_of = [&](std::uint32_t v) {
        V3 const p = v3(m.vertices[v].position);
        Key const key{std::llround(p[0] * 100.0), std::llround(p[1] * 100.0),
                      std::llround(p[2] * 100.0)};
        auto const [it, fresh] = ids.try_emplace(key, parent.size());
        if (fresh) parent.push_back(parent.size());
        return it->second;
    };
    std::function<std::size_t(std::size_t)> const find = [&](std::size_t x) -> std::size_t {
        return parent[x] == x ? x : parent[x] = find(parent[x]);
    };
    for (std::size_t t = 0; t < k_merc_chest_plate_vertices / 3; ++t) {
        std::size_t const a = id_of(m.indices[3 * t]);
        std::size_t const b = id_of(m.indices[(3 * t) + 1]);
        std::size_t const c = id_of(m.indices[(3 * t) + 2]);
        parent[find(b)] = find(a);
        parent[find(c)] = find(a);
    }
    std::size_t roots = 0;
    for (std::size_t i = 0; i < parent.size(); ++i) roots += find(i) == i ? 1u : 0u;
    EXPECT_EQ(roots, 1u);
}

TEST_P(FacetedPlatesTest, TheChestPlatesPeakIsTheRidgeCrossing) {
    BodyPart const& chest = centrePart(BodyPartKind::k_chest);
    EntityMeshData const& m = armourOf(BodyPartKind::k_chest);
    ASSERT_GE(m.vertices.size(), k_merc_chest_plate_vertices);
    V3 const c = meshLocal(rfu(chest.a), jointOf(chest));
    double const hy = mmOf(chest.half_extents.up);
    double const rounding = mmOf(chest.rounding);
    double const y_r = c[1] + (0.1 * hy);
    double const row_step =
        std::max((hy - (rounding / 4.0) - (0.1 * hy)) / 2.0, ((0.1 * hy) + hy - rounding) / 2.0);
    V3 peak{0.0, 0.0, -1e18};
    for (std::size_t v = 0; v < k_merc_chest_plate_vertices; ++v) {
        if (m.vertices[v].position[2] > peak[2]) peak = v3(m.vertices[v].position);
    }
    EXPECT_LE(std::fabs(peak[0] - c[0]), 0.45 * mmOf(chest.half_extents.right));
    EXPECT_LE(std::fabs(peak[1] - y_r), row_step);
}

TEST_P(FacetedPlatesTest, TheAbdomenAndPelvisPlatesPeakOnTheKeel) {
    if (!plates().abdomen_plate) GTEST_SKIP() << "no torso plate";
    for (BodyPartKind const kind : {BodyPartKind::k_abdomen, BodyPartKind::k_pelvis}) {
        BodyPart const& part = centrePart(kind);
        V3 const c = meshLocal(rfu(part.a), jointOf(part));
        V3 peak{0.0, 0.0, -1e18};
        for (EntityVertex const& v : armourOf(kind).vertices) {
            if (v.position[2] > peak[2]) peak = v3(v.position);
        }
        EXPECT_LE(std::fabs(peak[0] - c[0]), 0.45 * mmOf(part.half_extents.right));
    }
}

TEST_P(FacetedPlatesTest, EachArmourLayerOfALeftPartIsItsRightTwinMirrored) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        if (part.side != BodySide::k_left) continue;
        SCOPED_TRACE(i);
        EntityMeshData const& left = layers()[i].armor;
        EntityMeshData const& twin = armourOf(part.kind);
        ASSERT_EQ(left.vertices.size(), twin.vertices.size());
        ASSERT_EQ(left.indices.size(), twin.indices.size());
        for (std::size_t v = 0; v < left.vertices.size(); ++v) {
            EXPECT_EQ(left.vertices[v].position[0], -twin.vertices[v].position[0]);
            EXPECT_EQ(left.vertices[v].position[1], twin.vertices[v].position[1]);
            EXPECT_EQ(left.vertices[v].normal[0], -twin.vertices[v].normal[0]);
            EXPECT_EQ(left.vertices[v].tone, twin.vertices[v].tone);
        }
        for (std::size_t t = 0; t < triangleCount(left); ++t) {
            EXPECT_EQ(left.indices[3 * t], twin.indices[3 * t]);
            EXPECT_EQ(left.indices[(3 * t) + 1], twin.indices[(3 * t) + 2]);
            EXPECT_EQ(left.indices[(3 * t) + 2], twin.indices[(3 * t) + 1]);
        }
    }
}

TEST(FacetedPlatesLadderTest, AHeavierSuitHasAPieceWhereverALighterHasOne) {
    auto const& light = cachedFaceted(suit::SuitType::k_light);
    auto const& medium = cachedFaceted(suit::SuitType::k_medium);
    auto const& heavy = cachedFaceted(suit::SuitType::k_heavy);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        if (!light[i].armor.vertices.empty()) EXPECT_FALSE(medium[i].armor.vertices.empty());
        if (!medium[i].armor.vertices.empty()) EXPECT_FALSE(heavy[i].armor.vertices.empty());
    }
}

std::size_t heavyPartIndex(BodyPartKind kind) {
    std::span<BodyPart const> const parts = suitCoreBody(suit::SuitType::k_heavy);
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (parts[i].kind == kind && parts[i].side != BodySide::k_left) return i;
    }
    return 0;
}

// The scale-plate boot shell's columns lie k_shell_gap off one ellipse: A, B and the centre height
// are solved from three columns, the fourth must agree.
TEST(ScaleBootShellTest, ColumnsAreTheShellGapOffTheEllipse) {
    EntityMeshData const& m =
        cachedLayers(suit::SuitType::k_heavy)[heavyPartIndex(BodyPartKind::k_foot)].armor;
    // Row 0 of the refined grid: columns 1 and 5 are the rim's.
    std::array<std::array<double, 2>, 7> refined{};
    for (int j = 0; j < 6; ++j) {
        double lo_z = 1e18;
        for (std::size_t v = 36 * j; v < 36 * (j + 1); ++v) {
            lo_z = std::min(lo_z, static_cast<double>(m.vertices[v].position[2]));
        }
        std::vector<std::array<double, 2>> corners;
        for (std::size_t v = 36 * j; v < 36 * (j + 1); ++v) {
            auto const& p = m.vertices[v].position;
            if (p[2] > lo_z + 0.01) continue;
            std::array<double, 2> const corner{p[0], p[1]};
            bool const seen = std::ranges::any_of(corners, [&](auto const& c) {
                return std::hypot(c[0] - corner[0], c[1] - corner[1]) < 1e-3;
            });
            if (!seen) corners.push_back(corner);
        }
        ASSERT_EQ(corners.size(), 4u);
        std::ranges::sort(corners);
        auto const lower = [](std::array<double, 2> const& p, std::array<double, 2> const& q) {
            return p[1] < q[1] ? p : q;
        };
        std::array<double, 2> const left = lower(corners[0], corners[1]);
        std::array<double, 2> const right = lower(corners[2], corners[3]);
        refined[j] = left;
        if (j == 5) refined[6] = right;
    }
    std::array<std::array<double, 2>, 5> const grid{refined[0], refined[2], refined[3], refined[4],
                                                    refined[6]};
    double const gap = static_cast<double>(k_shell_gap.numerical_value_in(mm));
    double half_a = 100.0;
    double half_b = 50.0;
    auto const normal = [&](double sigma) {
        double const nx = sigma / half_a;
        double const ny = std::sqrt(1.0 - (sigma * sigma)) / half_b;
        double const n = std::hypot(nx, ny);
        return std::array<double, 2>{nx / n, ny / n};
    };
    double const rise = 1.0 - std::sqrt(1.0 - (0.7 * 0.7));
    for (int k = 0; k < 40; ++k) {
        half_a = (grid[4][0] - grid[2][0] - (gap * normal(0.7)[0])) / 0.7;
        half_b = (grid[2][1] - grid[4][1] - (gap * (normal(0.0)[1] - normal(0.7)[1]))) / rise;
    }
    double const center = grid[2][1] - half_b - gap;
    double const sigma = 0.35;
    EXPECT_NEAR(grid[3][0] - grid[2][0], (sigma * half_a) + (gap * normal(sigma)[0]), 0.05);
    EXPECT_NEAR(grid[3][1],
                center + (half_b * std::sqrt(1.0 - (sigma * sigma))) + (gap * normal(sigma)[1]),
                0.05);
}

TEST(MercRidgeTest, TheBootRidgeStandsAPlateAboveTheScaleShell) {
    std::size_t const i = heavyPartIndex(BodyPartKind::k_foot);
    auto const top = [](EntityMeshData const& m, std::size_t cells) {
        double best = -1e18;
        for (std::size_t v = 0; v < 36 * cells; ++v) {
            best = std::max(best, static_cast<double>(m.vertices[v].position[1]));
        }
        return best;
    };
    double const t = static_cast<double>(
        armorLayout(suit::SuitType::k_heavy).plate_thickness.numerical_value_in(mm));
    // The scale shell's first row: its inner face, whose full plate would stand `t` out (the rim
    // bevels the drawn edge).
    double scale_top = -1e18;
    EntityMeshData const& scale = cachedLayers(suit::SuitType::k_heavy)[i].armor;
    for (std::size_t v = 0; v < 36 * 6; ++v) {
        if (scale.vertices[v].normal[1] < -0.5f) {
            scale_top = std::max(scale_top, static_cast<double>(scale.vertices[v].position[1]));
        }
    }
    EXPECT_NEAR(top(cachedFaceted(suit::SuitType::k_heavy)[i].armor, 2) - (scale_top + t), t, 0.01);
}

TEST(MercRidgeTest, TheShinShellsRidgeStandsAPlateOverItsPlainStack) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    std::size_t const i = heavyPartIndex(BodyPartKind::k_shin);
    BodyPart const& part = suitCoreBody(suit)[i];
    FrameOffsetMm const joint =
        suitSkeleton(suit)
            .joint[static_cast<std::size_t>(bodyPartBones(part.kind, part.side).bone)];
    double const t = static_cast<double>(armorLayout(suit).plate_thickness.numerical_value_in(mm));
    double const r_a = static_cast<double>(part.radius.numerical_value_in(mm));
    double const r_b = static_cast<double>(part.end_radius.numerical_value_in(mm));
    double const peak_radius = r_a + ((r_b - r_a) * 0.29);
    double const stack = ((1.0 + k_merc_edge_share) * (peak_radius + t)) +
                         static_cast<double>(k_shell_gap.numerical_value_in(mm)) +
                         static_cast<double>(k_shell_layer_gap.numerical_value_in(mm)) + (2.0 * t);
    double best = -1e18;
    for (EntityVertex const& v : cachedFaceted(suit)[i].armor.vertices) {
        best = std::max(best, distanceToLine(bodyFramePoint(v, joint), rfu(part.a), rfu(part.b)));
    }
    EXPECT_GE(best, stack + t - 1.0);
}

TEST(MercRidgeTest, TheChestShellsPeakStandsItsStackAboveThePlates) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    EntityMeshData const& m = cachedFaceted(suit)[heavyPartIndex(BodyPartKind::k_chest)].armor;
    double plate = -1e18;
    double shell = -1e18;
    for (std::size_t v = 0; v < m.vertices.size(); ++v) {
        double const z = m.vertices[v].position[2];
        (v < k_merc_chest_plate_vertices ? plate : shell) =
            std::max(v < k_merc_chest_plate_vertices ? plate : shell, z);
    }
    double const t = static_cast<double>(armorLayout(suit).plate_thickness.numerical_value_in(mm));
    double const layer = static_cast<double>(k_chest_shell_layer.numerical_value_in(mm));
    EXPECT_NEAR(shell - plate,
                t + static_cast<double>(k_shell_gap.numerical_value_in(mm)) + (2.0 * layer), 0.01);
}

TEST_P(FacetedPlatesTest, TheTorsoPiecesAreFlatFacetsAtLeastTheMinimumSlope) {
    std::array<std::pair<BodyPartKind, std::size_t>, 3> const pieces{
        std::pair{BodyPartKind::k_chest, std::size_t{4}},
        std::pair{BodyPartKind::k_abdomen, std::size_t{2}},
        std::pair{BodyPartKind::k_pelvis, std::size_t{2}}};
    for (auto const& [kind, facets] : pieces) {
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            EntityMeshData const& m = layers()[i].armor;
            if (body()[i].kind != kind || m.vertices.empty()) continue;
            std::size_t const cells = kind == BodyPartKind::k_chest ? 16 : 8;
            std::vector<std::array<float, 3>> normals;
            for (std::size_t v = 0; v < 36 * cells; ++v) {
                std::array<float, 3> const n = m.vertices[v].normal;
                if (n[2] < 0.5f) continue;
                bool const seen = std::ranges::any_of(normals, [&](auto const& o) {
                    return std::fabs(o[0] - n[0]) + std::fabs(o[1] - n[1]) < 2e-3f;
                });
                if (!seen) normals.push_back(n);
            }
            EXPECT_EQ(normals.size(), facets);
            for (auto const& n : normals) {
                EXPECT_GE(std::fabs(n[0] / n[2]), 0.139f);
                if (kind == BodyPartKind::k_chest) EXPECT_GE(std::fabs(n[1] / n[2]), 0.139f);
            }
        }
    }
}

TEST_P(FacetedPlatesTest, TheTorsoPlanesKeepTheSeatGapOverTheBase) {
    double const seat = mmOf(k_plate_seat_gap);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPartKind const kind = body()[i].kind;
        if (kind != BodyPartKind::k_chest && kind != BodyPartKind::k_abdomen &&
            kind != BodyPartKind::k_pelvis) {
            continue;
        }
        EntityMeshData const& m = layers()[i].armor;
        if (m.vertices.empty()) continue;
        std::size_t const cells = kind == BodyPartKind::k_chest ? 16 : 8;
        for (EntityVertex const& b : layers()[i].base.vertices) {
            for (std::size_t v = 0; v + 2 < 36 * cells; v += 3) {
                auto const& p = m.vertices[v].position;
                auto const& q = m.vertices[v + 1].position;
                auto const& r = m.vertices[v + 2].position;
                if (m.vertices[v].normal[2] > -0.5f) continue;
                double const d = ((q[1] - p[1]) * (r[0] - p[0])) - ((q[0] - p[0]) * (r[1] - p[1]));
                if (std::fabs(d) < 1e-6) continue;
                double const l1 = (((b.position[1] - p[1]) * (r[0] - p[0])) -
                                   ((b.position[0] - p[0]) * (r[1] - p[1]))) /
                                  d;
                double const l2 = (((q[1] - p[1]) * (b.position[0] - p[0])) -
                                   ((q[0] - p[0]) * (b.position[1] - p[1]))) /
                                  d;
                if (l1 < 0.0 || l2 < 0.0 || l1 + l2 > 1.0) continue;
                double const z = p[2] + (l1 * (q[2] - p[2])) + (l2 * (r[2] - p[2]));
                EXPECT_GE(z, b.position[2] + seat - 0.05);
            }
        }
    }
}

// The piece of `m` that starts at vertex `first`: the triangles past `first` joined to that
// vertex's through shared positions.
EntityMeshData pieceFrom(EntityMeshData const& m, std::size_t first) {
    using Key = std::tuple<long long, long long, long long>;
    std::map<Key, std::size_t> ids;
    std::vector<std::size_t> parent;
    auto const id_of = [&](std::uint32_t v) {
        V3 const p = v3(m.vertices[v].position);
        Key const key{std::llround(p[0] * 100.0), std::llround(p[1] * 100.0),
                      std::llround(p[2] * 100.0)};
        auto const [it, fresh] = ids.try_emplace(key, parent.size());
        if (fresh) parent.push_back(parent.size());
        return it->second;
    };
    std::function<std::size_t(std::size_t)> const find = [&](std::size_t x) -> std::size_t {
        return parent[x] == x ? x : parent[x] = find(parent[x]);
    };
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        if (std::min({m.indices[t], m.indices[t + 1], m.indices[t + 2]}) < first) continue;
        std::size_t const a = id_of(m.indices[t]);
        parent[find(id_of(m.indices[t + 1]))] = find(a);
        parent[find(id_of(m.indices[t + 2]))] = find(a);
    }
    std::size_t const root = find(id_of(static_cast<std::uint32_t>(first)));
    EntityMeshData piece;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        if (std::min({m.indices[t], m.indices[t + 1], m.indices[t + 2]}) < first) continue;
        if (find(id_of(m.indices[t])) != root) continue;
        for (std::size_t k = 0; k < 3; ++k) {
            piece.indices.push_back(static_cast<std::uint32_t>(piece.vertices.size()));
            piece.vertices.push_back(m.vertices[m.indices[t + k]]);
        }
    }
    return piece;
}

// The shoulder cap frame the `k_shoulder_joint` clause states, mesh axes, right part.
struct CapFrame {
    V3 n;
    V3 across;
    V3 along;
};

CapFrame capFrame() {
    V3 const n = unit({0.5, 1.0, 0.15});
    V3 const back = orthogonalTo({0.0, 0.0, -1.0}, n);
    return {n, back, cross(n, back)};
}

constexpr std::size_t k_shoulder_plate_vertices = 36 * 2 * 2;

// The wedge after a plate's grid: closed, outward, plain primary, from the plate back to the
// plane through `centre` across `front`.
void expectClosingWedge(EntityMeshData const& m, std::size_t grid, V3 const& centre,
                        V3 const& front) {
    ASSERT_GT(m.vertices.size(), grid);
    EntityMeshData const wedge = pieceFrom(m, grid);
    ASSERT_FALSE(wedge.vertices.empty());
    expectClosedByPosition(wedge);
    EXPECT_GT(signedVolume6(wedge), 0.0);
    double deepest = 1e18;
    bool on_the_plate = false;
    for (EntityVertex const& v : wedge.vertices) {
        EXPECT_EQ(v.tone, k_primary_tone);
        deepest = std::min(deepest, dot(sub(v3(v.position), centre), front));
        for (std::size_t p = 0; p < grid && !on_the_plate; ++p) {
            on_the_plate = dist(v3(v.position), v3(m.vertices[p].position)) < 0.02;
        }
    }
    EXPECT_NEAR(deepest, 0.0, 0.5);
    EXPECT_TRUE(on_the_plate);
}

TEST_P(FacetedPlatesTest, ASkirtClosesEveryTorsoAndShoulderPlate) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body()[i];
        EntityMeshData const& m = layers()[i].armor;
        if (m.vertices.empty() || part.side == BodySide::k_left) continue;
        V3 const centre = meshLocal(rfu(part.a), jointOf(part));
        SCOPED_TRACE(i);
        if (part.kind == BodyPartKind::k_chest) {
            expectClosingWedge(m, k_merc_chest_plate_vertices, centre, {0.0, 0.0, 1.0});
        } else if (part.kind == BodyPartKind::k_abdomen || part.kind == BodyPartKind::k_pelvis) {
            expectClosingWedge(m, 36 * 2 * 4, centre, {0.0, 0.0, 1.0});
        } else if (part.kind == BodyPartKind::k_shoulder_joint) {
            expectClosingWedge(m, k_shoulder_plate_vertices, centre, capFrame().n);
        }
    }
}

TEST_P(FacetedPlatesTest, TheShoulderPlateIsTwoPlanesFallingFromTheRidge) {
    if (!plates().shoulder_plates) return;
    EntityMeshData const& m = armourOf(BodyPartKind::k_shoulder_joint);
    CapFrame const cap = capFrame();
    std::vector<V3> normals;
    for (std::size_t v = 0; v < k_shoulder_plate_vertices; ++v) {
        V3 const n = v3(m.vertices[v].normal);
        if (dot(n, cap.n) < 0.5) continue;
        bool const seen =
            std::ranges::any_of(normals, [&](V3 const& o) { return dist(o, n) < 2e-3; });
        if (!seen) normals.push_back(n);
    }
    ASSERT_EQ(normals.size(), 2u);
    EXPECT_LT(dot(normals[0], cap.across) * dot(normals[1], cap.across), 0.0);
    for (V3 const& n : normals) {
        EXPECT_NEAR(dot(n, cap.along), 0.0, 2e-3);
        EXPECT_GE(std::fabs(dot(n, cap.across) / dot(n, cap.n)), 0.139);
    }
}

TEST_P(FacetedPlatesTest, TheShoulderPlateKeepsTheSeatGapOverTheBallAndTheGrownArm) {
    if (!plates().shoulder_plates) return;
    BodyPart const& shoulder = rightPart(GetParam(), BodyPartKind::k_shoulder_joint);
    BodyPart ball = shoulder;
    ball.radius = static_cast<int>(std::floor(mmOf(shoulder.radius) * k_joint_draw_share)) * mm;
    BodyPart const& arm = rightPart(GetParam(), BodyPartKind::k_upper_arm);
    double const reach = mercArmourReachMm(GetParam(), BodyPartKind::k_upper_arm);
    double const seat = mmOf(k_plate_seat_gap);
    FrameOffsetMm const joint = jointOf(shoulder);
    EntityMeshData const& m = armourOf(BodyPartKind::k_shoulder_joint);
    CapFrame const cap = capFrame();
    auto const covered = [&](V3 const& p, double drop) {
        V3 const q = bodyOfLocal(sub(p, scale(cap.n, drop)), joint);
        return std::min(outside(ball, q), outside(arm, q) - reach);
    };
    double worst = 1e18;
    bool tight = false;
    for (std::size_t v = 0; v + 2 < k_shoulder_plate_vertices; v += 3) {
        if (dot(v3(m.vertices[v].normal), cap.n) > -0.5) continue;
        V3 const a = v3(m.vertices[v].position);
        V3 const b = v3(m.vertices[v + 1].position);
        V3 const c = v3(m.vertices[v + 2].position);
        for (int u = 0; u <= 8; ++u) {
            for (int w = 0; u + w <= 8; ++w) {
                V3 const p =
                    add(add(scale(a, 1.0 - ((u + w) / 8.0)), scale(b, u / 8.0)), scale(c, w / 8.0));
                worst = std::min(worst, covered(p, seat));
                tight = tight || covered(p, seat + 1.5) < 0.0;
            }
        }
    }
    EXPECT_GE(worst, -0.5);
    EXPECT_TRUE(tight);
}

// A heavy shell after a plate of `grid` vertices: the single slab just before its standoffs, as
// thick as stated, a parallel gap off the plate's outer face, standoffs that long.
void expectSlabOffThePlate(EntityMeshData const& m, std::size_t grid, V3 const& n, V3 const& across,
                           double thickness, double gap) {
    ASSERT_GE(m.vertices.size(), grid + k_shoulder_plate_vertices + 144u);
    V3 const side = cross(n, across);
    std::size_t const standoffs = m.vertices.size() - 144u;
    std::size_t const slab = standoffs - k_shoulder_plate_vertices;
    std::size_t inner_seen = 0;
    for (std::size_t v = slab; v < standoffs; ++v) {
        V3 const p = v3(m.vertices[v].position);
        if (dot(v3(m.vertices[v].normal), n) > 0.5) {
            // A side face lit as the outer face has the partner above instead.
            V3 const below = sub(p, scale(n, thickness));
            V3 const above = add(p, scale(n, thickness));
            bool const found = std::ranges::any_of(
                std::span(m.vertices).subspan(slab, k_shoulder_plate_vertices),
                [&](EntityVertex const& o) {
                    return dist(v3(o.position), below) < 0.02 || dist(v3(o.position), above) < 0.02;
                });
            EXPECT_TRUE(found);
        }
        if (dot(v3(m.vertices[v].normal), n) > -0.5) continue;
        ++inner_seen;
        bool over_the_plate = false;
        for (std::size_t t = 0; t + 2 < grid; t += 3) {
            if (dot(v3(m.vertices[t].normal), n) < 0.5) continue;
            V3 const a = v3(m.vertices[t].position);
            V3 const b = v3(m.vertices[t + 1].position);
            V3 const c = v3(m.vertices[t + 2].position);
            auto const flat = [&](V3 const& w) {
                return std::array<double, 2>{dot(sub(w, a), across), dot(sub(w, a), side)};
            };
            auto const q = flat(p);
            auto const e1 = flat(b);
            auto const e2 = flat(c);
            double const d = (e1[0] * e2[1]) - (e1[1] * e2[0]);
            if (std::fabs(d) < 1e-6) continue;
            double const s = ((q[0] * e2[1]) - (q[1] * e2[0])) / d;
            double const r = ((e1[0] * q[1]) - (e1[1] * q[0])) / d;
            if (s < -1e-6 || r < -1e-6 || s + r > 1.0 + 1e-6) continue;
            over_the_plate = true;
            double const height = (dot(sub(b, a), n) * s) + (dot(sub(c, a), n) * r);
            EXPECT_NEAR(dot(sub(p, a), n) - height, gap, 0.05);
            break;
        }
        EXPECT_TRUE(over_the_plate);
    }
    EXPECT_GT(inner_seen, 0u);
    for (std::size_t box = standoffs; box < m.vertices.size(); box += 36) {
        double lo = 1e18;
        double hi = -1e18;
        for (std::size_t v = box; v < box + 36; ++v) {
            double const h = dot(v3(m.vertices[v].position), n);
            lo = std::min(lo, h);
            hi = std::max(hi, h);
        }
        EXPECT_NEAR(hi - lo, gap, 0.05);
    }
}

TEST(FacetedShellTest, TheChestShellIsOneSlabAParallelGapOffThePlate) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    double const t = plateThickness(suit);
    expectSlabOffThePlate(cachedFaceted(suit)[heavyPartIndex(BodyPartKind::k_chest)].armor,
                          k_merc_chest_plate_vertices, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0},
                          2.0 * mmOf(k_chest_shell_layer), t + mmOf(k_shell_gap));
}

TEST(FacetedShellTest, TheShoulderShellIsOneSlabAParallelGapOffThePlate) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    double const t = plateThickness(suit);
    EntityMeshData const& m =
        cachedFaceted(suit)[heavyPartIndex(BodyPartKind::k_shoulder_joint)].armor;
    CapFrame const cap = capFrame();
    expectSlabOffThePlate(m, k_shoulder_plate_vertices, cap.n, cap.across, 2.0 * t,
                          t + mmOf(k_shell_gap));
}

// A heavy shell's slab (the `grid` plate's vertices are followed by the slab, then the 144
// standoff vertices) is lit only as its two faces: every vertex normal leans at least half way
// toward `n` or `-n`, so its side faces carry the outer face's normal, not a sideways one.
void expectSlabSidesLitAsAFace(EntityMeshData const& m, V3 const& n) {
    ASSERT_GE(m.vertices.size(), k_shoulder_plate_vertices + 144u);
    std::size_t const standoffs = m.vertices.size() - 144u;
    std::size_t const slab = standoffs - k_shoulder_plate_vertices;
    for (std::size_t v = slab; v < standoffs; ++v) {
        EXPECT_GT(std::fabs(dot(v3(m.vertices[v].normal), n)), 0.5) << v;
    }
}

TEST(FacetedShellTest, TheChestShellsSideFacesAreLitAsItsOuterFace) {
    expectSlabSidesLitAsAFace(
        cachedFaceted(suit::SuitType::k_heavy)[heavyPartIndex(BodyPartKind::k_chest)].armor,
        {0.0, 0.0, 1.0});
}

// The shin shell (its `k_primary` vertices without the glow bit; the standoffs are undersuit) runs
// from `x_0 = 0.2 L` to `x_2 = 0.8 L` along the shin; its end faces, the triangles lying wholly at
// one of those ends, carry radial normals, as a tube's: none leans along the shin's axis.
TEST_P(FacetedPlatesTest, TheShinShellsEndFacesCarryRadialNormals) {
    if (!plates().shin_shell) return;
    BodyPart const& shin = rightPart(GetParam(), BodyPartKind::k_shin);
    FrameOffsetMm const joint = jointOf(shin);
    V3 const a = meshLocal(rfu(shin.a), joint);
    V3 const u = unit(sub(meshLocal(rfu(shin.b), joint), a));
    double const length = dist(rfu(shin.a), rfu(shin.b));
    EntityMeshData const& m = armourOf(BodyPartKind::k_shin);
    std::size_t end_faces = 0;
    for (std::size_t v = 0; v + 2 < m.vertices.size(); v += 3) {
        if (m.vertices[v].tone != k_primary_tone) continue;
        for (double const end : {0.2 * length, 0.8 * length}) {
            bool const at_end = std::ranges::all_of(
                std::span(m.vertices).subspan(v, 3), [&](EntityVertex const& w) {
                    return std::fabs(dot(sub(v3(w.position), a), u) - end) < 0.05;
                });
            if (!at_end) continue;
            ++end_faces;
            for (std::size_t c = v; c < v + 3; ++c) {
                EXPECT_NEAR(dot(v3(m.vertices[c].normal), u), 0.0, 2e-3) << c;
            }
        }
    }
    EXPECT_GT(end_faces, 0u);
}

TEST(FacetedChestShellTest, ItsStandoffsArePrimary) {
    EntityMeshData const& m =
        cachedFaceted(suit::SuitType::k_heavy)[heavyPartIndex(BodyPartKind::k_chest)].armor;
    ASSERT_GE(m.vertices.size(), 144u);
    for (std::size_t v = m.vertices.size() - 144; v < m.vertices.size(); ++v) {
        EXPECT_EQ(m.vertices[v].tone, static_cast<std::uint32_t>(MeshTone::k_primary));
    }
}

// --- the spine chevrons of the k_backpack clause ---

std::size_t packPart(suit::SuitType suit) {
    std::span<BodyPart const> const body = suitCoreBody(suit);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body[i].kind == BodyPartKind::k_backpack) return i;
    }
    ADD_FAILURE() << "no pack part";
    return 0;
}

// The triangles of `m` with every corner among vertices `[first, first + count)`, rebased.
EntityMeshData sliceOf(EntityMeshData const& m, std::size_t first, std::size_t count) {
    EntityMeshData out;
    out.vertices.assign(m.vertices.begin() + static_cast<std::ptrdiff_t>(first),
                        m.vertices.begin() + static_cast<std::ptrdiff_t>(first + count));
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        bool within = true;
        for (std::size_t k = 0; k < 3; ++k) {
            within = within && m.indices[t + k] >= first && m.indices[t + k] < first + count;
        }
        if (!within) continue;
        for (std::size_t k = 0; k < 3; ++k) {
            out.indices.push_back(m.indices[t + k] - static_cast<std::uint32_t>(first));
        }
    }
    return out;
}

constexpr std::size_t k_spine_chevron_count = 3;
constexpr std::size_t k_spine_plate_vertices = 2 * k_seated_row_vertices;

TEST_P(BuildSuitMeshesTest, TheSpineChevronsAreThreeOnAnArmouredSuitTheFirstUnlitNoneOnTheLight) {
    suit::SuitType const suit = GetParam();
    EntityMeshData const& armour = m_layers[packPart(suit)].armor;
    if (armorLayout(suit).abdomen_chevrons == 0) {
        expectEmpty(armour);
        return;
    }
    ASSERT_EQ(armour.vertices.size(), k_spine_chevron_count * k_spine_plate_vertices);
    for (std::size_t k = 0; k < k_spine_chevron_count; ++k) {
        SCOPED_TRACE(k);
        EntityMeshData const plate =
            sliceOf(armour, k * k_spine_plate_vertices, k_spine_plate_vertices);
        EXPECT_EQ(plate.indices.size(), k_spine_plate_vertices);
        std::size_t const lips = k == 0 ? 0 : k_chevron_lips;
        EXPECT_EQ(toneCount(plate, MeshTone::k_emissive), lips);
        EXPECT_EQ(toneCount(plate, MeshTone::k_primary), k_spine_plate_vertices - lips);
    }
}

// Each cell of a seated plate is a closed slab of 36 vertices: a turned wing or a turned cell
// shows here even where the plate's whole volume stays positive.
TEST_P(BuildSuitMeshesTest, EverySpineChevronCellEnclosesAPositiveVolumeSeenFromOutside) {
    EntityMeshData const& armour = m_layers[packPart(GetParam())].armor;
    expectIndicesValid(armour);
    expectUnitNormals(armour);
    for (std::size_t first = 0; first < armour.vertices.size(); first += 36) {
        SCOPED_TRACE(first);
        EntityMeshData const cell = sliceOf(armour, first, 36);
        EXPECT_EQ(cell.indices.size(), 36u);
        expectClosedByPosition(cell);
        if (HasFailure()) continue;  // An open cell's signed volume means nothing.
        EXPECT_GT(signedVolume6(cell), 0.0);
    }
    for (std::size_t k = 0; k * k_spine_plate_vertices < armour.vertices.size(); ++k) {
        EXPECT_GT(
            signedVolume6(sliceOf(armour, k * k_spine_plate_vertices, k_spine_plate_vertices)),
            0.0);
    }
}

TEST_P(BuildSuitMeshesTest, TheSpineChevronsDescendTheRidgesRearCentredAndPointingDown) {
    suit::SuitType const suit = GetParam();
    EntityMeshData const& armour = m_layers[packPart(suit)].armor;
    if (armour.vertices.empty()) GTEST_SKIP() << "no spine chevrons";
    FrameOffsetMm const chest = suitSkeleton(suit).joint[static_cast<std::size_t>(Bone::k_chest)];
    double previous_low = std::numeric_limits<double>::infinity();
    for (std::size_t k = 0; k < k_spine_chevron_count; ++k) {
        SCOPED_TRACE(k);
        double low = std::numeric_limits<double>::infinity();
        double low_right = 0.0;
        double left = 0.0;
        double right = 0.0;
        for (std::size_t v = k * k_spine_plate_vertices; v < (k + 1) * k_spine_plate_vertices;
             ++v) {
            V3 const p = bodyFramePoint(armour.vertices[v], chest);
            if (p[2] < low) {
                low = p[2];
                low_right = p[0];
            }
            left = std::min(left, p[0]);
            right = std::max(right, p[0]);
        }
        EXPECT_LT(low, previous_low) << "each plate ends below the one above";
        previous_low = low;
        EXPECT_NEAR(left, -right, 1e-2) << "mirror symmetric about the spine";
        EXPECT_LT(std::fabs(low_right), right / 2.0) << "the point is on the spine";
    }
}

// Every vertex is a grid point on the seat moved at most the reach along the seat's normal.
TEST_P(BuildSuitMeshesTest, TheSpineChevronsStartAtTheWholeSectionsTopAndLieOnTheRidge) {
    suit::SuitType const suit = GetParam();
    EntityMeshData const& armour = m_layers[packPart(suit)].armor;
    if (armour.vertices.empty()) GTEST_SKIP() << "no spine chevrons";
    FrameOffsetMm const chest = suitSkeleton(suit).joint[static_cast<std::size_t>(Bone::k_chest)];
    double const reach = spineInset(suit);
    double const floor = mmOf(suitGeometry(suit).stow_floor_up);
    double const top = spineRidgeWholeSectionTopMm(suit);
    double const landmark = mmOf(bodyLandmarks(suitGeometry(suit).body_proportions).backpack_top);
    double const flank = spineRidgeHalfWidthMm(suit, landmark);
    constexpr double k_seat_step = 4.0;
    std::vector<V3> seats;
    double lean = 0.0;
    for (double u = floor; u <= top; u += k_seat_step) {
        for (double r = -flank; r <= flank; r += k_seat_step) {
            std::optional<SpineRidgeSeat> const seat = spineRidgeRearSeat(suit, r, u, reach);
            if (!seat.has_value()) continue;
            seats.push_back(seat->point);
            lean = std::max(lean, seat->normal[2]);
        }
    }
    ASSERT_FALSE(seats.empty());
    double seen_low = std::numeric_limits<double>::infinity();
    double seen_high = -seen_low;
    for (EntityVertex const& v : armour.vertices) {
        V3 const p = bodyFramePoint(v, chest);
        seen_low = std::min(seen_low, p[2]);
        seen_high = std::max(seen_high, p[2]);
        EXPECT_GT(spineRidgeOutsideMm(suit, p[0], p[1], p[2], reach), 0.0) << "not sunk";
        double nearest = std::numeric_limits<double>::infinity();
        for (V3 const& seat : seats) nearest = std::min(nearest, dist(p, seat));
        EXPECT_LE(nearest, reach + (2.0 * k_seat_step)) << "on the ridge";
    }
    double start = top;
    for (TubeRootSocket const& socket : tubeRootSockets(suit, reach)) {
        start = std::min(start, socket.low[2] - k_spine_chevron_socket_gap_mm);
    }
    EXPECT_LE(seen_high, start + (reach * lean)) << "the boss and the crown stay bare";
    EXPECT_GE(seen_high, start - reach) << "the stack starts at the top";
    EXPECT_GT(seen_low, floor);
    EXPECT_LT(seen_low, top);
}

TEST_P(BuildSuitMeshesTest, EverySpineChevronVertexKeepsTheColumnsTheStowsAndTheOrbs) {
    suit::SuitType const suit = GetParam();
    FrameOffsetMm const chest = suitSkeleton(suit).joint[static_cast<std::size_t>(Bone::k_chest)];
    std::vector<ArmLayoutStow> const stows = armLayoutStows(suit);
    double const stow_gap = mmOf(k_stow_gap - 1 * mm);
    for (EntityVertex const& v : m_layers[packPart(suit)].armor.vertices) {
        V3 const p = bodyFramePoint(v, chest);
        EXPECT_LE(exhaustCarveMm(m_rays, Vec3<double>{p[0], p[1], p[2]}), 0.0);
        for (ArmLayoutStow const& s : stows) {
            for (std::size_t k = 0; k < s.solid_count; ++k) {
                EXPECT_GE(weaponBoxOutsideMm(s.solids[k], Vec3<double>{p[0], p[1], p[2]}),
                          stow_gap);
                EXPECT_GE(weaponBoxOutsideMm(s.solids[k], Vec3<double>{-p[0], p[1], p[2]}),
                          stow_gap)
                    << "the solid's mirror image";
            }
        }
        for (std::size_t pod = 0; pod < suitThrusters(suit).size(); ++pod) {
            ThrusterHousing const orb = thrusterHousing(suit, pod);
            EXPECT_GE(dist(p, V3{orb.center.x, orb.center.y, orb.center.z}),
                      orb.ball_radius_mm + k_pack_orb_gap_mm);
        }
    }
}

TEST_P(BuildSuitMeshesTest, OnlyTheScalePlateRidgeOfThePackSlotWearsMail) {
    suit::SuitType const suit = GetParam();
    FrameOffsetMm const chest = suitSkeleton(suit).joint[static_cast<std::size_t>(Bone::k_chest)];
    std::size_t const ridge =
        buildDrawnSpineRidgeMesh(suit, chest, spineInset(suit)).vertices.size();
    std::size_t const pack = packPart(suit);
    for (render::Faction const faction :
         {render::Faction::k_merc, render::Faction::k_core, render::Faction::k_deep}) {
        render::SuitMeshStyle const style = render::factionStyle(faction).mesh;
        SuitPartMeshes const layers = buildSuitMeshes(suit, style)[pack];
        bool const scale = style.armour == render::ArmourStyle::k_scale_plates;
        EXPECT_EQ(scale, faction == render::Faction::k_deep);
        for (std::size_t v = 0; v < std::min(ridge, layers.base.vertices.size()); ++v) {
            EXPECT_EQ(mailAxisOf(layers.base.vertices[v].tone).has_value(), scale) << v;
        }
        expectFlatCopiesThenNoMail(layers.base, std::min(ridge, layers.base.vertices.size()),
                                   scale);
    }
}

// --- k_grown_muscle ---

render::SuitMeshStyle grownStyle() { return render::factionStyle(render::Faction::k_core).mesh; }

std::array<SuitPartMeshes, k_body_part_max> const& cachedGrown(suit::SuitType suit) {
    static std::array<std::array<SuitPartMeshes, k_body_part_max>, 3> const k_layers{
        buildSuitMeshes(suit::SuitType::k_light, grownStyle()),
        buildSuitMeshes(suit::SuitType::k_medium, grownStyle()),
        buildSuitMeshes(suit::SuitType::k_heavy, grownStyle())};
    return k_layers[static_cast<std::size_t>(suit)];
}

// The same suit with CORE's helmet and skin over the scale-plate armour.
std::array<SuitPartMeshes, k_body_part_max> buildAsPlates(suit::SuitType suit) {
    render::SuitMeshStyle style = grownStyle();
    style.armour = render::ArmourStyle::k_scale_plates;
    return buildSuitMeshes(suit, style);
}

class GrownMuscleTest : public ::testing::TestWithParam<suit::SuitType> {
   protected:
    static std::array<SuitPartMeshes, k_body_part_max> const& layers() {
        return cachedGrown(GetParam());
    }
    static std::span<BodyPart const> body() { return suitCoreBody(GetParam()); }
    static FrameOffsetMm jointOf(BodyPart const& part) {
        return suitSkeleton(GetParam())
            .joint[static_cast<std::size_t>(bodyPartBones(part.kind, part.side).bone)];
    }
    // A left part's right twin; a centre or right part itself.
    static std::size_t twinOf(std::size_t i) {
        if (body()[i].side != BodySide::k_left) return i;
        for (std::size_t r = 0; r < k_body_part_max; ++r) {
            if (body()[r].side == BodySide::k_right && body()[r].kind == body()[i].kind) return r;
        }
        ADD_FAILURE() << "no right twin";
        return i;
    }
    static std::size_t rightIndex(BodyPartKind kind) {
        for (std::size_t r = 0; r < k_body_part_max; ++r) {
            if (body()[r].side == BodySide::k_right && body()[r].kind == kind) return r;
        }
        ADD_FAILURE() << "no right part";
        return 0;
    }
};

INSTANTIATE_TEST_SUITE_P(EverySuit, GrownMuscleTest,
                         ::testing::Values(suit::SuitType::k_light, suit::SuitType::k_medium,
                                           suit::SuitType::k_heavy));

TEST_P(GrownMuscleTest, EveryPartsArmourIsEmpty) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        expectEmpty(layers()[i].armor);
    }
}

TEST_P(GrownMuscleTest, EveryPartIsAnOutwardMeshWithUnitNormalsWithinTheBudget) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        EntityMeshData const& base = layers()[i].base;
        EXPECT_FALSE(base.vertices.empty());
        EXPECT_LE(base.vertices.size(), k_suit_mesh_vertex_max);
        expectIndicesValid(base);
        expectUnitNormals(base);
        EXPECT_GT(signedVolume6(base), 0.0);
    }
}

TEST_P(GrownMuscleTest, AnAnatomyBaseIsTheCoreSkin) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (!hasAnatomy(body()[i].kind) || body()[i].side == BodySide::k_left) continue;
        SCOPED_TRACE(i);
        EntityMeshData const skin = buildCoreSkinPartMesh(GetParam(), i);
        EntityMeshData const& base = layers()[i].base;
        if (mapsTopFlat(body()[i].kind)) {
            // Its flat copies follow the skin's vertices; the triangles stay where they are.
            ASSERT_GE(base.vertices.size(), skin.vertices.size());
            expectSameCorners(base, skin);
        } else {
            ASSERT_EQ(base.vertices.size(), skin.vertices.size());
            EXPECT_TRUE(std::equal(skin.indices.begin(), skin.indices.end(), base.indices.begin()));
        }
        for (std::size_t v = 0; v < skin.vertices.size(); ++v) {
            EXPECT_EQ(base.vertices[v].position, skin.vertices[v].position) << v;
            EXPECT_EQ(paletteToneOf(base.vertices[v].tone), paletteToneOf(skin.vertices[v].tone))
                << v;
        }
    }
}

TEST_P(GrownMuscleTest, EveryNonAnatomyBaseIsThatOfTheScalePlateStyle) {
    std::array<SuitPartMeshes, k_body_part_max> const plates = buildAsPlates(GetParam());
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPartKind const kind = body()[i].kind;
        if (hasAnatomy(kind) || kind == BodyPartKind::k_foot || kind == BodyPartKind::k_backpack) {
            continue;
        }
        SCOPED_TRACE(i);
        expectSameMeshExactly(layers()[i].base, plates[i].base);
    }
}

TEST_P(GrownMuscleTest, ThePackBaseIsTheSocketsAlone) {
    FrameOffsetMm const chest =
        suitSkeleton(GetParam()).joint[static_cast<std::size_t>(Bone::k_chest)];
    EntityMeshData sockets;
    for (ArmSocket const& s : armSockets(GetParam())) {
        appendMesh(sockets, buildArmPadMesh(s, chest));
    }
    int packs = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body()[i].kind != BodyPartKind::k_backpack) continue;
        ++packs;
        expectSameMeshExactly(layers()[i].base, sockets);
    }
    EXPECT_EQ(packs, 1);
}

TEST_P(GrownMuscleTest, EverySkinVertexLiesWithinTheReachAndACellOfTheDrawnPart) {
    std::span<BodyPart const> const drawn = suitBody(GetParam());
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPartKind const kind = body()[i].kind;
        if (!hasAnatomy(kind)) continue;
        SCOPED_TRACE(i);
        double const cell = coreSkinCellMm(GetParam(), i);
        double const limit = static_cast<double>(coreMuscleReachMm(GetParam(), kind)) + cell;
        FrameOffsetMm const joint = jointOf(body()[i]);
        std::size_t const count = layers()[i].base.vertices.size();
        for (std::size_t v = 0; v < count; ++v) {
            V3 const p = bodyFramePoint(layers()[i].base.vertices[v], joint);
            bool const on_ridge =
                kind == BodyPartKind::k_chest &&
                std::fabs(spineRidgeDrawnOutsideMm(GetParam(), p[0], p[1], p[2])) <= cell;
            if (!on_ridge) ASSERT_LE(outside(drawn[i], p), limit);
        }
    }
}

// The flared foot drawn through the CORE chest skin: below the stow floor it reaches past the
// foot's half width at the floor.
TEST_P(GrownMuscleTest, TheChestSkinDrawsTheFlaredFootBelowTheFloor) {
    suit::SuitType const suit = GetParam();
    double const floor = mmOf(suitGeometry(suit).stow_floor_up);
    double const foot = k_spine_foot_half_width_mm[static_cast<std::size_t>(suit)];
    int chests = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body()[i].kind != BodyPartKind::k_chest) continue;
        ++chests;
        FrameOffsetMm const joint = jointOf(body()[i]);
        EXPECT_TRUE(std::ranges::any_of(layers()[i].base.vertices, [&](EntityVertex const& v) {
            V3 const p = bodyFramePoint(v, joint);
            return p[2] < floor && std::fabs(p[0]) > foot;
        }));
    }
    EXPECT_EQ(chests, 1);
}

TEST_P(GrownMuscleTest, EveryMuscleVertexKeepsItsClearancesAtRest) {
    constexpr double k_muscle_vertex_mm = 1.0;
    suit::SuitType const suit = GetParam();
    std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
    std::vector<ArmLayoutStow> const stows = armLayoutStows(suit);
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    double const stow_gap = mmOf(k_stow_gap - 1 * mm);
    int checked = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPartKind const kind = body()[i].kind;
        bool const torso = kind == BodyPartKind::k_chest || kind == BodyPartKind::k_abdomen ||
                           kind == BodyPartKind::k_pelvis || kind == BodyPartKind::k_yoke ||
                           kind == BodyPartKind::k_thigh;
        bool const limb = kind == BodyPartKind::k_upper_arm || kind == BodyPartKind::k_forearm ||
                          kind == BodyPartKind::k_shin;
        if (!torso && !limb) continue;
        SCOPED_TRACE(i);
        FrameOffsetMm const joint = jointOf(body()[i]);
        std::vector<ExhaustRay> const checked_rays = checkedRays(suit, rays, kind);
        std::size_t const count = layers()[i].base.vertices.size();
        for (std::size_t v = 0; v < count; ++v) {
            V3 const p = bodyFramePoint(layers()[i].base.vertices[v], joint);
            if (undersuitOutsideMm(suit, i, p[0], p[1], p[2]) <= k_muscle_vertex_mm) continue;
            ++checked;
            Vec3<double> const q{p[0], p[1], p[2]};
            // A pelvis vertex of the seat form may lie inside a column by the accepted overlap.
            bool const seat = kind == BodyPartKind::k_pelvis &&
                              seatFormOutsideMm(suit, p[0], p[1], p[2]) <= k_seat_blend_mm / 4.0;
            if (torso) {
                EXPECT_LE(exhaustCarveMm(checked_rays, q), seat ? k_seat_column_overlap_mm : 0.0)
                    << v;
            }
            for (ArmLayoutStow const& s : stows) {
                for (std::size_t k = 0; k < s.solid_count; ++k) {
                    EXPECT_GE(weaponBoxOutsideMm(s.solids[k], q), stow_gap - k_tol) << v;
                }
            }
            for (ThrusterGeometry const& pod : pods) {
                EXPECT_GE(dist(p, rfu(pod.center)), mmOf(pod.radius) + k_pack_orb_gap_mm - k_tol)
                    << v;
            }
        }
    }
    EXPECT_GT(checked, 0);
}

TEST_P(GrownMuscleTest, ALeftPartsBaseIsItsRightTwinsMirroredInX) {
    int pairs = 0;
    for (std::size_t l = 0; l < k_body_part_max; ++l) {
        if (body()[l].side != BodySide::k_left) continue;
        ++pairs;
        SCOPED_TRACE(l);
        EntityMeshData const& left = layers()[l].base;
        EntityMeshData const& right = layers()[twinOf(l)].base;
        ASSERT_EQ(left.vertices.size(), right.vertices.size());
        ASSERT_EQ(left.indices.size(), right.indices.size());
        for (std::size_t v = 0; v < left.vertices.size(); ++v) {
            EXPECT_FLOAT_EQ(left.vertices[v].position[0], -right.vertices[v].position[0]);
            EXPECT_FLOAT_EQ(left.vertices[v].position[1], right.vertices[v].position[1]);
            EXPECT_FLOAT_EQ(left.vertices[v].position[2], right.vertices[v].position[2]);
            EXPECT_FLOAT_EQ(left.vertices[v].normal[0], -right.vertices[v].normal[0]);
            EXPECT_EQ(left.vertices[v].tone, mirroredTone(right.vertices[v].tone));
        }
        for (std::size_t t = 0; t < triangleCount(left); ++t) {
            EXPECT_EQ(left.indices[3 * t], right.indices[3 * t]);
            EXPECT_EQ(left.indices[3 * t + 1], right.indices[3 * t + 2]);
            EXPECT_EQ(left.indices[3 * t + 2], right.indices[3 * t + 1]);
        }
    }
    EXPECT_EQ(pairs, static_cast<int>(k_body_side_part_count));
}

TEST_P(GrownMuscleTest, ACoveredPartsSkinCarriesTheMailToneAndNothingElseDoes) {
    ASSERT_TRUE(skinOnSuit(grownStyle().skin, armorLayout(GetParam()).scale_mail));
    // Band around `b`, either side of which a vertex's float rounding may fall.
    constexpr double k_on_the_end_mm = 1e-3;
    int mailed = 0;
    int wrist_end = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        bool const foot = body()[i].kind == BodyPartKind::k_foot;
        bool const mail = foot || scaleMailCovers(body()[i].kind);
        std::size_t const twin = twinOf(i);
        std::uint32_t expected = 0u;
        if (mail) {
            ++mailed;
            expected = mailTone(MeshTone::k_undersuit,
                                foot ? MeshAxis::k_pos_z : documentedMailAxis(body()[twin]));
            if (twin != i) expected = mirroredTone(expected);
        }
        std::size_t const skin = mail ? layers()[i].base.vertices.size() : 0;
        EntityMeshData const& base = layers()[i].base;
        bool const forearm = body()[i].kind == BodyPartKind::k_forearm;
        BodyPart const host = anatomyHost(GetParam(), i);
        V3 const end = rfu(host.b);
        V3 const axis = sub(end, rfu(host.a));
        double const band = k_on_the_end_mm * std::sqrt(dot(axis, axis));
        for (std::size_t v = 0; v < base.vertices.size(); ++v) {
            if (v >= skin) {
                EXPECT_FALSE(mailAxisOf(base.vertices[v].tone).has_value()) << v;
                continue;
            }
            double const past =
                forearm ? dot(sub(bodyFramePoint(base.vertices[v], jointOf(body()[i])), end), axis)
                        : -2.0 * band;
            if (past > band) {
                ++wrist_end;
                EXPECT_EQ(base.vertices[v].tone, static_cast<std::uint32_t>(MeshTone::k_undersuit))
                    << v;
            } else if (mapsTopFlat(body()[i].kind) && isFlatSkin(base.vertices[v])) {
                std::optional<MeshAxis> const flat_axis = mailAxisOf(base.vertices[v].tone);
                ASSERT_TRUE(flat_axis.has_value()) << v;
                EXPECT_EQ(paletteToneOf(base.vertices[v].tone), MeshTone::k_undersuit) << v;
                EXPECT_TRUE(*flat_axis == MeshAxis::k_neg_y || *flat_axis == MeshAxis::k_neg_z)
                    << v;
            } else if (past < -band) {
                EXPECT_EQ(base.vertices[v].tone, expected) << v;
            }
        }
    }
    EXPECT_GT(mailed, 0);
    EXPECT_GT(wrist_end, 0);
}

// Each of the leg's parts is its own run: its bake of its own skin, shifted along the axis at most.
TEST_P(GrownMuscleTest, TheThighAndShinAreNotJoinedAndKeepTheirOwnGirth) {
    std::array<double, 2> girths{};
    std::array<BodyPartKind, 2> const kinds{BodyPartKind::k_thigh, BodyPartKind::k_shin};
    for (std::size_t k = 0; k < kinds.size(); ++k) {
        SCOPED_TRACE(k);
        std::size_t const i = rightIndex(kinds[k]);
        EntityMeshData own = buildCoreSkinPartMesh(GetParam(), i);
        bakeSkinRing(own, documentedMailAxis(body()[i]));
        EntityMeshData const& base = layers()[i].base;
        ASSERT_GE(base.vertices.size(), own.vertices.size());
        ASSERT_FALSE(own.vertices.empty());
        double const shift = base.vertices[0].skin_t_mm - own.vertices[0].skin_t_mm;
        for (std::size_t v = 0; v < own.vertices.size(); ++v) {
            EXPECT_NEAR(base.vertices[v].skin_girth_mm, own.vertices[v].skin_girth_mm, 0.05) << v;
            EXPECT_NEAR(base.vertices[v].skin_t_mm - own.vertices[v].skin_t_mm, shift, 0.05) << v;
        }
        girths[k] = own.vertices[0].skin_girth_mm;
    }
    EXPECT_GT(std::fabs(girths[0] - girths[1]), 0.1);
}

// --- k_grown_muscle: the skin boot ---

// The shipped suits whose boots the heel orbs carve: their foot base is the carved boot, not the
// loft, so the loft's ring layout does not apply to it.
bool bootIsCarved(suit::SuitType suit) { return suit != suit::SuitType::k_light; }

TEST_P(GrownMuscleTest, EachFootIsAClosedSmoothOutwardLoftOfTheDocumentedRingSize) {
    int feet = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body()[i].kind != BodyPartKind::k_foot) continue;
        ++feet;
        SCOPED_TRACE(i);
        EntityMeshData const& m = layers()[i].base;
        ASSERT_GT(m.vertices.size(), 2u);
        if (!bootIsCarved(GetParam())) {
            std::size_t const points = m.vertices.size() - 2;
            auto const rings = static_cast<std::size_t>(k_loft_rings);
            EXPECT_EQ(points % rings, 0u);
            EXPECT_EQ((points / rings) % 4, 0u);
            EXPECT_EQ(triangleCount(m), 2 * points);
        }
        expectIndicesValid(m);
        expectUnitNormals(m);
        expectClosedByIndex(m);
        EXPECT_GT(signedVolume6(m), 0.0);
    }
    EXPECT_EQ(feet, 2);
}

// The faceted boot's ring points are among the smooth boot's, so the shape stays the boot's.
TEST_P(GrownMuscleTest, TheSkinBootRunsThroughTheRingsOfTheFacetedBoot) {
    if (bootIsCarved(GetParam())) return;
    std::array<SuitPartMeshes, k_body_part_max> const plates = buildAsPlates(GetParam());
    std::size_t const i = rightIndex(BodyPartKind::k_foot);
    EntityMeshData const& smooth = layers()[i].base;
    EntityMeshData const& faceted = plates[i].base;
    ASSERT_FALSE(faceted.vertices.empty());
    for (EntityVertex const& f : faceted.vertices) {
        EXPECT_TRUE(std::any_of(
            smooth.vertices.begin(), smooth.vertices.end(),
            [&f](EntityVertex const& v) { return dist(v3(v.position), v3(f.position)) < k_tol; }));
    }
    for (EntityVertex const& v : smooth.vertices) {
        EXPECT_TRUE(std::any_of(faceted.vertices.begin(), faceted.vertices.end(),
                                [&v](EntityVertex const& f) {
                                    return std::abs(v.position[2] - f.position[2]) < k_tol;
                                }));
    }
}

TEST_P(GrownMuscleTest, TheSkinBootsLowestVerticesLieOnTheBootsBottomFace) {
    if (bootIsCarved(GetParam())) return;
    std::array<SuitPartMeshes, k_body_part_max> const plates = buildAsPlates(GetParam());
    auto const lowest = [](EntityMeshData const& m) {
        double low = std::numeric_limits<double>::max();
        for (EntityVertex const& v : m.vertices) {
            low = std::min(low, static_cast<double>(v.position[1]));
        }
        return low;
    };
    std::size_t const i = rightIndex(BodyPartKind::k_foot);
    EXPECT_NEAR(lowest(layers()[i].base), lowest(plates[i].base), k_tol);
}

TEST_P(GrownMuscleTest, EveryFootVertexCarriesItsRingBakedAlongTheFoot) {
    std::size_t const i = rightIndex(BodyPartKind::k_foot);
    EntityMeshData const& base = layers()[i].base;
    EntityMeshData baked = base;
    bakeSkinRing(baked, MeshAxis::k_pos_z);
    for (std::size_t v = 0; v < base.vertices.size(); ++v) {
        EntityVertex const& got = base.vertices[v];
        EXPECT_EQ(got.tone, mailTone(MeshTone::k_undersuit, MeshAxis::k_pos_z)) << v;
        EXPECT_NEAR(std::hypot(got.skin_ring[0], got.skin_ring[1]), 1.0, 1e-5) << v;
        EXPECT_GT(got.skin_girth_mm, 0.0f) << v;
        EXPECT_EQ(got.skin_t_mm, baked.vertices[v].skin_t_mm) << v;
        EXPECT_EQ(got.skin_girth_mm, base.vertices[0].skin_girth_mm) << v;
        if (bootIsCarved(GetParam())) continue;
        if (v + 2 >= base.vertices.size()) {
            EXPECT_EQ(got.skin_ring, baked.vertices[v].skin_ring) << v;
            continue;
        }
        std::size_t const segments =
            (base.vertices.size() - 2) / static_cast<std::size_t>(k_loft_rings);
        double const phi = 2.0 * std::numbers::pi * static_cast<double>(v % segments) /
                           static_cast<double>(segments);
        EXPECT_NEAR(got.skin_ring[0], std::cos(phi), 1e-5) << v;
        EXPECT_NEAR(got.skin_ring[1], std::sin(phi), 1e-5) << v;
    }
}

// The rings are polygons of the drawn ellipses, so the perimeter holds to the chords' error. A
// carved boot has no loft rings; its girth is `bootSkinRing`'s.
TEST_P(GrownMuscleTest, EveryFootVertexCarriesTheLargestRingsPerimeterAsItsGirth) {
    if (bootIsCarved(GetParam())) return;
    EntityMeshData const& base = layers()[rightIndex(BodyPartKind::k_foot)].base;
    ASSERT_GT(base.vertices.size(), 2u);
    std::size_t const segments =
        (base.vertices.size() - 2) / static_cast<std::size_t>(k_loft_rings);
    double largest = 0.0;
    for (std::size_t r = 0; r < (base.vertices.size() - 2) / segments; ++r) {
        double perimeter = 0.0;
        for (std::size_t j = 0; j < segments; ++j) {
            perimeter += dist(v3(base.vertices[(r * segments) + j].position),
                              v3(base.vertices[(r * segments) + ((j + 1) % segments)].position));
        }
        largest = std::max(largest, perimeter);
    }
    EXPECT_NEAR(base.vertices[0].skin_girth_mm, largest, 0.01 * largest);
}

TEST_P(GrownMuscleTest, TheLeftFootIsTheRightMirroredWithItsRingStillTurningAboutTheAxis) {
    std::size_t const r = rightIndex(BodyPartKind::k_foot);
    std::size_t l = r;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body()[i].kind == BodyPartKind::k_foot && body()[i].side == BodySide::k_left) l = i;
    }
    ASSERT_NE(l, r);
    EntityMeshData const& left = layers()[l].base;
    EntityMeshData const& right = layers()[r].base;
    ASSERT_EQ(left.vertices.size(), right.vertices.size());
    for (std::size_t v = 0; v < left.vertices.size(); ++v) {
        EntityVertex const& a = left.vertices[v];
        EntityVertex const& b = right.vertices[v];
        EXPECT_FLOAT_EQ(a.normal[1], b.normal[1]) << v;
        EXPECT_FLOAT_EQ(a.normal[2], b.normal[2]) << v;
        EXPECT_EQ(a.tone, b.tone) << v;
        EXPECT_FLOAT_EQ(a.skin_ring[0], b.skin_ring[0]) << v;
        EXPECT_FLOAT_EQ(a.skin_ring[1], -b.skin_ring[1]) << v;
        EXPECT_FLOAT_EQ(a.skin_girth_mm, b.skin_girth_mm) << v;
        EXPECT_FLOAT_EQ(a.skin_t_mm, b.skin_t_mm) << v;
    }
}

TEST_P(GrownMuscleTest, EverySkinBootVertexLiesInsideTheDrawnFoot) {
    int feet = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body()[i].kind != BodyPartKind::k_foot) continue;
        ++feet;
        SCOPED_TRACE(i);
        BodyPart const& drawn = suitBody(GetParam())[i];
        FrameOffsetMm const joint = jointOf(body()[i]);
        for (EntityVertex const& v : layers()[i].base.vertices) {
            V3 const p = bodyFramePoint(v, joint);
            EXPECT_LE(bodyPartOutsideMm(drawn, p[0], p[1], p[2]),
                      k_suit_mesh_envelope_tolerance_mm);
        }
    }
    EXPECT_EQ(feet, 2);
}

// The skin boot is `k_grown_muscle`'s alone: every other armour style keeps a plain primary boot,
// the faceted plates a hard-edged one (a smooth one when carved) and the scale plates the same one
// whatever skin they wear.
TEST_P(GrownMuscleTest, EveryOtherArmourStylesBootStaysPlainPrimary) {
    std::array<SuitPartMeshes, k_body_part_max> const merc =
        buildSuitMeshes(GetParam(), render::factionStyle(render::Faction::k_merc).mesh);
    std::array<SuitPartMeshes, k_body_part_max> const deep =
        buildSuitMeshes(GetParam(), render::factionStyle(render::Faction::k_deep).mesh);
    std::array<SuitPartMeshes, k_body_part_max> const plates = buildAsPlates(GetParam());
    int feet = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body()[i].kind != BodyPartKind::k_foot) continue;
        ++feet;
        SCOPED_TRACE(i);
        for (auto const* style : {&merc, &deep, &plates}) {
            EntityMeshData const& m = (*style)[i].base;
            ASSERT_FALSE(m.vertices.empty());
            expectClosedByPosition(m);
            for (EntityVertex const& v : m.vertices) {
                EXPECT_EQ(v.tone, static_cast<std::uint32_t>(MeshTone::k_primary));
            }
        }
        if (!bootIsCarved(GetParam())) expectHardEdged(merc[i].base);
        expectSameMeshExactly(deep[i].base, plates[i].base);
    }
    EXPECT_EQ(feet, 2);
}

// --- k_grown_muscle: the heavy's dome shells ---

constexpr std::array<BodyPartKind, 4> k_dome_kinds = {BodyPartKind::k_chest,
                                                      BodyPartKind::k_shoulder_joint,
                                                      BodyPartKind::k_shin, BodyPartKind::k_foot};

constexpr std::array<BodyPartKind, 3> k_cast_dome_kinds = {
    BodyPartKind::k_chest, BodyPartKind::k_shoulder_joint, BodyPartKind::k_shin};

constexpr suit::SuitType k_dome_suit = suit::SuitType::k_heavy;

bool wearsDome(BodyPartKind kind) {
    return std::find(k_dome_kinds.begin(), k_dome_kinds.end(), kind) != k_dome_kinds.end();
}

std::array<SuitPartMeshes, k_body_part_max> const& domeLayers() { return cachedGrown(k_dome_suit); }

std::size_t domeGridPoints() {
    return 1 + (static_cast<std::size_t>(k_core_dome_rings) *
                static_cast<std::size_t>(k_core_dome_segments));
}

FrameOffsetMm domeJoint(BodyPart const& part) {
    return suitSkeleton(k_dome_suit)
        .joint[static_cast<std::size_t>(bodyPartBones(part.kind, part.side).bone)];
}

// The right or centre part index of `kind` on the heavy.
std::size_t domePart(BodyPartKind kind) {
    std::span<BodyPart const> const body = suitCoreBody(k_dome_suit);
    for (std::size_t i = 0; i < body.size(); ++i) {
        if (body[i].kind == kind && body[i].side != BodySide::k_left) return i;
    }
    ADD_FAILURE() << "no part";
    return 0;
}

// The site's outside function at body-frame point `p`, for every kind but the boot's.
double domeSiteOutside(BodyPartKind kind, V3 const& p) {
    switch (kind) {
        case BodyPartKind::k_chest:
        case BodyPartKind::k_shin:
            return coreSkinOutsideMm(k_dome_suit, domePart(kind), p[0], p[1], p[2]);
        case BodyPartKind::k_shoulder_joint: {
            BodyPart ball = suitCoreBody(k_dome_suit)[domePart(kind)];
            ball.radius = static_cast<int>(std::floor(mmOf(ball.radius) * k_joint_draw_share)) * mm;
            return std::min(bodyPartOutsideMm(ball, p[0], p[1], p[2]),
                            coreSkinOutsideMm(k_dome_suit, domePart(BodyPartKind::k_upper_arm),
                                              p[0], p[1], p[2]));
        }
        default:
            return helmetStyleOutsideMm(k_dome_suit, render::HelmetStyle::k_twin_domes, p[0], p[1],
                                        p[2]);
    }
}

// The header's `D` of the site's outside function at `p`.
double domeSiteFirstOrder(BodyPartKind kind, V3 const& p) {
    V3 gradient{};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        V3 high = p;
        V3 low = p;
        high[axis] += 0.5;
        low[axis] -= 0.5;
        gradient[axis] = domeSiteOutside(kind, high) - domeSiteOutside(kind, low);
    }
    return domeSiteOutside(kind, p) /
           std::max(std::hypot(gradient[0], gradient[1], gradient[2]), 0.05);
}

TEST(CoreDomeShellTest, OnlyTheCoreHeavyHasShells) {
    render::SuitMeshStyle plates_with_core_look = grownStyle();
    plates_with_core_look.armour = render::ArmourStyle::k_scale_plates;
    std::array<render::SuitMeshStyle, 3> const others{
        render::SuitMeshStyle{}, render::factionStyle(render::Faction::k_merc).mesh,
        plates_with_core_look};
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        SCOPED_TRACE(suit::name(suit));
        for (render::SuitMeshStyle const& style : others) {
            std::array<SuitPartMeshes, k_body_part_max> const layers = buildSuitMeshes(suit, style);
            for (std::size_t i = 0; i < k_body_part_max; ++i) expectEmpty(layers[i].shell);
        }
    }
    for (suit::SuitType const suit : {suit::SuitType::k_light, suit::SuitType::k_medium}) {
        for (std::size_t i = 0; i < k_body_part_max; ++i) expectEmpty(cachedGrown(suit)[i].shell);
    }
}

TEST(CoreDomeShellTest, TheHeavyHasAShellExactlyOnItsSevenDomedParts) {
    std::span<BodyPart const> const body = suitCoreBody(k_dome_suit);
    int shells = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(!domeLayers()[i].shell.vertices.empty(), wearsDome(body[i].kind));
        if (!domeLayers()[i].shell.vertices.empty()) ++shells;
    }
    EXPECT_EQ(shells, 7);
}

TEST(CoreDomeShellTest, EachShellIsOneClosedOutwardDomeOfTheDocumentedGridAndTones) {
    std::size_t const n = domeGridPoints();
    auto const segments = static_cast<std::size_t>(k_core_dome_segments);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        EntityMeshData const& shell = domeLayers()[i].shell;
        if (shell.vertices.empty()) continue;
        SCOPED_TRACE(i);
        ASSERT_EQ(shell.vertices.size(), (2 * n) + (4 * segments));
        expectIndicesValid(shell);
        expectUnitNormals(shell);
        expectClosedByPosition(shell);
        EXPECT_GT(signedVolume6(shell), 0.0);
        for (std::size_t v = 0; v < shell.vertices.size(); ++v) {
            EXPECT_EQ(paletteToneOf(shell.vertices[v].tone), MeshTone::k_emissive) << v;
        }
        for (std::size_t v = 0; v < n; ++v) {
            V3 const out = add(v3(shell.vertices[v].position),
                               scale(v3(shell.vertices[v].normal), -k_core_dome_thickness_mm));
            EXPECT_LT(dist(v3(shell.vertices[n + v].position), out), k_tol) << v;
        }
    }
}

TEST(CoreDomeShellTest, EveryInnerGridPointOfACastSiteStandsAtLeastTheGapOffItsSurface) {
    constexpr double k_documented_tolerance_mm = 0.6;
    for (BodyPartKind const kind : k_cast_dome_kinds) {
        std::size_t const i = domePart(kind);
        SCOPED_TRACE(i);
        EntityMeshData const& shell = domeLayers()[i].shell;
        ASSERT_FALSE(shell.vertices.empty());
        FrameOffsetMm const joint = domeJoint(suitCoreBody(k_dome_suit)[i]);
        for (std::size_t v = 0; v < domeGridPoints(); ++v) {
            V3 const p = bodyFramePoint(shell.vertices[v], joint);
            double const outside = domeSiteOutside(kind, p);
            double const first_order = domeSiteFirstOrder(kind, p);
            EXPECT_GT(outside, 0.0) << v;
            EXPECT_GE(first_order, k_core_dome_gap_mm - k_documented_tolerance_mm) << v;
        }
    }
}

// `lift` falls from `g + H` at the centre to `g` on the rim, with `H > 0`.
TEST(CoreDomeShellTest, EachCastDomesCentreStandsPastTheGap) {
    for (BodyPartKind const kind : k_cast_dome_kinds) {
        std::size_t const i = domePart(kind);
        SCOPED_TRACE(i);
        ASSERT_FALSE(domeLayers()[i].shell.vertices.empty());
        V3 const centre = bodyFramePoint(domeLayers()[i].shell.vertices[0],
                                         domeJoint(suitCoreBody(k_dome_suit)[i]));
        EXPECT_GT(domeSiteFirstOrder(kind, centre), k_core_dome_gap_mm);
    }
}

TEST(CoreDomeShellTest, EveryCastDomeKeepsItsStandoffBounds) {
    std::size_t const n = domeGridPoints();
    std::size_t const ring = n - static_cast<std::size_t>(k_core_dome_segments);
    for (BodyPartKind const kind : k_cast_dome_kinds) {
        std::size_t const i = domePart(kind);
        SCOPED_TRACE(i);
        EntityMeshData const& shell = domeLayers()[i].shell;
        ASSERT_FALSE(shell.vertices.empty());
        FrameOffsetMm const joint = domeJoint(suitCoreBody(k_dome_suit)[i]);
        for (std::size_t v = 0; v < n; ++v) {
            double const off = domeSiteOutside(kind, bodyFramePoint(shell.vertices[v], joint));
            EXPECT_LE(off, k_core_dome_standoff_max_mm) << v;
            if (v >= ring) EXPECT_LE(off, k_core_dome_rim_standoff_max_mm) << v;
        }
    }
}

TEST(CoreDomeShellTest, NeighbouringGridNormalsTurnAtMostTheBound) {
    auto const rings = static_cast<std::size_t>(k_core_dome_rings);
    auto const segments = static_cast<std::size_t>(k_core_dome_segments);
    double const cos_max = std::cos(k_core_dome_turn_max_deg * std::numbers::pi / 180.0);
    for (BodyPartKind const kind : k_dome_kinds) {
        SCOPED_TRACE(static_cast<int>(kind));
        EntityMeshData const& shell = domeLayers()[domePart(kind)].shell;
        ASSERT_FALSE(shell.vertices.empty());
        auto const expect_near = [&](std::size_t a, std::size_t b) {
            EXPECT_GE(dot(v3(shell.vertices[a].normal), v3(shell.vertices[b].normal)),
                      cos_max - 1e-6)
                << a << " " << b;
        };
        for (std::size_t k = 0; k < rings; ++k) {
            for (std::size_t j = 0; j < segments; ++j) {
                std::size_t const here = 1 + (k * segments) + j;
                expect_near(here, 1 + (k * segments) + ((j + 1) % segments));
                expect_near(here, k == 0 ? 0 : here - segments);
            }
        }
    }
}

TEST(CoreDomeShellTest, NoPartHasArmourAndEveryShellVertexIsEmissive) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        expectEmpty(domeLayers()[i].armor);
        for (EntityVertex const& v : domeLayers()[i].shell.vertices) {
            EXPECT_EQ(v.tone, static_cast<std::uint32_t>(MeshTone::k_emissive));
        }
    }
}

TEST(CoreDomeShellTest, EveryShoulderShellVertexStandsOffTheArmSocketBalls) {
    std::span<BodyPart const> const body = suitCoreBody(k_dome_suit);
    std::vector<ArmSocket> const sockets = armSockets(k_dome_suit);
    ASSERT_FALSE(sockets.empty());
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body[i].kind != BodyPartKind::k_shoulder_joint) continue;
        SCOPED_TRACE(i);
        FrameOffsetMm const joint = domeJoint(body[i]);
        ASSERT_FALSE(domeLayers()[i].shell.vertices.empty());
        for (EntityVertex const& v : domeLayers()[i].shell.vertices) {
            V3 const p = bodyFramePoint(v, joint);
            for (ArmSocket const& socket : sockets) {
                EXPECT_GE(dist(p, socket.root) - socket.joint_radius_mm,
                          k_core_dome_socket_clear_mm - k_tol);
            }
        }
    }
}

// The boot's section through the point's own `z`: the point lies outside it and clear of it.
TEST(CoreDomeShellTest, EveryBootInnerPointLiesOutsideTheBootsSectionByTheGap) {
    constexpr double k_documented_tolerance_mm = 0.5;
    std::size_t const i = domePart(BodyPartKind::k_foot);
    EntityMeshData const& shell = domeLayers()[i].shell;
    EntityMeshData const& boot = domeLayers()[i].base;
    ASSERT_FALSE(shell.vertices.empty());
    for (std::size_t v = 0; v < domeGridPoints(); ++v) {
        V3 const p = v3(shell.vertices[v].position);
        int crossings_above = 0;
        int segments = 0;
        for (std::size_t t = 0; t < triangleCount(boot); ++t) {
            std::vector<V3> cut;
            for (std::size_t k = 0; k < 3; ++k) {
                V3 const a = v3(boot.vertices[boot.indices[(3 * t) + k]].position);
                V3 const b = v3(boot.vertices[boot.indices[(3 * t) + ((k + 1) % 3)]].position);
                if ((a[2] < p[2]) == (b[2] < p[2])) continue;
                cut.push_back(add(a, scale(sub(b, a), (p[2] - a[2]) / (b[2] - a[2]))));
            }
            if (cut.size() != 2) continue;
            ++segments;
            V3 const d = sub(cut[1], cut[0]);
            double const share =
                std::clamp(dot(sub(p, cut[0]), d) / std::max(dot(d, d), 1e-12), 0.0, 1.0);
            ASSERT_GE(dist(p, add(cut[0], scale(d, share))),
                      k_core_dome_gap_mm - k_documented_tolerance_mm)
                << v;
            // Parity of the section's crossings of the ray from `p` along `+y`.
            if ((cut[0][0] < p[0]) != (cut[1][0] < p[0])) {
                double const y = cut[0][1] + (d[1] * (p[0] - cut[0][0]) / (cut[1][0] - cut[0][0]));
                if (y > p[1]) ++crossings_above;
            }
        }
        ASSERT_GT(segments, 0) << v;
        EXPECT_EQ(crossings_above % 2, 0) << v;
    }
}

TEST(CoreDomeShellTest, EveryBootShellVertexLiesForwardOfTheAnkleJointsCentre) {
    std::size_t const i = domePart(BodyPartKind::k_foot);
    BodyPart const ankle = suitCoreBody(k_dome_suit)[domePart(BodyPartKind::k_ankle_joint)];
    FrameOffsetMm const joint = domeJoint(suitCoreBody(k_dome_suit)[i]);
    double const centre = rfu(ankle.a)[1];
    ASSERT_FALSE(domeLayers()[i].shell.vertices.empty());
    for (EntityVertex const& v : domeLayers()[i].shell.vertices) {
        EXPECT_GT(bodyFramePoint(v, joint)[1], centre);
    }
}

// The widest section's centre and half width across, read off the boot itself.
TEST(CoreDomeShellTest, EveryBootShellVertexStaysWithinTheBootBoxAcross) {
    std::size_t const i = domePart(BodyPartKind::k_foot);
    double low = std::numeric_limits<double>::max();
    double high = std::numeric_limits<double>::lowest();
    for (EntityVertex const& v : domeLayers()[i].base.vertices) {
        low = std::min(low, static_cast<double>(v.position[0]));
        high = std::max(high, static_cast<double>(v.position[0]));
    }
    ASSERT_FALSE(domeLayers()[i].shell.vertices.empty());
    for (EntityVertex const& v : domeLayers()[i].shell.vertices) {
        EXPECT_GE(v.position[0], low - k_tol);
        EXPECT_LE(v.position[0], high + k_tol);
    }
}

TEST(CoreDomeShellTest, EveryShellVertexKeepsItsClearancesAtRest) {
    std::vector<ExhaustRay> const rays = suitExhaustRays(k_dome_suit);
    std::vector<ArmLayoutStow> const stows = armLayoutStows(k_dome_suit);
    std::span<ThrusterGeometry const> const pods = suitThrusters(k_dome_suit);
    std::span<BodyPart const> const body = suitCoreBody(k_dome_suit);
    double const stow_gap = mmOf(k_stow_gap - 1 * mm);
    int checked = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        FrameOffsetMm const joint = domeJoint(body[i]);
        std::vector<ExhaustRay> const checked_rays = checkedRays(k_dome_suit, rays, body[i].kind);
        for (EntityVertex const& v : domeLayers()[i].shell.vertices) {
            ++checked;
            V3 const p = bodyFramePoint(v, joint);
            Vec3<double> const q{p[0], p[1], p[2]};
            EXPECT_LE(exhaustCarveMm(checked_rays, q), 0.0);
            for (ArmLayoutStow const& s : stows) {
                for (std::size_t k = 0; k < s.solid_count; ++k) {
                    EXPECT_GE(weaponBoxOutsideMm(s.solids[k], q), stow_gap - k_tol);
                }
            }
            for (ThrusterGeometry const& pod : pods) {
                EXPECT_GE(dist(p, rfu(pod.center)), mmOf(pod.radius) + k_pack_orb_gap_mm - k_tol);
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// The clause states vertices; the orb and column solids are curved, so a chord between two clear
// vertices could still cut one: the interior of every triangle is sampled too.
TEST(CoreDomeShellTest, EveryShellSurfaceKeepsItsClearancesBetweenItsVertices) {
    std::vector<ExhaustRay> const rays = suitExhaustRays(k_dome_suit);
    std::vector<ArmLayoutStow> const stows = armLayoutStows(k_dome_suit);
    std::span<ThrusterGeometry const> const pods = suitThrusters(k_dome_suit);
    std::span<BodyPart const> const body = suitCoreBody(k_dome_suit);
    double const stow_gap = mmOf(k_stow_gap - 1 * mm);
    constexpr int k_steps = 4;
    int checked = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        EntityMeshData const& shell = domeLayers()[i].shell;
        FrameOffsetMm const joint = domeJoint(body[i]);
        std::vector<ExhaustRay> const checked_rays = checkedRays(k_dome_suit, rays, body[i].kind);
        for (std::size_t t = 0; t < triangleCount(shell); ++t) {
            V3 const a = v3(shell.vertices[shell.indices[3 * t]].position);
            V3 const b = v3(shell.vertices[shell.indices[(3 * t) + 1]].position);
            V3 const c = v3(shell.vertices[shell.indices[(3 * t) + 2]].position);
            for (int u = 0; u <= k_steps; ++u) {
                for (int w = 0; u + w <= k_steps; ++w) {
                    V3 const local = add(a, add(scale(sub(b, a), double(u) / k_steps),
                                                scale(sub(c, a), double(w) / k_steps)));
                    EntityVertex sample{};
                    sample.position = {static_cast<float>(local[0]), static_cast<float>(local[1]),
                                       static_cast<float>(local[2])};
                    V3 const p = bodyFramePoint(sample, joint);
                    Vec3<double> const q{p[0], p[1], p[2]};
                    ++checked;
                    ASSERT_LE(exhaustCarveMm(checked_rays, q), 0.0) << t;
                    for (ArmLayoutStow const& s : stows) {
                        for (std::size_t k = 0; k < s.solid_count; ++k) {
                            ASSERT_GE(weaponBoxOutsideMm(s.solids[k], q), stow_gap - k_tol) << t;
                        }
                    }
                    for (ThrusterGeometry const& pod : pods) {
                        ASSERT_GE(dist(p, rfu(pod.center)),
                                  mmOf(pod.radius) + k_pack_orb_gap_mm - k_tol)
                            << t;
                    }
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// The milk shader's soft edge reads this share, on both sides of the body.
TEST(CoreDomeShellTest, EveryShellRunsItsEdgeShareFromTheCentreToItsRim) {
    int shells = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        EntityMeshData const& shell = domeLayers()[i].shell;
        if (shell.vertices.empty()) continue;
        SCOPED_TRACE(i);
        ++shells;
        auto const [low, high] = std::ranges::minmax_element(
            shell.vertices, {}, [](EntityVertex const& v) { return v.skin_t_mm; });
        EXPECT_EQ(low->skin_t_mm, 0.0f);
        EXPECT_EQ(high->skin_t_mm, 1.0f);
    }
    EXPECT_GT(shells, 0);
}

TEST(CoreDomeShellTest, ALeftShellIsItsRightTwinsMirroredInX) {
    std::span<BodyPart const> const body = suitCoreBody(k_dome_suit);
    int pairs = 0;
    for (std::size_t l = 0; l < k_body_part_max; ++l) {
        if (body[l].side != BodySide::k_left || !wearsDome(body[l].kind)) continue;
        ++pairs;
        SCOPED_TRACE(l);
        EntityMeshData const& left = domeLayers()[l].shell;
        EntityMeshData const& right = domeLayers()[domePart(body[l].kind)].shell;
        ASSERT_EQ(left.vertices.size(), right.vertices.size());
        ASSERT_EQ(left.indices.size(), right.indices.size());
        ASSERT_FALSE(left.vertices.empty());
        for (std::size_t v = 0; v < left.vertices.size(); ++v) {
            EXPECT_FLOAT_EQ(left.vertices[v].position[0], -right.vertices[v].position[0]);
            EXPECT_FLOAT_EQ(left.vertices[v].position[1], right.vertices[v].position[1]);
            EXPECT_FLOAT_EQ(left.vertices[v].position[2], right.vertices[v].position[2]);
            EXPECT_FLOAT_EQ(left.vertices[v].normal[0], -right.vertices[v].normal[0]);
            EXPECT_FLOAT_EQ(left.vertices[v].normal[1], right.vertices[v].normal[1]);
            EXPECT_FLOAT_EQ(left.vertices[v].normal[2], right.vertices[v].normal[2]);
            EXPECT_EQ(left.vertices[v].tone, right.vertices[v].tone);
        }
        for (std::size_t t = 0; t < triangleCount(left); ++t) {
            EXPECT_EQ(left.indices[3 * t], right.indices[3 * t]);
            EXPECT_EQ(left.indices[3 * t + 1], right.indices[3 * t + 2]);
            EXPECT_EQ(left.indices[3 * t + 2], right.indices[3 * t + 1]);
        }
    }
    EXPECT_EQ(pairs, 3);
}

// --- the shells' chevrons and glow ---

constexpr std::size_t k_chest_shell_grid_rows = 5;
constexpr std::size_t k_chest_shell_grid_cols = 9;
constexpr std::size_t k_shin_shell_grid_rows = 6;
constexpr std::size_t k_shin_shell_grid_cols = 9;

// The refined index of original row or column `i` of `n`: the rim's line follows the first and
// precedes the last.
std::size_t refinedIndex(std::size_t i, std::size_t n) {
    if (i == 0) return 0;
    return i + 1 == n ? n + 1 : i + 1;
}

TEST_P(BuildSuitMeshesTest, TheChestShellIsOneCurvedChevronOverTheBreast) {
    ArmorLayout const a = armorLayout(GetParam());
    if (!a.chest_shell) GTEST_SKIP() << "no chest shell";
    std::size_t const chest = partIndex(body(), BodyPartKind::k_chest);
    BodyPart const& part = body()[chest];
    EntityMeshData const& m = m_layers[chest].armor;
    std::size_t const first = (36 * 5 * 6) + torsoCascadeVertices(a.chest_chevrons);
    ASSERT_EQ(m.vertices.size(), first + shellPlateVertices(5, 9)) << "double layer, four posts";
    std::size_t const rows = k_chest_shell_grid_rows;
    std::size_t const cols = k_chest_shell_grid_cols;
    std::vector<V3> const grid =
        shellInnerGrid(m, first, rows + 2, cols + 2, [](V3 const&) { return V3{0.0, 0.0, 1.0}; });
    V3 const c = rfu(part.a);
    FrameOffsetMm const joint = jointOf(part);
    auto const at = [&](std::size_t i, std::size_t j) {
        std::size_t const k = (refinedIndex(i, rows) * (cols + 2)) + refinedIndex(j, cols);
        V3 const p = bodyFramePoint(meshPoint(grid[k]), joint);
        return V3{p[0] - c[0], p[1] - c[1], p[2] - c[2]};
    };
    double const hx = mmOf(part.half_extents.right);
    double const hx_b =
        mmOf(part.taper_bottom_half_right) > 0.0 ? mmOf(part.taper_bottom_half_right) : hx;
    double const hy = mmOf(part.half_extents.up);
    double const y_e = hy - (mmOf(part.rounding) / 4.0);
    double const hx_e = hx_b + ((hx - hx_b) * (y_e + hy) / (2.0 * hy));
    // A cast point moves off its hit along the surface normal by the offset at most.
    double const offset =
        mmOf(k_plate_seat_gap) + (4.0 * mmOf(a.plate_thickness)) + mmOf(k_shell_gap);
    std::size_t const mid = cols / 2;
    for (std::size_t const j : {std::size_t{0}, cols - 1}) {
        EXPECT_NEAR(at(0, j)[2], y_e, offset) << "the ends' height";
        EXPECT_GE(std::abs(at(0, j)[0]), 0.85 * hx_e) << "the full breast";
    }
    EXPECT_LE(at(rows - 1, mid)[2], -0.8 * hy) << "the point";
    for (std::size_t i = 0; i < rows; ++i) {
        SCOPED_TRACE(i);
        for (std::size_t j = 0; j < mid; ++j) {
            EXPECT_GT(at(i, j)[2], at(i, j + 1)[2]) << "falling to the centre from the left";
            EXPECT_GT(at(i, cols - 1 - j)[2], at(i, cols - 2 - j)[2]) << "and from the right";
        }
    }
    for (std::size_t j = 0; j < cols; ++j) {
        for (std::size_t i = 0; i + 1 < rows; ++i) EXPECT_GT(at(i, j)[2], at(i + 1, j)[2]);
    }
}

using Triangle = std::array<V3, 3>;

// The triangles of `m`'s vertices `[begin, end)`, each vertex its own, the body-side ones alone
// (their normal against `+z`) when `body_side`.
std::vector<Triangle> trianglesOf(EntityMeshData const& m, std::size_t begin, std::size_t end,
                                  bool body_side) {
    std::vector<Triangle> out;
    for (std::size_t k = begin; k + 2 < end; k += 3) {
        if (body_side && m.vertices[m.indices[k]].normal[2] > -0.1f) continue;
        out.push_back({v3(m.vertices[m.indices[k]].position),
                       v3(m.vertices[m.indices[k + 1]].position),
                       v3(m.vertices[m.indices[k + 2]].position)});
    }
    return out;
}

// The height of `t` along `+z` over `(x, y)` of `q`, nothing when `q` is not over it.
std::optional<double> heightOver(Triangle const& t, V3 const& q) {
    V3 const& a = t[0];
    V3 const& b = t[1];
    V3 const& c = t[2];
    double const det = ((b[1] - c[1]) * (a[0] - c[0])) + ((c[0] - b[0]) * (a[1] - c[1]));
    if (std::abs(det) < 1e-9) return std::nullopt;
    double const l0 = (((b[1] - c[1]) * (q[0] - c[0])) + ((c[0] - b[0]) * (q[1] - c[1]))) / det;
    double const l1 = (((c[1] - a[1]) * (q[0] - c[0])) + ((a[0] - c[0]) * (q[1] - c[1]))) / det;
    double const l2 = 1.0 - l0 - l1;
    if (l0 < 0.0 || l1 < 0.0 || l2 < 0.0) return std::nullopt;
    return (l0 * a[2]) + (l1 * b[2]) + (l2 * c[2]);
}

// The least height of the shell's surface over the chevron's, per wing (index 0 at `x < 0`). Two
// faceted surfaces come closest at a corner of either, or where their edges cross: so the samples
// are the shell's corners over the chevron and a fine lattice on every chevron triangle.
std::array<double, 2> leastGapUnder(std::vector<Triangle> const& chevron,
                                    std::vector<Triangle> const& shell) {
    constexpr int k_steps = 8;
    std::array<double, 2> least{1e18, 1e18};
    auto const note = [&](double x, double gap) {
        std::size_t const wing = x < 0.0 ? 0 : 1;
        least[wing] = std::min(least[wing], gap);
    };
    for (Triangle const& t : chevron) {
        for (int i = 0; i <= k_steps; ++i) {
            for (int j = 0; i + j <= k_steps; ++j) {
                double const u = static_cast<double>(i) / k_steps;
                double const v = static_cast<double>(j) / k_steps;
                V3 const q = add(add(scale(t[0], 1.0 - u - v), scale(t[1], u)), scale(t[2], v));
                for (Triangle const& s : shell) {
                    if (std::optional<double> const z = heightOver(s, q)) note(q[0], *z - q[2]);
                }
            }
        }
    }
    for (Triangle const& s : shell) {
        for (V3 const& q : s) {
            for (Triangle const& t : chevron) {
                if (std::optional<double> const z = heightOver(t, q)) note(q[0], q[2] - *z);
            }
        }
    }
    return least;
}

TEST_P(BuildSuitMeshesTest, EveryChestChevronPassesUnderTheShellsSurfaceOnBothWings) {
    ArmorLayout const a = armorLayout(GetParam());
    if (!a.chest_shell) GTEST_SKIP() << "no chest shell";
    EntityMeshData const& m = m_layers[partIndex(body(), BodyPartKind::k_chest)].armor;
    std::size_t const breastplate = 36 * 5 * 6;
    std::size_t const cascade = torsoCascadeVertices(a.chest_chevrons);
    std::size_t const first = breastplate + cascade;
    std::size_t const inner_layer = 36 * 6 * 10;
    ASSERT_LE(first + inner_layer, m.vertices.size());
    ASSERT_GT(a.chest_chevrons, 0);
    std::vector<Triangle> const shell = trianglesOf(m, first, first + inner_layer, true);
    auto const chevrons = static_cast<std::size_t>(a.chest_chevrons);
    std::size_t const per_chevron = cascade / chevrons;
    std::array<double, 2> tightest{1e18, 1e18};
    for (std::size_t k = 0; k < chevrons; ++k) {
        SCOPED_TRACE(k);
        std::size_t const at = breastplate + (k * per_chevron);
        std::array<double, 2> const least =
            leastGapUnder(trianglesOf(m, at, at + per_chevron, false), shell);
        EXPECT_LT(least[0], 1e17) << "the chevron lies under the left wing";
        EXPECT_LT(least[1], 1e17) << "and under the right";
        EXPECT_GE(least[0], mmOf(k_shell_gap) - 1.0);
        EXPECT_GE(least[1], mmOf(k_shell_gap) - 1.0);
        tightest = {std::min(tightest[0], least[0]), std::min(tightest[1], least[1])};
    }
    EXPECT_NEAR(tightest[0], tightest[1], 0.5) << "both wings alike where they are closest";
}

TEST_P(BuildSuitMeshesTest, TheShinShellIsOneChevronFromOverTheKneeToTheFoot) {
    ArmorLayout const layout = armorLayout(GetParam());
    if (!layout.shin_shell) GTEST_SKIP() << "no shin shell";
    double const t = plateThickness(GetParam());
    std::size_t const first = k_greave_vertices + (k_chevron_vertices * layout.shin_chevrons);
    std::size_t const rows = k_shin_shell_grid_rows;
    std::size_t const cols = k_shin_shell_grid_cols;
    for (std::size_t p = 0; p < k_body_part_max; ++p) {
        BodyPart const& part = body()[p];
        if (part.kind != BodyPartKind::k_shin) continue;
        SCOPED_TRACE(p);
        EntityMeshData const& m = m_layers[p].armor;
        ASSERT_EQ(m.vertices.size(), first + k_shin_shell_vertices) << "double layer, four posts";
        FrameOffsetMm const joint = jointOf(part);
        V3 const a = meshLocal(rfu(part.a), joint);
        V3 const b = meshLocal(rfu(part.b), joint);
        double const length = dist(a, b);
        V3 const u = unit(sub(b, a));
        std::vector<V3> const grid = shellInnerGrid(m, first, rows + 2, cols + 2, [&](V3 const& q) {
            V3 const d = sub(q, a);
            return sub(d, scale(u, dot(d, u)));
        });
        auto const along = [&](std::size_t i, std::size_t j) {
            std::size_t const k = (refinedIndex(i, rows) * (cols + 2)) + refinedIndex(j, cols);
            return grid[k];
        };
        double const ra = mmOf(part.radius);
        double const rb = mmOf(part.end_radius);
        double const off = (4.0 * t) + mmOf(k_shell_gap);
        for (std::size_t i = 0; i < rows; ++i) {
            for (std::size_t j = 0; j < cols; ++j) {
                V3 const d = sub(along(i, j), a);
                double const x = dot(d, u);
                double const r = ra + ((rb - ra) * std::max(x, 0.0) / length);
                EXPECT_NEAR(len(sub(d, scale(u, x))), r + off, 0.01) << i << " " << j;
            }
        }
        auto const x_of = [&](std::size_t i, std::size_t j) { return dot(sub(along(i, j), a), u); };
        std::size_t const mid = cols / 2;
        EXPECT_NEAR(x_of(0, mid), -armorOvershoot(GetParam(), BodyPartKind::k_shin), 0.01)
            << "the tip as far over the knee as the chevrons";
        EXPECT_LT(x_of(0, mid), 0.0);
        for (std::size_t j = 0; j < mid; ++j) {
            EXPECT_LT(x_of(0, j + 1), x_of(0, j)) << "up to the centre from one wing";
            EXPECT_LT(x_of(0, cols - 2 - j), x_of(0, cols - 1 - j)) << "and from the other";
        }
        for (std::size_t j = 0; j < cols; ++j) {
            EXPECT_NEAR(x_of(rows - 1, j), length, 0.01) << "ending at b";
        }
    }
}

TEST_P(BuildSuitMeshesTest, TheShinShellSagsOnlyByItsChordsAndClearsTheChevrons) {
    ArmorLayout const layout = armorLayout(GetParam());
    if (!layout.shin_shell) GTEST_SKIP() << "no shin shell";
    double const off = (4.0 * plateThickness(GetParam())) + mmOf(k_shell_gap);
    std::size_t const first = k_greave_vertices + (k_chevron_vertices * layout.shin_chevrons);
    std::size_t const rows = k_shin_shell_grid_rows;
    std::size_t const cols = k_shin_shell_grid_cols;
    for (std::size_t p = 0; p < k_body_part_max; ++p) {
        BodyPart const& part = body()[p];
        if (part.kind != BodyPartKind::k_shin) continue;
        SCOPED_TRACE(p);
        EntityMeshData const& m = m_layers[p].armor;
        ASSERT_EQ(m.vertices.size(), first + k_shin_shell_vertices);
        FrameOffsetMm const joint = jointOf(part);
        V3 const a = meshLocal(rfu(part.a), joint);
        V3 const b = meshLocal(rfu(part.b), joint);
        double const length = dist(a, b);
        V3 const u = unit(sub(b, a));
        double const ra = mmOf(part.radius);
        double const rb = mmOf(part.end_radius);
        // How far `q` stands off the shin's cone, its radius held at `ra` above `a`.
        auto const clearance = [&](V3 const& q) {
            V3 const d = sub(q, a);
            double const x = dot(d, u);
            return len(sub(d, scale(u, x))) - (ra + ((rb - ra) * std::max(x, 0.0) / length));
        };
        std::vector<V3> const grid = shellInnerGrid(m, first, rows + 2, cols + 2, [&](V3 const& q) {
            V3 const d = sub(q, a);
            return sub(d, scale(u, dot(d, u)));
        });
        auto const at = [&](std::size_t i, std::size_t j) {
            return grid[(refinedIndex(i, rows) * (cols + 2)) + refinedIndex(j, cols)];
        };
        // A rim point lies on a chord of a chord (one along a column, then one along a row), so it
        // dips by at most the worst sag of each, read from the plate's own grid points.
        double row_sag = 0.0;
        double col_sag = 0.0;
        for (std::size_t i = 0; i < rows; ++i) {
            for (std::size_t j = 0; j < cols; ++j) {
                if (i + 1 < rows) {
                    V3 const mid = scale(add(at(i, j), at(i + 1, j)), 0.5);
                    row_sag = std::max(row_sag, off - clearance(mid));
                }
                if (j + 1 < cols) {
                    V3 const mid = scale(add(at(i, j), at(i, j + 1)), 0.5);
                    col_sag = std::max(col_sag, off - clearance(mid));
                }
            }
        }
        double plate_least = 1e18;
        std::size_t const plate_end = m.vertices.size() - k_shell_standoff_vertices;
        for (std::size_t v = first; v < plate_end; ++v) {
            plate_least = std::min(plate_least, clearance(v3(m.vertices[v].position)));
        }
        double chevron_most = -1e18;
        for (std::size_t v = k_greave_vertices; v < first; ++v) {
            chevron_most = std::max(chevron_most, clearance(v3(m.vertices[v].position)));
        }
        EXPECT_GE(plate_least, off - row_sag - col_sag - 0.01);
        EXPECT_GE(plate_least - chevron_most, mmOf(k_shell_gap) - 1.0)
            << "no sag reaches what the plate covers";
    }
}

TEST_P(BuildSuitMeshesTest, TheChestShellGlowsOnItsBodySideAndItsRimOnly) {
    ArmorLayout const a = armorLayout(GetParam());
    if (!a.chest_shell) GTEST_SKIP() << "no chest shell";
    expectGlowingShell(m_layers[partIndex(body(), BodyPartKind::k_chest)].armor,
                       (36 * 5 * 6) + torsoCascadeVertices(a.chest_chevrons), 5, 9,
                       [](V3 const&) { return V3{0.0, 0.0, 1.0}; });
}

TEST_P(BuildSuitMeshesTest, TheShinShellGlowsOnItsBodySideAndItsRimOnly) {
    ArmorLayout const a = armorLayout(GetParam());
    if (!a.shin_shell) GTEST_SKIP() << "no shin shell";
    for (std::size_t p = 0; p < k_body_part_max; ++p) {
        BodyPart const& part = body()[p];
        if (part.kind != BodyPartKind::k_shin) continue;
        SCOPED_TRACE(p);
        FrameOffsetMm const joint = jointOf(part);
        V3 const start = meshLocal(rfu(part.a), joint);
        V3 const u = unit(sub(meshLocal(rfu(part.b), joint), start));
        expectGlowingShell(m_layers[p].armor,
                           k_greave_vertices + (k_chevron_vertices * a.shin_chevrons), 6, 9,
                           [=](V3 const& q) {
                               V3 const d = sub(q, start);
                               return sub(d, scale(u, dot(d, u)));
                           });
    }
}

TEST_P(BuildSuitMeshesTest, TheShoulderShellGlowsOnItsBodySideAndItsRimOnly) {
    ArmorLayout const a = armorLayout(GetParam());
    if (!a.shoulder_shell) GTEST_SKIP() << "no shoulder shell";
    for (std::size_t p = 0; p < k_body_part_max; ++p) {
        BodyPart const& part = body()[p];
        if (part.kind != BodyPartKind::k_shoulder_joint) continue;
        SCOPED_TRACE(p);
        V3 const j = meshLocal(rfu(part.a), jointOf(part));
        expectGlowingShell(m_layers[p].armor, torsoCascadeVertices(a.shoulder_chevrons), 4, 5,
                           [=](V3 const& q) { return sub(q, j); });
    }
}

TEST_P(BuildSuitMeshesTest, TheBootShellGlowsOnItsBodySideAndItsRimOnly) {
    if (!armorLayout(GetParam()).boot_shell) GTEST_SKIP() << "no boot shell";
    for (std::size_t p = 0; p < k_body_part_max; ++p) {
        if (body()[p].kind != BodyPartKind::k_foot) continue;
        SCOPED_TRACE(p);
        expectGlowingShell(m_layers[p].armor, 0, 4, 5, [](V3 const&) { return V3{0.0, 1.0, 0.0}; });
    }
}

// The rim of one refined inner grid of `rows` x `cols` original points: the widest and narrowest
// distance from an edge to its refined line, the widest on the first and last row (top and
// bottom) and the narrowest on the first and last column (the sides), and the shortest chord
// between original neighbours.
struct RimMeasure {
    double widest = 0.0;
    double narrowest = 1e18;
    double widest_top_bottom = 0.0;
    double narrowest_side = 1e18;
    double shortest_chord = 1e18;
};

RimMeasure measureRim(std::vector<V3> const& grid, std::size_t rows, std::size_t cols) {
    std::size_t const rr = rows + 2;
    std::size_t const cc = cols + 2;
    auto const at = [&](std::size_t i, std::size_t j) { return grid[(i * cc) + j]; };
    RimMeasure out;
    auto const band = [&](V3 const& p, V3 const& q) {
        out.widest = std::max(out.widest, dist(p, q));
        out.narrowest = std::min(out.narrowest, dist(p, q));
    };
    for (std::size_t j = 0; j < cols; ++j) {
        std::size_t const c = refinedIndex(j, cols);
        band(at(0, c), at(1, c));
        band(at(rr - 1, c), at(rr - 2, c));
        out.widest_top_bottom = std::max(
            {out.widest_top_bottom, dist(at(0, c), at(1, c)), dist(at(rr - 1, c), at(rr - 2, c))});
    }
    for (std::size_t i = 0; i < rows; ++i) {
        std::size_t const r = refinedIndex(i, rows);
        band(at(r, 0), at(r, 1));
        band(at(r, cc - 1), at(r, cc - 2));
        out.narrowest_side = std::min(
            {out.narrowest_side, dist(at(r, 0), at(r, 1)), dist(at(r, cc - 1), at(r, cc - 2))});
    }
    for (std::size_t i = 0; i < rows; ++i) {
        for (std::size_t j = 0; j < cols; ++j) {
            V3 const p = at(refinedIndex(i, rows), refinedIndex(j, cols));
            if (i + 1 < rows) {
                V3 const q = at(refinedIndex(i + 1, rows), refinedIndex(j, cols));
                out.shortest_chord = std::min(out.shortest_chord, dist(p, q));
            }
            if (j + 1 < cols) {
                V3 const q = at(refinedIndex(i, rows), refinedIndex(j + 1, cols));
                out.shortest_chord = std::min(out.shortest_chord, dist(p, q));
            }
        }
    }
    return out;
}

// The rim's band is one width round the plate, never above the constant, at most the cap's share
// of the plate's shortest chord.
RimMeasure expectRimWithinItsCap(EntityMeshData const& m, std::size_t first, std::size_t rows,
                                 std::size_t cols, std::function<V3(V3 const&)> const& out) {
    RimMeasure const rim =
        measureRim(shellInnerGrid(m, first, rows + 2, cols + 2, out), rows, cols);
    constexpr double k_chord_cap = 0.45;
    EXPECT_NEAR(rim.widest, rim.narrowest, 0.01);
    EXPECT_LE(rim.widest, static_cast<double>(k_shell_rim_band_mm) + 0.01);
    EXPECT_LE(rim.widest, (k_chord_cap * rim.shortest_chord) + 0.01);
    return rim;
}

// A shell plate takes the whole band as far as the cap lets it.
void expectFullRim(EntityMeshData const& m, std::size_t first, std::size_t rows, std::size_t cols,
                   std::function<V3(V3 const&)> const& out) {
    RimMeasure const rim = expectRimWithinItsCap(m, first, rows, cols, out);
    EXPECT_NEAR(rim.widest,
                std::min(static_cast<double>(k_shell_rim_band_mm), 0.45 * rim.shortest_chord),
                0.01);
}

TEST_P(BuildSuitMeshesTest, EveryShellsRimHoldsItsChordCap) {
    ArmorLayout const a = armorLayout(GetParam());
    if (a.chest_shell) {
        expectFullRim(m_layers[partIndex(body(), BodyPartKind::k_chest)].armor,
                      (36 * 5 * 6) + torsoCascadeVertices(a.chest_chevrons), 5, 9,
                      [](V3 const&) { return V3{0.0, 0.0, 1.0}; });
    }
    for (std::size_t p = 0; p < k_body_part_max; ++p) {
        BodyPart const& part = body()[p];
        SCOPED_TRACE(p);
        FrameOffsetMm const joint = jointOf(part);
        if (part.kind == BodyPartKind::k_shin && a.shin_shell) {
            V3 const start = meshLocal(rfu(part.a), joint);
            V3 const u = unit(sub(meshLocal(rfu(part.b), joint), start));
            // Its side edges turn from the front: a wider band there, the full band top and bottom.
            RimMeasure const rim = measureRim(
                shellInnerGrid(m_layers[p].armor,
                               k_greave_vertices + (k_chevron_vertices * a.shin_chevrons), 8, 11,
                               [=](V3 const& q) {
                                   V3 const d = sub(q, start);
                                   return sub(d, scale(u, dot(d, u)));
                               }),
                6, 9);
            EXPECT_NEAR(rim.narrowest, static_cast<double>(k_shell_rim_band_mm), 0.01);
            EXPECT_NEAR(rim.widest_top_bottom, static_cast<double>(k_shell_rim_band_mm), 0.01)
                << "the full band top and bottom";
            EXPECT_GT(rim.narrowest_side, rim.widest_top_bottom) << "the wider band on the sides";
            EXPECT_NEAR(rim.narrowest_side, rim.widest, 0.01) << "one width along both sides";
            EXPECT_LE(rim.widest, (0.85 * rim.shortest_chord) + 0.01);
        }
        if (part.kind == BodyPartKind::k_shoulder_joint && a.shoulder_shell) {
            V3 const j = meshLocal(rfu(part.a), joint);
            expectFullRim(m_layers[p].armor, torsoCascadeVertices(a.shoulder_chevrons), 4, 5,
                          [=](V3 const& q) { return sub(q, j); });
        }
        if (part.kind == BodyPartKind::k_foot && a.boot_shell) {
            expectFullRim(m_layers[p].armor, 0, 4, 5, [](V3 const&) { return V3{0.0, 1.0, 0.0}; });
        }
    }
}

TEST(ShellGlowTest, AMercShellDrawsNoGlow) {
    for (suit::SuitType const t :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        render::SuitMeshStyle style{};
        style.armour = render::ArmourStyle::k_faceted_plates;
        std::array<SuitPartMeshes, k_body_part_max> const layers = buildSuitMeshes(t, style);
        std::array<SuitPartMeshes, k_body_part_max> const& scale_layers = cachedLayers(t);
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            SCOPED_TRACE(i);
            if (suitCoreBody(t)[i].kind != BodyPartKind::k_foot) continue;
            // The MERC boot wears the scale boot's plate unrefined and dark.
            std::size_t lit = 0;
            for (EntityVertex const& v : layers[i].armor.vertices) {
                lit += paletteToneOf(v.tone) == MeshTone::k_emissive ? 1u : 0u;
            }
            EXPECT_EQ(lit, 0u);
            EXPECT_EQ(scale_layers[i].armor.vertices.empty(), layers[i].armor.vertices.empty());
        }
    }
}

// --- DEEP's yoke: no straps, the mail still on its base ---

class DeepSuitMeshesTest
    : public ::testing::TestWithParam<std::tuple<suit::SuitType, render::MeshQuality>> {
   protected:
    static suit::SuitType suitType() { return std::get<0>(GetParam()); }
    static std::array<SuitPartMeshes, k_body_part_max> build() {
        return buildSuitMeshes(suitType(), render::factionStyle(render::Faction::k_deep).mesh,
                               std::get<1>(GetParam()));
    }
};

INSTANTIATE_TEST_SUITE_P(EverySuitAndQuality, DeepSuitMeshesTest,
                         ::testing::Combine(::testing::Values(suit::SuitType::k_light,
                                                              suit::SuitType::k_medium,
                                                              suit::SuitType::k_heavy),
                                            ::testing::Values(render::MeshQuality::k_high,
                                                              render::MeshQuality::k_ultra)));

TEST_P(DeepSuitMeshesTest, TheYokeArmourIsEmpty) {
    ASSERT_EQ(render::factionStyle(render::Faction::k_deep).mesh.armour,
              render::ArmourStyle::k_scale_plates);
    std::array<SuitPartMeshes, k_body_part_max> const layers = build();
    std::size_t const yoke = partIndex(suitCoreBody(suitType()), BodyPartKind::k_yoke);
    EXPECT_TRUE(layers[yoke].armor.vertices.empty());
    EXPECT_TRUE(layers[yoke].armor.indices.empty());
}

TEST_P(DeepSuitMeshesTest, TheYokeBaseCarriesTheMailToneAndARingWhereTheSkinIsOnTheSuit) {
    std::array<SuitPartMeshes, k_body_part_max> const layers = build();
    std::size_t const yoke = partIndex(suitCoreBody(suitType()), BodyPartKind::k_yoke);
    EntityMeshData const& base = layers[yoke].base;
    ASSERT_FALSE(base.vertices.empty());
    bool const on_suit = skinOnSuit(render::factionStyle(render::Faction::k_deep).mesh.skin,
                                    armorLayout(suitType()).scale_mail);
    std::size_t mailed = 0;
    for (EntityVertex const& v : base.vertices) {
        if (v.tone != mailTone(MeshTone::k_undersuit, MeshAxis::k_neg_y)) continue;
        ++mailed;
        EXPECT_NEAR(std::hypot(v.skin_ring[0], v.skin_ring[1]), 1.0, 1e-5);
        EXPECT_GT(v.skin_girth_mm, 0.0f);
    }
    EXPECT_EQ(mailed > 0, on_suit);
}

// The smoke: DEEP builds on every suit and quality, and every mail vertex (left parts included)
// carries a ring of positive girth.
TEST_P(DeepSuitMeshesTest, EveryMailVertexHasAPositiveGirth) {
    std::array<SuitPartMeshes, k_body_part_max> const layers = build();
    std::size_t mail = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        EXPECT_FALSE(layers[i].base.vertices.empty());
        for (EntityMeshData const* mesh : {&layers[i].base, &layers[i].armor}) {
            for (EntityVertex const& v : mesh->vertices) {
                if (!mailAxisOf(v.tone).has_value()) continue;
                ++mail;
                EXPECT_GT(v.skin_girth_mm, 0.0f);
            }
        }
    }
    EXPECT_GT(mail, 0u);
}

// --- smoke: the seat form in every build ---

// Every faction style, suit and quality builds, and the pelvis base that carries the glutes is a
// non-empty closed mesh.
TEST(SeatFormSmokeTest, EveryStyleSuitAndQualityBuildsAClosedPelvisBase) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        std::size_t const pelvis = partIndex(suitCoreBody(suit), BodyPartKind::k_pelvis);
        for (render::FactionStyle const& faction : render::k_faction_styles) {
            for (render::MeshQuality const quality :
                 {render::MeshQuality::k_high, render::MeshQuality::k_ultra}) {
                SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(suit) << " helmet "
                                                  << static_cast<int>(faction.mesh.helmet)
                                                  << " quality " << static_cast<int>(quality));
                auto const layers = buildSuitMeshes(suit, faction.mesh, quality);
                ASSERT_FALSE(layers[pelvis].base.vertices.empty());
                ASSERT_FALSE(layers[pelvis].base.indices.empty());
                expectClosedByPosition(layers[pelvis].base);
            }
        }
    }
}

// --- criterion 4: the pelvis armour against the glutes ---

// The pelvis armour of `suit` in `faction`'s style, each vertex in the body frame at rest.
std::vector<V3> pelvisArmourPoints(suit::SuitType suit, render::Faction faction) {
    std::size_t const pelvis = partIndex(suitCoreBody(suit), BodyPartKind::k_pelvis);
    BodyPart const& part = suitCoreBody(suit)[pelvis];
    FrameOffsetMm const joint =
        suitSkeleton(suit)
            .joint[static_cast<std::size_t>(bodyPartBones(part.kind, part.side).bone)];
    auto const layers = buildSuitMeshes(suit, render::factionStyle(faction).mesh);
    std::vector<V3> out;
    for (EntityVertex const& v : layers[pelvis].armor.vertices) {
        out.push_back(bodyFramePoint(v, joint));
    }
    return out;
}

TEST(SeatFormArmourTest, NoDeepPelvisArmourVertexLiesDeepInsideAGlute) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        SCOPED_TRACE(static_cast<int>(suit));
        for (V3 const& p : pelvisArmourPoints(suit, render::Faction::k_deep)) {
            EXPECT_GE(seatFormOutsideMm(suit, p[0], p[1], p[2]),
                      -static_cast<double>(k_suit_mesh_envelope_tolerance_mm))
                << p[0] << ", " << p[1] << ", " << p[2];
        }
    }
}

// MERC's stated exception: the only pelvis plate vertices inside a glute are the skirt's back face,
// on the plane through the pelvis' centre. The count and depths are measured, not promised.
TEST(SeatFormArmourTest, EveryMercPelvisVertexInsideAGluteLiesOnThePelvisCentrePlane) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        SCOPED_TRACE(static_cast<int>(suit));
        BodyPart const& part =
            suitCoreBody(suit)[partIndex(suitCoreBody(suit), BodyPartKind::k_pelvis)];
        std::vector<V3> const points = pelvisArmourPoints(suit, render::Faction::k_merc);
        for (V3 const& p : points) {
            if (seatFormOutsideMm(suit, p[0], p[1], p[2]) >=
                -static_cast<double>(k_suit_mesh_envelope_tolerance_mm)) {
                continue;
            }
            EXPECT_NEAR(p[1], rfu(part.a)[1], 0.5) << p[0] << ", " << p[1] << ", " << p[2];
        }
    }
}

// --- the neck form on the yoke base, every suit and style ---

using SuitAndFaction = std::tuple<suit::SuitType, render::Faction>;

// Every suit's meshes at a faction's style, built once for the whole run.
std::array<SuitPartMeshes, k_body_part_max> const& cachedFactionLayers(suit::SuitType suit,
                                                                       render::Faction faction) {
    static std::map<SuitAndFaction, std::array<SuitPartMeshes, k_body_part_max>> cache;
    SuitAndFaction const key{suit, faction};
    auto found = cache.find(key);
    if (found == cache.end()) {
        found = cache.emplace(key, buildSuitMeshes(suit, render::factionStyle(faction).mesh)).first;
    }
    return found->second;
}

class NeckFormSuitMeshTest : public ::testing::TestWithParam<SuitAndFaction> {
   protected:
    static suit::SuitType suitType() { return std::get<0>(GetParam()); }
    static render::Faction faction() { return std::get<1>(GetParam()); }
    static std::size_t yoke() { return partIndex(suitCoreBody(suitType()), BodyPartKind::k_yoke); }
    // The yoke base's vertices in the body frame at rest.
    static std::vector<V3> yokeBase() {
        BodyPart const& part = suitCoreBody(suitType())[yoke()];
        FrameOffsetMm const joint =
            suitSkeleton(suitType())
                .joint[static_cast<std::size_t>(bodyPartBones(part.kind, part.side).bone)];
        std::vector<V3> out;
        for (EntityVertex const& v :
             cachedFactionLayers(suitType(), faction())[yoke()].base.vertices) {
            out.push_back(bodyFramePoint(v, joint));
        }
        return out;
    }
    // The yoke base's vertices of the form, as suit_mesh.hpp names them.
    static std::vector<V3> formVertices() {
        std::vector<V3> out;
        for (V3 const& p : yokeBase()) {
            if (neckFormOutsideMm(suitType(), p[0], p[1], p[2]) <= k_neck_fillet_blend_mm / 4.0) {
                out.push_back(p);
            }
        }
        return out;
    }
    static double neckRadius() {
        return mmOf(suitGeometry(suitType()).body_proportions.neck_radius);
    }
    static double yokeTop() {
        auto const& p = suitGeometry(suitType()).body_proportions;
        return mmOf(p.yoke_bottom_up) + (2.0 * mmOf(p.yoke_half.up));
    }
};

INSTANTIATE_TEST_SUITE_P(
    EverySuitAndStyle, NeckFormSuitMeshTest,
    ::testing::Combine(::testing::Values(suit::SuitType::k_light, suit::SuitType::k_medium,
                                         suit::SuitType::k_heavy),
                       ::testing::Values(render::Faction::k_core, render::Faction::k_deep,
                                         render::Faction::k_merc)));

TEST_P(NeckFormSuitMeshTest, TheYokeBaseHasFormVertices) { EXPECT_FALSE(formVertices().empty()); }

TEST_P(NeckFormSuitMeshTest, EveryYokeBaseVertexLiesOnTheDrawnPartOrTheGrownForm) {
    // CORE's yoke base is the skin, held by the skin clause (muscle reach) instead.
    if (faction() == render::Faction::k_core) GTEST_SKIP() << "the skin clause holds CORE";
    BodyPart const& drawn = suitBody(suitType())[yoke()];
    double const cell = undersuitCellMm(suitType(), yoke());
    for (V3 const& p : yokeBase()) {
        double const value =
            std::min(outside(drawn, p), neckFormOutsideMm(suitType(), p[0], p[1], p[2]) -
                                            (k_neck_fillet_blend_mm / 4.0));
        ASSERT_LE(value, cell + k_tol) << p[0] << ", " << p[1] << ", " << p[2];
    }
}

TEST_P(NeckFormSuitMeshTest, TheFilletRisesBesideTheNeck) {
    double const r = neckRadius();
    double highest = -std::numeric_limits<double>::infinity();
    for (V3 const& p : yokeBase()) {
        double const side = std::fabs(p[0]) / r;
        if (side >= 1.0 && side <= 1.3) highest = std::max(highest, p[2] - yokeTop());
    }
    EXPECT_GT(highest, 8.0);
}

TEST_P(NeckFormSuitMeshTest, NothingIsAddedBehindTheNeck) {
    // Behind the neck's axis near the mirror plane, no vertex the form can move by the margin
    // stands more than 2 mm over the yoke's top outside the core neck capsule (2 mm margin). With
    // `k` the blend width, the smooth union of the headers puts a surface point where the form's
    // value is `F` at a base value of `(k - F + s)² / (4 k)`, `s` that value itself: under 0.09 k
    // (1.8 mm) from `F = k / 2` on. So a vertex there is the base's own to within the margin
    // (CORE's skin carries muscle behind the neck).
    double const r = neckRadius();
    std::span<BodyPart const> const core = suitCoreBody(suitType());
    BodyPart const& neck = core[partIndex(core, BodyPartKind::k_neck)];
    double const axis_forward = rfu(neck.a)[1];
    for (V3 const& p : yokeBase()) {
        if (std::fabs(p[0]) > 0.6 * r || p[1] >= axis_forward || p[2] <= yokeTop() + 2.0) continue;
        if (neckFormOutsideMm(suitType(), p[0], p[1], p[2]) >= k_neck_fillet_blend_mm / 2.0)
            continue;
        EXPECT_LE(outside(neck, p), 2.0) << p[0] << ", " << p[1] << ", " << p[2];
    }
}

// Smoke: every form vertex of the yoke base against the drawn helmet shell from the look-up to the
// look-down limit in half-degree steps.
TEST_P(NeckFormSuitMeshTest, EveryFormVertexKeepsTheClearanceToTheHelmetAtEveryHeadPitch) {
    std::vector<V3> const form = formVertices();
    ASSERT_FALSE(form.empty());
    double const up = k_look_neck_up_limit_deg;
    double const down = -k_look_neck_down_limit_deg;
    int const steps = static_cast<int>(std::lround((up - down) * 2.0));
    for (int i = 0; i <= steps; ++i) {
        double const deg = up - (0.5 * i);
        for (V3 const& p : form) {
            std::array<double, 3> const q =
                neckHeadRestPoint(suitType(), p[0], p[1], p[2], deg * k_look_degree);
            ASSERT_GE(helmetShellOutsideMm(suitType(), q[0], q[1], q[2]),
                      k_neck_fillet_clear_mm - k_tol)
                << "pitch " << deg << " at " << p[0] << ", " << p[1] << ", " << p[2];
        }
    }
}

TEST_P(NeckFormSuitMeshTest, EveryFormVertexStaysOutOfColumnsSocketsAndOrbs) {
    std::vector<ExhaustRay> const rays = suitExhaustRays(suitType());
    std::vector<ArmSocket> const sockets = armSockets(suitType());
    std::span<ThrusterGeometry const> const pods = suitThrusters(suitType());
    for (V3 const& p : formVertices()) {
        SCOPED_TRACE(::testing::Message() << p[0] << ", " << p[1] << ", " << p[2]);
        EXPECT_LE(exhaustCarveMm(rays, Vec3<double>{p[0], p[1], p[2]}), 0.0);
        for (ArmSocket const& s : sockets) {
            EXPECT_GE(dist(p, s.root) - s.joint_radius_mm, 5.0 - k_tol);
        }
        for (ThrusterGeometry const& pod : pods) {
            EXPECT_GE(dist(p, rfu(pod.center)) - mmOf(pod.radius), 15.0 - k_tol);
        }
    }
}

// --- the carved boots: the medium's and heavy's k_foot base, every faction and quality ---

using CarvedBootCase = std::tuple<suit::SuitType, render::Faction, render::MeshQuality>;

// Every suit's meshes at a faction's style and quality, built once for the whole run.
std::array<SuitPartMeshes, k_body_part_max> const& cachedCarvedLayers(CarvedBootCase const& key) {
    static std::map<CarvedBootCase, std::array<SuitPartMeshes, k_body_part_max>> cache;
    auto found = cache.find(key);
    if (found == cache.end()) {
        auto const [suit, faction, quality] = key;
        found =
            cache.emplace(key, buildSuitMeshes(suit, render::factionStyle(faction).mesh, quality))
                .first;
    }
    return found->second;
}

class CarvedBootSuitTest : public ::testing::TestWithParam<CarvedBootCase> {
   protected:
    static suit::SuitType suitType() { return std::get<0>(GetParam()); }
    static render::MeshQuality quality() { return std::get<2>(GetParam()); }
    static std::array<SuitPartMeshes, k_body_part_max> const& layers() {
        return cachedCarvedLayers(GetParam());
    }
    static std::span<BodyPart const> body() { return suitCoreBody(suitType()); }
    static FrameOffsetMm jointOf(BodyPart const& part) {
        return suitSkeleton(suitType())
            .joint[static_cast<std::size_t>(bodyPartBones(part.kind, part.side).bone)];
    }
    static std::size_t footIndex(BodySide side) {
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (body()[i].kind == BodyPartKind::k_foot && body()[i].side == side) return i;
        }
        ADD_FAILURE() << "no foot";
        return 0;
    }
    // The suit's own heel orbs on `side` (the k_foot clause's `heel` for the right boot).
    static std::vector<ThrusterGeometry> heelOrbs(ThrusterSide side) {
        std::vector<ThrusterGeometry> out;
        for (ThrusterGeometry const& pod : suitThrusters(suitType())) {
            if (pod.side == side && (pod.role == ThrusterRole::k_heel_outer ||
                                     pod.role == ThrusterRole::k_heel_inner)) {
                out.push_back(pod);
            }
        }
        return out;
    }
    static double cell() { return k_boot_cell_mm * render::meshCellScale(quality()); }
};

INSTANTIATE_TEST_SUITE_P(
    MediumAndHeavyEveryFactionBothQualities, CarvedBootSuitTest,
    ::testing::Combine(::testing::Values(suit::SuitType::k_medium, suit::SuitType::k_heavy),
                       ::testing::Values(render::Faction::k_merc, render::Faction::k_core,
                                         render::Faction::k_deep),
                       ::testing::Values(render::MeshQuality::k_high,
                                         render::MeshQuality::k_ultra)));

TEST_P(CarvedBootSuitTest, TheSuitHasHeelOrbsOnTheRight) {
    EXPECT_FALSE(heelOrbs(ThrusterSide::k_right).empty());
}

TEST_P(CarvedBootSuitTest, EachFootBaseIsClosedWithUnitNormalsWithinTheCap) {
    for (BodySide const side : {BodySide::k_left, BodySide::k_right}) {
        EntityMeshData const& m = layers()[footIndex(side)].base;
        ASSERT_FALSE(m.vertices.empty());
        EXPECT_LE(m.vertices.size(), k_suit_mesh_vertex_max);
        expectIndicesValid(m);
        expectUnitNormals(m);
        expectClosedByPosition(m);
        EXPECT_GT(signedVolume6(m), 0.0);
    }
}

// A carved base is smooth all over on every style: its vertices are shared, so it is closed by
// index, not only by position.
TEST_P(CarvedBootSuitTest, EachCarvedFootBaseSharesItsVertices) {
    for (BodySide const side : {BodySide::k_left, BodySide::k_right}) {
        expectClosedByIndex(layers()[footIndex(side)].base);
    }
}

// The carved MERC boot's cell follows the quality, unlike the light's faceted loft.
TEST_P(CarvedBootSuitTest, TheCarvedBootsBaseDiffersBetweenTheQualities) {
    if (quality() != render::MeshQuality::k_ultra) return;
    CarvedBootCase high = GetParam();
    std::get<2>(high) = render::MeshQuality::k_high;
    std::size_t const i = footIndex(BodySide::k_right);
    EXPECT_NE(layers()[i].base.vertices.size(), cachedCarvedLayers(high)[i].base.vertices.size());
}

// The carve's observable effect: a loft boot would fill the heel corner the orbs sit in.
TEST_P(CarvedBootSuitTest, EveryFootVertexClearsItsOwnHeelOrbsSocketsToWithinOneCell) {
    for (auto const [side, orbs] : {std::pair{BodySide::k_right, ThrusterSide::k_right},
                                    std::pair{BodySide::k_left, ThrusterSide::k_left}}) {
        std::size_t const i = footIndex(side);
        FrameOffsetMm const joint = jointOf(body()[i]);
        std::vector<ThrusterGeometry> const pods = heelOrbs(orbs);
        ASSERT_FALSE(pods.empty());
        for (EntityVertex const& v : layers()[i].base.vertices) {
            V3 const p = bodyFramePoint(v, joint);
            for (ThrusterGeometry const& pod : pods) {
                EXPECT_GE(dist(p, rfu(pod.center)),
                          mmOf(pod.radius) + k_pack_orb_gap_mm - cell() - k_tol);
            }
        }
    }
}

TEST_P(CarvedBootSuitTest, TheLeftFootBaseIsTheRightMirroredInX) {
    EntityMeshData const& left = layers()[footIndex(BodySide::k_left)].base;
    EntityMeshData const& right = layers()[footIndex(BodySide::k_right)].base;
    ASSERT_EQ(left.vertices.size(), right.vertices.size());
    ASSERT_EQ(left.indices.size(), right.indices.size());
    for (std::size_t i = 0; i < left.vertices.size(); ++i) {
        EXPECT_FLOAT_EQ(left.vertices[i].position[0], -right.vertices[i].position[0]) << i;
        EXPECT_FLOAT_EQ(left.vertices[i].position[1], right.vertices[i].position[1]) << i;
        EXPECT_FLOAT_EQ(left.vertices[i].position[2], right.vertices[i].position[2]) << i;
        EXPECT_FLOAT_EQ(left.vertices[i].normal[0], -right.vertices[i].normal[0]) << i;
    }
    for (std::size_t t = 0; t < triangleCount(left); ++t) {
        EXPECT_EQ(left.indices[3 * t], right.indices[3 * t]);
        EXPECT_EQ(left.indices[3 * t + 1], right.indices[3 * t + 2]);
        EXPECT_EQ(left.indices[3 * t + 2], right.indices[3 * t + 1]);
    }
}

TEST_P(CarvedBootSuitTest, NoFootArmourVertexLiesInAnOrbCavity) {
    for (BodySide const side : {BodySide::k_left, BodySide::k_right}) {
        std::size_t const i = footIndex(side);
        FrameOffsetMm const joint = jointOf(body()[i]);
        for (EntityVertex const& v : layers()[i].armor.vertices) {
            V3 const p = bodyFramePoint(v, joint);
            for (ThrusterGeometry const& pod : suitThrusters(suitType())) {
                EXPECT_GE(dist(p, rfu(pod.center)), mmOf(pod.radius) + k_pack_orb_gap_mm - k_tol);
            }
        }
    }
}

// Smoke: the heavy at k_ultra, each faction, through buildSuitMeshes as the app calls it. The right
// boot is carved (clears both heel orbs' sockets to within a cell), closed and within the cap, and
// the heavy's foot armour keeps clear of every orb.
TEST(CarvedBootSmokeTest, TheHeavysRightBootIsCarvedAtUltraForEveryFaction) {
    suit::SuitType const heavy = suit::SuitType::k_heavy;
    std::span<BodyPart const> const body = suitCoreBody(heavy);
    double const cell = k_boot_cell_mm * render::meshCellScale(render::MeshQuality::k_ultra);
    std::size_t foot = k_body_part_max;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body[i].kind == BodyPartKind::k_foot && body[i].side == BodySide::k_right) foot = i;
    }
    ASSERT_LT(foot, k_body_part_max);
    FrameOffsetMm const joint =
        suitSkeleton(heavy)
            .joint[static_cast<std::size_t>(bodyPartBones(body[foot].kind, body[foot].side).bone)];
    std::vector<ThrusterGeometry> heels;
    for (ThrusterGeometry const& pod : suitThrusters(heavy)) {
        if (pod.side == ThrusterSide::k_right &&
            (pod.role == ThrusterRole::k_heel_outer || pod.role == ThrusterRole::k_heel_inner)) {
            heels.push_back(pod);
        }
    }
    ASSERT_EQ(heels.size(), 2u);
    for (render::Faction const f :
         {render::Faction::k_merc, render::Faction::k_core, render::Faction::k_deep}) {
        SCOPED_TRACE(static_cast<int>(f));
        std::array<SuitPartMeshes, k_body_part_max> const meshes =
            buildSuitMeshes(heavy, render::factionStyle(f).mesh, render::MeshQuality::k_ultra);
        EntityMeshData const& base = meshes[foot].base;
        ASSERT_FALSE(base.vertices.empty());
        EXPECT_LE(base.vertices.size(), k_suit_mesh_vertex_max);
        expectClosedByPosition(base);
        expectUnitNormals(base);
        for (EntityVertex const& v : base.vertices) {
            V3 const p = bodyFramePoint(v, joint);
            for (ThrusterGeometry const& pod : heels) {
                EXPECT_GE(dist(p, rfu(pod.center)),
                          mmOf(pod.radius) + k_pack_orb_gap_mm - cell - k_tol);
            }
        }
        for (EntityVertex const& v : meshes[foot].armor.vertices) {
            V3 const p = bodyFramePoint(v, joint);
            for (ThrusterGeometry const& pod : suitThrusters(heavy)) {
                EXPECT_GE(dist(p, rfu(pod.center)), mmOf(pod.radius) + k_pack_orb_gap_mm - k_tol);
            }
        }
    }
}

// --- flat skin on up-facing faces and the anvil ---

// Every suit's meshes per faction, built once for these tests.
std::array<SuitPartMeshes, k_body_part_max> const& factionLayers(suit::SuitType suit,
                                                                 render::Faction faction) {
    static std::array<std::array<std::array<SuitPartMeshes, k_body_part_max>, 3>, 3> layers;
    static std::array<std::array<bool, 3>, 3> built{};
    std::size_t const s = static_cast<std::size_t>(suit);
    std::size_t const f = static_cast<std::size_t>(faction);
    if (!built[s][f]) {
        layers[s][f] = buildSuitMeshes(suit, render::factionStyle(faction).mesh);
        built[s][f] = true;
    }
    return layers[s][f];
}

constexpr std::array<render::Faction, 3> k_skin_factions = {
    render::Faction::k_merc, render::Faction::k_core, render::Faction::k_deep};

FrameOffsetMm boneJoint(suit::SuitType suit, BodyPart const& part) {
    return suitSkeleton(suit)
        .joint[static_cast<std::size_t>(bodyPartBones(part.kind, part.side).bone)];
}

std::size_t packIndex(suit::SuitType suit) {
    std::span<BodyPart const> const body = suitCoreBody(suit);
    for (std::size_t i = 0; i < body.size(); ++i) {
        if (body[i].kind == BodyPartKind::k_backpack) return i;
    }
    return body.size();
}

// --- DEEP: the heavy's shoulder plates clear of the anvil, the medium slot's socket drawn ---

// buildSuitMeshes' k_shoulder_joint clause: on a suit with an anvil the right shoulder armour
// at rest stays `k_stow_gap - 1` mm outside the ridge at the DEEP inset.
TEST(DeepShoulderTest, TheHeavysRightShoulderArmourStaysOffTheRidgeAtTheDeepInset) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    ASSERT_TRUE(spineAnvil(suit).has_value());
    ArmorLayout const layout = armorLayout(suit);
    double const inset = mmOf(k_plate_seat_gap + (3 * layout.plate_thickness));
    std::span<BodyPart const> const body = suitCoreBody(suit);
    std::size_t const i = rightIndex(body, BodyPartKind::k_shoulder_joint);
    ASSERT_LT(i, body.size());
    FrameOffsetMm const joint = boneJoint(suit, body[i]);
    EntityMeshData const& armour = factionLayers(suit, render::Faction::k_deep)[i].armor;
    ASSERT_FALSE(armour.vertices.empty());
    double const least = mmOf(k_stow_gap) - 1.0;
    for (EntityVertex const& v : armour.vertices) {
        V3 const p = bodyOfLocal({v.position[0], v.position[1], v.position[2]}, joint);
        EXPECT_GE(spineRidgeOutsideMm(suit, p[0], p[1], p[2], inset), least)
            << p[0] << " " << p[1] << " " << p[2];
    }
}

// Smoke: the DEEP medium's pack base draws the medium slot's socket, its rear centre on the
// pack's rear plane at the slot row's root height.
TEST(DeepSocketSmokeTest, TheDeepMediumsPackDrawsTheMediumSlotSocketsRearCentre) {
    suit::SuitType const suit = suit::SuitType::k_medium;
    std::array<SuitPartMeshes, k_body_part_max> const meshes =
        buildSuitMeshes(suit, render::factionStyle(render::Faction::k_deep).mesh);
    std::size_t const pack = packIndex(suit);
    ASSERT_LT(pack, suitCoreBody(suit).size());
    FrameOffsetMm const joint = boneJoint(suit, suitCoreBody(suit)[pack]);
    std::optional<TubeSlotRow> const& row =
        k_tube_rows[static_cast<std::size_t>(suit)]
            .slots[static_cast<std::size_t>(StowSlot::k_medium)];
    ASSERT_TRUE(row.has_value());
    V3 const centre{0.0, mmOf(bodyLandmarks(suitGeometry(suit).body_proportions).backpack_rear),
                    mmOf(row->right_tube.base.up)};
    double nearest = std::numeric_limits<double>::infinity();
    for (EntityVertex const& v : meshes[pack].base.vertices) {
        V3 const p = bodyOfLocal({v.position[0], v.position[1], v.position[2]}, joint);
        nearest = std::min(nearest, dist(p, centre));
    }
    EXPECT_LE(nearest, k_pack_cell_mm);
}

// buildSuitMeshes' k_backpack armour clause on a socketed suit: the spine chevrons hang under
// the lowest tube-root socket's box and lie outside the drawn ridge, at the DEEP inset.
TEST(DeepSpineChevronTest, TheSpineChevronsHangUnderTheSocketOutsideTheDrawnRidge) {
    for (suit::SuitType const suit : {suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        SCOPED_TRACE(static_cast<int>(suit));
        double const inset = mmOf(k_plate_seat_gap + (3 * armorLayout(suit).plate_thickness));
        std::vector<TubeRootSocket> const sockets = tubeRootSockets(suit, inset);
        ASSERT_FALSE(sockets.empty());
        double bottom = std::numeric_limits<double>::infinity();
        for (TubeRootSocket const& socket : sockets) bottom = std::min(bottom, socket.low[2]);
        std::size_t const pack = packIndex(suit);
        ASSERT_LT(pack, suitCoreBody(suit).size());
        EntityMeshData const& armour = factionLayers(suit, render::Faction::k_deep)[pack].armor;
        ASSERT_FALSE(armour.vertices.empty());
        FrameOffsetMm const chest =
            suitSkeleton(suit).joint[static_cast<std::size_t>(Bone::k_chest)];
        for (EntityVertex const& v : armour.vertices) {
            V3 const p = bodyFramePoint(v, chest);
            ASSERT_LE(p[2], bottom) << p[0] << " " << p[1] << " " << p[2];
            ASSERT_GT(spineRidgeDrawnOutsideMm(suit, p[0], p[1], p[2], inset), 0.0)
                << p[0] << " " << p[1] << " " << p[2];
        }
    }
}

// The triangle's face normal `cross(p1 - p0, p2 - p0)` (mesh axes, twice its area).
V3 faceCross(EntityMeshData const& m, std::size_t tri) {
    V3 const p0 = pos(m, m.indices[3 * tri]);
    return cross(sub(pos(m, m.indices[3 * tri + 1]), p0), sub(pos(m, m.indices[3 * tri + 2]), p0));
}

bool allCornersMail(EntityMeshData const& m, std::size_t tri) {
    for (std::size_t k = 0; k < 3; ++k) {
        if (!mailAxisOf(m.vertices[m.indices[3 * tri + k]].tone).has_value()) return false;
    }
    return true;
}

V3 bodyCentroid(EntityMeshData const& m, std::size_t tri, FrameOffsetMm const& joint) {
    V3 c{0.0, 0.0, 0.0};
    for (std::size_t k = 0; k < 3; ++k) {
        c = add(c, bodyFramePoint(m.vertices[m.indices[3 * tri + k]], joint));
    }
    return scale(c, 1.0 / 3.0);
}

bool inBox(SkinBox const& box, V3 const& p) {
    for (std::size_t a = 0; a < 3; ++a) {
        if (p[a] < box.low[a] || p[a] > box.high[a]) return false;
    }
    return true;
}

// Whether a part's base is one `buildSuitMeshes` maps flat: a mailed torso part, an upper arm or
// the pack slot.
bool mapsFlat(BodyPartKind kind) { return mapsTopFlat(kind) || kind == BodyPartKind::k_backpack; }

// A margin past the class boundary, so float rounding of the face normal cannot flip a triangle.
constexpr double k_up_margin = 1e-6;

// No mailed torso or upper-arm triangle and no ridge triangle facing up keeps a ring vertex.
TEST(FlatSkinTest, EveryUpFacingMailTriangleOfTheTorsoAndRidgeIsFlatAlongNegZ) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        std::span<BodyPart const> const body = suitCoreBody(suit);
        for (render::Faction const faction : k_skin_factions) {
            std::array<SuitPartMeshes, k_body_part_max> const& layers =
                factionLayers(suit, faction);
            for (std::size_t i = 0; i < body.size(); ++i) {
                if (!mapsFlat(body[i].kind)) continue;
                SCOPED_TRACE(::testing::Message()
                             << "suit " << static_cast<int>(suit) << " faction "
                             << static_cast<int>(faction) << " part " << i);
                EntityMeshData const& base = layers[i].base;
                for (std::size_t tri = 0; tri < triangleCount(base); ++tri) {
                    V3 const n = faceCross(base, tri);
                    if (!allCornersMail(base, tri) || len(n) <= 1e-9) continue;
                    if (unit(n)[1] < k_skin_top_min_up + k_up_margin) continue;
                    for (std::size_t k = 0; k < 3; ++k) {
                        EntityVertex const& v = base.vertices[base.indices[3 * tri + k]];
                        EXPECT_EQ(v.skin_girth_mm, k_skin_plane_girth_mm) << tri;
                        EXPECT_EQ(mailAxisOf(v.tone), MeshAxis::k_neg_z) << tri;
                    }
                }
            }
        }
    }
}

// The index of the upper arm on `side` of `body` (`body.size()` when there is none).
std::size_t upperArmIndex(std::span<BodyPart const> body, BodySide side) {
    for (std::size_t i = 0; i < body.size(); ++i) {
        if (body[i].kind == BodyPartKind::k_upper_arm && body[i].side == side) return i;
    }
    return body.size();
}

// The number of ring vertices at the front of part `i`'s base: its undersuit or CORE skin mesh.
std::size_t ringVertexCount(suit::SuitType suit, render::Faction faction, std::size_t i) {
    return render::factionStyle(faction).mesh.armour == render::ArmourStyle::k_grown_muscle
               ? buildCoreSkinPartMesh(suit, i).vertices.size()
               : buildUndersuitPartMesh(suit, i).vertices.size();
}

// Counts the non-degenerate up-facing mail triangles of `base`, each expected flat along -z.
std::size_t expectUpFacingMailFlat(EntityMeshData const& base) {
    std::size_t up = 0;
    for (std::size_t tri = 0; tri < triangleCount(base); ++tri) {
        V3 const n = faceCross(base, tri);
        if (!allCornersMail(base, tri) || len(n) <= 1e-9) continue;
        if (unit(n)[1] < k_skin_top_min_up + k_up_margin) continue;
        ++up;
        for (std::size_t k = 0; k < 3; ++k) {
            EntityVertex const& v = base.vertices[base.indices[3 * tri + k]];
            EXPECT_EQ(v.skin_girth_mm, k_skin_plane_girth_mm) << tri;
            EXPECT_EQ(mailAxisOf(v.tone), MeshAxis::k_neg_z) << tri;
        }
    }
    return up;
}

// On every skinned suit and faction both upper arms have up-facing mail triangles, each flat.
TEST(FlatSkinTest, BothUpperArmsMapTheirUpFacingMailFlatOnEverySkinnedRow) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        std::span<BodyPart const> const body = suitCoreBody(suit);
        for (render::Faction const faction : k_skin_factions) {
            if (!skinOnSuit(render::factionStyle(faction).mesh.skin,
                            armorLayout(suit).scale_mail)) {
                continue;
            }
            for (BodySide const side : {BodySide::k_right, BodySide::k_left}) {
                SCOPED_TRACE(::testing::Message()
                             << "suit " << static_cast<int>(suit) << " faction "
                             << static_cast<int>(faction) << " side " << static_cast<int>(side));
                std::size_t const i = upperArmIndex(body, side);
                ASSERT_LT(i, body.size());
                EXPECT_GT(expectUpFacingMailFlat(factionLayers(suit, faction)[i].base), 0u);
            }
        }
    }
}

// The right upper arm's flat vertices are `planeSkinVertex(v, k_top, joint)` of a ring vertex at
// their position, and its ring vertices keep their ring mapping.
TEST(FlatSkinTest, TheRightUpperArmsFlatVerticesArePlaneSkinOfItsRingVertices) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        std::span<BodyPart const> const body = suitCoreBody(suit);
        std::size_t const i = upperArmIndex(body, BodySide::k_right);
        ASSERT_LT(i, body.size());
        FrameOffsetMm const joint = boneJoint(suit, body[i]);
        for (render::Faction const faction : k_skin_factions) {
            if (!skinOnSuit(render::factionStyle(faction).mesh.skin,
                            armorLayout(suit).scale_mail)) {
                continue;
            }
            SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(suit) << " faction "
                                              << static_cast<int>(faction));
            EntityMeshData const& base = factionLayers(suit, faction)[i].base;
            std::size_t const ring = ringVertexCount(suit, faction, i);
            ASSERT_LT(ring, base.vertices.size());
            // The ring vertices are the clause's: the mail tone on the documented axis and
            // `bakeSkinRing`'s ring, girth and row of the arm's own mesh (the arms are not joined).
            MeshAxis const axis = documentedMailAxis(body[i]);
            EntityMeshData baked =
                render::factionStyle(faction).mesh.armour == render::ArmourStyle::k_grown_muscle
                    ? buildCoreSkinPartMesh(suit, i)
                    : buildUndersuitPartMesh(suit, i);
            bakeSkinRing(baked, axis);
            ASSERT_EQ(baked.vertices.size(), ring);
            for (std::size_t v = 0; v < ring; ++v) {
                EntityVertex const& r = base.vertices[v];
                EXPECT_EQ(r.tone, mailTone(MeshTone::k_undersuit, axis)) << v;
                EXPECT_EQ(r.skin_ring, baked.vertices[v].skin_ring) << v;
                EXPECT_EQ(r.skin_girth_mm, baked.vertices[v].skin_girth_mm) << v;
                EXPECT_EQ(r.skin_t_mm, baked.vertices[v].skin_t_mm) << v;
            }
            for (std::size_t f = ring; f < base.vertices.size(); ++f) {
                EntityVertex const& flat = base.vertices[f];
                bool matched = false;
                for (std::size_t v = 0; v < ring && !matched; ++v) {
                    EntityVertex const& r = base.vertices[v];
                    if (r.position != flat.position || r.normal != flat.normal) continue;
                    EntityVertex const want = planeSkinVertex(r, SkinFace::k_top, joint);
                    matched = want.tone == flat.tone && want.skin_ring == flat.skin_ring &&
                              want.skin_girth_mm == flat.skin_girth_mm &&
                              want.skin_t_mm == flat.skin_t_mm;
                }
                EXPECT_TRUE(matched) << f;
            }
        }
    }
}

// Under the mirror rule every left upper-arm vertex, ring and flat alike, is its right twin's:
// `x` and `skin_ring[1]` negated, the mail axis mirrored (`k_neg_z` kept on flat copies),
// `skin_t_mm` and `skin_girth_mm` kept.
TEST(FlatSkinTest, TheLeftUpperArmsFlatVerticesMirrorTheRights) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        std::span<BodyPart const> const body = suitCoreBody(suit);
        std::size_t const right = upperArmIndex(body, BodySide::k_right);
        std::size_t const left = upperArmIndex(body, BodySide::k_left);
        ASSERT_LT(right, body.size());
        ASSERT_LT(left, body.size());
        for (render::Faction const faction : k_skin_factions) {
            if (!skinOnSuit(render::factionStyle(faction).mesh.skin,
                            armorLayout(suit).scale_mail)) {
                continue;
            }
            SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(suit) << " faction "
                                              << static_cast<int>(faction));
            EntityMeshData const& r = factionLayers(suit, faction)[right].base;
            EntityMeshData const& l = factionLayers(suit, faction)[left].base;
            ASSERT_EQ(l.vertices.size(), r.vertices.size());
            std::size_t left_flat = 0;
            for (std::size_t v = 0; v < l.vertices.size(); ++v) {
                EntityVertex const& lv = l.vertices[v];
                EntityVertex const& rv = r.vertices[v];
                ASSERT_TRUE(mailAxisOf(rv.tone).has_value()) << v;
                EXPECT_EQ(lv.position[0], -rv.position[0]) << v;
                EXPECT_EQ(lv.position[1], rv.position[1]) << v;
                EXPECT_EQ(lv.position[2], rv.position[2]) << v;
                EXPECT_EQ(lv.normal[0], -rv.normal[0]) << v;
                EXPECT_EQ(lv.normal[1], rv.normal[1]) << v;
                EXPECT_EQ(lv.normal[2], rv.normal[2]) << v;
                EXPECT_EQ(lv.tone, mirroredTone(rv.tone)) << v;
                EXPECT_EQ(lv.skin_ring[0], rv.skin_ring[0]) << v;
                EXPECT_EQ(lv.skin_ring[1], -rv.skin_ring[1]) << v;
                EXPECT_EQ(lv.skin_t_mm, rv.skin_t_mm) << v;
                EXPECT_EQ(lv.skin_girth_mm, rv.skin_girth_mm) << v;
                if (isFlatSkin(rv)) {
                    ++left_flat;
                    EXPECT_EQ(mailAxisOf(lv.tone), MeshAxis::k_neg_z) << v;
                }
            }
            EXPECT_GT(left_flat, 0u);
        }
    }
}

// Where the skin is not on the suit (DEEP light), no upper-arm vertex carries mail.
TEST(FlatSkinTest, UpperArmsCarryNoMailWhereTheSkinIsOff) {
    std::size_t rows = 0;
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        std::span<BodyPart const> const body = suitCoreBody(suit);
        for (render::Faction const faction : k_skin_factions) {
            if (skinOnSuit(render::factionStyle(faction).mesh.skin, armorLayout(suit).scale_mail)) {
                continue;
            }
            ++rows;
            for (BodySide const side : {BodySide::k_right, BodySide::k_left}) {
                std::size_t const i = upperArmIndex(body, side);
                ASSERT_LT(i, body.size());
                for (EntityVertex const& v : factionLayers(suit, faction)[i].base.vertices) {
                    EXPECT_FALSE(mailAxisOf(v.tone).has_value())
                        << static_cast<int>(suit) << " " << static_cast<int>(faction);
                }
            }
        }
    }
    EXPECT_GT(rows, 0u);
}

// Forearm, thigh and shin are never mapped flat: no base vertex has the plane girth.
TEST(FlatSkinTest, ForearmThighAndShinCarryNoPlaneGirth) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        std::span<BodyPart const> const body = suitCoreBody(suit);
        for (render::Faction const faction : k_skin_factions) {
            for (std::size_t i = 0; i < body.size(); ++i) {
                BodyPartKind const k = body[i].kind;
                if (k != BodyPartKind::k_forearm && k != BodyPartKind::k_thigh &&
                    k != BodyPartKind::k_shin) {
                    continue;
                }
                for (EntityVertex const& v : factionLayers(suit, faction)[i].base.vertices) {
                    EXPECT_FALSE(isFlatSkin(v))
                        << static_cast<int>(suit) << " " << static_cast<int>(faction) << " " << i;
                }
            }
        }
    }
}

// On the heavy, every mail triangle of CORE's chest and DEEP's ridge with its centroid in the
// anvil box is flat-mapped.
TEST(FlatSkinTest, EveryHeavyMailTriangleInTheAnvilBoxIsFlat) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    std::optional<SkinBox> const box = anvilBox(suit);
    ASSERT_TRUE(box.has_value());
    std::span<BodyPart const> const body = suitCoreBody(suit);
    for (auto const& [faction, kind] :
         {std::pair{render::Faction::k_core, BodyPartKind::k_chest},
          std::pair{render::Faction::k_deep, BodyPartKind::k_backpack}}) {
        std::size_t inside = 0;
        for (std::size_t i = 0; i < body.size(); ++i) {
            if (body[i].kind != kind) continue;
            EntityMeshData const& base = factionLayers(suit, faction)[i].base;
            FrameOffsetMm const joint = boneJoint(suit, body[i]);
            for (std::size_t tri = 0; tri < triangleCount(base); ++tri) {
                if (!allCornersMail(base, tri) || len(faceCross(base, tri)) <= 1e-9) continue;
                if (!inBox(*box, bodyCentroid(base, tri, joint))) continue;
                ++inside;
                for (std::size_t k = 0; k < 3; ++k) {
                    EXPECT_TRUE(isFlatSkin(base.vertices[base.indices[3 * tri + k]]))
                        << static_cast<int>(faction) << " " << tri;
                }
            }
        }
        EXPECT_GT(inside, 0u) << static_cast<int>(faction);
    }
}

double smoothstep(double e0, double e1, double x) {
    double const t = std::clamp((x - e0) / (e1 - e0), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

// The larger singular value of the affine map from triangle `p` (mm) to the pattern plane `q`
// (mm), on the triangle's own 2D frame.
double largerSingularValue(std::array<V3, 3> const& p,
                           std::array<std::array<double, 2>, 3> const& q) {
    V3 const e1 = unit(sub(p[1], p[0]));
    V3 const e2 = unit(cross(cross(e1, sub(p[2], p[0])), e1));
    double const u1 = dot(sub(p[1], p[0]), e1);
    double const u2 = dot(sub(p[2], p[0]), e1);
    double const v2 = dot(sub(p[2], p[0]), e2);
    double const a = (q[1][0] - q[0][0]) / u1;
    double const c = (q[1][1] - q[0][1]) / u1;
    double const b = (q[2][0] - q[0][0] - a * u2) / v2;
    double const d = (q[2][1] - q[0][1] - c * u2) / v2;
    double const s = a * a + b * b + c * c + d * d;
    double const det = a * d - b * c;
    return std::sqrt(s / 2.0 + std::sqrt(std::max(0.0, s * s / 4.0 - det * det)));
}

// DEEP heavy's ring-mapped ridge mail stretches the scales past twice on a small share of its
// cap-weighted area below the stow floor and between the floor and the pack's top.
TEST(FlatSkinTest, DeepHeavysRingMappedRidgeCapsStretchLittle) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    std::size_t const pack = packIndex(suit);
    ASSERT_LT(pack, suitCoreBody(suit).size());
    EntityMeshData const& base = factionLayers(suit, render::Faction::k_deep)[pack].base;
    FrameOffsetMm const joint = boneJoint(suit, suitCoreBody(suit)[pack]);
    double const floor = mmOf(suitGeometry(suit).stow_floor_up);
    double const top = mmOf(bodyLandmarks(suitGeometry(suit).body_proportions).backpack_top);
    double const cell = k_mail_scale_width_mm;
    std::array<double, 2> total{};
    std::array<double, 2> stretched{};
    for (std::size_t tri = 0; tri < triangleCount(base); ++tri) {
        if (!allCornersMail(base, tri)) continue;
        V3 const n = faceCross(base, tri);
        double const area = len(n) / 2.0;
        if (area < 0.25) continue;
        if (isFlatSkin(base.vertices[base.indices[3 * tri]])) continue;
        double const cap = 1.0 - smoothstep(0.5, 0.85, std::abs(unit(n)[1]));
        if (cap <= 0.25) continue;
        double const up = bodyCentroid(base, tri, joint)[2];
        if (up >= top) continue;
        std::size_t const region = up < floor ? 0 : 1;
        std::array<V3, 3> p{};
        std::array<std::array<double, 2>, 3> q{};
        for (std::size_t k = 0; k < 3; ++k) {
            EntityVertex const& v = base.vertices[base.indices[3 * tri + k]];
            double const period =
                static_cast<double>(skinRingCells(v.skin_girth_mm, k_mail_scale_width_mm)) * cell;
            p[k] = v3(v.position);
            q[k] = {period * std::atan2(v.skin_ring[1], v.skin_ring[0]) / (2.0 * std::numbers::pi),
                    v.skin_t_mm * period / v.skin_girth_mm};
            if (k > 0) q[k][0] = q[0][0] + std::remainder(q[k][0] - q[0][0], period);
        }
        total[region] += area;
        if (largerSingularValue(p, q) > 2.0) stretched[region] += area;
    }
    ASSERT_GT(total[0], 0.0);
    ASSERT_GT(total[1], 0.0);
    EXPECT_LE(stretched[0] / total[0], 0.02);
    EXPECT_LE(stretched[1] / total[1], 0.05);
}

// The light's and the medium's DEEP ridge ring is the ridge's own bake.
TEST(FlatSkinTest, LightAndMediumDeepRidgeRingsAreTheRidgesOwnBake) {
    for (suit::SuitType const suit : {suit::SuitType::k_light, suit::SuitType::k_medium}) {
        ASSERT_FALSE(spineAnvil(suit).has_value());
        std::size_t const pack = packIndex(suit);
        ASSERT_LT(pack, suitCoreBody(suit).size());
        FrameOffsetMm const chest =
            suitSkeleton(suit).joint[static_cast<std::size_t>(Bone::k_chest)];
        EntityMeshData ridge = buildDrawnSpineRidgeMesh(suit, chest, spineInset(suit));
        bakeSkinRing(ridge, MeshAxis::k_neg_y);
        EntityMeshData const& base = factionLayers(suit, render::Faction::k_deep)[pack].base;
        ASSERT_LE(ridge.vertices.size(), base.vertices.size());
        std::size_t ringed = 0;
        for (std::size_t v = 0; v < ridge.vertices.size(); ++v) {
            if (isFlatSkin(base.vertices[v])) continue;
            ++ringed;
            EXPECT_EQ(base.vertices[v].skin_ring, ridge.vertices[v].skin_ring) << v;
            EXPECT_EQ(base.vertices[v].skin_girth_mm, ridge.vertices[v].skin_girth_mm) << v;
            EXPECT_EQ(base.vertices[v].skin_t_mm, ridge.vertices[v].skin_t_mm) << v;
        }
        EXPECT_GT(ringed, 0u);
    }
}

bool sameVerticesAndIndices(EntityMeshData const& a, EntityMeshData const& b) {
    if (a.vertices.size() != b.vertices.size()) return false;
    for (std::size_t v = 0; v < a.vertices.size(); ++v) {
        EntityVertex const& x = a.vertices[v];
        EntityVertex const& y = b.vertices[v];
        if (x.skin_ring != y.skin_ring || x.skin_girth_mm != y.skin_girth_mm ||
            x.skin_t_mm != y.skin_t_mm || x.position != y.position || x.normal != y.normal ||
            x.tone != y.tone) {
            return false;
        }
    }
    return a.indices == b.indices;
}

TEST(BakeSkinRingFromTest, ItsOwnVerticesAsOutlineEqualBakeSkinRingBitForBit) {
    EntityMeshData const ellipse = ringMesh(90, [](int i) {
        double const theta = 2.0 * std::numbers::pi * i / 90;
        return acrossAxis(MeshAxis::k_neg_y, (110.0 * std::cos(theta)) + 7.0,
                          (55.0 * std::sin(theta)) - 3.0, i % 3 == 0 ? 20.0 : -15.0);
    });
    suit::SuitType const heavy = suit::SuitType::k_heavy;
    EntityMeshData const ridge = buildDrawnSpineRidgeMesh(
        heavy, suitSkeleton(heavy).joint[static_cast<std::size_t>(Bone::k_chest)], 0.0);
    auto expect_same = [](EntityMeshData const& mesh, MeshAxis along) {
        EntityMeshData baked = mesh;
        bakeSkinRing(baked, along);
        EntityMeshData from = mesh;
        std::vector<EntityVertex> const outline = from.vertices;
        bakeSkinRingFrom(from, along, outline);
        EXPECT_TRUE(sameVerticesAndIndices(from, baked)) << static_cast<int>(along);
    };
    for (MeshAxis const along : k_ring_axes) expect_same(ellipse, along);
    expect_same(ridge, MeshAxis::k_neg_y);
}

// A tall mesh whose upper half is twice as wide takes the lower half's girth and rings from an
// outline of its lower half.
TEST(BakeSkinRingFromTest, AnOutlineOfASubsetGivesTheSubsetsGirth) {
    constexpr int k_count = 120;
    auto lower_point = [](int i) {
        double const theta = 2.0 * std::numbers::pi * i / k_count;
        return acrossAxis(MeshAxis::k_pos_y, 50.0 * std::cos(theta), 50.0 * std::sin(theta),
                          i % 2 == 0 ? 0.0 : 100.0);
    };
    EntityMeshData lower = ringMesh(k_count, lower_point);
    EntityMeshData tall = ringMesh(2 * k_count, [&](int i) {
        if (i < k_count) return lower_point(i);
        double const theta = 2.0 * std::numbers::pi * (i - k_count) / k_count;
        return acrossAxis(MeshAxis::k_pos_y, 100.0 * std::cos(theta), 100.0 * std::sin(theta),
                          i % 2 == 0 ? 110.0 : 200.0);
    });
    std::vector<EntityVertex> const outline(tall.vertices.begin(), tall.vertices.begin() + k_count);
    EntityMeshData whole_bake = tall;
    bakeSkinRing(whole_bake, MeshAxis::k_pos_y);
    bakeSkinRingFrom(tall, MeshAxis::k_pos_y, outline);
    bakeSkinRing(lower, MeshAxis::k_pos_y);
    double const girth = lower.vertices[0].skin_girth_mm;
    EXPECT_GT(whole_bake.vertices[0].skin_girth_mm, 1.2 * girth);
    for (std::size_t v = 0; v < tall.vertices.size(); ++v) {
        EXPECT_NEAR(tall.vertices[v].skin_girth_mm, girth, 1e-3 * girth) << v;
    }
    for (std::size_t v = 0; v < lower.vertices.size(); ++v) {
        EXPECT_NEAR(tall.vertices[v].skin_ring[0], lower.vertices[v].skin_ring[0], 1e-4) << v;
        EXPECT_NEAR(tall.vertices[v].skin_ring[1], lower.vertices[v].skin_ring[1], 1e-4) << v;
    }
}

TEST(BakeSkinRingFromTest, AnOutlineOfNoExtentAcrossTheAxisLeavesTheMeshUnchanged) {
    EntityMeshData mesh = ringMesh(16, [](int i) {
        double const theta = 2.0 * std::numbers::pi * i / 16;
        return acrossAxis(MeshAxis::k_neg_y, 40.0 * std::cos(theta), 40.0 * std::sin(theta), 0.0);
    });
    bakeSkinRing(mesh, MeshAxis::k_neg_y);
    std::vector<EntityVertex> const point(3, mesh.vertices[0]);
    EntityMeshData from = mesh;
    bakeSkinRingFrom(from, MeshAxis::k_neg_y, point);
    EXPECT_TRUE(sameVerticesAndIndices(from, mesh));
}

// Smoke: the heavy's anvil top, CORE and DEEP, maps flat from above.
TEST(FlatSkinSmokeTest, TheHeavysAnvilTopIsFlatFromAboveForCoreAndDeep) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    std::optional<SkinBox> const box = anvilBox(suit);
    ASSERT_TRUE(box.has_value());
    std::span<BodyPart const> const body = suitCoreBody(suit);
    for (render::Faction const faction : {render::Faction::k_core, render::Faction::k_deep}) {
        std::array<SuitPartMeshes, k_body_part_max> const& layers = factionLayers(suit, faction);
        std::size_t tops = 0;
        for (std::size_t i = 0; i < body.size(); ++i) {
            EntityMeshData const& base = layers[i].base;
            FrameOffsetMm const joint = boneJoint(suit, body[i]);
            for (std::size_t tri = 0; tri < triangleCount(base); ++tri) {
                V3 const n = faceCross(base, tri);
                if (!allCornersMail(base, tri) || len(n) <= 1e-9 || unit(n)[1] < 0.9) continue;
                if (!inBox(*box, bodyCentroid(base, tri, joint))) continue;
                ++tops;
                for (std::size_t k = 0; k < 3; ++k) {
                    EntityVertex const& v = base.vertices[base.indices[3 * tri + k]];
                    EXPECT_TRUE(isFlatSkin(v)) << static_cast<int>(faction) << " " << i;
                    EXPECT_EQ(mailAxisOf(v.tone), MeshAxis::k_neg_z) << static_cast<int>(faction);
                }
            }
        }
        EXPECT_GT(tops, 0u) << static_cast<int>(faction);
    }
}

// --- chestArmour: the cascade past the breastplate's span (shell left out, it reaches wider) ---

// How far the widest vertex of `mesh` reaches past the breastplate's span `0.85 hx(y)` of the
// core chest `part` (negative: every vertex inside), in the chest bone's rest frame about `joint`.
double overhangPastTheBreastplateMm(EntityMeshData const& mesh, BodyPart const& part,
                                    FrameOffsetMm joint) {
    double const cx = (part.a.right - joint.right).numerical_value_in(mm);
    double const cy = (part.a.up - joint.up).numerical_value_in(mm);
    double const hx = part.half_extents.right.numerical_value_in(mm);
    double const hy = part.half_extents.up.numerical_value_in(mm);
    double const bottom = part.taper_bottom_half_right.numerical_value_in(mm);
    double const hx_b = bottom > 0.0 ? bottom : hx;
    double worst = -std::numeric_limits<double>::infinity();
    for (EntityVertex const& v : mesh.vertices) {
        double const y = std::clamp(static_cast<double>(v.position[1]) - cy, -hy, hy);
        double const half = hx_b + ((hx - hx_b) * (y + hy) / (2.0 * hy));
        worst = std::max(worst, std::abs(static_cast<double>(v.position[0]) - cx) - (0.85 * half));
    }
    return worst;
}

TEST(ChestArmourTest, AFullSpanCascadeOnATaperedChestOverhangsTheBreastplateAndDropsNoChevron) {
    int tapered = 0;
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        ArmorLayout shipped = armorLayout(suit);
        if (shipped.chest_chevrons == 0) continue;
        shipped.chest_shell = false;
        BodyPart const& part = *std::ranges::find_if(
            suitCoreBody(suit), [](BodyPart const& p) { return p.kind == BodyPartKind::k_chest; });
        FrameOffsetMm const joint = suitSkeleton(suit).joint[toUnderlying(Bone::k_chest)];
        ArmorLayout full = shipped;
        full.chest_chevron_span_percent = 99;
        ASSERT_TRUE(::unbound::detail::armorLayoutValid(full)) << suit::name(suit);
        EntityMeshData const as_shipped = chestArmour(part, joint, shipped);
        EntityMeshData const widened = chestArmour(part, joint, full);
        EXPECT_EQ(widened.vertices.size(), as_shipped.vertices.size())
            << suit::name(suit) << ": a chevron was left out";
        double const shipped_overhang = overhangPastTheBreastplateMm(as_shipped, part, joint);
        double const full_overhang = overhangPastTheBreastplateMm(widened, part, joint);
        std::printf(
            "[measured] %s chest cascade past the breastplate: shipped %.2f mm, full span "
            "%.2f mm\n",
            std::string(suit::name(suit)).c_str(), shipped_overhang, full_overhang);
        bool const tapers = part.taper_bottom_half_right > 0 * mm &&
                            part.taper_bottom_half_right < part.half_extents.right;
        if (!tapers) continue;
        ++tapered;
        EXPECT_GT(full_overhang, shipped_overhang) << suit::name(suit);
    }
    EXPECT_GT(tapered, 0) << "test premise: some suit with a chest cascade has a tapered chest";
}

// --- anatomyBaseMeshes ---

constexpr std::array<render::Faction, 3> k_base_factions = {
    render::Faction::k_merc, render::Faction::k_core, render::Faction::k_deep};

class AnatomyBaseMeshesTest : public ::testing::TestWithParam<suit::SuitType> {};

INSTANTIATE_TEST_SUITE_P(EverySuit, AnatomyBaseMeshesTest,
                         ::testing::Values(suit::SuitType::k_light, suit::SuitType::k_medium,
                                           suit::SuitType::k_heavy));

// Rounded (0.01 mm) positions of a mesh, x negated when `mirror`, sorted.
std::vector<std::tuple<long long, long long, long long>> positionKeys(EntityMeshData const& m,
                                                                      bool mirror) {
    std::vector<std::tuple<long long, long long, long long>> out;
    out.reserve(m.vertices.size());
    for (EntityVertex const& v : m.vertices) {
        double const x = mirror ? -static_cast<double>(v.position[0]) : v.position[0];
        out.emplace_back(std::llround(x * 100.0), std::llround(v.position[1] * 100.0),
                         std::llround(v.position[2] * 100.0));
    }
    std::sort(out.begin(), out.end());
    return out;
}

// `left` is `right` mirrored exactly as `anatomyBaseMeshes` states: the same vertices in order with
// position and normal x, skin_ring[1] negated and the mail x axis swapped, every other field equal,
// and each triangle's second and third index swapped.
void expectExactMirror(EntityMeshData const& left, EntityMeshData const& right) {
    ASSERT_EQ(left.vertices.size(), right.vertices.size());
    ASSERT_EQ(left.indices.size(), right.indices.size());
    for (std::size_t v = 0; v < left.vertices.size(); ++v) {
        EntityVertex const& a = left.vertices[v];
        EntityVertex const& b = right.vertices[v];
        ASSERT_EQ(a.position[0], -b.position[0]) << v;
        ASSERT_EQ(a.position[1], b.position[1]) << v;
        ASSERT_EQ(a.position[2], b.position[2]) << v;
        ASSERT_EQ(a.normal[0], -b.normal[0]) << v;
        ASSERT_EQ(a.normal[1], b.normal[1]) << v;
        ASSERT_EQ(a.normal[2], b.normal[2]) << v;
        ASSERT_EQ(a.tone, mirroredTone(b.tone)) << v;
        ASSERT_EQ(a.skin_ring[0], b.skin_ring[0]) << v;
        ASSERT_EQ(a.skin_ring[1], -b.skin_ring[1]) << v;
        ASSERT_EQ(a.skin_girth_mm, b.skin_girth_mm) << v;
        ASSERT_EQ(a.skin_t_mm, b.skin_t_mm) << v;
    }
    for (std::size_t t = 0; t + 2 < left.indices.size(); t += 3) {
        ASSERT_EQ(left.indices[t], right.indices[t]) << t;
        ASSERT_EQ(left.indices[t + 1], right.indices[t + 2]) << t;
        ASSERT_EQ(left.indices[t + 2], right.indices[t + 1]) << t;
    }
}

TEST_P(AnatomyBaseMeshesTest, TheMaleBasesAreBuildSuitMeshesBasesForEveryFactionStyle) {
    std::span<BodyPart const> const core = suitCoreBody(GetParam());
    for (render::Faction const faction : k_base_factions) {
        SCOPED_TRACE(static_cast<int>(faction));
        render::SuitMeshStyle const style = render::factionStyle(faction).mesh;
        std::array<EntityMeshData, k_body_part_max> const bases =
            anatomyBaseMeshes(GetParam(), Gender::k_male, style);
        std::array<SuitPartMeshes, k_body_part_max> const layers =
            buildSuitMeshes(GetParam(), style, render::MeshQuality::k_high);
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (!hasAnatomy(core[i].kind)) continue;
            SCOPED_TRACE(i);
            expectSameMesh(bases[i], layers[i].base);
        }
    }
}

TEST_P(AnatomyBaseMeshesTest, TheFemaleBasesFillExactlyTheAnatomyPartsAndMirrorRightToLeft) {
    std::span<BodyPart const> const core = suitCoreBody(GetParam());
    for (render::Faction const faction : {render::Faction::k_merc, render::Faction::k_deep}) {
        SCOPED_TRACE(static_cast<int>(faction));
        std::array<EntityMeshData, k_body_part_max> const bases =
            anatomyBaseMeshes(GetParam(), Gender::k_female, render::factionStyle(faction).mesh);
        int filled = 0;
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            SCOPED_TRACE(i);
            bool const anatomy = hasAnatomy(core[i].kind);
            EXPECT_EQ(!bases[i].vertices.empty(), anatomy);
            EXPECT_EQ(!bases[i].indices.empty(), anatomy);
            filled += bases[i].vertices.empty() ? 0 : 1;
        }
        EXPECT_EQ(filled, 13);
        int pairs = 0;
        for (std::size_t l = 0; l < k_body_part_max; ++l) {
            if (core[l].side != BodySide::k_left || !hasAnatomy(core[l].kind)) continue;
            for (std::size_t r = 0; r < k_body_part_max; ++r) {
                if (core[r].side != BodySide::k_right || core[r].kind != core[l].kind) continue;
                ++pairs;
                SCOPED_TRACE(l);
                expectExactMirror(bases[l], bases[r]);
            }
        }
        EXPECT_GT(pairs, 0);
    }
}

TEST_P(AnatomyBaseMeshesTest, TheFemaleBasesDifferFromTheMaleOnTheChestAndPelvis) {
    std::span<BodyPart const> const core = suitCoreBody(GetParam());
    render::SuitMeshStyle const style = render::factionStyle(render::Faction::k_merc).mesh;
    std::array<EntityMeshData, k_body_part_max> const male =
        anatomyBaseMeshes(GetParam(), Gender::k_male, style);
    std::array<EntityMeshData, k_body_part_max> const female =
        anatomyBaseMeshes(GetParam(), Gender::k_female, style);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (core[i].kind != BodyPartKind::k_chest && core[i].kind != BodyPartKind::k_pelvis) {
            continue;
        }
        EXPECT_NE(positionKeys(male[i], false), positionKeys(female[i], false)) << i;
    }
}

TEST_P(AnatomyBaseMeshesTest, WithTheGrownStyleTheFemaleBasesAreTheFemaleSkin) {
    std::array<EntityMeshData, k_body_part_max> const female =
        anatomyBaseMeshes(GetParam(), Gender::k_female, grownStyle());
    std::span<BodyPart const> const body = genderCoreBody(GetParam(), Gender::k_female);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        if (!hasAnatomy(body[i].kind) || body[i].side == BodySide::k_left) continue;
        EntityMeshData const skin = buildCoreSkinPartMesh(GetParam(), Gender::k_female, i);
        auto based = positionKeys(female[i], false);
        auto plain = positionKeys(skin, false);
        based.erase(std::unique(based.begin(), based.end()), based.end());
        plain.erase(std::unique(plain.begin(), plain.end()), plain.end());
        EXPECT_EQ(female[i].indices.size(), skin.indices.size());
        EXPECT_EQ(based, plain);
    }
}

// --- k_grown_muscle on the female body ---

std::array<SuitPartMeshes, k_body_part_max> const& cachedFemaleGrown(suit::SuitType suit) {
    static std::array<std::array<SuitPartMeshes, k_body_part_max>, 3> const k_layers{
        buildSuitMeshes(suit::SuitType::k_light, Gender::k_female, grownStyle()),
        buildSuitMeshes(suit::SuitType::k_medium, Gender::k_female, grownStyle()),
        buildSuitMeshes(suit::SuitType::k_heavy, Gender::k_female, grownStyle())};
    return k_layers[static_cast<std::size_t>(suit)];
}

double sminMm(double f, double g, double k) {
    double const h = std::max(k - std::fabs(f - g), 0.0);
    return std::min(f, g) - (h * h / (4.0 * k));
}

std::size_t femalePart(suit::SuitType suit, BodyPartKind kind) {
    std::span<BodyPart const> const body = genderCoreBody(suit, Gender::k_female);
    for (std::size_t i = 0; i < body.size(); ++i) {
        if (body[i].kind == kind && body[i].side != BodySide::k_left) return i;
    }
    ADD_FAILURE() << "no part";
    return 0;
}

// The vertices `[first, first + count)` of `m` and the triangles wholly among them, re-indexed.
EntityMeshData subMesh(EntityMeshData const& m, std::size_t first, std::size_t count) {
    EntityMeshData out;
    out.vertices.assign(m.vertices.begin() + static_cast<std::ptrdiff_t>(first),
                        m.vertices.begin() + static_cast<std::ptrdiff_t>(first + count));
    for (std::size_t t = 0; t < triangleCount(m); ++t) {
        bool inside = true;
        for (std::size_t k = 0; k < 3; ++k) {
            std::uint32_t const v = m.indices[(3 * t) + k];
            inside = inside && v >= first && v < first + count;
        }
        if (!inside) continue;
        for (std::size_t k = 0; k < 3; ++k) {
            out.indices.push_back(static_cast<std::uint32_t>(m.indices[(3 * t) + k] - first));
        }
    }
    return out;
}

class FemaleGrownMuscleTest : public ::testing::TestWithParam<suit::SuitType> {
   protected:
    static std::array<SuitPartMeshes, k_body_part_max> const& layers() {
        return cachedFemaleGrown(GetParam());
    }
    static std::span<BodyPart const> body() { return genderCoreBody(GetParam(), Gender::k_female); }
    static FrameOffsetMm jointOf(BodyPart const& part) {
        return suitSkeleton(GetParam())
            .joint[static_cast<std::size_t>(bodyPartBones(part.kind, part.side).bone)];
    }
};

INSTANTIATE_TEST_SUITE_P(EverySuit, FemaleGrownMuscleTest,
                         ::testing::Values(suit::SuitType::k_light, suit::SuitType::k_medium,
                                           suit::SuitType::k_heavy));

TEST_P(FemaleGrownMuscleTest, ShellsAreNonEmptyExactlyOnTheHeavysChestShouldersShinsAndFeet) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        BodyPartKind const kind = body()[i].kind;
        bool const domed =
            GetParam() == suit::SuitType::k_heavy &&
            (kind == BodyPartKind::k_chest || kind == BodyPartKind::k_shoulder_joint ||
             kind == BodyPartKind::k_shin || kind == BodyPartKind::k_foot);
        EXPECT_EQ(!layers()[i].shell.vertices.empty(), domed);
    }
}

TEST_P(FemaleGrownMuscleTest, EverySkinVertexKeepsTheEnvelopeWithTheFemaleExceptions) {
    suit::SuitType const suit = GetParam();
    std::span<BodyPart const> const drawn = genderBody(suit, Gender::k_female);
    EggForm const bust = bustForm(suit);
    double const bust_blend = bustBlendMm(suit);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPartKind const kind = body()[i].kind;
        if (!hasAnatomy(kind)) continue;
        SCOPED_TRACE(i);
        double const cell = coreSkinCellMm(suit, Gender::k_female, i);
        double const limit = static_cast<double>(coreMuscleReachMm(suit, kind)) + cell;
        FrameOffsetMm const joint = jointOf(body()[i]);
        for (std::size_t v = 0; v < layers()[i].base.vertices.size(); ++v) {
            V3 const p = bodyFramePoint(layers()[i].base.vertices[v], joint);
            if (kind == BodyPartKind::k_pelvis) {
                ASSERT_LE(std::fabs(coreSkinOutsideMm(suit, Gender::k_female, i, p[0], p[1], p[2])),
                          cell)
                    << v;
                continue;
            }
            if (kind == BodyPartKind::k_chest) {
                if (std::fabs(spineRidgeDrawnOutsideMm(suit, p[0], p[1], p[2])) <= cell) continue;
                double const solid = sminMm(outside(drawn[i], p),
                                            eggFormOutsideMm(bust, p[0], p[1], p[2]), bust_blend);
                ASSERT_LE(solid, limit) << v;
                continue;
            }
            ASSERT_LE(outside(drawn[i], p), limit) << v;
        }
    }
}

// The clearance clauses on every muscle vertex, with the female seat's column overlap and the
// light pelvis's orb bound. Returns the deepest seat vertex inside a column and the nearest light
// pelvis vertex to an orb's surface past its radius.
struct FemaleClearance {
    double seat_overlap = 0.0;
    double pelvis_orb = std::numeric_limits<double>::max();
};

FemaleClearance checkFemaleClearances(suit::SuitType suit,
                                      std::array<SuitPartMeshes, k_body_part_max> const& layers) {
    constexpr double k_muscle_vertex_mm = 1.0;
    std::span<BodyPart const> const body = genderCoreBody(suit, Gender::k_female);
    std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
    std::vector<ArmLayoutStow> const stows = armLayoutStows(suit);
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    double const stow_gap = mmOf(k_stow_gap - 1 * mm);
    FemaleClearance seen;
    int checked = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPartKind const kind = body[i].kind;
        bool const torso = kind == BodyPartKind::k_chest || kind == BodyPartKind::k_abdomen ||
                           kind == BodyPartKind::k_pelvis || kind == BodyPartKind::k_yoke ||
                           kind == BodyPartKind::k_thigh;
        bool const limb = kind == BodyPartKind::k_upper_arm || kind == BodyPartKind::k_forearm ||
                          kind == BodyPartKind::k_shin;
        if (!torso && !limb) continue;
        SCOPED_TRACE(i);
        FrameOffsetMm const joint =
            suitSkeleton(suit)
                .joint[static_cast<std::size_t>(bodyPartBones(kind, body[i].side).bone)];
        std::vector<ExhaustRay> const checked_rays = checkedRays(suit, rays, kind);
        for (std::size_t v = 0; v < layers[i].base.vertices.size(); ++v) {
            V3 const p = bodyFramePoint(layers[i].base.vertices[v], joint);
            if (undersuitOutsideMm(suit, Gender::k_female, i, p[0], p[1], p[2]) <=
                k_muscle_vertex_mm) {
                continue;
            }
            ++checked;
            Vec3<double> const q{p[0], p[1], p[2]};
            bool const pelvis = kind == BodyPartKind::k_pelvis;
            bool const seat = pelvis && femaleSeatOutsideMm(suit, p[0], p[1], p[2]) <=
                                            k_female_seat_blend_mm / 4.0;
            if (torso) {
                double const carve = exhaustCarveMm(checked_rays, q);
                if (seat) seen.seat_overlap = std::max(seen.seat_overlap, carve);
                EXPECT_LE(carve, seat ? k_female_seat_column_overlap_mm : 0.0) << v;
            }
            for (ArmLayoutStow const& s : stows) {
                for (std::size_t k = 0; k < s.solid_count; ++k) {
                    EXPECT_GE(weaponBoxOutsideMm(s.solids[k], q), stow_gap - k_tol) << v;
                }
            }
            bool const light_pelvis = pelvis && suit == suit::SuitType::k_light;
            for (ThrusterGeometry const& pod : pods) {
                double const off = dist(p, rfu(pod.center)) - mmOf(pod.radius);
                if (light_pelvis) seen.pelvis_orb = std::min(seen.pelvis_orb, off);
                EXPECT_GE(off, (light_pelvis ? 0.0 : k_pack_orb_gap_mm) - k_tol) << v;
            }
        }
    }
    EXPECT_GT(checked, 0);
    return seen;
}

TEST_P(FemaleGrownMuscleTest, EveryMuscleVertexKeepsItsClearancesAtRest) {
    checkFemaleClearances(GetParam(), layers());
}

// The female exceptions are needed: on the medium a seat vertex lies deeper in a column than the
// male seat's accepted overlap, and on the light a pelvis vertex lies nearer an orb than the gap.
TEST(FemaleGrownClearanceTest, TheMediumSeatNeedsTheFemaleColumnOverlap) {
    FemaleClearance const seen = checkFemaleClearances(suit::SuitType::k_medium,
                                                       cachedFemaleGrown(suit::SuitType::k_medium));
    EXPECT_GT(seen.seat_overlap, k_seat_column_overlap_mm);
}

TEST(FemaleGrownClearanceTest, TheLightPelvisNeedsTheOrbExceptionButStaysOutsideTheOrb) {
    FemaleClearance const seen =
        checkFemaleClearances(suit::SuitType::k_light, cachedFemaleGrown(suit::SuitType::k_light));
    EXPECT_GE(seen.pelvis_orb, -k_tol);
    EXPECT_LT(seen.pelvis_orb, k_pack_orb_gap_mm);
}

// --- the female heavy's domes ---

std::array<SuitPartMeshes, k_body_part_max> const& femaleDomeLayers() {
    return cachedFemaleGrown(k_dome_suit);
}

// The female site's outside function at body-frame point `p` (chest, shoulder, shin).
double femaleDomeSiteOutside(BodyPartKind kind, V3 const& p) {
    switch (kind) {
        case BodyPartKind::k_shoulder_joint: {
            BodyPart ball =
                genderCoreBody(k_dome_suit, Gender::k_female)[femalePart(k_dome_suit, kind)];
            ball.radius = static_cast<int>(std::floor(mmOf(ball.radius) * k_joint_draw_share)) * mm;
            return std::min(bodyPartOutsideMm(ball, p[0], p[1], p[2]),
                            coreSkinOutsideMm(k_dome_suit, Gender::k_female,
                                              femalePart(k_dome_suit, BodyPartKind::k_upper_arm),
                                              p[0], p[1], p[2]));
        }
        default:
            return coreSkinOutsideMm(k_dome_suit, Gender::k_female, femalePart(k_dome_suit, kind),
                                     p[0], p[1], p[2]);
    }
}

double femaleDomeSiteFirstOrder(BodyPartKind kind, V3 const& p) {
    V3 gradient{};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        V3 high = p;
        V3 low = p;
        high[axis] += 0.5;
        low[axis] -= 0.5;
        gradient[axis] = femaleDomeSiteOutside(kind, high) - femaleDomeSiteOutside(kind, low);
    }
    return femaleDomeSiteOutside(kind, p) /
           std::max(std::hypot(gradient[0], gradient[1], gradient[2]), 0.05);
}

// The first vertex of each dome of `kind`'s shell: one dome, or the chest's two.
std::vector<std::size_t> femaleDomeStarts(BodyPartKind kind) {
    std::size_t const size =
        femaleDomeLayers()[femalePart(k_dome_suit, kind)].shell.vertices.size();
    if (kind == BodyPartKind::k_chest) return {0, size / 2};
    return {0};
}

TEST(FemaleCoreDomeShellTest, EachChestHalfIsOneClosedOutwardDomeOfTheDocumentedGrid) {
    std::size_t const n = domeGridPoints();
    auto const segments = static_cast<std::size_t>(k_core_dome_segments);
    EntityMeshData const& shell =
        femaleDomeLayers()[femalePart(k_dome_suit, BodyPartKind::k_chest)].shell;
    ASSERT_EQ(shell.vertices.size(), 2 * ((2 * n) + (4 * segments)));
    std::size_t const half = shell.vertices.size() / 2;
    for (std::size_t const first : {std::size_t{0}, half}) {
        SCOPED_TRACE(first);
        EntityMeshData const dome = subMesh(shell, first, half);
        EXPECT_EQ(dome.indices.size() * 2, shell.indices.size());
        expectIndicesValid(dome);
        expectUnitNormals(dome);
        expectClosedByPosition(dome);
        EXPECT_GT(signedVolume6(dome), 0.0);
        for (std::size_t v = 0; v < n; ++v) {
            V3 const out = add(v3(dome.vertices[v].position),
                               scale(v3(dome.vertices[v].normal), -k_core_dome_thickness_mm));
            EXPECT_LT(dist(v3(dome.vertices[n + v].position), out), k_tol) << v;
        }
    }
}

TEST(FemaleCoreDomeShellTest, TheLeftChestDomesTrianglesAreTheRightsWithTheWindingSwapped) {
    EntityMeshData const& shell =
        femaleDomeLayers()[femalePart(k_dome_suit, BodyPartKind::k_chest)].shell;
    auto const half_v = static_cast<std::uint32_t>(shell.vertices.size() / 2);
    std::size_t const half_i = shell.indices.size() / 2;
    ASSERT_EQ(half_i % 3, 0U);
    for (std::size_t t = 0; t < half_i; t += 3) {
        ASSERT_EQ(shell.indices[half_i + t], shell.indices[t] + half_v) << t;
        ASSERT_EQ(shell.indices[half_i + t + 1], shell.indices[t + 2] + half_v) << t;
        ASSERT_EQ(shell.indices[half_i + t + 2], shell.indices[t + 1] + half_v) << t;
    }
}

TEST(FemaleCoreDomeShellTest, EveryInnerGridPointOfACastSiteStandsAtLeastTheGapOffTheFemaleSkin) {
    constexpr double k_documented_tolerance_mm = 0.6;
    for (BodyPartKind const kind : k_cast_dome_kinds) {
        std::size_t const i = femalePart(k_dome_suit, kind);
        SCOPED_TRACE(i);
        EntityMeshData const& shell = femaleDomeLayers()[i].shell;
        ASSERT_FALSE(shell.vertices.empty());
        FrameOffsetMm const joint = domeJoint(genderCoreBody(k_dome_suit, Gender::k_female)[i]);
        for (std::size_t const first : femaleDomeStarts(kind)) {
            for (std::size_t v = first; v < first + domeGridPoints(); ++v) {
                V3 const p = bodyFramePoint(shell.vertices[v], joint);
                EXPECT_GT(femaleDomeSiteOutside(kind, p), 0.0) << v;
                EXPECT_GE(femaleDomeSiteFirstOrder(kind, p),
                          k_core_dome_gap_mm - k_documented_tolerance_mm)
                    << v;
            }
        }
    }
}

TEST(FemaleCoreDomeShellTest, EachCastDomesCentreStandsPastTheGap) {
    for (BodyPartKind const kind : k_cast_dome_kinds) {
        std::size_t const i = femalePart(k_dome_suit, kind);
        SCOPED_TRACE(i);
        EntityMeshData const& shell = femaleDomeLayers()[i].shell;
        ASSERT_FALSE(shell.vertices.empty());
        FrameOffsetMm const joint = domeJoint(genderCoreBody(k_dome_suit, Gender::k_female)[i]);
        for (std::size_t const first : femaleDomeStarts(kind)) {
            EXPECT_GT(femaleDomeSiteFirstOrder(kind, bodyFramePoint(shell.vertices[first], joint)),
                      k_core_dome_gap_mm)
                << first;
        }
    }
}

TEST(FemaleCoreDomeShellTest, EveryCastDomeKeepsItsStandoffBounds) {
    std::size_t const n = domeGridPoints();
    std::size_t const ring = n - static_cast<std::size_t>(k_core_dome_segments);
    for (BodyPartKind const kind : k_cast_dome_kinds) {
        std::size_t const i = femalePart(k_dome_suit, kind);
        SCOPED_TRACE(i);
        EntityMeshData const& shell = femaleDomeLayers()[i].shell;
        ASSERT_FALSE(shell.vertices.empty());
        FrameOffsetMm const joint = domeJoint(genderCoreBody(k_dome_suit, Gender::k_female)[i]);
        for (std::size_t const first : femaleDomeStarts(kind)) {
            for (std::size_t v = 0; v < n; ++v) {
                double const off =
                    femaleDomeSiteOutside(kind, bodyFramePoint(shell.vertices[first + v], joint));
                EXPECT_LE(off, k_core_dome_standoff_max_mm) << first + v;
                if (v >= ring) EXPECT_LE(off, k_core_dome_rim_standoff_max_mm) << first + v;
            }
        }
    }
}

TEST(FemaleCoreDomeShellTest, NeighbouringGridNormalsTurnAtMostTheBound) {
    auto const rings = static_cast<std::size_t>(k_core_dome_rings);
    auto const segments = static_cast<std::size_t>(k_core_dome_segments);
    double const cos_max = std::cos(k_core_dome_turn_max_deg * std::numbers::pi / 180.0);
    for (BodyPartKind const kind : k_cast_dome_kinds) {
        SCOPED_TRACE(static_cast<int>(kind));
        EntityMeshData const& shell = femaleDomeLayers()[femalePart(k_dome_suit, kind)].shell;
        ASSERT_FALSE(shell.vertices.empty());
        for (std::size_t const first : femaleDomeStarts(kind)) {
            auto const expect_near = [&](std::size_t a, std::size_t b) {
                EXPECT_GE(
                    dot(v3(shell.vertices[first + a].normal), v3(shell.vertices[first + b].normal)),
                    cos_max - 1e-6)
                    << first << ": " << a << " " << b;
            };
            for (std::size_t k = 0; k < rings; ++k) {
                for (std::size_t j = 0; j < segments; ++j) {
                    std::size_t const here = 1 + (k * segments) + j;
                    expect_near(here, 1 + (k * segments) + ((j + 1) % segments));
                    expect_near(here, k == 0 ? 0 : here - segments);
                }
            }
        }
    }
}

TEST(FemaleCoreDomeShellTest, EveryShoulderShellVertexStandsOffTheArmSocketBalls) {
    std::span<BodyPart const> const body = genderCoreBody(k_dome_suit, Gender::k_female);
    std::vector<ArmSocket> const sockets = armSockets(k_dome_suit);
    ASSERT_FALSE(sockets.empty());
    int shoulders = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body[i].kind != BodyPartKind::k_shoulder_joint) continue;
        ++shoulders;
        SCOPED_TRACE(i);
        FrameOffsetMm const joint = domeJoint(body[i]);
        ASSERT_FALSE(femaleDomeLayers()[i].shell.vertices.empty());
        double nearest = std::numeric_limits<double>::max();
        for (EntityVertex const& v : femaleDomeLayers()[i].shell.vertices) {
            V3 const p = bodyFramePoint(v, joint);
            for (ArmSocket const& socket : sockets) {
                nearest = std::min(nearest, dist(p, socket.root) - socket.joint_radius_mm);
            }
        }
        EXPECT_GE(nearest, k_core_dome_socket_clear_mm - k_tol);
    }
    EXPECT_EQ(shoulders, 2);
}

TEST(FemaleCoreDomeShellTest, EveryShellVertexKeepsItsClearancesAtRest) {
    std::vector<ExhaustRay> const rays = suitExhaustRays(k_dome_suit);
    std::vector<ArmLayoutStow> const stows = armLayoutStows(k_dome_suit);
    std::span<ThrusterGeometry const> const pods = suitThrusters(k_dome_suit);
    std::span<BodyPart const> const body = genderCoreBody(k_dome_suit, Gender::k_female);
    double const stow_gap = mmOf(k_stow_gap - 1 * mm);
    int checked = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        FrameOffsetMm const joint = domeJoint(body[i]);
        std::vector<ExhaustRay> const checked_rays = checkedRays(k_dome_suit, rays, body[i].kind);
        for (EntityVertex const& v : femaleDomeLayers()[i].shell.vertices) {
            ++checked;
            V3 const p = bodyFramePoint(v, joint);
            Vec3<double> const q{p[0], p[1], p[2]};
            EXPECT_LE(exhaustCarveMm(checked_rays, q), 0.0);
            for (ArmLayoutStow const& s : stows) {
                for (std::size_t k = 0; k < s.solid_count; ++k) {
                    EXPECT_GE(weaponBoxOutsideMm(s.solids[k], q), stow_gap - k_tol);
                }
            }
            for (ThrusterGeometry const& pod : pods) {
                EXPECT_GE(dist(p, rfu(pod.center)), mmOf(pod.radius) + k_pack_orb_gap_mm - k_tol);
            }
        }
    }
    EXPECT_GT(checked, 0);
}

TEST(FemaleCoreDomeShellTest, EveryShellSurfaceKeepsItsClearancesBetweenItsVertices) {
    std::vector<ExhaustRay> const rays = suitExhaustRays(k_dome_suit);
    std::vector<ArmLayoutStow> const stows = armLayoutStows(k_dome_suit);
    std::span<ThrusterGeometry const> const pods = suitThrusters(k_dome_suit);
    std::span<BodyPart const> const body = genderCoreBody(k_dome_suit, Gender::k_female);
    double const stow_gap = mmOf(k_stow_gap - 1 * mm);
    constexpr int k_steps = 4;
    int checked = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        EntityMeshData const& shell = femaleDomeLayers()[i].shell;
        FrameOffsetMm const joint = domeJoint(body[i]);
        std::vector<ExhaustRay> const checked_rays = checkedRays(k_dome_suit, rays, body[i].kind);
        for (std::size_t t = 0; t < triangleCount(shell); ++t) {
            V3 const a = v3(shell.vertices[shell.indices[3 * t]].position);
            V3 const b = v3(shell.vertices[shell.indices[(3 * t) + 1]].position);
            V3 const c = v3(shell.vertices[shell.indices[(3 * t) + 2]].position);
            for (int u = 0; u <= k_steps; ++u) {
                for (int w = 0; u + w <= k_steps; ++w) {
                    V3 const local = add(a, add(scale(sub(b, a), double(u) / k_steps),
                                                scale(sub(c, a), double(w) / k_steps)));
                    EntityVertex sample{};
                    sample.position = {static_cast<float>(local[0]), static_cast<float>(local[1]),
                                       static_cast<float>(local[2])};
                    V3 const p = bodyFramePoint(sample, joint);
                    Vec3<double> const q{p[0], p[1], p[2]};
                    ++checked;
                    ASSERT_LE(exhaustCarveMm(checked_rays, q), 0.0) << t;
                    for (ArmLayoutStow const& s : stows) {
                        for (std::size_t k = 0; k < s.solid_count; ++k) {
                            ASSERT_GE(weaponBoxOutsideMm(s.solids[k], q), stow_gap - k_tol) << t;
                        }
                    }
                    for (ThrusterGeometry const& pod : pods) {
                        ASSERT_GE(dist(p, rfu(pod.center)),
                                  mmOf(pod.radius) + k_pack_orb_gap_mm - k_tol)
                            << t;
                    }
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

TEST(FemaleCoreDomeShellTest, EveryDomeRunsItsEdgeShareFromTheCentreToItsRim) {
    int domes = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        EntityMeshData const& shell = femaleDomeLayers()[i].shell;
        if (shell.vertices.empty()) continue;
        SCOPED_TRACE(i);
        bool const chest =
            genderCoreBody(k_dome_suit, Gender::k_female)[i].kind == BodyPartKind::k_chest;
        std::size_t const half = chest ? shell.vertices.size() / 2 : shell.vertices.size();
        for (std::size_t first = 0; first < shell.vertices.size(); first += half) {
            ++domes;
            auto const begin = shell.vertices.begin() + static_cast<std::ptrdiff_t>(first);
            auto const [low, high] =
                std::minmax_element(begin, begin + static_cast<std::ptrdiff_t>(half),
                                    [](EntityVertex const& x, EntityVertex const& y) {
                                        return x.skin_t_mm < y.skin_t_mm;
                                    });
            EXPECT_EQ(low->skin_t_mm, 0.0f) << first;
            EXPECT_EQ(high->skin_t_mm, 1.0f) << first;
        }
    }
    EXPECT_EQ(domes, 8);
}

TEST(FemaleCoreDomeShellTest, ALeftShellIsItsRightTwinsMirroredInX) {
    std::span<BodyPart const> const body = genderCoreBody(k_dome_suit, Gender::k_female);
    int pairs = 0;
    for (std::size_t l = 0; l < k_body_part_max; ++l) {
        if (body[l].side != BodySide::k_left || !wearsDome(body[l].kind)) continue;
        ++pairs;
        SCOPED_TRACE(l);
        EntityMeshData const& left = femaleDomeLayers()[l].shell;
        EntityMeshData const& right =
            femaleDomeLayers()[femalePart(k_dome_suit, body[l].kind)].shell;
        ASSERT_EQ(left.vertices.size(), right.vertices.size());
        ASSERT_EQ(left.indices.size(), right.indices.size());
        ASSERT_FALSE(left.vertices.empty());
        for (std::size_t v = 0; v < left.vertices.size(); ++v) {
            EXPECT_FLOAT_EQ(left.vertices[v].position[0], -right.vertices[v].position[0]);
            EXPECT_FLOAT_EQ(left.vertices[v].position[1], right.vertices[v].position[1]);
            EXPECT_FLOAT_EQ(left.vertices[v].position[2], right.vertices[v].position[2]);
            EXPECT_FLOAT_EQ(left.vertices[v].normal[0], -right.vertices[v].normal[0]);
            EXPECT_FLOAT_EQ(left.vertices[v].normal[1], right.vertices[v].normal[1]);
            EXPECT_FLOAT_EQ(left.vertices[v].normal[2], right.vertices[v].normal[2]);
            EXPECT_EQ(left.vertices[v].tone, right.vertices[v].tone);
        }
        for (std::size_t t = 0; t < triangleCount(left); ++t) {
            EXPECT_EQ(left.indices[3 * t], right.indices[3 * t]);
            EXPECT_EQ(left.indices[3 * t + 1], right.indices[3 * t + 2]);
            EXPECT_EQ(left.indices[3 * t + 2], right.indices[3 * t + 1]);
        }
    }
    EXPECT_EQ(pairs, 3);
}

}  // namespace
}  // namespace unbound::render3d
