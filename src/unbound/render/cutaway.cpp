/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/cutaway.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

#include "src/unbound/world/map_feature.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "src/unbound/world/structure_bounds.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"

namespace unbound::render3d {

namespace {

/// \brief The point a spawn zone is sampled at: a circle's centre, a wall's segment midpoint, or
///   the vertex average of a polygon ((0, 0) for a polygon without vertices).
RegionPoint zoneSamplePoint(GameMap const& map, PlanShape const& shape) {
    switch (shape.shape) {
        case RegionShape::k_circle:
            return RegionPoint{shape.center_x_mm, shape.center_y_mm};
        case RegionShape::k_wall:
            return RegionPoint{(shape.ax_mm + shape.bx_mm) / 2.0,
                               (shape.ay_mm + shape.by_mm) / 2.0};
        case RegionShape::k_polygon:
            break;
    }
    RegionPoint sum{};
    if (shape.point_count == 0) return sum;
    for (std::uint32_t i = 0; i < shape.point_count; ++i) {
        RegionPoint const& p = map.region_points[shape.first_point + i];
        sum.x_mm += p.x_mm;
        sum.y_mm += p.y_mm;
    }
    double const n = static_cast<double>(shape.point_count);
    return RegionPoint{sum.x_mm / n, sum.y_mm / n};
}

/// \brief The height of layer `layer` at (x, y) in mm (layerSurfaceAt).
double layerHeightMm(GameMap const& map, std::size_t layer, double x_mm, double y_mm) {
    return toMillimetersF64(
        layerSurfaceAt(map, layer, milliMetersF64(x_mm), milliMetersF64(y_mm)).height_mm);
}

}  // namespace

std::optional<std::size_t> cutawayLayer(GameMap const& map) {
    std::size_t g = map.spawn_layer.value_or(0);
    if (!map.spawn_zones.empty()) {
        g = 0;
        for (SpawnZone const& zone : map.spawn_zones) {
            RegionPoint const p = zoneSamplePoint(map, zone.footprint);
            double const h = toMillimetersF64(
                spawnSurfaceHeight(map, milliMetersF64(p.x_mm), milliMetersF64(p.y_mm)));
            for (std::size_t layer = 0; layer < map.layers.size(); layer += 2) {
                if (layerHeightMm(map, layer, p.x_mm, p.y_mm) <= h + k_buried_tolerance_mm) {
                    g = std::max(g, layer);
                }
            }
        }
    }
    if (g + 1 >= map.layers.size()) return std::nullopt;
    return g;
}

bool cutawayActive(bool map_select, std::optional<double> override_z_mm, double terrain_top_mm) {
    return map_select || (override_z_mm.has_value() && *override_z_mm > terrain_top_mm);
}

std::vector<bool> structuresHiddenInCutaway(GameMap const& map, std::size_t layer) {
    std::vector<bool> hidden(map.structures.size(), false);
    double const cell_mm = map.cell_size_m * 1000.0;
    auto const steps = [&](double lo, double hi) {
        return std::max(1, static_cast<int>(std::ceil((hi - lo) / cell_mm)));
    };
    for (std::size_t i = 0; i < map.structures.size(); ++i) {
        StructureBounds const b = structureBounds(map.structures[i]);
        int const nx = steps(b.min_mm.x, b.max_mm.x);
        int const ny = steps(b.min_mm.y, b.max_mm.y);
        double ground = -std::numeric_limits<double>::infinity();
        for (int ix = 0; ix <= nx; ++ix) {
            double const x = b.min_mm.x + ix * (b.max_mm.x - b.min_mm.x) / nx;
            for (int iy = 0; iy <= ny; ++iy) {
                double const y = b.min_mm.y + iy * (b.max_mm.y - b.min_mm.y) / ny;
                ground = std::max(ground, layerHeightMm(map, layer, x, y));
            }
        }
        hidden[i] = b.min_mm.z > ground + k_cutaway_touch_mm;
    }
    return hidden;
}

std::vector<bool> featuresHiddenInCutaway(GameMap const& map,
                                          std::vector<bool> const& structures_hidden) {
    std::vector<bool> hidden(map.features.size(), false);
    for (std::size_t i = 0; i < map.features.size(); ++i) {
        MapFeature const& f = map.features[i];
        if (f.structure_count == 0) continue;
        bool all = true;
        for (std::uint32_t k = 0; k < f.structure_count; ++k) {
            if (!structures_hidden[f.first_structure + k]) {
                all = false;
                break;
            }
        }
        hidden[i] = all;
    }
    return hidden;
}

GameMap cutawayWallMap(GameMap const& map, std::size_t layer) {
    GameMap out = map;
    std::erase_if(out.regions, [&](Region const& r) {
        return r.extent != RegionExtent::k_z_span && r.base_layer > layer;
    });
    buildRegionIndex(&out);
    return out;
}

}  // namespace unbound::render3d
