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

/// \brief How much more than an edge edgeAheadMm ahead a contact may oppose the motion and still be
///   judged as the face beyond that edge.
constexpr double k_edge_margin = 1.5;

/// \brief Where a solid is judged whose surface the axis lies on, from the axis, in mm: off the
///   surface its overlap normal is the face's own, unless the offset lies in the face's plane.
constexpr Vec3<double> k_off_surface_mm{0.5, 0.4, 0.3};

/// \brief How many straight legs one sweep has at most: the first, and one after each set-back.
constexpr int k_sweep_legs = 5;

/// \brief A plain-millimetre vector as lengths.
Vec3<Length> asLengths(Vec3<double> const& v_mm) { return v_mm * (1.0 * mm); }

/// \brief The solids of `solids` an upright capsule of radius `radius` overlaps whose axis stands
///   on `bottom` and is `axis` long (0 for a sphere).
std::vector<SurfaceContact> contactsAt(SolidSet const& solids, Vec3<Length> const& bottom,
                                       Length axis, Length radius) {
    return queryStructureContacts(solids, bottom, {bottom.x, bottom.y, bottom.z + axis}, radius);
}

/// \brief A solid's face as a body at some place sees it.
struct SeenFace {
    Vec3<double> normal;
    /// \brief The body's surface from the face's plane, negative behind it.
    double clearance_mm = 0.0;
    Vec3<Length> point{};
};

/// \brief The face `solid` shows to a body of radius `radius` and axis length `axis` that stands
///   `offset_mm` beside `at`, with the clearance the same body has from it at `at`; nullopt when
///   none is within `reach` of the axis beside.
/// \pre `solid` holds one solid.
std::optional<SeenFace> faceSeenFrom(SolidSet const& solid, Vec3<Length> const& at,
                                     Vec3<double> const& offset_mm, Length axis, Length radius,
                                     Length reach) {
    std::vector<SurfaceContact> const contacts =
        contactsAt(solid, at + asLengths(offset_mm), axis, reach);
    if (contacts.empty()) return std::nullopt;
    SurfaceContact const& c = contacts.front();
    return SeenFace{
        c.normal,
        (reach - c.penetration - radius).numerical_value_in(mm) - dot(offset_mm, c.normal),
        c.point};
}

// ISSUE 26-12-22-42 A shockwave part leaving a wall just before a joint meets the next solid's edge
/// \brief How far ahead of the axis of a body of radius `radius_mm` that touches a face an edge in
///   that face can lie and still be within k_ground_epsilon_mm of the body, in mm.
double edgeAheadMm(double radius_mm) { return std::sqrt(2.0 * radius_mm * k_ground_epsilon_mm); }

/// \brief Where `body`, stopped at its bottom_mm by `met`, goes on when it is set back, or nullopt
///   when `met` stops it.
/// \detail The body is moved off each of the `touched` solids in turn, until it is
///   k_sweep_clearance_mm clear of it. Each is judged k_ground_epsilon_mm back along the leg: just
///   beyond a wall's end the nearest face is the end, and off that one the body would be moved on
///   into `met`. Free of `met` there, it met a face those solids hide.
std::optional<Vec3<double>> setBack(SolidSet const& solids, MovingBody const& body,
                                    std::span<std::size_t const> touched,
                                    StructurePrimitive const& met) {
    double const length_mm = std::sqrt(dot(body.motion_mm, body.motion_mm));
    Vec3<double> const back =
        length_mm > 0.0 ? body.motion_mm * (-k_ground_epsilon_mm / length_mm) : Vec3<double>{};
    Length const axis = body.axis_mm * mm;
    Length const radius = body.radius_mm * mm;
    Vec3<double> clear = body.bottom_mm;
    bool moved = false;
    for (std::size_t const i : touched) {
        std::optional<SeenFace> const face =
            faceSeenFrom(solids.single(i), asLengths(clear), back, axis, radius,
                         radius + k_sweep_clearance_mm * mm);
        if (!face.has_value() || face->clearance_mm >= k_sweep_clearance_mm) continue;
        clear = clear + face->normal * (k_sweep_clearance_mm - face->clearance_mm);
        moved = true;
    }
    if (!moved ||
        firstHit(met, {.bottom_mm = clear, .radius_mm = body.radius_mm, .axis_mm = body.axis_mm})) {
        return std::nullopt;
    }
    return clear;
}

