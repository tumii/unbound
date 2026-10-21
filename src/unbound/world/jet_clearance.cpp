#include "src/unbound/world/jet_clearance.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "src/unbound/world/structure_bounds.hpp"
#include "src/unbound/world/structure_contains.hpp"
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

/// \brief Whether `point_mm` is solid, testing only the structures at `candidates`.
/// \pre every index in `candidates` is below `map.structures.size()`.
bool isSolidSampleAmong(GameMap const& map, std::vector<std::size_t> const& candidates,
                        Vec3<double> const& point_mm) {
    if (isSolidColumn(map, point_mm)) return true;
    for (std::size_t const index : candidates) {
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

/// \brief Whether the segment `start + direction * t`, t in [0, t_max], may meet `bounds`.
/// \detail Conservative: false only when the segment provably misses the box.
bool segmentMayMeet(Vec3<double> const& start, Vec3<double> const& direction, double t_max,
                    StructureBounds const& bounds) {
    double t_enter = 0.0;
    double t_exit = t_max;
    return clipSlab(start.x, direction.x, bounds.min_mm.x, bounds.max_mm.x, t_enter, t_exit) &&
           clipSlab(start.y, direction.y, bounds.min_mm.y, bounds.max_mm.y, t_enter, t_exit) &&
           clipSlab(start.z, direction.z, bounds.min_mm.z, bounds.max_mm.z, t_enter, t_exit);
}

}  // namespace

ClearanceHit clearanceAlong(GameMap const& map, Vec3<double> const& start_mm,
                            Vec3<double> const& direction, double range_mm, double step_mm,
                            double probe_mm) {
    int const sample_count = static_cast<int>(std::floor(range_mm / step_mm));
    Vec3<double> const probe_point = start_mm + direction * probe_mm;

    if (sample_count + 1 < k_broad_phase_min_samples) {
        if (isSolidSample(map, probe_point)) return {true, 0.0};
        for (int k = 1; k <= sample_count; ++k) {
            double const distance_mm = static_cast<double>(k) * step_mm;
            if (isSolidSample(map, start_mm + direction * distance_mm)) return {true, distance_mm};
        }
        return {false, 0.0};
    }

    thread_local std::vector<std::size_t> candidates;
    candidates.clear();
    double const t_max = std::max(probe_mm, static_cast<double>(sample_count) * step_mm);
    for (std::size_t index = 0; index < map.structures.size(); ++index) {
        if (segmentMayMeet(start_mm, direction, t_max, structureBounds(map.structures[index]))) {
            candidates.push_back(index);
        }
    }

    if (isSolidSampleAmong(map, candidates, probe_point)) return {true, 0.0};
    for (int k = 1; k <= sample_count; ++k) {
        double const distance_mm = static_cast<double>(k) * step_mm;
        Vec3<double> const sample_point = start_mm + direction * distance_mm;
        if (isSolidSampleAmong(map, candidates, sample_point)) return {true, distance_mm};
    }
    return {false, 0.0};
}

}  // namespace unbound
