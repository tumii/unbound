/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The baked maps/ubd_tutorial.map.ubd's bounded tunnel roof, as relations: layer 1 alone is bounded
// and the roof rectangle is its only footprint; columns inside the footprint carry the slab between
// layers 1 and 2 over a void, columns outside it are the ground alone; the roof's wall is drawn on
// its south border over the tunnel's mouth and not on its west and east borders, where the three
// layers meet. Heights are compared with the map's own layers, never as literals.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/render/structure_mesh.hpp"
#include "src/unbound/render/styled_region_wall_mesh.hpp"
#include "src/unbound/world/layer_pair.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

constexpr double k_quantum_mm = 3.0;

GameMap const& tutorialMap() {
    static GameMap const k_map = loadMap("maps/ubd_tutorial.map.ubd");
    return k_map;
}

double layerMm(std::size_t layer, double x_m, double y_m) {
    return layerSurfaceAt(tutorialMap(), layer, x_m * 1000.0 * mm, y_m * 1000.0 * mm)
        .height_mm.numerical_value_in(mm);
}

std::vector<SolidInterval> column(double x_m, double y_m) {
    return solidIntervals(tutorialMap(), x_m * 1000.0 * mm, y_m * 1000.0 * mm);
}

double heightOf(std::optional<IntervalBound> const& b) {
    return b->height_mm.numerical_value_in(mm);
}

/// \brief The roof: the map's only bounded-pair footprint region. \pre It exists.
Region const& roof() {
    return *std::find_if(tutorialMap().regions.begin(), tutorialMap().regions.end(),
                         [](Region const& r) { return isBoundedPairFootprint(tutorialMap(), r); });
}

struct Box {
    double min_x = 0.0, max_x = 0.0, min_y = 0.0, max_y = 0.0;  // mm
};

Box roofBox() {
    Box b{1e18, -1e18, 1e18, -1e18};
    for (BoundaryLoopVertex const& v : regionBoundaryLoop(tutorialMap(), roof(), 300.0)) {
        double const x = v.x_mm.numerical_value_in(mm);
        double const y = v.y_mm.numerical_value_in(mm);
        b = {std::min(b.min_x, x), std::max(b.max_x, x), std::min(b.min_y, y),
             std::max(b.max_y, y)};
    }
    return b;
}

/// \brief The tunnel as the baked map holds it, metres: its centre line midway between the inner
///   faces of its two side walls, its cavity reaching one map cell past each inner face, and the
///   map's cell size.
struct Tunnel {
    double x = 0.0;
    double cavity_half_w = 0.0;
    double cell = 0.0;
};

/// \brief The tunnel's side walls are the two upright boxes whose south face lies on the roof's
///   south border and whose north face lies north of the roof. \pre They exist.
Tunnel const& tunnel() {
    static Tunnel const k_tunnel = [] {
        GameMap const& map = tutorialMap();
        Box const b = roofBox();
        std::vector<StructurePrimitive const*> walls;
        for (StructurePrimitive const& s : map.structures) {
            bool const upright_box = s.kind == StructureKind::k_box && s.yaw_rad == 0.0 &&
                                     s.pitch_rad == 0.0 && s.roll_rad == 0.0;
            if (upright_box && std::abs(s.center_y_mm - s.half_y_mm - b.min_y) <= 1.0 &&
                s.center_y_mm + s.half_y_mm > b.max_y) {
                walls.push_back(&s);
            }
        }
        EXPECT_EQ(walls.size(), 2U);
        if (walls.size() != 2) return Tunnel{};
        if (walls[0]->center_x_mm > walls[1]->center_x_mm) std::swap(walls[0], walls[1]);
        double const inner_west = walls[0]->center_x_mm + walls[0]->half_x_mm;
        double const inner_east = walls[1]->center_x_mm - walls[1]->half_x_mm;
        return Tunnel{(inner_west + inner_east) / 2000.0,
                      (inner_east - inner_west) / 2000.0 + map.cell_size_m, map.cell_size_m};
    }();
    return k_tunnel;
}

