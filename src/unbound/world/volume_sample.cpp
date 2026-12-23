/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/volume_sample.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "src/unbound/world/terrain_square.hpp"

namespace unbound {

namespace {

constexpr double k_inf = std::numeric_limits<double>::infinity();
// Tolerance for treating two interval bounds as touching (merge) or a region
// span as landing exactly on an existing one. Heights come from float32
// storage, triangle-interpolated (world/terrain_square.hpp); this is
// generous relative to that error while staying far tighter than any real
// gap the game authors.
constexpr double k_touch_eps_mm = 1e-6;

// Clamping fractional-position lookup for one grid axis; mirrors
// sampleGround's own walk so a layer-0 query lands on the identical cell and
// (xp, yp) fraction.
void gridAxis(double world_mm, double cell_size_m, std::uint32_t grid_count, int* i0, int* i1,
              double* frac) {
    double const cell_size_mm = cell_size_m * 1000.0;
    double cell_pos = grid_count > 0 ? world_mm / cell_size_mm : 0.0;
    if (cell_pos < 0.0) cell_pos = 0.0;
    double const max_pos = static_cast<double>(grid_count > 0 ? grid_count - 1 : 0);
    if (cell_pos > max_pos) cell_pos = max_pos;

    *i0 = static_cast<int>(cell_pos);
    *i1 = (*i0 + 1 <= static_cast<int>(max_pos)) ? *i0 + 1 : *i0;
    *frac = cell_pos - static_cast<double>(*i0);
}

// Round-half-up nearest column, so a point query and the region index it reads
// against agree on which cell owns a given world position.
int nearestColumnIndex(double grid_mm, double cell_size_m, std::uint32_t grid_count) {
    double const cell_size_mm = cell_size_m * 1000.0;
    double const cell_pos = grid_count > 0 ? grid_mm / cell_size_mm : 0.0;
    double rounded = std::floor(cell_pos + 0.5);
    double const max_idx = static_cast<double>(grid_count > 0 ? grid_count - 1 : 0);
    if (rounded < 0.0) rounded = 0.0;
    if (rounded > max_idx) rounded = max_idx;
    return static_cast<int>(rounded);
}

struct UnitNormal {
    double x = 0.0;
    double y = 0.0;
    double z = 1.0;
};

UnitNormal normalizeOrUp(double const raw[3]) {
    double const len = std::sqrt(raw[0] * raw[0] + raw[1] * raw[1] + raw[2] * raw[2]);
    if (len <= 1e-9) return UnitNormal{};
    return UnitNormal{raw[0] / len, raw[1] / len, raw[2] / len};
}

// The single cell owning world (x_mm, y_mm), against layer 0's grid (every
// layer and the region index share one grid geometry). Nullopt for an empty
// map.
std::optional<std::size_t> columnCellIndex(GameMap const& map, double x_mm, double y_mm) {
    if (map.layers.empty()) return std::nullopt;
    MapLayer const& grid = map.layers[0];
    if (grid.grid_width == 0 || grid.grid_height == 0) return std::nullopt;
    double const x_grid_mm = x_mm + map.width_m * 1000.0 / 2.0;
    double const y_grid_mm = y_mm + map.depth_m * 1000.0 / 2.0;
    int const ix = nearestColumnIndex(x_grid_mm, map.cell_size_m, grid.grid_width);
    int const iy = nearestColumnIndex(y_grid_mm, map.cell_size_m, grid.grid_height);
    return static_cast<std::size_t>(iy) * grid.grid_width + static_cast<std::size_t>(ix);
}

// The ascending region ids indexed at one cell, or an empty span for an
// out-of-range/unbuilt index.
std::span<std::uint32_t const> cellRegionIds(GameMap const& map, std::size_t cell) {
    if (map.region_index_offsets.size() <= cell + 1) return {};
    std::uint32_t const begin = map.region_index_offsets[cell];
    std::uint32_t const end = map.region_index_offsets[cell + 1];
    return std::span<std::uint32_t const>{map.region_index_ids}.subspan(begin, end - begin);
}

// The inclusive column-index box a footprint's AABB overlaps on layer 0's
// grid (region index geometry). Invalid for an empty grid.
struct FootprintColumnRange {
    int ix_lo = 0;
    int ix_hi = 0;
    int iy_lo = 0;
    int iy_hi = 0;
    bool valid = false;
};

FootprintColumnRange footprintColumnRange(GameMap const& map, double x_mm, double y_mm,
                                          double radius_mm) {
    if (map.layers.empty()) return {};
    MapLayer const& grid = map.layers[0];
    if (grid.grid_width == 0 || grid.grid_height == 0) return {};
    double const half_w_mm = map.width_m * 1000.0 / 2.0;
    double const half_d_mm = map.depth_m * 1000.0 / 2.0;
    FootprintColumnRange range;
    range.ix_lo =
        nearestColumnIndex(x_mm - radius_mm + half_w_mm, map.cell_size_m, grid.grid_width);
    range.ix_hi =
        nearestColumnIndex(x_mm + radius_mm + half_w_mm, map.cell_size_m, grid.grid_width);
    range.iy_lo =
        nearestColumnIndex(y_mm - radius_mm + half_d_mm, map.cell_size_m, grid.grid_height);
    range.iy_hi =
        nearestColumnIndex(y_mm + radius_mm + half_d_mm, map.cell_size_m, grid.grid_height);
    range.valid = true;
    return range;
}

// Every region id indexed by any cell the footprint's AABB overlaps, sorted
// ascending and deduplicated: visit a superset of columns, union the
// candidates, and let the exact shape test downstream decide.
std::vector<std::uint32_t> footprintCandidateRegions(GameMap const& map, double x_mm, double y_mm,
                                                     double radius_mm) {
    FootprintColumnRange const range = footprintColumnRange(map, x_mm, y_mm, radius_mm);
    if (!range.valid) return {};
    MapLayer const& grid = map.layers[0];
    std::vector<std::uint32_t> ids;
    for (int iy = range.iy_lo; iy <= range.iy_hi; ++iy) {
        for (int ix = range.ix_lo; ix <= range.ix_hi; ++ix) {
            std::size_t const cell = static_cast<std::size_t>(iy) * grid.grid_width + ix;
            std::span<std::uint32_t const> const cell_ids = cellRegionIds(map, cell);
            ids.insert(ids.end(), cell_ids.begin(), cell_ids.end());
        }
    }
    std::ranges::sort(ids);
    ids.erase(std::ranges::unique(ids).begin(), ids.end());
    return ids;
}

bool pointInRegionShape(GameMap const& map, Region const& r, double x, double y) {
    return pointInPlanShape(map, planShapeOf(r), x, y);
}

// A region's resolved vertical span AT ONE WORLD COLUMN -- k_layer_gap/
// k_layer_offset read the named layer's height at (x_mm, y_mm), not at the
// region's own plan-view center, so a curved slab's shaft meets the floor and
// ceiling at the interpolated height wherever it is queried. `valid` is false
// for a degenerate/empty span (an out-of-range base_layer or z_min >= z_max)
// -- never propagated as a bound.
struct ResolvedSpan {
    double z0_mm = 0.0;
    double z1_mm = 0.0;
    bool valid = false;
    // Both bounds exist and z0_mm <= z1_mm; `valid` additionally needs z0_mm < z1_mm.
    bool resolved = false;
    // Set only for k_layer_gap, where z0/z1 are a real layer's own surface --
    // nullopt means this bound is an analytic flat cut, not a layer.
    std::optional<std::size_t> z0_layer;
    std::optional<std::size_t> z1_layer;
};

// Layer index whose own surface exactly produced z0/z1 (k_layer_gap only --
// z0/z1 there ARE base_layer/base_layer+1's heights), so a caller can report
// that layer's baked normal instead of a flat cut. nullopt for
// k_layer_offset/k_z_span, which really are flat horizontal cuts.
ResolvedSpan resolveRegionSpan(GameMap const& map, Region const& r, double x_mm, double y_mm);

// Forward-declared: layerSurfaceAt is the public entry point below, but
// resolveRegionSpan (an internal helper) needs it too.
// The square of `layer_index` under (x_mm, y_mm): its four corner indices and the triangle
// weights layerSurfaceAt blends them with; `valid` false for a missing or empty layer.
struct LayerSquare {
    bool valid = false;
    std::size_t i00 = 0;
    std::size_t i10 = 0;
    std::size_t i01 = 0;
    std::size_t i11 = 0;
    TerrainSquareWeights weights{};
};

LayerSquare layerSquareAt(GameMap const& map, std::size_t layer_index, double x_mm, double y_mm) {
    LayerSquare square;
    if (layer_index >= map.layers.size()) return square;
    MapLayer const& layer = map.layers[layer_index];
    if (layer.grid_width == 0 || layer.grid_height == 0) return square;

    double const x_grid_mm = x_mm + map.width_m * 1000.0 / 2.0;
    double const y_grid_mm = y_mm + map.depth_m * 1000.0 / 2.0;
    int ix0 = 0, ix1 = 0, iy0 = 0, iy1 = 0;
    double fx = 0.0, fy = 0.0;
    gridAxis(x_grid_mm, map.cell_size_m, layer.grid_width, &ix0, &ix1, &fx);
    gridAxis(y_grid_mm, map.cell_size_m, layer.grid_height, &iy0, &iy1, &fy);

    auto const cell_index = [&](int ix, int iy) -> std::size_t {
        return static_cast<std::size_t>(iy) * layer.grid_width + static_cast<std::size_t>(ix);
    };
    std::size_t const i00 = cell_index(ix0, iy0);
    std::size_t const i10 = cell_index(ix1, iy0);
    std::size_t const i01 = cell_index(ix0, iy1);
    std::size_t const i11 = cell_index(ix1, iy1);

    // Two triangles per square, the least-deviation diagonal (world/
    // terrain_square.hpp), not a smooth bilinear blend of all four corners.
    bool const split45 = terrainSquareSplit45(layer.heights_m[i00], layer.heights_m[i10],
                                              layer.heights_m[i01], layer.heights_m[i11]);
    square.valid = true;
    square.i00 = i00;
    square.i10 = i10;
    square.i01 = i01;
    square.i11 = i11;
    square.weights = terrainSquareWeights(split45, fx, fy);
    return square;
}

// The height in mm layerSurfaceAt reports for `square` of `layer`.
double layerSquareHeightMm(MapLayer const& layer, LayerSquare const& square) {
    double const height_m =
        terrainSquareBlend(square.weights, layer.heights_m[square.i00], layer.heights_m[square.i10],
                           layer.heights_m[square.i01], layer.heights_m[square.i11]);
    return height_m * 1000.0;
}

LayerSurface layerSurfaceAtImpl(GameMap const& map, std::size_t layer_index, double x_mm,
                                double y_mm) {
    LayerSurface out;
    LayerSquare const square = layerSquareAt(map, layer_index, x_mm, y_mm);
    if (!square.valid) return out;
    MapLayer const& layer = map.layers[layer_index];
    std::size_t const i00 = square.i00;
    std::size_t const i10 = square.i10;
    std::size_t const i01 = square.i01;
    std::size_t const i11 = square.i11;
    TerrainSquareWeights const& weights = square.weights;
    double normal[3] = {0.0, 0.0, 1.0};
    for (int c = 0; c < 3; ++c) {
        double const n00 = layer.normals_xyz_m[i00 * 3 + c];
        double const n10 = layer.normals_xyz_m[i10 * 3 + c];
        double const n01 = layer.normals_xyz_m[i01 * 3 + c];
        double const n11 = layer.normals_xyz_m[i11 * 3 + c];
        normal[c] = terrainSquareBlend(weights, n00, n10, n01, n11);
    }

    out.height_mm = layerSquareHeightMm(layer, square) * mm;
    UnitNormal const n = normalizeOrUp(normal);
    out.normal_x = n.x;
    out.normal_y = n.y;
    out.normal_z = n.z;
    return out;
}

ResolvedSpan resolveRegionSpan(GameMap const& map, Region const& r, double x_mm, double y_mm) {
    double z0 = 0.0, z1 = 0.0;
    switch (r.extent) {
        case RegionExtent::k_layer_gap: {
            std::size_t const hi_layer = static_cast<std::size_t>(r.base_layer) + 1;
            if (hi_layer >= map.layers.size()) return {};
            double const h0 =
                layerSurfaceAtImpl(map, r.base_layer, x_mm, y_mm).height_mm.numerical_value_in(mm);
            double const h1 =
                layerSurfaceAtImpl(map, hi_layer, x_mm, y_mm).height_mm.numerical_value_in(mm);
            ResolvedSpan out;
            if (h0 < h1) {
                out.z0_mm = h0;
                out.z1_mm = h1;
                out.z0_layer = r.base_layer;
                out.z1_layer = hi_layer;
            } else {
                out.z0_mm = h1;
                out.z1_mm = h0;
                out.z0_layer = hi_layer;
                out.z1_layer = r.base_layer;
            }
            out.resolved = true;
            out.valid = out.z0_mm < out.z1_mm;
            return out;
        }
        case RegionExtent::k_layer_offset: {
            if (r.base_layer >= map.layers.size()) return {};
            double const h =
                layerSurfaceAtImpl(map, r.base_layer, x_mm, y_mm).height_mm.numerical_value_in(mm);
            z0 = h + r.z_min_mm;
            z1 = h + r.z_max_mm;
            if (z0 > z1) std::swap(z0, z1);
            break;
        }
        case RegionExtent::k_z_span: {
            z0 = r.z_min_mm;
            z1 = r.z_max_mm;
            if (z0 > z1) std::swap(z0, z1);
            break;
        }
    }
    if (!(z0 < z1)) return {};
    ResolvedSpan out;
    out.z0_mm = z0;
    out.z1_mm = z1;
    out.resolved = true;
    out.valid = true;
    return out;
}

// Internal working interval: raw double mm (±infinity sentinels allowed) plus
// the same bound provenance the public SolidInterval carries.
struct WorkBound {
    double height_mm = 0.0;
    FaceId face;
    double normal_x = 0.0;
    double normal_y = 0.0;
    double normal_z = 1.0;
};

struct WorkInterval {
    double lo_mm = -k_inf;
    double hi_mm = k_inf;
    std::optional<WorkBound> lower;
    std::optional<WorkBound> upper;
};

// One layer's height and normal at this column.
struct LayerSample {
    double height_mm = 0.0;
    double normal_x = 0.0, normal_y = 0.0, normal_z = 1.0;
};

WorkBound layerBound(std::size_t layer_index, LayerSample const& s, bool upward) {
    WorkBound b;
    b.height_mm = s.height_mm;
    b.face = FaceId{FaceOrigin::k_layer, static_cast<std::uint32_t>(layer_index)};
    double const sign = upward ? 1.0 : -1.0;
    b.normal_x = sign * s.normal_x;
    b.normal_y = sign * s.normal_y;
    b.normal_z = sign * s.normal_z;
    return b;
}

/// \brief Whether `r` is a footprint region of a bounded layer pair.
/// \detail True for a k_solid, k_layer_gap region whose base layer is odd, has a layer above it
///   and is flagged MapLayer::pair_bounded; such a region contributes through layer parity, not
///   the region pass. On layer 0, an even layer or a top layer the flag is ignored.
bool isPairFootprint(GameMap const& map, Region const& r) {
    return r.sign == RegionSign::k_solid && r.extent == RegionExtent::k_layer_gap &&
           r.base_layer % 2 == 1 && r.base_layer + 1 < map.layers.size() &&
           map.layers[r.base_layer].pair_bounded;
}

/// \brief Whether the pair whose ceiling is `ceiling_layer` takes part in layer parity at (x, y).
/// \detail Always true for a pair that is not bounded; a bounded pair is present only where
///   (x, y) lies in the shape of one of its footprint regions, found through the per-cell region
///   index. The callers do not clamp a point outside the map's extent: its candidates come from
///   the nearest border cell (as columnCellIndex clamps) and the unclamped point is tested against
///   their shapes.
/// \pre `ceiling_layer` < map.layers.size().
bool pairPresentAt(GameMap const& map, std::size_t ceiling_layer, double x_mm, double y_mm) {
    if (!map.layers[ceiling_layer].pair_bounded) return true;
    std::optional<std::size_t> const cell = columnCellIndex(map, x_mm, y_mm);
    if (!cell.has_value() || map.region_index_offsets.size() <= *cell + 1) return false;
    for (std::uint32_t index = map.region_index_offsets[*cell];
         index < map.region_index_offsets[*cell + 1]; ++index) {
        Region const& r = map.regions[map.region_index_ids[index]];
        if (r.base_layer == ceiling_layer && isPairFootprint(map, r) &&
            pointInRegionShape(map, r, x_mm, y_mm)) {
            return true;
        }
    }
    return false;
}

void buildBaseParity(GameMap const& map, double x_mm, double y_mm,
                     std::vector<LayerSample>& samples, std::vector<WorkInterval>& intervals) {
    std::size_t const n = map.layers.size();
    samples.resize(n);
    intervals.clear();
    for (std::size_t li = 0; li < n; ++li) {
        LayerSurface const s = layerSurfaceAtImpl(map, li, x_mm, y_mm);
        double const h = s.height_mm.numerical_value_in(mm);
        samples[li] = {h, s.normal_x, s.normal_y, s.normal_z};
    }

    if (n == 0) return;

    intervals.reserve(n / 2 + 1);
    // (-inf, h[0]]: bedrock, standable top is layer 0's own baked normal.
    {
        WorkInterval iv;
        iv.lo_mm = -k_inf;
        iv.hi_mm = samples[0].height_mm;
        iv.upper = layerBound(0, samples[0], /*upward=*/true);
        intervals.push_back(iv);
    }

    std::size_t i = 1;
    while (i < n) {
        bool const has_partner = i + 1 < n;
        if (has_partner) {
            LayerSample const& lo = samples[i];
            LayerSample const& hi = samples[i + 1];
            if (lo.height_mm < hi.height_mm && pairPresentAt(map, i, x_mm, y_mm)) {
                WorkInterval iv;
                iv.lo_mm = lo.height_mm;
                iv.hi_mm = hi.height_mm;
                iv.lower = layerBound(i, lo, /*upward=*/false);
                iv.upper = layerBound(i + 1, hi, /*upward=*/true);
                intervals.push_back(iv);
            }
            // A degenerate or inverted pair contributes no slab; i still advances by 2.
        } else {
            // Unpaired trailing odd layer: rock above it forever.
            WorkInterval iv;
            iv.lo_mm = samples[i].height_mm;
            iv.hi_mm = k_inf;
            iv.lower = layerBound(i, samples[i], /*upward=*/false);
            intervals.push_back(iv);
        }
        i += 2;
    }
}

// Subtracts [z0, z1] from `intervals` (sorted ascending, disjoint). The two
// bounds this can newly expose are supplied by the caller (`bound_at_z0` --
// standable, the rock left below the void; `bound_at_z1` -- ceiling, the rock
// left above it) already carrying the right face/normal, since only the
// caller (solidIntervals) knows whether z0/z1 coincide with a real layer
// surface. Order is preserved.
void subtractSpan(std::vector<WorkInterval>* intervals, double z0, double z1,
                  WorkBound const& bound_at_z0, WorkBound const& bound_at_z1) {
    thread_local std::vector<WorkInterval> result;
    result.clear();
    for (WorkInterval const& iv : *intervals) {
        if (iv.hi_mm <= z0 || iv.lo_mm >= z1) {
            result.push_back(iv);
            continue;
        }
        if (iv.lo_mm < z0) {
            WorkInterval left;
            left.lo_mm = iv.lo_mm;
            left.hi_mm = z0;
            left.lower = iv.lower;
            left.upper = bound_at_z0;
            result.push_back(left);
        }
        if (iv.hi_mm > z1) {
            WorkInterval right;
            right.lo_mm = z1;
            right.hi_mm = iv.hi_mm;
            right.lower = bound_at_z1;
            right.upper = iv.upper;
            result.push_back(right);
        }
        // Else: iv fully consumed by the void span -- dropped.
    }
    std::swap(*intervals, result);
}

// Adds [z0, z1] into `intervals`, merging with anything it overlaps or
// touches; the surviving outer bound at each end is whichever reaches
// further (an existing bound wins a tie, since it predates this fill).
// `bound_at_z0`/`bound_at_z1` are this fill's own two bounds (ceiling-side at
// z0, standable-side at z1), pre-built by the caller so a k_layer_gap fill's
// coincident layer normal survives even when this span doesn't end up
// surviving the merge.
void addSpan(std::vector<WorkInterval>* intervals, double z0, double z1,
             WorkBound const& bound_at_z0, WorkBound const& bound_at_z1) {
    double merged_lo = z0;
    double merged_hi = z1;
    std::optional<WorkBound> merged_lower = bound_at_z0;
    std::optional<WorkBound> merged_upper = bound_at_z1;

    thread_local std::vector<WorkInterval> before;
    thread_local std::vector<WorkInterval> after;
    before.clear();
    after.clear();
    for (WorkInterval const& iv : *intervals) {
        bool const touches = !(iv.hi_mm < merged_lo || iv.lo_mm > merged_hi);
        if (!touches) {
            (iv.hi_mm < merged_lo ? before : after).push_back(iv);
            continue;
        }
        if (iv.lo_mm <= merged_lo) {
            merged_lo = iv.lo_mm;
            merged_lower = iv.lower;
        }
        if (iv.hi_mm >= merged_hi) {
            merged_hi = iv.hi_mm;
            merged_upper = iv.upper;
        }
    }

    WorkInterval merged;
    merged.lo_mm = merged_lo;
    merged.hi_mm = merged_hi;
    merged.lower = merged_lower;
    merged.upper = merged_upper;
    before.push_back(merged);
    before.insert(before.end(), after.begin(), after.end());
    std::swap(*intervals, before);
}

// Merges touching/overlapping intervals in a sorted list, dropping interior
// bounds -- the converging-cavern case: a ceiling that has descended exactly
// onto its floor leaves no zero-thickness face, just solid rock straight
// through.
// Compacts in place: entry `kept` is the last merged interval, and every later input entry
// either extends it or becomes the next one.
void mergeTouching(std::vector<WorkInterval>* intervals) {
    if (intervals->empty()) return;
    std::vector<WorkInterval>& list = *intervals;
    std::size_t kept = 0;
    for (std::size_t i = 1; i < list.size(); ++i) {
        WorkInterval& last = list[kept];
        WorkInterval const& cur = list[i];
        if (cur.lo_mm <= last.hi_mm + k_touch_eps_mm) {
            if (cur.hi_mm > last.hi_mm) {
                last.hi_mm = cur.hi_mm;
                last.upper = cur.upper;
            }
        } else {
            ++kept;
            if (kept != i) list[kept] = cur;
        }
    }
    list.resize(kept + 1);
}

// One bound a region span contributes at `height_mm`: the region's face id
// always, but the normal is the COINCIDENT layer's own baked normal (signed
// for `upward`) when `coincident_layer` names one (a k_layer_gap bound, which
// sits exactly on that layer's surface) -- the truthful tilt/curve there --
// else a flat +/-z cut, which is what k_layer_offset/k_z_span genuinely are.
WorkBound makeRegionBound(GameMap const& map, std::uint32_t region_id, double height_mm,
                          std::optional<std::size_t> coincident_layer, bool upward, double x_mm,
                          double y_mm) {
    WorkBound b;
    b.height_mm = height_mm;
    b.face = FaceId{FaceOrigin::k_region, region_id};
    double const sign = upward ? 1.0 : -1.0;
    if (coincident_layer.has_value()) {
        LayerSurface const s = layerSurfaceAtImpl(map, *coincident_layer, x_mm, y_mm);
        b.normal_x = sign * s.normal_x;
        b.normal_y = sign * s.normal_y;
        b.normal_z = sign * s.normal_z;
    } else {
        b.normal_z = sign;
    }
    return b;
}

}  // namespace

LayerSurface layerSurfaceAt(GameMap const& map, std::size_t layer_index, MilliMeterF64 x_mm,
                            MilliMeterF64 y_mm) {
    return layerSurfaceAtImpl(map, layer_index, x_mm.numerical_value_in(mm),
                              y_mm.numerical_value_in(mm));
}

namespace {

// The merged work intervals of solidIntervals at (x, y), written into `intervals` (cleared
// first); `samples` is scratch. Allocates only when a scratch vector must grow. When
// `skip_region` is set, that region is left out of the composition, as if the map lacked it.
void solidWorkIntervals(GameMap const& map, double x, double y, std::vector<LayerSample>& samples,
                        std::vector<WorkInterval>& intervals,
                        std::optional<std::uint32_t> skip_region = std::nullopt) {
    buildBaseParity(map, x, y, samples, intervals);

    std::optional<std::size_t> const cell = columnCellIndex(map, x, y);
    if (cell.has_value() && map.region_index_offsets.size() > *cell + 1) {
        std::uint32_t const begin = map.region_index_offsets[*cell];
        std::uint32_t const end = map.region_index_offsets[*cell + 1];
        for (std::uint32_t index = begin; index < end; ++index) {
            std::uint32_t const region_id = map.region_index_ids[index];
            if (skip_region.has_value() && *skip_region == region_id) continue;
            Region const& r = map.regions[region_id];
            if (!pointInRegionShape(map, r, x, y)) continue;
            if (isPairFootprint(map, r)) continue;
            ResolvedSpan const span = resolveRegionSpan(map, r, x, y);
            if (!span.valid) continue;
            if (r.sign == RegionSign::k_void) {
                // A void's z0 bound is what's left standable below it; z1 is
                // the ceiling left above it.
                WorkBound const at_z0 =
                    makeRegionBound(map, region_id, span.z0_mm, span.z0_layer, true, x, y);
                WorkBound const at_z1 =
                    makeRegionBound(map, region_id, span.z1_mm, span.z1_layer, false, x, y);
                subtractSpan(&intervals, span.z0_mm, span.z1_mm, at_z0, at_z1);
            } else {
                // A solid fill's z0 bound is its own underside (ceiling-like);
                // z1 is its own standable top.
                WorkBound const at_z0 =
                    makeRegionBound(map, region_id, span.z0_mm, span.z0_layer, false, x, y);
                WorkBound const at_z1 =
                    makeRegionBound(map, region_id, span.z1_mm, span.z1_layer, true, x, y);
                addSpan(&intervals, span.z0_mm, span.z1_mm, at_z0, at_z1);
            }
        }
    }

    mergeTouching(&intervals);
}

// Whether `z` lies in one of buildBaseParity's intervals at (x, y), from the layer heights alone
// (the same heights layerSurfaceAt reports; no normals, no allocation). Membership in the union
// is what solidIntervals' merge preserves, so this equals pointInSolidColumn for a column without
// regions.
bool pointInLayerParity(GameMap const& map, double x, double y, double z) {
    std::size_t const n = map.layers.size();
    if (n == 0) return false;
    auto const height_at = [&](std::size_t li) {
        LayerSquare const square = layerSquareAt(map, li, x, y);
        return square.valid ? layerSquareHeightMm(map.layers[li], square) : 0.0;
    };
    double const ground = height_at(0);
    if (z <= ground) return true;
    for (std::size_t i = 1; i < n; i += 2) {
        double const lo = height_at(i);
        if (i + 1 < n) {
            double const hi = height_at(i + 1);
            if (lo < hi && z >= lo && z <= hi && pairPresentAt(map, i, x, y)) {
                return true;
            }
        } else if (z >= lo) {
            return true;
        }
    }
    return false;
}

}  // namespace

bool pointInSolidColumn(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm,
                        MilliMeterF64 z_mm) {
    double const x = x_mm.numerical_value_in(mm);
    double const y = y_mm.numerical_value_in(mm);
    std::optional<std::size_t> const cell = columnCellIndex(map, x, y);
    bool const has_regions = cell.has_value() && map.region_index_offsets.size() > *cell + 1 &&
                             map.region_index_offsets[*cell] < map.region_index_offsets[*cell + 1];
    if (!has_regions) return pointInLayerParity(map, x, y, z_mm.numerical_value_in(mm));
    thread_local std::vector<LayerSample> samples;
    thread_local std::vector<WorkInterval> intervals;
    solidWorkIntervals(map, x_mm.numerical_value_in(mm), y_mm.numerical_value_in(mm), samples,
                       intervals);
    double const z = z_mm.numerical_value_in(mm);
    for (WorkInterval const& iv : intervals) {
        bool const above_lower = !iv.lower.has_value() || z >= iv.lower->height_mm;
        bool const below_upper = !iv.upper.has_value() || z <= iv.upper->height_mm;
        if (above_lower && below_upper) return true;
    }
    return false;
}

namespace {

/// \brief The public form of merged work intervals written into `out` (cleared first): the same
///   heights, faces and normals.
void toSolidIntervals(std::vector<WorkInterval> const& intervals, std::vector<SolidInterval>* out) {
    out->clear();
    auto const to_bound = [](WorkBound const& w) {
        IntervalBound b;
        b.height_mm = w.height_mm * mm;
        b.face = w.face;
        b.normal_x = w.normal_x;
        b.normal_y = w.normal_y;
        b.normal_z = w.normal_z;
        return b;
    };
    for (WorkInterval const& iv : intervals) {
        SolidInterval si;
        if (iv.lower.has_value()) si.lower = to_bound(*iv.lower);
        if (iv.upper.has_value()) si.upper = to_bound(*iv.upper);
        out->push_back(si);
    }
}

}  // namespace

void solidIntervalsInto(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm,
                        std::vector<SolidInterval>* out) {
    thread_local std::vector<LayerSample> samples;
    thread_local std::vector<WorkInterval> intervals;
    solidWorkIntervals(map, x_mm.numerical_value_in(mm), y_mm.numerical_value_in(mm), samples,
                       intervals);
    toSolidIntervals(intervals, out);
}

std::vector<SolidInterval> solidIntervals(GameMap const& map, MilliMeterF64 x_mm,
                                          MilliMeterF64 y_mm) {
    std::vector<SolidInterval> out;
    solidIntervalsInto(map, x_mm, y_mm, &out);
    return out;
}

std::vector<SolidInterval> solidIntervalsWithout(GameMap const& map, MilliMeterF64 x_mm,
                                                 MilliMeterF64 y_mm, std::uint32_t region_id) {
    thread_local std::vector<LayerSample> samples;
    thread_local std::vector<WorkInterval> intervals;
    solidWorkIntervals(map, x_mm.numerical_value_in(mm), y_mm.numerical_value_in(mm), samples,
                       intervals, region_id);
    std::vector<SolidInterval> out;
    toSolidIntervals(intervals, &out);
    return out;
}

namespace {

// Closest point on a region's plan-view boundary curve to (x, y): the point
// itself, the shape's own outward normal there (interior -> exterior, before
// any void/solid sign flip), whether (x, y) is inside the shape's interior,
// and the unsigned distance from (x, y) to that boundary point.
struct ShapeBoundary {
    double x_mm = 0.0;
    double y_mm = 0.0;
    double normal_x = 1.0;
    double normal_y = 0.0;
    bool inside = false;
    double unsigned_dist_mm = 0.0;
};

ShapeBoundary circleBoundary(Region const& r, double x, double y) {
    double const dx = x - r.center_x_mm;
    double const dy = y - r.center_y_mm;
    double const d = std::hypot(dx, dy);
    double ux = 1.0, uy = 0.0;
    if (d > 1e-9) {
        ux = dx / d;
        uy = dy / d;
    }
    ShapeBoundary b;
    b.x_mm = r.center_x_mm + ux * r.radius_mm;
    b.y_mm = r.center_y_mm + uy * r.radius_mm;
    b.normal_x = ux;
    b.normal_y = uy;
    b.inside = d <= r.radius_mm;
    b.unsigned_dist_mm = std::abs(d - r.radius_mm);
    return b;
}

ShapeBoundary wallBoundary(Region const& r, double x, double y) {
    double nx = 0.0, ny = 0.0;
    double const d = distancePointToSegment(x, y, r.ax_mm, r.ay_mm, r.bx_mm, r.by_mm, &nx, &ny);
    double const dx = x - nx;
    double const dy = y - ny;
    double ux = 0.0, uy = 0.0;
    if (d > 1e-9) {
        ux = dx / d;
        uy = dy / d;
    } else {
        // On the skeleton itself: fall back to the segment's left-hand
        // perpendicular, a deterministic direction rather than an undefined one.
        double const sx = r.bx_mm - r.ax_mm;
        double const sy = r.by_mm - r.ay_mm;
        double const slen = std::hypot(sx, sy);
        if (slen > 1e-9) {
            ux = -sy / slen;
            uy = sx / slen;
        } else {
            ux = 1.0;
        }
    }
    ShapeBoundary b;
    b.x_mm = nx + ux * r.half_width_mm;
    b.y_mm = ny + uy * r.half_width_mm;
    b.normal_x = ux;
    b.normal_y = uy;
    b.inside = d <= r.half_width_mm;
    b.unsigned_dist_mm = std::abs(d - r.half_width_mm);
    return b;
}

/// Slack (mm) of the box test `edgeBeyond`: far above the rounding of the exact edge tests it saves
/// (below 1e-6 mm at map size), far below any length that matters.
constexpr double k_edge_box_slack_mm = 0.01;

/// \brief Whether the box around edge a-b is farther than `reach + k_edge_box_slack_mm` from the
/// box
///   [x_lo, x_hi] x [y_lo, y_hi]; if so, no point of the edge is within `reach` of any point of it.
/// \detail False for an infinite `reach`. Pure.
bool edgeBeyond(RegionPoint const& a, RegionPoint const& b, double x_lo, double x_hi, double y_lo,
                double y_hi, double reach) {
    double const gap_x =
        std::max({std::min(a.x_mm, b.x_mm) - x_hi, x_lo - std::max(a.x_mm, b.x_mm), 0.0});
    double const gap_y =
        std::max({std::min(a.y_mm, b.y_mm) - y_hi, y_lo - std::max(a.y_mm, b.y_mm), 0.0});
    double const limit = reach + k_edge_box_slack_mm;
    return gap_x * gap_x + gap_y * gap_y > limit * limit;
}

ShapeBoundary polygonBoundary(GameMap const& map, Region const& r, double x, double y) {
    std::size_t const n = r.point_count;
    ShapeBoundary best;
    best.unsigned_dist_mm = k_inf;
    if (n < 3) return best;

    double area2 = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        RegionPoint const& a = map.region_points[r.first_point + i];
        RegionPoint const& b = map.region_points[r.first_point + (i + 1) % n];
        area2 += a.x_mm * b.y_mm - b.x_mm * a.y_mm;
    }
    bool const ccw = area2 > 0.0;

