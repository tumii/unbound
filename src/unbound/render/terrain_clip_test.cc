/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Region clipping of the terrain mesh (buildTerrainChunks), tested class by class against the
// relations its Doxygen states: no triangle inside a clip polygon, the drawn area equal to the
// unclipped area minus the polygon, counter-clockwise triangles above the sliver threshold,
// vertex heights on the layer's surface, and cells the loop does not touch drawn as without
// clipping. Never counts.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/render/terrain_mesh.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"

namespace unbound::render3d {
namespace {

using region_geometry_detail::distanceSegmentToSquare;
using region_geometry_detail::pointInPolygonClosed;
using region_geometry_detail::segmentSegmentDistance;
using region_geometry_detail::Vec2;

using Poly = std::vector<RegionPoint>;

// The documented thresholds of buildTerrainChunks.
constexpr double k_sliver_twice_area_mm2 = 1.0;
constexpr double k_touch_mm = 0.1;

// Test tolerances.
constexpr double k_centroid_tolerance_mm = 1.0;
constexpr double k_area_tolerance_per_cell_mm2 = 1.0;
constexpr double k_height_tolerance_mm = 0.05;
constexpr double k_xy_match_mm = 0.01;

constexpr std::uint32_t k_n = 9;  // 8 x 8 cells
constexpr double k_cell_mm = 2000.0;
constexpr double k_half_mm = (k_n - 1) * k_cell_mm / 2.0;

double latticeX(std::uint32_t i) { return -k_half_mm + static_cast<double>(i) * k_cell_mm; }

double slabBottomMm(double x, double y) {
    return 3000.0 + 400.0 * std::sin(x / 2300.0) + 300.0 * std::cos(y / 1700.0);
}

// Floor, a hilly slab bottom and a hilly slab top. With `zero_span_west`, the top coincides with
// the bottom for x <= -1000 mm (the clip loop has a zero-span stretch there).
GameMap hillySlab(bool zero_span_west = false) {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell_mm);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell_mm, [](double, double) { return 0.0; }));
    map.layers.push_back(map_fixtures_detail::buildLayer(k_n, k_n, k_cell_mm, slabBottomMm));
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell_mm, [zero_span_west](double x, double y) {
            double const gap = zero_span_west ? std::clamp((x + 1000.0) * 0.75, 0.0, 1500.0)
                                              : 1500.0 + 200.0 * std::sin(y / 2900.0);
            return slabBottomMm(x, y) + gap;
        }));
    return map;
}

Region voidGap() {
    Region r;
    r.sign = RegionSign::k_void;
    r.extent = RegionExtent::k_layer_gap;
    r.base_layer = 1;
    return r;
}

void addCircle(GameMap* map, double cx, double cy, double radius) {
    Region r = voidGap();
    r.shape = RegionShape::k_circle;
    r.center_x_mm = cx;
    r.center_y_mm = cy;
    r.radius_mm = radius;
    map->regions.push_back(r);
    buildRegionIndex(map);
}

void addPolygon(GameMap* map, Poly const& points) {
    Region r = voidGap();
    r.shape = RegionShape::k_polygon;
    r.first_point = static_cast<std::uint32_t>(map->region_points.size());
    r.point_count = static_cast<std::uint32_t>(points.size());
    map->region_points.insert(map->region_points.end(), points.begin(), points.end());
    map->regions.push_back(r);
    buildRegionIndex(map);
}

// The axis-aligned rectangle [x0, x1] x [y0, y1], counter-clockwise, with a vertex every `step_mm`
// along each side (step_mm == 0: corners only).
Poly rectangle(double x0, double y0, double x1, double y1, double step_mm = 0.0) {
    std::array<RegionPoint, 4> const c = {RegionPoint{x0, y0}, RegionPoint{x1, y0},
                                          RegionPoint{x1, y1}, RegionPoint{x0, y1}};
    Poly out;
    for (std::size_t k = 0; k < 4; ++k) {
        RegionPoint const a = c[k];
        RegionPoint const b = c[(k + 1) % 4];
        double const len = std::hypot(b.x_mm - a.x_mm, b.y_mm - a.y_mm);
        int const parts = step_mm > 0.0 ? static_cast<int>(std::lround(len / step_mm)) : 1;
        for (int j = 0; j < parts; ++j) {
            double const t = static_cast<double>(j) / parts;
            out.push_back({a.x_mm + (b.x_mm - a.x_mm) * t, a.y_mm + (b.y_mm - a.y_mm) * t});
        }
    }
    return out;
}

Poly rotatedSquare(double cx, double cy, double side, double angle) {
    double const h = side / 2.0;
    double const c = std::cos(angle);
    double const s = std::sin(angle);
    Poly out;
    for (Vec2 const p : {Vec2{-h, -h}, Vec2{h, -h}, Vec2{h, h}, Vec2{-h, h}}) {
        out.push_back({cx + p.x * c - p.y * s, cy + p.x * s + p.y * c});
    }
    return out;
}

