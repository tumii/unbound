/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/jet_clearance.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include "src/unbound/world/structure_bounds.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"

namespace unbound {

namespace {

/// \brief The fewest samples of one march for which the structure broad phase runs.
constexpr int k_broad_phase_min_samples = 3;

/// \brief Whether `point_mm` lies in a solid terrain or region column.
bool isSolidColumn(GameMap const& map, Vec3<double> const& point_mm) {
    return pointInSolidColumn(map, milliMetersF64(point_mm.x), milliMetersF64(point_mm.y),
                              milliMetersF64(point_mm.z));
}

/// \brief Whether `point_mm` is solid: a solid column, or inside any map structure.
bool isSolidSample(GameMap const& map, Vec3<double> const& point_mm) {
    if (isSolidColumn(map, point_mm)) return true;
    for (StructurePrimitive const& structure : map.structures) {
        if (structureContainsPoint(structure, point_mm)) return true;
    }
    return false;
}

/// \brief Whether `point_mm` is solid, testing only the structures whose grid box contains it.
/// \pre `structureGridCovers(map.structure_grid, map.structures.size())`.
/// \detail Equals `isSolidSample(map, point_mm)`: the grid box contains its solid, so a
///   structure containing the point has the point in its grid box.
bool isSolidSampleOnGrid(GameMap const& map, Vec3<double> const& point_mm,
                         std::vector<std::uint32_t>& candidates) {
    if (isSolidColumn(map, point_mm)) return true;
    structureGridCandidates(map.structure_grid, {point_mm, point_mm}, &candidates);
    for (std::uint32_t const index : candidates) {
        if (structureContainsPoint(map.structures[index], point_mm)) return true;
    }
    return false;
}

/// \brief Narrows `[t_enter, t_exit]` to the parameters at which `start + direction * t` lies
///   within `[lo, hi]` on one axis.
/// \detail Returns false only when the segment provably misses the slab. A zero `direction`
///   keeps the interval when `start` is not outside the slab. A NaN in any comparison never
///   drops the slab: `std::max`/`std::min` with a NaN second argument keep the first one.
bool clipSlab(double start, double direction, double lo, double hi, double& t_enter,
              double& t_exit) {
    if (direction == 0.0) return !(start < lo || start > hi);
    double const t_a = (lo - start) / direction;
    double const t_b = (hi - start) / direction;
    double const t_near = direction > 0.0 ? t_a : t_b;
    double const t_far = direction > 0.0 ? t_b : t_a;
    t_enter = std::max(t_enter, t_near);
    t_exit = std::min(t_exit, t_far);
    return !(t_enter > t_exit);
}

/// \brief How far each face of a structure's bounds is grown before its span along a march is
///   clipped, in mm.
constexpr double k_span_slack_mm = 1.0;

/// \brief How far each face of a structure's grid box, and of the march's query box, is grown
///   before the long march's grid filter, in mm.
constexpr double k_grid_slack_mm = 1.0;

/// \brief How far each term of a square's solid envelope is grown, in mm.
constexpr double k_envelope_slack_mm = 1.0;

/// \brief A structure the march may meet and the parameters between which it may meet it.
struct StructureSpan {
    std::size_t index = 0;
    double t_enter = 0.0;
    double t_exit = 0.0;
};

/// \brief One closed z interval of a square's solid envelope, in mm.
struct EnvelopeTerm {
    double lo = 0.0;
    double hi = 0.0;
};

/// \brief Clips `start + direction * t`, t in [0, t_max], against `bounds` grown by
///   `k_span_slack_mm` per face.
/// \detail Returns false only when the segment provably misses the grown box; otherwise
///   `t_enter`/`t_exit` hold the clipped parameter interval.
bool clipSpan(Vec3<double> const& start, Vec3<double> const& direction, double t_max,
              StructureBounds const& bounds, double& t_enter, double& t_exit) {
    t_enter = 0.0;
    t_exit = t_max;
    return clipSlab(start.x, direction.x, bounds.min_mm.x - k_span_slack_mm,
                    bounds.max_mm.x + k_span_slack_mm, t_enter, t_exit) &&
           clipSlab(start.y, direction.y, bounds.min_mm.y - k_span_slack_mm,
                    bounds.max_mm.y + k_span_slack_mm, t_enter, t_exit) &&
           clipSlab(start.z, direction.z, bounds.min_mm.z - k_span_slack_mm,
                    bounds.max_mm.z + k_span_slack_mm, t_enter, t_exit);
}

/// \brief Whether the map's layers allow the clear-square skip: layer 0's grid is at least 2 x 2,
///   the cell size is positive, and every other layer shares layer 0's grid or has none.
bool squareSkipApplies(GameMap const& map) {
    if (map.layers.empty() || !(map.cell_size_m * 1000.0 > 0.0)) return false;
    MapLayer const& grid = map.layers[0];
    if (grid.grid_width < 2 || grid.grid_height < 2) return false;
    for (MapLayer const& layer : map.layers) {
        bool const empty = layer.grid_width == 0 || layer.grid_height == 0;
        bool const shared =
            layer.grid_width == grid.grid_width && layer.grid_height == grid.grid_height;
        if (!empty && !shared) return false;
    }
    return true;
}

/// \brief Builds the solid envelope of lattice square `(i, j)` into `envelope`.
/// \pre `squareSkipApplies(map)`; `i + 1 < grid_width` and `j + 1 < grid_height` of layer 0.
/// \detail The envelope is the union of: z at most layer 0's highest corner; for each odd
///   layer with a successor, its lowest corner to its successor's highest; for a trailing
///   odd layer, z at least its lowest corner; and, for every `k_solid` region listed at one
///   of the four corner vertices, the bound the corner heights give its span (`k_layer_gap`: both
///   layers' lowest to highest corner, none when the base layer is the top one;
///   `k_layer_offset`: the base layer's corner range plus the offsets; `k_z_span`: the span
///   itself). `k_void` regions add nothing. Each bound is grown by `k_envelope_slack_mm`; a layer
///   with an empty grid reads 0 at every
///   corner.
void buildSquareEnvelope(GameMap const& map, std::uint32_t i, std::uint32_t j,
                         std::vector<EnvelopeTerm>& envelope) {
    envelope.clear();
    std::uint32_t const width = map.layers[0].grid_width;
    std::size_t const corners[4] = {static_cast<std::size_t>(j) * width + i,
                                    static_cast<std::size_t>(j) * width + i + 1,
                                    static_cast<std::size_t>(j + 1) * width + i,
                                    static_cast<std::size_t>(j + 1) * width + i + 1};
    double constexpr k_infinity = std::numeric_limits<double>::infinity();
    auto const range = [&](std::size_t layer_index, double& lo, double& hi) {
        MapLayer const& layer = map.layers[layer_index];
        if (layer.grid_width == 0 || layer.grid_height == 0) {
            lo = 0.0;
            hi = 0.0;
            return;
        }
        lo = k_infinity;
        hi = -k_infinity;
        for (std::size_t const corner : corners) {
            double const height_mm = static_cast<double>(layer.heights_m[corner]) * 1000.0;
            lo = std::min(lo, height_mm);
            hi = std::max(hi, height_mm);
        }
    };
    std::size_t const n = map.layers.size();
    double lo = 0.0;
    double hi = 0.0;
    range(0, lo, hi);
    envelope.push_back({-k_infinity, hi + k_envelope_slack_mm});
    for (std::size_t l = 1; l < n; l += 2) {
        double lo_l = 0.0;
        double hi_l = 0.0;
        range(l, lo_l, hi_l);
        if (l + 1 < n) {
            double lo_next = 0.0;
            double hi_next = 0.0;
            range(l + 1, lo_next, hi_next);
            envelope.push_back({lo_l - k_envelope_slack_mm, hi_next + k_envelope_slack_mm});
        } else {
            envelope.push_back({lo_l - k_envelope_slack_mm, k_infinity});
        }
    }

    thread_local std::vector<std::uint32_t> ids;
    ids.clear();
    for (std::size_t const corner : corners) {
        if (map.region_index_offsets.size() <= corner + 1) continue;
        for (std::uint32_t k = map.region_index_offsets[corner];
             k < map.region_index_offsets[corner + 1]; ++k) {
            ids.push_back(map.region_index_ids[k]);
        }
    }
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    for (std::uint32_t const id : ids) {
        Region const& region = map.regions[id];
        if (region.sign != RegionSign::k_solid) continue;
        double const z_lo = std::min(region.z_min_mm, region.z_max_mm);
        double const z_hi = std::max(region.z_min_mm, region.z_max_mm);
        std::size_t const b = region.base_layer;
        switch (region.extent) {
            case RegionExtent::k_layer_gap: {
                double lo_b = 0.0;
                double hi_b = 0.0;
                double lo_n = 0.0;
                double hi_n = 0.0;
                if (b + 1 >= n) break;
                range(b, lo_b, hi_b);
                range(b + 1, lo_n, hi_n);
                envelope.push_back({std::min(lo_b, lo_n) - k_envelope_slack_mm,
                                    std::max(hi_b, hi_n) + k_envelope_slack_mm});
                break;
            }
            case RegionExtent::k_layer_offset: {
                double lo_b = 0.0;
                double hi_b = 0.0;
                if (b >= n) break;
                range(b, lo_b, hi_b);
                envelope.push_back(
                    {lo_b + z_lo - k_envelope_slack_mm, hi_b + z_hi + k_envelope_slack_mm});
                break;
            }
            case RegionExtent::k_z_span:
                envelope.push_back({z_lo - k_envelope_slack_mm, z_hi + k_envelope_slack_mm});
                break;
        }
    }
}

/// \brief The column test of one march, skipping samples in clear squares.
/// \detail Remembers the last lattice square a sample fell in and its envelope, so consecutive
///   samples in one square build the envelope once.
class ColumnTester {
   public:
    /// \brief Prepares the column tests of one march over `map`.
    explicit ColumnTester(GameMap const& map, std::vector<EnvelopeTerm>& envelope)
        : m_map(map), m_envelope(envelope), m_skip_applies(squareSkipApplies(map)) {}

