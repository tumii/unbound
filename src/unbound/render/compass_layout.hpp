/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <span>
#include <vector>

// Pure layout for the `compass` HUD element (the navigation bar): every heading tick and target
// mark a bar centred on the viewer's own yaw should draw, as fractions of the bar's own width (or
// a side to arrow toward when out of view) -- no ImGui, no SDL. render/hud.cpp's
// drawCompassElement is the one consumer that turns this into ImDrawList calls.

namespace unbound::render {

/// \brief A thing the compass points at: its world bearing (radians, the yaw convention of
///   kinematics/weapon_pose.hpp -- 0 = +x/east, pi/2 = +y/north, counter-clockwise from above) and
///   the team hue to draw it in (0 = none), for a flag its flagTeam.
struct CompassTarget {
    double bearing_rad = 0.0;
    std::uint8_t team_id = 0;
};

/// \brief One drawn mark: `x_frac` in [0, 1] across the bar (0 = left edge) for an in-view
///   mark; `side` -1/+1 for an out-of-view target's edge arrow (`x_frac` then unused).
///   `kind`: k_major (named cardinal/intercardinal, `label` set), k_minor, k_target.
enum class CompassMarkKind : std::uint8_t { k_major, k_minor, k_target };

struct CompassMark {
    CompassMarkKind kind = CompassMarkKind::k_minor;
    float x_frac = 0.5f;
    int side = 0;
    std::uint8_t team_id = 0;
    char const* label = "";
};

/// \brief Every mark of a bar centred on `view_yaw_rad` spanning `fov_rad` (the horizontal FOV):
///   the 24 heading ticks every 15 degrees (`k_major` at N/NE/E/SE/S/SW/W/NW with those labels --
///   N is bearing pi/2, E is 0 -- `k_minor` at the two in between) that fall inside
///   `[view_yaw - fov/2, view_yaw + fov/2]` (inclusive), each at `x_frac = 0.5 - delta / fov`
///   where `delta = wrapToPi(bearing - view_yaw)` -- a bearing LEFT of the view (positive
///   delta, counter-clockwise) draws LEFT of centre, so looking a little left of north puts N a
///   little right of centre; then one `k_target` per `targets` entry: in view (`|delta| <=
///   fov/2`) at the same `x_frac`, out of view as `side = delta > 0 ? -1 : +1` (the edge that
///   needs less turning). Order: ticks by increasing `x_frac`, then targets in input order.
/// \pre `0 < fov_rad <= 2*pi`.
/// \detail Pure. `view_yaw_rad` may be any real (wrapped). `targets` may be empty.
[[nodiscard]] std::vector<CompassMark> compassMarks(double view_yaw_rad, double fov_rad,
                                                    std::span<CompassTarget const> targets);

}  // namespace unbound::render
