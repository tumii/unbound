/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The mid-detail mannequin meshes (mannequin_mesh.hpp) against their Doxygen. mannequinTone per
// kind; buildMannequinPartMesh for one part of each shape: closed, outward-wound, every vertex
// within one cell of the solid's surface with its normal outward, the documented tone,
// deterministic, a left part the mirror of its right twin; buildMannequinMeshes in part order. No
// vertex count and no cell size literal is pinned (the resolution is a tuning value); the cell is
// read from the header's own rule.
#include "src/unbound/render/mannequin_mesh.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/female_form.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/female_body.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound::render3d {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

FrameOffsetMm jointOf(suit::SuitType suit, BodyPart const& part) {
    return suitSkeleton(suit).joint[toUnderlying(bodyPartBones(part.kind, part.side).bone)];
}

// The cell of `part` by the rule of buildMannequinPartMesh's Doxygen (`mannequinCellMm`).
double cellOf(BodyPart const& part) { return mannequinCellMm(part); }

struct V {
    double r;
    double f;
    double u;
};

// A vertex's body-frame point: local (x, y, z) = (right, up, forward) from the bone's joint.
V bodyPointOf(EntityVertex const& v, FrameOffsetMm joint) {
    return {v.position[0] + mmOf(joint.right), v.position[2] + mmOf(joint.forward),
            v.position[1] + mmOf(joint.up)};
}

double outsideAt(BodyPart const& part, V p) { return bodyPartOutsideMm(part, p.r, p.f, p.u); }

// One drawn part of each shape of `suit`, with the suit's bone joint: the head (ellipsoid), the
// right hand (a small ellipsoid), the right knee (sphere), the right thigh (capsule), the chest
// (tapered rounded box) and the backpack (sharp box).
std::vector<BodyPart> oneOfEachShape(suit::SuitType suit) {
    std::span<BodyPart const> const body = suitBody(suit);
    std::vector<BodyPart> parts;
    for (BodyPart const& part : body) {
        bool const wanted =
            part.kind == BodyPartKind::k_head || part.kind == BodyPartKind::k_chest ||
            part.kind == BodyPartKind::k_backpack ||
            (part.side == BodySide::k_right &&
             (part.kind == BodyPartKind::k_hand || part.kind == BodyPartKind::k_knee_joint ||
              part.kind == BodyPartKind::k_thigh));
        if (wanted) parts.push_back(part);
    }
    return parts;
}

TEST(MannequinToneTest, EveryKindMapsAsDocumented) {
    for (std::size_t k = 0; k <= toUnderlying(BodyPartKind::k_foot); ++k) {
        auto const kind = static_cast<BodyPartKind>(k);
        MeshTone expected = MeshTone::k_primary;
        switch (kind) {
            case BodyPartKind::k_shoulder_joint:
            case BodyPartKind::k_elbow_joint:
            case BodyPartKind::k_hand:
            case BodyPartKind::k_hip_joint:
            case BodyPartKind::k_knee_joint:
            case BodyPartKind::k_ankle_joint:
                expected = MeshTone::k_secondary;
                break;
            case BodyPartKind::k_backpack:
                expected = MeshTone::k_undersuit;
                break;
            default:
                break;
        }
        EXPECT_EQ(mannequinTone(kind), expected) << k;
    }
}

using PosKey = std::tuple<float, float, float>;

PosKey keyOf(EntityVertex const& v) { return {v.position[0], v.position[1], v.position[2]}; }

// Every geometric edge (vertices identified by position) used by exactly two triangles.
void expectClosed(EntityMeshData const& m) {
    std::map<PosKey, std::size_t> ids;
    auto const id = [&](std::uint32_t i) {
        return ids.emplace(keyOf(m.vertices[i]), ids.size()).first->second;
    };
    std::map<std::pair<std::size_t, std::size_t>, int> edges;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        std::array<std::size_t, 3> const c = {id(m.indices[t]), id(m.indices[t + 1]),
                                              id(m.indices[t + 2])};
        for (int e = 0; e < 3; ++e) {
            std::size_t const a = c[e];
            std::size_t const b = c[(e + 1) % 3];
            if (a == b) continue;
            ++edges[{std::min(a, b), std::max(a, b)}];
        }
    }
    ASSERT_FALSE(edges.empty());
    int bad = 0;
    for (auto const& [edge, uses] : edges) {
        if (uses != 2) ++bad;
    }
    EXPECT_EQ(bad, 0) << "of " << edges.size() << " edges";
}