    /// \brief Whether `point_mm` lies in a solid column; equals `isSolidColumn(map, point_mm)`.
    bool solid(Vec3<double> const& point_mm) {
        if (m_skip_applies && inClearAir(point_mm)) return false;
        return isSolidColumn(m_map, point_mm);
    }

   private:
    /// \brief Whether `point_mm` lies in a clear square outside its solid envelope.
    bool inClearAir(Vec3<double> const& point_mm) {
        MapLayer const& grid = m_map.layers[0];
        double const cell_mm = m_map.cell_size_m * 1000.0;
        double const gx = (point_mm.x + m_map.width_m * 1000.0 / 2.0) / cell_mm;
        double const gy = (point_mm.y + m_map.depth_m * 1000.0 / 2.0) / cell_mm;
        if (!(gx >= 0.0 && gx < static_cast<double>(grid.grid_width - 1))) return false;
        if (!(gy >= 0.0 && gy < static_cast<double>(grid.grid_height - 1))) return false;
        auto const i = static_cast<std::uint32_t>(gx);
        auto const j = static_cast<std::uint32_t>(gy);
        if (!m_has_square || i != m_square_i || j != m_square_j) {
            m_has_square = true;
            m_square_i = i;
            m_square_j = j;
            buildSquareEnvelope(m_map, i, j, m_envelope);
        }
        for (EnvelopeTerm const& term : m_envelope) {
            if (point_mm.z >= term.lo && point_mm.z <= term.hi) return false;
        }
        return true;
    }