// The clip polygons of `layer`: the loop vertices (closing duplicate dropped) of every region
// the Doxygen says clips that layer.
std::vector<Poly> clipPolygons(GameMap const& map, std::size_t layer) {
    std::vector<Poly> out;
    for (Region const& r : map.regions) {
        if (r.sign != RegionSign::k_void || r.extent != RegionExtent::k_layer_gap) continue;
        std::size_t const base = r.base_layer;
        if (base + 1 >= map.layers.size() || (layer != base && layer != base + 1)) continue;
        std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, r, 300.0);
        if (loop.empty()) continue;
        Poly poly;
        for (std::size_t i = 0; i + 1 < loop.size(); ++i) {
            poly.push_back(
                {loop[i].x_mm.numerical_value_in(mm), loop[i].y_mm.numerical_value_in(mm)});
        }
        out.push_back(std::move(poly));
    }
    return out;
}

double shoelaceArea(Poly const& poly) {
    double twice = 0.0;
    for (std::size_t i = 0; i < poly.size(); ++i) {
        RegionPoint const& a = poly[i];
        RegionPoint const& b = poly[(i + 1) % poly.size()];
        twice += a.x_mm * b.y_mm - b.x_mm * a.y_mm;
    }
    return std::abs(twice) / 2.0;
}

double depthInside(Vec2 p, Poly const& poly) {
    if (!pointInPolygonClosed(p, poly)) return 0.0;
    double best = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < poly.size(); ++i) {
        Vec2 const a{poly[i].x_mm, poly[i].y_mm};
        Vec2 const b{poly[(i + 1) % poly.size()].x_mm, poly[(i + 1) % poly.size()].y_mm};
        best = std::min(best, segmentSegmentDistance(p, p, a, b));
    }
    return best;
}

using Tri = std::array<TerrainVertex, 3>;

std::vector<Tri> layerTriangles(std::vector<TerrainChunk> const& chunks, std::size_t layer) {
    std::vector<Tri> out;
    for (TerrainChunk const& chunk : chunks) {
        if (chunk.layer != layer) continue;
        for (std::size_t t = 0; t + 2 < chunk.indices.size(); t += 3) {
            out.push_back({chunk.vertices[chunk.indices[t]], chunk.vertices[chunk.indices[t + 1]],
                           chunk.vertices[chunk.indices[t + 2]]});
        }
    }
    return out;
}

double planTwiceArea(Tri const& t) {
    double const ux = static_cast<double>(t[1].position[0]) - t[0].position[0];
    double const uy = static_cast<double>(t[1].position[1]) - t[0].position[1];
    double const vx = static_cast<double>(t[2].position[0]) - t[0].position[0];
    double const vy = static_cast<double>(t[2].position[1]) - t[0].position[1];
    return ux * vy - uy * vx;
}

Vec2 centroid(Tri const& t) {
    return {(static_cast<double>(t[0].position[0]) + t[1].position[0] + t[2].position[0]) / 3.0,
            (static_cast<double>(t[0].position[1]) + t[1].position[1] + t[2].position[1]) / 3.0};
}

double planArea(std::vector<Tri> const& tris) {
    double total = 0.0;
    for (Tri const& t : tris) total += std::abs(planTwiceArea(t)) / 2.0;
    return total;
}

using Cell = std::pair<int, int>;

Cell cellOf(Vec2 p) {
    return {static_cast<int>(std::floor((p.x + k_half_mm) / k_cell_mm)),
            static_cast<int>(std::floor((p.y + k_half_mm) / k_cell_mm))};
}

Vec2 cellCentre(Cell c) {
    return {latticeX(static_cast<std::uint32_t>(c.first)) + k_cell_mm / 2.0,
            latticeX(static_cast<std::uint32_t>(c.second)) + k_cell_mm / 2.0};
}

std::map<Cell, std::vector<Tri>> byCell(std::vector<Tri> const& tris) {
    std::map<Cell, std::vector<Tri>> out;
    for (Tri const& t : tris) out[cellOf(centroid(t))].push_back(t);
    return out;
}

bool touched(Cell c, std::vector<Poly> const& polys, double within_mm) {
    Vec2 const centre = cellCentre(c);
    for (Poly const& poly : polys) {
        for (std::size_t i = 0; i < poly.size(); ++i) {
            Vec2 const a{poly[i].x_mm, poly[i].y_mm};
            Vec2 const b{poly[(i + 1) % poly.size()].x_mm, poly[(i + 1) % poly.size()].y_mm};
            if (distanceSegmentToSquare(a, b, centre.x, centre.y, k_cell_mm / 2.0) <= within_mm) {
                return true;
            }
        }
    }
    return false;
}

// A triangle as its sorted vertex positions, for comparing meshes regardless of index order.
std::array<std::array<float, 3>, 3> key(Tri const& t) {
    std::array<std::array<float, 3>, 3> k = {t[0].position, t[1].position, t[2].position};
    std::sort(k.begin(), k.end());
    return k;
}

