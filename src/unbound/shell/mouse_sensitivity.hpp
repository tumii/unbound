/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cassert>
#include <cmath>
#include <numbers>

// Mouse-look sensitivity in the form players compare across games: how many
// centimetres of physical mouse movement make one full turn, at the device's
// counts per inch. Pure data/algorithm leaf so the shell (main.cpp) and its
// test share one conversion -- no SDL, no config, no renderer.
namespace unbound::app {

inline constexpr double k_cm_per_inch = 2.54;

/// \brief Radians of view rotation per unit of SDL relative-mouse motion (one mouse count).
/// \detail A full turn spans `cm_per_360 / 2.54 * dpi` counts, so each count is 2*pi over
///   that. LOWER cm_per_360 = more sensitive; higher dpi = more sensitive at the same
///   cm/360 only in resolution, not in hand travel. Fewer than one count per full turn (a
///   zero/negative/non-finite pair -- which the config bounds already exclude) yields 0:
///   the view simply does not turn. Returning an infinite or NaN step instead would
///   permanently poison the caller's retained yaw/pitch.
[[nodiscard]] inline double mouseRadiansPerPixel(int dpi, double cm_per_360) {
    double const counts_per_turn = cm_per_360 * static_cast<double>(dpi) / k_cm_per_inch;
    if (!std::isfinite(counts_per_turn) || counts_per_turn < 1.0) return 0.0;
    return 2.0 * std::numbers::pi / counts_per_turn;
}

/// \brief The factor a mouse-look turn is scaled by when the view shows `current_deg` of
///   horizontal FOV instead of the rest FOV `rest_deg`: tan(current_deg / 2) / tan(rest_deg / 2).
/// \pre 0 < current_deg < 180 and 0 < rest_deg < 180 (callers pass config-bounded FOVs in
///   [20, 120]); violated -> asserted in debug builds, meaningless value in release.
/// \detail 1 when the two are equal; below 1 for a narrower (zoomed-in) current FOV, above 1 for
///   a wider one; strictly increasing in current_deg and strictly decreasing in rest_deg. So a
///   hand movement moves the view across the same fraction of the screen at every FOV. Pure.
[[nodiscard]] inline double fovSensitivityScale(double current_deg, double rest_deg) {
    assert(current_deg > 0.0 && current_deg < 180.0);
    assert(rest_deg > 0.0 && rest_deg < 180.0);
    double const half_turn_per_deg = std::numbers::pi / 360.0;
    return std::tan(current_deg * half_turn_per_deg) / std::tan(rest_deg * half_turn_per_deg);
}

}  // namespace unbound::app
