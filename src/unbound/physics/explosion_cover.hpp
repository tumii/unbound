/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"

namespace unbound {

/// \brief How much solid (mm) a line from a blast centre to a cover point must cross before it
///   counts as blocked: more than a blast centre's own seat in a face (up to 2 mm plus
///   rounding), less than half the thinnest shipped map structure (28 mm).
/// \todo ISSUE 26-12-08-10 A blast centre seated in a face blocks far, low cover lines
inline constexpr double k_cover_min_solid_mm = 10.0;

/// \brief A blast target as a vertical column: the cover points span bottom..top and
///   +-half_width_mm sideways.
struct CoverColumn {
    Vec3<double> bottom_mm;
    Vec3<double> top_mm;
    double half_width_mm = 0.0;
};

/// \brief `agent`'s cover column: its upright capsule's axis endpoints and radius.
/// \detail With feet = live.body.position (mm), r = suitCapsule(spawn.suit_type).radius_mm and
///   h = suitCapsule(spawn.suit_type).heightMm(): bottom = feet + (0, 0, r), top = feet +
///   (0, 0, h - r), half_width = r. Pure.
[[nodiscard]] CoverColumn agentCoverColumn(PlayerState const& agent);

/// \brief The distance (mm) from `centre_mm` to the surface of `agent`'s upright capsule; 0 when
///   `centre_mm` lies on or inside it.
/// \pre Every coordinate of `centre_mm` finite.
/// \detail With col = agentCoverColumn(agent) and q = (col.bottom_mm.x, col.bottom_mm.y,
///   clamp(centre.z, col.bottom_mm.z, col.top_mm.z)), the nearest point of the capsule axis,
///   the result is max(0, |centre - q| - col.half_width_mm). So:
///   - beside the body between the axis ends: horizontal distance to the axis minus r;
///   - below the bottom or above the top axis end: distance to that end minus r; straight below
///     the feet, the distance to the feet;
///   - never more than the distance to the feet (live.body.position), which lies on the surface.
///   Translation invariant (agent and centre moved together). Pure.
[[nodiscard]] double agentBlastDistanceMm(PlayerState const& agent, Vec3<double> const& centre_mm);

/// \brief `deployable`'s cover column: points inside its box.
/// \detail With c = live.center and (hx, hy, hz) = spawn.half_extents (mm): bottom =
///   c - (0, 0, hz / 2), top = c + (0, 0, hz / 2), half_width = min(hx, hy) / 2. Pure.
[[nodiscard]] CoverColumn deployableCoverColumn(DeployableState const& deployable);

/// \brief Whether the line from a blast centre to `point_mm` is clear of map cover:
///   segmentSolidLength(map, centre_mm, point_mm, k_cover_min_solid_mm) < k_cover_min_solid_mm
///   (world/segment_solid.hpp).
/// \pre Every coordinate finite; the map as segmentSolidLength.
/// \detail True with no map solid on the line, and while the solid on it totals less than
///   k_cover_min_solid_mm (a slab thinner than that crossed square-on, a short stretch at either
///   end). False once the line crosses k_cover_min_solid_mm or more of terrain, region solid or
///   structure in total. Deployables are not map solid and never block. centre == point is clear.
///   Symmetric in its two points. blastCoverage counts its lines with this predicate. Pure; safe
///   from several threads.
[[nodiscard]] bool blastLineClear(GameMap const& map, Vec3<double> const& centre_mm,
                                  Vec3<double> const& point_mm);

/// \brief The share of a target column a blast at `centre_mm` reaches through `map`: the
///   number of clear lines out of 9, divided by 9.
/// \pre `column.bottom_mm` and `column.top_mm` share x and y and bottom.z <= top.z;
///   `column.half_width_mm >= 0`; every coordinate finite; the map as segmentSolidLength.
/// \detail The 9 cover points are P(i, j) = bottom + (top - bottom) * i / 2 + (j - 1) *
///   half_width * u for i, j in {0, 1, 2}. u is the horizontal unit vector perpendicular to
///   w = (bottom.x - centre.x, bottom.y - centre.y), u = (-w.y, w.x, 0) / |w|, and (1, 0, 0)
///   when |w| <= 1 mm. The line to P(i, j) is clear iff blastLineClear(map, centre_mm, P(i, j)).
///   So the result is in {0, 1/9, ..., 1}: 1 with no map solid on any
///   line, 0 when every line crosses at least k_cover_min_solid_mm of solid. A line whose only
///   solid is a stretch shorter than that at either end (a centre seated up to 2 mm in a face, a
///   point inside a wall the body leans on) stays clear. Deployables are not map solid and never
///   block. Pure; safe from several threads.
[[nodiscard]] double blastCoverage(GameMap const& map, Vec3<double> const& centre_mm,
                                   CoverColumn const& column);

}  // namespace unbound
