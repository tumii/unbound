/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/camera_arm.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

#include "src/unbound/world/box_section.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_bounds.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/structure_frame.hpp"
#include "src/unbound/world/structure_grid.hpp"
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

/// \brief Whether `q` lies inside `o`'s structure, surface inclusive: structureContainsPoint,
///   with the axes cached on a tilted untapered box.
/// \detail For `o.tilted_box` the local point is structureLocalPoint's sum, written term for
///   term in its order with `o.axes`, and the test is boxContains's untapered branch, so the
///   answer equals structureContainsPoint(*o.structure, q) bit for bit.
bool obstacleContains(CameraObstacle const& o, Vec3 const& q) {
    if (!o.tilted_box) {
        return structureContainsPoint(*o.structure, unbound::Vec3<double>{q.x, q.y, q.z});
    }
    StructurePrimitive const& s = *o.structure;
    double const dx = q.x - s.center_x_mm;
    double const dy = q.y - s.center_y_mm;
    double const dz = q.z - s.center_z_mm;
    StructureAxes const& a = o.axes;
    double const lx = a.x.x * dx + a.x.y * dy + a.x.z * dz;
    double const ly = a.y.x * dx + a.y.y * dy + a.y.z * dz;
    double const lz = a.z.x * dx + a.z.y * dy + a.z.z * dz;
    return std::abs(lx) <= s.half_x_mm && std::abs(ly) <= s.half_y_mm &&
           std::abs(lz) <= s.half_z_mm;
}

/// \brief Whether `q` lies inside the map volume or inside any of `obstacles`.
bool boomPointSolid(GameMap const& map, std::vector<CameraObstacle> const& obstacles,
                    Vec3 const& q) {
    if (pointInSolidColumn(map, milliMetersF64(q.x), milliMetersF64(q.y), milliMetersF64(q.z))) {
        return true;
    }
    for (CameraObstacle const& o : obstacles) {
        if (q.x < o.bounds.min_mm.x || q.x > o.bounds.max_mm.x || q.y < o.bounds.min_mm.y ||
            q.y > o.bounds.max_mm.y || q.z < o.bounds.min_mm.z || q.z > o.bounds.max_mm.z) {
            continue;
        }
        if (obstacleContains(o, q)) return true;
    }
    return false;
}

/// \brief The 15-point stencil test of cameraPointClear against `obstacles` instead of every
///   structure of the map.
bool boomPointClear(GameMap const& map, std::vector<CameraObstacle> const& obstacles, Vec3 const& p,
                    double c) {
    double const d = c / std::sqrt(3.0);
    Vec3 const offsets[] = {
        {0.0, 0.0, 0.0}, {c, 0.0, 0.0},  {-c, 0.0, 0.0}, {0.0, c, 0.0}, {0.0, -c, 0.0},
        {0.0, 0.0, c},   {0.0, 0.0, -c}, {d, d, d},      {d, d, -d},    {d, -d, d},
        {d, -d, -d},     {-d, d, d},     {-d, d, -d},    {-d, -d, d},   {-d, -d, -d},
    };
    for (Vec3 const& o : offsets) {
        if (boomPointSolid(map, obstacles, p + o)) return false;
    }
    return true;
}

/// \brief Every structure of `map` whose bounds, padded by `pad_mm`, overlap the box [lo, hi],
///   in `map.structures` order.
/// \detail The grid box contains its solid, so a structure that contains a point of the padded box
///   has its grid box meet the padded box: the grid candidates hold every such structure. One
///   whose grid box misses the padded box is left out even when its bounds overlap the box.
std::vector<CameraObstacle> boomObstacles(GameMap const& map, Vec3 const& lo, Vec3 const& hi,
                                          double pad_mm) {
    std::vector<CameraObstacle> out;
    auto const keep = [&](StructurePrimitive const& s) {
        StructureBounds const b = structureBounds(s);
        if (b.max_mm.x + pad_mm < lo.x || b.min_mm.x - pad_mm > hi.x ||
            b.max_mm.y + pad_mm < lo.y || b.min_mm.y - pad_mm > hi.y ||
            b.max_mm.z + pad_mm < lo.z || b.min_mm.z - pad_mm > hi.z) {
            return;
        }
        CameraObstacle o{&s, b};
        if (s.kind == StructureKind::k_box && structureTilted(s) && !boxIsTapered(s)) {
            o.axes = structureAxes(s);
            o.tilted_box = true;
        }
        out.push_back(o);
    };
    if (!structureGridCovers(map.structure_grid, map.structures.size())) {
        for (StructurePrimitive const& s : map.structures) keep(s);
        return out;
    }
    StructureBox const query{{lo.x - pad_mm, lo.y - pad_mm, lo.z - pad_mm},
                             {hi.x + pad_mm, hi.y + pad_mm, hi.z + pad_mm}};
    std::vector<std::uint32_t> candidates;
    structureGridCandidates(map.structure_grid, query, &candidates);
    for (std::uint32_t const i : candidates) keep(map.structures[i]);
    return out;
}

