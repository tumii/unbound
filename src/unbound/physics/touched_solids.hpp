/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include "src/unbound/physics/first_hit.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "unbound/common/vec3.hpp"

namespace unbound {

/// \brief A distance or depth below this counts as none when touched solids are judged, in mm.
inline constexpr double k_touch_noise_mm = 1e-6;

/// \brief The clearance at which a body is swept past the faces it touches, in mm.
/// \detail Positions are whole millimetres, so a body sliding on a face sits up to one inside or
///   above it. Swept from there it would meet the end edge of the next, flush solid, whose normal
///   leans back. It is also the depth up to which an overlap is left to rounding.
inline constexpr double k_sweep_clearance_mm = 1.0;

/// \brief A solid the body slides along, and the face's outward unit normal.
struct SolidSlide {
    std::size_t solid_index = 0;
    Vec3<double> normal;
};

/// \brief What a moving body touches at its start. The default touches nothing.
struct TouchedSolids {
    /// \brief The touched solids, which the sweep leaves out.
    std::vector<std::size_t> indices;
    /// \brief The faces the motion led into, in the order they were found.
    std::vector<SolidSlide> slides;
    /// \brief The motion without its part into those faces, in mm.
    Vec3<double> motion_mm;
    /// \brief How far off its start the body is swept, in mm.
    Vec3<double> lift_mm;
};

/// \brief The solids `body` touches at its start, and its motion along them.
/// \param ground_gap_mm the body's height over the ground when it starts on it; it then is lifted
///   off the ground first.
/// \pre body.axis_mm == 0; firstHit's, for every solid.
/// \detail The solids within k_ground_epsilon_mm of the body, judged 0.01 mm behind the start along
///   the motion (at the start without a motion), are candidates. One the motion does not lead into,
///   or whose surface the judged centre lies on, is touched and no slide, but lifts the body off
///   its face. The others are taken from the least to the most opposed, each judged again from the
///   lift so far. Once the body is lifted off a face it stays on (the ground, a face the motion
///   runs along, one whose surface the centre lies on, or an earlier slide), only a solid within
///   0.25 mm is touched: the end edge of a flush neighbour is farther and left to the sweep. A face
///   the body leaves at more than 0.01 of its motion's length does not narrow that reach, so the
///   solid ahead of it is still found.
/// \detail Each lift gives the body k_sweep_clearance_mm of clearance from that face. `motion_mm`
///   is the longest part of the motion that leads into none of the slides: itself, else without its
///   part along one face, else along the crease of two, else zero. The same with and without a
///   structure grid. Pure; safe on several threads at once.
[[nodiscard]] TouchedSolids touchedSolids(SolidSet const& solids, MovingBody const& body,
                                          std::optional<double> ground_gap_mm);

/// \brief Where a sweep past touched solids ends.
struct SweepEnd {
    /// \brief The body's position at the end of its motion or at the contact, in mm, without lift
    ///   and rise.
    Vec3<double> bottom_mm;
    /// \brief The contact; its t is a fraction of the body's motion.
    std::optional<SolidHit> hit;
};

/// \brief Moves `body` along its motion to the first solid it does not touch at its start.
/// \detail The motion is touched.motion_mm, or a shorter part of it when the caller has cut it. The
///   body is swept from its start plus touched.lift_mm; the fraction found applies to the motion
///   itself. The same with and without a structure grid. Pure; safe on several threads at once.
/// \param rise_mm how far the swept motion's end is raised (ground the path's end lies below).
/// \pre body.axis_mm == 0; firstHit's, for every solid; `touched` comes from touchedSolids at the
///   same start and with the same solids, or is a default one, which leaves no solid out.
[[nodiscard]] SweepEnd sweepPastTouched(SolidSet const& solids, MovingBody const& body,
                                        TouchedSolids const& touched, double rise_mm);

}  // namespace unbound