// Six times the signed volume of the triangle list (positive when wound counter-clockwise seen
// from outside).
double signedVolume6(EntityMeshData const& m) {
    double volume = 0.0;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        auto const& a = m.vertices[m.indices[t]].position;
        auto const& b = m.vertices[m.indices[t + 1]].position;
        auto const& c = m.vertices[m.indices[t + 2]].position;
        volume += (a[0] * ((b[1] * c[2]) - (b[2] * c[1]))) -
                  (a[1] * ((b[0] * c[2]) - (b[2] * c[0]))) +
                  (a[2] * ((b[0] * c[1]) - (b[1] * c[0])));
    }
    return volume;
}

TEST(BuildMannequinPartMeshTest, EachShapeGivesAClosedOutwardWoundNonEmptyMesh) {
    for (suit::SuitType const suit : k_suits) {
        for (BodyPart const& part : oneOfEachShape(suit)) {
            SCOPED_TRACE(::testing::Message()
                         << suit::name(suit) << " kind " << static_cast<int>(part.kind));
            EntityMeshData const m = buildMannequinPartMesh(part, jointOf(suit, part));
            ASSERT_FALSE(m.vertices.empty());
            ASSERT_FALSE(m.indices.empty());
            ASSERT_EQ(m.indices.size() % 3, 0u);
            for (std::uint32_t const i : m.indices) ASSERT_LT(i, m.vertices.size());
            expectClosed(m);
            EXPECT_GT(signedVolume6(m), 0.0);
        }
    }
    EXPECT_EQ(oneOfEachShape(suit::SuitType::k_light).size(), 6u);
}

TEST(BuildMannequinPartMeshTest, EveryVertexLiesWithinOneCellOfTheSolidsSurface) {
    for (suit::SuitType const suit : k_suits) {
        for (BodyPart const& part : oneOfEachShape(suit)) {
            SCOPED_TRACE(::testing::Message()
                         << suit::name(suit) << " kind " << static_cast<int>(part.kind));
            FrameOffsetMm const joint = jointOf(suit, part);
            double const cell = cellOf(part);
            EntityMeshData const m = buildMannequinPartMesh(part, joint);
            double worst = 0.0;
            for (EntityVertex const& v : m.vertices) {
                worst = std::max(worst, std::abs(outsideAt(part, bodyPointOf(v, joint))));
            }
            EXPECT_LE(worst, cell);
        }
    }
}

TEST(BuildMannequinPartMeshTest, EveryNormalIsUnitAndPointsOutOfTheSolid) {
    double const h = 0.05;
    for (suit::SuitType const suit : k_suits) {
        for (BodyPart const& part : oneOfEachShape(suit)) {
            SCOPED_TRACE(::testing::Message()
                         << suit::name(suit) << " kind " << static_cast<int>(part.kind));
            FrameOffsetMm const joint = jointOf(suit, part);
            EntityMeshData const m = buildMannequinPartMesh(part, joint);
            int inward = 0;
            for (EntityVertex const& v : m.vertices) {
                double const nx = v.normal[0];
                double const ny = v.normal[1];
                double const nz = v.normal[2];
                EXPECT_NEAR(std::sqrt((nx * nx) + (ny * ny) + (nz * nz)), 1.0, 1e-3);
                V const p = bodyPointOf(v, joint);
                double const gr =
                    outsideAt(part, {p.r + h, p.f, p.u}) - outsideAt(part, {p.r - h, p.f, p.u});
                double const gf =
                    outsideAt(part, {p.r, p.f + h, p.u}) - outsideAt(part, {p.r, p.f - h, p.u});
                double const gu =
                    outsideAt(part, {p.r, p.f, p.u + h}) - outsideAt(part, {p.r, p.f, p.u - h});
                if ((nx * gr) + (ny * gu) + (nz * gf) <= 0.0) ++inward;
            }
            EXPECT_EQ(inward, 0);
        }
    }
}