    for (std::size_t i = 0; i < n; ++i) {
        RegionPoint const& a = map.region_points[r.first_point + i];
        RegionPoint const& b = map.region_points[r.first_point + (i + 1) % n];
        if (edgeBeyond(a, b, x, x, y, y, best.unsigned_dist_mm)) continue;
        double nx = 0.0, ny = 0.0;
        double const d = distancePointToSegment(x, y, a.x_mm, a.y_mm, b.x_mm, b.y_mm, &nx, &ny);
        if (d >= best.unsigned_dist_mm) continue;
        double const ex = b.x_mm - a.x_mm;
        double const ey = b.y_mm - a.y_mm;
        double const elen = std::hypot(ex, ey);
        double outx = 1.0, outy = 0.0;
        if (elen > 1e-9) {
            outx = ccw ? ey / elen : -ey / elen;
            outy = ccw ? -ex / elen : ex / elen;
        }
        best.x_mm = nx;
        best.y_mm = ny;
        best.normal_x = outx;
        best.normal_y = outy;
        best.unsigned_dist_mm = d;
    }
    best.inside = pointInPolygon(map, planShapeOf(r), x, y);
    return best;
}

/// \brief Whether any edge of polygon `r` is not `edgeBeyond` `reach` from the box around the path
///   (x0, y0)-(x1, y1).
/// \detail False means that no edge comes within `reach` of any point of the path; true promises
///   nothing. Pure.
/// \pre r.shape == RegionShape::k_polygon.
bool polygonNearPath(GameMap const& map, Region const& r, double x0, double y0, double x1,
                     double y1, double reach) {
    auto const [x_lo, x_hi] = std::minmax({x0, x1});
    auto const [y_lo, y_hi] = std::minmax({y0, y1});
    for (std::uint32_t i = 0; i < r.point_count; ++i) {
        RegionPoint const& a = map.region_points[r.first_point + i];
        RegionPoint const& b = map.region_points[r.first_point + (i + 1) % r.point_count];
        if (!edgeBeyond(a, b, x_lo, x_hi, y_lo, y_hi, reach)) return true;
    }
    return false;
}

ShapeBoundary shapeBoundary(GameMap const& map, Region const& r, double x, double y) {
    switch (r.shape) {
        case RegionShape::k_circle:
            return circleBoundary(r, x, y);
        case RegionShape::k_wall:
            return wallBoundary(r, x, y);
        case RegionShape::k_polygon:
            return polygonBoundary(map, r, x, y);
    }
    return {};
}

/// Height (mm) of a rim of rock a body steps over at an open void's boundary: rock outside the
/// void whose top is at most this far above a cylinder's bottom does not hold it. Authoritative z
/// is a whole millimetre while a surface height is continuous, so a body standing on the ground
/// beside the boundary sits a rounded fraction of a millimetre below or above the rock's top;
/// 2 mm is the same margin bearingFace defaults to.
constexpr double k_wall_step_tolerance_mm = 2.0;

/// \brief Whether `r` is an open void: a k_void region whose extent is k_z_span or
/// k_layer_offset (a k_layer_gap void, a shaft, is not).
bool isOpenVoid(Region const& r) {
    return r.sign == RegionSign::k_void && r.extent != RegionExtent::k_layer_gap;
}

/// \brief Whether the boundary of open void `region_id`, at boundary point (bx, by) where its
/// span is `span`, acts as a wall on a cylinder covering [z_bottom, z_top].
/// \detail A face is a solid interval of the column at (bx, by), composed without this region
/// (layer parity, then every other region in stored order), intersected with the span (closed;
/// a single height counts). True when some face [fa, fb] has fa <= z_top and
/// fb > z_bottom + min(k_wall_step_tolerance_mm, z_top - z_bottom): it reaches the cylinder's
/// height range and its top lies above the step tolerance over the feet, which shrinks to the
/// cylinder's own height for one shorter than the tolerance. So a zero-height cylinder meets
/// the wall at every height in [fa, fb). Pure: the scratch vectors are cleared on every call.
bool voidWallActsOn(GameMap const& map, std::uint32_t region_id, double bx, double by,
                    ResolvedSpan const& span, double z_bottom, double z_top) {
    if (span.z1_mm < z_bottom || span.z0_mm > z_top) return false;
    double const step = std::min(k_wall_step_tolerance_mm, z_top - z_bottom);
    thread_local std::vector<LayerSample> samples;
    thread_local std::vector<WorkInterval> intervals;
    solidWorkIntervals(map, bx, by, samples, intervals, region_id);
    for (WorkInterval const& iv : intervals) {
        double const face_lo = std::max(span.z0_mm, iv.lo_mm);
        double const face_hi = std::min(span.z1_mm, iv.hi_mm);
        if (face_hi < face_lo) continue;
        if (face_lo <= z_top && face_hi > z_bottom + step) return true;
    }
    return false;
}

}  // namespace

