/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/skin_plane.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/mail_pattern.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"

// skinFaceOf, planeSkinVertex and planeMapSkin against skin_plane.hpp's documented classes,
// plane coordinates and mesh consequences, on synthetic triangles and boxes.
namespace unbound::render3d {
namespace {

using V3 = std::array<double, 3>;

constexpr double k_g = k_skin_plane_girth_mm;
constexpr FrameOffsetMm k_joint{.right = 12 * mm, .forward = -40 * mm, .up = 1300 * mm};

V3 v3(std::array<float, 3> const& a) { return {a[0], a[1], a[2]}; }
V3 sub(V3 const& a, V3 const& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
V3 add(V3 const& a, V3 const& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
V3 scale(V3 const& a, double k) { return {a[0] * k, a[1] * k, a[2] * k}; }
double dot(V3 const& a, V3 const& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
V3 cross(V3 const& a, V3 const& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
double len(V3 const& a) { return std::sqrt(dot(a, a)); }
V3 unit(V3 const& a) { return scale(a, 1.0 / len(a)); }
std::array<float, 3> f3(V3 const& a) {
    return {static_cast<float>(a[0]), static_cast<float>(a[1]), static_cast<float>(a[2])};
}
double whole(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

// The joint in mesh axes `(right, up, forward)`.
V3 jointMesh(FrameOffsetMm const& j) { return {whole(j.right), whole(j.up), whole(j.forward)}; }
// A mesh-axes point's body point `(right, forward, up)`.
V3 bodyOf(V3 const& p, FrameOffsetMm const& j) {
    return {p[0] + whole(j.right), p[2] + whole(j.forward), p[1] + whole(j.up)};
}

// The plane coordinate `a` a flat vertex's ring encodes, in `[0, G)`.
double arcOf(EntityVertex const& v) {
    double const a = std::atan2(v.skin_ring[1], v.skin_ring[0]) * k_g / (2.0 * std::numbers::pi);
    return a < 0.0 ? a + k_g : a;
}
// `x` and `y` equal modulo the period `G`.
double offPeriod(double x, double y) { return std::abs(std::remainder(x - y, k_g)); }

EntityVertex mailVertex(V3 const& p, V3 const& n, std::uint32_t tone) {
    EntityVertex v;
    v.position = f3(p);
    v.normal = f3(n);
    v.tone = tone;
    v.skin_ring = {1.0f, 0.0f};
    v.skin_girth_mm = 300.0f;
    v.skin_t_mm = 5.0f;
    return v;
}
std::uint32_t const k_mail = mailTone(MeshTone::k_undersuit, MeshAxis::k_neg_y);

bool sameVertex(EntityVertex const& a, EntityVertex const& b) {
    return a.position == b.position && a.normal == b.normal && a.tone == b.tone &&
           a.skin_ring == b.skin_ring && a.skin_girth_mm == b.skin_girth_mm &&
           a.skin_t_mm == b.skin_t_mm;
}

// --- skinFaceOf ---

constexpr V3 k_centre{0.0, 0.0, 1000.0};
SkinBox const k_box{.low = {-100.0, -100.0, 900.0}, .high = {100.0, 100.0, 1100.0}};

// A unit normal with `up` component `y`, the rest along `x` (or `z`).
V3 tilted(double y, bool along_z = false) {
    double const s = std::sqrt(1.0 - y * y);
    return along_z ? V3{0.0, y, s} : V3{s, y, 0.0};
}

TEST(SkinFaceOfTest, AnUpFacingNormalIsTopWithOrWithoutABox) {
    EXPECT_EQ(skinFaceOf({0.0, 1.0, 0.0}, k_centre, std::nullopt), SkinFace::k_top);
    EXPECT_EQ(skinFaceOf({0.0, 1.0, 0.0}, k_centre, k_box), SkinFace::k_top);
    EXPECT_EQ(skinFaceOf({0.0, 1.0, 0.0}, {5000.0, 0.0, 0.0}, k_box), SkinFace::k_top);
}

TEST(SkinFaceOfTest, TheTopBoundaryIsTheLeastUpComponent) {
    double const above = k_skin_top_min_up + 1e-6;
    double const below = k_skin_top_min_up - 1e-6;
    EXPECT_EQ(skinFaceOf(tilted(above), k_centre, std::nullopt), SkinFace::k_top);
    EXPECT_EQ(skinFaceOf(tilted(below), k_centre, std::nullopt), SkinFace::k_ring);
    EXPECT_EQ(skinFaceOf(tilted(above), k_centre, k_box), SkinFace::k_top);
    EXPECT_EQ(skinFaceOf(tilted(below), k_centre, k_box), SkinFace::k_side);
    EXPECT_EQ(skinFaceOf(tilted(below, true), k_centre, k_box), SkinFace::k_rear);
}

TEST(SkinFaceOfTest, InsideTheBoxAForwardOrBackNormalIsRearAndASidewaysOneIsSide) {
    EXPECT_EQ(skinFaceOf({0.0, 0.0, -1.0}, k_centre, k_box), SkinFace::k_rear);
    EXPECT_EQ(skinFaceOf({0.0, 0.0, 1.0}, k_centre, k_box), SkinFace::k_rear);
    EXPECT_EQ(skinFaceOf({0.0, -1.0, 0.0}, k_centre, k_box), SkinFace::k_rear);
    EXPECT_EQ(skinFaceOf({1.0, 0.0, 0.0}, k_centre, k_box), SkinFace::k_side);
    EXPECT_EQ(skinFaceOf({-1.0, 0.0, 0.0}, k_centre, k_box), SkinFace::k_side);
    EXPECT_EQ(skinFaceOf({0.6, 0.0, 0.8}, k_centre, k_box), SkinFace::k_rear);
    EXPECT_EQ(skinFaceOf({0.8, 0.0, -0.6}, k_centre, k_box), SkinFace::k_side);
}

TEST(SkinFaceOfTest, EqualForwardAndSidewaysComponentsAreRear) {
    double const s = std::numbers::sqrt2 / 2.0;
    EXPECT_EQ(skinFaceOf({s, 0.0, s}, k_centre, k_box), SkinFace::k_rear);
    EXPECT_EQ(skinFaceOf({-s, 0.0, -s}, k_centre, k_box), SkinFace::k_rear);
}

TEST(SkinFaceOfTest, ACentroidOnTheBoxsFaceCountsAsInside) {
    EXPECT_EQ(skinFaceOf({0.0, 0.0, -1.0}, k_box.high, k_box), SkinFace::k_rear);
    EXPECT_EQ(skinFaceOf({1.0, 0.0, 0.0}, k_box.low, k_box), SkinFace::k_side);
    EXPECT_EQ(skinFaceOf({0.0, 0.0, -1.0}, {0.0, -100.0, 1000.0}, k_box), SkinFace::k_rear);
}

TEST(SkinFaceOfTest, ACentroidOutsideTheBoxIsRing) {
    for (V3 const c : {V3{100.5, 0.0, 1000.0}, V3{0.0, -100.5, 1000.0}, V3{0.0, 0.0, 1100.5}}) {
        EXPECT_EQ(skinFaceOf({0.0, 0.0, -1.0}, c, k_box), SkinFace::k_ring);
        EXPECT_EQ(skinFaceOf({1.0, 0.0, 0.0}, c, k_box), SkinFace::k_ring);
    }
}

TEST(SkinFaceOfTest, WithoutABoxNoNormalIsRearOrSide) {
    for (V3 const n : {V3{0.0, 0.0, -1.0}, V3{1.0, 0.0, 0.0}, V3{0.0, -1.0, 0.0},
                       unit(V3{1.0, 0.5, 1.0}), tilted(k_skin_top_min_up - 1e-3)}) {
        EXPECT_EQ(skinFaceOf(n, k_centre, std::nullopt), SkinFace::k_ring);
    }
}

// --- planeSkinVertex ---

struct ClassCase {
    SkinFace face;
    MeshAxis axis;
    V3 normal;  // a normal of the class's facing, mesh axes
};
constexpr std::array<ClassCase, 4> k_classes{{
    {SkinFace::k_top, MeshAxis::k_neg_z, {0.0, 1.0, 0.0}},
    {SkinFace::k_rear, MeshAxis::k_neg_y, {0.0, 0.0, -1.0}},
    {SkinFace::k_side, MeshAxis::k_neg_y, {1.0, 0.0, 0.0}},
    {SkinFace::k_side, MeshAxis::k_neg_y, {-1.0, 0.0, 0.0}},
}};

// A point on the class's facing side of the part (sideways faces on their own side of `right`).
V3 pointFor(ClassCase const& c) { return {c.normal[0] * 60.0 + 7.0 * c.normal[0], 37.0, -23.0}; }

TEST(PlaneSkinVertexTest, EachClassTakesItsAxisAndTheDocumentedPlaneCoordinates) {
    for (ClassCase const& c : k_classes) {
        V3 const p = pointFor(c);
        EntityVertex const got = planeSkinVertex(mailVertex(p, c.normal, k_mail), c.face, k_joint);
        V3 const b = bodyOf(p, k_joint);
        double a = 0.0;
        double t = 0.0;
        switch (c.face) {
            case SkinFace::k_top:
                a = b[0];
                t = -b[1];
                break;
            case SkinFace::k_rear:
                a = b[0];
                t = -b[2];
                break;
            default:
                a = b[0] >= 0.0 ? b[1] : -b[1];
                t = -b[2];
                break;
        }
        EXPECT_EQ(mailAxisOf(got.tone), c.axis);
        EXPECT_EQ(got.skin_girth_mm, k_skin_plane_girth_mm);
        EXPECT_NEAR(got.skin_t_mm, t, 1e-2);
        EXPECT_NEAR(got.skin_t_mm, dot(add(p, jointMesh(k_joint)), v3(meshAxisVector(c.axis))),
                    1e-2);
        EXPECT_NEAR(offPeriod(arcOf(got), a), 0.0, 1e-2);
        EXPECT_NEAR(std::hypot(got.skin_ring[0], got.skin_ring[1]), 1.0, 1e-5);
    }
}

TEST(PlaneSkinVertexTest, PositionNormalPaletteAndOtherToneBitsStay) {
    std::uint32_t const tone = mailTone(MeshTone::k_secondary, MeshAxis::k_pos_x) |
                               k_tone_self_glow_bit | k_tone_ember_bit;
    for (ClassCase const& c : k_classes) {
        EntityVertex const in = mailVertex(pointFor(c), c.normal, tone);
        EntityVertex const got = planeSkinVertex(in, c.face, k_joint);
        EXPECT_EQ(got.position, in.position);
        EXPECT_EQ(got.normal, in.normal);
        EXPECT_EQ(got.tone, mailTone(MeshTone::k_secondary, c.axis) | k_tone_self_glow_bit |
                                k_tone_ember_bit);
    }
}

// A small step along `cross(axis, n)` grows `a`.
TEST(PlaneSkinVertexTest, TheArcGrowsAlongTheAxisCrossTheNormal) {
    for (ClassCase const& c : k_classes) {
        V3 const p = pointFor(c);
        V3 const dir = cross(v3(meshAxisVector(c.axis)), c.normal);
        EntityVertex const here = planeSkinVertex(mailVertex(p, c.normal, k_mail), c.face, k_joint);
        EntityVertex const there =
            planeSkinVertex(mailVertex(add(p, dir), c.normal, k_mail), c.face, k_joint);
        double const step = std::remainder(arcOf(there) - arcOf(here), k_g);
        EXPECT_NEAR(step, 1.0, 1e-2);
    }
}

// Far from the origin the ring repeats with the period `G`.
TEST(PlaneSkinVertexTest, TheArcIsTakenModuloThePeriod) {
    ClassCase const& c = k_classes[0];
    V3 const p{1234.0, 10.0, 0.0};
    EntityVertex const near = planeSkinVertex(mailVertex(p, c.normal, k_mail), c.face, k_joint);
    EntityVertex const far =
        planeSkinVertex(mailVertex(add(p, {k_g, 0.0, 0.0}), c.normal, k_mail), c.face, k_joint);
    EXPECT_NEAR(offPeriod(arcOf(near), arcOf(far)), 0.0, 1e-2);
}

TEST(SkinPlaneGirthTest, IsAWholeNumberOfEveryPatternsCells) {
    for (float const cell : {k_mail_scale_width_mm, k_hex_cell_mm, k_skin_cell_mm}) {
        EXPECT_EQ(skinRingCells(k_skin_plane_girth_mm, cell) * cell, k_skin_plane_girth_mm);
    }
}

// --- planeMapSkin ---

// A box `[-h, h]` in x, `[y0, y0 + 2h]` in y, `[-h, h]` in z (mesh axes) of 8 shared mail vertices
// and 12 outward triangles.
EntityMeshData boxMesh(double h, double y0) {
    EntityMeshData m;
    for (int i = 0; i < 8; ++i) {
        V3 const p{(i & 1) != 0 ? h : -h, (i & 2) != 0 ? y0 + 2 * h : y0, (i & 4) != 0 ? h : -h};
        m.vertices.push_back(mailVertex(p, unit(sub(p, {0.0, y0 + h, 0.0})), k_mail));
    }
    V3 const centre{0.0, y0 + h, 0.0};
    auto quad = [&](std::uint32_t a, std::uint32_t b, std::uint32_t c, std::uint32_t d) {
        for (std::array<std::uint32_t, 3> tri : {std::array{a, b, c}, std::array{a, c, d}}) {
            V3 const p0 = v3(m.vertices[tri[0]].position);
            V3 const n = cross(sub(v3(m.vertices[tri[1]].position), p0),
                               sub(v3(m.vertices[tri[2]].position), p0));
            if (dot(n, sub(p0, centre)) < 0.0) std::swap(tri[1], tri[2]);
            m.indices.insert(m.indices.end(), tri.begin(), tri.end());
        }
    };
    quad(0, 1, 3, 2);  // z = -h
    quad(4, 5, 7, 6);  // z = +h
    quad(0, 1, 5, 4);  // y = y0
    quad(2, 3, 7, 6);  // y = top
    quad(0, 2, 6, 4);  // x = -h
    quad(1, 3, 7, 5);  // x = +h
    return m;
}

V3 cornerBody(EntityMeshData const& m, std::size_t k) {
    return bodyOf(v3(m.vertices[m.indices[k]].position), k_joint);
}
V3 faceNormal(EntityMeshData const& m, std::size_t tri) {
    V3 const p0 = v3(m.vertices[m.indices[3 * tri]].position);
    return cross(sub(v3(m.vertices[m.indices[3 * tri + 1]].position), p0),
                 sub(v3(m.vertices[m.indices[3 * tri + 2]].position), p0));
}
bool allMail(EntityMeshData const& m, std::size_t tri) {
    for (std::size_t k = 0; k < 3; ++k) {
        if (!mailAxisOf(m.vertices[m.indices[3 * tri + k]].tone).has_value()) return false;
    }
    return true;
}
// The documented class of a triangle of `m`, nullopt where `planeMapSkin` keeps it.
std::optional<SkinFace> documentedFace(EntityMeshData const& m, std::size_t tri,
                                       std::optional<SkinBox> const& box) {
    V3 const n = faceNormal(m, tri);
    if (!allMail(m, tri) || len(n) <= 1e-9) return std::nullopt;
    V3 const c = scale(
        add(add(cornerBody(m, 3 * tri), cornerBody(m, 3 * tri + 1)), cornerBody(m, 3 * tri + 2)),
        1.0 / 3.0);
    SkinFace const face = skinFaceOf(unit(n), c, box);
    if (face == SkinFace::k_ring) return std::nullopt;
    return face;
}

// Every documented consequence of `planeMapSkin(original) == mapped`: triangles keep their corners,
// a mapped triangle's corners are the copies `planeSkinVertex` makes, appended once per distinct
// `(i, face)` in first-use order after the unchanged originals.
void expectDocumentedMap(EntityMeshData const& original, EntityMeshData const& mapped,
                         std::optional<SkinBox> const& box) {
    ASSERT_EQ(mapped.indices.size(), original.indices.size());
    ASSERT_GE(mapped.vertices.size(), original.vertices.size());
    for (std::size_t v = 0; v < original.vertices.size(); ++v) {
        EXPECT_TRUE(sameVertex(mapped.vertices[v], original.vertices[v])) << v;
    }
    std::vector<std::pair<std::uint32_t, SkinFace>> copies;
    for (std::size_t tri = 0; tri < original.indices.size() / 3; ++tri) {
        std::optional<SkinFace> const face = documentedFace(original, tri, box);
        for (std::size_t k = 3 * tri; k < 3 * tri + 3; ++k) {
            std::uint32_t const i = original.indices[k];
            std::uint32_t const got = mapped.indices[k];
            ASSERT_LT(got, mapped.vertices.size());
            EXPECT_EQ(mapped.vertices[got].position, original.vertices[i].position) << k;
            EXPECT_EQ(mapped.vertices[got].normal, original.vertices[i].normal) << k;
            if (!face.has_value()) {
                EXPECT_EQ(got, i) << k;
                continue;
            }
            std::size_t slot = 0;
            while (slot < copies.size() && copies[slot] != std::pair{i, *face}) ++slot;
            if (slot == copies.size()) copies.emplace_back(i, *face);
            EXPECT_EQ(got, original.vertices.size() + slot) << k;
            EXPECT_TRUE(sameVertex(mapped.vertices[got],
                                   planeSkinVertex(original.vertices[i], *face, k_joint)))
                << k;
            EXPECT_EQ(mapped.vertices[got].skin_girth_mm, k_skin_plane_girth_mm) << k;
        }
    }
    EXPECT_EQ(mapped.vertices.size(), original.vertices.size() + copies.size());
}

// The singular values of the map from a flat triangle's surface to `(arc, t)`.
std::pair<double, double> singularValues(EntityMeshData const& m, std::size_t tri) {
    std::array<V3, 3> p{};
    std::array<std::array<double, 2>, 3> q{};
    for (std::size_t k = 0; k < 3; ++k) {
        EntityVertex const& v = m.vertices[m.indices[3 * tri + k]];
        p[k] = v3(v.position);
        q[k] = {arcOf(v), v.skin_t_mm};
    }
    for (std::size_t k = 1; k < 3; ++k) q[k][0] = q[0][0] + std::remainder(q[k][0] - q[0][0], k_g);
    V3 const e1 = unit(sub(p[1], p[0]));
    V3 const e2 = unit(cross(cross(e1, sub(p[2], p[0])), e1));
    // Surface frame coordinates of the two edges, and their images.
    double const u1 = dot(sub(p[1], p[0]), e1);
    double const u2 = dot(sub(p[2], p[0]), e1);
    double const v2 = dot(sub(p[2], p[0]), e2);
    std::array<double, 2> const d1{q[1][0] - q[0][0], q[1][1] - q[0][1]};
    std::array<double, 2> const d2{q[2][0] - q[0][0], q[2][1] - q[0][1]};
    // J [u1 u2; 0 v2] = [d1 d2].
    double const a = d1[0] / u1;
    double const c = d1[1] / u1;
    double const b = (d2[0] - a * u2) / v2;
    double const d = (d2[1] - c * u2) / v2;
    double const s = a * a + b * b + c * c + d * d;
    double const det = std::abs(a * d - b * c);
    double const root = std::sqrt(std::max(0.0, s * s / 4.0 - det * det));
    return {std::sqrt(s / 2.0 + root), std::sqrt(std::max(0.0, s / 2.0 - root))};
}

V3 projection(SkinFace face) {
    switch (face) {
        case SkinFace::k_top:
            return {0.0, 1.0, 0.0};
        case SkinFace::k_rear:
            return {0.0, 0.0, 1.0};
        default:
            return {1.0, 0.0, 0.0};
    }
}

// Body box around a mesh box of half size `h` from mesh `y0`, grown by `g`.
SkinBox bodyBox(double h, double y0, double g) {
    V3 const lo = bodyOf({-h - g, y0 - g, -h - g}, k_joint);
    V3 const hi = bodyOf({h + g, y0 + 2 * h + g, h + g}, k_joint);
    return {.low = lo, .high = hi};
}

TEST(PlaneMapSkinTest, WithoutABoxOnlyTheTopMapsFlat) {
    EntityMeshData const box = boxMesh(50.0, 10.0);
    EntityMeshData mapped = box;
    planeMapSkin(mapped, k_joint, std::nullopt);
    expectDocumentedMap(box, mapped, std::nullopt);
    std::size_t flat = 0;
    for (std::size_t tri = 0; tri < 12; ++tri) {
        bool const up = unit(faceNormal(box, tri))[1] > 0.5;
        flat += up ? 1 : 0;
        EXPECT_EQ(mapped.indices[3 * tri] >= box.vertices.size(), up) << tri;
    }
    EXPECT_EQ(flat, 2u);
}

TEST(PlaneMapSkinTest, InsideABoxEveryFaceMapsFlatByItsClass) {
    EntityMeshData const box = boxMesh(50.0, 10.0);
    std::optional<SkinBox> const skin_box = bodyBox(50.0, 10.0, 1.0);
    EntityMeshData mapped = box;
    planeMapSkin(mapped, k_joint, skin_box);
    expectDocumentedMap(box, mapped, skin_box);
    for (std::size_t tri = 0; tri < 12; ++tri) {
        std::optional<SkinFace> const face = documentedFace(box, tri, skin_box);
        ASSERT_TRUE(face.has_value()) << tri;
        // No triangle mixes two classes: its three corners share one axis.
        std::optional<MeshAxis> const axis =
            mailAxisOf(mapped.vertices[mapped.indices[3 * tri]].tone);
        for (std::size_t k = 1; k < 3; ++k) {
            EXPECT_EQ(mailAxisOf(mapped.vertices[mapped.indices[3 * tri + k]].tone), axis) << tri;
        }
        auto const [hi, lo] = singularValues(mapped, tri);
        EXPECT_LE(hi, 1.0 + 1e-3) << tri;
        EXPECT_GE(lo, std::abs(dot(unit(faceNormal(box, tri)), projection(*face))) - 1e-3) << tri;
    }
}

// Tilted triangles stretch by at most one and shrink by no more than their lean.
TEST(PlaneMapSkinTest, ATiltedFlatTrianglesStretchIsBoundedByItsLean) {
    EntityMeshData mesh;
    V3 const n = unit(V3{0.3, 1.0, -0.4});
    V3 const e1 = unit(cross(n, V3{0.0, 0.0, 1.0}));
    V3 const e2 = cross(n, e1);
    V3 const o{20.0, 30.0, -10.0};
    for (V3 const p : {o, add(o, scale(e1, 40.0)), add(o, scale(e2, 40.0))}) {
        mesh.vertices.push_back(mailVertex(p, n, k_mail));
    }
    mesh.indices = {0, 1, 2};
    if (dot(faceNormal(mesh, 0), n) < 0.0) mesh.indices = {0, 2, 1};
    EntityMeshData mapped = mesh;
    planeMapSkin(mapped, k_joint, std::nullopt);
    expectDocumentedMap(mesh, mapped, std::nullopt);
    ASSERT_GE(mapped.indices[0], mesh.vertices.size());
    auto const [hi, lo] = singularValues(mapped, 0);
    EXPECT_LE(hi, 1.0 + 1e-3);
    EXPECT_GE(lo, n[1] - 1e-3);
}

// A triangle with a non-mail corner and a degenerate one are kept, next to a mapped top.
TEST(PlaneMapSkinTest, NonMailAndDegenerateTrianglesAreKept) {
    EntityMeshData mesh;
    std::uint32_t const plain = static_cast<std::uint32_t>(MeshTone::k_primary);
    V3 const up{0.0, 1.0, 0.0};
    // 0-2: a mail top; 3-5: a top with one plain corner; 6-8: three collinear mail points.
    for (V3 const p : {V3{0, 0, 0}, V3{0, 0, -30}, V3{30, 0, 0}}) {
        mesh.vertices.push_back(mailVertex(p, up, k_mail));
    }
    mesh.vertices.push_back(mailVertex({0, 5, 0}, up, k_mail));
    mesh.vertices.push_back(mailVertex({0, 5, -30}, up, plain));
    mesh.vertices.push_back(mailVertex({30, 5, 0}, up, k_mail));
    for (V3 const p : {V3{0, 9, 0}, V3{10, 9, 0}, V3{20, 9, 0}}) {
        mesh.vertices.push_back(mailVertex(p, up, k_mail));
    }
    mesh.indices = {0, 2, 1, 3, 5, 4, 6, 7, 8};
    ASSERT_GT(unit(faceNormal(mesh, 0))[1], 0.9);
    EntityMeshData mapped = mesh;
    planeMapSkin(mapped, k_joint, std::nullopt);
    expectDocumentedMap(mesh, mapped, std::nullopt);
    EXPECT_EQ(mapped.vertices.size(), mesh.vertices.size() + 3);
    for (std::size_t k = 3; k < 9; ++k) EXPECT_EQ(mapped.indices[k], mesh.indices[k]) << k;
}

TEST(PlaneMapSkinTest, AMeshWithoutMailIsUnchanged) {
    EntityMeshData mesh = boxMesh(50.0, 10.0);
    for (EntityVertex& v : mesh.vertices) v.tone = static_cast<std::uint32_t>(MeshTone::k_primary);
    EntityMeshData mapped = mesh;
    planeMapSkin(mapped, k_joint, bodyBox(50.0, 10.0, 1.0));
    ASSERT_EQ(mapped.vertices.size(), mesh.vertices.size());
    EXPECT_EQ(mapped.indices, mesh.indices);
    for (std::size_t v = 0; v < mesh.vertices.size(); ++v) {
        EXPECT_TRUE(sameVertex(mapped.vertices[v], mesh.vertices[v])) << v;
    }
}

TEST(PlaneMapSkinTest, TwoRunsAreIdentical) {
    EntityMeshData first = boxMesh(50.0, 10.0);
    EntityMeshData second = first;
    planeMapSkin(first, k_joint, bodyBox(50.0, 10.0, 1.0));
    planeMapSkin(second, k_joint, bodyBox(50.0, 10.0, 1.0));
    ASSERT_EQ(first.vertices.size(), second.vertices.size());
    EXPECT_EQ(first.indices, second.indices);
    for (std::size_t v = 0; v < first.vertices.size(); ++v) {
        EXPECT_TRUE(sameVertex(first.vertices[v], second.vertices[v])) << v;
    }
}

}  // namespace
}  // namespace unbound::render3d