TEST(BuildMannequinPartMeshTest, EveryVertexHasTheKindsTone) {
    for (suit::SuitType const suit : k_suits) {
        for (BodyPart const& part : oneOfEachShape(suit)) {
            EntityMeshData const m = buildMannequinPartMesh(part, jointOf(suit, part));
            auto const tone = static_cast<std::uint32_t>(mannequinTone(part.kind));
            for (EntityVertex const& v : m.vertices) {
                ASSERT_EQ(v.tone, tone)
                    << suit::name(suit) << " kind " << static_cast<int>(part.kind);
            }
        }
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

TEST(BuildMannequinPartMeshTest, MovingTheBoneJointShiftsTheMeshByItsOffset) {
    BodyPart const part = oneOfEachShape(suit::SuitType::k_heavy).front();
    FrameOffsetMm const joint = jointOf(suit::SuitType::k_heavy, part);
    EntityMeshData const at_joint = buildMannequinPartMesh(part, joint);
    EntityMeshData const at_origin = buildMannequinPartMesh(part, FrameOffsetMm{});
    ASSERT_EQ(at_joint.vertices.size(), at_origin.vertices.size());
    for (std::size_t i = 0; i < at_joint.vertices.size(); ++i) {
        EXPECT_NEAR(at_joint.vertices[i].position[0] + mmOf(joint.right),
                    at_origin.vertices[i].position[0], 1e-3);
        EXPECT_NEAR(at_joint.vertices[i].position[1] + mmOf(joint.up),
                    at_origin.vertices[i].position[1], 1e-3);
        EXPECT_NEAR(at_joint.vertices[i].position[2] + mmOf(joint.forward),
                    at_origin.vertices[i].position[2], 1e-3);
    }
}

TEST(BuildMannequinMeshesTest, IsEveryDrawnPartsMeshInPartOrder) {
    for (suit::SuitType const suit : k_suits) {
        std::array<EntityMeshData, k_body_part_max> const meshes = buildMannequinMeshes(suit);
        std::span<BodyPart const> const body = suitBody(suit);
        ASSERT_EQ(body.size(), meshes.size());
        for (std::size_t i = 0; i < meshes.size(); ++i) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " part " << i);
            ASSERT_FALSE(meshes[i].vertices.empty());
            expectSameMesh(buildMannequinPartMesh(body[i], jointOf(suit, body[i])), meshes[i]);
        }
    }
}

// The vertices of a mesh bucketed on a grid of edge `cell` (local mm).
struct VertexGrid {
    double cell;
    std::map<std::tuple<long, long, long>, std::vector<std::array<float, 3>>> buckets;

    static long bucketOf(double x, double cell) { return std::lround(std::floor(x / cell)); }

    VertexGrid(EntityMeshData const& m, double edge) : cell(edge) {
        for (EntityVertex const& v : m.vertices) {
            buckets[{bucketOf(v.position[0], cell), bucketOf(v.position[1], cell),
                     bucketOf(v.position[2], cell)}]
                .push_back(v.position);
        }
    }

    /// The nearest vertex distance from `p` when it is within `cell`, else infinity.
    [[nodiscard]] double nearestWithinCell(std::array<float, 3> const& p) const {
        double best = std::numeric_limits<double>::infinity();
        long const bx = bucketOf(p[0], cell);
        long const by = bucketOf(p[1], cell);
        long const bz = bucketOf(p[2], cell);
        for (long dx = -1; dx <= 1; ++dx) {
            for (long dy = -1; dy <= 1; ++dy) {
                for (long dz = -1; dz <= 1; ++dz) {
                    auto const it = buckets.find({bx + dx, by + dy, bz + dz});
                    if (it == buckets.end()) continue;
                    for (std::array<float, 3> const& q : it->second) {
                        double const ex = q[0] - p[0];
                        double const ey = q[1] - p[1];
                        double const ez = q[2] - p[2];
                        best = std::min(best, std::sqrt((ex * ex) + (ey * ey) + (ez * ez)));
                    }
                }
            }
        }
        return best <= cell ? best : std::numeric_limits<double>::infinity();
    }
};

