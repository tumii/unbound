#include "src/unbound/render3d/camera_arm.hpp"

#include <algorithm>
#include <limits>

#include "src/unbound/world/volume_sample.hpp"

namespace unbound::render3d {

namespace {

// True iff `p` keeps at least `clearance_mm` of daylight from every solid
// z-interval at its column -- an unbounded lower/upper bound (bedrock below,
// an unclosed cave roof above) always fails this, which is correct: there is
// no clearance from infinite rock. Mirrors physics/volume_contact.cpp's
// insideSolid, duplicated rather than shared so render3d never links the sim
// (GUIDELINES: the camera is render-side and must not touch it).
bool clearOfSolid(GameMap const& map, Vec3 const& p, double clearance_mm) {
    for (SolidInterval const& interval :
         solidIntervals(map, milliMetersF64(p.x), milliMetersF64(p.y))) {
        double const bottom = interval.lower.has_value()
                                  ? toMillimetersF64(interval.lower->height_mm)
                                  : -std::numeric_limits<double>::infinity();
        double const top = interval.upper.has_value() ? toMillimetersF64(interval.upper->height_mm)
                                                      : std::numeric_limits<double>::infinity();
        if (p.z > bottom - clearance_mm && p.z < top + clearance_mm) return false;
    }
    return true;
}

}  // namespace

SpringArmResult resolveSpringArm(GameMap const& map, Vec3 const& pivot,
                                 Vec3 const& desired_position, double min_distance_mm,
                                 double clearance_mm, double step_mm) {
    Vec3 const delta = desired_position - pivot;
    double const full_length_mm = length(delta);
    if (full_length_mm < 1e-6) return {pivot, false};

    Vec3 const dir = delta * (1.0 / full_length_mm);
    double const min_mm = std::clamp(min_distance_mm, 0.0, full_length_mm);

    // Pivot itself has no daylight (e.g. wedged into a wall): collapse
    // straight to the floor rather than marching outward from an already-
    // invalid start.
    if (!clearOfSolid(map, pivot, clearance_mm)) return {pivot + dir * min_mm, true};

    step_mm = std::max(step_mm, 1.0);  // guard a zero/negative step from stalling
    double t_prev = 0.0;               // last sample known clear
    double t = step_mm;
    while (true) {
        bool const is_last = t >= full_length_mm;
        double const t_sample = is_last ? full_length_mm : t;
        Vec3 const p = pivot + dir * t_sample;
        if (!clearOfSolid(map, p, clearance_mm)) {
            double lo = t_prev;
            double hi = t_sample;
            for (int i = 0; i < k_camera_arm_refine_iterations; ++i) {
                double const mid = 0.5 * (lo + hi);
                if (clearOfSolid(map, pivot + dir * mid, clearance_mm)) {
                    lo = mid;
                } else {
                    hi = mid;
                }
            }
            return {pivot + dir * std::max(lo, min_mm), true};
        }
        if (is_last) return {desired_position, false};
        t_prev = t_sample;
        t += step_mm;
    }
}

}  // namespace unbound::render3d