std::vector<BoundaryContact> nearestBoundaries(GameMap const& map,
                                               FootprintCylinder const& cylinder) {
    return nearestBoundariesWithin(map, cylinder, k_inf * mm);
}

std::vector<BoundaryContact> nearestBoundariesWithin(GameMap const& map,
                                                     FootprintCylinder const& cylinder,
                                                     MilliMeterF64 reach_mm) {
    double const x = cylinder.x_mm.numerical_value_in(mm);
    double const y = cylinder.y_mm.numerical_value_in(mm);
    double const radius = std::max(0.0, cylinder.radius_mm.numerical_value_in(mm));
    double const z_bottom = cylinder.z_bottom_mm.numerical_value_in(mm);
    double const z_top = cylinder.z_top_mm.numerical_value_in(mm);
    double const reach = reach_mm.numerical_value_in(mm);

    std::vector<BoundaryContact> out;
    for (std::uint32_t const region_id : footprintCandidateRegions(map, x, y, radius)) {
        Region const& r = map.regions[region_id];
        if (r.shape == RegionShape::k_polygon && !polygonNearPath(map, r, x, y, x, y, reach)) {
            continue;
        }
        ShapeBoundary const boundary = shapeBoundary(map, r, x, y);
        if (boundary.unsigned_dist_mm > reach) continue;

        ResolvedSpan const span = resolveRegionSpan(map, r, boundary.x_mm, boundary.y_mm);
        if (!span.valid) continue;
        if (span.z1_mm < z_bottom || span.z0_mm > z_top) continue;
        if (r.sign == RegionSign::k_void && !boundary.inside) continue;
        if (isOpenVoid(r) &&
            !voidWallActsOn(map, region_id, boundary.x_mm, boundary.y_mm, span, z_bottom, z_top)) {
            continue;
        }

        double const sign_factor = r.sign == RegionSign::k_solid ? 1.0 : -1.0;
        double const inside_amount =
            boundary.inside ? boundary.unsigned_dist_mm : -boundary.unsigned_dist_mm;

        BoundaryContact contact;
        contact.face = FaceId{FaceOrigin::k_region, region_id};
        contact.point_x_mm = boundary.x_mm * mm;
        contact.point_y_mm = boundary.y_mm * mm;
        contact.z_bottom_mm = span.z0_mm * mm;
        contact.z_top_mm = span.z1_mm * mm;
        contact.signed_distance_mm = (sign_factor * inside_amount) * mm;
        contact.normal_x = sign_factor * boundary.normal_x;
        contact.normal_y = sign_factor * boundary.normal_y;
        out.push_back(contact);
    }
    return out;
}

