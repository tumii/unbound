#include "src/unbound/render/region_wall_mesh.hpp"

#include <cmath>
#include <cstdint>
#include <optional>

#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"

namespace unbound::render3d {

namespace {

// The visible-face normal for a segment: the loop's own shape-outward normal,
// flipped inward for a k_void region (rock outside, wall faces the interior)
// and left as-is for a k_solid region (rock is the footprint, wall faces out).
void visibleNormal(Region const& region, double shape_nx, double shape_ny, float* out_x,
                   float* out_y) {
    double const sign = region.sign == RegionSign::k_solid ? 1.0 : -1.0;
    *out_x = static_cast<float>(sign * shape_nx);
    *out_y = static_cast<float>(sign * shape_ny);
}

// The height of a k_solid region's own flat/terrain-following cap face (top
// or bottom) at an INTERIOR point (x_mm, y_mm) -- what a cap's fan needs
// beyond the centroid, since regionBoundaryLoop only resolves the span AT
// BOUNDARY vertices. k_layer_gap needs no cap at all (both ends ARE a real
// layer's own surface, already meshed by terrain_mesh) so this only answers
// for k_layer_offset/k_z_span; nullopt there means an out-of-range layer or a
// non-finite height, same as resolveRegionSpan's own invalidity.
//
// This recomputes the vertical-OFFSET arithmetic only (Region's own public
// z_min_mm/z_max_mm/base_layer plus the exported layerSurfaceAt) -- never the
// shape's plan-view boundary curve, which stays exclusively
// world/volume_sample.cpp's (see that file's header: a second implementation
// of the curve is what the region rework deleted).
std::optional<double> capHeightMm(GameMap const& map, Region const& region, double x_mm,
                                  double y_mm, bool top) {
    switch (region.extent) {
        case RegionExtent::k_layer_gap:
            return std::nullopt;
        case RegionExtent::k_layer_offset: {
            if (region.base_layer >= map.layers.size()) return std::nullopt;
            LayerSurface const s = layerSurfaceAt(map, region.base_layer, x_mm * mm, y_mm * mm);
            double const h = s.height_mm.numerical_value_in(mm);
            if (!std::isfinite(h)) return std::nullopt;
            return h + (top ? region.z_max_mm : region.z_min_mm);
        }
        case RegionExtent::k_z_span:
            return top ? region.z_max_mm : region.z_min_mm;
    }
    return std::nullopt;
}

// Whether closing the volume needs a cap on this face at all: a k_layer_gap
// solid's top/bottom already ARE real layer surfaces (terrain_mesh draws
// them); a k_layer_offset bottom resting exactly on its base layer
// (z_min_mm == 0, the ordinary "rises from the floor" case) needs none
// either. Every other solid face is floating and must be closed.
bool needsCap(Region const& region, bool top) {
    if (region.sign != RegionSign::k_solid) return false;
    switch (region.extent) {
        case RegionExtent::k_layer_gap:
            return false;
        case RegionExtent::k_layer_offset:
            return top || region.z_min_mm != 0.0;
        case RegionExtent::k_z_span:
            return true;
    }
    return false;
}

// Fan-triangulates `loop` (already CCW in plan view, regionBoundaryLoop's own
// contract) from its centroid into a horizontal cap at `top`'s resolved
// height, sharing the loop's own vertices (and hence its exact z) with the
// side wall so the cap meets it without a seam. Valid for any convex
// footprint (circle, wall/capsule) -- a concave polygon's fan could wind
// wrong on its reflex corners, the same known gap as polygon clipping
// end-to-end (ISSUE 26-08-03-00).
void addCap(GameMap const& map, Region const& region, std::vector<BoundaryLoopVertex> const& loop,
            bool top, RegionWallMesh* mesh) {
    std::size_t const n = loop.size() - 1;  // unique vertices (loop is closed)
    if (n < 3) return;

    double cx = 0.0, cy = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        cx += loop[i].x_mm.numerical_value_in(mm);
        cy += loop[i].y_mm.numerical_value_in(mm);
    }
    cx /= static_cast<double>(n);
    cy /= static_cast<double>(n);
    std::optional<double> const center_z = capHeightMm(map, region, cx, cy, top);
    if (!center_z.has_value()) return;

    float const nz = top ? 1.0f : -1.0f;
    auto const boundary_z = [&](BoundaryLoopVertex const& p) {
        return (top ? p.z_top_mm : p.z_bottom_mm).numerical_value_in(mm);
    };
    auto const boundary_vertex = [&](BoundaryLoopVertex const& p) {
        TerrainVertex v;
        v.position = {static_cast<float>(p.x_mm.numerical_value_in(mm)),
                      static_cast<float>(p.y_mm.numerical_value_in(mm)),
                      static_cast<float>(boundary_z(p))};
        v.normal = {0.0f, 0.0f, nz};
        return v;
    };
    TerrainVertex center_vertex;
    center_vertex.position = {static_cast<float>(cx), static_cast<float>(cy),
                              static_cast<float>(*center_z)};
    center_vertex.normal = {0.0f, 0.0f, nz};

