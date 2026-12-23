/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/volume_contact.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/constants.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

namespace {

// A sweep that stops at a boundary lands the body exactly ON it, so its
// penetration there is zero up to float error. That contact must still be
// reported: it is what cancels the into-face velocity, and without it a body at
// ski speed would arrive at the boundary with its speed intact and cross it the
// next tick. A micron of slack is far below anything the sim can express.
constexpr double k_boundary_touch_mm = 1e-3;

Vec3<double> toNormal(IntervalBound const& bound) {
    return Vec3<double>{bound.normal_x, bound.normal_y, bound.normal_z};
}

// Whether layer floor_layer + 1 bounds no void from below in the column `intervals` (carved or
// merged), and the solid run holding floor_mm tops out at or below reach_mm.
bool pairOpenOver(std::span<SolidInterval const> intervals, std::size_t floor_layer,
                  double floor_mm, double reach_mm) {
    auto const ceiling_index = static_cast<std::uint32_t>(floor_layer + 1);
    for (SolidInterval const& interval : intervals) {
        if (interval.lower.has_value() && interval.lower->face.origin == FaceOrigin::k_layer &&
            interval.lower->face.index == ceiling_index) {
            return false;
        }
    }
    for (SolidInterval const& interval : intervals) {
        double const bottom = interval.lower.has_value()
                                  ? interval.lower->height_mm.numerical_value_in(mm)
                                  : -std::numeric_limits<double>::infinity();
        double const top = interval.upper.has_value()
                               ? interval.upper->height_mm.numerical_value_in(mm)
                               : std::numeric_limits<double>::infinity();
        if (floor_mm >= bottom - k_ground_epsilon_mm && floor_mm <= top + k_ground_epsilon_mm) {
            return top <= reach_mm;
        }
    }
    return false;
}

/// \brief Whether `bottom_mm` is at or above the middle of the finite solid run whose lower bound
///   is layer `floor_layer + 1` in the column `intervals`; false when that run is absent or has no
///   finite top.
bool bodyOverSlab(std::span<SolidInterval const> intervals, std::size_t floor_layer,
                  double bottom_mm) {
    auto const ceiling_index = static_cast<std::uint32_t>(floor_layer + 1);
    for (SolidInterval const& interval : intervals) {
        if (!interval.lower.has_value() || interval.lower->face.origin != FaceOrigin::k_layer ||
            interval.lower->face.index != ceiling_index) {
            continue;
        }
        if (!interval.upper.has_value()) return false;
        double const slab_bottom_mm = interval.lower->height_mm.numerical_value_in(mm);
        double const slab_top_mm = interval.upper->height_mm.numerical_value_in(mm);
        return bottom_mm >= 0.5 * (slab_bottom_mm + slab_top_mm);
    }
    return false;
}

// Whether layer `floor_layer`'s raw height `floor_mm` lies in none of the column's `intervals`: a
// void region removed the floor surface there, so the pair bounds nothing the body could be wedged
// in.
bool floorInOpenAir(std::span<SolidInterval const> intervals, double floor_mm) {
    for (SolidInterval const& interval : intervals) {
        double const bottom = interval.lower.has_value()
                                  ? interval.lower->height_mm.numerical_value_in(mm)
                                  : -std::numeric_limits<double>::infinity();
        double const top = interval.upper.has_value()
                               ? interval.upper->height_mm.numerical_value_in(mm)
                               : std::numeric_limits<double>::infinity();
        if (floor_mm >= bottom - k_ground_epsilon_mm && floor_mm <= top + k_ground_epsilon_mm) {
            return false;
        }
    }
    return true;
}

}  // namespace

// ISSUE 26-12-22-69 Contacts with terrain and region edges are approximate
VolumeContact classifyVolumeContact(GameMap const& map, FootprintDisc const& disc,
                                    MilliMeterF64 z_mm, std::optional<FaceId> prev_face) {
    thread_local std::vector<SolidInterval> centre_intervals;
    return classifyVolumeContact(map, disc, z_mm, prev_face, &centre_intervals);
}