namespace {

// A shape's plan-view skeleton: the segment (degenerate to a point for a
// circle) whose `half_width` offset curve IS the shape's boundary. Nullopt for
// a polygon, whose boundary is its own edge chain rather than an offset curve.
struct Skeleton {
    double ax_mm = 0.0;
    double ay_mm = 0.0;
    double bx_mm = 0.0;
    double by_mm = 0.0;
    double half_width_mm = 0.0;
};

std::optional<Skeleton> regionSkeleton(Region const& r) {
    switch (r.shape) {
        case RegionShape::k_circle:
            return Skeleton{r.center_x_mm, r.center_y_mm, r.center_x_mm, r.center_y_mm,
                            r.radius_mm};
        case RegionShape::k_wall:
            return Skeleton{r.ax_mm, r.ay_mm, r.bx_mm, r.by_mm, r.half_width_mm};
        case RegionShape::k_polygon:
            return std::nullopt;
    }
    return std::nullopt;
}

// Earliest t in (0, 1] at which the moving point p0 -> p1 stands at distance
// exactly `threshold` from segment (a, b). The distance function has three
// pieces -- the two endpoint discs and the slab between them -- each solved
// exactly (a quadratic, a quadratic, a linear pair) and each root kept only
// where the crossing point really falls in that piece. A degenerate segment is
// a single point, i.e. the circle case.
std::optional<double> firstDistanceCrossing(double p0x, double p0y, double p1x, double p1y,
                                            double ax, double ay, double bx, double by,
                                            double threshold) {
    if (threshold < 0.0) return std::nullopt;
    double const dx = p1x - p0x;
    double const dy = p1y - p0y;
    double const ex = bx - ax;
    double const ey = by - ay;
    double const elen2 = ex * ex + ey * ey;
    double const travel2 = dx * dx + dy * dy;
    if (travel2 <= 1e-18) return std::nullopt;
    double best = k_inf;

    // Where the crossing point sits along the segment axis, as a fraction --
    // which piece of the distance function owns it.
    auto const axis_fraction = [&](double t) {
        double const qx = p0x + dx * t - ax;
        double const qy = p0y + dy * t - ay;
        return elen2 > 1e-12 ? (qx * ex + qy * ey) / elen2 : 0.0;
    };
    auto const endpoint_roots = [&](double cx, double cy, bool at_a) {
        double const fx = p0x - cx;
        double const fy = p0y - cy;
        double const qb = 2.0 * (fx * dx + fy * dy);
        double const qc = fx * fx + fy * fy - threshold * threshold;
        double const disc = qb * qb - 4.0 * travel2 * qc;
        if (disc < 0.0) return;
        double const root = std::sqrt(disc);
        for (double const t : {(-qb - root) / (2.0 * travel2), (-qb + root) / (2.0 * travel2)}) {
            if (t <= 0.0 || t > 1.0 || t >= best) continue;
            if (elen2 > 1e-12) {
                double const u = axis_fraction(t);
                if (at_a ? u > 1e-9 : u < 1.0 - 1e-9) continue;
            }
            best = t;
        }
    };

    endpoint_roots(ax, ay, /*at_a=*/true);
    if (elen2 > 1e-12) {
        endpoint_roots(bx, by, /*at_a=*/false);
        double const elen = std::sqrt(elen2);
        double const nx = -ey / elen;
        double const ny = ex / elen;
        double const offset0 = (p0x - ax) * nx + (p0y - ay) * ny;
        double const offset_rate = dx * nx + dy * ny;
        if (std::abs(offset_rate) > 1e-12) {
            for (double const side : {threshold, -threshold}) {
                double const t = (side - offset0) / offset_rate;
                if (t <= 0.0 || t > 1.0 || t >= best) continue;
                double const u = axis_fraction(t);
                if (u < -1e-9 || u > 1.0 + 1e-9) continue;
                best = t;
            }
        }
    }
    return best <= 1.0 ? std::optional<double>{best} : std::nullopt;
}

// Distance from (x, y) to a polygon's own edge chain, and the earliest sweep
// fraction at which that distance falls to `radius` -- the r-neighbourhood of
// the edge chain is the boundary of both the dilation (a body approaching a
// solid polygon) and the erosion (a body inside a void one), so one solve
// serves both signs.
double polygonBoundaryDistance(GameMap const& map, Region const& r, double x, double y) {
    double best = k_inf;
    for (std::uint32_t i = 0; i < r.point_count; ++i) {
        RegionPoint const& a = map.region_points[r.first_point + i];
        RegionPoint const& b = map.region_points[r.first_point + (i + 1) % r.point_count];
        if (edgeBeyond(a, b, x, x, y, y, best)) continue;
        double nx = 0.0, ny = 0.0;
        best =
            std::min(best, distancePointToSegment(x, y, a.x_mm, a.y_mm, b.x_mm, b.y_mm, &nx, &ny));
    }
    return best;
}

std::optional<double> firstPolygonCrossing(GameMap const& map, Region const& r, double p0x,
                                           double p0y, double p1x, double p1y, double radius) {
    auto const [x_lo, x_hi] = std::minmax({p0x, p1x});
    auto const [y_lo, y_hi] = std::minmax({p0y, p1y});
    std::optional<double> best;
    for (std::uint32_t i = 0; i < r.point_count; ++i) {
        RegionPoint const& a = map.region_points[r.first_point + i];
        RegionPoint const& b = map.region_points[r.first_point + (i + 1) % r.point_count];
        if (edgeBeyond(a, b, x_lo, x_hi, y_lo, y_hi, radius)) continue;
        std::optional<double> const t =
            firstDistanceCrossing(p0x, p0y, p1x, p1y, a.x_mm, a.y_mm, b.x_mm, b.y_mm, radius);
        if (t.has_value() && (!best.has_value() || *t < *best)) best = t;
    }
    return best;
}

// The support face's own rule (see bearingFace's contract) for one column: an
// interval the body is strictly inside resolves along its least-penetration
// direction; otherwise the support is the highest upper bound at or below
// z + tolerance. Intervals are disjoint, so at most one can hold the body, and
// any interval below the one holding it can only have a lower top -- taking the
// embedded answer the moment it is found is therefore the same as taking the
// best of both.
std::optional<FaceId> intervalsSupportFace(std::span<SolidInterval const> intervals, double z_mm,
                                           double tolerance_mm) {
    std::optional<IntervalBound> best_at_or_below;
    for (SolidInterval const& iv : intervals) {
        if (!iv.upper.has_value()) continue;
        double const top = iv.upper->height_mm.numerical_value_in(mm);
        double const bottom =
            iv.lower.has_value() ? iv.lower->height_mm.numerical_value_in(mm) : -k_inf;
        if (z_mm > bottom && z_mm < top - tolerance_mm) {
            // Embedded: leave along whichever bound is nearer. Up means this
            // interval's own top bears the body. Down means the interval is
            // passed over entirely, so the support falls to the face below it
            // and the interval's own underside becomes the ceiling that presses
            // the body out -- bedrock's bottom is at -inf and so is never
            // nearer, which is what keeps a body under everything resolving up.
            if (top - z_mm <= z_mm - bottom) return iv.upper->face;
            continue;
        }
        if (top <= z_mm + tolerance_mm &&
            (!best_at_or_below.has_value() ||
             top > best_at_or_below->height_mm.numerical_value_in(mm))) {
            best_at_or_below = iv.upper;
        }
    }
    if (best_at_or_below.has_value()) return best_at_or_below->face;
    return std::nullopt;
}

// intervalsSupportFace over the column at (x, y).
std::optional<FaceId> columnSupportFace(GameMap const& map, double x_mm, double y_mm, double z_mm,
                                        double tolerance_mm) {
    thread_local std::vector<SolidInterval> intervals;
    solidIntervalsInto(map, x_mm * mm, y_mm * mm, &intervals);
    return intervalsSupportFace(intervals, z_mm, tolerance_mm);
}

// Deterministic footprint sample offsets: the center plus 8 points evenly
// spaced around the radius (see bearingFace's contract for why this count).
constexpr int k_bearing_ring_samples = 8;

// One face's own height and normal AT the disc's centre column -- bearingFace's
// reported geometry, whichever face wins the selection.
struct CenterFaceSample {
    double height_mm = 0.0;
    double normal_x = 0.0;
    double normal_y = 0.0;
    double normal_z = 1.0;
};

CenterFaceSample sampleFaceAtCenter(GameMap const& map, FaceId face, double cx, double cy) {
    CenterFaceSample out;
    if (face.origin == FaceOrigin::k_layer) {
        LayerSurface const s = layerSurfaceAtImpl(map, face.index, cx, cy);
        out.height_mm = s.height_mm.numerical_value_in(mm);
        out.normal_x = s.normal_x;
        out.normal_y = s.normal_y;
        out.normal_z = s.normal_z;
        return out;
    }
    // A region's own STANDABLE bound (solidIntervals' .upper convention) is its
    // span's top (z1) for a k_solid fill, but its bottom (z0) for a k_void
    // carve -- the floor left below the void, not the void's own ceiling. Same
    // coincident-layer-normal rule as solidIntervals: use it when this bound
    // came straight off a layer surface (k_layer_gap).
    Region const& r = map.regions.at(face.index);
    ResolvedSpan const span = resolveRegionSpan(map, r, cx, cy);
    bool const is_void = r.sign == RegionSign::k_void;
    out.height_mm = span.valid ? (is_void ? span.z0_mm : span.z1_mm) : 0.0;
    std::optional<std::size_t> const coincident_layer =
        span.valid ? (is_void ? span.z0_layer : span.z1_layer) : std::nullopt;
    if (coincident_layer.has_value()) {
        LayerSurface const s = layerSurfaceAtImpl(map, *coincident_layer, cx, cy);
        out.normal_x = s.normal_x;
        out.normal_y = s.normal_y;
        out.normal_z = s.normal_z;
    }
    return out;
}

}  // namespace

