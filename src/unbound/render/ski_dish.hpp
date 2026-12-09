/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <unordered_map>

#include "src/unbound/render/ski_dish_tuning.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

// The ski dish, a lens: the translucent disc of two mirrored spherical caps drawn under a skiing
// agent, spanning the ski cushion, round while skiing omnidirectionally and a long ellipse along
// the steer axis while skiing directionally. Pure pose math shared by the 3D and 2D backends; no
// SDL, no GPU.
namespace unbound::render {

/// \brief A ski disc in world mm: a lens of two mirrored caps sharing one rim. `bottom_mm` is the
///   lower cap's lowest point, `up` the lens axis, `height_mm` the whole thickness: the top (upper
///   cap's highest point) is `bottom_mm + up * height_mm` and the shared rim lies in the plane
///   through `bottom_mm + up * height_mm / 2` perpendicular to `up`, an ellipse of `long_radius_mm`
///   along `long_axis` and `short_radius_mm` across it.
struct SkiDishPose {
    Vec3d bottom_mm;  ///< the lower cap's lowest point
    Vec3d up;         ///< unit, the lens axis
    Vec3d long_axis;  ///< unit, perpendicular to `up`
    double long_radius_mm = 0.0;
    double short_radius_mm = 0.0;
    double height_mm = 0.0;
};

/// \brief The disc (lens) drawn under a skiing agent, or nullopt when `state.live.body.skiing` is
///   false.
/// \detail r = suit::describe(state.spawn.suit_type).radius in mm; `feet` = body.position (rounded
///   to whole mm as the renderer draws it).
///   - `up`: normalize(ski_normal) when ski_normal is non-zero. Otherwise, with
///     `f = floorUnder(map, feet.x, feet.y, feet.z)` (world/floor_under.hpp): `f`'s normalized
///     normal when `f` exists, its height is within k_ski_dish_ground_tolerance_mm of the feet z
///     (absolute distance, above or below, inclusive) and the normal is non-zero. Otherwise
///     (0, 0, 1). So on a stacked map the lens tilts to the floor the feet are over (a slab top,
///     the cave floor under it), never to a buried layer 0 or a ledge above the feet.
///   - Directional (`presentation.ski_axis` minus its component along `up` has length > 1e-6):
///     long_axis = that
///     projection normalized, long_radius = k_ski_dish_long_radius_scale · r, short_radius =
///     k_ski_dish_short_radius_scale · r.
///   - Omnidirectional (otherwise, including a zero ski_axis or one parallel to `up`): long =
///     short = k_ski_dish_omni_radius_scale · r, and long_axis is world +x projected into the plane
///     perpendicular to `up` and normalized (world +y projected the same way if that is
///     degenerate).
///   - height_mm = toMillimetersF64(k_ski_layer) - k_ski_disc_surface_gap_mm (the whole lens
///     thickness: it spans the ski cushion down to just above the ridden surface).
///   - bottom_mm = feet - up * height_mm, so the top (`bottom_mm + up * height_mm`) is exactly the
///     feet (1e-9 mm) and the lens hangs below them along `-up`.
///   - There is no floor lift: on a concave floor the lens may cut the surface.
///   `presentation` is the agent's (kinematics/presentation_fold.hpp); only its `ski_axis` is
///   read, and the default (a zero axis) gives the omnidirectional lens. Pure.
/// \todo ISSUE 26-10-03-01 Fix ski dish and lens art defects
[[nodiscard]] std::optional<SkiDishPose> skiDishPose(PlayerState const& state, GameMap const& map,
                                                     AgentPresentation const& presentation = {});

/// \brief The blendable part of a dish: its long axis (unit, in the dish plane) and radii.
struct SkiDishShape {
    Vec3d long_axis;
    double long_radius_mm = 0.0;
    double short_radius_mm = 0.0;
    /// How far the lens is raised along world z over a dip (skiDiscGroundFit), mm; 0 by default.
    double lift_mm = 0.0;
};

/// \brief `shown` moved toward `target` over `elapsed_ns` of presentation time, in the plane
///   perpendicular to `up`; `lift_mm` blends like the radii.
/// \pre `up` is a unit vector; both radii of both shapes are positive.
/// \detail share = -expm1(-elapsed_ns / k_ski_dish_shape_time_constant_ns). Radii and
///   `lift_mm`: shown + (target - shown) * share. Axis: both axes projected into the plane
///   perpendicular to `up` and normalized; the target axis is negated when its dot with the shown
///   axis is negative; the result is the shown axis rotated about `up` toward it by share times the
///   angle between them (unit, perpendicular to `up`), so axes more than 90 degrees apart turn the
///   short way through the sign flip. By case:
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

/// \brief As skiDishPose(state, map, presentation), with the long axis and radii taken from
///   `shape` instead of the ski axis: long_axis = shape.long_axis projected into the plane
///   perpendicular to the computed `up` and normalized (when that projection is shorter than 1e-6,
///   the other form's axis rule for `presentation.ski_axis`); long and short radius = shape's;
///   `up`, bottom and height as the other form, then raised along world z by `shape.lift_mm` (the
///   top is the feet plus `(0, 0, shape.lift_mm)`; exactly the feet for the default 0). nullopt
///   when `state.live.body.skiing` is false. skiDishPose(state, map, presentation) equals this
///   with the shape it computes itself. Pure.
/// \pre shape radii positive.
[[nodiscard]] std::optional<SkiDishPose> skiDishPose(PlayerState const& state, GameMap const& map,
                                                     SkiDishShape const& shape,
                                                     AgentPresentation const& presentation = {});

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
///   degenerate. height_mm = pose.height_mm, the full lens thickness. Pure.
[[nodiscard]] SkiDishProfile skiDishSliceProfile(SkiDishPose const& pose, Vec3d const& slice_dir);

/// \brief Where a leaning body's drawn feet stand and which way their soles face
///   (animation/body_motion.hpp `bodySoleFrame`'s origin and `up`), for a disc that follows the
///   feet on a ski lock.
struct SkiDiscLean {
    Vec3d sole_mm;
    Vec3d up;
};

/// \brief `pose` moved under a leaning body: the same lens with its top on `lean.sole_mm` and its
///   axis `lean.up`.
/// \pre `lean.up` unit; `pose` a skiDishPose result (unit `up`, unit `long_axis`
///   perpendicular to it, positive radii and height).
/// \detail Result: `up = lean.up`; `long_axis` = `pose.long_axis` minus its component along
///   `lean.up`, normalized; when that is shorter than 1e-6, world +x projected off `lean.up` and
///   normalized (world +y if that is degenerate too, as the omnidirectional rule);
///   `long_radius_mm`, `short_radius_mm`, `height_mm` = `pose`'s; `bottom_mm = lean.sole_mm -
///   lean.up * height_mm`. With `lean = {pose.bottom_mm + pose.up * pose.height_mm, pose.up}`
///   the result equals `pose` (1e-9). Clearance: under the settled sole frame of a lock (the
///   renderer's lean), every rim point stays on the rider's side of a plane lock face, by promise G
///   of animation/body_motion_drive.hpp; a concave face may cut the rim. Pure.
[[nodiscard]] SkiDishPose leanedSkiDish(SkiDishPose const& pose, SkiDiscLean const& lean);

/// \brief `pose` thinned so that it ends above the floor under its top: the drawn lens
///   while the feet are closer to the ground than a full cushion (a landing, a dip).
/// \pre `pose` a skiDishPose result.
/// \detail With `top = pose.bottom_mm + pose.up * pose.height_mm`, `g = floorUnder(map, top.x,
///   top.y, top.z)` (the floor under the top) and `n` its normalized normal: when `g` is absent,
///   `pose` unchanged; when `|top.z - g.height| <=
///   k_ski_dish_ground_tolerance_mm` and `n` is non-zero, `height_mm = clamp((top.z - g.height) *
///   n.z - k_ski_disc_surface_gap_mm, k_ski_disc_min_thickness_mm, pose.height_mm)` and
///   `bottom_mm = top - pose.up * height_mm` (the top stays exactly where it was); otherwise
///   `pose` unchanged. The clamp's lower bound is `min(k_ski_disc_min_thickness_mm,
///   pose.height_mm)`, so a pose already thinner than the minimum is never thickened. `up`,
///   `long_axis`, both radii and the top are always `pose`'s (the radii are fitted by
///   skiDiscGroundFit). Never thicker than `pose`; at a full cushion over flat ground (`top.z -
///   g.height >= pose.height_mm + k_ski_disc_surface_gap_mm`) the result is exactly `pose`.
///   Structures are not consulted. Pure.
[[nodiscard]] SkiDishPose skiDiscOverGround(SkiDishPose const& pose, GameMap const& map);

/// \brief How far `pose` must be raised along world z so its lower cap clears the floor
///   by `k_ski_disc_surface_gap_mm` (the board is lifted over a dip).
/// \pre `pose` a skiDishPose result.
/// \detail Samples the lower cap (the unit cap of `k_ski_dish_mesh_height` scaled to half the
///   thickness, lowest point at `bottom_mm`, axis `up`): its lowest point and, for each ring
///   fraction f in {0.5, 1}, 8 points at angles k * 45 degrees from `long_axis` toward
///   `cross(up, long_axis)`, at `bottom_mm + long_axis * f * long_radius * cos a + cross(up,
///   long_axis) * f * short_radius * sin a + up * (R - sqrt(R^2 - f^2)) * (height_mm / 2) / m`,
///   with `m = k_ski_dish_mesh_height` and `R = (1 + m^2) / (2 m)`. With `top = pose.bottom_mm +
///   pose.up * pose.height_mm`, each sample reads the floor `F = floorUnder(map, point.x, point.y,
///   top.z)` (every sample asks about the floor under the lens top, not its own height); a sample
///   without floor (over a shaft without bottom, under an unclosed ceiling) contributes nothing.
///   Returns the largest `F.height + k_ski_disc_surface_gap_mm - point.z` over the samples,
///   floored at 0 (0 when no sample has a floor). Between samples the floor may still touch the
///   lens. Structures are not
///   consulted. Pure.
/// \todo ISSUE 26-07-19-03 Fix ski dish geometry and terrain lift
[[nodiscard]] double skiDiscRequiredLiftMm(SkiDishPose const& pose, GameMap const& map);

/// \brief The lens the ground calls for: `pose` lifted over a dip by up to `max_lift_mm`, then
///   thinned (skiDiscOverGround) and, only where the lift alone cannot clear, both radii shrunk
///   together.
/// \pre `pose` a skiDishPose result; `max_lift_mm >= 0`.
/// \detail With `top0` the top of `pose`: "the floor at `p`" below is `floorUnder(map,
///   p.x, p.y, t.z)` with `t = top0` for this first test and `t = top` (the lifted top) for `need`
///   and the rim points. When there is no floor at `top0`, or `|top0.z - floor(top0).height| >
///   k_ski_dish_ground_tolerance_mm`, returns `skiDiscOverGround(pose, map)` (which is then
///   `pose`). Otherwise `P` is `pose` raised along world z by `L = min(skiDiscRequiredLiftMm(pose,
///   map), max_lift_mm)`, `T = skiDiscOverGround(P, map)`, `top` the top of `P`, `c = top - pose.up
///   * T.height_mm / 2` (the rim's centre), `need = min(k_ski_disc_surface_gap_mm, c.z -
///   floor(c).height)` (`k_ski_disc_surface_gap_mm` when `c` has no floor), `s_min = min(1,
///   k_ski_disc_min_radius_mm / pose.short_radius_mm)` and the candidates `s_k = 1 - (1 - s_min) *
///   k / 16`, k = 0..16: the scale `s` is the first `s_k` for which all four rim points `c +-
///   pose.long_axis * (pose.long_radius_mm * s_k)` and `c +- cross(pose.up, pose.long_axis) *
///   (pose.short_radius_mm * s_k)` lie at least `need` above the floor at their (x, y) (a rim point
///   without floor clears); `s_min` when none does. The result is `T` with `long_radius_mm =
///   pose.long_radius_mm * s` and `short_radius_mm = pose.short_radius_mm * s`; its top is `top0 +
///   (0, 0, L)`. So the full board is lifted first (it smooths over a dip of up to `max_lift_mm`);
///   the radii shrink, ratio kept, only when the capped lift leaves a rim point buried, never below
///   `s_min` (for a skiDishPose result the short radius is a capsule radius, at least
///   `k_ski_disc_min_radius_mm`, so `s_min <= 1`). With `max_lift_mm == 0` this is the rule without
///   a lift. On flat or convex ground every rim point is at least as high above the ground as `c`,
///   so `s = 1`. Structures are not consulted. Pure.
/// \todo ISSUE 26-11-10-14 Ski dish rim-point no-floor branch untested
[[nodiscard]] SkiDishPose skiDiscGroundFit(SkiDishPose const& pose, GameMap const& map,
                                           double max_lift_mm);

/// \brief The alpha each of the lens's two halves is drawn with in 3D so that both together, seen
///   through, cover like one layer of `alpha`: `1 - sqrt(1 - clamp(alpha, 0, 1))`.
/// \detail `(1 - h)^2 == 1 - alpha` for `alpha` in [0, 1] (1e-6); 0 maps to 0, 1 to 1;
///   strictly increasing; below `alpha` for `0 < alpha < 1`. Pure.
[[nodiscard]] float skiDiscHalfAlpha(float alpha);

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
    /// The smoothed lift of `pose` over the ground (the drawn shape's `lift_mm`): the renderer
    /// raises the drawn feet by it (animation/body_motion.hpp `BodyMotion::foot_lift`).
    double lift_mm = 0.0;
};