TEST(BuildMannequinMeshesTest, ALeftPartsMeshIsItsRightTwinsMirroredWithinOneCell) {
    for (suit::SuitType const suit : k_suits) {
        std::array<EntityMeshData, k_body_part_max> const meshes = buildMannequinMeshes(suit);
        std::span<BodyPart const> const body = suitBody(suit);
        for (std::size_t i = 0; i < k_body_side_part_count; ++i) {
            std::size_t const l = k_body_center_part_count + i;
            std::size_t const r = l + k_body_side_part_count;
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " side part " << i);
            ASSERT_EQ(body[l].kind, body[r].kind);
            double const cell = cellOf(body[r]);
            VertexGrid const right_grid(meshes[r], cell);
            VertexGrid const left_grid(meshes[l], cell);
            double worst = 0.0;
            for (EntityVertex const& v : meshes[l].vertices) {
                worst = std::max(worst, right_grid.nearestWithinCell(
                                            {-v.position[0], v.position[1], v.position[2]}));
            }
            for (EntityVertex const& v : meshes[r].vertices) {
                worst = std::max(worst, left_grid.nearestWithinCell(
                                            {-v.position[0], v.position[1], v.position[2]}));
            }
            EXPECT_LE(worst, cell);
        }
    }
}

/// \brief The mesh cell size the mannequin_mesh header documents for a part of `curvature`:
///   `curvature / k_mannequin_cells_per_curvature` clamped to the cell band.
double clampedCell(double curvature) {
    return std::clamp(curvature / k_mannequin_cells_per_curvature, k_mannequin_cell_min_mm,
                      k_mannequin_cell_max_mm);
}

BodyPart madePart(BodyPartShape shape) {
    BodyPart part{};
    part.kind = BodyPartKind::k_chest;
    part.side = BodySide::k_center;
    part.shape = shape;
    return part;
}

FrameOffsetMm halves(int r, int f, int u) {
    return {.right = r * mm, .forward = f * mm, .up = u * mm};
}

TEST(MannequinCellMmTest, ASphereAndACapsuleTakeTheirSmallestRadius) {
    for (int const radius : {5, 40, 70, 150, 400}) {
        BodyPart sphere = madePart(BodyPartShape::k_sphere);
        sphere.radius = radius * mm;
        EXPECT_DOUBLE_EQ(mannequinCellMm(sphere), clampedCell(radius)) << radius;
        BodyPart capsule = madePart(BodyPartShape::k_capsule);
        capsule.b = halves(0, 0, 300);
        capsule.radius = (radius + 20) * mm;
        capsule.end_radius = radius * mm;
        EXPECT_DOUBLE_EQ(mannequinCellMm(capsule), clampedCell(radius)) << radius;
        capsule.radius = radius * mm;
        capsule.end_radius = radius * mm;
        EXPECT_DOUBLE_EQ(mannequinCellMm(capsule), clampedCell(radius)) << radius;
    }
}

TEST(MannequinCellMmTest, AnEllipsoidTakesSmallestSquaredOverLargestSemiAxis) {
    for (FrameOffsetMm const h :
         {halves(30, 60, 90), halves(120, 100, 140), halves(20, 20, 20), halves(300, 250, 400)}) {
        BodyPart e = madePart(BodyPartShape::k_ellipsoid);
        e.half_extents = h;
        double const lo = std::min({mmOf(h.right), mmOf(h.forward), mmOf(h.up)});
        double const hi = std::max({mmOf(h.right), mmOf(h.forward), mmOf(h.up)});
        EXPECT_DOUBLE_EQ(mannequinCellMm(e), clampedCell(lo * lo / hi));
    }
}

TEST(MannequinCellMmTest, ARoundedBoxTakesItsRoundingWhateverItsTaper) {
    for (int const rounding : {3, 20, 40, 200}) {
        for (int const taper : {0, 30, 300}) {
            BodyPart b = madePart(BodyPartShape::k_box);
            b.half_extents = halves(250, 260, 270);
            b.taper_bottom_half_right = taper * mm;
            b.rounding = rounding * mm;
            EXPECT_DOUBLE_EQ(mannequinCellMm(b), clampedCell(rounding)) << rounding << " " << taper;
        }
    }
}

TEST(MannequinCellMmTest, ASharpBoxTakesItsSmallestHalfSizeTaperIncludedWhenPositive) {
    BodyPart b = madePart(BodyPartShape::k_box);
    b.half_extents = halves(150, 60, 90);
    EXPECT_DOUBLE_EQ(mannequinCellMm(b), clampedCell(60));
    b.taper_bottom_half_right = 30 * mm;
    EXPECT_DOUBLE_EQ(mannequinCellMm(b), clampedCell(30));
    b.taper_bottom_half_right = 200 * mm;
    EXPECT_DOUBLE_EQ(mannequinCellMm(b), clampedCell(60));
}