double storedHeightMm(GameMap const& map, std::size_t layer, std::uint32_t ix, std::uint32_t iy) {
    return static_cast<double>(map.layers[layer].heights_m[iy * k_n + ix]) * 1000.0;
}

GameMap withoutRegions(GameMap map) {
    map.regions.clear();
    map.region_points.clear();
    buildRegionIndex(&map);
    return map;
}

// The area of `poly` inside cell `c` (Sutherland-Hodgman against the cell's four sides).
double areaInCell(Poly const& poly, Cell c) {
    Vec2 const centre = cellCentre(c);
    double const lo_x = centre.x - k_cell_mm / 2.0;
    double const hi_x = centre.x + k_cell_mm / 2.0;
    double const lo_y = centre.y - k_cell_mm / 2.0;
    double const hi_y = centre.y + k_cell_mm / 2.0;
    Poly cur = poly;
    for (int side = 0; side < 4 && !cur.empty(); ++side) {
        auto const inside = [&](RegionPoint const& p) {
            switch (side) {
                case 0:
                    return p.x_mm >= lo_x;
                case 1:
                    return p.x_mm <= hi_x;
                case 2:
                    return p.y_mm >= lo_y;
                default:
                    return p.y_mm <= hi_y;
            }
        };
        auto const cut = [&](RegionPoint const& a, RegionPoint const& b) {
            double const t = side == 0   ? (lo_x - a.x_mm) / (b.x_mm - a.x_mm)
                             : side == 1 ? (hi_x - a.x_mm) / (b.x_mm - a.x_mm)
                             : side == 2 ? (lo_y - a.y_mm) / (b.y_mm - a.y_mm)
                                         : (hi_y - a.y_mm) / (b.y_mm - a.y_mm);
            return RegionPoint{a.x_mm + (b.x_mm - a.x_mm) * t, a.y_mm + (b.y_mm - a.y_mm) * t};
        };
        Poly next;
        for (std::size_t i = 0; i < cur.size(); ++i) {
            RegionPoint const& a = cur[i];
            RegionPoint const& b = cur[(i + 1) % cur.size()];
            if (inside(b)) {
                if (!inside(a)) next.push_back(cut(a, b));
                next.push_back(b);
            } else if (inside(a)) {
                next.push_back(cut(a, b));
            }
        }
        cur = std::move(next);
    }
    return cur.size() < 3 ? 0.0 : shoelaceArea(cur);
}