/// \brief Expects the column at (x, y) to be the ground alone: one interval topping at layer 0.
void expectGroundAlone(double x_m, double y_m) {
    std::vector<SolidInterval> const c = column(x_m, y_m);
    ASSERT_EQ(c.size(), 1U) << x_m << "," << y_m;
    EXPECT_FALSE(c[0].lower.has_value());
    ASSERT_TRUE(c[0].upper.has_value());
    EXPECT_NEAR(heightOf(c[0].upper), layerMm(0, x_m, y_m), 1e-6) << x_m << "," << y_m;
}

/// \brief Expects the column at (x, y) to be ground at layer 0, a void, and the slab from layer 1
///   to layer 2.
void expectTunnelUnderTheSlab(double x_m, double y_m) {
    std::vector<SolidInterval> const c = column(x_m, y_m);
    ASSERT_EQ(c.size(), 2U) << x_m << "," << y_m;
    EXPECT_NEAR(heightOf(c[0].upper), layerMm(0, x_m, y_m), 1e-6);
    ASSERT_TRUE(c[1].lower.has_value());
    ASSERT_TRUE(c[1].upper.has_value());
    EXPECT_NEAR(heightOf(c[1].lower), layerMm(1, x_m, y_m), 1e-6);
    EXPECT_NEAR(heightOf(c[1].upper), layerMm(2, x_m, y_m), 1e-6);
    EXPECT_LT(heightOf(c[0].upper), heightOf(c[1].lower)) << "a void between floor and ceiling";
}

TEST(TutorialTunnelRoof, LayerOneAloneIsBoundedAndTheRoofIsTheOnlySolidLayerGapRegionOnIt) {
    GameMap const& map = tutorialMap();
    ASSERT_EQ(map.layers.size(), 3U);
    EXPECT_FALSE(map.layers[0].pair_bounded);
    EXPECT_TRUE(map.layers[1].pair_bounded);
    EXPECT_FALSE(map.layers[2].pair_bounded);
    int footprints = 0;
    for (Region const& r : map.regions) {
        bool const solid_gap =
            r.sign == RegionSign::k_solid && r.extent == RegionExtent::k_layer_gap;
        if (solid_gap) {
            ++footprints;
            EXPECT_EQ(r.base_layer, 1U);
        }
        EXPECT_EQ(isBoundedPairFootprint(map, r), solid_gap);
    }
    EXPECT_EQ(footprints, 1);
}

TEST(TutorialTunnelRoof, TheTunnelInteriorIsAVoidUnderTheSlab) {
    for (double y : {0.0, 95.0, 150.0}) {
        for (double dx : {-4.0, 0.0, 4.0}) expectTunnelUnderTheSlab(tunnel().x + dx, y);
    }
}

TEST(TutorialTunnelRoof, TheSouthMouthCellIsAVoidUnderTheSlab) {
    expectTunnelUnderTheSlab(tunnel().x, roofBox().min_y / 1000.0 + tunnel().cell / 2.0);
}

TEST(TutorialTunnelRoof, TheCellUnderTheSillIsTheGroundAloneOpenAbove) {
    expectGroundAlone(tunnel().x, roofBox().min_y / 1000.0 - tunnel().cell / 2.0);
}

// North of the roof the pair is gone: the floor is layer 0 and any solid above it is the crater
// wall's, starting no lower than the tunnel's ceiling.
TEST(TutorialTunnelRoof, TheLastCellPastTheRoofHasNoSlabOnlyTheFloorAndWhatLiesAboveTheCeiling) {
    double const y = roofBox().max_y / 1000.0 + tunnel().cell / 2.0;
    double const ceiling = layerMm(1, tunnel().x, roofBox().max_y / 1000.0 - tunnel().cell / 2.0);
    std::vector<SolidInterval> const c = column(tunnel().x, y);
    ASSERT_FALSE(c.empty());
    EXPECT_NEAR(heightOf(c[0].upper), layerMm(0, tunnel().x, y), 1e-6);
    for (std::size_t k = 1; k < c.size(); ++k) {
        ASSERT_TRUE(c[k].lower.has_value());
        EXPECT_GE(heightOf(c[k].lower), ceiling - k_quantum_mm) << k;
    }
}

