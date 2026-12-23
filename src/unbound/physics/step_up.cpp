/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/step_up.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/touched_solids.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "unbound/kinematics/step_dip.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

static_assert(k_step_dip_cap_mm == k_step_height_mm, "the presentation dip cap is one full step");

namespace {

/// \brief Least horizontal share of a contact normal for the contact to have a horizontal
///   direction at all.
constexpr double k_least_horizontal_share = 1e-6;
/// \brief Bisection steps that find the top of a solid above a ledge contact.
constexpr int k_top_bisection_steps = 60;
/// \brief Bisection steps of the lift and wall-separation searches.
constexpr int k_clearance_bisection_steps = 30;

/// \brief `point` as plain millimetres.
Vec3<double> toMm(Vec3<Length> const& point) {
    return {point.x.numerical_value_in(mm), point.y.numerical_value_in(mm),
            point.z.numerical_value_in(mm)};
}

/// \brief The unit horizontal part of `normal`.
/// \pre hypot(normal.x, normal.y) >= k_least_horizontal_share.
Vec3<double> horizontalUnit(Vec3<double> const& normal) {
    double const share = std::hypot(normal.x, normal.y);
    return {normal.x / share, normal.y / share, 0.0};
}

/// \brief `feet` moved up by `lift`.
Vec3<Length> raised(Vec3<Length> const& feet, Length lift) {
    return {feet.x, feet.y, feet.z + lift};
}

}  // namespace

LedgeContact classifyLedgeContact(StructurePrimitive const& solid, SurfaceContact const& contact,
                                  Vec3<Length> const& feet, Length radius, Length height) {
    Vec3<double> const& n = contact.normal;
    double const feet_z_mm = feet.z.numerical_value_in(mm);
    double const point_z_mm = contact.point.z.numerical_value_in(mm);
    if (point_z_mm >= feet_z_mm + radius.numerical_value_in(mm)) return LedgeContact::k_face;
    if (std::hypot(n.x, n.y) < k_least_horizontal_share) return LedgeContact::k_face;

    Vec3<double> const inward = -horizontalUnit(n);
    Vec3<double> const probe = toMm(contact.point) + inward * k_ledge_probe_inset_mm;
    if (!structureContainsPoint(solid, probe)) return LedgeContact::k_face;
    double const head_z_mm = feet_z_mm + height.numerical_value_in(mm);
    if (structureContainsPoint(solid, Vec3<double>{probe.x, probe.y, head_z_mm})) {
        return LedgeContact::k_wall;
    }

    double inside_z_mm = point_z_mm;
    double outside_z_mm = head_z_mm;
    for (int step = 0; step < k_top_bisection_steps; ++step) {
        double const mid_z_mm = 0.5 * (inside_z_mm + outside_z_mm);
        if (structureContainsPoint(solid, Vec3<double>{probe.x, probe.y, mid_z_mm})) {
            inside_z_mm = mid_z_mm;
        } else {
            outside_z_mm = mid_z_mm;
        }
    }
    double const top_z_mm = inside_z_mm;

    NearestSurface const top = nearestStructureSurface(
        std::span<StructurePrimitive const>{&solid, 1},
        Vec3<Length>{probe.x * mm, probe.y * mm, (top_z_mm + k_ledge_probe_inset_mm) * mm},
        10.0 * k_ledge_probe_inset_mm * mm);
    if (!top.found) return LedgeContact::k_face;
    Vec3<double> const normal_gap = top.normal - n;
    if (std::sqrt(dot(normal_gap, normal_gap)) < k_ledge_normal_gap) return LedgeContact::k_face;
    if (top.normal.z < k_walk_support_cos) return LedgeContact::k_face;
    return top_z_mm <= feet_z_mm + k_step_height_mm ? LedgeContact::k_step : LedgeContact::k_wall;
}

