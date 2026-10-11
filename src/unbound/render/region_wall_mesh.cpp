#include "src/unbound/render/region_wall_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <vector>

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

// One wall quad of a region: corners 0 and 1 on the bottom rim, 2 and 3 on the top rim, wound
// CCW seen from the visible face; corners 0 and 3 share one loop vertex, 1 and 2 the other.
// `along_mm` is each corner's loop vertex's distance along the loop from its first vertex.
struct WallQuad {
    std::array<std::array<float, 3>, 4> position{};
    std::array<double, 4> along_mm{};
    float nx = 0.0f;
    float ny = 0.0f;
};

// One cap fan triangle: corner 0 the loop's centroid, 1-2 the boundary edge, wound CCW seen from
// the cap's normal (0, 0, nz).
struct CapTriangle {
    std::array<std::array<float, 3>, 3> position{};
    float nz = 1.0f;
};

/// \brief The loop vertex p in plan view at height z, as a float world position (mm).
std::array<float, 3> loopPoint(BoundaryLoopVertex const& p, double z) {
    return {static_cast<float>(p.x_mm.numerical_value_in(mm)),
            static_cast<float>(p.y_mm.numerical_value_in(mm)), static_cast<float>(z)};
}

// Fan-triangulates `loop` (already CCW in plan view, regionBoundaryLoop's own
// contract) from its centroid into a horizontal cap at `top`'s resolved
// height, sharing the loop's own vertices (and hence its exact z) with the
// side wall so the cap meets it without a seam. Valid for any convex
// footprint (circle, wall/capsule) -- a concave polygon's fan could wind
// wrong on its reflex corners, the same known gap as polygon clipping
// end-to-end (ISSUE 26-08-03-00).
template <typename TriFn>
void emitCap(GameMap const& map, Region const& region, std::vector<BoundaryLoopVertex> const& loop,
             bool top, TriFn&& on_triangle) {
    std::size_t const n = loop.size() - 1;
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

    auto const boundary_point = [&](BoundaryLoopVertex const& p) {
        return loopPoint(p, (top ? p.z_top_mm : p.z_bottom_mm).numerical_value_in(mm));
    };
    std::array<float, 3> const center = {static_cast<float>(cx), static_cast<float>(cy),
                                         static_cast<float>(*center_z)};

    for (std::size_t i = 0; i < n; ++i) {
        std::array<float, 3> const v0 = boundary_point(loop[i]);
        std::array<float, 3> const v1 = boundary_point(loop[(i + 1) % n]);
        // CCW winding for the top cap follows the loop's own CCW order
        // directly; the bottom cap (visible from -z) reverses it.
        CapTriangle t;
        t.nz = top ? 1.0f : -1.0f;
        t.position = top ? std::array{center, v0, v1} : std::array{center, v1, v0};
        on_triangle(t);
    }
}

// Every face of one region's walls and caps, in emission order: one WallQuad per non-degenerate
// loop segment, then the top cap's triangles, then the bottom cap's (each when needsCap).
// `loop` is closed (last vertex == first), so it has loop.size() - 1 unique vertices.
template <typename QuadFn, typename TriFn>
// ISSUE 26-10-11-13 Polygon region walls shaded with the next edge's normal
void emitRegionFaces(GameMap const& map, Region const& region,
                     std::vector<BoundaryLoopVertex> const& loop, QuadFn&& on_quad,
                     TriFn&& on_triangle) {
    std::size_t const n = loop.size() - 1;
    std::vector<double> along(n + 1, 0.0);
    for (std::size_t i = 0; i < n; ++i) {
        double const dx = (loop[i + 1].x_mm - loop[i].x_mm).numerical_value_in(mm);
        double const dy = (loop[i + 1].y_mm - loop[i].y_mm).numerical_value_in(mm);
        along[i + 1] = along[i] + std::hypot(dx, dy);
    }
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
        WallQuad q;
        visibleNormal(region, (a.normal_x + b.normal_x) * 0.5, (a.normal_y + b.normal_y) * 0.5,
                      &q.nx, &q.ny);

        // Wound CCW seen from +normal (matches terrain_mesh's wall quad
        // convention). The stored normal flips with Region::sign, so the
        // vertex traversal direction (a->b vs b->a) must flip with it too,
        // or the winding-based front face would disagree with the normal
        // the shading uses.
        if (region.sign == RegionSign::k_solid) {
            q.position = {loopPoint(a, a_bottom), loopPoint(b, b_bottom), loopPoint(b, b_top),
                          loopPoint(a, a_top)};
            q.along_mm = {along[i], along[i + 1], along[i + 1], along[i]};
        } else {
            q.position = {loopPoint(b, b_bottom), loopPoint(a, a_bottom), loopPoint(a, a_top),
                          loopPoint(b, b_top)};
            q.along_mm = {along[i + 1], along[i], along[i], along[i + 1]};
        }
        on_quad(q);
    }

    if (needsCap(region, true)) emitCap(map, region, loop, true, on_triangle);
    if (needsCap(region, false)) emitCap(map, region, loop, false, on_triangle);
}