VolumeContact classifyVolumeContact(GameMap const& map, FootprintDisc const& disc,
                                    MilliMeterF64 z_mm, std::optional<FaceId> prev_face,
                                    std::vector<SolidInterval>* centre_intervals) {
    solidIntervalsInto(map, disc.x_mm, disc.y_mm, centre_intervals);
    // The same tolerance step() calls a body grounded within: a face the sim
    // treats as underfoot must classify as the support, never as a ceiling.
    BearingFace const bearing =
        bearingFace(map, disc, *centre_intervals, z_mm, prev_face, k_ground_epsilon_mm * mm);

    VolumeContact contact;
    if (!bearing.found) return contact;
    contact.face = bearing.face;
    contact.ground = VolumePlane{
        bearing.height_mm, Vec3<double>{bearing.normal_x, bearing.normal_y, bearing.normal_z}};

    // The ceiling is the lowest interval bottom at or above the bearing face --
    // the underside of whatever closes over the void the body is in. This is why
    // the bearing face must be the one actually under the BODY: a face carried in
    // from a column the body has left puts the clamp against an interval far
    // below it, and that clamp is a fall, not a depenetration (see bearingFace's
    // one-directional continuity rule). Read at the disc's centre, the same
    // column the height comes from. Its normal already points down out of
    // solidIntervals, i.e. at the body beneath it.
    double const ground_mm = bearing.height_mm.numerical_value_in(mm);
    for (SolidInterval const& interval : *centre_intervals) {
        if (!interval.lower.has_value()) continue;
        if (interval.lower->height_mm.numerical_value_in(mm) < ground_mm - k_ground_epsilon_mm) {
            continue;
        }
        contact.ceiling = VolumePlane{interval.lower->height_mm, toNormal(*interval.lower)};
        break;
    }
    return contact;
}

MilliMeterF64 pinchDepth(GameMap const& map, std::size_t floor_layer, MilliMeterF64 x_mm,
                         MilliMeterF64 y_mm, MilliMeterF64 body_height, MilliMeterF64 bottom_z_mm) {
    std::size_t const ceiling_layer = floor_layer + 1;
    if (ceiling_layer >= map.layers.size()) return 0.0 * mm;
    double const floor_mm =
        layerSurfaceAt(map, floor_layer, x_mm, y_mm).height_mm.numerical_value_in(mm);
    double const ceiling_mm =
        layerSurfaceAt(map, ceiling_layer, x_mm, y_mm).height_mm.numerical_value_in(mm);
    MilliMeterF64 const depth = body_height - (ceiling_mm - floor_mm) * mm;
    if (depth <= 0.0 * mm) return depth;
    double const reach_mm = (bottom_z_mm + body_height).numerical_value_in(mm);
    thread_local std::vector<SolidInterval> intervals;
    solidIntervalsInto(map, x_mm, y_mm, &intervals);
    if (pairOpenOver(intervals, floor_layer, floor_mm, reach_mm)) return 0.0 * mm;
    if (bodyOverSlab(intervals, floor_layer, bottom_z_mm.numerical_value_in(mm))) return 0.0 * mm;
    if (floorInOpenAir(intervals, floor_mm)) return 0.0 * mm;
    return depth;
}

PinchClip clipPinch(MilliMeterF64 start_depth, MilliMeterF64 end_depth) {
    MilliMeterF64 const allowed = std::max(start_depth, 0.0 * mm);
    if (end_depth <= allowed) return PinchClip{};
    // end_depth > allowed >= start_depth, so the span is strictly positive.
    double const span_mm = (end_depth - start_depth).numerical_value_in(mm);
    double const travel = (allowed - start_depth).numerical_value_in(mm) / span_mm;
    return PinchClip{true, std::clamp(travel, 0.0, 1.0)};
}

bool insideSolid(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm, MilliMeterF64 z_mm,
                 MilliMeterF64 tolerance_mm) {
    thread_local std::vector<SolidInterval> intervals;
    solidIntervalsInto(map, x_mm, y_mm, &intervals);
    return insideSolid(intervals, z_mm, tolerance_mm);
}

