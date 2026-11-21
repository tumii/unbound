#include "src/unbound/physics/surface_contact.hpp"

#include <algorithm>
#include <cmath>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/step_up.hpp"
#include "src/unbound/physics/volume_contact.hpp"

namespace unbound {

BoundingSphere boundingSphere(StructurePrimitive const& s) {
    Vec3<Length> const center{s.center_x_mm * mm, s.center_y_mm * mm, s.center_z_mm * mm};
    double reach = 0.0;
    switch (s.kind) {
        case StructureKind::k_box: {
            double const reach_x =
                s.half_x_mm + std::max({0.0, -s.top_inset_neg_x_mm, -s.top_inset_pos_x_mm});
            double const reach_y =
                s.half_y_mm + std::max({0.0, -s.top_inset_neg_y_mm, -s.top_inset_pos_y_mm});
            reach = std::sqrt(reach_x * reach_x + reach_y * reach_y + s.half_z_mm * s.half_z_mm);
            break;
        }
        case StructureKind::k_wedge:
            reach = std::sqrt(s.half_x_mm * s.half_x_mm + s.half_y_mm * s.half_y_mm +
                              s.half_z_mm * s.half_z_mm);
            break;
        case StructureKind::k_arc: {
            // Every arc point is within the outer shell radius of the axis, the
            // axis within half its length of the center (and, sloped, within
            // |slope| * length / 2 of the centre's height). The wall extends the
            // thickness outward past radius_mm for a concave ride.
            double const r_out =
                s.radius_mm + std::max(0.0, s.thickness_mm) + std::abs(s.slope) * s.length_mm * 0.5;
            reach = std::sqrt(r_out * r_out + 0.25 * s.length_mm * s.length_mm);
            break;
        }
        case StructureKind::k_frustum: {
            double const r_max = std::max(s.radius_mm, s.top_radius_mm);
            reach = std::sqrt(r_max * r_max + s.half_z_mm * s.half_z_mm);
            break;
        }
        case StructureKind::k_sphere:
            reach = s.radius_mm;
            break;
        case StructureKind::k_bend: {
            double const r_out = s.radius_mm + std::max(0.0, s.thickness_mm);
            double const r_plan = s.bend_radius_mm + r_out;
            reach = std::sqrt(r_plan * r_plan + r_out * r_out);
            break;
        }
    }
    return {center, reach * mm};
}

StructureSupport classifyStructureSupport(std::span<StructurePrimitive const> solids,
                                          Vec3<Length> const& capsule_bottom,
                                          Vec3<Length> const& capsule_top, Length radius) {
    StructureSupport support;
    if (solids.empty()) return support;

    Length const probe_radius = radius + k_ground_epsilon_mm * mm;
    Vec3<Length> const feet{capsule_bottom.x, capsule_bottom.y, capsule_bottom.z - radius};
    Length const height = capsule_top.z + radius - feet.z;
    double best_penetration_mm = -1.0;
    // The body's bounding sphere at the inflated probe radius, the same reject
    // queryStructureContacts uses: an overlap with the probe capsule implies the spheres meet.
    Vec3<Length> const body_center = (capsule_bottom + capsule_top) * 0.5;
    Length const body_reach = magnitude(capsule_top - capsule_bottom) * 0.5 + probe_radius;
    for (StructurePrimitive const& s : solids) {
        BoundingSphere const bound = boundingSphere(s);
        Length const sum = bound.radius + body_reach;
        if (dot(bound.center - body_center, bound.center - body_center) > sum * sum) continue;
        SurfaceContact contact;
        if (!capsuleStructureOverlap(capsule_bottom, capsule_top, probe_radius, s, &contact.normal,
                                     &contact.penetration, &contact.point)) {
            continue;
        }
        Vec3<double> const normal = ledgeAwareNormal(s, contact, feet, radius, height);
        double const inflated_pen_mm = contact.penetration.numerical_value_in(mm);
        double const gap_mm = k_ground_epsilon_mm - inflated_pen_mm;
        if (!faceSupportsBody(normal, gap_mm)) continue;
        if (inflated_pen_mm > best_penetration_mm) {
            best_penetration_mm = inflated_pen_mm;
            support.supported = true;
            support.normal = normal;
            support.height_mm = contact.point.z.numerical_value_in(mm);
        }
    }
    return support;
}

std::vector<SurfaceContact> queryStructureContacts(std::span<StructurePrimitive const> solids,
                                                   Vec3<Length> const& capsule_bottom,
                                                   Vec3<Length> const& capsule_top, Length radius) {
    std::vector<SurfaceContact> contacts;
    if (solids.empty()) return contacts;

    // The body's own bounding sphere for the broad phase.
    Vec3<Length> const body_center = (capsule_bottom + capsule_top) * 0.5;
    Length const body_reach = magnitude(capsule_top - capsule_bottom) * 0.5 + radius;

    for (std::size_t i = 0; i < solids.size(); ++i) {
        StructurePrimitive const& s = solids[i];
        BoundingSphere const bound = boundingSphere(s);
        Length const sum = bound.radius + body_reach;
        if (dot(bound.center - body_center, bound.center - body_center) > sum * sum) continue;

        SurfaceContact contact;
        if (capsuleStructureOverlap(capsule_bottom, capsule_top, radius, s, &contact.normal,
                                    &contact.penetration, &contact.point)) {
            contact.solid_index = i;
            contacts.push_back(contact);
        }
    }
    return contacts;
}

NearestSurface nearestStructureSurface(std::span<StructurePrimitive const> solids,
                                       Vec3<Length> const& query_point, Length max_distance) {
    NearestSurface out;
    if (solids.empty()) return out;

    // A degenerate (bottom == top) capsule -- a sphere -- of `max_distance`
    // radius reuses the exact closest-point/outward-normal machinery the
    // per-primitive overlap tests already compute for their exterior branch:
    // the returned contact point is the nearest surface point regardless of
    // any real overlap. The distance is taken from that point, not the inflated
    // penetration, so it is correct whether the query point is outside or in.
    double best_mm = max_distance.numerical_value_in(mm);
    for (StructurePrimitive const& s : solids) {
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

std::vector<SurfaceContact> sweptStructureContacts(std::span<StructurePrimitive const> solids,
                                                   Vec3<Length> const& bottom_start,
                                                   Vec3<Length> const& top_start,
                                                   Vec3<Length> const& bottom_end,
                                                   Vec3<Length> const& top_end, Length radius,
                                                   double* hit_t) {
    if (solids.empty()) return {};

    Vec3<Length> const displacement = bottom_end - bottom_start;
    int const substeps = chooseSweepSubstepCount(magnitude(displacement), radius);
    for (int i = 0; i <= substeps; ++i) {
        double const t = substeps > 0 ? static_cast<double>(i) / substeps : 0.0;
        Vec3<Length> const bottom = bottom_start + (bottom_end - bottom_start) * t;
        Vec3<Length> const top = top_start + (top_end - top_start) * t;
        std::vector<SurfaceContact> contacts = queryStructureContacts(solids, bottom, top, radius);
        if (!contacts.empty()) {
            *hit_t = t;
            return contacts;
        }
    }
    return {};
}

}  // namespace unbound