// Perpendicular distance (mm) from `p` to the line through `a` and `b`.
float distanceToLine(std::array<float, 3> const& p, std::array<float, 3> const& a,
                     std::array<float, 3> const& b) {
    double const ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2];
    double const wx = p[0] - a[0], wy = p[1] - a[1], wz = p[2] - a[2];
    double const cx = uy * wz - uz * wy;
    double const cy = uz * wx - ux * wz;
    double const cz = ux * wy - uy * wx;
    double const len = std::sqrt(ux * ux + uy * uy + uz * uz);
    if (!(len > 0.0)) return static_cast<float>(std::sqrt(wx * wx + wy * wy + wz * wz));
    return static_cast<float>(std::sqrt(cx * cx + cy * cy + cz * cz) / len);
}

}  // namespace

RegionWallMesh buildRegionWallMesh(GameMap const& map, double arc_length_mm) {
    RegionWallMesh mesh;
    for (Region const& region : map.regions) {
        if (region.style.has_value()) continue;
        std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, region, arc_length_mm);
        if (loop.size() < 4) continue;

        auto const on_quad = [&](WallQuad const& q) {
            std::uint32_t const base = static_cast<std::uint32_t>(mesh.vertices.size());
            for (std::array<float, 3> const& p : q.position) {
                mesh.vertices.push_back(TerrainVertex{.position = p, .normal = {q.nx, q.ny, 0.0f}});
            }
            for (std::uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u}) mesh.indices.push_back(base + k);
        };
        auto const on_triangle = [&](CapTriangle const& t) {
            std::uint32_t const base = static_cast<std::uint32_t>(mesh.vertices.size());
            for (std::array<float, 3> const& p : t.position) {
                mesh.vertices.push_back(TerrainVertex{.position = p, .normal = {0.0f, 0.0f, t.nz}});
            }
            for (std::uint32_t k : {0u, 1u, 2u}) mesh.indices.push_back(base + k);
        };
        emitRegionFaces(map, region, loop, on_quad, on_triangle);
    }
    return mesh;
}

StructureMesh buildStyledRegionWallMesh(GameMap const& map, double arc_length_mm) {
    StructureMesh mesh;
    for (Region const& region : map.regions) {
        if (!region.style.has_value()) continue;
        std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, region, arc_length_mm);
        if (loop.size() < 4) continue;

        double lowest_z = std::numeric_limits<double>::infinity();
        double cx = 0.0, cy = 0.0;
        std::size_t const n = loop.size() - 1;
        for (std::size_t i = 0; i < n; ++i) {
            lowest_z = std::min(lowest_z, loop[i].z_bottom_mm.numerical_value_in(mm));
            cx += loop[i].x_mm.numerical_value_in(mm);
            cy += loop[i].y_mm.numerical_value_in(mm);
        }
        cx /= static_cast<double>(n);
        cy /= static_cast<double>(n);

        std::uint32_t const first_index = static_cast<std::uint32_t>(mesh.indices.size());
        auto const on_quad = [&](WallQuad const& q) {
            std::uint32_t const base = static_cast<std::uint32_t>(mesh.vertices.size());
            for (std::size_t k = 0; k < 4; ++k) {
                std::array<float, 3> const& p = q.position[k];
                StructureVertex v;
                v.position = p;
                v.normal = {q.nx, q.ny, 0.0f};
                v.local_position = {static_cast<float>(q.along_mm[k]), 0.0f,
                                    static_cast<float>(p[2] - lowest_z)};
                v.edge_mm = {distanceToLine(p, q.position[0], q.position[1]),
                             distanceToLine(p, q.position[3], q.position[2]), k_no_edge_mm,
                             k_no_edge_mm};
                mesh.vertices.push_back(v);
            }
            for (std::uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u}) mesh.indices.push_back(base + k);
        };
        auto const on_triangle = [&](CapTriangle const& t) {
            std::uint32_t const base = static_cast<std::uint32_t>(mesh.vertices.size());
            for (std::array<float, 3> const& p : t.position) {
                StructureVertex v;
                v.position = p;
                v.normal = {0.0f, 0.0f, t.nz};
                v.local_position = {static_cast<float>(p[0] - cx), static_cast<float>(p[1] - cy),
                                    static_cast<float>(p[2] - lowest_z)};
                v.edge_mm = {distanceToLine(p, t.position[1], t.position[2]), k_no_edge_mm,
                             k_no_edge_mm, k_no_edge_mm};
                mesh.vertices.push_back(v);
            }
            for (std::uint32_t k : {0u, 1u, 2u}) mesh.indices.push_back(base + k);
        };
        emitRegionFaces(map, region, loop, on_quad, on_triangle);
        mesh.batches.push_back(StructureBatch{
            .first_index = first_index,
            .index_count = static_cast<std::uint32_t>(mesh.indices.size()) - first_index,
            .style = *region.style,
        });
    }
    return mesh;
}

}  // namespace unbound::render3d
