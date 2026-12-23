/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"

// The plain results of the ballistic aim (ballistic_aim.hpp computes them).
namespace unbound {

/// \brief Whether a simulated flight keeps fractions of a millimetre.
enum class FlightRounding : std::uint8_t {
    k_none,    ///< Unrounded, in doubles.
    k_stored,  ///< Launch point, launch velocity and every tick rounded as the world state stores a
               ///< round (storedFlightStep).
};

/// \brief One simulated free flight, judged against a target.
struct BallisticFlight {
    /// The round came level with the target horizontally (see `ballisticFlight`).
    bool reaches = false;
    /// Height of the path above the target where it comes level, mm; 0 when `!reaches`.
    double height_error_mm = 0.0;
    /// Smallest distance to the target in the vertical launch plane over the flight, mm.
    double closest_mm = 0.0;
    /// How far along the target's bearing the flight comes down to the target's height, mm (see
    ///   `ballisticFlight`); empty when the flight never comes down through that height and ends
    ///   below it.
    std::optional<double> range_mm;
};

/// \brief A launch direction and whether it passes through the target (see
///   `ballisticLaunchDirection`).
struct BallisticDirection {
    /// Unit launch direction, horizontal part along the target's bearing.
    Vec3<double> direction;
    /// Some candidate's flight passes the target at or above it: the direction is the low arc
    ///   through the target. False: out of reach, the direction is the max-range (or nearest)
    ///   fallback.
    bool reaches = false;
};

/// \brief A solved ballistic launch: the aim point a shot is launched toward and the elevation
///   of its launch direction.
struct BallisticLaunch {
    /// `O2 + d2 * |Q - O2|` rounded to mm (see `ballisticLaunch`).
    Vec3Point<ExactLength> aim_point;
    /// `asin(d2.z)`, radians in (-pi/2, pi/2): the solved launch elevation above the horizontal.
    double elevation_rad = 0.0;
    /// The mark `Q` the launch aims onto (`ballisticMark`).
    Vec3Point<ExactLength> mark;
    /// The second-pass muzzle `O2` (at the tick's start, `tickStartLaunchBasis`), whole mm.
    Vec3Point<ExactLength> muzzle;
    /// The second pass's `BallisticDirection::reaches`: the mark is in reach of this weapon
    ///   within its flight cap (`ballisticFlightTicks`).
    bool reaches = false;
};

}  // namespace unbound