LedgeContact classifyLedgeContact(StructurePrimitive const& solid, SurfaceContact const& contact,
                                  Vec3<Length> const& feet, Capsule const& volume) {
    return classifyLedgeContact(solid, contact, feet, volume.radiusMm(), volume.heightMm());
}

Vec3<double> ledgeAwareNormal(StructurePrimitive const& solid, SurfaceContact const& contact,
                              Vec3<Length> const& feet, Length radius, Length height) {
    switch (classifyLedgeContact(solid, contact, feet, radius, height)) {
        case LedgeContact::k_step:
            return {0.0, 0.0, 1.0};
        case LedgeContact::k_wall:
            return horizontalUnit(contact.normal);
        case LedgeContact::k_face:
            break;
    }
    return contact.normal;
}

bool capsuleClearOf(SolidSet solids, Vec3<Length> const& feet, Capsule const& volume) {
    if (solids.empty()) return true;
    Vec3<Length> bottom{};
    Vec3<Length> top{};
    capsuleAxisEndpoints(feet + Vec3<Length>{0.0 * mm, 0.0 * mm, volume.heightMm() * 0.5}, volume,
                         bottom, top);
    return queryStructureContacts(solids, bottom, top, volume.radiusMm()).empty();
}

std::optional<Length> stepLift(SolidSet solids, Vec3<Length> const& feet, Capsule const& volume,
                               Length max_lift) {
    if (capsuleClearOf(solids, feet, volume)) return Length{};
    if (!capsuleClearOf(solids, raised(feet, max_lift), volume)) return std::nullopt;
    Length blocked{};
    Length clear = max_lift;
    for (int step = 0; step < k_clearance_bisection_steps; ++step) {
        Length const mid = 0.5 * (blocked + clear);
        if (capsuleClearOf(solids, raised(feet, mid), volume)) {
            clear = mid;
        } else {
            blocked = mid;
        }
    }
    return clear;
}

MovingBody uprightBody(Vec3<Length> const& feet, Capsule const& volume,
                       Vec3<Length> const& motion) {
    return {.bottom_mm = toMm(raised(feet, volume.radiusMm())),
            .motion_mm = toMm(motion),
            .radius_mm = volume.radiusMm().numerical_value_in(mm),
            .axis_mm = volume.segmentLengthMm().numerical_value_in(mm)};
}

std::optional<Length> steppedSweepLift(SolidSet solids, Vec3<Length> const& start_feet,
                                       Vec3<Length> const& end_feet, Capsule const& volume) {
    MovingBody const body =
        uprightBody(raised(start_feet, k_step_height_mm * mm), volume, end_feet - start_feet);
    TouchedSolids const touched = touchedSolids(solids, body, std::nullopt);
    Vec3<double> const lost_mm = body.motion_mm - touched.motion_mm;
    if (dot(lost_mm, lost_mm) > 0.0 || sweepPastTouched(solids, body, touched, 0.0).hit) {
        return std::nullopt;
    }
    Length const dip = std::max(Length{start_feet.z - end_feet.z}, Length{});
    return stepLift(solids, end_feet, volume, k_step_height_mm * mm + dip);
}

Length wallSeparation(StructurePrimitive const& solid, Vec3<Length> const& feet,
                      Capsule const& volume, Vec3<double> const& direction) {
    std::span<StructurePrimitive const> const single{&solid, 1};
    if (capsuleClearOf(single, feet, volume)) return Length{};
    Length const max_shift = 2.0 * Length{volume.radiusMm()};
    if (!capsuleClearOf(single, feet + direction * max_shift, volume)) return max_shift;
    Length blocked{};
    Length clear = max_shift;
    for (int step = 0; step < k_clearance_bisection_steps; ++step) {
        Length const mid = 0.5 * (blocked + clear);
        if (capsuleClearOf(single, feet + direction * mid, volume)) {
            clear = mid;
        } else {
            blocked = mid;
        }
    }
    return clear;
}

}  // namespace unbound