/// \brief The dish to draw under `state` at `now`, with visual hysteresis over `hold`.
/// \detail By case, for `state.spawn.agent_id`'s entry:
///   - `state.live.body.skiing` true: the entry is created if absent; its last_skiing = now,
///     ski_axis = presentation.ski_axis, and it is marked seen (`shown` and `last_resolved` are
///     kept). The target is skiDishPose(state, map, presentation); the drawn pose is the blended
///     one below, at alpha k_ski_dish_alpha -- a dish appears, at its target shape, on the first
///     skiing frame.
///   - Not skiing, no entry: the entry stays absent; nullopt.
///   - Not skiing, entry with now earlier than its last_skiing (a clock reset): the entry is
///     erased; nullopt.
///   - Not skiing, otherwise: a = skiDishHoldAlpha(now - last_skiing). When a is 0 the entry is
///     erased; nullopt. Otherwise the entry is marked seen (time and
///     axis unchanged) and the target is recomputed at the agent's current
///     position, as skiDishPose of a copy of `state` with body.skiing = true and a copy of
///     `presentation` with ski_axis = the entry's recorded axis (so it follows the body and the
///     ground, shaped as when last skiing); the drawn pose is the blended one below, at alpha
///     k_ski_dish_alpha · a.
///   The drawn shape blends: with the entry's `shown` set and now >= last_resolved, the pose is
///   skiDishPose(..., approachSkiDishShape(shown, target, target.up, now - last_resolved)), where
///   `target` is the shape of the pose the case above computes -- when that state is not
///   `body.ski_locked`, of `F = skiDiscGroundFit(pose, map, maxSkiFootLift(suit) in mm)`, with
///   `lift_mm` = F's top z minus the pose's top z; on a lock the pose's own shape with `lift_mm`
///   0 (the lock lens is placed by the leaned feet; the sim keeps a lock above the ground,
///   physics/ski_field.hpp `skiLockMinHeight`) -- so a lift, a shrink and their recovery blend
///   over presentation time with k_ski_dish_shape_time_constant_ns like every other shape change
///   and never step between frames (except on a fresh entry or a clock reset). One exception: when
///   that target is omnidirectional (equal radii) it takes `shown`'s long axis instead of its own.
///   Otherwise (a fresh entry, or now < last_resolved, a clock reset) the target shape is drawn as
///   is. Then the entry's shown = the drawn shape and last_resolved = now. A skiing frame keeps the
///   entry's `shown` and `last_resolved` (it overwrites only last_skiing, ski_axis and seen). The
///   returned `lift_mm` is the drawn shape's. Over a continuous run of frames toward a fixed
///   target, the remaining radius difference after T ns is the start difference times exp(-T /
///   k_ski_dish_shape_time_constant_ns) (about e^-20 at k_ski_dish_shape_snap_ns). So a released
///   ski key shows a dish for at most k_ski_dish_hold_ns + k_ski_dish_fade_ns more. `presentation`
///   is the agent's (default: a zero ski axis).
/// \todo ISSUE 26-11-18-11 Translucent teal dome veils a suit jetting up from the ground
[[nodiscard]] std::optional<SkiDishDraw> resolveSkiDish(SkiDishHold& hold, PlayerState const& state,
                                                        GameMap const& map, TickPoint now,
                                                        AgentPresentation const& presentation = {});

/// \brief Drops every entry of `hold` not resolved since the previous call (agents that are
///   gone or no longer drawn) and clears the seen mark on the rest. Call once per frame after all
///   agents are drawn.
void pruneSkiDishHold(SkiDishHold& hold);

}  // namespace unbound::render