TEST(MannequinCellMmTest, ASharpBoxCountsAPositiveBottomHalfDepthARoundedOneDoesNot) {
    BodyPart b = madePart(BodyPartShape::k_box);
    b.half_extents = halves(150, 60, 90);
    b.taper_bottom_half_forward = 25 * mm;
    EXPECT_DOUBLE_EQ(mannequinCellMm(b), clampedCell(25));
    b.taper_bottom_half_forward = 200 * mm;
    EXPECT_DOUBLE_EQ(mannequinCellMm(b), clampedCell(60));
    b.taper_bottom_half_right = 30 * mm;
    b.taper_bottom_half_forward = 25 * mm;
    EXPECT_DOUBLE_EQ(mannequinCellMm(b), clampedCell(25));
    b.rounding = 12 * mm;
    EXPECT_DOUBLE_EQ(mannequinCellMm(b), clampedCell(12));
}

TEST(MannequinCellMmTest, IsClampedToTheNamedBounds) {
    BodyPart tiny = madePart(BodyPartShape::k_sphere);
    tiny.radius = 1 * mm;
    EXPECT_DOUBLE_EQ(mannequinCellMm(tiny), k_mannequin_cell_min_mm);
    BodyPart huge = madePart(BodyPartShape::k_sphere);
    huge.radius = 100000 * mm;
    EXPECT_DOUBLE_EQ(mannequinCellMm(huge), k_mannequin_cell_max_mm);
    for (suit::SuitType const suit : k_suits) {
        for (BodyPart const& part : suitBody(suit)) {
            double const cell = mannequinCellMm(part);
            EXPECT_GE(cell, k_mannequin_cell_min_mm);
            EXPECT_LE(cell, k_mannequin_cell_max_mm);
        }
    }
}

/// \brief A `k_backpack` part's cell is at least the larger of the plain rule's cell and
///   `k_mannequin_pack_cell_min_mm` (shown below on alone would mesh it finer (the same box as
///   another kind stays below the floor); every suit's pack keeps the floor.
TEST(MannequinCellMmTest, APacksCellIsAtLeastThePackFloorEvenWithASmallRounding) {
    for (int const rounding : {2, 5, 10, 20, 60}) {
        BodyPart chest = madePart(BodyPartShape::k_box);
        chest.half_extents = halves(150, 40, 250);
        chest.taper_bottom_half_right = 100 * mm;
        chest.rounding = rounding * mm;
        BodyPart pack = chest;
        pack.kind = BodyPartKind::k_backpack;
        EXPECT_DOUBLE_EQ(mannequinCellMm(pack),
                         std::max(mannequinCellMm(chest), k_mannequin_pack_cell_min_mm))
            << rounding;
        if (rounding <= 5) {
            EXPECT_LT(mannequinCellMm(chest), k_mannequin_pack_cell_min_mm) << rounding;
        }
    }
    for (suit::SuitType const suit : k_suits) {
        for (BodyPart const& part : suitBody(suit)) {
            if (part.kind != BodyPartKind::k_backpack) continue;
            EXPECT_GE(mannequinCellMm(part), k_mannequin_pack_cell_min_mm) << suit::name(suit);
        }
    }
}

TEST(BuildMannequinMeshesTest, EverySuitStaysWithinTheTriangleBudget) {
    for (suit::SuitType const suit : k_suits) {
        std::size_t triangles = 0;
        for (EntityMeshData const& m : buildMannequinMeshes(suit))
            triangles += m.indices.size() / 3;
        EXPECT_LE(triangles, k_mannequin_suit_triangle_max) << suit::name(suit);
        EXPECT_GT(triangles, 0u) << suit::name(suit);
    }
}

// --- buildMannequinMeshes(suit, gender) ---

using MannequinMeshes = std::array<EntityMeshData, k_body_part_max>;

// The female mannequin of each suit, built once (surface nets are slow).
MannequinMeshes const& femaleMeshes(suit::SuitType suit) {
    static std::array<MannequinMeshes, 3> const k_built = [] {
        std::array<MannequinMeshes, 3> built;
        for (std::size_t i = 0; i < k_suits.size(); ++i) {
            built[i] = buildMannequinMeshes(k_suits[i], Gender::k_female);
        }
        return built;
    }();
    return k_built[static_cast<std::size_t>(suit)];
}