/// \brief The face a body leaves `solid` through, with the clearance it has from it at `judged`, or
///   nullopt when its axis lies at most k_sweep_clearance_mm inside `solid` there, or still
///   inside it k_ground_epsilon_mm further along `motion`.
/// \detail A pipe's overlap knows its shell and lips but not its length ends: just inside an end
///   face it answers with the bore's normal, a whole wall's depth away.
/// \param contact the contact of `solid`, a set of one, at `judged` within `reach`.
std::optional<SeenFace> leftThrough(SolidSet const& solid, SurfaceContact const& contact,
                                    Vec3<Length> const& judged, Vec3<double> const& motion,
                                    Length axis, Length radius, Length reach) {
    double const length_mm = std::sqrt(dot(motion, motion));
    double const depth_mm = (contact.penetration - reach).numerical_value_in(mm);
    if (depth_mm <= k_sweep_clearance_mm || length_mm == 0.0) return std::nullopt;
    Vec3<double> const ahead = motion * (k_ground_epsilon_mm / length_mm);
    std::optional<SeenFace> const face =
        faceSeenFrom(solid, judged, ahead, axis, radius, reach + k_sweep_clearance_mm * mm);
    if (!face.has_value()) return std::nullopt;
    double const outside_mm =
        face->clearance_mm + radius.numerical_value_in(mm) + dot(ahead, face->normal);
    return outside_mm > 0.0 ? face : std::nullopt;
}

}  // namespace

Vec3<double> slideAlong(Vec3<double> const& motion_mm, std::span<SolidSlide const> faces) {
    auto const leads_into_none = [&](Vec3<double> const& part) {
        return std::ranges::none_of(faces, [&](SolidSlide const& face) {
            return dot(part, face.normal) < -k_touch_noise_mm;
        });
    };
    if (leads_into_none(motion_mm)) return motion_mm;
    Vec3<double> longest{};
    auto const consider = [&](Vec3<double> const& part) {
        if (dot(part, part) > dot(longest, longest) && leads_into_none(part)) longest = part;
    };
    for (SolidSlide const& face : faces) {
        consider(motion_mm - face.normal * std::min(0.0, dot(motion_mm, face.normal)));
    }
    if (dot(longest, longest) > 0.0) return longest;
    for (std::size_t i = 0; i < faces.size(); ++i) {
        for (std::size_t j = i + 1; j < faces.size(); ++j) {
            Vec3<double> const crease = cross(faces[i].normal, faces[j].normal);
            double const length_sq = dot(crease, crease);
            if (length_sq > 1e-12) consider(crease * (dot(motion_mm, crease) / length_sq));
        }
    }
    return longest;
}

