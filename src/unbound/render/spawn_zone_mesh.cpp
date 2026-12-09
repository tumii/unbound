/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/spawn_zone_mesh.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "src/unbound/world/volume_sample.hpp"

namespace unbound::render3d {

namespace {

// A zone's bare footprint carried into the ONE tessellator, which speaks
// Region. The carrier is a k_z_span region that names no layer, so its loop
// is the footprint's own curve and vertices, never resampled onto a terrain;
// the nominal millimetre span only lets every vertex resolve. Only x/y are
// read back out -- the draped height comes from spawnSurfaceHeight below, the
// surface a spawn stands on and the spawn markers sit on.
[[nodiscard]] Region footprintCarrier(PlanShape const& shape) {
    Region r;
    setPlanShape(&r, shape);
    r.sign = RegionSign::k_solid;
    r.extent = RegionExtent::k_z_span;
    r.z_min_mm = 0.0;
    r.z_max_mm = 1.0;
    return r;
}

/// \brief The height and normal of `map`'s spawn layer (`map.spawn_layer`, or 0 when absent) at
///   (x, y): `sampleGround` for layer 0, `layerSurfaceAt` otherwise -- the ground candidate
///   `spawnSurfaceHeight` starts from.
[[nodiscard]] GroundSample spawnLayerSample(GameMap const& map, double x_mm, double y_mm) {
    std::uint32_t const layer = map.spawn_layer.value_or(0);
    if (layer == 0) return sampleGround(map, milliMetersF64(x_mm), milliMetersF64(y_mm));
    LayerSurface const surface =
        layerSurfaceAt(map, layer, milliMetersF64(x_mm), milliMetersF64(y_mm));
    return GroundSample{.height_mm = surface.height_mm,
                        .normal_x = surface.normal_x,
                        .normal_y = surface.normal_y,
                        .normal_z = surface.normal_z};
}

/// \brief A fill vertex at the surface a spawn at (x, y) stands on, lifted by `lift_mm`; the spawn
///   layer's normal where that surface is the spawn layer's own (`spawnLayerSample`), straight up
///   elsewhere.
[[nodiscard]] TerrainVertex surfaceVertex(GameMap const& map, double x_mm, double y_mm,
                                          double lift_mm) {
    GroundSample const g = spawnLayerSample(map, x_mm, y_mm);
    double const surface_mm =
        toMillimetersF64(spawnSurfaceHeight(map, milliMetersF64(x_mm), milliMetersF64(y_mm)));
    TerrainVertex v;
    v.position = {static_cast<float>(x_mm), static_cast<float>(y_mm),
                  static_cast<float>(surface_mm + lift_mm)};
    if (std::abs(surface_mm - toMillimetersF64(g.height_mm)) <= k_buried_tolerance_mm) {
        v.normal = {static_cast<float>(g.normal_x), static_cast<float>(g.normal_y),
                    static_cast<float>(g.normal_z)};
    } else {
        v.normal = {0.0F, 0.0F, 1.0F};
    }
    return v;
}

}  // namespace

// ISSUE 26-09-21-02 Fix 3D picker zone fill and visual taste leftovers
std::vector<SpawnZoneFill> buildSpawnZoneFills(GameMap const& map, double arc_length_mm,
                                               int radial_rings, double lift_mm) {
    int const rings = std::max(1, radial_rings);
    std::vector<SpawnZoneFill> fills;
    for (std::size_t zi = 0; zi < map.spawn_zones.size(); ++zi) {
        SpawnZone const& zone = map.spawn_zones[zi];
        Region const carrier = footprintCarrier(zone.footprint);
        std::vector<BoundaryLoopVertex> const loop =
            regionBoundaryLoop(map, carrier, arc_length_mm);
        if (loop.size() < 4) continue;          // degenerate footprint: nothing to draw
        std::size_t const n = loop.size() - 1;  // unique vertices (the loop is closed)

        SpawnZoneFill fill;
        fill.team_id = effectiveSpawnZoneTeam(map, {}, zi);
        fill.zone_index = zi;

        auto const px = [&](std::size_t i) { return toMillimetersF64(loop[i].x_mm); };
        auto const py = [&](std::size_t i) { return toMillimetersF64(loop[i].y_mm); };

        double cx = 0.0;
        double cy = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            cx += px(i);
            cy += py(i);
        }
        cx /= static_cast<double>(n);
        cy /= static_cast<double>(n);

        // Vertex 0 is the centroid; then `rings` rings of n vertices each,
        // walking centroid -> boundary, every one placed on the spawn surface.
        fill.vertices.reserve(1 + static_cast<std::size_t>(rings) * n);
        fill.vertices.push_back(surfaceVertex(map, cx, cy, lift_mm));
        for (int r = 1; r <= rings; ++r) {
            double const t = static_cast<double>(r) / rings;
            for (std::size_t i = 0; i < n; ++i) {
                fill.vertices.push_back(
                    surfaceVertex(map, cx + (px(i) - cx) * t, cy + (py(i) - cy) * t, lift_mm));
            }
        }

        auto const ring_base = [n](int r) {
            return 1u + static_cast<std::uint32_t>(r - 1) * static_cast<std::uint32_t>(n);
        };
        // Inner fan (centroid -> ring 1), then a quad band per ring pair. The
        // boundary loop is CCW in plan view (regionBoundaryLoop's contract), so
        // walking centroid -> outward in loop order winds every triangle CCW
        // seen from +z -- the same convention terrain_mesh uses for ground.
        for (std::size_t i = 0; i < n; ++i) {
            fill.indices.push_back(0);
            fill.indices.push_back(ring_base(1) + static_cast<std::uint32_t>(i));
            fill.indices.push_back(ring_base(1) + static_cast<std::uint32_t>((i + 1) % n));
        }
        for (int r = 1; r < rings; ++r) {
            std::uint32_t const inner = ring_base(r);
            std::uint32_t const outer = ring_base(r + 1);
            for (std::size_t i = 0; i < n; ++i) {
                std::uint32_t const a = static_cast<std::uint32_t>(i);
                std::uint32_t const b = static_cast<std::uint32_t>((i + 1) % n);
                fill.indices.push_back(inner + a);
                fill.indices.push_back(outer + a);
                fill.indices.push_back(outer + b);
                fill.indices.push_back(inner + a);
                fill.indices.push_back(outer + b);
                fill.indices.push_back(inner + b);
            }
        }

        fill.boundary_xy_mm.reserve(loop.size());
        for (std::size_t i = 0; i < loop.size(); ++i) {
            fill.boundary_xy_mm.push_back({px(i), py(i)});
        }

        fills.push_back(std::move(fill));
    }
    return fills;
}

}  // namespace unbound::render3d