TEST(TutorialTunnelRoof, ColumnsOneCellOutsideEachBorderAreTheGroundAlone) {
    Box const b = roofBox();
    double const mid_y = (b.min_y + b.max_y) / 2000.0;
    expectGroundAlone(b.min_x / 1000.0 - tunnel().cell, mid_y);
    expectGroundAlone(b.max_x / 1000.0 + tunnel().cell, mid_y);
    expectGroundAlone(tunnel().x, b.min_y / 1000.0 - tunnel().cell);
    // North of the roof only the pair is absent: layers 1 and 2 add no slab there.
    double const north = b.max_y / 1000.0 + tunnel().cell;
    for (SolidInterval const& iv : column(tunnel().x, north)) {
        if (iv.lower) EXPECT_GT(std::abs(heightOf(iv.lower) - layerMm(1, tunnel().x, north)), 1.0);
    }
}

TEST(TutorialTunnelRoof, AFarColumnIsTheGroundAlone) {
    expectGroundAlone(-190.0, 0.0);
    expectGroundAlone(100.0, -100.0);
}

TEST(TutorialTunnelRoof, TheRoofCoversTheCavity) {
    Box const b = roofBox();
    EXPECT_LT(b.min_x, (tunnel().x - tunnel().cavity_half_w) * 1000.0);
    EXPECT_GT(b.max_x, (tunnel().x + tunnel().cavity_half_w) * 1000.0);
}

/// \brief The baked normal of `layer` at the lattice vertex nearest (x, y) in mm.
std::array<double, 3> bakedNormal(std::size_t layer, double x_mm, double y_mm) {
    GameMap const& map = tutorialMap();
    MapLayer const& l = map.layers[layer];
    double const cell = map.cell_size_m * 1000.0;
    auto const ix = static_cast<std::size_t>(std::lround((x_mm + map.width_m * 500.0) / cell));
    auto const iy = static_cast<std::size_t>(std::lround((y_mm + map.depth_m * 500.0) / cell));
    std::size_t const i = (iy * l.grid_width + ix) * 3;
    return {l.normals_xyz_m[i], l.normals_xyz_m[i + 1], l.normals_xyz_m[i + 2]};
}

// Normals are taken one-sided across the footprint's border (bakeMap's "Normals"), so the ground
// beside the roof shades like the hill above it: no band along the long borders.
TEST(TutorialTunnelRoof, LayerZeroAndLayerTwoNormalsAgreeAlongBothLongBorders) {
    Box const b = roofBox();
    double const cell = tutorialMap().cell_size_m * 1000.0;
    int checked = 0;
    for (double const x : {b.min_x, b.max_x}) {
        // The corners lie on the short borders too, where along y layer 2 reads the slope inside
        // and layer 0 the ground outside, so they are not compared.
        for (double y = b.min_y + cell; y <= b.max_y - cell + 1.0; y += cell) {
            std::array<double, 3> const n0 = bakedNormal(0, x, y);
            std::array<double, 3> const n2 = bakedNormal(2, x, y);
            double const dot = n0[0] * n2[0] + n0[1] * n2[1] + n0[2] * n2[2];
            double const len = std::sqrt((n0[0] * n0[0] + n0[1] * n0[1] + n0[2] * n0[2]) *
                                         (n2[0] * n2[0] + n2[1] * n2[1] + n2[2] * n2[2]));
            double const deg =
                std::acos(std::clamp(dot / len, -1.0, 1.0)) * 180.0 / 3.14159265358979;
            EXPECT_LE(deg, 10.0) << x << "," << y;
            ++checked;
        }
    }
    EXPECT_GT(checked, 100);
}

