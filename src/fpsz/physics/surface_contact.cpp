#include "src/fpsz/physics/surface_contact.hpp"

#include <cmath>

#include "src/fpsz/physics/collision.hpp"
#include "src/fpsz/physics/constants.hpp"

namespace fpsz {

namespace {

// A structure's world-space bounding sphere (center + radius in mm) for the
// broad-phase reject. Conservative: the true shape is fully contained.
struct BoundingSphere {
    Vec3<Length> center;
    Length radius;
};

BoundingSphere boundingSphere(StructurePrimitive const& s) {
    Vec3<Length> const center{s.center_x_mm * mm, s.center_y_mm * mm, s.center_z_mm * mm};
    double reach = 0.0;
    switch (s.kind) {
        case StructureKind::k_box:
        case StructureKind::k_wedge:
            reach = std::sqrt(s.half_x_mm * s.half_x_mm + s.half_y_mm * s.half_y_mm +
                              s.half_z_mm * s.half_z_mm);
            break;
        case StructureKind::k_arc:
            // Every arc point is within radius of the axis, the axis within
            // half its length of the center.
            reach = std::sqrt(s.radius_mm * s.radius_mm + 0.25 * s.length_mm * s.length_mm);
            break;
    }
    return {center, reach * mm};
}

// Whether the capsule centre sits on the arc's ride side (the concave inner or
// convex outer face `arc_concave` names): only that side is skiable support, the
// back face stays a push-out obstacle. Radial distance from the pipe's local-y
// axis, compared to the shell radius.
bool onArcRideSide(StructurePrimitive const& arc, Vec3<Length> const& capsule_center) {
    double const cos_yaw = std::cos(arc.yaw_rad);
    double const sin_yaw = std::sin(arc.yaw_rad);
    double const dx = capsule_center.x.numerical_value_in(mm) - arc.center_x_mm;
    double const dy = capsule_center.y.numerical_value_in(mm) - arc.center_y_mm;
    double const local_x = cos_yaw * dx + sin_yaw * dy;  // radial component
    double const local_z = capsule_center.z.numerical_value_in(mm) - arc.center_z_mm;
    double const r_axis = std::sqrt(local_x * local_x + local_z * local_z);
    return arc.arc_concave ? (r_axis <= arc.radius_mm) : (r_axis >= arc.radius_mm);
}

// Whether a curved face's centripetal support covers the gravity trying to peel
// an already-attached body off it past vertical: v_perp^2 / r >= (-normal.z) * g,
// with v_perp the tangential speed in the arc's curvature plane (its extrusion
// axis, world (-sin yaw, cos yaw, 0), removed). Only arcs curve; a box/wedge face
// is flat (no radius) and can never hold past vertical, which is correct.
bool centripetalHolds(StructurePrimitive const& arc, Vec3<double> const& normal,
                      Vec3<Speed> const& tangential) {
    if (arc.kind != StructureKind::k_arc || arc.radius_mm <= 0.0) return false;
    double const axis_x = -std::sin(arc.yaw_rad);
    double const axis_y = std::cos(arc.yaw_rad);
    double const tx = tangential.x.numerical_value_in(mm / s);
    double const ty = tangential.y.numerical_value_in(mm / s);
    double const tz = tangential.z.numerical_value_in(mm / s);
    double const along = tx * axis_x + ty * axis_y;  // axis has no z component
    double const px = tx - along * axis_x;
    double const py = ty - along * axis_y;
    double const v_perp_sq = px * px + py * py + tz * tz;  // (mm/s)^2
    double const g = k_gravity.numerical_value_in(mm / (s * s));
    return v_perp_sq / arc.radius_mm >= (-normal.z) * g;
}

}  // namespace

StructureSupport classifyStructureSupport(std::vector<StructurePrimitive> const& structures,
                                          Vec3<Length> const& capsule_bottom,
                                          Vec3<Length> const& capsule_top, Length radius,
                                          Vec3<Speed> const& velocity, bool ski_held,
                                          bool was_attached,
                                          Vec3<double> const& prev_attach_normal) {
    StructureSupport support;
    if (structures.empty()) return support;

    // Widen the capsule by the detach band so faces just off the surface still
    // register: a returned contact's inflated penetration maps back to the true
    // capsule-to-face gap (gap = detach - inflated_penetration).
    Length const probe_radius = radius + k_support_detach_mm * mm;
    Vec3<Length> const body_center = (capsule_bottom + capsule_top) * 0.5;

    double best_penetration_mm = -1.0;  // deepest support wins
    for (StructurePrimitive const& s : structures) {
        Vec3<double> normal{};
        Length penetration{};
        Vec3<Length> point{};
        if (!capsuleStructureOverlap(capsule_bottom, capsule_top, probe_radius, s, &normal,
                                     &penetration, &point)) {
            continue;
        }
        if (s.kind == StructureKind::k_arc && !onArcRideSide(s, body_center)) continue;

        double const inflated_pen_mm = penetration.numerical_value_in(mm);
        double const gap_mm = k_support_detach_mm - inflated_pen_mm;

        Vec3<Speed> const tangential = velocity - normal * dot(velocity, normal);
        Speed const tangential_speed = magnitude(tangential);

        // Walking support (a roof/ramp under +z) grounds only in true contact --
        // the terrain-tight epsilon, so a body doesn't hover with gravity
        // cancelled above the face (that would jitter, the very thing the
        // classification must avoid). Skiing support uses the wider attach/
        // detach mm band instead (fresh attach within attach, held within
        // detach): a curved pipe's discrete surface can sit a few mm off, and
        // here gravity is tangential down the face, so the band never floats
        // the body the way a horizontal roof would. The angle gate is separate
        // (below) -- distance and angle are independent conditions.
        bool const walk_support = normal.z >= k_walk_support_cos && gap_mm <= k_ground_epsilon_mm;
        bool const ski_fast =
            ski_held && tangential_speed >= (was_attached ? k_ski_detach_speed : k_ski_min_speed);
        bool const ski_dist_ok = was_attached || gap_mm <= k_support_attach_mm;
        // Angle gate: a fresh grip refuses anything past vertical; an already-
        // attached body extends past only on a smoothly-continuing curved face
        // with centripetal justification (a right-angle wall->ceiling snap or a
        // flat overhang falls through to ordinary push-out).
        bool angle_ok = normal.z >= -k_attach_overhang_slack;
        if (!angle_ok && was_attached) {
            angle_ok = dot(normal, prev_attach_normal) >= k_attach_continue_cos &&
                       centripetalHolds(s, normal, tangential);
        }
        bool const ski_support = ski_fast && ski_dist_ok && angle_ok;
        if (!walk_support && !ski_support) continue;

        if (inflated_pen_mm > best_penetration_mm) {
            best_penetration_mm = inflated_pen_mm;
            support.supported = true;
            support.normal = normal;
            support.height_mm = point.z.numerical_value_in(mm);
        }
    }
    return support;
}

std::vector<SurfaceContact> queryStructureContacts(
    std::vector<StructurePrimitive> const& structures, Vec3<Length> const& capsule_bottom,
    Vec3<Length> const& capsule_top, Length radius) {
    std::vector<SurfaceContact> contacts;
    if (structures.empty()) return contacts;

    // The body's own bounding sphere for the broad phase.
    Vec3<Length> const body_center = (capsule_bottom + capsule_top) * 0.5;
    Length const body_reach = magnitude(capsule_top - capsule_bottom) * 0.5 + radius;

    for (StructurePrimitive const& s : structures) {
        BoundingSphere const bound = boundingSphere(s);
        Length const sum = bound.radius + body_reach;
        if (dot(bound.center - body_center, bound.center - body_center) > sum * sum) continue;

        SurfaceContact contact;
        if (capsuleStructureOverlap(capsule_bottom, capsule_top, radius, s, &contact.normal,
                                    &contact.penetration, &contact.point)) {
            contacts.push_back(contact);
        }
    }
    return contacts;
}

NearestSurface nearestStructureSurface(std::vector<StructurePrimitive> const& structures,
                                       Vec3<Length> const& query_point, Length max_distance) {
    NearestSurface out;
    if (structures.empty()) return out;

    // A degenerate (bottom == top) capsule -- a sphere -- of `max_distance`
    // radius reuses the exact closest-point/outward-normal machinery the
    // per-primitive overlap tests already compute for their exterior branch:
    // the returned contact point is the nearest surface point regardless of
    // any real overlap. The distance is taken from that point, not the inflated
    // penetration, so it is correct whether the query point is outside or in.
    double best_mm = max_distance.numerical_value_in(mm);
    for (StructurePrimitive const& s : structures) {
        Vec3<double> normal{};
        Length penetration{};
        Vec3<Length> point{};
        if (!capsuleStructureOverlap(query_point, query_point, max_distance, s, &normal,
                                     &penetration, &point)) {
            continue;
        }
        double const d_mm = magnitude(point - query_point).numerical_value_in(mm);
        if (d_mm < best_mm) {
            best_mm = d_mm;
            out.found = true;
            out.point = point;
            out.normal = normal;
            out.distance = d_mm * mm;
        }
    }
    return out;
}

std::vector<SurfaceContact> sweptStructureContacts(
    std::vector<StructurePrimitive> const& structures, Vec3<Length> const& bottom_start,
    Vec3<Length> const& top_start, Vec3<Length> const& bottom_end, Vec3<Length> const& top_end,
    Length radius, double* hit_t) {
    if (structures.empty()) return {};

    Vec3<Length> const displacement = bottom_end - bottom_start;
    int const substeps = chooseSweepSubstepCount(magnitude(displacement), radius);
    for (int i = 0; i <= substeps; ++i) {
        double const t = substeps > 0 ? static_cast<double>(i) / substeps : 0.0;
        Vec3<Length> const bottom = bottom_start + (bottom_end - bottom_start) * t;
        Vec3<Length> const top = top_start + (top_end - top_start) * t;
        std::vector<SurfaceContact> contacts =
            queryStructureContacts(structures, bottom, top, radius);
        if (!contacts.empty()) {
            *hit_t = t;
            return contacts;
        }
    }
    return {};
}

}  // namespace fpsz
