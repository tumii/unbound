#include "src/fpsz/physics/surface_contact.hpp"

#include <algorithm>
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
        case StructureKind::k_arc: {
            // Every arc point is within the outer shell radius of the axis, the
            // axis within half its length of the center. The wall extends the
            // thickness outward past radius_mm for a concave ride.
            double const r_out = s.radius_mm + std::max(0.0, s.thickness_mm);
            reach = std::sqrt(r_out * r_out + 0.25 * s.length_mm * s.length_mm);
            break;
        }
    }
    return {center, reach * mm};
}

}  // namespace

StructureSupport classifyStructureSupport(std::vector<StructurePrimitive> const& structures,
                                          Vec3<Length> const& capsule_bottom,
                                          Vec3<Length> const& capsule_top, Length radius,
                                          bool ski_held, bool was_attached) {
    StructureSupport support;
    if (structures.empty()) return support;

    // Widen the capsule by the detach band so faces just off the surface still
    // register: a returned contact's inflated penetration maps back to the true
    // capsule-to-face gap (gap = detach - inflated_penetration).
    Length const probe_radius = radius + k_support_detach_mm * mm;

    double best_penetration_mm = -1.0;  // deepest support wins
    for (StructurePrimitive const& s : structures) {
        Vec3<double> normal{};
        Length penetration{};
        Vec3<Length> point{};
        if (!capsuleStructureOverlap(capsule_bottom, capsule_top, probe_radius, s, &normal,
                                     &penetration, &point)) {
            continue;
        }

        double const inflated_pen_mm = penetration.numerical_value_in(mm);
        double const gap_mm = k_support_detach_mm - inflated_pen_mm;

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
        bool const ski_dist_ok = was_attached || gap_mm <= k_support_attach_mm;
        // Angle gate: a fresh grip refuses anything past vertical. A continued
        // ride has no angle cap -- step()'s adhesion budget decides whether the
        // attachment can still hold the body there.
        bool const angle_ok = was_attached || normal.z >= -k_attach_overhang_slack;
        bool const ski_support = ski_held && ski_dist_ok && angle_ok;
        if (!walk_support && !ski_support) continue;

        if (inflated_pen_mm > best_penetration_mm) {
            best_penetration_mm = inflated_pen_mm;
            support.supported = true;
            support.normal = normal;
            support.height_mm = point.z.numerical_value_in(mm);
            support.gap_mm = std::max(0.0, gap_mm);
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

bool isWalkableFace(Vec3<double> const& outward_normal) {
    return outward_normal.z >= k_walk_support_cos;
}

bool isFreshGrabbableFace(Vec3<double> const& outward_normal) {
    return outward_normal.z >= -k_attach_overhang_slack;
}

}  // namespace fpsz
