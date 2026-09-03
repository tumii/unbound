#include "src/unbound/world/jet_clearance.hpp"

#include <cmath>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/volume_sample.hpp"

namespace unbound {

namespace {

bool isSolidSample(GameMap const& map, Vec3<double> const& point_mm) {
    std::vector<SolidInterval> const intervals =
        solidIntervals(map, milliMetersF64(point_mm.x), milliMetersF64(point_mm.y));
    for (SolidInterval const& interval : intervals) {
        bool const above_lower = !interval.lower.has_value() ||
                                 point_mm.z >= toMillimetersF64(interval.lower->height_mm);
        bool const below_upper = !interval.upper.has_value() ||
                                 point_mm.z <= toMillimetersF64(interval.upper->height_mm);
        if (above_lower && below_upper) return true;
    }
    for (StructurePrimitive const& structure : map.structures) {
        if (structureContainsPoint(structure, point_mm)) return true;
    }
    return false;
}

}  // namespace

ClearanceHit clearanceAlong(GameMap const& map, Vec3<double> const& start_mm,
                            Vec3<double> const& direction, double range_mm, double step_mm,
                            double probe_mm) {
    Vec3<double> const probe_point = start_mm + direction * probe_mm;
    if (isSolidSample(map, probe_point)) return {true, 0.0};

    int const sample_count = static_cast<int>(std::floor(range_mm / step_mm));
    for (int k = 1; k <= sample_count; ++k) {
        double const distance_mm = static_cast<double>(k) * step_mm;
        Vec3<double> const sample_point = start_mm + direction * distance_mm;
        if (isSolidSample(map, sample_point)) return {true, distance_mm};
    }
    return {false, 0.0};
}

}  // namespace unbound