    for (std::size_t i = 0; i < n; ++i) {
        TerrainVertex const v0 = boundary_vertex(loop[i]);
        TerrainVertex const v1 = boundary_vertex(loop[(i + 1) % n]);
        // CCW winding for the top cap follows the loop's own CCW order
        // directly; the bottom cap (visible from -z) reverses it.
        std::uint32_t const base = static_cast<std::uint32_t>(mesh->vertices.size());
        mesh->vertices.push_back(center_vertex);
        if (top) {
            mesh->vertices.push_back(v0);
            mesh->vertices.push_back(v1);
        } else {
            mesh->vertices.push_back(v1);
            mesh->vertices.push_back(v0);
        }
        mesh->indices.push_back(base + 0);
        mesh->indices.push_back(base + 1);
        mesh->indices.push_back(base + 2);
    }
}

}  // namespace

RegionWallMesh buildRegionWallMesh(GameMap const& map, double arc_length_mm) {
    RegionWallMesh mesh;
    for (Region const& region : map.regions) {
        std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, region, arc_length_mm);
        if (loop.size() < 4) continue;  // unresolvable span somewhere on the boundary

        std::size_t const n = loop.size() - 1;  // unique vertices (loop is closed)
        for (std::size_t i = 0; i < n; ++i) {
            BoundaryLoopVertex const& a = loop[i];
            BoundaryLoopVertex const& b = loop[(i + 1) % n];
            double const a_bottom = a.z_bottom_mm.numerical_value_in(mm);
            double const a_top = a.z_top_mm.numerical_value_in(mm);
            double const b_bottom = b.z_bottom_mm.numerical_value_in(mm);
            double const b_top = b.z_top_mm.numerical_value_in(mm);
            // Each loop vertex's span was resolved AT THAT EXACT point (see
            // regionBoundaryLoop) -- every quad vertex uses ITS OWN endpoint's
            // z, never a value shared/flattened across the segment, so a wall
            // over undulating terrain follows it instead of cutting a flat
            // chord that gaps below the low end or clips above the high one.
            if (!(a_top > a_bottom) || !(b_top > b_bottom)) continue;  // degenerate endpoint span

            // Flat-shaded: both vertices of this quad share one segment normal
            // (the average of the two loop vertices' shape normals, which agree
            // exactly for a circle/wall's own tessellation and differ only at a
            // polygon's authored corners).
            float nx = 0.0f, ny = 0.0f;
            visibleNormal(region, (a.normal_x + b.normal_x) * 0.5, (a.normal_y + b.normal_y) * 0.5,
                          &nx, &ny);

            auto const vertex = [&](BoundaryLoopVertex const& p, double z) {
                TerrainVertex v;
                v.position = {static_cast<float>(p.x_mm.numerical_value_in(mm)),
                              static_cast<float>(p.y_mm.numerical_value_in(mm)),
                              static_cast<float>(z)};
                v.normal = {nx, ny, 0.0f};
                return v;
            };

            // Wound CCW seen from +normal (matches terrain_mesh's wall quad
            // convention). The stored normal flips with Region::sign, so the
            // vertex traversal direction (a->b vs b->a) must flip with it too,
            // or the winding-based front face would disagree with the normal
            // the shading uses.
            std::uint32_t const base = static_cast<std::uint32_t>(mesh.vertices.size());
            if (region.sign == RegionSign::k_solid) {
                mesh.vertices.push_back(vertex(a, a_bottom));
                mesh.vertices.push_back(vertex(b, b_bottom));
                mesh.vertices.push_back(vertex(b, b_top));
                mesh.vertices.push_back(vertex(a, a_top));
            } else {
                mesh.vertices.push_back(vertex(b, b_bottom));
                mesh.vertices.push_back(vertex(a, a_bottom));
                mesh.vertices.push_back(vertex(a, a_top));
                mesh.vertices.push_back(vertex(b, b_top));
            }
            mesh.indices.push_back(base + 0);
            mesh.indices.push_back(base + 1);
            mesh.indices.push_back(base + 2);
            mesh.indices.push_back(base + 0);
            mesh.indices.push_back(base + 2);
            mesh.indices.push_back(base + 3);
        }

        if (needsCap(region, /*top=*/true)) addCap(map, region, loop, true, &mesh);
        if (needsCap(region, /*top=*/false)) addCap(map, region, loop, false, &mesh);
    }
    return mesh;
}

}  // namespace unbound::render3d
