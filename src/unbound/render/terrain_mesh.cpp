/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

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

#include "src/unbound/render/layer_clip.hpp"
#include "src/unbound/world/layer_pair.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/terrain_square.hpp"
#include "src/unbound/world/volume_sample.hpp"

namespace unbound::render3d {

namespace {

static_assert(sizeof(TerrainVertex) == 6 * sizeof(float),
              "TerrainVertex must be a tightly packed 6-float interleaved layout");
static_assert(std::is_standard_layout_v<TerrainVertex>);

/// \brief Marks a lattice point that emitted no vertex (a sample a bounded pair does not use,
///   `pairSampleInUse`); every cell touching it is dropped.
constexpr std::uint32_t k_no_vertex = std::numeric_limits<std::uint32_t>::max();

/// \brief Height difference in metres below which a lattice point counts as shared with the
///   layer directly below.
/// \detail Two layers are allowed to touch (that is how a cavern closes), and where they do the
///   upper one's cell is the lower one's, vertex for vertex; drawn twice they z-fight. A float
///   height in metres carries far more precision than this over any map extent, so nothing
///   genuinely separate is swallowed.
constexpr float k_coincident_height_m = 1e-4F;

/// \brief Arc length in millimetres of the region boundary loop that both the terrain clip and the
///   region wall extrusion use (region_wall_mesh.cpp uses this same value), so the terrain's cut
///   edge and the wall's rim share their loop vertices.
constexpr double k_region_arc_length_mm = 300.0;

/// \brief Widens the horizontal bounds `[*min_x, *max_x] x [*min_y, *max_y]` to contain `v`.
void growBounds(TerrainVertex const& v, float* min_x, float* max_x, float* min_y, float* max_y) {
    *min_x = std::min(*min_x, v.position[0]);
    *max_x = std::max(*max_x, v.position[0]);
    *min_y = std::min(*min_y, v.position[1]);
    *max_y = std::max(*max_y, v.position[1]);
}

/// \brief The number of chunks of `cells_per_chunk` cells that cover `total_cells` cells, the last
///   one possibly partial.
/// \pre `cells_per_chunk > 0`.
std::uint32_t numChunks(std::uint32_t total_cells, std::uint32_t cells_per_chunk) {
    return (total_cells + cells_per_chunk - 1) / cells_per_chunk;
}

/// \brief Pushes the two triangles of one whole cell whose four corner vertex indices are `idx`
///   (bl, br, tr, tl order, the corner order used throughout this file) and whose corner heights
///   are `corner_z` in the same order.
/// \detail Splits on the least-deviation diagonal (world/terrain_square.hpp) instead of a fixed
///   bl-tr diagonal; both diagonals keep the file's CCW-from-+z winding. terrainSquareSplit45 only
///   compares relative deviation, so `corner_z` may be in any consistent unit; buildTerrainChunks
///   passes the same raw heights_m samples the sim's layerSurfaceAt/sampleGround compare, unrounded
///   by the float-mm conversion, so a near-tie can never pick a different diagonal here than in the
///   sim for the same grid cell.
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

/// \brief The parameter sub-range `[t0, t1]` of a segment lying inside a box; `valid` is false when
///   the segment misses the box entirely.
struct BoxClipRange {
    bool valid = false;
    double t0 = 0.0;
    double t1 = 1.0;
};

/// \brief Liang-Barsky clip of segment `p0`->`p1` against the closed box
///   `[xlo, xhi] x [ylo, yhi]`.
/// \detail A segment touching the box only on its boundary is valid with `t0 == t1`.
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

/// \brief The terrain vertex of layer `layer_index` at plan point (`x_mm`, `y_mm`): that x and y,
///   the `layerSurfaceAt` height and normal there.
TerrainVertex vertexAt(GameMap const& map, std::size_t layer_index, double x_mm, double y_mm) {
    LayerSurface const s = layerSurfaceAt(map, layer_index, x_mm * mm, y_mm * mm);
    TerrainVertex v;
    v.position = {static_cast<float>(x_mm), static_cast<float>(y_mm),
                  static_cast<float>(s.height_mm.numerical_value_in(mm))};
    v.normal = {static_cast<float>(s.normal_x), static_cast<float>(s.normal_y),
                static_cast<float>(s.normal_z)};
    return v;
}

/// \brief Ear-clip triangulation of a simple CCW polygon in plan, as index triples into `poly`.
/// \detail Fewer than 3 vertices give no triangle. An ear needs a strictly convex apex (plan
///   twice-area above 1e-9) and no other remaining vertex inside or on it. When no ear is left
///   before the polygon is reduced to a triangle (a near-degenerate collinear run), the remainder
///   is fanned from its first vertex rather than dropped. O(n^2); the polygons are a handful of
///   vertices.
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

/// \brief One loop segment of a layer's clips: segment `seg` (loop vertices `seg` and `seg + 1`) of
///   clip `clip`.
struct SegRef {
    std::uint32_t clip = 0;
    std::uint32_t seg = 0;
};

/// \brief Distance in millimetres within which a piece vertex is taken as a cell corner or a loop
///   vertex; below the float step of a world coordinate (about 0.016 mm at 200 m).
// ISSUE 26-11-09-12 Terrain clip: a few loop vertices on a drawn edge get no terrain vertex
constexpr double k_clip_snap_mm = 1e-4;
/// \brief Distance in millimetres by which a loop segment may miss a cell's square and still mark
///   the cell; above the float step of a world coordinate, so float lattice positions cannot hide a
///   touching segment. A wrongly marked cell costs time only.
constexpr double k_clip_mark_margin_mm = 0.1;

/// \brief Per lattice cell (row-major, `cells_x` by `cells_y`, cell (0, 0) with its lower corner at
///   (`origin_x`, `origin_y`), square of side `cell_mm`), every loop segment of `clips` that
///   comes within k_clip_mark_margin_mm of the cell's square.
/// \detail Segments shorter than k_clip_eps_mm are skipped. All lists are empty when `cell_mm` is
///   not positive.
std::vector<std::vector<SegRef>> buildCellSegments(std::vector<LayerClip> const& clips,
                                                   double origin_x, double origin_y, double cell_mm,
                                                   std::uint32_t cells_x, std::uint32_t cells_y) {
    std::vector<std::vector<SegRef>> cells(static_cast<std::size_t>(cells_x) * cells_y);
    if (!(cell_mm > 0.0) || cells_x == 0 || cells_y == 0) return cells;
    double const m = k_clip_mark_margin_mm;
    auto const cell_of = [&](double world, double origin, std::uint32_t count) {
        double const pos = std::floor((world - origin) / cell_mm);
        return static_cast<std::uint32_t>(std::clamp(pos, 0.0, static_cast<double>(count - 1)));
    };
    for (std::size_t c = 0; c < clips.size(); ++c) {
        LayerClip const& clip = clips[c];
        for (std::size_t k = 0; k + 1 < clip.loop.size(); ++k) {
            XY const a = loopXY(clip, k);
            XY const b = loopXY(clip, k + 1);
            if (std::hypot(b.x - a.x, b.y - a.y) < k_clip_eps_mm) continue;
            std::uint32_t const ix_lo = cell_of(std::min(a.x, b.x) - m, origin_x, cells_x);
            std::uint32_t const ix_hi = cell_of(std::max(a.x, b.x) + m, origin_x, cells_x);
            std::uint32_t const iy_lo = cell_of(std::min(a.y, b.y) - m, origin_y, cells_y);
            std::uint32_t const iy_hi = cell_of(std::max(a.y, b.y) + m, origin_y, cells_y);
            for (std::uint32_t iy = iy_lo; iy <= iy_hi; ++iy) {
                for (std::uint32_t ix = ix_lo; ix <= ix_hi; ++ix) {
                    double const x0 = origin_x + ix * cell_mm;
                    double const y0 = origin_y + iy * cell_mm;
                    BoxClipRange const r =
                        clipSegmentToBox(a, b, x0 - m, x0 + cell_mm + m, y0 - m, y0 + cell_mm + m);
                    if (!r.valid) continue;
                    cells[static_cast<std::size_t>(iy) * cells_x + ix].push_back(
                        SegRef{static_cast<std::uint32_t>(c), static_cast<std::uint32_t>(k)});
                }
            }
        }
    }
    return cells;
}

/// \brief Whether span clip `clip` leaves a cell with corner heights `corner_z_mm` uncut: all four
///   at or below the smaller height of its region's z span, or all four at or above the larger.
/// \detail Every height of the cell's two terrain triangles lies between their corner heights,
///   so the clip removes nothing of a cell it spares.
bool spanSpares(LayerClip const& clip, std::array<double, 4> const& corner_z_mm) {
    double const zlo = std::min(clip.region->z_min_mm, clip.region->z_max_mm);
    double const zhi = std::max(clip.region->z_min_mm, clip.region->z_max_mm);
    return std::all_of(corner_z_mm.begin(), corner_z_mm.end(),
                       [&](double z) { return z <= zlo; }) ||
           std::all_of(corner_z_mm.begin(), corner_z_mm.end(), [&](double z) { return z >= zhi; });
}

/// \brief How the span clips around a cell without loop segments treat it: not at all or wholly
///   outside their cut (`k_none`), wholly inside the cut of one (`k_cut`), or in part.
enum class SpanCover { k_none, k_cut, k_mixed };

/// \brief The SpanCover of a cell whose centre is (`x`, `y`) and whose corner heights are
///   `corner_z_mm`, judged over the span clips of `clips` whose polygon contains the centre.
/// \detail `k_cut` when for one such clip all four heights lie strictly between the smaller and
///   the larger height of its z span; `k_none` when for every such clip all four are at or below
///   the smaller or all four at or above the larger; `k_mixed` otherwise.
SpanCover spanCoverAt(std::vector<LayerClip> const& clips, double x, double y,
                      std::array<double, 4> const& corner_z_mm) {
    bool mixed = false;
    for (LayerClip const& clip : clips) {
        if (!clip.span || !pointInLoop(clip, x, y)) continue;
        double const zlo = std::min(clip.region->z_min_mm, clip.region->z_max_mm);
        double const zhi = std::max(clip.region->z_min_mm, clip.region->z_max_mm);
        if (std::all_of(corner_z_mm.begin(), corner_z_mm.end(),
                        [&](double z) { return z > zlo && z < zhi; })) {
            return SpanCover::k_cut;
        }
        if (!spanSpares(clip, corner_z_mm)) mixed = true;
    }
    return mixed ? SpanCover::k_mixed : SpanCover::k_none;
}

/// \brief Removes from every cell's list of `cell_segs` (row-major, `cells_x` by `cells_y`, cell
///   (0, 0) with its lower corner at (`origin_x`, `origin_y`), square of side `cell_mm`) the
///   segments of span clips of `clips` that spare the cell (spanSpares) on `layer`, and lists in
///   `*cell_points` the loop vertices the cell may carry on its edges.
/// \detail An endpoint of a removed segment lying within
///   k_clip_mark_margin_mm of one of the cell's four edges, between its two corners, is listed
///   for the cell when the cell across that edge is not spared by
///   the same clip: that neighbour is cut along the loop and has the vertex on the shared edge,
///   so when the weld gives it to the spared cell too, it is classed there as the same loop
///   vertex. Duplicates (within k_clip_snap_mm) are listed once.
/// \pre `layer` has a grid of `cells_x + 1` by `cells_y + 1` samples, and `cell_segs` holds one
///   list per cell.
void dropSparingSpanSegments(std::vector<LayerClip> const& clips, MapLayer const& layer,
                             double origin_x, double origin_y, double cell_mm,
                             std::uint32_t cells_x, std::uint32_t cells_y,
                             std::vector<std::vector<SegRef>>* cell_segs,
                             std::vector<std::vector<XY>>* cell_points) {
    cell_points->assign(cell_segs->size(), {});
    auto const corner_z = [&](std::uint32_t ix, std::uint32_t iy) {
        std::size_t const i00 = static_cast<std::size_t>(iy) * layer.grid_width + ix;
        std::size_t const i01 = i00 + layer.grid_width;
        return std::array<double, 4>{static_cast<double>(layer.heights_m[i00]) * 1000.0,
                                     static_cast<double>(layer.heights_m[i00 + 1]) * 1000.0,
                                     static_cast<double>(layer.heights_m[i01 + 1]) * 1000.0,
                                     static_cast<double>(layer.heights_m[i01]) * 1000.0};
    };
    double const m = k_clip_mark_margin_mm;
    for (std::size_t cell = 0; cell < cell_segs->size(); ++cell) {
        std::vector<SegRef>& refs = (*cell_segs)[cell];
        if (refs.empty()) continue;
        std::uint32_t const ix = static_cast<std::uint32_t>(cell % cells_x);
        std::uint32_t const iy = static_cast<std::uint32_t>(cell / cells_x);
        std::array<double, 4> const z = corner_z(ix, iy);
        double const x0 = origin_x + ix * cell_mm;
        double const y0 = origin_y + iy * cell_mm;
        double const x1 = x0 + cell_mm;
        double const y1 = y0 + cell_mm;
        std::vector<XY>& points = (*cell_points)[cell];
        auto const add_if_neighbour_cut = [&](LayerClip const& clip, XY q, bool in_grid,
                                              std::uint32_t nx, std::uint32_t ny) {
            if (!in_grid) return;
            std::array<double, 4> const nz = corner_z(nx, ny);
            if (spanSpares(clip, nz)) return;
            for (XY const& p : points) {
                if (std::hypot(p.x - q.x, p.y - q.y) <= k_clip_snap_mm) return;
            }
            points.push_back(q);
        };
        for (SegRef const& ref : refs) {
            LayerClip const& clip = clips[ref.clip];
            if (!clip.span || !spanSpares(clip, z)) continue;
            for (std::size_t e = 0; e < 2; ++e) {
                XY const q = loopXY(clip, ref.seg + e);
                bool const along_x = q.x >= x0 && q.x <= x1;
                bool const along_y = q.y >= y0 && q.y <= y1;
                if (along_x && std::abs(q.y - y0) <= m) {
                    add_if_neighbour_cut(clip, q, iy > 0, ix, iy - 1);
                }
                if (along_x && std::abs(q.y - y1) <= m) {
                    add_if_neighbour_cut(clip, q, iy + 1 < cells_y, ix, iy + 1);
                }
                if (along_y && std::abs(q.x - x0) <= m) {
                    add_if_neighbour_cut(clip, q, ix > 0, ix - 1, iy);
                }
                if (along_y && std::abs(q.x - x1) <= m) {
                    add_if_neighbour_cut(clip, q, ix + 1 < cells_x, ix + 1, iy);
                }
            }
        }
        std::erase_if(refs, [&](SegRef const& ref) {
            return clips[ref.clip].span && spanSpares(clips[ref.clip], z);
        });
    }
}

/// \brief The height at plan point `p` of the plane through the triangle with plan corners `tp`
///   (counter-clockwise) and heights `tz`.
/// \pre The triangle's plan twice-area `denom` is positive.
double planeHeightAt(std::array<XY, 3> const& tp, std::array<double, 3> const& tz, double denom,
                     XY p) {
    double const w0 = cross2d(tp[1], tp[2], p) / denom;
    double const w1 = cross2d(tp[2], tp[0], p) / denom;
    return w0 * tz[0] + w1 * tz[1] + (1.0 - w0 - w1) * tz[2];
}

/// \brief Distance in millimetres within which a vertex of a terrain piece is welded into the edge
///   of another piece of the same cell or of a cell sharing an edge (inserted as a vertex of it).
/// \detail Well above the gaps double rounding leaves between pieces cut by different lines, and
///   above the float spacing of a world coordinate within 131 m of the origin (about 0.008 mm),
///   so emitted float positions keep no vertex within 1e-3 mm of a foreign edge.
constexpr double k_clip_weld_mm = 0.05;

/// \brief The corner order of a cell's two terrain triangles in (bl, br, tr, tl) indices, for the
///   diagonal `split45` picks.
std::array<std::array<std::size_t, 3>, 2> cellTriangles(bool split45) {
    return split45 ? std::array<std::array<std::size_t, 3>, 2>{{{0, 1, 2}, {0, 2, 3}}}
                   : std::array<std::array<std::size_t, 3>, 2>{{{0, 1, 3}, {1, 2, 3}}};
}

/// \brief The convex pieces one cell's two terrain triangles are cut into, per triangle (in
///   cellTriangles order), every piece kept whether it is drawn or not.
struct CellCut {
    std::array<std::vector<Piece>, 2> pieces;
};

/// \brief The pieces of the cell with plan corners `corner_xy` (bl, br, tr, tl), stored heights
///   `corner_z_mm` and diagonal `split45`, cut by the loop segments `segs` of `clips` and by the
///   span clips' height lines.
/// \detail Each of the two terrain triangles starts as one piece, and every piece a segment runs
///   through (segmentCrossesInterior) is split by that segment's line (splitPiece); afterwards no
///   piece straddles a loop. Then every piece whose vertex average lies inside a span clip's
///   polygon is split by the lines on which the terrain triangle's plane has the smaller and the
///   larger height of each such clip's z span (splitAtHeight). A triangle with no positive plan
///   area has no piece.
/// \pre Every SegRef of `segs` indexes `clips`: `ref.clip < clips.size()` and
///   `ref.seg + 1 < clips[ref.clip].loop.size()`.
CellCut cutCell(std::vector<LayerClip> const& clips, std::vector<SegRef> const& segs,
                std::array<XY, 4> const& corner_xy, std::array<double, 4> const& corner_z_mm,
                bool split45) {
    CellCut cut;
    std::array<std::array<std::size_t, 3>, 2> const tris = cellTriangles(split45);
    for (std::size_t t = 0; t < 2; ++t) {
        std::array<XY, 3> const tp = {corner_xy[tris[t][0]], corner_xy[tris[t][1]],
                                      corner_xy[tris[t][2]]};
        std::array<double, 3> const tz = {corner_z_mm[tris[t][0]], corner_z_mm[tris[t][1]],
                                          corner_z_mm[tris[t][2]]};
        if (!(cross2d(tp[0], tp[1], tp[2]) > 0.0)) continue;
        std::vector<Piece> pieces{Piece{tp[0], tp[1], tp[2]}};
        for (SegRef const& ref : segs) {
            XY const a = loopXY(clips[ref.clip], ref.seg);
            XY const b = loopXY(clips[ref.clip], ref.seg + 1);
            std::vector<Piece> next;
            next.reserve(pieces.size() + 1);
            for (Piece const& piece : pieces) {
                if (segmentCrossesInterior(piece, a, b)) {
                    splitPiece(piece, a, b, &next);
                } else {
                    next.push_back(piece);
                }
            }
            pieces = std::move(next);
        }
        for (Piece const& piece : pieces) {
            XY const c = pieceCenter(piece);
            std::vector<Piece> parts{piece};
            for (LayerClip const& clip : clips) {
                if (!clip.span || !pointInLoop(clip, c.x, c.y)) continue;
                splitAtHeight(tp, tz, std::min(clip.region->z_min_mm, clip.region->z_max_mm),
                              &parts);
                splitAtHeight(tp, tz, std::max(clip.region->z_min_mm, clip.region->z_max_mm),
                              &parts);
            }
            cut.pieces[t].insert(cut.pieces[t].end(), parts.begin(), parts.end());
        }
    }
    return cut;
}

/// \brief The cut of a cell drawn whole: each terrain triangle one piece.
CellCut wholeCell(std::array<XY, 4> const& corner_xy, bool split45) {
    CellCut cut;
    std::array<std::array<std::size_t, 3>, 2> const tris = cellTriangles(split45);
    for (std::size_t t = 0; t < 2; ++t) {
        cut.pieces[t].push_back(
            Piece{corner_xy[tris[t][0]], corner_xy[tris[t][1]], corner_xy[tris[t][2]]});
    }
    return cut;
}

/// \brief Every vertex of every piece of `cut`.
std::vector<XY> cutVertices(CellCut const& cut) {
    std::vector<XY> out;
    for (std::vector<Piece> const& pieces : cut.pieces) {
        for (Piece const& piece : pieces) out.insert(out.end(), piece.begin(), piece.end());
    }
    return out;
}

/// \brief Whether one of `points` lies within k_clip_weld_mm of the interior of an edge of the
///   square with corners `corner_xy` (bl, br, tr, tl), farther than k_clip_weld_mm from both of
///   that edge's ends.
bool pointOnCellEdge(std::array<XY, 4> const& corner_xy, std::vector<XY> const& points) {
    for (std::size_t i = 0; i < 4; ++i) {
        XY const u = corner_xy[i];
        XY const w = corner_xy[(i + 1) % 4];
        double const len = std::hypot(w.x - u.x, w.y - u.y);
        if (len <= 2.0 * k_clip_weld_mm) continue;
        for (XY const& q : points) {
            double const along = ((q.x - u.x) * (w.x - u.x) + (q.y - u.y) * (w.y - u.y)) / len;
            if (along <= k_clip_weld_mm || along >= len - k_clip_weld_mm) continue;
            if (std::abs(cross2d(u, w, q)) / len <= k_clip_weld_mm) return true;
        }
    }
    return false;
}

/// \brief Appends to `*chunk` the pieces of `cut` lying in the layer's drawn area (drawnAtHeight
///   with `bounded`), for a cell with lattice vertices `corners` (bl, br, tr, tl), stored heights
///   `corner_z_mm` (double, unrounded) and diagonal `split45`.
/// \detail A piece with plan twice-area at most k_min_clip_area2_mm2, or whose vertex average is
///   not drawnAtHeight with the triangle's height there, is dropped. Into each kept piece, every
///   point of `weld_points` lying within `weld_mm` of a piece edge, farther than `weld_mm` from
///   both its ends, is inserted, ordered along the edge, points closer than `weld_mm` along the
///   edge to the previous one dropped. A kept piece's vertex within k_clip_snap_mm of a cell
///   corner is that lattice vertex; else within k_clip_snap_mm of a point of `loop_points` it is
///   vertexAt that loop vertex; else it is the barycentric blend of the terrain triangle's
///   corners (height from `corner_z_mm`, normal renormalised). A kept piece is ear-clipped, or
///   with `fan`, unless it is a triangle, fanned from its vertex average (a further vertex of the
///   third kind), so no vertex lying almost on the line between its neighbours becomes the apex
///   of a dropped sliver. An ear-clipped triangle with plan twice-area at most
///   k_min_clip_area2_mm2 is not emitted; a fan triangle is emitted unless its plan twice-area is
///   not positive, since no other triangle covers its area. The bounds grow by every appended
///   vertex.
void emitClippedCell(GameMap const& map, std::size_t layer_index,
                     std::vector<LayerClip> const& clips, CellCut const& cut,
                     std::vector<XY> const& loop_points, std::vector<XY> const& weld_points,
                     double weld_mm, bool fan_from_centre, bool bounded,
                     std::array<TerrainVertex, 4> const& corners,
                     std::array<double, 4> const& corner_z_mm, bool split45, TerrainChunk* chunk,
                     float* min_x, float* max_x, float* min_y, float* max_y) {
    std::array<std::array<std::size_t, 3>, 2> const tris = cellTriangles(split45);
    for (std::size_t t = 0; t < 2; ++t) {
        std::array<std::size_t, 3> const& tri = tris[t];
        std::array<TerrainVertex, 3> const tv = {corners[tri[0]], corners[tri[1]], corners[tri[2]]};
        std::array<double, 3> const tz = {corner_z_mm[tri[0]], corner_z_mm[tri[1]],
                                          corner_z_mm[tri[2]]};
        std::array<XY, 3> const tp = {XY{tv[0].position[0], tv[0].position[1]},
                                      XY{tv[1].position[0], tv[1].position[1]},
                                      XY{tv[2].position[0], tv[2].position[1]}};
        double const denom = cross2d(tp[0], tp[1], tp[2]);
        if (!(denom > 0.0)) continue;

        for (Piece const& piece : cut.pieces[t]) {
            if (pieceArea2(piece) <= k_min_clip_area2_mm2) continue;
            XY const c = pieceCenter(piece);
            if (!drawnAtHeight(clips, bounded, c.x, c.y, planeHeightAt(tp, tz, denom, c))) {
                continue;
            }

            Piece full;
            full.reserve(piece.size());
            for (std::size_t i = 0; i < piece.size(); ++i) {
                XY const& u = piece[i];
                XY const& w = piece[(i + 1) % piece.size()];
                full.push_back(u);
                double const edge_len = std::hypot(w.x - u.x, w.y - u.y);
                if (edge_len <= 2.0 * weld_mm) continue;
                std::vector<std::pair<double, XY>> on_edge;
                for (XY const& q : weld_points) {
                    double const along =
                        ((q.x - u.x) * (w.x - u.x) + (q.y - u.y) * (w.y - u.y)) / edge_len;
                    if (along <= weld_mm || along >= edge_len - weld_mm) continue;
                    if (std::abs(cross2d(u, w, q)) / edge_len > weld_mm) continue;
                    on_edge.emplace_back(along, q);
                }
                std::sort(on_edge.begin(), on_edge.end(),
                          [](std::pair<double, XY> const& l, std::pair<double, XY> const& r) {
                              return l.first < r.first;
                          });
                double last_along = 0.0;
                for (std::pair<double, XY> const& entry : on_edge) {
                    if (entry.first - last_along <= weld_mm) continue;
                    full.push_back(entry.second);
                    last_along = entry.first;
                }
            }

            auto const on_triangle = [&](XY p) {
                double const w0 = cross2d(tp[1], tp[2], p) / denom;
                double const w1 = cross2d(tp[2], tp[0], p) / denom;
                double const w2 = 1.0 - w0 - w1;
                TerrainVertex v;
                v.position = {static_cast<float>(p.x), static_cast<float>(p.y),
                              static_cast<float>(w0 * tz[0] + w1 * tz[1] + w2 * tz[2])};
                std::array<double, 3> nrm{};
                for (std::size_t k = 0; k < 3; ++k) {
                    nrm[k] = w0 * tv[0].normal[k] + w1 * tv[1].normal[k] + w2 * tv[2].normal[k];
                }
                double const nlen = std::sqrt(nrm[0] * nrm[0] + nrm[1] * nrm[1] + nrm[2] * nrm[2]);
                if (nlen > 1e-9) {
                    v.normal = {static_cast<float>(nrm[0] / nlen),
                                static_cast<float>(nrm[1] / nlen),
                                static_cast<float>(nrm[2] / nlen)};
                } else {
                    v.normal = tv[0].normal;
                }
                return v;
            };
            std::vector<TerrainVertex> poly;
            poly.reserve(full.size() + 1);
            for (XY const& p : full) {
                bool done = false;
                for (std::size_t k = 0; k < 3 && !done; ++k) {
                    if (std::hypot(p.x - tp[k].x, p.y - tp[k].y) <= k_clip_snap_mm) {
                        poly.push_back(tv[k]);
                        done = true;
                    }
                }
                for (std::size_t k = 0; k < loop_points.size() && !done; ++k) {
                    XY const q = loop_points[k];
                    if (std::hypot(p.x - q.x, p.y - q.y) <= k_clip_snap_mm) {
                        poly.push_back(vertexAt(map, layer_index, q.x, q.y));
                        done = true;
                    }
                }
                if (!done) poly.push_back(on_triangle(p));
            }
            std::vector<std::array<std::size_t, 3>> fan;
            if (!fan_from_centre) {
                fan = earClipTriangulate(poly);
            } else if (poly.size() == 3) {
                fan.push_back({0, 1, 2});
            } else {
                std::size_t const centre = poly.size();
                poly.push_back(on_triangle(pieceCenter(full)));
                for (std::size_t i = 0; i < centre; ++i)
                    fan.push_back({centre, i, (i + 1) % centre});
            }

            std::uint32_t const base = static_cast<std::uint32_t>(chunk->vertices.size());
            for (TerrainVertex const& v : poly) {
                growBounds(v, min_x, max_x, min_y, max_y);
                chunk->vertices.push_back(v);
            }
            for (std::array<std::size_t, 3> const& tr : fan) {
                TerrainVertex const& p0 = poly[tr[0]];
                TerrainVertex const& p1 = poly[tr[1]];
                TerrainVertex const& p2 = poly[tr[2]];
                double const area2 = (static_cast<double>(p1.position[0]) - p0.position[0]) *
                                         (static_cast<double>(p2.position[1]) - p0.position[1]) -
                                     (static_cast<double>(p2.position[0]) - p0.position[0]) *
                                         (static_cast<double>(p1.position[1]) - p0.position[1]);
                double const min_area2 = fan_from_centre ? 0.0 : k_min_clip_area2_mm2;
                if (area2 <= min_area2) continue;
                chunk->indices.push_back(base + static_cast<std::uint32_t>(tr[0]));
                chunk->indices.push_back(base + static_cast<std::uint32_t>(tr[1]));
                chunk->indices.push_back(base + static_cast<std::uint32_t>(tr[2]));
            }
        }
    }
}

/// \brief The body of buildTerrainChunks and buildCutawayChunks: the chunks of every layer, or
///   with `cut_layer` set only those of that layer, built as if every layer above it were absent
///   in every cell for the hidden-face group rule.
/// \detail Empty when `cut_layer` is set and not below map.layers.size().
std::vector<TerrainChunk> buildChunks(GameMap const& map, int cells_per_chunk,
                                      std::optional<std::size_t> cut_layer) {
    std::vector<TerrainChunk> chunks;
    if (map.layers.empty() || cells_per_chunk <= 0 ||
        (cut_layer.has_value() && *cut_layer >= map.layers.size())) {
        return chunks;
    }

    double const width_mm = map.width_m * 1000.0;
    double const depth_mm = map.depth_m * 1000.0;
    double const cell_size_mm = map.cell_size_m * 1000.0;
    std::uint32_t const cpc = static_cast<std::uint32_t>(cells_per_chunk);
    std::vector<std::vector<LayerClip>> const layer_clips =
        buildLayerClips(map, k_region_arc_length_mm);
    std::size_t const layer_count = map.layers.size();
    MapLayer const& grid0 = map.layers[0];
    std::uint32_t const gw0 = grid0.grid_width;
    bool same_grid = grid0.grid_width >= 2 && grid0.grid_height >= 2;
    for (MapLayer const& l : map.layers) {
        if (l.grid_width != grid0.grid_width || l.grid_height != grid0.grid_height ||
            l.heights_m.size() != static_cast<std::size_t>(grid0.grid_width) * grid0.grid_height) {
            same_grid = false;
        }
    }
    std::uint32_t const cells_x0 = same_grid ? grid0.grid_width - 1 : 0;
    std::uint32_t const cells_y0 = same_grid ? grid0.grid_height - 1 : 0;
    std::vector<bool> layer_bounded(layer_count);
    std::vector<std::vector<std::vector<SegRef>>> all_cell_segs(layer_count);
    std::vector<std::vector<std::vector<XY>>> all_cell_points(layer_count);
    for (std::size_t j = 0; j < layer_count; ++j) {
        layer_bounded[j] = boundedPairCeiling(map, j).has_value();
        MapLayer const& lj = map.layers[j];
        if (!layer_clips[j].empty() && lj.grid_width >= 2 && lj.grid_height >= 2) {
            all_cell_segs[j] =
                buildCellSegments(layer_clips[j], -width_mm / 2.0, -depth_mm / 2.0, cell_size_mm,
                                  lj.grid_width - 1, lj.grid_height - 1);
            dropSparingSpanSegments(layer_clips[j], lj, -width_mm / 2.0, -depth_mm / 2.0,
                                    cell_size_mm, lj.grid_width - 1, lj.grid_height - 1,
                                    &all_cell_segs[j], &all_cell_points[j]);
        }
    }
    // The stored heights in millimetres of layer j at the corners of cell (ix, iy), bl, br, tr, tl.
    auto const corner_heights_mm = [&](std::size_t j, std::uint32_t ix, std::uint32_t iy) {
        MapLayer const& l = map.layers[j];
        std::size_t const i00 = static_cast<std::size_t>(iy) * l.grid_width + ix;
        std::size_t const i01 = i00 + l.grid_width;
        return std::array<double, 4>{static_cast<double>(l.heights_m[i00]) * 1000.0,
                                     static_cast<double>(l.heights_m[i00 + 1]) * 1000.0,
                                     static_cast<double>(l.heights_m[i01 + 1]) * 1000.0,
                                     static_cast<double>(l.heights_m[i01]) * 1000.0};
    };
    enum class CellState { k_whole, k_absent, k_partial };
    // Whether layer j is drawn over the whole of cell (ix, iy), over none of it, or over a part.
    auto const cell_state = [&](std::size_t j, std::uint32_t ix, std::uint32_t iy) {
        std::vector<LayerClip> const& jc = layer_clips[j];
        if (jc.empty()) return layer_bounded[j] ? CellState::k_absent : CellState::k_whole;
        if (!all_cell_segs[j][static_cast<std::size_t>(iy) * cells_x0 + ix].empty()) {
            return CellState::k_partial;
        }
        double const mx = -width_mm / 2.0 + (static_cast<double>(ix) + 0.5) * cell_size_mm;
        double const my = -depth_mm / 2.0 + (static_cast<double>(iy) + 0.5) * cell_size_mm;
        if (!drawnAt(jc, layer_bounded[j], mx, my)) return CellState::k_absent;
        switch (spanCoverAt(jc, mx, my, corner_heights_mm(j, ix, iy))) {
            case SpanCover::k_cut:
                return CellState::k_absent;
            case SpanCover::k_mixed:
                return CellState::k_partial;
            case SpanCover::k_none:
                break;
        }
        return CellState::k_whole;
    };
    // Whether layers `lower` and `upper` have met at all four corners of cell (ix, iy).
    auto const cell_coincident = [&](std::size_t lower, std::size_t upper, std::uint32_t ix,
                                     std::uint32_t iy) {
        MapLayer const& a = map.layers[lower];
        MapLayer const& b = map.layers[upper];
        for (std::uint32_t dy = 0; dy < 2; ++dy) {
            for (std::uint32_t dx = 0; dx < 2; ++dx) {
                std::size_t const idx = static_cast<std::size_t>(iy + dy) * gw0 + ix + dx;
                float const ha = a.heights_m[idx];
                float const hb = b.heights_m[idx];
                if (std::abs(hb - ha) > k_coincident_height_m) return false;
            }
        }
        return true;
    };
    // Whether a void region other than a layer-gap shaft may reach cell (ix, iy).
    auto const carve_near = [&](std::uint32_t ix, std::uint32_t iy) {
        if (map.regions.empty()) return false;
        for (std::uint32_t dy = 0; dy < 2; ++dy) {
            for (std::uint32_t dx = 0; dx < 2; ++dx) {
                std::size_t const v = static_cast<std::size_t>(iy + dy) * gw0 + ix + dx;
                if (map.region_index_offsets.size() <= v + 1) return true;
                for (std::uint32_t index = map.region_index_offsets[v];
                     index < map.region_index_offsets[v + 1]; ++index) {
                    Region const& r = map.regions[map.region_index_ids[index]];
                    if (r.sign == RegionSign::k_void && r.extent != RegionExtent::k_layer_gap) {
                        return true;
                    }
                }
            }
        }
        return false;
    };
    // Whether layer li, drawn whole over cell (ix, iy), is the face of its group that is drawn.
    auto const group_draws = [&](std::size_t li, std::uint32_t ix, std::uint32_t iy) {
        std::size_t a = li;
        for (;;) {
            std::optional<std::size_t> prev;
            for (std::size_t k = a; k-- > 0;) {
                CellState const st = cell_state(k, ix, iy);
                if (st == CellState::k_absent) continue;
                if (st == CellState::k_whole) prev = k;
                break;
            }
            if (!prev.has_value() || !cell_coincident(*prev, a, ix, iy)) break;
            a = *prev;
        }
        std::size_t b = li;
        for (;;) {
            std::optional<std::size_t> next;
            std::size_t const group_top = cut_layer.has_value() ? *cut_layer + 1 : layer_count;
            for (std::size_t k = b + 1; k < group_top; ++k) {
                CellState const st = cell_state(k, ix, iy);
                if (st == CellState::k_absent) continue;
                if (st == CellState::k_whole) next = k;
                break;
            }
            if (!next.has_value() || !cell_coincident(b, *next, ix, iy)) break;
            b = *next;
        }
        return a == li && (a % 2) == (b % 2);
    };

    // World position of grid sample (ix, iy): grid index (0,0) sits at
    // (-width_m/2, -depth_m/2), matching sampleGround()'s convention.
    auto const world_x = [&](std::uint32_t ix) {
        return static_cast<float>(-width_mm / 2.0 + static_cast<double>(ix) * cell_size_mm);
    };
    auto const world_y = [&](std::uint32_t iy) {
        return static_cast<float>(-depth_mm / 2.0 + static_cast<double>(iy) * cell_size_mm);
    };

    for (std::size_t li = 0; li < map.layers.size(); ++li) {
        if (cut_layer.has_value() && li != *cut_layer) continue;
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
            float const mine = layer.heights_m[cell];
            float const theirs = below.heights_m[cell];
            return std::abs(mine - theirs) <= k_coincident_height_m;
        };

        std::vector<LayerClip> const& clips = layer_clips[li];
        std::optional<std::size_t> const pair_ceiling = boundedPairCeiling(map, li);
        bool const bounded = pair_ceiling.has_value();
        if (bounded && clips.empty()) continue;

        std::uint32_t const total_cells_x = gw - 1;
        std::uint32_t const total_cells_y = gh - 1;
        std::uint32_t const chunks_x = numChunks(total_cells_x, cpc);
        std::uint32_t const chunks_y = numChunks(total_cells_y, cpc);
        std::vector<std::vector<SegRef>> const& cell_segs = all_cell_segs[li];
        std::vector<std::vector<XY>> const& cell_points = all_cell_points[li];

        auto const corner_xy_of = [&](std::uint32_t ix, std::uint32_t iy) {
            return std::array<XY, 4>{XY{world_x(ix), world_y(iy)}, XY{world_x(ix + 1), world_y(iy)},
                                     XY{world_x(ix + 1), world_y(iy + 1)},
                                     XY{world_x(ix), world_y(iy + 1)}};
        };
        auto const corner_mm_of = [&](std::uint32_t ix, std::uint32_t iy) {
            return std::array<double, 4>{
                static_cast<double>(layer.heights_m[sample_index(ix, iy)]) * 1000.0,
                static_cast<double>(layer.heights_m[sample_index(ix + 1, iy)]) * 1000.0,
                static_cast<double>(layer.heights_m[sample_index(ix + 1, iy + 1)]) * 1000.0,
                static_cast<double>(layer.heights_m[sample_index(ix, iy + 1)]) * 1000.0};
        };
        // Whether a span clip that does not spare it touches the cell with centre (mid_x, mid_y)
        // and corner heights `corner_z_mm`, given its loop segments `refs`.
        auto const span_touches = [&](std::vector<SegRef> const& refs, double mid_x, double mid_y,
                                      std::array<double, 4> const& corner_z_mm) {
            for (SegRef const& ref : refs) {
                if (clips[ref.clip].span) return true;
            }
            for (LayerClip const& clip : clips) {
                if (clip.span && pointInLoop(clip, mid_x, mid_y) &&
                    !spanSpares(clip, corner_z_mm)) {
                    return true;
                }
            }
            return false;
        };
        // The cut of every cell a loop or a span cut divides, drawn or not, and its pieces'
        // vertices, which the cells around it weld into their edges.
        std::size_t const cell_count = static_cast<std::size_t>(total_cells_x) * total_cells_y;
        std::vector<std::optional<CellCut>> cuts(clips.empty() ? 0 : cell_count);
        std::vector<std::vector<XY>> cut_points(cuts.size());
        std::vector<bool> span_cut(cuts.size(), false);
        for (std::uint32_t iy = 0; iy < total_cells_y && !clips.empty(); ++iy) {
            for (std::uint32_t ix = 0; ix < total_cells_x; ++ix) {
                std::size_t const cell = static_cast<std::size_t>(iy) * total_cells_x + ix;
                std::array<double, 4> const z = corner_mm_of(ix, iy);
                std::array<XY, 4> const xy = corner_xy_of(ix, iy);
                double const mid_x = (xy[0].x + xy[2].x) * 0.5;
                double const mid_y = (xy[0].y + xy[2].y) * 0.5;
                bool cut_here = !cell_segs[cell].empty();
                bool const touched = span_touches(cell_segs[cell], mid_x, mid_y, z);
                if (!cut_here && touched && drawnAt(clips, bounded, mid_x, mid_y)) {
                    cut_here = spanCoverAt(clips, mid_x, mid_y, z) == SpanCover::k_mixed;
                }
                if (!cut_here) continue;
                span_cut[cell] = touched;
                bool const split45 = terrainSquareSplit45(z[0], z[1], z[3], z[2]);
                cuts[cell] = cutCell(clips, cell_segs[cell], xy, z, split45);
                cut_points[cell] = cutVertices(*cuts[cell]);
            }
        }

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

                        float const height_m = layer.heights_m[idx];
                        if (bounded && !pairSampleInUse(map, *pair_ceiling, ix, iy)) continue;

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
                // A cell with a corner that emitted no vertex emits nothing.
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
                        std::uint32_t const ix = ix_start + lx;
                        std::uint32_t const iy = iy_start + ly;
                        double const mid_x = (static_cast<double>(lattice[c00].position[0]) +
                                              lattice[c00 + verts_x + 1].position[0]) *
                                             0.5;
                        double const mid_y = (static_cast<double>(lattice[c00].position[1]) +
                                              lattice[c00 + verts_x + 1].position[1]) *
                                             0.5;
                        std::array<double, 4> const raw_z = {
                            static_cast<double>(layer.heights_m[sample_index(ix, iy)]),
                            static_cast<double>(layer.heights_m[sample_index(ix + 1, iy)]),
                            static_cast<double>(layer.heights_m[sample_index(ix + 1, iy + 1)]),
                            static_cast<double>(layer.heights_m[sample_index(ix, iy + 1)])};
                        std::array<double, 4> const corner_z_mm = {
                            raw_z[0] * 1000.0, raw_z[1] * 1000.0, raw_z[2] * 1000.0,
                            raw_z[3] * 1000.0};
                        std::size_t const cell = static_cast<std::size_t>(iy) * total_cells_x + ix;
                        std::vector<SegRef> const* cell_refs = nullptr;
                        bool span_touched = false;
                        if (!clips.empty()) {
                            cell_refs = &cell_segs[cell];
                            span_touched = span_touches(*cell_refs, mid_x, mid_y, corner_z_mm);
                        }

                        // A hidden face (see buildTerrainChunks): the group rule where
                        // this layer is whole and neither a carving void is listed nor a
                        // span clip touches the cell, otherwise every corner shared with
                        // the layer directly below.
                        bool drop = shared_with_below(sample_index(ix, iy)) &&
                                    shared_with_below(sample_index(ix + 1, iy)) &&
                                    shared_with_below(sample_index(ix, iy + 1)) &&
                                    shared_with_below(sample_index(ix + 1, iy + 1));
                        if (same_grid && cell_state(li, ix, iy) == CellState::k_whole &&
                            !carve_near(ix, iy) && !span_touched) {
                            drop = !group_draws(li, ix, iy);
                        }
                        if (drop) continue;

                        bool clipped = cell_refs != nullptr && !cell_refs->empty();
                        if (cell_refs != nullptr && cell_refs->empty()) {
                            if (!drawnAt(clips, bounded, mid_x, mid_y)) continue;
                            if (span_touched) {
                                SpanCover const cover =
                                    spanCoverAt(clips, mid_x, mid_y, corner_z_mm);
                                if (cover == SpanCover::k_cut) continue;
                                clipped = cover == SpanCover::k_mixed;
                            }
                        }
                        if (cell_refs == nullptr) {
                            pushCellDiagonalTriangles({i00, i10, i11, i01}, raw_z, &chunk.indices);
                            continue;
                        }
                        std::vector<XY> loop_points = cell_points[cell];
                        for (SegRef const& ref : *cell_refs) {
                            loop_points.push_back(loopXY(clips[ref.clip], ref.seg));
                            loop_points.push_back(loopXY(clips[ref.clip], ref.seg + 1));
                        }
                        std::vector<std::size_t> around{cell};
                        if (ix > 0) around.push_back(cell - 1);
                        if (ix + 1 < total_cells_x) around.push_back(cell + 1);
                        if (iy > 0) around.push_back(cell - total_cells_x);
                        if (iy + 1 < total_cells_y) around.push_back(cell + total_cells_x);
                        bool const span_near =
                            std::any_of(around.begin(), around.end(),
                                        [&](std::size_t k) { return span_cut[k]; });
                        std::vector<XY> weld_points = loop_points;
                        if (span_near) {
                            for (std::size_t const k : around) {
                                weld_points.insert(weld_points.end(), cut_points[k].begin(),
                                                   cut_points[k].end());
                            }
                        }
                        std::array<XY, 4> const corner_xy = corner_xy_of(ix, iy);
                        bool const split45 =
                            terrainSquareSplit45(raw_z[0], raw_z[1], raw_z[3], raw_z[2]);
                        if (!clipped && !(span_near && pointOnCellEdge(corner_xy, weld_points))) {
                            pushCellDiagonalTriangles({i00, i10, i11, i01}, raw_z, &chunk.indices);
                            continue;
                        }
                        std::array<TerrainVertex, 4> const corners = {
                            lattice[c00], lattice[c00 + 1], lattice[c00 + verts_x + 1],
                            lattice[c00 + verts_x]};
                        emitClippedCell(
                            map, li, clips, clipped ? *cuts[cell] : wholeCell(corner_xy, split45),
                            loop_points, weld_points, span_near ? k_clip_weld_mm : k_clip_snap_mm,
                            span_near, bounded, corners, corner_z_mm, split45, &chunk, &min_x,
                            &max_x, &min_y, &max_y);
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

}  // namespace

std::vector<TerrainChunk> buildTerrainChunks(GameMap const& map, int cells_per_chunk) {
    return buildChunks(map, cells_per_chunk, std::nullopt);
}

std::vector<TerrainChunk> buildCutawayChunks(GameMap const& map, std::size_t layer,
                                             int cells_per_chunk) {
    return buildChunks(map, cells_per_chunk, layer);
}

HeightRangeMm heightRangeMm(GameMap const& map) {
    float min_m = std::numeric_limits<float>::infinity();
    float max_m = -std::numeric_limits<float>::infinity();
    for (std::size_t li = 0; li < map.layers.size(); ++li) {
        MapLayer const& layer = map.layers[li];
        std::optional<std::size_t> const pair_ceiling = boundedPairCeiling(map, li);
        for (std::size_t i = 0; i < layer.heights_m.size(); ++i) {
            float const h = layer.heights_m[i];
            if (pair_ceiling.has_value() && layer.grid_width > 0 &&
                !pairSampleInUse(map, *pair_ceiling,
                                 static_cast<std::uint32_t>(i % layer.grid_width),
                                 static_cast<std::uint32_t>(i / layer.grid_width))) {
                continue;
            }
            min_m = std::min(min_m, h);
            max_m = std::max(max_m, h);
        }
    }
    if (min_m > max_m) return HeightRangeMm{};
    return HeightRangeMm{min_m * 1000.0f, max_m * 1000.0f};
}

}  // namespace unbound::render3d