BearingFace bearingFace(GameMap const& map, FootprintDisc const& disc, MilliMeterF64 z_mm,
                        std::optional<FaceId> prev_face, MilliMeterF64 rest_tolerance_mm) {
    thread_local std::vector<SolidInterval> centre_intervals;
    solidIntervalsInto(map, disc.x_mm, disc.y_mm, &centre_intervals);
    return bearingFace(map, disc, centre_intervals, z_mm, prev_face, rest_tolerance_mm);
}

BearingFace bearingFace(GameMap const& map, FootprintDisc const& disc,
                        std::span<SolidInterval const> centre_intervals, MilliMeterF64 z_mm,
                        std::optional<FaceId> prev_face, MilliMeterF64 rest_tolerance_mm) {
    double const cx = disc.x_mm.numerical_value_in(mm);
    double const cy = disc.y_mm.numerical_value_in(mm);
    double const radius = std::max(0.0, disc.radius_mm.numerical_value_in(mm));
    double const z = z_mm.numerical_value_in(mm);
    double const tolerance = rest_tolerance_mm.numerical_value_in(mm);

    std::optional<FaceId> const center_face = intervalsSupportFace(centre_intervals, z, tolerance);

    bool prev_qualifies = false;
    if (prev_face.has_value()) {
        if (center_face.has_value() && *center_face == *prev_face) {
            prev_qualifies = true;
        } else if (radius > 0.0) {
            for (int k = 0; k < k_bearing_ring_samples && !prev_qualifies; ++k) {
                double const angle =
                    2.0 * std::numbers::pi * static_cast<double>(k) / k_bearing_ring_samples;
                double const sx = cx + radius * std::cos(angle);
                double const sy = cy + radius * std::sin(angle);
                std::optional<FaceId> const sample_face =
                    columnSupportFace(map, sx, sy, z, tolerance);
                if (sample_face.has_value() && *sample_face == *prev_face) prev_qualifies = true;
            }
        }
    }

    BearingFace out;
    if (!prev_qualifies && !center_face.has_value()) {
        out.found = false;
        return out;
    }
    out.found = true;

    FaceId chosen = center_face.has_value() ? *center_face : *prev_face;
    CenterFaceSample sample = sampleFaceAtCenter(map, chosen, cx, cy);
    if (prev_qualifies && !(chosen == *prev_face)) {
        // Continuity may only hold support UP across a rim, never drag it DOWN
        // into a column the body has left: a face still qualifying under an
        // overhanging footprint sample but lying below the centre's own support
        // is not what bears the body (see bearingFace's contract).
        CenterFaceSample const prev_sample = sampleFaceAtCenter(map, *prev_face, cx, cy);
        if (prev_sample.height_mm >= sample.height_mm) {
            chosen = *prev_face;
            sample = prev_sample;
        }
    }

    out.face = chosen;
    out.height_mm = sample.height_mm * mm;
    out.normal_x = sample.normal_x;
    out.normal_y = sample.normal_y;
    out.normal_z = sample.normal_z;
    return out;
}