// Every relation buildTerrainChunks' Doxygen states for the clipped layers 1 and 2 of `map`.
// `slab_area` false replaces the whole-layer area relation on layers 1 and 2 by a per-cell one over
// the cells the unclipped mesh draws: where the two layers enclose a slab of no thickness neither
// draws a whole cell, so the polygon's full area is not what clipping removes there.
void expectClipContract(GameMap const& map, bool slab_area = true) {
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, 3);
    std::vector<TerrainChunk> const plain = buildTerrainChunks(withoutRegions(map), 3);
    ASSERT_FALSE(chunks.empty());

    for (TerrainChunk const& chunk : chunks) {
        for (TerrainVertex const& v : chunk.vertices) {
            EXPECT_GE(v.position[0], chunk.min_x_mm);
            EXPECT_LE(v.position[0], chunk.max_x_mm);
            EXPECT_GE(v.position[1], chunk.min_y_mm);
            EXPECT_LE(v.position[1], chunk.max_y_mm);
        }
    }

    for (std::size_t const layer : {std::size_t{1}, std::size_t{2}}) {
        SCOPED_TRACE(testing::Message() << "layer " << layer);
        std::vector<Poly> const polys = clipPolygons(map, layer);
        ASSERT_FALSE(polys.empty());
        std::vector<Tri> const tris = layerTriangles(chunks, layer);
        std::vector<Tri> const plain_tris = layerTriangles(plain, layer);
        ASSERT_FALSE(tris.empty());

        for (Tri const& t : tris) {
            for (Poly const& poly : polys) {
                EXPECT_LE(depthInside(centroid(t), poly), k_centroid_tolerance_mm)
                    << "centroid " << centroid(t).x << "," << centroid(t).y;
            }
            EXPECT_GT(planTwiceArea(t), k_sliver_twice_area_mm2)
                << "centroid " << centroid(t).x << "," << centroid(t).y;
        }

        // Vertex heights: on the layer's surface, and on a lattice edge the blend of its ends.
        for (Tri const& t : tris) {
            for (TerrainVertex const& v : t) {
                double const x = v.position[0];
                double const y = v.position[1];
                LayerSurface const s =
                    layerSurfaceAt(map, layer, milliMetersF64(x), milliMetersF64(y));
                EXPECT_NEAR(v.position[2], s.height_mm.numerical_value_in(mm),
                            k_height_tolerance_mm)
                    << "vertex " << x << "," << y;
                for (int axis = 0; axis < 2; ++axis) {
                    double const along = axis == 0 ? y : x;
                    double const across = axis == 0 ? x : y;
                    double const fi = (across + k_half_mm) / k_cell_mm;
                    double const ri = std::round(fi);
                    if (std::abs(fi - ri) * k_cell_mm > 1e-3) continue;
                    double const fa = (along + k_half_mm) / k_cell_mm;
                    double const a0 = std::floor(fa);
                    if (fa - a0 < 1e-6 || a0 + 1 > k_n - 1) continue;  // a lattice vertex
                    auto const line = static_cast<std::uint32_t>(ri);
                    auto const lo = static_cast<std::uint32_t>(a0);
                    double const h0 = axis == 0 ? storedHeightMm(map, layer, line, lo)
                                                : storedHeightMm(map, layer, lo, line);
                    double const h1 = axis == 0 ? storedHeightMm(map, layer, line, lo + 1)
                                                : storedHeightMm(map, layer, lo + 1, line);
                    EXPECT_NEAR(v.position[2], h0 + (h1 - h0) * (fa - a0), k_height_tolerance_mm)
                        << "lattice-edge vertex " << x << "," << y;
                }
            }
        }

        std::map<Cell, std::vector<Tri>> const cells = byCell(tris);
        std::map<Cell, std::vector<Tri>> const plain_cells = byCell(plain_tris);

        // Loop vertices where the outline turns, strictly inside a drawing cell, are mesh
        // vertices at the layer's surface height (no fixture here bounds such a vertex only by
        // dropped slivers, the header's exception).
        for (Poly const& poly : polys) {
            std::size_t const n = poly.size();
            for (std::size_t k = 0; k < n; ++k) {
                RegionPoint const& prev = poly[(k + n - 1) % n];
                RegionPoint const& cur = poly[k];
                RegionPoint const& next = poly[(k + 1) % n];
                double const turn = (cur.x_mm - prev.x_mm) * (next.y_mm - cur.y_mm) -
                                    (cur.y_mm - prev.y_mm) * (next.x_mm - cur.x_mm);
                if (std::abs(turn) < 1.0) continue;
                Cell const c = cellOf({cur.x_mm, cur.y_mm});
                Vec2 const centre = cellCentre(c);
                double const margin = k_cell_mm / 2.0 - std::max(std::abs(cur.x_mm - centre.x),
                                                                 std::abs(cur.y_mm - centre.y));
                if (margin <= k_touch_mm || !plain_cells.contains(c)) continue;
                double const h =
                    layerSurfaceAt(map, layer, milliMetersF64(cur.x_mm), milliMetersF64(cur.y_mm))
                        .height_mm.numerical_value_in(mm);
                bool found = false;
                for (Tri const& t : tris) {
                    for (TerrainVertex const& v : t) {
                        if (std::abs(v.position[0] - cur.x_mm) <= k_xy_match_mm &&
                            std::abs(v.position[1] - cur.y_mm) <= k_xy_match_mm &&
                            std::abs(v.position[2] - h) <= k_height_tolerance_mm) {
                            found = true;
                        }
                    }
                }
                EXPECT_TRUE(found) << "loop vertex " << cur.x_mm << "," << cur.y_mm;
            }
        }

        // Cells no loop segment touches: drawn as unclipped outside, not at all inside.
        for (int iy = 0; iy + 1 < static_cast<int>(k_n); ++iy) {
            for (int ix = 0; ix + 1 < static_cast<int>(k_n); ++ix) {
                Cell const c{ix, iy};
                if (touched(c, polys, k_touch_mm)) continue;
                bool inside = false;
                for (Poly const& poly : polys)
                    inside = inside || pointInPolygonClosed(cellCentre(c), poly);
                auto const got_it = cells.find(c);
                if (inside) {
                    EXPECT_TRUE(got_it == cells.end()) << "cell " << ix << "," << iy;
                    continue;
                }
                std::vector<std::array<std::array<float, 3>, 3>> got;
                std::vector<std::array<std::array<float, 3>, 3>> want;
                if (got_it != cells.end()) {
                    for (Tri const& t : got_it->second) got.push_back(key(t));
                }
                if (auto const it = plain_cells.find(c); it != plain_cells.end()) {
                    for (Tri const& t : it->second) want.push_back(key(t));
                }
                std::sort(got.begin(), got.end());
                std::sort(want.begin(), want.end());
                EXPECT_EQ(got, want) << "cell " << ix << "," << iy;
            }
        }

        if (!slab_area) {
            for (auto const& [c, plain_tris_in_cell] : plain_cells) {
                double removed_here = 0.0;
                for (Poly const& poly : polys) removed_here += areaInCell(poly, c);
                auto const it = cells.find(c);
                double const got = it == cells.end() ? 0.0 : planArea(it->second);
                EXPECT_NEAR(got, planArea(plain_tris_in_cell) - removed_here,
                            k_area_tolerance_per_cell_mm2)
                    << "cell " << c.first << "," << c.second;
            }
            continue;
        }
        int touched_cells = 0;
        for (int iy = 0; iy + 1 < static_cast<int>(k_n); ++iy) {
            for (int ix = 0; ix + 1 < static_cast<int>(k_n); ++ix) {
                if (touched({ix, iy}, polys, k_touch_mm)) ++touched_cells;
            }
        }
        double removed = 0.0;
        for (Poly const& poly : polys) removed += shoelaceArea(poly);
        EXPECT_NEAR(planArea(tris), planArea(plain_tris) - removed,
                    k_area_tolerance_per_cell_mm2 * std::max(touched_cells, 1));
    }

    // Layer 0 is clipped by nothing and stays exactly the plain mesh.
    std::vector<Tri> const floor = layerTriangles(chunks, 0);
    std::vector<Tri> const plain_floor = layerTriangles(plain, 0);
    ASSERT_EQ(floor.size(), plain_floor.size());
    for (std::size_t i = 0; i < floor.size(); ++i) EXPECT_EQ(key(floor[i]), key(plain_floor[i]));
}

