/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The winding the region wall cull rests on, checked against the solid query: every triangle with
// area winds counter-clockwise seen from its stored normal, and that side is open to air while the
// other is rock (or both are rock, a buried triangle), for both region wall builders.

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/render/region_wall_mesh.hpp"
#include "src/unbound/render/structure_mesh.hpp"
#include "src/unbound/render/styled_region_wall_mesh.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"
#include "unbound/structure/structure_style.hpp"

namespace unbound::render3d {
namespace {

// Well above the 300 mm tessellation's chord error on the radii used here (under 10 mm); every
// fixture wall is thicker and taller than twice this.
constexpr double k_step_mm = 50.0;

constexpr std::uint32_t k_n = 17;
constexpr double k_cell = 1000.0;  // a 16 m square map centred on the origin

GameMap flatLayers(std::vector<double> const& heights_mm) {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    for (double const h : heights_mm) {
        map.layers.push_back(
            map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [h](double, double) { return h; }));
    }
    return map;
}

enum class Shape { k_circle, k_wall, k_polygon };

// A convex pentagon around the origin, counter-clockwise unless `clockwise`.
void setPentagon(GameMap* map, Region* r, bool clockwise) {
    std::vector<RegionPoint> pts = {{.x_mm = -2500.0, .y_mm = -2500.0},
                                    {.x_mm = 2500.0, .y_mm = -2500.0},
                                    {.x_mm = 3500.0, .y_mm = 500.0},
                                    {.x_mm = 500.0, .y_mm = 3500.0},
                                    {.x_mm = -3500.0, .y_mm = 1500.0}};
    if (clockwise) pts = {pts[0], pts[4], pts[3], pts[2], pts[1]};
    r->shape = RegionShape::k_polygon;
    r->first_point = static_cast<std::uint32_t>(map->region_points.size());
    r->point_count = static_cast<std::uint32_t>(pts.size());
    for (RegionPoint const& p : pts) map->region_points.push_back(p);
}

void setShape(GameMap* map, Region* r, Shape shape) {
    switch (shape) {
        case Shape::k_circle:
            r->shape = RegionShape::k_circle;
            r->radius_mm = 2500.0;
            break;
        case Shape::k_wall:
            r->shape = RegionShape::k_wall;
            r->ax_mm = -4000.0;
            r->ay_mm = -1000.0;
            r->bx_mm = 4000.0;
            r->by_mm = 1000.0;
            r->half_width_mm = 800.0;
            break;
        case Shape::k_polygon:
            setPentagon(map, r, false);
            break;
    }
}

std::string shapeName(Shape s) {
    switch (s) {
        case Shape::k_circle:
            return "circle";
        case Shape::k_wall:
            return "wall";
        case Shape::k_polygon:
            return "polygon";
    }
    return "?";
}

StructureStyle someStyle() {
    StructureStyle s;
    s.fill_color = LayerRgba{0.3f, 0.3f, 0.3f, 1.0f};
    return s;
}

// A floor at 0, a 1 m slab [3000, 4000] above it, and a k_void shaft of `shape` through the slab.
GameMap shaftThroughSlab(Shape shape) {
    GameMap map = flatLayers({0.0, 3000.0, 4000.0});
    Region r;
    r.sign = RegionSign::k_void;
    r.extent = RegionExtent::k_layer_gap;
    r.base_layer = 1;
    setShape(&map, &r, shape);
    map.regions.push_back(r);
    buildRegionIndex(&map);
    return map;
}

// A 5 m cavern (floor 0, ceiling 5000) holding one k_solid region of `shape` and `extent`:
// k_layer_gap fills floor to ceiling, k_z_span floats over [1000, 3500], k_layer_offset rises
// from the floor to 2500.
GameMap solidInCavern(Shape shape, RegionExtent extent) {
    GameMap map = flatLayers({0.0, 5000.0});
    Region r;
    r.sign = RegionSign::k_solid;
    r.extent = extent;
    r.base_layer = 0;
    r.z_min_mm = extent == RegionExtent::k_z_span ? 1000.0 : 0.0;
    r.z_max_mm = extent == RegionExtent::k_z_span ? 3500.0 : 2500.0;
    setShape(&map, &r, shape);
    map.regions.push_back(r);
    buildRegionIndex(&map);
    return map;
}

// A floor at 0 and a bounded pair (ceiling 3000, ground 4000) whose slab exists inside two
// overlapping circular footprints.
GameMap boundedPairTwoFootprints() {
    GameMap map = flatLayers({0.0, 3000.0, 4000.0});
    map.layers[1].pair_bounded = true;
    Region a;
    a.shape = RegionShape::k_circle;
    a.sign = RegionSign::k_solid;
    a.extent = RegionExtent::k_layer_gap;
    a.base_layer = 1;
    a.center_x_mm = -1500.0;
    a.radius_mm = 2500.0;
    Region b = a;
    b.center_x_mm = 1500.0;
    map.regions = {a, b};
    buildRegionIndex(&map);
    return map;
}

GameMap styled(GameMap map) {
    for (Region& r : map.regions) r.style = someStyle();
    return map;
}

bool solidAt(GameMap const& map, std::array<double, 3> const& p) {
    return pointInSolidColumn(map, milliMetersF64(p[0]), milliMetersF64(p[1]),
                              milliMetersF64(p[2]));
}

struct WindingCounts {
    std::size_t exposed = 0;  // open in front, solid behind
    std::size_t buried = 0;   // solid on both sides
    std::size_t up_caps = 0;
    std::size_t down_caps = 0;
    std::size_t walls = 0;
};

// Checks every triangle with area: its winding agrees with each vertex's stored normal, and a
// point k_step_mm along that normal from the centre is open while the point behind is solid
// (buried triangles, solid both sides, are counted, not failed).
template <typename Vertex>
WindingCounts expectWindingFacesAir(GameMap const& map, std::vector<Vertex> const& vertices,
                                    std::vector<std::uint32_t> const& indices) {
    WindingCounts counts;
    for (std::size_t t = 0; t + 2 < indices.size(); t += 3) {
        Vertex const* v[3] = {&vertices[indices[t]], &vertices[indices[t + 1]],
                              &vertices[indices[t + 2]]};
        std::array<double, 3> e1{}, e2{}, centre{};
        for (std::size_t c = 0; c < 3; ++c) {
            e1[c] = double{v[1]->position[c]} - double{v[0]->position[c]};
            e2[c] = double{v[2]->position[c]} - double{v[0]->position[c]};
            centre[c] = (double{v[0]->position[c]} + double{v[1]->position[c]} +
                         double{v[2]->position[c]}) /
                        3.0;
        }
        std::array<double, 3> const face{e1[1] * e2[2] - e1[2] * e2[1],
                                         e1[2] * e2[0] - e1[0] * e2[2],
                                         e1[0] * e2[1] - e1[1] * e2[0]};
        if (std::sqrt(face[0] * face[0] + face[1] * face[1] + face[2] * face[2]) < 1e-3) continue;
        for (Vertex const* p : v) {
            double const d =
                face[0] * p->normal[0] + face[1] * p->normal[1] + face[2] * p->normal[2];
            EXPECT_GT(d, 0.0) << "triangle " << t / 3 << " winds against its normal";
        }
        std::array<double, 3> n{v[0]->normal[0], v[0]->normal[1], v[0]->normal[2]};
        double const len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        EXPECT_GT(len, 0.5) << "triangle " << t / 3;
        if (len <= 0.5) continue;
        std::array<double, 3> front{}, back{};
        for (std::size_t c = 0; c < 3; ++c) {
            n[c] /= len;
            front[c] = centre[c] + k_step_mm * n[c];
            back[c] = centre[c] - k_step_mm * n[c];
        }
        bool const front_solid = solidAt(map, front);
        bool const back_solid = solidAt(map, back);
        EXPECT_TRUE(back_solid) << "triangle " << t / 3 << " has air behind it at (" << back[0]
                                << ", " << back[1] << ", " << back[2] << ")";
        if (!back_solid) continue;
        if (front_solid) {
            ++counts.buried;
        } else {
            ++counts.exposed;
        }
        if (n[2] > 0.99) {
            ++counts.up_caps;
        } else if (n[2] < -0.99) {
            ++counts.down_caps;
        } else {
            ++counts.walls;
        }
    }
    return counts;
}

WindingCounts checkUnstyled(GameMap const& map) {
    RegionWallMesh const mesh = buildRegionWallMesh(map);
    return expectWindingFacesAir(map, mesh.vertices, mesh.indices);
}

WindingCounts checkStyled(GameMap const& unstyled_map) {
    GameMap const map = styled(unstyled_map);
    StructureMesh const mesh = buildStyledRegionWallMesh(map);
    return expectWindingFacesAir(map, mesh.vertices, mesh.indices);
}

constexpr Shape k_shapes[] = {Shape::k_circle, Shape::k_wall, Shape::k_polygon};

TEST(RegionWallWindingTest, VoidShaftWallsFaceTheShaftForEveryShape) {
    for (Shape const s : k_shapes) {
        SCOPED_TRACE(shapeName(s));
        WindingCounts const c = checkUnstyled(shaftThroughSlab(s));
        EXPECT_GT(c.walls, 0u);
        EXPECT_GT(c.exposed, 0u);
    }
}

TEST(StyledRegionWallWindingTest, VoidShaftWallsFaceTheShaftForEveryShape) {
    for (Shape const s : k_shapes) {
        SCOPED_TRACE(shapeName(s));
        WindingCounts const c = checkStyled(shaftThroughSlab(s));
        EXPECT_GT(c.walls, 0u);
        EXPECT_GT(c.exposed, 0u);
    }
}

TEST(RegionWallWindingTest, SolidDividerWallsFaceAwayFromItForEveryShape) {
    for (Shape const s : k_shapes) {
        SCOPED_TRACE(shapeName(s));
        WindingCounts const c = checkUnstyled(solidInCavern(s, RegionExtent::k_layer_gap));
        EXPECT_GT(c.walls, 0u);
        EXPECT_GT(c.exposed, 0u);
    }
}

TEST(StyledRegionWallWindingTest, SolidDividerWallsFaceAwayFromItForEveryShape) {
    for (Shape const s : k_shapes) {
        SCOPED_TRACE(shapeName(s));
        WindingCounts const c = checkStyled(solidInCavern(s, RegionExtent::k_layer_gap));
        EXPECT_GT(c.walls, 0u);
        EXPECT_GT(c.exposed, 0u);
    }
}

GameMap pentagonShaft(bool clockwise) {
    GameMap map = flatLayers({0.0, 3000.0, 4000.0});
    Region r;
    r.sign = RegionSign::k_void;
    r.extent = RegionExtent::k_layer_gap;
    r.base_layer = 1;
    setPentagon(&map, &r, clockwise);
    map.regions.push_back(r);
    buildRegionIndex(&map);
    return map;
}

GameMap pentagonFloatingSolid(bool clockwise) {
    GameMap map = flatLayers({0.0, 5000.0});
    Region r;
    r.sign = RegionSign::k_solid;
    r.extent = RegionExtent::k_z_span;
    r.z_min_mm = 1000.0;
    r.z_max_mm = 3500.0;
    setPentagon(&map, &r, clockwise);
    map.regions.push_back(r);
    buildRegionIndex(&map);
    return map;
}

TEST(RegionWallWindingTest, PolygonFacesAirInBothAuthoredOrientations) {
    for (bool const cw : {false, true}) {
        SCOPED_TRACE(cw ? "clockwise" : "counter-clockwise");
        WindingCounts const v = checkUnstyled(pentagonShaft(cw));
        EXPECT_GT(v.exposed, 0u);
        WindingCounts const s = checkUnstyled(pentagonFloatingSolid(cw));
        EXPECT_GT(s.walls, 0u);
        EXPECT_GT(s.up_caps, 0u);
        EXPECT_GT(s.down_caps, 0u);
    }
}

TEST(StyledRegionWallWindingTest, PolygonFacesAirInBothAuthoredOrientations) {
    for (bool const cw : {false, true}) {
        SCOPED_TRACE(cw ? "clockwise" : "counter-clockwise");
        WindingCounts const v = checkStyled(pentagonShaft(cw));
        EXPECT_GT(v.exposed, 0u);
        WindingCounts const s = checkStyled(pentagonFloatingSolid(cw));
        EXPECT_GT(s.walls, 0u);
        EXPECT_GT(s.up_caps, 0u);
        EXPECT_GT(s.down_caps, 0u);
    }
}

TEST(RegionWallWindingTest, ZSpanSolidCapsFaceUpAndDownIntoAir) {
    for (Shape const s : k_shapes) {
        SCOPED_TRACE(shapeName(s));
        WindingCounts const c = checkUnstyled(solidInCavern(s, RegionExtent::k_z_span));
        EXPECT_GT(c.up_caps, 0u);
        EXPECT_GT(c.down_caps, 0u);
    }
}

TEST(StyledRegionWallWindingTest, ZSpanSolidCapsFaceUpAndDownIntoAir) {
    for (Shape const s : k_shapes) {
        SCOPED_TRACE(shapeName(s));
        WindingCounts const c = checkStyled(solidInCavern(s, RegionExtent::k_z_span));
        EXPECT_GT(c.up_caps, 0u);
        EXPECT_GT(c.down_caps, 0u);
    }
}

TEST(RegionWallWindingTest, LayerOffsetSolidTopCapFacesUpIntoAir) {
    for (Shape const s : k_shapes) {
        SCOPED_TRACE(shapeName(s));
        WindingCounts const c = checkUnstyled(solidInCavern(s, RegionExtent::k_layer_offset));
        EXPECT_GT(c.up_caps, 0u);
        EXPECT_GT(c.walls, 0u);
    }
}

TEST(StyledRegionWallWindingTest, LayerOffsetSolidTopCapFacesUpIntoAir) {
    for (Shape const s : k_shapes) {
        SCOPED_TRACE(shapeName(s));
        WindingCounts const c = checkStyled(solidInCavern(s, RegionExtent::k_layer_offset));
        EXPECT_GT(c.up_caps, 0u);
        EXPECT_GT(c.walls, 0u);
    }
}

// Only the segments where the pair's slab ends are emitted, so none is buried inside the union.
TEST(RegionWallWindingTest, BoundedPairFootprintWallsFaceOutOfTheSlab) {
    WindingCounts const c = checkUnstyled(boundedPairTwoFootprints());
    EXPECT_GT(c.exposed, 0u);
    EXPECT_EQ(c.buried, 0u);
}

TEST(StyledRegionWallWindingTest, BoundedPairFootprintWallsFaceOutOfTheSlab) {
    WindingCounts const c = checkStyled(boundedPairTwoFootprints());
    EXPECT_GT(c.exposed, 0u);
    EXPECT_EQ(c.buried, 0u);
}

}  // namespace
}  // namespace unbound::render3d
