#include "src/unbound/render/terrain_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

#include "src/unbound/world/region.hpp"
#include "src/unbound/world/terrain_square.hpp"
#include "src/unbound/world/volume_sample.hpp"

namespace unbound::render3d {

namespace {

static_assert(sizeof(TerrainVertex) == 6 * sizeof(float),
              "TerrainVertex must be a tightly packed 6-float interleaved layout");
static_assert(std::is_standard_layout_v<TerrainVertex>);

// No vertex was emitted for this lattice point (a hole, or a non-finite
// height); every quad touching it is dropped.
constexpr std::uint32_t k_no_vertex = std::numeric_limits<std::uint32_t>::max();

// Two layers are allowed to touch -- that is how a cavern closes -- and where
// they do, the upper one's quad is the lower one's quad, vertex for vertex. Both
// drawn, they z-fight. This is the height difference below which a lattice point
// counts as shared; a float height in metres carries far more precision than
// this over any map extent, so nothing genuinely separate is swallowed.
constexpr float k_coincident_height_m = 1e-4F;

// A region boundary loop's arc-length tessellation for surface clipping and
// the wall extrusion (region_wall_mesh.cpp uses this same value): fine enough
// relative to typical map cell sizes (2-4 m) that a straddling cell's boundary
// crossing is almost always a single simple entry/exit pair.
constexpr double k_region_arc_length_mm = 300.0;

// An empty kind vector means the layer is all surface (see MapLayer).
CellKind cellKind(MapLayer const& layer, std::size_t cell) {
    return cell < layer.kinds.size() ? layer.kinds[cell] : CellKind::k_surface;
}

void growBounds(TerrainVertex const& v, float* min_x, float* max_x, float* min_y, float* max_y) {
    *min_x = std::min(*min_x, v.position[0]);
    *max_x = std::max(*max_x, v.position[0]);
    *min_y = std::min(*min_y, v.position[1]);
    *max_y = std::max(*max_y, v.position[1]);
}

std::uint32_t numChunks(std::uint32_t total_cells, std::uint32_t cells_per_chunk) {
    return (total_cells + cells_per_chunk - 1) / cells_per_chunk;
}

// Pushes the two triangles for one whole (unclipped) cell whose four corner
// vertex indices are `idx` (bl, br, tr, tl order, matching corners[]'s own
// convention throughout this file) and whose corner heights are `corner_z`
// in the same order, splitting on the least-deviation diagonal
// (world/terrain_square.hpp)
// instead of a fixed bl-tr diagonal. Both diagonals keep the file's CCW-
// from-+z winding convention. terrainSquareSplit45 only compares relative
// deviation, so `corner_z` may be in any consistent unit -- callers that can
// (buildTerrainChunks' fast path) pass the SAME raw heights_m samples the
// sim's layerSurfaceAt/sampleGround compare, unrounded by the float-mm
// conversion, so a near-tie deviation can never pick a different diagonal
// here than in the sim for the same grid cell.
void pushCellDiagonalTriangles(std::array<std::uint32_t, 4> const& idx,
                               std::array<double, 4> const& corner_z,
                               std::vector<std::uint32_t>* indices) {
    bool const split45 = terrainSquareSplit45(corner_z[0], corner_z[1], corner_z[3], corner_z[2]);
    if (split45) {
        indices->push_back(idx[0]);
        indices->push_back(idx[1]);
        indices->push_back(idx[2]);
        indices->push_back(idx[0]);
        indices->push_back(idx[2]);
        indices->push_back(idx[3]);
    } else {
        indices->push_back(idx[0]);
        indices->push_back(idx[1]);
        indices->push_back(idx[3]);
        indices->push_back(idx[1]);
        indices->push_back(idx[2]);
        indices->push_back(idx[3]);
    }
}

// --- Region surface clipping -------------------------------------------------

// A void, layer_gap region carves a hole in both slab faces it connects. One
// entry per (layer, region) pair that clips that layer.
struct LayerClip {
    Region const* region = nullptr;
    std::vector<BoundaryLoopVertex> loop;  // closed (front == back); empty if unresolvable
};

std::vector<std::vector<LayerClip>> buildLayerClips(GameMap const& map) {
    std::vector<std::vector<LayerClip>> clips(map.layers.size());
    for (Region const& r : map.regions) {
        if (r.sign != RegionSign::k_void || r.extent != RegionExtent::k_layer_gap) continue;
        std::size_t const lo = r.base_layer;
        std::size_t const hi = lo + 1;
        if (hi >= map.layers.size()) continue;
        std::vector<BoundaryLoopVertex> loop = regionBoundaryLoop(map, r, k_region_arc_length_mm);
        if (loop.size() < 4) continue;  // unresolvable span somewhere on the loop
        LayerClip clip{&r, std::move(loop)};
        clips[lo].push_back(clip);
        clips[hi].push_back(clip);
    }
    return clips;
}

struct XY {
    double x = 0.0;
    double y = 0.0;
};

// Standard Liang-Barsky: the parameter sub-range of segment p0->p1 lying
// inside [xlo,xhi]x[ylo,yhi]. `valid` is false when the segment misses the
// box entirely.
struct BoxClipRange {
    bool valid = false;
    double t0 = 0.0;
    double t1 = 1.0;
};

BoxClipRange clipSegmentToBox(XY p0, XY p1, double xlo, double xhi, double ylo, double yhi) {
    double t0 = 0.0, t1 = 1.0;
    double const dx = p1.x - p0.x, dy = p1.y - p0.y;
    auto const clip = [&](double p, double q) {
        if (std::abs(p) < 1e-9) return q >= 0.0;
        double const r = q / p;
        if (p < 0.0) {
            if (r > t1) return false;
            if (r > t0) t0 = r;
        } else {
            if (r < t0) return false;
            if (r < t1) t1 = r;
        }
        return true;
    };
    if (!clip(-dx, p0.x - xlo)) return {};
    if (!clip(dx, xhi - p0.x)) return {};
    if (!clip(-dy, p0.y - ylo)) return {};
    if (!clip(dy, yhi - p0.y)) return {};
    if (t0 > t1) return {};
    return {true, t0, t1};
}

// This cell's perimeter parameter (in [0, 4)) for a point known to lie exactly
// on its boundary: 0..1 south edge, 1..2 east, 2..3 north, 3..4 west (CCW).
// -1 if the point is not on the boundary (a caller bug, never a valid clip).
double perimeterParam(double x, double y, double x0, double x1, double y0, double y1) {
    constexpr double k_eps = 1e-6;
    double const w = std::max(x1 - x0, 1e-9);
    double const h = std::max(y1 - y0, 1e-9);
    if (std::abs(y - y0) < k_eps && x >= x0 - k_eps && x <= x1 + k_eps) return (x - x0) / w;
    if (std::abs(x - x1) < k_eps && y >= y0 - k_eps && y <= y1 + k_eps) return 1.0 + (y - y0) / h;
    if (std::abs(y - y1) < k_eps && x >= x0 - k_eps && x <= x1 + k_eps) return 2.0 + (x1 - x) / w;
    if (std::abs(x - x0) < k_eps && y >= y0 - k_eps && y <= y1 + k_eps) return 3.0 + (y1 - y) / h;
    return -1.0;
}

TerrainVertex vertexAt(GameMap const& map, std::size_t layer_index, double x_mm, double y_mm) {
    LayerSurface const s = layerSurfaceAt(map, layer_index, x_mm * mm, y_mm * mm);
    TerrainVertex v;
    v.position = {static_cast<float>(x_mm), static_cast<float>(y_mm),
                  static_cast<float>(s.height_mm.numerical_value_in(mm))};
    v.normal = {static_cast<float>(s.normal_x), static_cast<float>(s.normal_y),
                static_cast<float>(s.normal_z)};
    return v;
}

// A point known (via `perimeterParam`) to lie exactly on the cell's own
// straight edge `s` in [0,4): linear interpolation between that edge's two
// corner vertices, position AND height/normal alike. This is deliberately
// NOT the true sampled surface height at that (x, y) -- it is what an
// UNCLIPPED neighbour cell sharing that same edge draws (a plain straight
// edge between the same two corners), and GPU rasterization of that
// neighbour's triangle produces exactly this linear blend at every point
// along it. Using the true surface height here instead would put this
// clipped cell's edge at a different height than the neighbour's for any
// curved (non-planar) surface, cracking the mesh open along the seam -- a
// crack invisible on a flat fixture and only areas or watertightness catch.
TerrainVertex edgeLerpVertex(std::array<TerrainVertex, 4> const& corners, double s) {
    int const edge = static_cast<int>(std::floor(s)) & 3;
    double const t = s - std::floor(s);
    TerrainVertex const& a = corners[static_cast<std::size_t>(edge)];
    TerrainVertex const& b = corners[static_cast<std::size_t>((edge + 1) & 3)];
    TerrainVertex out;
    for (int c = 0; c < 3; ++c) {
        out.position[static_cast<std::size_t>(c)] = static_cast<float>(
            a.position[static_cast<std::size_t>(c)] +
            (b.position[static_cast<std::size_t>(c)] - a.position[static_cast<std::size_t>(c)]) *
                t);
        out.normal[static_cast<std::size_t>(c)] = static_cast<float>(
            a.normal[static_cast<std::size_t>(c)] +
            (b.normal[static_cast<std::size_t>(c)] - a.normal[static_cast<std::size_t>(c)]) * t);
    }
    return out;
}

// Clips a straddling cell's quad against `clip`'s boundary loop, detouring
// through the loop's OWN vertices (region_wall_mesh's wall extrudes the same
// ones) wherever the walk crosses the boundary, instead of a straight chord.
// A cell with no loop vertex inside, crossed by exactly one loop edge, is
// clipped along that edge (an empty run between the two crossings).
// Returns nullopt when the loop's crossing pattern through this cell is not a
// single simple entry/exit run -- ambiguous at this cell/tessellation size --
// so the caller can fall back to the coarse whole-cell test.
std::optional<std::vector<TerrainVertex>> clipCellAgainstLoop(
    GameMap const& map, std::size_t layer_index, LayerClip const& clip,
    std::array<TerrainVertex, 4> const& corners, std::array<bool, 4> const& corner_inside,
    double x0, double x1, double y0, double y1) {
    std::vector<BoundaryLoopVertex> const& loop = clip.loop;
    std::size_t const n = loop.size() - 1;  // unique vertex count (loop is closed)
    auto const loop_xy = [&](std::size_t i) {
        return XY{loop[i].x_mm.numerical_value_in(mm), loop[i].y_mm.numerical_value_in(mm)};
    };
    auto const inside_box = [&](XY p) {
        constexpr double k_eps = 1e-6;
        return p.x >= x0 - k_eps && p.x <= x1 + k_eps && p.y >= y0 - k_eps && p.y <= y1 + k_eps;
    };

    std::vector<bool> vin(n);
    for (std::size_t i = 0; i < n; ++i) vin[i] = inside_box(loop_xy(i));

    std::size_t start_scan = n;
    for (std::size_t i = 0; i < n; ++i) {
        if (!vin[i]) {
            start_scan = i;
            break;
        }
    }
    if (start_scan == n) return std::nullopt;  // every loop vertex inside the box: ambiguous

    std::vector<std::pair<std::size_t, std::size_t>> runs;
    std::size_t i = start_scan;
    std::size_t visited = 0;
    while (visited < n) {
        while (!vin[i] && visited < n) {
            i = (i + 1) % n;
            ++visited;
        }
        if (visited >= n) break;
        std::size_t const run_start = i;
        while (vin[i] && visited < n) {
            i = (i + 1) % n;
            ++visited;
        }
        std::size_t const run_end = (i + n - 1) % n;
        runs.emplace_back(run_start, run_end);
    }
    if (runs.size() > 1) return std::nullopt;  // multiple bites through one cell: bail

    bool const has_run = runs.size() == 1;
    std::size_t run_start = 0;
    std::size_t run_end = 0;
    XY entry_pt{};
    XY exit_pt{};
    if (has_run) {
        run_start = runs[0].first;
        run_end = runs[0].second;
        std::size_t const prev_idx = (run_start + n - 1) % n;
        std::size_t const next_idx = (run_end + 1) % n;

        BoxClipRange const enter =
            clipSegmentToBox(loop_xy(prev_idx), loop_xy(run_start), x0, x1, y0, y1);
        BoxClipRange const exit =
            clipSegmentToBox(loop_xy(run_end), loop_xy(next_idx), x0, x1, y0, y1);
        if (!enter.valid || !exit.valid) return std::nullopt;

        XY const p_prev = loop_xy(prev_idx), p_enter = loop_xy(run_start);
        XY const p_exit = loop_xy(run_end), p_next = loop_xy(next_idx);
        entry_pt = {p_prev.x + (p_enter.x - p_prev.x) * enter.t0,
                    p_prev.y + (p_enter.y - p_prev.y) * enter.t0};
        exit_pt = {p_exit.x + (p_next.x - p_exit.x) * exit.t1,
                   p_exit.y + (p_next.y - p_exit.y) * exit.t1};
    } else {
        // No loop vertex in the box: exactly one loop edge through the box's
        // interior is a straight chord of the true boundary here, so the cell
        // is clipped along it with an empty block between the two crossings.
        std::size_t crossing_edges = 0;
        for (std::size_t k = 0; k < n; ++k) {
            XY const a = loop_xy(k), b = loop_xy((k + 1) % n);
            BoxClipRange const r = clipSegmentToBox(a, b, x0, x1, y0, y1);
            if (!r.valid || !(r.t0 < r.t1)) continue;
            if (++crossing_edges > 1) return std::nullopt;
            entry_pt = {a.x + (b.x - a.x) * r.t0, a.y + (b.y - a.y) * r.t0};
            exit_pt = {a.x + (b.x - a.x) * r.t1, a.y + (b.y - a.y) * r.t1};
        }
        if (crossing_edges != 1) return std::nullopt;
    }

    double const s_entry = perimeterParam(entry_pt.x, entry_pt.y, x0, x1, y0, y1);
    double const s_exit = perimeterParam(exit_pt.x, exit_pt.y, x0, x1, y0, y1);
    if (s_entry < 0.0 || s_exit < 0.0) return std::nullopt;

    // entry_pt sits next to run_start, exit_pt next to run_end, but the
    // loop's OWN forward (run_start -> run_end) direction is CCW around the
    // region's own shape -- correct for a hole's own interior, but the
    // OPPOSITE handedness from what this cell's kept (non-hole) polygon
    // needs along the shared arc (a hole spliced into an outer boundary must
    // read backward relative to its own CCW, same convention polygon-with-
    // hole tessellation always uses). Splicing the arc in its forward
    // direction on the wrong side of the entry/exit pair folds the polygon
    // back on itself -- same total (shoelace) area, since the fold's two
    // triangle sets cancel, but wound backward locally, which is exactly the
    // "missing triangle" backface cull.
    //
    // Which side is "wrong" depends on where the excluded corners actually
    // are, not just which of s_entry/s_exit is numerically smaller: the
    // excluded run can straddle the box's own s=0 seam (a corner near s=0
    // excluded together with one near s=3), in which case the gap is the
    // WRAPAROUND arc past the highest kept corner, not the direct
    // [s_lo, s_hi] interval. Locate the gap by checking which excluded
    // corner, if any, actually falls strictly inside the direct interval.
    double const s_lo = std::min(s_entry, s_exit);
    double const s_hi = std::max(s_entry, s_exit);
    bool gap_is_direct = false;
    for (int c = 0; c < 4; ++c) {
        if (corner_inside[static_cast<std::size_t>(c)] && static_cast<double>(c) > s_lo &&
            static_cast<double>(c) < s_hi) {
            gap_is_direct = true;
            break;
        }
    }
    // Direct gap: splice from the lower crossing to the higher one. Wraparound
    // gap: splice from the higher crossing to the lower one (closing past the
    // marker list's own wrap from its last entry back to its first).
    bool const reversed = gap_is_direct ? (s_exit < s_entry) : (s_exit >= s_entry);
    double const block_key = gap_is_direct ? s_lo : s_hi;

    // Marker list: kept corners at their fixed s in {0,1,2,3}, plus one block
    // (the loop's own in-box run between the two box-edge crossings) at
    // whichever crossing comes first walking the box CCW.
    struct Marker {
        double s = 0.0;
        bool is_block = false;
    };
    std::vector<Marker> markers;
    for (int c = 0; c < 4; ++c) {
        if (!corner_inside[static_cast<std::size_t>(c)])
            markers.push_back({static_cast<double>(c), false});
    }
    markers.push_back({block_key, true});
    std::stable_sort(markers.begin(), markers.end(),
                     [](Marker const& a, Marker const& b) { return a.s < b.s; });

    std::vector<TerrainVertex> out;
    out.reserve(4 + (run_end + n - run_start) % n + 3);
    std::array<TerrainVertex, 4> const corner_vertex = {corners[0], corners[1], corners[2],
                                                        corners[3]};
    for (Marker const& m : markers) {
        if (!m.is_block) {
            out.push_back(corner_vertex[static_cast<std::size_t>(m.s)]);
            continue;
        }
        if (!reversed) {
            out.push_back(edgeLerpVertex(corners, s_entry));
            for (std::size_t k = run_start; has_run; k = (k + 1) % n) {
                XY const p = loop_xy(k);
                out.push_back(vertexAt(map, layer_index, p.x, p.y));
                if (k == run_end) break;
            }
            out.push_back(edgeLerpVertex(corners, s_exit));
        } else {
            out.push_back(edgeLerpVertex(corners, s_exit));
            for (std::size_t k = run_end; has_run; k = (k + n - 1) % n) {
                XY const p = loop_xy(k);
                out.push_back(vertexAt(map, layer_index, p.x, p.y));
                if (k == run_start) break;
            }
            out.push_back(edgeLerpVertex(corners, s_entry));
        }
    }
    if (out.size() < 3) return std::nullopt;

    // The box's own corners are listed CCW (see the corners[] comment at the
    // call site), but splicing in the loop's own run -- always walked in the
    // loop's own forward/CCW-around-ITS-shape order, the direction
    // region_wall_mesh needs for the wall's normal -- does not always keep
    // the SPLICED polygon's own net winding CCW: which corners survive versus
    // which arc direction gets stitched in depends on the straddling
    // pattern, and can go either way. Rather than re-derive the sign
    // analytically per shape, measure it: a polygon with negative XY signed
    // area is wound CW, so reverse it. This is what a fixed-vertex/centroid
    // fan needs to emit consistently CCW (up-facing, matching the stored
    // normal) triangles -- its own winding, independent of area, is what a
    // backface cull sees.
    double signed_area2 = 0.0;
    for (std::size_t i = 0; i < out.size(); ++i) {
        TerrainVertex const& a = out[i];
        TerrainVertex const& b = out[(i + 1) % out.size()];
        signed_area2 += a.position[0] * b.position[1] - b.position[0] * a.position[1];
    }
    if (signed_area2 < 0.0) std::reverse(out.begin(), out.end());
    return out;
}

// Ear-clip triangulation of a simple CCW polygon (indices into `poly`,
// triples ready to offset by a vertex base). A clipped cell's kept region can
// be CONCAVE -- a thin crescent when the loop's bite is deep -- so neither a
// fixed-vertex nor a centroid fan is safe: both can pick an apex that is
// locally reflex against some edge, flipping that triangle's winding even
// though the whole polygon's net (shoelace) area is positive. Ear-clipping is
// the general correct answer and this polygon is always small (a handful to
// a few dozen vertices), so its O(n^2) cost is a non-issue run once per map
// load. Falls back to a plain fan for a polygon this fails to fully reduce
// (should not happen for a simple polygon; fails closed rather than dropping
// triangles).
std::vector<std::array<std::size_t, 3>> earClipTriangulate(std::vector<TerrainVertex> const& poly) {
    std::size_t const n = poly.size();
    std::vector<std::array<std::size_t, 3>> tris;
    if (n < 3) return tris;

    auto const cross2 = [&](std::size_t a, std::size_t b, std::size_t c) {
        double const ux = poly[b].position[0] - poly[a].position[0];
        double const uy = poly[b].position[1] - poly[a].position[1];
        double const vx = poly[c].position[0] - poly[a].position[0];
        double const vy = poly[c].position[1] - poly[a].position[1];
        return ux * vy - uy * vx;
    };
    auto const point_in_tri = [&](std::size_t p, std::size_t a, std::size_t b, std::size_t c) {
        double const d1 = cross2(a, b, p);
        double const d2 = cross2(b, c, p);
        double const d3 = cross2(c, a, p);
        bool const has_neg = (d1 < 0.0) || (d2 < 0.0) || (d3 < 0.0);
        bool const has_pos = (d1 > 0.0) || (d2 > 0.0) || (d3 > 0.0);
        return !(has_neg && has_pos);
    };

    std::vector<std::size_t> idx(n);
    for (std::size_t i = 0; i < n; ++i) idx[i] = i;

    std::size_t guard = 0;
    while (idx.size() > 3 && guard++ < n * n + 16) {
        std::size_t const m = idx.size();
        bool clipped_one = false;
        for (std::size_t i = 0; i < m; ++i) {
            std::size_t const iprev = idx[(i + m - 1) % m];
            std::size_t const icur = idx[i];
            std::size_t const inext = idx[(i + 1) % m];
            if (cross2(iprev, icur, inext) <= 1e-9) continue;  // reflex/degenerate at icur
            bool any_inside = false;
            for (std::size_t k = 0; k < m && !any_inside; ++k) {
                std::size_t const pk = idx[k];
                if (pk == iprev || pk == icur || pk == inext) continue;
                if (point_in_tri(pk, iprev, icur, inext)) any_inside = true;
            }
            if (any_inside) continue;
            tris.push_back({iprev, icur, inext});
            idx.erase(idx.begin() + static_cast<std::ptrdiff_t>(i));
            clipped_one = true;
            break;
        }
        if (!clipped_one) break;  // fails closed below rather than looping forever
    }
    if (idx.size() == 3) {
        tris.push_back({idx[0], idx[1], idx[2]});
    } else if (idx.size() > 3) {
        // Could not fully reduce (near-degenerate collinear run): fall back to
        // a fixed-vertex fan over what remains rather than losing area.
        for (std::size_t i = 1; i + 1 < idx.size(); ++i) {
            tris.push_back({idx[0], idx[i], idx[i + 1]});
        }
    }
    return tris;
}

// A cell the loop crosses more than once (its own tessellation weaving in and
// out of one grid cell, or more than one region straddling it at once) halves
// the rectangle into 4 and recurses on each -- so no fixed cell granularity
// can ever hide area. Bottoms out at `k_max_clip_subdivision_depth`: if a
// sub-rectangle is STILL ambiguous there, it is emitted UNCLIPPED (an
// overhang past the true boundary, never a hole) rather than attempting one
// more clip that keeps failing. A cell fully inside the shape's footprint is
// dropped (nothing to draw); fully outside/no straddling region draws whole.
constexpr int k_max_clip_subdivision_depth = 4;

// ISSUE 26-08-03-00 Fix region clipping and polygon fan edge cases
void emitClippedCell(GameMap const& map, std::size_t layer_index,
                     std::vector<LayerClip> const& clips,
                     std::array<TerrainVertex, 4> const& corners, double x0, double x1, double y0,
                     double y1, int depth, TerrainChunk* chunk, float* min_x, float* max_x,
                     float* min_y, float* max_y) {
    std::array<bool, 4> corner_inside{};
    LayerClip const* straddling = nullptr;
    bool fully_inside = false;
    int straddling_count = 0;
    for (LayerClip const& clip : clips) {
        std::array<bool, 4> inside{};
        int in_count = 0;
        for (int c = 0; c < 4; ++c) {
            inside[static_cast<std::size_t>(c)] = pointInRegionFootprint(
                map, *clip.region, corners[static_cast<std::size_t>(c)].position[0],
                corners[static_cast<std::size_t>(c)].position[1]);
            if (inside[static_cast<std::size_t>(c)]) ++in_count;
        }
        if (in_count == 4) {
            fully_inside = true;
            break;
        }
        if (in_count > 0) {
            ++straddling_count;
            straddling = &clip;
            corner_inside = inside;
        }
    }
    if (fully_inside) return;  // wholly the shaft's own opening -- nothing to draw

    auto const emit_whole = [&]() {
        std::uint32_t const base = static_cast<std::uint32_t>(chunk->vertices.size());
        for (TerrainVertex const& v : corners) {
            growBounds(v, min_x, max_x, min_y, max_y);
            chunk->vertices.push_back(v);
        }
        // `corners` here is a subdivided sub-cell's synthesized quad (see
        // emitClippedCell's recursion), not raw lattice samples, so there is
        // no matching raw heights_m to feed -- corners[*].position[2] (itself
        // computed via layerSurfaceAt, same as the sim would for this exact
        // point) is the correct source.
        pushCellDiagonalTriangles({base + 0, base + 1, base + 2, base + 3},
                                  {static_cast<double>(corners[0].position[2]),
                                   static_cast<double>(corners[1].position[2]),
                                   static_cast<double>(corners[2].position[2]),
                                   static_cast<double>(corners[3].position[2])},
                                  &chunk->indices);
    };

    if (straddling_count == 0) {
        emit_whole();
        return;
    }

    if (straddling_count == 1) {
        std::optional<std::vector<TerrainVertex>> const clipped = clipCellAgainstLoop(
            map, layer_index, *straddling, corners, corner_inside, x0, x1, y0, y1);
        if (clipped.has_value()) {
            std::vector<TerrainVertex> const& poly = *clipped;
            // Ear-clip, not a fixed-vertex/centroid fan: the clipped shape (a
            // cell corner minus the loop's inward bite) is frequently
            // CONCAVE -- a thin crescent when the bite is deep -- and ANY
            // single fan apex can be locally reflex against some edge,
            // flipping that triangle's winding even though the whole
            // polygon's net area is positive (invisible to the
            // area-conservation test, but a backface cull sees it as the
            // "missing triangle" notches around a shaft rim).
            std::uint32_t const base = static_cast<std::uint32_t>(chunk->vertices.size());
            for (TerrainVertex const& v : poly) {
                growBounds(v, min_x, max_x, min_y, max_y);
                chunk->vertices.push_back(v);
            }
            for (std::array<std::size_t, 3> const& tri : earClipTriangulate(poly)) {
                chunk->indices.push_back(base + static_cast<std::uint32_t>(tri[0]));
                chunk->indices.push_back(base + static_cast<std::uint32_t>(tri[1]));
                chunk->indices.push_back(base + static_cast<std::uint32_t>(tri[2]));
            }
            return;
        }
        // Ambiguous crossing pattern (more than one entry/exit run through this
        // cell): fall through to subdivision instead of a coarse center test.
    }

    if (depth >= k_max_clip_subdivision_depth) {
        emit_whole();  // fail closed: an overhang, never a silently dropped cell
        return;
    }

    double const xm = (x0 + x1) * 0.5, ym = (y0 + y1) * 0.5;
    TerrainVertex const v_bottom = vertexAt(map, layer_index, xm, y0);
    TerrainVertex const v_top = vertexAt(map, layer_index, xm, y1);
    TerrainVertex const v_left = vertexAt(map, layer_index, x0, ym);
    TerrainVertex const v_right = vertexAt(map, layer_index, x1, ym);
    TerrainVertex const v_center = vertexAt(map, layer_index, xm, ym);

    // corners[] is (00,10,11,01) = lower-left, lower-right, upper-right,
    // upper-left (clipCellAgainstLoop's own convention) -- every sub-quad below
    // follows the same order.
    emitClippedCell(map, layer_index, clips, {corners[0], v_bottom, v_center, v_left}, x0, xm, y0,
                    ym, depth + 1, chunk, min_x, max_x, min_y, max_y);
    emitClippedCell(map, layer_index, clips, {v_bottom, corners[1], v_right, v_center}, xm, x1, y0,
                    ym, depth + 1, chunk, min_x, max_x, min_y, max_y);
    emitClippedCell(map, layer_index, clips, {v_center, v_right, corners[2], v_top}, xm, x1, ym, y1,
                    depth + 1, chunk, min_x, max_x, min_y, max_y);
    emitClippedCell(map, layer_index, clips, {v_left, v_center, v_top, corners[3]}, x0, xm, ym, y1,
                    depth + 1, chunk, min_x, max_x, min_y, max_y);
}

}  // namespace

std::vector<TerrainChunk> buildTerrainChunks(GameMap const& map, int cells_per_chunk) {
    std::vector<TerrainChunk> chunks;
    if (map.layers.empty() || cells_per_chunk <= 0) {
        return chunks;
    }

    double const width_mm = map.width_m * 1000.0;
    double const depth_mm = map.depth_m * 1000.0;
    double const cell_size_mm = map.cell_size_m * 1000.0;
    std::uint32_t const cpc = static_cast<std::uint32_t>(cells_per_chunk);
    std::vector<std::vector<LayerClip>> const layer_clips = buildLayerClips(map);

    // World position of grid sample (ix, iy): grid index (0,0) sits at
    // (-width_m/2, -depth_m/2), matching sampleGround()'s convention.
    auto const world_x = [&](std::uint32_t ix) {
        return static_cast<float>(-width_mm / 2.0 + static_cast<double>(ix) * cell_size_mm);
    };
    auto const world_y = [&](std::uint32_t iy) {
        return static_cast<float>(-depth_mm / 2.0 + static_cast<double>(iy) * cell_size_mm);
    };

    for (std::size_t li = 0; li < map.layers.size(); ++li) {
        MapLayer const& layer = map.layers[li];
        std::uint32_t const gw = layer.grid_width;
        std::uint32_t const gh = layer.grid_height;
        if (gw < 2 || gh < 2) {
            continue;  // fewer than 2 samples on an axis => no cells
        }

        auto const sample_index = [&](std::uint32_t ix, std::uint32_t iy) -> std::size_t {
            return static_cast<std::size_t>(iy) * gw + ix;
        };
        // A lattice point this layer shares with the one directly below it: the
        // two layers have met there, so the point carries no geometry of its own.
        auto const shared_with_below = [&](std::size_t cell) {
            if (li == 0) return false;
            MapLayer const& below = map.layers[li - 1];
            if (below.grid_width != gw || below.grid_height != gh) return false;
            if (cellKind(below, cell) != CellKind::k_surface) return false;
            float const mine = layer.heights_m[cell];
            float const theirs = below.heights_m[cell];
            return std::isfinite(mine) && std::isfinite(theirs) &&
                   std::abs(mine - theirs) <= k_coincident_height_m;
        };

        std::vector<LayerClip> const& clips = layer_clips[li];

        std::uint32_t const total_cells_x = gw - 1;
        std::uint32_t const total_cells_y = gh - 1;
        std::uint32_t const chunks_x = numChunks(total_cells_x, cpc);
        std::uint32_t const chunks_y = numChunks(total_cells_y, cpc);

        for (std::uint32_t cy = 0; cy < chunks_y; ++cy) {
            std::uint32_t const iy_start = cy * cpc;
            std::uint32_t const cells_y_here = std::min(cpc, total_cells_y - iy_start);
            std::uint32_t const verts_y = cells_y_here + 1;

            for (std::uint32_t cx = 0; cx < chunks_x; ++cx) {
                std::uint32_t const ix_start = cx * cpc;
                std::uint32_t const cells_x_here = std::min(cpc, total_cells_x - ix_start);
                std::uint32_t const verts_x = cells_x_here + 1;

                TerrainChunk chunk;
                chunk.layer = li;
                chunk.vertices.reserve(static_cast<std::size_t>(verts_x) * verts_y);
                chunk.indices.reserve(static_cast<std::size_t>(cells_x_here) * cells_y_here * 6);

                float min_x = std::numeric_limits<float>::infinity();
                float max_x = -std::numeric_limits<float>::infinity();
                float min_y = std::numeric_limits<float>::infinity();
                float max_y = -std::numeric_limits<float>::infinity();

                // Chunk-local vertex id per lattice point, k_no_vertex where
                // none was emitted.
                std::vector<std::uint32_t> local(static_cast<std::size_t>(verts_x) * verts_y,
                                                 k_no_vertex);
                std::vector<TerrainVertex> lattice(static_cast<std::size_t>(verts_x) * verts_y);

                for (std::uint32_t ly = 0; ly < verts_y; ++ly) {
                    std::uint32_t const iy = iy_start + ly;
                    for (std::uint32_t lx = 0; lx < verts_x; ++lx) {
                        std::uint32_t const ix = ix_start + lx;
                        std::size_t const idx = sample_index(ix, iy);

                        CellKind const kind = cellKind(layer, idx);
                        float const height_m = layer.heights_m[idx];
                        if (kind == CellKind::k_hole || !std::isfinite(height_m)) continue;

                        TerrainVertex v;
                        v.normal = {layer.normals_xyz_m[idx * 3 + 0],
                                    layer.normals_xyz_m[idx * 3 + 1],
                                    layer.normals_xyz_m[idx * 3 + 2]};
                        v.position = {world_x(ix), world_y(iy),
                                      static_cast<float>(height_m * 1000.0)};
                        lattice[static_cast<std::size_t>(ly) * verts_x + lx] = v;

                        local[static_cast<std::size_t>(ly) * verts_x + lx] =
                            static_cast<std::uint32_t>(chunk.vertices.size());
                        growBounds(v, &min_x, &max_x, &min_y, &max_y);
                        chunk.vertices.push_back(v);
                    }
                }

                // Two CCW (viewed from +z) triangles per cell, split on the
                // least-deviation diagonal (pushCellDiagonalTriangles): either
                // (i00, i10, i11) + (i00, i11, i01) or (i00, i10, i01) +
                // (i10, i11, i01), where i00 is the lower-x/lower-y corner.
                // A cell with any corner missing (a hole) emits nothing.
                for (std::uint32_t ly = 0; ly < cells_y_here; ++ly) {
                    for (std::uint32_t lx = 0; lx < cells_x_here; ++lx) {
                        std::size_t const c00 = static_cast<std::size_t>(ly) * verts_x + lx;
                        std::uint32_t const i00 = local[c00];
                        std::uint32_t const i10 = local[c00 + 1];
                        std::uint32_t const i01 = local[c00 + verts_x];
                        std::uint32_t const i11 = local[c00 + verts_x + 1];
                        if (i00 == k_no_vertex || i10 == k_no_vertex || i01 == k_no_vertex ||
                            i11 == k_no_vertex) {
                            continue;
                        }
                        // Every corner shared with the layer below makes this
                        // quad a duplicate of that layer's own; drawn together
                        // the two z-fight, so only the lower one is emitted.
                        std::uint32_t const ix = ix_start + lx;
                        std::uint32_t const iy = iy_start + ly;
                        if (shared_with_below(sample_index(ix, iy)) &&
                            shared_with_below(sample_index(ix + 1, iy)) &&
                            shared_with_below(sample_index(ix, iy + 1)) &&
                            shared_with_below(sample_index(ix + 1, iy + 1))) {
                            continue;
                        }

                        // Cheap membership pre-check on the lattice corners:
                        // when no clip touches this cell at all (the common
                        // case -- most of the map), keep the plain fast path
                        // sharing the lattice's own vertices, unchanged from
                        // before region clipping existed.
                        bool any_touch = false;
                        for (LayerClip const& clip : clips) {
                            if (pointInRegionFootprint(map, *clip.region, lattice[c00].position[0],
                                                       lattice[c00].position[1]) ||
                                pointInRegionFootprint(map, *clip.region,
                                                       lattice[c00 + 1].position[0],
                                                       lattice[c00 + 1].position[1]) ||
                                pointInRegionFootprint(map, *clip.region,
                                                       lattice[c00 + verts_x + 1].position[0],
                                                       lattice[c00 + verts_x + 1].position[1]) ||
                                pointInRegionFootprint(map, *clip.region,
                                                       lattice[c00 + verts_x].position[0],
                                                       lattice[c00 + verts_x].position[1])) {
                                any_touch = true;
                                break;
                            }
                        }
                        if (!any_touch) {
                            // Feed the diagonal choice the SAME raw heights_m
                            // samples (unscaled, unrounded through the mm
                            // conversion) the sim's layerSurfaceAt/sampleGround
                            // compare -- not the vertex positions' float-mm
                            // round trip -- so a near-tie deviation can never
                            // pick a different diagonal here than in the sim.
                            pushCellDiagonalTriangles(
                                {i00, i10, i11, i01},
                                {static_cast<double>(layer.heights_m[sample_index(ix, iy)]),
                                 static_cast<double>(layer.heights_m[sample_index(ix + 1, iy)]),
                                 static_cast<double>(layer.heights_m[sample_index(ix + 1, iy + 1)]),
                                 static_cast<double>(layer.heights_m[sample_index(ix, iy + 1)])},
                                &chunk.indices);
                            continue;
                        }

                        double const cx0 = world_x(ix), cx1 = world_x(ix + 1);
                        double const cy0 = world_y(iy), cy1 = world_y(iy + 1);
                        std::array<TerrainVertex, 4> const corners = {
                            lattice[c00], lattice[c00 + 1], lattice[c00 + verts_x + 1],
                            lattice[c00 + verts_x]};

                        // Region surface clipping: a straddling cell against any
                        // void/layer_gap region touching this layer. Recurses
                        // (never drops a cell) when the crossing pattern is
                        // ambiguous -- see emitClippedCell.
                        emitClippedCell(map, li, clips, corners, cx0, cx1, cy0, cy1, 0, &chunk,
                                        &min_x, &max_x, &min_y, &max_y);
                    }
                }

                if (chunk.indices.empty()) continue;

                chunk.min_x_mm = min_x;
                chunk.max_x_mm = max_x;
                chunk.min_y_mm = min_y;
                chunk.max_y_mm = max_y;
                chunks.push_back(std::move(chunk));
            }
        }
    }

    return chunks;
}

HeightRangeMm heightRangeMm(GameMap const& map) {
    float min_m = std::numeric_limits<float>::infinity();
    float max_m = -std::numeric_limits<float>::infinity();
    for (MapLayer const& layer : map.layers) {
        for (float h : layer.heights_m) {
            if (!std::isfinite(h)) continue;
            min_m = std::min(min_m, h);
            max_m = std::max(max_m, h);
        }
    }
    if (min_m > max_m) return HeightRangeMm{};  // no finite sample: degenerate but safe
    return HeightRangeMm{min_m * 1000.0f, max_m * 1000.0f};
}

}  // namespace unbound::render3d