// --- Classes of clip polygon -------------------------------------------------------------------

TEST(TerrainClipTest, CircleSpanningManyCells) {
    GameMap map = hillySlab();
    addCircle(&map, 350.0, -250.0, 5100.0);
    expectClipContract(map);
}

TEST(TerrainClipTest, PolygonWithEveryEdgeOnLatticeLinesAndEveryVertexOnALatticePoint) {
    GameMap map = hillySlab();
    addPolygon(&map, rectangle(-4000.0, -4000.0, 4000.0, 2000.0, k_cell_mm));
    expectClipContract(map);
}

TEST(TerrainClipTest, LatticeAlignedPolygonWithCornerVerticesOnly) {
    GameMap map = hillySlab();
    addPolygon(&map, rectangle(-4000.0, -4000.0, 4000.0, 2000.0));
    expectClipContract(map);
}

TEST(TerrainClipTest, RotatedPolygon) {
    GameMap map = hillySlab();
    addPolygon(&map, rotatedSquare(300.0, 500.0, 7000.0, 0.4));
    expectClipContract(map);
}

TEST(TerrainClipTest, ConcavePolygon) {
    GameMap map = hillySlab();
    addPolygon(&map, {{-5300.0, -4700.0},
                      {5100.0, -3900.0},
                      {1300.0, -300.0},
                      {4700.0, 5200.0},
                      {-4100.0, 4300.0},
                      {-900.0, 300.0}});
    expectClipContract(map);
}

TEST(TerrainClipTest, PolygonWhollyInsideOneCellStillCutsIt) {
    GameMap map = hillySlab();
    Poly const tri = {{300.0, 400.0}, {1500.0, 600.0}, {800.0, 1600.0}};
    addPolygon(&map, tri);
    expectClipContract(map);

    // The cut is real: the cell lost the triangle's area on both clipped layers.
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map);
    for (std::size_t const layer : {std::size_t{1}, std::size_t{2}}) {
        auto const cells = byCell(layerTriangles(chunks, layer));
        auto const it = cells.find(cellOf({1000.0, 1000.0}));
        ASSERT_NE(it, cells.end());
        EXPECT_NEAR(planArea(it->second), k_cell_mm * k_cell_mm - shoelaceArea(tri),
                    k_area_tolerance_per_cell_mm2)
            << "layer " << layer;
    }
}

TEST(TerrainClipTest, TwoClipRegionsTouchingTheSameCell) {
    GameMap map = hillySlab();
    addPolygon(&map, {{-1800.0, 200.0}, {-1100.0, 300.0}, {-1500.0, 900.0}});
    addPolygon(&map, {{-700.0, 1100.0}, {-200.0, 1300.0}, {-600.0, 1800.0}});
    expectClipContract(map);
}

TEST(TerrainClipTest, LoopWithAZeroSpanStretch) {
    GameMap map = hillySlab(/*zero_span_west=*/true);
    addPolygon(&map, rotatedSquare(-1000.0, 300.0, 5000.0, 0.3));
    expectClipContract(map, /*slab_area=*/false);
}

// --- Boundaries -------------------------------------------------------------------------------

TEST(TerrainClipTest, CellsBesideALoopEdgeOnALatticeLineAreWholeOutsideAndAbsentInside) {
    GameMap map = hillySlab();
    // Columns 2..4 and rows 3..5 are inside.
    addPolygon(&map, rectangle(latticeX(2), latticeX(3), latticeX(5), latticeX(6)));
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map);
    double const cell_area = k_cell_mm * k_cell_mm;
    for (std::size_t const layer : {std::size_t{1}, std::size_t{2}}) {
        auto const cells = byCell(layerTriangles(chunks, layer));
        auto const area_of = [&](int ix, int iy) {
            auto const it = cells.find({ix, iy});
            return it == cells.end() ? 0.0 : planArea(it->second);
        };
        for (int k = 3; k <= 5; ++k) {
            EXPECT_NEAR(area_of(1, k), cell_area, 1.0) << "left, layer " << layer;
            EXPECT_NEAR(area_of(5, k), cell_area, 1.0) << "right, layer " << layer;
            EXPECT_EQ(area_of(2, k), 0.0) << "left inside, layer " << layer;
            EXPECT_EQ(area_of(4, k), 0.0) << "right inside, layer " << layer;
        }
        for (int k = 2; k <= 4; ++k) {
            EXPECT_NEAR(area_of(k, 2), cell_area, 1.0) << "bottom, layer " << layer;
            EXPECT_NEAR(area_of(k, 6), cell_area, 1.0) << "top, layer " << layer;
            EXPECT_EQ(area_of(k, 3), 0.0) << "bottom inside, layer " << layer;
            EXPECT_EQ(area_of(k, 5), 0.0) << "top inside, layer " << layer;
        }
    }
    expectClipContract(map);
}