MannequinMeshes const& maleMeshes(suit::SuitType suit) {
    static std::array<MannequinMeshes, 3> const k_built = [] {
        std::array<MannequinMeshes, 3> built;
        for (std::size_t i = 0; i < k_suits.size(); ++i)
            built[i] = buildMannequinMeshes(k_suits[i]);
        return built;
    }();
    return k_built[static_cast<std::size_t>(suit)];
}

std::size_t indexOfKind(std::span<BodyPart const> body, BodyPartKind kind, BodySide side) {
    for (std::size_t i = 0; i < body.size(); ++i) {
        if (body[i].kind == kind && body[i].side == side) return i;
    }
    return body.size();
}

// `smin` as render/female_form.hpp states it.
double smin(double f, double g, double k) {
    double const h = std::max(k - std::abs(f - g), 0.0);
    return std::min(f, g) - (h * h / (4.0 * k));
}

// An egg grown by `g`: every semi-axis and `radius_down` plus `g`.
EggForm grown(EggForm e, double g) {
    for (double& r : e.radii) r += g;
    e.radius_down += g;
    return e;
}

// One cheek's egg value with `x` in place of `|right|` (eggFormOutsideMm's rule).
double cheekOutsideMm(EggForm const& e, double x, double forward, double up) {
    double const qx = (x - e.center[0]) / e.radii[0];
    double const qy = (forward - e.center[1]) / e.radii[1];
    double const qz = (up - e.center[2]) / (up >= e.center[2] ? e.radii[2] : e.radius_down);
    double const m = std::min({e.radii[0], e.radii[1], e.radii[2], e.radius_down});
    return (std::sqrt((qx * qx) + (qy * qy) + (qz * qz)) - 1.0) * m;
}

double drawnGrowthMm(suit::SuitType suit) {
    return mmOf(
        drawnInflation(BodyPartKind::k_chest, genderProportions(suit, Gender::k_female).inflation));
}

// The documented solid of the female chest at body point `p`.
double femaleChestOutsideMm(suit::SuitType suit, BodyPart const& chest, V p) {
    EggForm const bust = grown(bustForm(suit), drawnGrowthMm(suit));
    return smin(outsideAt(chest, p), eggFormOutsideMm(bust, p.r, p.f, p.u), bustBlendMm(suit));
}

// The documented solid of the female pelvis at body point `p`.
double femalePelvisOutsideMm(suit::SuitType suit, BodyPart const& pelvis, V p) {
    double const g = drawnGrowthMm(suit);
    EggForm glute = grown(femaleGluteForm(suit), g);
    glute.center[1] += g;
    EggForm const flare = grown(hipFlareForm(suit), g);
    double const cheeks = smin(cheekOutsideMm(glute, p.r, p.f, p.u),
                               cheekOutsideMm(glute, -p.r, p.f, p.u), k_glute_midline_blend_mm);
    double const seat = smin(cheeks, eggFormOutsideMm(flare, p.r, p.f, p.u), k_flare_blend_mm);
    return smin(outsideAt(pelvis, p), seat, k_female_seat_blend_mm);
}

// The documented solid of the female part `part` (index `i`) at body point `p`.
double femaleSolidAt(suit::SuitType suit, BodyPart const& part, V p) {
    if (part.kind == BodyPartKind::k_chest) return femaleChestOutsideMm(suit, part, p);
    if (part.kind == BodyPartKind::k_pelvis) return femalePelvisOutsideMm(suit, part, p);
    return outsideAt(part, p);
}

TEST(BuildMannequinMeshesGenderTest, TheMaleBodyIsTheOneArgumentMannequin) {
    for (suit::SuitType const suit : k_suits) {
        MannequinMeshes const male = buildMannequinMeshes(suit, Gender::k_male);
        MannequinMeshes const& plain = maleMeshes(suit);
        for (std::size_t i = 0; i < male.size(); ++i) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " part " << i);
            expectSameMesh(plain[i], male[i]);
        }
    }
}

TEST(BuildMannequinMeshesGenderTest, EveryFemaleMeshIsClosedOutwardWoundAndNonEmpty) {
    for (suit::SuitType const suit : k_suits) {
        MannequinMeshes const& meshes = femaleMeshes(suit);
        ASSERT_EQ(meshes.size(), genderBody(suit, Gender::k_female).size());
        for (std::size_t i = 0; i < meshes.size(); ++i) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " part " << i);
            EntityMeshData const& m = meshes[i];
            ASSERT_FALSE(m.vertices.empty());
            ASSERT_FALSE(m.indices.empty());
            ASSERT_EQ(m.indices.size() % 3, 0u);
            for (std::uint32_t const v : m.indices) ASSERT_LT(v, m.vertices.size());
            expectClosed(m);
            EXPECT_GT(signedVolume6(m), 0.0);
        }
    }
}

