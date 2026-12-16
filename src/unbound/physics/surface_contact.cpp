/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/surface_contact.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/step_up.hpp"
#include "src/unbound/physics/volume_contact.hpp"

namespace unbound {

namespace {

/// \brief The query box of a body sphere: `centre` +- (`reach` + k_solid_query_pad_mm) on each
///   axis, in mm.
StructureBox bodyQueryBox(Vec3<Length> const& centre, Length reach) {
    double const half = reach.numerical_value_in(mm) + k_solid_query_pad_mm;
    Vec3<double> const c{centre.x.numerical_value_in(mm), centre.y.numerical_value_in(mm),
                         centre.z.numerical_value_in(mm)};
    return StructureBox{Vec3<double>{c.x - half, c.y - half, c.z - half},
                        Vec3<double>{c.x + half, c.y + half, c.z + half}};
}

/// \brief The contact of the capsule (`bottom`, `top`, `radius`) with solid `s`, whose bounding
///   sphere is `bound`, when the body sphere (`body_center`, `body_reach`) meets `bound` and the
///   capsule overlaps `s`; nullopt otherwise. The one per-solid test queryStructureContacts and
///   sweptStructureContacts share.
std::optional<SurfaceContact> bodyContact(StructurePrimitive const& s, BoundingSphere const& bound,
                                          Vec3<Length> const& bottom, Vec3<Length> const& top,
                                          Length radius, Vec3<Length> const& body_center,
                                          Length body_reach) {
    Length const sum = bound.radius + body_reach;
    if (dot(bound.center - body_center, bound.center - body_center) > sum * sum) {
        return std::nullopt;
    }
    SurfaceContact contact;
    if (!capsuleStructureOverlap(bottom, top, radius, s, &contact.normal, &contact.penetration,
                                 &contact.point)) {
        return std::nullopt;
    }
    return contact;
}

/// \brief A solid a sweep keeps testing: its index and its bounding sphere.
struct SweepCandidate {
    std::size_t index;
    BoundingSphere bound;
};

}  // namespace

StructureSupport classifyStructureSupport(SolidSet solids, Vec3<Length> const& capsule_bottom,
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
    forEachSolidCandidate(solids, bodyQueryBox(body_center, body_reach), [&](std::size_t i) {
        StructurePrimitive const& s = solids[i];
        BoundingSphere const bound = boundingSphere(s);
        Length const sum = bound.radius + body_reach;
        if (dot(bound.center - body_center, bound.center - body_center) > sum * sum) return;
        SurfaceContact contact;
        if (!capsuleStructureOverlap(capsule_bottom, capsule_top, probe_radius, s, &contact.normal,
                                     &contact.penetration, &contact.point)) {
            return;
        }
        Vec3<double> const normal = ledgeAwareNormal(s, contact, feet, radius, height);
        double const inflated_pen_mm = contact.penetration.numerical_value_in(mm);
        double const gap_mm = k_ground_epsilon_mm - inflated_pen_mm;
        if (!faceSupportsBody(normal, gap_mm)) return;
        if (inflated_pen_mm > best_penetration_mm) {
            best_penetration_mm = inflated_pen_mm;
            support.supported = true;
            support.normal = normal;
            support.height_mm = contact.point.z.numerical_value_in(mm);
        }
    });
    return support;
}

std::vector<SurfaceContact> queryStructureContacts(SolidSet solids,
                                                   Vec3<Length> const& capsule_bottom,
                                                   Vec3<Length> const& capsule_top, Length radius) {
    std::vector<SurfaceContact> contacts;
    if (solids.empty()) return contacts;

    // The body's own bounding sphere for the broad phase.
    Vec3<Length> const body_center = (capsule_bottom + capsule_top) * 0.5;
    Length const body_reach = magnitude(capsule_top - capsule_bottom) * 0.5 + radius;

    forEachSolidCandidate(solids, bodyQueryBox(body_center, body_reach), [&](std::size_t i) {
        StructurePrimitive const& s = solids[i];
        std::optional<SurfaceContact> contact = bodyContact(
            s, boundingSphere(s), capsule_bottom, capsule_top, radius, body_center, body_reach);
        if (contact.has_value()) {
            contact->solid_index = i;
            contacts.push_back(*contact);
        }
    });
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

std::vector<SurfaceContact> sweptStructureContacts(
    SolidSet solids, Vec3<Length> const& bottom_start, Vec3<Length> const& top_start,
    Vec3<Length> const& bottom_end, Vec3<Length> const& top_end, Length radius, double* hit_t,
    std::span<std::size_t const> skipped) {
    if (solids.empty()) return {};

    // One broad phase for the whole sweep. Each sample's body sphere has its centre on the segment
    // from centre_start to centre_end and a reach of at most `sweep_reach` (the axis length
    // interpolates linearly, so it never exceeds the longer end). The hull of the endpoint query
    // boxes grown by that reach (plus k_sweep_slack_mm for the rounding of the interpolation)
    // therefore contains every sample's query box, and a solid kept below is a superset of what
    // any sample's queryStructureContacts would test. Samples then test the kept solids, in the
    // same ascending order and with the same per-solid test, so the result is identical.
    constexpr double k_sweep_slack_mm = 1.0;
    Vec3<Length> const centre_start = (bottom_start + top_start) * 0.5;
    Vec3<Length> const centre_end = (bottom_end + top_end) * 0.5;
    Length const sweep_reach =
        std::max(magnitude(top_start - bottom_start), magnitude(top_end - bottom_end)) * 0.5 +
        radius;
    double const half_mm =
        sweep_reach.numerical_value_in(mm) + k_solid_query_pad_mm + k_sweep_slack_mm;
    Vec3<double> const c0{centre_start.x.numerical_value_in(mm),
                          centre_start.y.numerical_value_in(mm),
                          centre_start.z.numerical_value_in(mm)};
    Vec3<double> const c1{centre_end.x.numerical_value_in(mm), centre_end.y.numerical_value_in(mm),
                          centre_end.z.numerical_value_in(mm)};
    StructureBox const hull{
        Vec3<double>{std::min(c0.x, c1.x) - half_mm, std::min(c0.y, c1.y) - half_mm,
                     std::min(c0.z, c1.z) - half_mm},
        Vec3<double>{std::max(c0.x, c1.x) + half_mm, std::max(c0.y, c1.y) + half_mm,
                     std::max(c0.z, c1.z) + half_mm}};

    // Keep a solid only when its bounding sphere comes within reach of the swept centre segment:
    // a sample's sphere test can pass only then. The reused per-thread buffer is safe: nothing
    // below re-enters this function.
    thread_local std::vector<SweepCandidate> kept;
    kept.clear();
    Vec3<double> const seg = c1 - c0;
    double const seg_len_sq = dot(seg, seg);
    forEachSolidCandidate(solids, hull, [&](std::size_t i) {
        if (std::ranges::find(skipped, i) != skipped.end()) return;
        BoundingSphere const bound = boundingSphere(solids[i]);
        Vec3<double> const p{bound.center.x.numerical_value_in(mm),
                             bound.center.y.numerical_value_in(mm),
                             bound.center.z.numerical_value_in(mm)};
        double const u =
            seg_len_sq > 0.0 ? std::clamp(dot(p - c0, seg) / seg_len_sq, 0.0, 1.0) : 0.0;
        Vec3<double> const off = p - (c0 + seg * u);
        double const keep_mm = bound.radius.numerical_value_in(mm) + half_mm;
        if (dot(off, off) > keep_mm * keep_mm) return;
        kept.push_back(SweepCandidate{i, bound});
    });
    if (kept.empty()) return {};

    Vec3<Length> const displacement = bottom_end - bottom_start;
    int const substeps = chooseSweepSubstepCount(magnitude(displacement), radius);
    std::vector<SurfaceContact> contacts;
    for (int step = 0; step <= substeps; ++step) {
        double const t = substeps > 0 ? static_cast<double>(step) / substeps : 0.0;
        Vec3<Length> const bottom = bottom_start + (bottom_end - bottom_start) * t;
        Vec3<Length> const top = top_start + (top_end - top_start) * t;
        Vec3<Length> const body_center = (bottom + top) * 0.5;
        Length const body_reach = magnitude(top - bottom) * 0.5 + radius;
        for (SweepCandidate const& candidate : kept) {
            std::optional<SurfaceContact> contact =
                bodyContact(solids[candidate.index], candidate.bound, bottom, top, radius,
                            body_center, body_reach);
            if (contact.has_value()) {
                contact->solid_index = candidate.index;
                contacts.push_back(*contact);
            }
        }
        if (!contacts.empty()) {
            *hit_t = t;
            return contacts;
        }
    }
    return {};
}

}  // namespace unbound