TEST(TerrainClipTest, LoopVertexExactlyOnALatticePoint) {
    GameMap map = hillySlab();
    // One vertex on lattice point (0, 0), the others off the lattice.
    addPolygon(&map, {{0.0, 0.0}, {3300.0, 900.0}, {1200.0, 3700.0}, {-2100.0, 1300.0}});
    expectClipContract(map);
}

// A square whose first edge passes `offset_mm` from lattice corner (0, 0): positive puts the
// corner outside the polygon, negative inside.
Poly squareGrazingTheOrigin(double offset_mm) {
    double const a = 0.35;
    Vec2 const d{std::cos(a), std::sin(a)};
    Vec2 const n{-d.y, d.x};  // left of d: the polygon's interior side
    Vec2 const p{n.x * offset_mm, n.y * offset_mm};
    auto const at = [&](double s, double t) {
        return RegionPoint{p.x + d.x * s + n.x * t, p.y + d.y * s + n.y * t};
    };
    return {at(-3000.0, 0.0), at(3000.0, 0.0), at(3000.0, 4000.0), at(-3000.0, 4000.0)};
}

TEST(TerrainClipTest, LoopEdgeHalfAMillimetreOutsideALatticeCorner) {
    GameMap map = hillySlab();
    addPolygon(&map, squareGrazingTheOrigin(0.5));
    expectClipContract(map);
}

TEST(TerrainClipTest, LoopEdgeHalfAMillimetreInsideALatticeCorner) {
    GameMap map = hillySlab();
    addPolygon(&map, squareGrazingTheOrigin(-0.5));
    expectClipContract(map);
}

// --- Loop vertices on a drawn part's edge -------------------------------------------------------

// The contract's 1e-4 mm band is judged on the exact edge before rounding to float; measured on
// the emitted float positions, the test needs a wider band.
constexpr double k_on_edge_mm = 0.01;
constexpr double k_loop_neighbour_mm = 1.0;
constexpr double k_mesh_vertex_xy_mm = 0.05;

// One layer's triangles bucketed by the map cell holding their centroid, so a point's nearby
// triangles are those of its own and the eight surrounding cells.
class TriangleGrid {
   public:
    TriangleGrid(GameMap const& map, std::vector<Tri> tris)
        : m_tris(std::move(tris)),
          m_cell_mm(map.cell_size_m * 1000.0),
          m_origin_x_mm(-map.width_m * 500.0),
          m_origin_y_mm(-map.depth_m * 500.0) {
        for (std::size_t i = 0; i < m_tris.size(); ++i)
            m_buckets[cellAt(centroid(m_tris[i]))].push_back(i);
    }

    template <typename F>
    void forNear(Vec2 p, F const& f) const {
        Cell const c = cellAt(p);
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                auto const it = m_buckets.find({c.first + dx, c.second + dy});
                if (it == m_buckets.end()) continue;
                for (std::size_t const i : it->second) f(m_tris[i]);
            }
        }
    }

   private:
    Cell cellAt(Vec2 p) const {
        return {static_cast<int>(std::floor((p.x - m_origin_x_mm) / m_cell_mm)),
                static_cast<int>(std::floor((p.y - m_origin_y_mm) / m_cell_mm))};
    }

    std::vector<Tri> m_tris;
    double m_cell_mm;
    double m_origin_x_mm;
    double m_origin_y_mm;
    std::map<Cell, std::vector<std::size_t>> m_buckets;
};

struct EdgeVertexCount {
    std::size_t on_edge = 0;  // loop vertices on an edge of a drawn triangle
    std::size_t missing = 0;  // of those, the ones without a mesh vertex at their x, y and height
};

