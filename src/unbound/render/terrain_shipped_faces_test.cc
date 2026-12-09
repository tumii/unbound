/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The hidden-face rule of buildTerrainChunks on the baked maps, as relations: no layer draws a
// cell where it has met the layer directly below; every cell the directly-below rule would draw
// whole and a layer now leaves undrawn is hidden in the sim's solid or covered at the same height
// by another layer; a single-layer map draws every
// cell with a surface at its four corners as two triangles. Counts of stacked maps are never
// asserted.
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/render/layer_clip.hpp"
#include "src/unbound/render/terrain_mesh.hpp"
#include "src/unbound/world/layer_pair.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"

namespace unbound::render3d {
namespace {

constexpr double k_met_mm = 0.1;
constexpr double k_face_probe_mm = 0.3;
constexpr double k_same_height_mm = 0.5;
constexpr double k_clear_of_loop_mm = 50.0;

// The point of a cell probed for coverage: off both diagonals and off the cell's edges.
constexpr double k_probe_fx = 0.37;
constexpr double k_probe_fy = 0.41;

using Tri = std::array<std::array<float, 3>, 3>;

struct Grid {
    std::uint32_t w = 0;
    std::uint32_t h = 0;
    double cell_mm = 0.0;
    double x0_mm = 0.0;
    double y0_mm = 0.0;
};

Grid gridOf(GameMap const& map) {
    Grid g;
    g.w = map.layers[0].grid_width;
    g.h = map.layers[0].grid_height;
    g.cell_mm = map.cell_size_m * 1000.0;
    g.x0_mm = -map.width_m * 500.0;
    g.y0_mm = -map.depth_m * 500.0;
    return g;
}

// Triangles of each layer, by the cell their centroid lies in.
std::vector<std::vector<std::vector<Tri>>> trianglesByCell(GameMap const& map, Grid const& g) {
    std::vector<std::vector<std::vector<Tri>>> out(map.layers.size());
    for (auto& l : out) l.resize(static_cast<std::size_t>(g.w - 1) * (g.h - 1));
    for (TerrainChunk const& chunk : buildTerrainChunks(map)) {
        for (std::size_t t = 0; t + 2 < chunk.indices.size(); t += 3) {
            Tri const tri = {chunk.vertices[chunk.indices[t]].position,
                             chunk.vertices[chunk.indices[t + 1]].position,
                             chunk.vertices[chunk.indices[t + 2]].position};
            double const cx = (static_cast<double>(tri[0][0]) + tri[1][0] + tri[2][0]) / 3.0;
            double const cy = (static_cast<double>(tri[0][1]) + tri[1][1] + tri[2][1]) / 3.0;
            auto const ix = static_cast<long>(std::floor((cx - g.x0_mm) / g.cell_mm));
            auto const iy = static_cast<long>(std::floor((cy - g.y0_mm) / g.cell_mm));
            if (ix < 0 || iy < 0 || ix >= static_cast<long>(g.w - 1) ||
                iy >= static_cast<long>(g.h - 1)) {
                continue;
            }
            out[chunk.layer][static_cast<std::size_t>(iy) * (g.w - 1) + ix].push_back(tri);
        }
    }
    return out;
}

bool surfaceAt(MapLayer const& layer, std::uint32_t ix, std::uint32_t iy) {
    std::size_t const i = static_cast<std::size_t>(iy) * layer.grid_width + ix;
    return std::isfinite(layer.heights_m[i]);
}

double sampleMm(MapLayer const& layer, std::uint32_t ix, std::uint32_t iy) {
    return static_cast<double>(
               layer.heights_m[static_cast<std::size_t>(iy) * layer.grid_width + ix]) *
           1000.0;
}

bool cellHasSurface(MapLayer const& layer, std::uint32_t ix, std::uint32_t iy) {
    return surfaceAt(layer, ix, iy) && surfaceAt(layer, ix + 1, iy) &&
           surfaceAt(layer, ix, iy + 1) && surfaceAt(layer, ix + 1, iy + 1);
}

bool met(MapLayer const& a, MapLayer const& b, std::uint32_t ix, std::uint32_t iy) {
    if (!cellHasSurface(a, ix, iy) || !cellHasSurface(b, ix, iy)) return false;
    for (std::uint32_t const dy : {0u, 1u}) {
        for (std::uint32_t const dx : {0u, 1u}) {
            if (std::abs(sampleMm(a, ix + dx, iy + dy) - sampleMm(b, ix + dx, iy + dy)) > k_met_mm)
                return false;
        }
    }
    return true;
}

// The height of the triangle covering plan point (x, y), if one does.
bool coveredAt(std::vector<Tri> const& tris, double x, double y, double* z) {
    for (Tri const& t : tris) {
        double const x0 = t[0][0], y0 = t[0][1];
        double const x1 = t[1][0], y1 = t[1][1];
        double const x2 = t[2][0], y2 = t[2][1];
        double const d = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2);
        if (std::abs(d) < 1e-9) continue;
        double const a = ((y1 - y2) * (x - x2) + (x2 - x1) * (y - y2)) / d;
        double const b = ((y2 - y0) * (x - x2) + (x0 - x2) * (y - y2)) / d;
        double const c = 1.0 - a - b;
        if (a < -1e-6 || b < -1e-6 || c < -1e-6) continue;
        *z = a * t[0][2] + b * t[1][2] + c * t[2][2];
        return true;
    }
    return false;
}

double segmentPointDistance(XY a, XY b, double x, double y) {
    double const dx = b.x - a.x;
    double const dy = b.y - a.y;
    double const len2 = dx * dx + dy * dy;
    double t = len2 > 0.0 ? ((x - a.x) * dx + (y - a.y) * dy) / len2 : 0.0;
    t = std::fmax(0.0, std::fmin(1.0, t));
    return std::hypot(a.x + t * dx - x, a.y + t * dy - y);
}

bool nearALoop(std::vector<LayerClip> const& clips, double x, double y) {
    for (LayerClip const& clip : clips) {
        if (x < clip.min_x - k_clear_of_loop_mm || x > clip.max_x + k_clear_of_loop_mm ||
            y < clip.min_y - k_clear_of_loop_mm || y > clip.max_y + k_clear_of_loop_mm) {
            continue;
        }
        for (std::size_t i = 0; i + 1 < clip.loop.size(); ++i) {
            if (segmentPointDistance(loopXY(clip, i), loopXY(clip, i + 1), x, y) <=
                k_clear_of_loop_mm) {
                return true;
            }
        }
    }
    return false;
}

struct ShippedMap {
    char const* path;
};

constexpr ShippedMap k_maps[] = {
    {"maps/ubd_tutorial.map.ubd"},     {"maps/ubd_skatepark.map.ubd"},
    {"maps/ubd_cave.map.ubd"},         {"maps/ubdev_cave_stress.map.ubd"},
    {"maps/ubdev_testbed.map.ubd"},    {"maps/ubd_rabbit_hole.map.ubd"},
    {"maps/katabatic_t2.map.ubd"},     {"maps/raindance_t2.map.ubd"},
    {"maps/ubd_drop.map.ubd"},         {"maps/ubd_stalactite.map.ubd"},
    {"maps/ubd_stalactite_s.map.ubd"},
};

TEST(TerrainShippedFaces, NoLayerDrawsACellWhereItHasMetTheLayerDirectlyBelow) {
    int stacked = 0;
    for (ShippedMap const& m : k_maps) {
        SCOPED_TRACE(m.path);
        GameMap const map = loadMap(m.path);
        if (map.layers.size() < 2) continue;
        ++stacked;
        Grid const g = gridOf(map);
        auto const cells = trianglesByCell(map, g);
        int failures = 0;
        for (std::size_t l = 1; l < map.layers.size(); ++l) {
            MapLayer const& up = map.layers[l];
            MapLayer const& down = map.layers[l - 1];
            if (up.grid_width != down.grid_width || up.grid_height != down.grid_height) continue;
            for (std::uint32_t iy = 0; iy + 1 < g.h && failures < 10; ++iy) {
                for (std::uint32_t ix = 0; ix + 1 < g.w && failures < 10; ++ix) {
                    if (!met(up, down, ix, iy)) continue;
                    bool const drawn =
                        !cells[l][static_cast<std::size_t>(iy) * (g.w - 1) + ix].empty();
                    if (drawn) ++failures;
                    EXPECT_FALSE(drawn) << "layer " << l << " cell " << ix << "," << iy;
                }
            }
        }
    }
    EXPECT_GT(stacked, 0);
}

TEST(TerrainShippedFaces, EveryDroppedCellIsHiddenInTheSolidOrCoveredAtTheSameHeight) {
    int dropped = 0;
    for (ShippedMap const& m : k_maps) {
        SCOPED_TRACE(m.path);
        GameMap const map = loadMap(m.path);
        if (map.layers.size() < 2) continue;
        Grid const g = gridOf(map);
        auto const cells = trianglesByCell(map, g);
        std::vector<std::vector<LayerClip>> const clips = buildLayerClips(map, 300.0);
        int failures = 0;
        for (std::size_t l = 0; l < map.layers.size() && failures < 10; ++l) {
            MapLayer const& layer = map.layers[l];
            if (layer.grid_width != g.w || layer.grid_height != g.h) continue;
            for (std::uint32_t iy = 0; iy + 1 < g.h && failures < 10; ++iy) {
                for (std::uint32_t ix = 0; ix + 1 < g.w && failures < 10; ++ix) {
                    if (!cellHasSurface(layer, ix, iy)) continue;
                    std::size_t const ci = static_cast<std::size_t>(iy) * (g.w - 1) + ix;
                    double const x = g.x0_mm + (ix + k_probe_fx) * g.cell_mm;
                    double const y = g.y0_mm + (iy + k_probe_fy) * g.cell_mm;
                    double z = 0.0;
                    if (coveredAt(cells[l][ci], x, y, &z)) continue;
                    // Only cells the directly-below rule drew whole: no loop near, inside the
                    // drawn area, not met with the layer directly below.
                    if (nearALoop(clips[l], x, y)) continue;
                    if (!drawnAt(clips[l], boundedPairCeiling(map, l).has_value(), x, y)) continue;
                    if (l > 0 && met(layer, map.layers[l - 1], ix, iy)) continue;
                    ++dropped;
                    double const h = layerSurfaceAt(map, l, milliMetersF64(x), milliMetersF64(y))
                                         .height_mm.numerical_value_in(mm);
                    if (!std::isfinite(h)) continue;
                    bool const above = pointInSolidColumn(map, milliMetersF64(x), milliMetersF64(y),
                                                          milliMetersF64(h + k_face_probe_mm));
                    bool const below = pointInSolidColumn(map, milliMetersF64(x), milliMetersF64(y),
                                                          milliMetersF64(h - k_face_probe_mm));
                    if (above == below) continue;
                    bool covered = false;
                    for (std::size_t o = 0; o < map.layers.size() && !covered; ++o) {
                        if (o == l) continue;
                        double oz = 0.0;
                        covered = coveredAt(cells[o][ci], x, y, &oz) &&
                                  std::abs(oz - h) <= k_same_height_mm;
                    }
                    if (!covered) ++failures;
                    EXPECT_TRUE(covered) << "layer " << l << " cell " << ix << "," << iy
                                         << ": a visible face at " << h << " mm is not drawn";
                }
            }
        }
    }
    EXPECT_GT(dropped, 0);  // the relation is exercised
}

TEST(TerrainShippedFaces, SingleLayerMapsDrawTwoTrianglesPerCellWithASurface) {
    int single = 0;
    for (ShippedMap const& m : k_maps) {
        SCOPED_TRACE(m.path);
        GameMap const map = loadMap(m.path);
        if (map.layers.size() != 1 || !map.regions.empty()) continue;
        ++single;
        MapLayer const& layer = map.layers[0];
        std::size_t want = 0;
        for (std::uint32_t iy = 0; iy + 1 < layer.grid_height; ++iy) {
            for (std::uint32_t ix = 0; ix + 1 < layer.grid_width; ++ix) {
                if (cellHasSurface(layer, ix, iy)) want += 2;
            }
        }
        std::size_t got = 0;
        for (TerrainChunk const& chunk : buildTerrainChunks(map)) got += chunk.indices.size() / 3;
        EXPECT_EQ(got, want);
    }
    EXPECT_GT(single, 0);
}

}  // namespace
}  // namespace unbound::render3d