// ISSUE 26-12-22-53 A round sliding along one solid can be led into another it touches
// ISSUE 26-12-22-41 Odd first ticks of a round that touches a solid
TouchedSolids touchedSolids(SolidSet const& solids, MovingBody const& body,
                            std::optional<double> ground_gap_mm) {
    TouchedSolids touched;
    Vec3<double> const& motion = body.motion_mm;
    double const length_mm = std::sqrt(dot(motion, motion));
    Vec3<Length> const start = asLengths(body.bottom_mm);
    Vec3<Length> const judged =
        length_mm > 0.0 ? start + asLengths(motion) * (-k_touch_judge_back_mm / length_mm) : start;
    Length const axis = body.axis_mm * mm;
    Length const radius = body.radius_mm * mm;
    Length const reach = radius + k_ground_epsilon_mm * mm;
    auto const lift_off = [&](Vec3<double> const& normal, double clearance_mm) {
        double const missing_mm = std::max(0.0, k_sweep_clearance_mm - clearance_mm);
        touched.lift_mm = touched.lift_mm + normal * missing_mm;
    };
    if (ground_gap_mm.has_value()) lift_off(Vec3<double>{0.0, 0.0, 1.0}, *ground_gap_mm);

    double const ahead_mm = edgeAheadMm(body.radius_mm);
    bool lifted = ground_gap_mm.has_value();
    std::vector<SurfaceContact> opposed;
    for (SurfaceContact const& c : contactsAt(solids, judged, axis, reach)) {
        if (std::optional<SeenFace> const face =
                leftThrough(solids.single(c.solid_index), c, judged, motion, axis, radius, reach)) {
            touched.indices.push_back(c.solid_index);
            touched.rests.push_back({c.solid_index, face->normal, face->point});
            lift_off(face->normal, face->clearance_mm + dot(touched.lift_mm, face->normal));
            lifted = lifted || dot(motion, face->normal) <= k_along_face_slope * length_mm;
            continue;
        }
        bool const axis_on_surface =
            std::abs((reach - c.penetration).numerical_value_in(mm)) < k_touch_noise_mm;
        double const along_normal = dot(motion, c.normal);
        if (!axis_on_surface && along_normal < 0.0) {
            opposed.push_back(c);
            continue;
        }
        touched.indices.push_back(c.solid_index);
        if (axis_on_surface) {
            for (SurfaceContact const& beside :
                 contactsAt(solids.single(c.solid_index), judged + asLengths(k_off_surface_mm),
                            axis, reach)) {
                lift_off(beside.normal, dot(touched.lift_mm, beside.normal));
            }
        } else {
            touched.rests.push_back({c.solid_index, c.normal, c.point});
            double const clearance_mm = (reach - c.penetration - radius).numerical_value_in(mm);
            lift_off(c.normal, clearance_mm + dot(touched.lift_mm, c.normal));
        }
        lifted = lifted || axis_on_surface || along_normal <= k_along_face_slope * length_mm;
    }
    std::ranges::stable_sort(opposed, std::ranges::greater{},
                             [&](SurfaceContact const& c) { return dot(motion, c.normal); });

    for (SurfaceContact const& candidate : opposed) {
        Length const near = lifted ? Length{radius + k_lifted_touch_mm * mm} : reach;
        Vec3<Length> const at = judged + asLengths(touched.lift_mm);
        std::vector<SurfaceContact> const again =
            contactsAt(solids.single(candidate.solid_index), at, axis, near);
        if (again.empty()) continue;
        SeenFace face{again.front().normal,
                      (near - again.front().penetration - radius).numerical_value_in(mm),
                      again.front().point};
        bool const leaves_a_face = !lifted && !touched.indices.empty();
        if (leaves_a_face &&
            -dot(motion, face.normal) * body.radius_mm < k_edge_margin * ahead_mm * length_mm) {
            std::optional<SeenFace> const ahead =
                faceSeenFrom(solids.single(candidate.solid_index), at,
                             motion * (ahead_mm / length_mm), axis, radius, reach);
            if (!ahead.has_value()) continue;
            face = *ahead;
        }
        lifted = true;
        touched.indices.push_back(candidate.solid_index);
        std::vector<SolidSlide>& faces =
            dot(motion, face.normal) < 0.0 ? touched.slides : touched.rests;
        faces.push_back({candidate.solid_index, face.normal, face.point});
        lift_off(face.normal, face.clearance_mm);
    }
    touched.motion_mm = slideAlong(motion, touched.slides);
    return touched;
}

SweepEnd sweepPastTouched(SolidSet const& solids, MovingBody const& body,
                          TouchedSolids const& touched, double rise_mm) {
    MovingBody leg = body;
    leg.bottom_mm = body.bottom_mm + touched.lift_mm;
    leg.motion_mm.z += rise_mm;
    Vec3<double> set_back_mm{};
    SweepEnd end;
    for (int legs = 1;; ++legs) {
        end.hit = firstSolidHit(solids, leg, touched.indices);
        if (!end.hit.has_value()) {
            end.bottom_mm = body.bottom_mm + body.motion_mm + set_back_mm;
            return end;
        }
        double const t = end.hit->hit.t;
        leg.bottom_mm = leg.bottom_mm + leg.motion_mm * t;
        std::optional<Vec3<double>> const clear =
            legs < k_sweep_legs
                ? setBack(solids, leg, touched.indices, solids[end.hit->solid_index])
                : std::nullopt;
        if (!clear.has_value()) {
            end.bottom_mm = end.set_back ? leg.bottom_mm - touched.lift_mm
                                         : body.bottom_mm + body.motion_mm * t;
            return end;
        }
        set_back_mm = set_back_mm + (*clear - leg.bottom_mm);
        end.set_back = true;
        leg.bottom_mm = *clear;
        leg.motion_mm = leg.motion_mm * (1.0 - t);
    }
}

}  // namespace unbound