namespace {

constexpr double k_pi = std::numbers::pi;

void pushLoopVertex(GameMap const& map, Region const& r, double x, double y, double nx, double ny,
                    std::vector<BoundaryLoopVertex>* out, bool* any_invalid) {
    ResolvedSpan const span = resolveRegionSpan(map, r, x, y);
    if (!span.resolved) {
        *any_invalid = true;
        return;
    }
    BoundaryLoopVertex v;
    v.x_mm = x * mm;
    v.y_mm = y * mm;
    v.normal_x = nx;
    v.normal_y = ny;
    v.z_bottom_mm = span.z0_mm * mm;
    v.z_top_mm = span.z1_mm * mm;
    out->push_back(v);
}

std::vector<BoundaryLoopVertex> circleLoop(GameMap const& map, Region const& r,
                                           double arc_length_mm, bool* any_invalid) {
    double const radius = std::max(0.0, r.radius_mm);
    int const n = std::max(
        3, static_cast<int>(std::ceil(2.0 * k_pi * radius / std::max(1.0, arc_length_mm))));
    std::vector<BoundaryLoopVertex> out;
    out.reserve(n + 1);
    for (int i = 0; i <= n; ++i) {
        double const angle = 2.0 * k_pi * static_cast<double>(i % n) / static_cast<double>(n);
        double const cx = std::cos(angle), cy = std::sin(angle);
        pushLoopVertex(map, r, r.center_x_mm + cx * radius, r.center_y_mm + cy * radius, cx, cy,
                       &out, any_invalid);
    }
    return out;
}

std::vector<BoundaryLoopVertex> wallLoop(GameMap const& map, Region const& r, double arc_length_mm,
                                         bool* any_invalid) {
    double const dx = r.bx_mm - r.ax_mm;
    double const dy = r.by_mm - r.ay_mm;
    double const seg_len = std::hypot(dx, dy);
    double const ux = seg_len > 1e-9 ? dx / seg_len : 1.0;
    double const uy = seg_len > 1e-9 ? dy / seg_len : 0.0;
    double const nx = -uy, ny = ux;  // left-hand perpendicular
    double const hw = std::max(0.0, r.half_width_mm);
    double const angle_d = std::atan2(uy, ux);
    int const cap_segs =
        std::max(1, static_cast<int>(std::ceil(k_pi * hw / std::max(1.0, arc_length_mm))));

    std::vector<BoundaryLoopVertex> out;
    // Side 1: a + n*hw -> b + n*hw.
    pushLoopVertex(map, r, r.ax_mm + nx * hw, r.ay_mm + ny * hw, nx, ny, &out, any_invalid);
    pushLoopVertex(map, r, r.bx_mm + nx * hw, r.by_mm + ny * hw, nx, ny, &out, any_invalid);
    // Cap at b: sweeps through the forward direction (angle_d), +n side to -n side.
    for (int i = 1; i < cap_segs; ++i) {
        double const t = static_cast<double>(i) / cap_segs;
        double const ang = (angle_d + k_pi / 2.0) - k_pi * t;
        pushLoopVertex(map, r, r.bx_mm + hw * std::cos(ang), r.by_mm + hw * std::sin(ang),
                       std::cos(ang), std::sin(ang), &out, any_invalid);
    }
    pushLoopVertex(map, r, r.bx_mm - nx * hw, r.by_mm - ny * hw, -nx, -ny, &out, any_invalid);
    // Side 2: b - n*hw -> a - n*hw.
    pushLoopVertex(map, r, r.ax_mm - nx * hw, r.ay_mm - ny * hw, -nx, -ny, &out, any_invalid);
    // Cap at a: sweeps through the backward direction (angle_d + pi), -n side to +n side.
    for (int i = 1; i < cap_segs; ++i) {
        double const t = static_cast<double>(i) / cap_segs;
        double const ang = (angle_d - k_pi / 2.0) - k_pi * t;
        pushLoopVertex(map, r, r.ax_mm + hw * std::cos(ang), r.ay_mm + hw * std::sin(ang),
                       std::cos(ang), std::sin(ang), &out, any_invalid);
    }
    // Built above in a clockwise walk (top side left-to-right, around the
    // forward cap, bottom side right-to-left, around the backward cap);
    // reverse to CCW so every shape's loop shares one winding convention with
    // the circle (regionBoundaryLoop's contract, and region_wall_mesh's
    // winding/normal agreement relies on it).
    std::reverse(out.begin(), out.end());
    if (!out.empty()) out.push_back(out.front());  // close the loop
    return out;
}

std::vector<BoundaryLoopVertex> polygonLoop(GameMap const& map, Region const& r,
                                            bool* any_invalid) {
    std::size_t const n = r.point_count;
    std::vector<BoundaryLoopVertex> out;
    if (n < 3) return out;

    double area2 = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        RegionPoint const& a = map.region_points[r.first_point + i];
        RegionPoint const& b = map.region_points[r.first_point + (i + 1) % n];
        area2 += a.x_mm * b.y_mm - b.x_mm * a.y_mm;
    }
    bool const ccw = area2 > 0.0;

