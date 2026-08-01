#include "src/fpsz/world/layer_sample.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace fpsz {

namespace {

// Clamping bilinear-weight lookup for one grid axis; the same walk sampleGround
// does, so a blended layer-0 sample lands on the identical cells and weights.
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

double lerp(double a, double b, double t) { return a + (b - a) * t; }

// An empty kind vector means the layer is all surface (see MapLayer).
CellKind cellKind(MapLayer const& layer, std::size_t cell) {
    return cell < layer.kinds.size() ? layer.kinds[cell] : CellKind::k_surface;
}

struct UnitNormal {
    double x = 0.0;
    double y = 0.0;
    double z = 1.0;
};

// A degenerate (near-zero) raw normal falls back to +z, the same placeholder
// convention a k_hole cell's baked normal uses.
UnitNormal normalizeOrUp(double const raw[3]) {
    double const len = std::sqrt(raw[0] * raw[0] + raw[1] * raw[1] + raw[2] * raw[2]);
    if (len <= 1e-9) return UnitNormal{};
    return UnitNormal{raw[0] / len, raw[1] / len, raw[2] / len};
}

// A record's face in world units, or nullopt for a span/normal a hand-built map
// left degenerate -- the compiler rejects both, but this stays defensive on the
// hot path rather than throwing.
std::optional<WallFace> toWallFace(WallCell const& wall, std::size_t layer_index) {
    if (!std::isfinite(wall.bottom_m) || !std::isfinite(wall.top_m)) return std::nullopt;
    double const raw[3] = {wall.normal_x, wall.normal_y, wall.normal_z};
    double const len = std::sqrt(raw[0] * raw[0] + raw[1] * raw[1] + raw[2] * raw[2]);
    if (len <= 1e-9) return std::nullopt;

    WallFace face;
    face.layer = layer_index;
    face.bottom_mm = wall.bottom_m * 1000.0 * mm;
    face.top_mm = wall.top_m * 1000.0 * mm;
    face.normal_x = raw[0] / len;
    face.normal_y = raw[1] / len;
    face.normal_z = raw[2] / len;
    return face;
}

// The map's grid is lattice points spaced cell_size_m apart (column 0 at the
// map edge, not a cell center -- see MapLayer), so a world position rounds to
// its NEAREST column, round-half-up, the same tie-break gridAxis's own
// fx >= 0.5 nearest-cell fallback uses. Clamped to the layer's extent.
int nearestColumnIndex(double grid_mm, double cell_size_m, std::uint32_t grid_count) {
    double const cell_size_mm = cell_size_m * 1000.0;
    double const cell_pos = grid_count > 0 ? grid_mm / cell_size_mm : 0.0;
    double rounded = std::floor(cell_pos + 0.5);
    double const max_idx = static_cast<double>(grid_count > 0 ? grid_count - 1 : 0);
    if (rounded < 0.0) rounded = 0.0;
    if (rounded > max_idx) rounded = max_idx;
    return static_cast<int>(rounded);
}

// World mm of lattice column `index` along an axis of extent `extent_m`,
// centered on world 0 -- the inverse of the world-to-grid shift sampleLayerFace
// applies (`x_grid_mm = x_mm + width_m*1000/2`).
double columnWorldMm(int index, double cell_size_m, double extent_m) {
    return static_cast<double>(index) * cell_size_m * 1000.0 - extent_m * 1000.0 / 2.0;
}

// The inclusive column-index box a footprint's AABB overlaps on one layer.
// `valid` is false for an empty grid, matching sampleLayerFace's own
// grid_width/grid_height == 0 bailout.
struct FootprintColumnRange {
    int ix_lo = 0;
    int ix_hi = 0;
    int iy_lo = 0;
    int iy_hi = 0;
    bool valid = false;
};

FootprintColumnRange footprintColumnRange(MapLayer const& layer, double x_mm, double y_mm,
                                          double radius_mm, double half_width_mm,
                                          double half_depth_mm, double cell_size_m) {
    if (layer.grid_width == 0 || layer.grid_height == 0) return FootprintColumnRange{};
    FootprintColumnRange range;
    range.ix_lo =
        nearestColumnIndex(x_mm - radius_mm + half_width_mm, cell_size_m, layer.grid_width);
    range.ix_hi =
        nearestColumnIndex(x_mm + radius_mm + half_width_mm, cell_size_m, layer.grid_width);
    range.iy_lo =
        nearestColumnIndex(y_mm - radius_mm + half_depth_mm, cell_size_m, layer.grid_height);
    range.iy_hi =
        nearestColumnIndex(y_mm + radius_mm + half_depth_mm, cell_size_m, layer.grid_height);
    range.valid = true;
    return range;
}

}  // namespace