// Over every clip loop of `layer`: the loop vertices not within 1 mm of another vertex of their
// loop that lie on an edge of a drawn triangle, and how many of those lack a mesh vertex of the
// layer at their x, y (0.05 mm) with the layer's layerSurfaceAt height. `fail_each` reports every
// missing one as a test failure.
EdgeVertexCount loopVerticesOnDrawnEdges(GameMap const& map,
                                         std::vector<TerrainChunk> const& chunks, std::size_t layer,
                                         bool fail_each) {
    EdgeVertexCount count;
    TriangleGrid const grid(map, layerTriangles(chunks, layer));
    for (Poly const& poly : clipPolygons(map, layer)) {
        for (std::size_t k = 0; k < poly.size(); ++k) {
            Vec2 const p{poly[k].x_mm, poly[k].y_mm};
            bool crowded = false;
            for (std::size_t j = 0; j < poly.size() && !crowded; ++j) {
                crowded = j != k &&
                          std::hypot(poly[j].x_mm - p.x, poly[j].y_mm - p.y) <= k_loop_neighbour_mm;
            }
            if (crowded) continue;
            bool on_edge = false;
            grid.forNear(p, [&](Tri const& t) {
                for (std::size_t e = 0; e < 3; ++e) {
                    Vec2 const a{t[e].position[0], t[e].position[1]};
                    Vec2 const b{t[(e + 1) % 3].position[0], t[(e + 1) % 3].position[1]};
                    on_edge = on_edge || segmentSegmentDistance(p, p, a, b) <= k_on_edge_mm;
                }
            });
            if (!on_edge) continue;
            ++count.on_edge;
            double const h = layerSurfaceAt(map, layer, milliMetersF64(p.x), milliMetersF64(p.y))
                                 .height_mm.numerical_value_in(mm);
            bool found = false;
            grid.forNear(p, [&](Tri const& t) {
                for (TerrainVertex const& v : t) {
                    found = found || (std::abs(v.position[0] - p.x) <= k_mesh_vertex_xy_mm &&
                                      std::abs(v.position[1] - p.y) <= k_mesh_vertex_xy_mm &&
                                      std::abs(v.position[2] - h) <= k_height_tolerance_mm);
                }
            });
            if (found) continue;
            ++count.missing;
            if (fail_each) {
                ADD_FAILURE() << "layer " << layer << " loop vertex " << p.x << "," << p.y
                              << " lies on a drawn edge without a mesh vertex";
            }
        }
    }
    return count;
}

TEST(TerrainClipTest, LoopVerticesOnADrawnEdgeOfAnObliquePolygonAreMeshVertices) {
    GameMap map = hillySlab();
    addPolygon(&map, rotatedSquare(300.0, 500.0, 7000.0, 0.4));
    expectClipContract(map);
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, 3);
    for (std::size_t const layer : {std::size_t{1}, std::size_t{2}}) {
        EdgeVertexCount const count = loopVerticesOnDrawnEdges(map, chunks, layer, true);
        EXPECT_GT(count.on_edge, 0u) << "layer " << layer;
        EXPECT_EQ(count.missing, 0u) << "layer " << layer;
    }
}

// --- Unchanged behaviour ----------------------------------------------------------------------

void expectSameMesh(std::vector<TerrainChunk> const& got, std::vector<TerrainChunk> const& want) {
    ASSERT_EQ(got.size(), want.size());
    for (std::size_t i = 0; i < got.size(); ++i) {
        EXPECT_EQ(got[i].layer, want[i].layer);
        EXPECT_EQ(got[i].indices, want[i].indices);
        ASSERT_EQ(got[i].vertices.size(), want[i].vertices.size());
        for (std::size_t v = 0; v < got[i].vertices.size(); ++v) {
            EXPECT_EQ(got[i].vertices[v].position, want[i].vertices[v].position);
            EXPECT_EQ(got[i].vertices[v].normal, want[i].vertices[v].normal);
        }
        EXPECT_EQ(got[i].min_x_mm, want[i].min_x_mm);
        EXPECT_EQ(got[i].max_x_mm, want[i].max_x_mm);
        EXPECT_EQ(got[i].min_y_mm, want[i].min_y_mm);
        EXPECT_EQ(got[i].max_y_mm, want[i].max_y_mm);
    }
}

TEST(TerrainClipTest, RegionsThatClipNoLayerLeaveTheMeshBitIdentical) {
    GameMap map = hillySlab();
    Region z_span = voidGap();
    z_span.extent = RegionExtent::k_z_span;
    z_span.shape = RegionShape::k_circle;
    z_span.radius_mm = 4000.0;
    map.regions.push_back(z_span);
    Region solid = voidGap();
    solid.sign = RegionSign::k_solid;
    solid.shape = RegionShape::k_circle;
    solid.radius_mm = 4000.0;
    map.regions.push_back(solid);
    Region no_upper = voidGap();
    no_upper.base_layer = 2;  // base_layer + 1 is not a layer
    no_upper.shape = RegionShape::k_circle;
    no_upper.radius_mm = 4000.0;
    map.regions.push_back(no_upper);
    buildRegionIndex(&map);
    expectSameMesh(buildTerrainChunks(map, 3), buildTerrainChunks(withoutRegions(map), 3));
}

// --- Smoke: the baked maps with clip regions ---------------------------------------------------