// -- Seam ----------------------------------------------------------------------------------------

/// \brief The roof's triangles in buildStyledRegionWallMesh: its batch, one per styled region in
///   map order.
std::vector<std::array<std::array<float, 3>, 3>> roofWallTriangles() {
    GameMap const& map = tutorialMap();
    std::size_t batch = 0;
    std::size_t styled = 0;
    for (Region const& r : map.regions) {
        if (!r.style) continue;
        if (&r == &roof()) batch = styled;
        ++styled;
    }
    render3d::StructureMesh const mesh = render3d::buildStyledRegionWallMesh(map);
    EXPECT_EQ(mesh.batches.size(), styled);
    std::vector<std::array<std::array<float, 3>, 3>> out;
    if (batch >= mesh.batches.size()) return out;
    render3d::StructureBatch const& b = mesh.batches[batch];
    for (std::uint32_t i = b.first_index; i + 2 < b.first_index + b.index_count; i += 3) {
        out.push_back({mesh.vertices[mesh.indices[i]].position,
                       mesh.vertices[mesh.indices[i + 1]].position,
                       mesh.vertices[mesh.indices[i + 2]].position});
    }
    return out;
}

bool allOn(std::array<std::array<float, 3>, 3> const& t, int axis, double value) {
    return std::all_of(t.begin(), t.end(),
                       [&](auto const& p) { return std::abs(p[axis] - value) <= 1.0; });
}

TEST(TutorialTunnelRoof, NoWallOnTheWestAndEastBorders) {
    ASSERT_TRUE(roof().style.has_value());
    Box const b = roofBox();
    auto const tris = roofWallTriangles();
    for (auto const& t : tris) {
        EXPECT_FALSE(allOn(t, 0, b.min_x)) << "west " << t[0][1];
        EXPECT_FALSE(allOn(t, 0, b.max_x)) << "east " << t[0][1];
    }
}

TEST(TutorialTunnelRoof, TheSouthWallSpansFromTheCeilingToTheRoofsLipOverTheCavitysWidth) {
    Box const b = roofBox();
    double min_x = 1e18;
    double max_x = -1e18;
    double low_at_centre = 1e18;
    double high_at_centre = -1e18;
    for (auto const& t : roofWallTriangles()) {
        if (!allOn(t, 1, b.min_y)) continue;
        for (auto const& p : t) {
            double const x = p[0];
            double const z = p[2];
            min_x = std::min(min_x, x);
            max_x = std::max(max_x, x);
            double const ceiling = layerMm(1, x / 1000.0, b.min_y / 1000.0);
            double const lip = layerMm(2, x / 1000.0, b.min_y / 1000.0);
            EXPECT_TRUE(std::abs(z - ceiling) <= 1.0 || std::abs(z - lip) <= 1.0) << x << "," << z;
            if (std::abs(x - tunnel().x * 1000.0) <= 1.0) {
                low_at_centre = std::min(low_at_centre, z);
                high_at_centre = std::max(high_at_centre, z);
            }
        }
    }
    EXPECT_LE(min_x, (tunnel().x - tunnel().cavity_half_w) * 1000.0);
    EXPECT_GE(max_x, (tunnel().x + tunnel().cavity_half_w) * 1000.0);
    double const ceiling = layerMm(1, tunnel().x, b.min_y / 1000.0);
    double const lip = layerMm(2, tunnel().x, b.min_y / 1000.0);
    EXPECT_LT(ceiling, lip);
    EXPECT_NEAR(low_at_centre, ceiling, 1.0);
    EXPECT_NEAR(high_at_centre, lip, 1.0);
}

}  // namespace
}  // namespace unbound