std::optional<LayerFace> sampleLayerFace(GameMap const& map, std::size_t layer_index,
                                         MilliMeterF64 x_mm, MilliMeterF64 y_mm) {
    if (layer_index >= map.layers.size()) return std::nullopt;
    MapLayer const& layer = map.layers[layer_index];
    if (layer.grid_width == 0 || layer.grid_height == 0) return std::nullopt;

    // The stored heightfield/normal arrays are the raw-float file format
    // (see MapLayer); unwrap the typed query point to plain mm here, at that
    // format boundary, and re-type the sampled heights on the way out.
    double const x_grid_mm = x_mm.numerical_value_in(mm) + map.width_m * 1000.0 / 2.0;
    double const y_grid_mm = y_mm.numerical_value_in(mm) + map.depth_m * 1000.0 / 2.0;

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

    bool const blendable = cellKind(layer, i00) == CellKind::k_surface &&
                           cellKind(layer, i10) == CellKind::k_surface &&
                           cellKind(layer, i01) == CellKind::k_surface &&
                           cellKind(layer, i11) == CellKind::k_surface;

    double height_m = 0.0;
    double normal[3] = {0.0, 0.0, 1.0};

    if (blendable) {
        height_m = lerp(lerp(layer.heights_m[i00], layer.heights_m[i10], fx),
                        lerp(layer.heights_m[i01], layer.heights_m[i11], fx), fy);
        for (int c = 0; c < 3; ++c) {
            double const n00 = layer.normals_xyz_m[i00 * 3 + c];
            double const n10 = layer.normals_xyz_m[i10 * 3 + c];
            double const n01 = layer.normals_xyz_m[i01 * 3 + c];
            double const n11 = layer.normals_xyz_m[i11 * 3 + c];
            normal[c] = lerp(lerp(n00, n10, fx), lerp(n01, n11, fx), fy);
        }
    } else {
        std::size_t const cell = cell_index(fx >= 0.5 ? ix1 : ix0, fy >= 0.5 ? iy1 : iy0);
        if (cellKind(layer, cell) == CellKind::k_hole) return std::nullopt;
        height_m = layer.heights_m[cell];
        for (int c = 0; c < 3; ++c) normal[c] = layer.normals_xyz_m[cell * 3 + c];
    }
    if (!std::isfinite(height_m)) return std::nullopt;

    LayerFace face;
    face.layer = layer_index;
    face.height_mm = height_m * 1000.0 * mm;

    UnitNormal const n = normalizeOrUp(normal);
    face.normal_x = n.x;
    face.normal_y = n.y;
    face.normal_z = n.z;
    return face;
}

std::optional<WallFace> sampleLayerWall(GameMap const& map, std::size_t layer_index,
                                        MilliMeterF64 x_mm, MilliMeterF64 y_mm) {
    if (layer_index >= map.layers.size()) return std::nullopt;
    MapLayer const& layer = map.layers[layer_index];
    if (layer.walls.empty() || layer.grid_width == 0 || layer.grid_height == 0) return std::nullopt;

    double const x_grid_mm = x_mm.numerical_value_in(mm) + map.width_m * 1000.0 / 2.0;
    double const y_grid_mm = y_mm.numerical_value_in(mm) + map.depth_m * 1000.0 / 2.0;
    int const ix = nearestColumnIndex(x_grid_mm, map.cell_size_m, layer.grid_width);
    int const iy = nearestColumnIndex(y_grid_mm, map.cell_size_m, layer.grid_height);

    WallCell const* const wall = findWallCell(
        layer, static_cast<std::uint32_t>(static_cast<std::size_t>(iy) * layer.grid_width + ix));
    if (wall == nullptr) return std::nullopt;
    return toWallFace(*wall, layer_index);
}

