/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/touched_solids.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <span>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/surface_contact.hpp"
#include "unbound/common/units.hpp"

namespace unbound {

namespace {

/// \brief How far behind the start, along the motion, the touched solids are judged, in mm: on the
///   surface itself an overlap normal is a stand-in.
constexpr double k_touch_judge_back_mm = 0.01;

/// \brief How near a solid must still be to a body already lifted off another face to count as
///   touched, in mm. Less than k_sweep_clearance_mm, so a flush neighbour is out of reach.
constexpr double k_lifted_touch_mm = 0.25;

/// \brief How steeply a body may leave a touched face and still run along it: the part of its
///   motion along the face's normal, over the motion's length.
constexpr double k_along_face_slope = 0.01;

/// \brief Where a solid is judged whose surface the centre lies on, from the centre, in mm: off the
///   surface its overlap normal is the face's own, unless the offset lies in the face's plane.
constexpr Vec3<double> k_off_surface_mm{0.5, 0.4, 0.3};

/// \brief A plain-millimetre vector as lengths.
Vec3<Length> asLengths(Vec3<double> const& v_mm) { return v_mm * (1.0 * mm); }

/// \brief The solids of `solids` a sphere of radius `radius` centred at `centre` overlaps.
std::vector<SurfaceContact> contactsAt(SolidSet const& solids, Vec3<Length> const& centre,
                                       Length radius) {
    return queryStructureContacts(solids, centre, centre, radius);
}

/// \brief The longest part of `motion` that leads into none of `slides`: itself, else without its
///   part along one face, else along the crease of two, else zero.
Vec3<double> slideAlong(Vec3<double> const& motion, std::span<SolidSlide const> slides) {
    auto const leads_into_none = [&](Vec3<double> const& part) {
        return std::ranges::none_of(slides, [&](SolidSlide const& slide) {
            return dot(part, slide.normal) < -k_touch_noise_mm;
        });
    };
    if (leads_into_none(motion)) return motion;
    Vec3<double> longest{};
    auto const consider = [&](Vec3<double> const& part) {
        if (dot(part, part) > dot(longest, longest) && leads_into_none(part)) longest = part;
    };
    for (SolidSlide const& slide : slides) {
        consider(motion - slide.normal * std::min(0.0, dot(motion, slide.normal)));
    }
    if (dot(longest, longest) > 0.0) return longest;
    for (std::size_t i = 0; i < slides.size(); ++i) {
        for (std::size_t j = i + 1; j < slides.size(); ++j) {
            Vec3<double> const crease = cross(slides[i].normal, slides[j].normal);
            double const length_sq = dot(crease, crease);
            if (length_sq > 1e-12) consider(crease * (dot(motion, crease) / length_sq));
        }
    }
    return longest;
}

}  // namespace

// ISSUE 26-12-22-41 Odd first ticks of a round that touches a solid
TouchedSolids touchedSolids(SolidSet const& solids, MovingBody const& body,
                            std::optional<double> ground_gap_mm) {
    TouchedSolids touched;
    Vec3<double> const& motion = body.motion_mm;
    double const length_mm = std::sqrt(dot(motion, motion));
    Vec3<Length> const start = asLengths(body.bottom_mm);
    Vec3<Length> const judged =
        length_mm > 0.0 ? start + asLengths(motion) * (-k_touch_judge_back_mm / length_mm) : start;
    Length const radius = body.radius_mm * mm;
    Length const reach = radius + k_ground_epsilon_mm * mm;
    auto const lift_off = [&](Vec3<double> const& normal, double clearance_mm) {
        double const missing_mm = std::max(0.0, k_sweep_clearance_mm - clearance_mm);
        touched.lift_mm = touched.lift_mm + normal * missing_mm;
    };
    if (ground_gap_mm.has_value()) lift_off(Vec3<double>{0.0, 0.0, 1.0}, *ground_gap_mm);

    bool lifted = ground_gap_mm.has_value();
    std::vector<SurfaceContact> opposed;
    for (SurfaceContact const& c : contactsAt(solids, judged, reach)) {
        bool const centre_on_surface =
            std::abs((reach - c.penetration).numerical_value_in(mm)) < k_touch_noise_mm;
        double const along_normal = dot(motion, c.normal);
        if (!centre_on_surface && along_normal < 0.0) {
            opposed.push_back(c);
            continue;
        }
        touched.indices.push_back(c.solid_index);
        if (centre_on_surface) {
            for (SurfaceContact const& beside : contactsAt(
                     solids.single(c.solid_index), judged + asLengths(k_off_surface_mm), reach)) {
                lift_off(beside.normal, dot(touched.lift_mm, beside.normal));
            }
        } else {
            double const clearance_mm = (reach - c.penetration - radius).numerical_value_in(mm);
            lift_off(c.normal, clearance_mm + dot(touched.lift_mm, c.normal));
        }
        lifted = lifted || centre_on_surface || along_normal <= k_along_face_slope * length_mm;
    }
    std::ranges::stable_sort(opposed, std::ranges::greater{},
                             [&](SurfaceContact const& c) { return dot(motion, c.normal); });

    for (SurfaceContact const& candidate : opposed) {
        Length const near = lifted ? Length{radius + k_lifted_touch_mm * mm} : reach;
        std::vector<SurfaceContact> const again = contactsAt(
            solids.single(candidate.solid_index), judged + asLengths(touched.lift_mm), near);
        if (again.empty()) continue;
        lifted = true;
        touched.indices.push_back(candidate.solid_index);
        Vec3<double> const& normal = again.front().normal;
        if (dot(motion, normal) >= 0.0) continue;
        touched.slides.push_back({candidate.solid_index, normal});
        lift_off(normal, (near - again.front().penetration - radius).numerical_value_in(mm));
    }
    touched.motion_mm = slideAlong(motion, touched.slides);
    return touched;
}

SweepEnd sweepPastTouched(SolidSet const& solids, MovingBody const& body,
                          TouchedSolids const& touched, double rise_mm) {
    MovingBody lifted = body;
    lifted.bottom_mm = body.bottom_mm + touched.lift_mm;
    lifted.motion_mm.z += rise_mm;
    SweepEnd end{.hit = firstSolidHit(solids, lifted, touched.indices)};
    end.bottom_mm = body.bottom_mm + body.motion_mm * (end.hit ? end.hit->hit.t : 1.0);
    return end;
}

}  // namespace unbound