void expectBakedMapClipped(char const* path) {
    GameMap const map = loadMap(path);
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map);
    ASSERT_FALSE(chunks.empty());
    std::size_t clipped_layers = 0;
    for (std::size_t layer = 0; layer < map.layers.size(); ++layer) {
        std::vector<Tri> const tris = layerTriangles(chunks, layer);
        for (Tri const& t : tris) {
            EXPECT_GT(planTwiceArea(t), 0.0) << path << " layer " << layer;
        }
        std::vector<Poly> const polys = clipPolygons(map, layer);
        if (polys.empty()) continue;
        ++clipped_layers;
        for (Tri const& t : tris) {
            for (Poly const& poly : polys) {
                EXPECT_LE(depthInside(centroid(t), poly), k_centroid_tolerance_mm)
                    << path << " layer " << layer << " centroid " << centroid(t).x << ","
                    << centroid(t).y;
            }
        }
    }
    EXPECT_GT(clipped_layers, 0u) << path;
}

TEST(TerrainClipSmoke, RabbitHoleClippedLayersStayOutOfEveryClipFootprint) {
    expectBakedMapClipped("maps/ubd_rabbit_hole.map.ubd");
}

TEST(TerrainClipSmoke, SkateparkClippedLayersStayOutOfEveryClipFootprint) {
    expectBakedMapClipped("maps/ubd_skatepark.map.ubd");
}

// The span a region's extent resolves to at (x, y), from layerSurfaceAt (regionBoundaryLoop's
// BoundaryLoopVertex contract).
std::pair<double, double> regionSpanMm(GameMap const& map, Region const& r, double x, double y) {
    auto const h = [&](std::size_t layer) {
        return layerSurfaceAt(map, layer, milliMetersF64(x), milliMetersF64(y))
            .height_mm.numerical_value_in(mm);
    };
    switch (r.extent) {
        case RegionExtent::k_layer_gap: {
            double const a = h(r.base_layer);
            double const b = h(r.base_layer + 1);
            return {std::min(a, b), std::max(a, b)};
        }
        case RegionExtent::k_layer_offset: {
            double const s = h(r.base_layer);
            return {s + r.z_min_mm, s + r.z_max_mm};
        }
        case RegionExtent::k_z_span:
            break;
    }
    return {r.z_min_mm, r.z_max_mm};
}

// Every region's loop: the straight line between consecutive vertices' z_bottom and z_top is the
// region's span along the segment (1e-3 mm), and fewer than max_missing_percent in 100 loop
// vertices of a clipped layer lie on a drawn triangle's edge without a mesh vertex there.
// ISSUE 26-11-09-12 Loop vertex without terrain vertex: skatepark allows 2 in 100 until it closes.
void expectBakedMapSeams(char const* path, std::size_t max_missing_percent) {
    GameMap const map = loadMap(path);
    std::size_t loops = 0;
    for (std::size_t ri = 0; ri < map.regions.size(); ++ri) {
        Region const& r = map.regions[ri];
        std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, r, 300.0);
        if (loop.empty()) continue;
        ++loops;
        double worst = 0.0;
        for (std::size_t i = 0; i + 1 < loop.size(); ++i) {
            BoundaryLoopVertex const& a = loop[i];
            BoundaryLoopVertex const& b = loop[i + 1];
            for (int step = 1; step < 4; ++step) {
                double const t = 0.25 * step;
                double const x =
                    std::lerp(a.x_mm.numerical_value_in(mm), b.x_mm.numerical_value_in(mm), t);
                double const y =
                    std::lerp(a.y_mm.numerical_value_in(mm), b.y_mm.numerical_value_in(mm), t);
                auto const [bottom, top] = regionSpanMm(map, r, x, y);
                worst =
                    std::max(worst, std::abs(std::lerp(a.z_bottom_mm.numerical_value_in(mm),
                                                       b.z_bottom_mm.numerical_value_in(mm), t) -
                                             bottom));
                worst = std::max(worst, std::abs(std::lerp(a.z_top_mm.numerical_value_in(mm),
                                                           b.z_top_mm.numerical_value_in(mm), t) -
                                                 top));
            }
        }
        EXPECT_LE(worst, 1e-3) << path << " region " << ri;
    }
    EXPECT_GT(loops, 0u) << path;

    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map);
    EdgeVertexCount total;
    for (std::size_t layer = 0; layer < map.layers.size(); ++layer) {
        EdgeVertexCount const c = loopVerticesOnDrawnEdges(map, chunks, layer, false);
        total.on_edge += c.on_edge;
        total.missing += c.missing;
    }
    EXPECT_GT(total.on_edge, 0u) << path;
    EXPECT_LT(total.missing * 100, total.on_edge * max_missing_percent)
        << path << ": " << total.missing << " of " << total.on_edge
        << " loop vertices on a drawn edge have no mesh vertex";
}

TEST(TerrainClipSmoke, RabbitHoleLoopsMeetTheirSpanAndTheTerrainCut) {
    // ISSUE 26-11-09-12 Terrain clip: a few loop vertices on a drawn edge get no terrain vertex
    expectBakedMapSeams("maps/ubd_rabbit_hole.map.ubd", 2);
}

TEST(TerrainClipSmoke, SkateparkLoopsMeetTheirSpanAndTheTerrainCut) {
    expectBakedMapSeams("maps/ubd_skatepark.map.ubd", 2);
}

}  // namespace
}  // namespace unbound::render3d