    for (std::size_t i = 0; i <= n; ++i) {
        std::size_t const ia = ccw ? i % n : (n - i % n) % n;
        std::size_t const ib = ccw ? (i + 1) % n : (n - (i + 1) % n) % n;
        RegionPoint const& a = map.region_points[r.first_point + ia];
        RegionPoint const& b = map.region_points[r.first_point + ib];
        double const ex = b.x_mm - a.x_mm;
        double const ey = b.y_mm - a.y_mm;
        double const elen = std::hypot(ex, ey);
        double nx = 1.0, ny = 0.0;
        if (elen > 1e-9) {
            nx = ey / elen;
            ny = -ex / elen;
        }
        pushLoopVertex(map, r, a.x_mm, a.y_mm, nx, ny, &out, any_invalid);
    }
    return out;
}

/// \brief Whether `r` is a k_void k_z_span region, whose loop follows every layer of layer 0's
///   grid and gets a vertex where a followed layer crosses either height of its span.
bool isVoidZSpan(Region const& r) {
    return r.sign == RegionSign::k_void && r.extent == RegionExtent::k_z_span;
}

/// \brief The layers whose surfaces `r`'s loop follows: base_layer and base_layer + 1 for
///   k_layer_gap, base_layer for k_layer_offset, every layer whose grid has layer 0's size for a
///   k_void k_z_span region, none for a k_solid k_z_span region.
std::vector<std::size_t> spanLayers(GameMap const& map, Region const& r) {
    switch (r.extent) {
        case RegionExtent::k_layer_gap:
            return {r.base_layer, static_cast<std::size_t>(r.base_layer) + 1};
        case RegionExtent::k_layer_offset:
            return {r.base_layer};
        case RegionExtent::k_z_span: {
            std::vector<std::size_t> out;
            if (!isVoidZSpan(r) || map.layers.empty()) return out;
            MapLayer const& grid = map.layers[0];
            for (std::size_t li = 0; li < map.layers.size(); ++li) {
                if (map.layers[li].grid_width == grid.grid_width &&
                    map.layers[li].grid_height == grid.grid_height) {
                    out.push_back(li);
                }
            }
            return out;
        }
    }
    return {};
}

/// \brief The sorted parameters t in (0, 1) at which segment (ax, ay) -> (bx, by) (world mm)
///   crosses an edge of a terrain triangle of any of `layers`.
/// \detail Edges are the lattice lines x = const and y = const of the shared map grid and, inside
///   each grid cell the segment passes, the diagonal terrainSquareSplit45 picks for a layer there.
///   Works in grid units; crossings closer than 1e-9 grid units to each other or to an endpoint
///   collapse, so a segment ending on a lattice line gains no vertex there. A segment running
///   along a lattice line gets the lattice points on it. Layers that do not exist or whose grid
///   differs from layer 0's are skipped; empty `layers` or a map without a usable grid gives none.
std::vector<double> triangleEdgeCrossings(GameMap const& map,
                                          std::vector<std::size_t> const& layers, double ax,
                                          double ay, double bx, double by) {
    std::vector<double> out;
    if (layers.empty() || map.layers.empty()) return out;
    MapLayer const& grid = map.layers[0];
    if (grid.grid_width < 2 || grid.grid_height < 2) return out;
    double const cell = map.cell_size_m * 1000.0;
    if (!(cell > 0.0)) return out;
    double const gax = (ax + map.width_m * 500.0) / cell;
    double const gay = (ay + map.depth_m * 500.0) / cell;
    double const gbx = (bx + map.width_m * 500.0) / cell;
    double const gby = (by + map.depth_m * 500.0) / cell;
    constexpr double k_eps = 1e-9;

    std::vector<double> ts{0.0, 1.0};
    auto const add_axis = [&](double ga, double gb, std::uint32_t count) {
        double const lo = std::min(ga, gb);
        double const hi = std::max(ga, gb);
        if (hi - lo < k_eps) return;
        int const first = std::max(0, static_cast<int>(std::ceil(lo - k_eps)));
        int const last =
            std::min(static_cast<int>(count) - 1, static_cast<int>(std::floor(hi + k_eps)));
        for (int i = first; i <= last; ++i) ts.push_back((static_cast<double>(i) - ga) / (gb - ga));
    };
    add_axis(gax, gbx, grid.grid_width);
    add_axis(gay, gby, grid.grid_height);
    std::sort(ts.begin(), ts.end());
    std::vector<double> cuts;
    for (double const t : ts) {
        if (t < 0.0 || t > 1.0) continue;
        if (cuts.empty() || t - cuts.back() > k_eps) cuts.push_back(t);
    }

    for (std::size_t k = 0; k + 1 < cuts.size(); ++k) {
        double const t0 = cuts[k];
        double const t1 = cuts[k + 1];
        if (k > 0) out.push_back(t0);
        double const tm = 0.5 * (t0 + t1);
        int const ix = std::clamp(static_cast<int>(std::floor(gax + (gbx - gax) * tm)), 0,
                                  static_cast<int>(grid.grid_width) - 2);
        int const iy = std::clamp(static_cast<int>(std::floor(gay + (gby - gay) * tm)), 0,
                                  static_cast<int>(grid.grid_height) - 2);
        double const u0 = gax + (gbx - gax) * t0 - ix;
        double const v0 = gay + (gby - gay) * t0 - iy;
        double const u1 = gax + (gbx - gax) * t1 - ix;
        double const v1 = gay + (gby - gay) * t1 - iy;
        for (std::size_t const li : layers) {
            if (li >= map.layers.size()) continue;
            MapLayer const& layer = map.layers[li];
            if (layer.grid_width != grid.grid_width || layer.grid_height != grid.grid_height) {
                continue;
            }
            std::size_t const i00 =
                static_cast<std::size_t>(iy) * layer.grid_width + static_cast<std::size_t>(ix);
            std::size_t const i01 = i00 + layer.grid_width;
            bool const split45 =
                terrainSquareSplit45(layer.heights_m[i00], layer.heights_m[i00 + 1],
                                     layer.heights_m[i01], layer.heights_m[i01 + 1]);
            double const d0 = split45 ? u0 - v0 : u0 + v0 - 1.0;
            double const d1 = split45 ? u1 - v1 : u1 + v1 - 1.0;
            if ((d0 > k_eps && d1 < -k_eps) || (d0 < -k_eps && d1 > k_eps)) {
                out.push_back(t0 + (t1 - t0) * (d0 / (d0 - d1)));
            }
        }
    }
    std::sort(out.begin(), out.end());
    std::vector<double> unique;
    for (double const t : out) {
        if (t < k_eps || t > 1.0 - k_eps) continue;
        if (unique.empty() || t - unique.back() > k_eps) unique.push_back(t);
    }
    return unique;
}

/// \brief The sorted parameters t in (0, 1) at which the straight-line height of each of
///   `layers` along segment (ax, ay) -> (bx, by) (linear between layerSurfaceAt at the two ends)
///   equals `z0_mm` or `z1_mm`.
/// \detail A height counts only when the two ends lie on opposite sides of it, each more than
///   1e-6 mm from it. Parameters
///   closer than 1e-9 grid units (of the map's cell size) to each other or to an end merge.
std::vector<double> spanHeightCrossings(GameMap const& map, std::vector<std::size_t> const& layers,
                                        double ax, double ay, double bx, double by, double z0_mm,
                                        double z1_mm) {
    constexpr double k_height_eps_mm = 1e-6;
    std::vector<double> ts;
    for (std::size_t const li : layers) {
        double const ha = layerSurfaceAtImpl(map, li, ax, ay).height_mm.numerical_value_in(mm);
        double const hb = layerSurfaceAtImpl(map, li, bx, by).height_mm.numerical_value_in(mm);
        for (double const z : {z0_mm, z1_mm}) {
            double const da = ha - z;
            double const db = hb - z;
            if ((da > k_height_eps_mm && db < -k_height_eps_mm) ||
                (da < -k_height_eps_mm && db > k_height_eps_mm)) {
                ts.push_back(da / (da - db));
            }
        }
    }
    std::sort(ts.begin(), ts.end());
    double const len = std::hypot(bx - ax, by - ay);
    double const cell = map.cell_size_m * 1000.0;
    double const t_eps = len > 0.0 && cell > 0.0 ? 1e-9 * cell / len : 1e-9;
    std::vector<double> unique;
    for (double const t : ts) {
        if (t < t_eps || t > 1.0 - t_eps) continue;
        if (unique.empty() || t - unique.back() > t_eps) unique.push_back(t);
    }
    return unique;
}