bool insideSolid(std::span<SolidInterval const> intervals, MilliMeterF64 z_mm,
                 MilliMeterF64 tolerance_mm) {
    double const z = z_mm.numerical_value_in(mm);
    double const tolerance = tolerance_mm.numerical_value_in(mm);
    for (SolidInterval const& interval : intervals) {
        double const bottom = interval.lower.has_value()
                                  ? interval.lower->height_mm.numerical_value_in(mm)
                                  : -std::numeric_limits<double>::infinity();
        double const top = interval.upper.has_value()
                               ? interval.upper->height_mm.numerical_value_in(mm)
                               : std::numeric_limits<double>::infinity();
        if (z > bottom + tolerance && z < top - tolerance) return true;
    }
    return false;
}

std::optional<MilliMeterF64> nearestOpenFeetZ(GameMap const& map, MilliMeterF64 x_mm,
                                              MilliMeterF64 y_mm, MilliMeterF64 z_mm,
                                              MilliMeterF64 height_mm, MilliMeterF64 tolerance_mm) {
    double const z = z_mm.numerical_value_in(mm);
    double const tolerance = tolerance_mm.numerical_value_in(mm);
    for (SolidInterval const& interval : solidIntervals(map, x_mm, y_mm)) {
        double const bottom = interval.lower.has_value()
                                  ? interval.lower->height_mm.numerical_value_in(mm)
                                  : -std::numeric_limits<double>::infinity();
        double const top = interval.upper.has_value()
                               ? interval.upper->height_mm.numerical_value_in(mm)
                               : std::numeric_limits<double>::infinity();
        if (!(z > bottom + tolerance && z < top - tolerance)) continue;
        std::optional<double> up;
        if (interval.upper.has_value()) up = top;
        std::optional<double> down;
        if (interval.lower.has_value()) {
            double const feet = bottom - height_mm.numerical_value_in(mm);
            if (!insideSolid(map, x_mm, y_mm, feet * mm, tolerance_mm)) down = feet;
        }
        if (up && (!down || std::abs(*up - z) <= std::abs(*down - z))) return *up * mm;
        if (down) return *down * mm;
        return std::nullopt;
    }
    return std::nullopt;
}

FootprintCylinder bodyCylinder(Vec3<Length> const& feet, Length radius, Length rise) {
    Length const inset = k_ground_epsilon_mm * mm;
    FootprintCylinder cylinder;
    cylinder.x_mm = feet.x;
    cylinder.y_mm = feet.y;
    cylinder.radius_mm = radius;
    cylinder.z_bottom_mm = feet.z + inset;
    cylinder.z_top_mm = feet.z + rise - inset;
    return cylinder;
}

namespace {

// True iff `top_mm` is the standable top of the solid at (x_mm, y_mm) -- an
// interval upper bound there, i.e. open above rather than buried under more
// rock. A solid region's top only ever bears a body where it is exposed.
bool topIsExposedAt(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm, double top_mm) {
    thread_local std::vector<SolidInterval> intervals;
    solidIntervalsInto(map, x_mm, y_mm, &intervals);
    for (SolidInterval const& interval : intervals) {
        if (!interval.upper.has_value()) continue;
        if (std::abs(interval.upper->height_mm.numerical_value_in(mm) - top_mm) <=
            k_ground_epsilon_mm) {
            return true;
        }
    }
    return false;
}

// True iff `bottom_mm` is the underside of the solid at (x_mm, y_mm) -- an interval lower bound
// there, i.e. open below rather than resting on more rock.
bool bottomIsExposedAt(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm,
                       double bottom_mm) {
    thread_local std::vector<SolidInterval> intervals;
    solidIntervalsInto(map, x_mm, y_mm, &intervals);
    for (SolidInterval const& interval : intervals) {
        if (!interval.lower.has_value()) continue;
        if (std::abs(interval.lower->height_mm.numerical_value_in(mm) - bottom_mm) <=
            k_ground_epsilon_mm) {
            return true;
        }
    }
    return false;
}

}  // namespace