TEST(BuildMannequinMeshesGenderTest, TheFemaleMannequinIsDeterministic) {
    for (suit::SuitType const suit : k_suits) {
        MannequinMeshes const again = buildMannequinMeshes(suit, Gender::k_female);
        for (std::size_t i = 0; i < again.size(); ++i) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " part " << i);
            expectSameMesh(femaleMeshes(suit)[i], again[i]);
        }
    }
}

TEST(BuildMannequinMeshesGenderTest, EveryFemaleVertexHasItsKindsTone) {
    for (suit::SuitType const suit : k_suits) {
        std::span<BodyPart const> const body = genderBody(suit, Gender::k_female);
        MannequinMeshes const& meshes = femaleMeshes(suit);
        for (std::size_t i = 0; i < meshes.size(); ++i) {
            auto const tone = static_cast<std::uint32_t>(mannequinTone(body[i].kind));
            for (EntityVertex const& v : meshes[i].vertices) {
                ASSERT_EQ(v.tone, tone) << suit::name(suit) << " part " << i;
            }
        }
    }
}

TEST(BuildMannequinMeshesGenderTest, EveryFemaleVertexLiesWithinOneCellOfItsDocumentedSolid) {
    for (suit::SuitType const suit : k_suits) {
        std::span<BodyPart const> const body = genderBody(suit, Gender::k_female);
        MannequinMeshes const& meshes = femaleMeshes(suit);
        for (std::size_t i = 0; i < meshes.size(); ++i) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " part " << i);
            FrameOffsetMm const joint = jointOf(suit, body[i]);
            double worst = 0.0;
            for (EntityVertex const& v : meshes[i].vertices) {
                worst =
                    std::max(worst, std::abs(femaleSolidAt(suit, body[i], bodyPointOf(v, joint))));
            }
            EXPECT_LE(worst, cellOf(body[i]));
        }
    }
}

// The extreme body-frame `forward` of the vertices of `meshes[i]` (largest when `front`).
double extremeForward(MannequinMeshes const& meshes, std::span<BodyPart const> body,
                      suit::SuitType suit, std::size_t i, bool front) {
    double best =
        front ? -std::numeric_limits<double>::infinity() : std::numeric_limits<double>::infinity();
    FrameOffsetMm const joint = jointOf(suit, body[i]);
    for (EntityVertex const& v : meshes[i].vertices) {
        double const f = bodyPointOf(v, joint).f;
        best = front ? std::max(best, f) : std::min(best, f);
    }
    return best;
}

TEST(BuildMannequinMeshesGenderTest, TheBustStandsInFrontOfTheMaleChest) {
    for (suit::SuitType const suit : k_suits) {
        std::span<BodyPart const> const female = genderBody(suit, Gender::k_female);
        std::size_t const chest = indexOfKind(female, BodyPartKind::k_chest, BodySide::k_center);
        ASSERT_LT(chest, female.size());
        EXPECT_GT(extremeForward(femaleMeshes(suit), female, suit, chest, true),
                  extremeForward(maleMeshes(suit), suitBody(suit), suit, chest, true))
            << suit::name(suit);
    }
}

TEST(BuildMannequinMeshesGenderTest, TheGlutesStandBehindTheMalePelvis) {
    for (suit::SuitType const suit : k_suits) {
        std::span<BodyPart const> const female = genderBody(suit, Gender::k_female);
        std::size_t const pelvis = indexOfKind(female, BodyPartKind::k_pelvis, BodySide::k_center);
        ASSERT_LT(pelvis, female.size());
        EXPECT_LT(extremeForward(femaleMeshes(suit), female, suit, pelvis, false),
                  extremeForward(maleMeshes(suit), suitBody(suit), suit, pelvis, false))
            << suit::name(suit);
    }
}