    GameMap const& m_map;
    std::vector<EnvelopeTerm>& m_envelope;
    bool m_skip_applies = false;
    bool m_has_square = false;
    std::uint32_t m_square_i = 0;
    std::uint32_t m_square_j = 0;
};

/// \brief Whether the sample at parameter `t` and point `point_mm` is solid.
/// \pre every span's index is below `map.structures.size()`.
/// \detail Tests a structure only when `t` lies within its span.
bool isSolidSampleAt(GameMap const& map, ColumnTester& column,
                     std::vector<StructureSpan> const& spans, double t,
                     Vec3<double> const& point_mm) {
    for (StructureSpan const& span : spans) {
        if (t < span.t_enter || t > span.t_exit) continue;
        if (structureContainsPoint(map.structures[span.index], point_mm)) return true;
    }
    return column.solid(point_mm);
}

}  // namespace

ClearanceHit clearanceAlong(GameMap const& map, Vec3<double> const& start_mm,
                            Vec3<double> const& direction, double range_mm, double step_mm,
                            double probe_mm) {
    int const sample_count = static_cast<int>(std::floor(range_mm / step_mm));
    Vec3<double> const probe_point = start_mm + direction * probe_mm;

    bool const on_grid = structureGridCovers(map.structure_grid, map.structures.size());
    thread_local std::vector<std::uint32_t> candidates;

    if (sample_count + 1 < k_broad_phase_min_samples && on_grid) {
        if (isSolidSampleOnGrid(map, probe_point, candidates)) return {true, 0.0};
        for (int k = 1; k <= sample_count; ++k) {
            double const distance_mm = static_cast<double>(k) * step_mm;
            if (isSolidSampleOnGrid(map, start_mm + direction * distance_mm, candidates)) {
                return {true, distance_mm};
            }
        }
        return {false, 0.0};
    }
    if (sample_count + 1 < k_broad_phase_min_samples) {
        if (isSolidSample(map, probe_point)) return {true, 0.0};
        for (int k = 1; k <= sample_count; ++k) {
            double const distance_mm = static_cast<double>(k) * step_mm;
            if (isSolidSample(map, start_mm + direction * distance_mm)) return {true, distance_mm};
        }
        return {false, 0.0};
    }

    thread_local std::vector<StructureSpan> spans;
    thread_local std::vector<EnvelopeTerm> envelope;
    spans.clear();
    double const t_max = std::max(probe_mm, static_cast<double>(sample_count) * step_mm);
    auto const add_span = [&](std::size_t index) {
        double t_enter = 0.0;
        double t_exit = 0.0;
        if (clipSpan(start_mm, direction, t_max, structureBounds(map.structures[index]), t_enter,
                     t_exit)) {
            spans.push_back({index, t_enter, t_exit});
        }
    };
    if (on_grid) {
        Vec3<double> const end_mm = start_mm + direction * t_max;
        Vec3<double> const slack{k_grid_slack_mm, k_grid_slack_mm, k_grid_slack_mm};
        StructureBox const query{
            Vec3<double>{std::min(start_mm.x, end_mm.x), std::min(start_mm.y, end_mm.y),
                         std::min(start_mm.z, end_mm.z)} -
                slack,
            Vec3<double>{std::max(start_mm.x, end_mm.x), std::max(start_mm.y, end_mm.y),
                         std::max(start_mm.z, end_mm.z)} +
                slack};
        structureGridCandidates(map.structure_grid, query, &candidates);
        for (std::uint32_t const index : candidates) {
            StructureBox const& box = map.structure_grid.boxes[index];
            if (segmentMeetsBox({box.min_mm - slack, box.max_mm + slack}, start_mm, direction,
                                t_max)) {
                add_span(index);
            }
        }
    } else {
        for (std::size_t index = 0; index < map.structures.size(); ++index) add_span(index);
    }
    ColumnTester column(map, envelope);

    if (isSolidSampleAt(map, column, spans, probe_mm, probe_point)) return {true, 0.0};
    for (int k = 1; k <= sample_count; ++k) {
        double const distance_mm = static_cast<double>(k) * step_mm;
        Vec3<double> const sample_point = start_mm + direction * distance_mm;
        if (isSolidSampleAt(map, column, spans, distance_mm, sample_point)) {
            return {true, distance_mm};
        }
    }
    return {false, 0.0};
}

}  // namespace unbound