std::vector<BoundaryPush> boundaryPushOuts(GameMap const& map, FootprintCylinder const& cylinder) {
    double const radius_mm = cylinder.radius_mm.numerical_value_in(mm);
    double const feet_mm = cylinder.z_bottom_mm.numerical_value_in(mm);
    // Twice the touch slack, so that the exact test below keeps deciding at the edge.
    MilliMeterF64 const reach = (radius_mm + 2.0 * k_boundary_touch_mm) * mm;
    std::vector<BoundaryPush> pushes;
    for (BoundaryContact const& contact : nearestBoundariesWithin(map, cylinder, reach)) {
        double const depth_mm = contact.signed_distance_mm.numerical_value_in(mm);
        if (depth_mm >= radius_mm) continue;  // embedded: the bearing face lifts it out
        double const penetration_mm = depth_mm + radius_mm;
        if (penetration_mm < -k_boundary_touch_mm) continue;
        // Least penetration, applied to a solid region's own volume: a body
        // dipped into its EXPOSED top is landing on it, and lifting it onto that
        // top is the shorter move -- the interval clamp makes it, so ejecting
        // sideways here would be the larger resolution AND would deny the top as
        // a standable surface. A buried top is never a landing, so it keeps
        // resolving laterally. Exposed is read at the boundary point and at the
        // body's own axis: a boundary shared with abutting rock is buried at the
        // point even where the top under the body is open, and ejecting sideways
        // through that boundary would bury the body in the abutting rock.
        bool const solid = map.regions[contact.face.index].sign == RegionSign::k_solid;
        double const top_mm = contact.z_top_mm.numerical_value_in(mm);
        double const lift_mm = top_mm - feet_mm;
        if (solid && lift_mm >= 0.0 && lift_mm < penetration_mm &&
            (topIsExposedAt(map, contact.point_x_mm, contact.point_y_mm, top_mm) ||
             topIsExposedAt(map, cylinder.x_mm, cylinder.y_mm, top_mm))) {
            continue;
        }
        // The same rule from below: a head poked into a solid region's EXPOSED
        // underside is bumping it, and the ceiling clamp lowering it is the
        // shorter move.
        double const bottom_mm = contact.z_bottom_mm.numerical_value_in(mm);
        double const drop_mm = cylinder.z_top_mm.numerical_value_in(mm) - bottom_mm;
        if (solid && drop_mm >= 0.0 && drop_mm < penetration_mm &&
            (bottomIsExposedAt(map, contact.point_x_mm, contact.point_y_mm, bottom_mm) ||
             bottomIsExposedAt(map, cylinder.x_mm, cylinder.y_mm, bottom_mm))) {
            continue;
        }
        pushes.push_back(BoundaryPush{Vec3<double>{contact.normal_x, contact.normal_y, 0.0},
                                      std::max(0.0, penetration_mm) * mm});
    }
    return pushes;
}

bool faceSupportsBody(Vec3<double> const& outward_normal, double gap_mm) {
    return outward_normal.z >= k_walk_support_cos && gap_mm <= k_ground_epsilon_mm;
}

FaceSupport classifyFaceSupport(GameMap const& map, Vec3<Length> const& feet,
                                Capsule const& volume) {
    return classifyFaceSupport(feet, volume, SolidSet{map});
}

FaceSupport classifyFaceSupport(Vec3<Length> const& feet, Capsule const& volume, SolidSet solids) {
    if (solids.empty()) return FaceSupport{};
    Vec3<Length> bottom{};
    Vec3<Length> top{};
    capsuleAxisEndpoints(feet + Vec3<Length>{0.0 * mm, 0.0 * mm, volume.heightMm() * 0.5}, volume,
                         bottom, top);
    StructureSupport const structure =
        classifyStructureSupport(solids, bottom, top, volume.radiusMm());
    return FaceSupport{structure.supported, structure.normal, structure.height_mm};
}

bool mapHasRegionBoundaries(GameMap const& map) { return !map.regions.empty(); }

}  // namespace unbound
