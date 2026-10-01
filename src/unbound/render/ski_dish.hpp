#pragma once

#include <cstdint>
#include <optional>
#include <unordered_map>

#include "src/unbound/core/types.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/render/ski_dish_tuning.hpp"
#include "src/unbound/world/map_data.hpp"

// The ski dish (PLAN-ego-view-polish): the translucent spherical-cap dish drawn under a skiing
// agent, round while skiing omnidirectionally and a long ellipse along the steer axis while
// skiing directionally. Pure pose math shared by the 3D and 2D backends; no SDL, no GPU.
namespace unbound::render {

/// \brief A ski dish in world mm: the cap's lowest point, its axis, and its ellipse.
struct SkiDishPose {
    Vec3d bottom_mm;  ///< the feet (body.position)
    Vec3d up;         ///< unit, the dish axis
    Vec3d long_axis;  ///< unit, perpendicular to `up`
    double long_radius_mm = 0.0;
    double short_radius_mm = 0.0;
    double height_mm = 0.0;
};

/// \brief The dish drawn under a skiing agent, or nullopt when `state.body.skiing` is false.
/// \detail r = suit::describe(state.suit_type).radius in mm. `bottom_mm` is body.position,
///   lifted along world z out of the terrain (see the last bullet).
///   - `up`: normalize(attach_normal) when structure_supported or wall_supported and attach_normal
///     is non-zero. Otherwise the normalized sampleGround(map, x, y).normal at the feet, when that
///     sample's height is within k_ski_dish_ground_tolerance_mm of the feet z (absolute distance,
///     above or below, inclusive) and the
///     normal is non-zero. Otherwise (0, 0, 1).
///   - Directional (ski_axis minus its component along `up` has length > 1e-6): long_axis = that
///     projection normalized, long_radius = k_ski_dish_long_radius_scale · r, short_radius =
///     k_ski_dish_short_radius_scale · r.
///   - Omnidirectional (otherwise, including a zero ski_axis or one parallel to `up`): long =
///     short = k_ski_dish_omni_radius_scale · r, and long_axis is world +x projected into the plane
///     perpendicular to `up` and normalized (world +y projected the same way if that is
///     degenerate).
///   - height_mm = k_ski_dish_height_mm.
///   - Terrain lift: when `up` came from the ground sample (not from attach_normal, and not the
///     (0, 0, 1) fallback), the dish surface is checked at 17 sample points: its lowest point
///     (bottom_mm) and, for each ring fraction f in {0.5, 1.0}, the 8 points at angles
///     a = k · 45° (k = 0..7) measured from long_axis toward up × long_axis:
///     bottom_mm + long_axis · (f · long_radius · cos a) + (up × long_axis) · (f · short_radius ·
///     sin a) + up · h(f), with the cap profile h(f) = (R − sqrt(R² − f²)) · height_mm /
///     k_ski_dish_mesh_height, R = (1 + m²) / (2m), m = k_ski_dish_mesh_height (the unit cap the
///     mesh draws; h(1) = height_mm). With d the largest amount by which sampleGround's height at
///     a sample's (x, y) exceeds that sample's z, bottom_mm.z is raised by
///     min(d + k_ski_dish_ground_clearance_mm, height_mm + k_ski_dish_ground_clearance_mm) when
///     d + k_ski_dish_ground_clearance_mm is positive; otherwise it stays at the feet. Guarantee:
///     when the lift is below its cap, every sample point lies at least
///     k_ski_dish_ground_clearance_mm above sampleGround at its (x, y); between samples, and when
///     the cap is hit (a trough or slope break steeper than the dish), the terrain may cut the
///     dish -- the cap keeps the dish from floating more than its own height plus the clearance
///     above the feet.
///   Pure.
[[nodiscard]] std::optional<SkiDishPose> skiDishPose(PlayerState const& state, GameMap const& map);

/// \brief The blendable part of a dish: its long axis (unit, in the dish plane) and radii.
struct SkiDishShape {
    Vec3d long_axis;
    double long_radius_mm = 0.0;
    double short_radius_mm = 0.0;
};

/// \brief `shown` moved toward `target` over `elapsed_ns` of presentation time, in the plane
///   perpendicular to `up`.
/// \pre `up` is a unit vector; both radii of both shapes are positive.
/// \detail share = -expm1(-elapsed_ns / k_ski_dish_shape_time_constant_ns). Radii: shown +
///   (target - shown) * share. Axis: both axes projected into the plane perpendicular to `up`
///   and normalized; the target axis is negated when its dot with the shown axis is negative; the
///   result is the shown axis rotated about `up` toward it by share times the angle between them
///   (unit, perpendicular to `up`), so axes more than 90 degrees apart turn the short way through
///   the sign flip. By case:
///   - elapsed_ns <= 0: `shown` with its axis projected.
///   - elapsed_ns >= k_ski_dish_shape_snap_ns: `target` with its axis projected.
///   - `shown`'s axis parallel to `up` (projection shorter than 1e-6): `target` with its axis
///     projected (or as given, if that projection is degenerate too).
///   - `target`'s axis parallel to `up` (and `shown`'s not): the axis stays `shown`'s projected
///     axis; the radii still blend.
///   Every radius stays between its shown and target value; the angle to the (sign-aligned)
///   target axis never grows; two steps of a and b equal one step of a + b (1e-9 relative) below
///   the snap gap. Pure.
[[nodiscard]] SkiDishShape approachSkiDishShape(SkiDishShape const& shown,
                                                SkiDishShape const& target, Vec3d const& up,
                                                std::int64_t elapsed_ns);

/// \brief As skiDishPose(state, map), with the long axis and radii taken from `shape` instead of
///   the ski axis: long_axis = shape.long_axis projected into the plane perpendicular to the
///   computed `up` and normalized (when that projection is shorter than 1e-6, the two-argument
///   form's axis rule for the state's ski axis); long and short radius = shape's; `up`, bottom
///   and height as the two-argument form, and the terrain lift (with its guarantee) is computed
///   for these radii and axis. nullopt when `state.body.skiing` is false.
///   skiDishPose(state, map) equals this with the shape it computes itself. Pure.
/// \pre shape radii positive.
[[nodiscard]] std::optional<SkiDishPose> skiDishPose(PlayerState const& state, GameMap const& map,
                                                     SkiDishShape const& shape);

/// \brief The dish's cut through a 2D slice: half-width along the slice, height, and axis.
struct SkiDishProfile {
    double half_width_mm = 0.0;
    double height_mm = 0.0;
    double up_along = 0.0;  ///< the axis in the slice plane: component along slice_dir
    double up_z = 1.0;      ///< and along world z; (up_along, up_z) is unit
};

/// \brief The profile of `pose` in the vertical plane through the feet along `slice_dir`.
/// \pre `slice_dir` is a unit vector with z = 0; `pose` is a skiDishPose result (unit, mutually
///   perpendicular `up` and `long_axis`, positive radii).
/// \detail d = slice_dir minus its component along pose.up, normalized. With θ the angle of d
///   from long_axis in the dish plane (cos θ = d · long_axis, sin θ = d · (up × long_axis)),
///   half_width = 1 / sqrt(cos²θ / long² + sin²θ / short²), so it is long_radius along the long
///   axis and short_radius across it. If d is degenerate (slice_dir parallel to `up`), it is
///   short_radius. (up_along, up_z) = (dot(up, slice_dir), up.z) normalized, or (0, 1) if that is
///   degenerate. height_mm = pose.height_mm. Pure.
[[nodiscard]] SkiDishProfile skiDishSliceProfile(SkiDishPose const& pose, Vec3d const& slice_dir);

/// \brief The dish's alpha multiplier `elapsed_ns` after its agent's last skiing frame.
/// \detail 1 for elapsed_ns <= k_ski_dish_hold_ns (negative values included); then linear from 1
///   down to 0 over the next k_ski_dish_fade_ns, i.e. 1 - (elapsed_ns - k_ski_dish_hold_ns) /
///   k_ski_dish_fade_ns; 0 from elapsed_ns >= k_ski_dish_hold_ns + k_ski_dish_fade_ns on. Pure.
[[nodiscard]] float skiDishHoldAlpha(std::int64_t elapsed_ns);

/// \brief One agent's dish memory: when it was last seen skiing and on which ski axis.
struct SkiDishHoldEntry {
    TickPoint last_skiing{};
    Vec3<double> ski_axis{};
    bool seen = false;                  ///< resolved since the last pruneSkiDishHold
    std::optional<SkiDishShape> shown;  ///< the shape drawn last, empty before the first draw
    TickPoint last_resolved{};          ///< the `now` of that draw
};

/// \brief The presentation-only dish memory of every drawn agent, keyed by agent_id. Lives in
///   the renderer, never in the sim.
using SkiDishHold = std::unordered_map<std::uint64_t, SkiDishHoldEntry>;

/// \brief A dish to draw: its pose and its alpha (k_ski_dish_alpha times the hold fade).
struct SkiDishDraw {
    SkiDishPose pose;
    float alpha = 0.0f;
};

/// \brief The dish to draw under `state` at `now`, with visual hysteresis over `hold`.
/// \detail By case, for `state.agent_id`'s entry:
///   - `state.body.skiing` true: the entry is created if absent; its last_skiing = now, ski_axis
///     = state.body.ski_axis, and it is marked seen (`shown` and `last_resolved` are kept). The
///     target is skiDishPose(state, map); the drawn pose is the blended one below, at alpha
///     k_ski_dish_alpha -- a dish appears, at its target shape, on the first skiing frame.
///   - Not skiing, no entry: the entry stays absent; nullopt.
///   - Not skiing, entry with now earlier than its last_skiing (a clock reset): the entry is
///     erased; nullopt.
///   - Not skiing, otherwise: a = skiDishHoldAlpha(now - last_skiing). When a is 0 the entry is
///     erased; nullopt. Otherwise the entry is marked seen (time and
///     axis unchanged) and the target is recomputed at the agent's current
///     position, as skiDishPose of a copy of `state` with body.skiing = true and body.ski_axis =
///     the entry's recorded axis (so it follows the body and the ground, shaped as when last
///     skiing); the drawn pose is the blended one below, at alpha k_ski_dish_alpha · a.
///   The drawn shape blends: with the entry's `shown` set and now >= last_resolved, the pose is
///   skiDishPose(..., approachSkiDishShape(shown, target, target.up, now - last_resolved)), where
///   `target` is the shape the case above computes -- except that an omni target (equal radii)
///   takes `shown`'s long axis. Otherwise (a fresh entry, or now < last_resolved, a clock reset)
///   the target shape is drawn as is. Then the entry's shown = the drawn shape and last_resolved
///   = now. A skiing frame keeps the entry's `shown` and `last_resolved` (it overwrites only
///   last_skiing, ski_axis and seen). Over a continuous run of frames toward a fixed target, the
///   remaining radius difference after T ns is the start difference times
///   exp(-T / k_ski_dish_shape_time_constant_ns) (about e^-20 at k_ski_dish_shape_snap_ns).
///   So a released ski key shows a dish for at most k_ski_dish_hold_ns + k_ski_dish_fade_ns more.
[[nodiscard]] std::optional<SkiDishDraw> resolveSkiDish(SkiDishHold& hold, PlayerState const& state,
                                                        GameMap const& map, TickPoint now);

/// \brief Drops every entry of `hold` not resolved since the previous call (agents that are
///   gone or no longer drawn) and clears the seen mark on the rest. Call once per frame after all
///   agents are drawn.
void pruneSkiDishHold(SkiDishHold& hold);

}  // namespace unbound::render