/// \brief The plan normal of a vertex inserted at parameter `t` of loop segment `a` -> `b`:
///   `a`'s normal on a polygon (`flat_edges`, one normal per edge), elsewhere the renormalised
///   linear blend of the two endpoint normals (`a`'s when the blend vanishes).
std::array<double, 2> insertedNormal(BoundaryLoopVertex const& a, BoundaryLoopVertex const& b,
                                     double t, bool flat_edges) {
    std::array<double, 2> n{a.normal_x, a.normal_y};
    if (flat_edges) return n;
    double const lx = a.normal_x + (b.normal_x - a.normal_x) * t;
    double const ly = a.normal_y + (b.normal_y - a.normal_y) * t;
    double const len = std::hypot(lx, ly);
    if (len > 1e-9) n = {lx / len, ly / len};
    return n;
}

/// \brief Copies closed `loop` and inserts, on every segment, a vertex at each parameter
///   `params(ax, ay, bx, by)` returns (sorted, in (0, 1)), its span resolved by pushLoopVertex and
///   its normal by insertedNormal. Sets `*any_invalid` when an inserted vertex's span is
///   unresolvable.
template <typename Params>
std::vector<BoundaryLoopVertex> insertLoopVertices(GameMap const& map, Region const& r,
                                                   std::vector<BoundaryLoopVertex> const& loop,
                                                   Params const& params, bool* any_invalid) {
    if (loop.size() < 2) return loop;
    bool const flat_edges = r.shape == RegionShape::k_polygon;
    std::vector<BoundaryLoopVertex> out;
    out.reserve(loop.size());
    for (std::size_t i = 0; i + 1 < loop.size(); ++i) {
        BoundaryLoopVertex const& a = loop[i];
        BoundaryLoopVertex const& b = loop[i + 1];
        out.push_back(a);
        double const ax = a.x_mm.numerical_value_in(mm);
        double const ay = a.y_mm.numerical_value_in(mm);
        double const bx = b.x_mm.numerical_value_in(mm);
        double const by = b.y_mm.numerical_value_in(mm);
        for (double const t : params(ax, ay, bx, by)) {
            std::array<double, 2> const n = insertedNormal(a, b, t, flat_edges);
            pushLoopVertex(map, r, ax + (bx - ax) * t, ay + (by - ay) * t, n[0], n[1], &out,
                           any_invalid);
        }
    }
    out.push_back(loop.back());
    return out;
}

/// \brief Copies closed `loop` and inserts, on every segment, a vertex at each
///   triangleEdgeCrossings parameter of `r`'s span layers; then, for a k_void k_z_span region, on
///   every segment of that result a vertex at each spanHeightCrossings parameter of the same
///   layers and the region's two span heights.
/// \detail Inserted vertices get their span from pushLoopVertex and their normal from
///   insertedNormal. A region with no span layers (a k_solid k_z_span one) is returned unchanged.
///   Sets `*any_invalid` when an inserted vertex's span is unresolvable.
std::vector<BoundaryLoopVertex> resampleLoop(GameMap const& map, Region const& r,
                                             std::vector<BoundaryLoopVertex> const& loop,
                                             bool* any_invalid) {
    std::vector<std::size_t> const layers = spanLayers(map, r);
    if (layers.empty()) return loop;
    std::vector<BoundaryLoopVertex> out = insertLoopVertices(
        map, r, loop,
        [&](double ax, double ay, double bx, double by) {
            return triangleEdgeCrossings(map, layers, ax, ay, bx, by);
        },
        any_invalid);
    if (!isVoidZSpan(r)) return out;
    double const zlo = std::min(r.z_min_mm, r.z_max_mm);
    double const zhi = std::max(r.z_min_mm, r.z_max_mm);
    return insertLoopVertices(
        map, r, out,
        [&](double ax, double ay, double bx, double by) {
            return spanHeightCrossings(map, layers, ax, ay, bx, by, zlo, zhi);
        },
        any_invalid);
}

}  // namespace

std::vector<BoundaryLoopVertex> regionBoundaryLoop(GameMap const& map, Region const& region,
                                                   double arc_length_mm) {
    bool any_invalid = false;
    std::vector<BoundaryLoopVertex> loop;
    switch (region.shape) {
        case RegionShape::k_circle:
            loop = circleLoop(map, region, arc_length_mm, &any_invalid);
            break;
        case RegionShape::k_wall:
            loop = wallLoop(map, region, arc_length_mm, &any_invalid);
            break;
        case RegionShape::k_polygon:
            loop = polygonLoop(map, region, &any_invalid);
            break;
    }
    if (any_invalid || loop.size() < 4) return {};
    loop = resampleLoop(map, region, loop, &any_invalid);
    if (any_invalid) return {};
    return loop;
}

BoundarySweep sweepBoundaries(GameMap const& map, FootprintCylinder const& start,
                              MilliMeterF64 end_x_mm, MilliMeterF64 end_y_mm,
                              std::span<std::uint32_t const> skipped) {
    double const x0 = start.x_mm.numerical_value_in(mm);
    double const y0 = start.y_mm.numerical_value_in(mm);
    double const x1 = end_x_mm.numerical_value_in(mm);
    double const y1 = end_y_mm.numerical_value_in(mm);
    double const radius = std::max(0.0, start.radius_mm.numerical_value_in(mm));
    double const z_bottom = start.z_bottom_mm.numerical_value_in(mm);
    double const z_top = start.z_top_mm.numerical_value_in(mm);

    double const half_span = 0.5 * std::hypot(x1 - x0, y1 - y0);
    BoundarySweep sweep;
    for (std::uint32_t const region_id :
         footprintCandidateRegions(map, 0.5 * (x0 + x1), 0.5 * (y0 + y1), radius + half_span)) {
        if (std::ranges::find(skipped, region_id) != skipped.end()) continue;
        Region const& r = map.regions[region_id];

        if (r.shape == RegionShape::k_polygon && !polygonNearPath(map, r, x0, y0, x1, y1, radius)) {
            continue;
        }
        auto const spans_cylinder = [&] {
            for (double const probe : {0.0, 0.5, 1.0}) {
                ShapeBoundary const near =
                    shapeBoundary(map, r, x0 + (x1 - x0) * probe, y0 + (y1 - y0) * probe);
                ResolvedSpan const span = resolveRegionSpan(map, r, near.x_mm, near.y_mm);
                if (span.valid && span.z1_mm >= z_bottom && span.z0_mm <= z_top &&
                    (!isOpenVoid(r) ||
                     voidWallActsOn(map, region_id, near.x_mm, near.y_mm, span, z_bottom, z_top))) {
                    return true;
                }
            }
            return false;
        };

        bool const solid = r.sign == RegionSign::k_solid;
        std::optional<Skeleton> const skeleton = regionSkeleton(r);
        double skeleton_distance = 0.0;
        if (skeleton.has_value()) {
            double nx = 0.0, ny = 0.0;
            skeleton_distance = distancePointToSegment(x0, y0, skeleton->ax_mm, skeleton->ay_mm,
                                                       skeleton->bx_mm, skeleton->by_mm, &nx, &ny);
        }
        double const half_width = skeleton.has_value() ? skeleton->half_width_mm : 0.0;
        double const boundary_distance = skeleton.has_value()
                                             ? std::abs(skeleton_distance - half_width)
                                             : polygonBoundaryDistance(map, r, x0, y0);
        bool const inside = skeleton.has_value() ? skeleton_distance <= half_width
                                                 : pointInPolygon(map, planShapeOf(r), x0, y0);
        if (isOpenVoid(r) && !inside) continue;
        // nearestBoundaries' own sign convention: positive is depth into the
        // solid, negative is clearance on the open side.
        double const signed0 = (solid == inside) ? boundary_distance : -boundary_distance;

        // Embedded deeper than its own radius: not a lateral contact, and
        // depenetrating it belongs to the interval rule, not to a push-out that
        // could be arbitrarily large.
        if (signed0 >= radius) continue;
        if (signed0 > -radius) {
            if (!spans_cylinder()) continue;
            // The candidates come in ascending id and nothing beats a travel of 0.
            sweep.region = region_id;
            sweep.hit = true;
            sweep.travel = 0.0;
            break;
        }

        std::optional<double> const travel =
            skeleton.has_value()
                ? firstDistanceCrossing(x0, y0, x1, y1, skeleton->ax_mm, skeleton->ay_mm,
                                        skeleton->bx_mm, skeleton->by_mm,
                                        solid ? half_width + radius : half_width - radius)
                : firstPolygonCrossing(map, r, x0, y0, x1, y1, radius);
        if (!travel.has_value()) continue;
        if ((!sweep.hit || *travel < sweep.travel) && spans_cylinder()) {
            sweep.hit = true;
            sweep.travel = *travel;
            sweep.region = region_id;
        }
    }
    return sweep;
}

}  // namespace unbound
