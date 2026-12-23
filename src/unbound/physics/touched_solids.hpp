/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/physics/first_hit.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"

namespace unbound {

/// \brief A distance or depth below this counts as none when touched solids are judged, in mm.
inline constexpr double k_touch_noise_mm = 1e-6;

/// \brief The clearance at which a body is swept past the faces it touches, in mm.
/// \detail Positions are whole millimetres, so a body sliding on a face sits up to one inside or
///   above it. Swept from there it would meet the end edge of the next, flush solid, whose normal
///   leans back. It is also the depth up to which an overlap is left to rounding.
inline constexpr double k_sweep_clearance_mm = 1.0;

/// \brief A touched face: the solid, the face's outward unit normal and the contact point on it.
struct SolidSlide {
    std::size_t solid_index = 0;
    Vec3<double> normal;
    Vec3<Length> point{};
};

/// \brief What a moving body touches at its start. The default touches nothing.
struct TouchedSolids {
    /// \brief The touched solids, which the sweep leaves out.
    std::vector<std::size_t> indices;
    /// \brief The faces the motion led into, in the order they were found.
    std::vector<SolidSlide> slides;
    /// \brief The other touched faces: the motion leads along or away from them. A caller that
    ///   changes the motion must not lead it into one of these; the sweep leaves their solids out.
    ///   A solid whose surface the body's axis lies on is in `indices` only.
    std::vector<SolidSlide> rests;
    /// \brief The motion without its part into those faces, in mm.
    Vec3<double> motion_mm;
    /// \brief How far off its start the body is swept, in mm.
    Vec3<double> lift_mm;
};

/// \brief The longest part of `motion_mm` that leads into none of `faces`.
/// \detail `motion_mm` itself, else without its part along one face, else along the crease of two,
///   else zero. A part along a normal above -k_touch_noise_mm does not lead into the face. Only the
///   faces' normals are read. Pure.
[[nodiscard]] Vec3<double> slideAlong(Vec3<double> const& motion_mm,
                                      std::span<SolidSlide const> faces);

/// \brief The solids `body` touches at its start, and its motion along them.
/// \param ground_gap_mm the height of the body's surface over the ground when it starts on it,
///   negative inside it, nullopt otherwise. The body then is lifted straight up first, by
///   `max(0, k_sweep_clearance_mm - ground_gap_mm)`, and counts as lifted off a face it stays on.
/// \pre body.axis_mm >= 0; firstHit's, for every solid; `|ground_gap_mm| <= k_ground_epsilon_mm`
///   when set.
/// \detail The solids within k_ground_epsilon_mm of the body, judged 0.01 mm behind the start along
///   the motion (at the start without a motion), are candidates, each with one face, that of its
///   queryStructureContacts contact. One the motion does not lead into, or whose surface the judged
///   axis lies on, is touched and no slide, but lifts the body off its face. The others are taken
///   from the least to the most opposed, each judged again from the lift so far. Once the body is
///   lifted off a face it stays on (the ground, a face the motion runs along, one whose surface the
///   axis lies on, or an earlier slide), only a solid within 0.25 mm is touched: the end edge of a
///   flush neighbour is farther and left to the sweep. A face the body leaves at more than 0.01 of
///   its motion's length does not narrow that reach, so the solid ahead of it is still found.
/// \detail Leaving a solid: an axis more than k_sweep_clearance_mm inside a candidate at the judged
///   point, but outside it k_ground_epsilon_mm further along the motion, leaves it through the face
///   seen from there. The solid is touched and no slide, and the body is lifted off that face. So a
///   point on a pipe's end face is lifted off the end, not across the wall into the bore.
/// \detail Leaving a face: for a body of radius r that is not lifted that way yet, but touches a
///   solid already, the end edge of a flush neighbour is within reach up to
///   `a = sqrt(2 r k_ground_epsilon_mm)` ahead of the axis, and its normal leans back. So a solid
///   that opposes the motion `m` only slightly, `-dot(m, normal) r < 1.5 a |m|`, is judged once
///   more, `a` further along the motion and within k_ground_epsilon_mm. Without a contact there it
///   is not touched and left to the sweep; else that face counts, with its normal and the
///   clearance the body has from it before the step ahead. When the motion does not lead into it,
///   the solid is touched and no slide. For a body of radius 0 a is 0: it is not judged again.
/// \detail A touched solid has its face in `slides` or in `rests`, never in both: in `slides` when
///   the motion leads into it, in `rests` when the solid is touched and no slide. A motion parallel
///   to a face within rounding may count either way.
/// \detail Every touched solid lifts the body to k_sweep_clearance_mm of clearance from its face,
///   as far as the lifts before did not. `motion_mm` is slideAlong of the motion and `slides`; it
///   does not heed `rests`. The same with and without a structure grid. Pure; safe on several
///   threads at once.
[[nodiscard]] TouchedSolids touchedSolids(SolidSet const& solids, MovingBody const& body,
                                          std::optional<double> ground_gap_mm);

/// \brief Where a sweep past touched solids ends.
struct SweepEnd {
    /// \brief The body's position at the end of its motion or at the contact, in mm, without the
    ///   lift it was swept with.
    Vec3<double> bottom_mm;
    /// \brief The contact. Its t is a fraction of the body's motion, but after a set-back only of
    ///   the last leg.
    std::optional<SolidHit> hit;
    /// \brief Whether the body was set back: it then did not move along a straight line.
    bool set_back = false;
};

/// \brief Moves `body` along its motion to the first solid it does not touch at its start.
/// \detail The motion swept is body.motion_mm. Of `touched` only `indices` and `lift_mm` are read,
///   not `motion_mm`, `slides` and `rests`. The body is swept in straight legs, the first from its
///   start plus touched.lift_mm along the motion raised by `rise_mm`. Without a touched solid near
///   the contact there is no other leg: `hit` is what firstSolidHit finds without the touched
///   solids, and `bottom_mm` is `body`'s bottom plus the motion (not raised) up to the hit's t, all
///   of it without a hit.
/// \detail Set-back: the motion is straight, a touched concave wall is not, so the body can be
///   inside that wall when it reaches the next, flush solid, and meets the end face the wall hides.
///   Where a leg meets a solid, the body is moved off every touched solid in turn, until its
///   surface is k_sweep_clearance_mm clear of the face the solid shows k_ground_epsilon_mm back
///   along the leg: a wall is left by its wall face, also when the body is already in a small gap
///   beyond the wall's end. If that moved it and it does not touch the solid
///   it met there, the sweep goes on from there with the rest of the motion; else that solid is the
///   contact. A sweep has at most five legs; what stops the last one is the contact. After a
///   set-back `bottom_mm` is the end of the motion moved by all set-backs, not raised, or the
///   body's position at the contact less touched.lift_mm.
/// \detail The same with and without a structure grid. Pure; safe on several threads at once.
/// \param rise_mm how far the swept motion's end is raised (ground the path's end lies below).
/// \pre body.axis_mm >= 0; firstHit's, for every solid; `touched` is a default one, which leaves no
///   solid out, or comes from touchedSolids at the same start and with the same solids; then the
///   caller has set body.motion_mm to the motion_mm that call returned, to a shorter part of it, or
///   to a motion that leads into neither its slides nor its rests, and may have raised
///   touched.lift_mm.z to at most k_sweep_clearance_mm.
[[nodiscard]] SweepEnd sweepPastTouched(SolidSet const& solids, MovingBody const& body,
                                        TouchedSolids const& touched, double rise_mm);

}  // namespace unbound