TEST(BuildMannequinMeshesGenderTest, NoFemalePelvisVertexLiesBehindThePacksRearFace) {
    for (suit::SuitType const suit : k_suits) {
        std::span<BodyPart const> const female = genderBody(suit, Gender::k_female);
        std::span<BodyPart const> const core = genderCoreBody(suit, Gender::k_female);
        std::size_t const pelvis = indexOfKind(female, BodyPartKind::k_pelvis, BodySide::k_center);
        std::size_t const pack = indexOfKind(core, BodyPartKind::k_backpack, BodySide::k_center);
        ASSERT_LT(pelvis, female.size());
        ASSERT_LT(pack, core.size());
        double const rear_face = mmOf(core[pack].a.forward) - mmOf(core[pack].half_extents.forward);
        EXPECT_GE(extremeForward(femaleMeshes(suit), female, suit, pelvis, false),
                  rear_face - cellOf(female[pelvis]))
            << suit::name(suit);
    }
}

// The largest distance of a mesh vertex (body frame) from the segment `a`-`b` of `part`.
double radialExtentMm(EntityMeshData const& m, BodyPart const& part, FrameOffsetMm joint) {
    V const a{mmOf(part.a.right), mmOf(part.a.forward), mmOf(part.a.up)};
    V const b{mmOf(part.b.right), mmOf(part.b.forward), mmOf(part.b.up)};
    V const ab{b.r - a.r, b.f - a.f, b.u - a.u};
    double const ab2 = (ab.r * ab.r) + (ab.f * ab.f) + (ab.u * ab.u);
    double worst = 0.0;
    for (EntityVertex const& v : m.vertices) {
        V const p = bodyPointOf(v, joint);
        V const ap{p.r - a.r, p.f - a.f, p.u - a.u};
        double const t =
            ab2 > 0.0 ? std::clamp(((ap.r * ab.r) + (ap.f * ab.f) + (ap.u * ab.u)) / ab2, 0.0, 1.0)
                      : 0.0;
        V const d{ap.r - (t * ab.r), ap.f - (t * ab.f), ap.u - (t * ab.u)};
        worst = std::max(worst, std::sqrt((d.r * d.r) + (d.f * d.f) + (d.u * d.u)));
    }
    return worst;
}

TEST(BuildMannequinMeshesGenderTest, TheFemaleArmsAndShinsAreThinner) {
    for (suit::SuitType const suit : k_suits) {
        std::span<BodyPart const> const female = genderBody(suit, Gender::k_female);
        std::span<BodyPart const> const male = suitBody(suit);
        for (BodyPartKind const kind :
             {BodyPartKind::k_upper_arm, BodyPartKind::k_forearm, BodyPartKind::k_shin}) {
            for (BodySide const side : {BodySide::k_left, BodySide::k_right}) {
                std::size_t const i = indexOfKind(female, kind, side);
                ASSERT_LT(i, female.size());
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " part " << i);
                EXPECT_LT(
                    radialExtentMm(femaleMeshes(suit)[i], female[i], jointOf(suit, female[i])),
                    radialExtentMm(maleMeshes(suit)[i], male[i], jointOf(suit, male[i])));
            }
        }
    }
}

TEST(BuildMannequinMeshesGenderTest, ThePartsTheFemaleBodySharesGiveTheMaleMeshes) {
    for (suit::SuitType const suit : k_suits) {
        std::span<BodyPart const> const female = genderBody(suit, Gender::k_female);
        for (std::size_t i = 0; i < female.size(); ++i) {
            BodyPartKind const kind = female[i].kind;
            if (kind != BodyPartKind::k_head && kind != BodyPartKind::k_jaw &&
                kind != BodyPartKind::k_backpack && kind != BodyPartKind::k_hand &&
                kind != BodyPartKind::k_foot) {
                continue;
            }
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " part " << i);
            expectSameMesh(maleMeshes(suit)[i], femaleMeshes(suit)[i]);
        }
    }
}

TEST(BuildMannequinMeshesGenderTest, EverySuitsFemaleMannequinStaysWithinItsTriangleBudget) {
    for (suit::SuitType const suit : k_suits) {
        std::size_t triangles = 0;
        for (EntityMeshData const& m : femaleMeshes(suit)) triangles += m.indices.size() / 3;
        EXPECT_LE(triangles, k_female_mannequin_suit_triangle_max) << suit::name(suit);
        EXPECT_GT(triangles, 0u) << suit::name(suit);
    }
}

}  // namespace
}  // namespace unbound::render3d