/// \brief One boom leg from `a` to `b`, as resolveCameraBoom's \detail describes.
Vec3 boomLeg(GameMap const& map, std::vector<CameraObstacle> const& obstacles, Vec3 const& a,
             Vec3 const& b, double c, double step_mm) {
    Vec3 const delta = b - a;
    double const full_length_mm = length(delta);
    if (full_length_mm < 1e-6) return a;
    if (!boomPointClear(map, obstacles, a, c)) return a;
    Vec3 const dir = delta * (1.0 / full_length_mm);
    double t_prev = 0.0;
    double t = step_mm;
    while (true) {
        bool const is_last = t >= full_length_mm;
        Vec3 const p = is_last ? b : a + dir * t;
        if (!boomPointClear(map, obstacles, p, c)) {
            double lo = t_prev;
            double hi = is_last ? full_length_mm : t;
            for (int i = 0; i < k_camera_arm_refine_iterations; ++i) {
                double const mid = 0.5 * (lo + hi);
                if (boomPointClear(map, obstacles, a + dir * mid, c)) {
                    lo = mid;
                } else {
                    hi = mid;
                }
            }
            return a + dir * lo;
        }
        if (is_last) return b;
        t_prev = t;
        t += step_mm;
    }
}

}  // namespace

bool cameraPointClear(GameMap const& map, Vec3 const& p, double clearance_mm) {
    Vec3 const lo{p.x - clearance_mm, p.y - clearance_mm, p.z - clearance_mm};
    Vec3 const hi{p.x + clearance_mm, p.y + clearance_mm, p.z + clearance_mm};
    return boomPointClear(map, boomObstacles(map, lo, hi, 0.0), p, clearance_mm);
}

bool cameraTerrainClear(GameMap const& map, Vec3 const& p, double clearance_mm) {
    return boomPointClear(map, {}, p, clearance_mm);
}

std::vector<CameraObstacle> cameraObstacles(GameMap const& map, Vec3 const& lo, Vec3 const& hi,
                                            double clearance_mm) {
    return boomObstacles(map, lo, hi, clearance_mm);
}

bool cameraPointClear(GameMap const& map, std::vector<CameraObstacle> const& obstacles,
                      Vec3 const& p, double clearance_mm) {
    return boomPointClear(map, obstacles, p, clearance_mm);
}

Vec3 resolveCameraBoom(GameMap const& map, Vec3 const& base, Vec3 const& pivot, Vec3 const& desired,
                       double clearance_mm, double step_mm) {
    step_mm = std::max(step_mm, 1.0);
    Vec3 const far = base + (desired - pivot);
    Vec3 const lo{std::min({base.x, pivot.x, desired.x, far.x}),
                  std::min({base.y, pivot.y, desired.y, far.y}),
                  std::min({base.z, pivot.z, desired.z, far.z})};
    Vec3 const hi{std::max({base.x, pivot.x, desired.x, far.x}),
                  std::max({base.y, pivot.y, desired.y, far.y}),
                  std::max({base.z, pivot.z, desired.z, far.z})};
    std::vector<CameraObstacle> const obstacles = boomObstacles(map, lo, hi, clearance_mm);
    Vec3 const p1 = boomLeg(map, obstacles, base, pivot, clearance_mm, step_mm);
    bool const at_pivot = p1.x == pivot.x && p1.y == pivot.y && p1.z == pivot.z;
    Vec3 const end = at_pivot ? desired : p1 + (desired - pivot);
    return boomLeg(map, obstacles, p1, end, clearance_mm, step_mm);
}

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