ColumnSample sampleColumn(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm,
                          MilliMeterF64 z_mm, MilliMeterF64 rest_tolerance_mm,
                          std::optional<std::size_t> bearing_layer) {
    ColumnSample column;
    // Four ranked candidates; the support is the first that exists. `resting` is
    // the band around z a body standing on a face lands in once its z has been
    // rounded onto the fixed-point grid, and it takes the LOWEST face in that
    // band, so a coincident floor/ceiling pair still resolves floor-first and
    // the upper half stays free to be the ceiling.
    std::optional<LayerFace> bearing;
    std::optional<LayerFace> resting;
    std::optional<LayerFace> highest_below;
    std::optional<LayerFace> lowest_above;
    for (std::size_t li = 0; li < map.layers.size(); ++li) {
        // Layers are ordered bottom-up, but the winner is picked by height so a
        // column stays correct however the layers are stacked.
        if (std::optional<LayerFace> const face = sampleLayerFace(map, li, x_mm, y_mm)) {
            if (li == bearing_layer) bearing = face;
            if (face->height_mm >= z_mm - rest_tolerance_mm &&
                face->height_mm <= z_mm + rest_tolerance_mm &&
                (!resting.has_value() || face->height_mm < resting->height_mm)) {
                resting = face;
            }
            if (face->height_mm <= z_mm) {
                if (!highest_below.has_value() || face->height_mm > highest_below->height_mm) {
                    highest_below = face;
                }
            } else if (!lowest_above.has_value() || face->height_mm < lowest_above->height_mm) {
                lowest_above = face;
            }
        }
        if (column.wall.has_value()) continue;
        // Where two stacked wall segments meet, the lower one wins.
        std::optional<WallFace> const wall = sampleLayerWall(map, li, x_mm, y_mm);
        if (wall.has_value() && wall->bottom_mm <= z_mm && z_mm <= wall->top_mm) {
            column.wall = wall;
        }
    }
    column.support = bearing;
    if (!column.support.has_value()) column.support = resting;
    if (!column.support.has_value()) column.support = highest_below;
    if (!column.support.has_value()) column.support = lowest_above;
    if (!column.support.has_value()) return column;

    // Measured from the SUPPORT, not from the body: the two faces bound a gap in
    // the map, which is a property of the faces. Anchored to z instead, a ceiling
    // would vanish the moment the body got above it -- and where a ceiling has
    // descended onto its floor, a rounded millimetre of position is enough to put
    // both faces on the wrong side of the body and report the next face, tens of
    // metres of solid rock up, as its headroom.
    for (std::size_t li = 0; li < map.layers.size(); ++li) {
        if (li == column.support->layer) continue;
        std::optional<LayerFace> const face = sampleLayerFace(map, li, x_mm, y_mm);
        if (!face.has_value() || face->height_mm < column.support->height_mm) continue;
        if (!column.ceiling.has_value() || face->height_mm < column.ceiling->height_mm) {
            column.ceiling = face;
        }
    }
    return column;
}

std::vector<FootprintWallHit> sampleFootprintWalls(GameMap const& map, MilliMeterF64 x_mm,
                                                   MilliMeterF64 y_mm, MilliMeterF64 radius_mm,
                                                   MilliMeterF64 z_bottom_mm,
                                                   MilliMeterF64 z_top_mm) {
    double const x = x_mm.numerical_value_in(mm);
    double const y = y_mm.numerical_value_in(mm);
    double const radius = std::max(0.0, radius_mm.numerical_value_in(mm));
    double const half_width_mm = map.width_m * 1000.0 / 2.0;
    double const half_depth_mm = map.depth_m * 1000.0 / 2.0;

    // An upper bound on the hits -- a layer holds at most one record per
    // column -- so the vector grows at most once however many pass the z test.
    std::size_t reserve_count = 0;
    for (MapLayer const& layer : map.layers) {
        FootprintColumnRange const range = footprintColumnRange(layer, x, y, radius, half_width_mm,
                                                                half_depth_mm, map.cell_size_m);
        if (!range.valid) continue;
        reserve_count += static_cast<std::size_t>(range.ix_hi - range.ix_lo + 1) *
                         static_cast<std::size_t>(range.iy_hi - range.iy_lo + 1);
    }

    std::vector<FootprintWallHit> hits;
    hits.reserve(reserve_count);

    for (std::size_t li = 0; li < map.layers.size(); ++li) {
        MapLayer const& layer = map.layers[li];
        FootprintColumnRange const range = footprintColumnRange(layer, x, y, radius, half_width_mm,
                                                                half_depth_mm, map.cell_size_m);
        if (!range.valid) continue;

        // Records are sorted by cell (row-major), so one lower_bound per row
        // walks exactly the records inside that row's column span.
        for (int iy = range.iy_lo; iy <= range.iy_hi; ++iy) {
            std::size_t const row = static_cast<std::size_t>(iy) * layer.grid_width;
            auto const row_lo = static_cast<std::uint32_t>(row + range.ix_lo);
            auto const row_hi = static_cast<std::uint32_t>(row + range.ix_hi);
            auto it =
                std::lower_bound(layer.walls.begin(), layer.walls.end(), row_lo,
                                 [](WallCell const& w, std::uint32_t c) { return w.cell < c; });
            for (; it != layer.walls.end() && it->cell <= row_hi; ++it) {
                std::optional<WallFace> const face = toWallFace(*it, li);
                if (!face.has_value()) continue;
                if (face->top_mm < z_bottom_mm || face->bottom_mm > z_top_mm) continue;

                int const ix = static_cast<int>(it->cell - row);
                FootprintWallHit hit;
                hit.face = *face;
                hit.column_x_mm = columnWorldMm(ix, map.cell_size_m, map.width_m) * mm;
                hit.column_y_mm = columnWorldMm(iy, map.cell_size_m, map.depth_m) * mm;
                hits.push_back(hit);
            }
        }
    }
    return hits;
}

}  // namespace fpsz
