#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/flag_standing_pose.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/pose/arm_pose.hpp"
#include "unbound/game/flag.hpp"

// The geometry both renderers draw a flag from -- pure, header-only, untyped Vec3<double> (mm
// magnitudes) like the rest of the render-facing pose layer, so neither renderer needs the typed
// mp-units state to draw a flag.

namespace unbound {

/// \brief How far straight back (horizontal, against the holder's own yaw) the held pole's foot
///   is pulled at full windup -- draft ctf-stuff "while charging the throw, flag should move
///   back".
inline constexpr MilliMeterF64 k_flag_charge_pullback_mm = 600.0 * mm;

/// \brief The held pole's own lean direction from `pole_bottom` (unnormalized weights along the
///   YAW-ONLY frame's `forward`/`right`/`up` -- `physics/flag_pose.hpp`'s `heldFlagPose`,
///   independent of the holder's view pitch -- normalized then scaled by `k_flag_pole_height_mm`
///   to place `pole_top`) -- engineering choice (developer finding 2026-09-13: "leaning up and
///   forward"; unchanged by PLAN-flag-physics' re-anchor to the throwing arm's hand, draft
///   ctf-stuff "attach pole and decouple from view port"). PLAN-weapon-presentation retuned all
///   three (measured with a throwaway driver against `flag_pose.hpp`'s `projectedPatchFraction`,
///   the same "no closed form" situation `arm_pose.hpp`'s own pacing constants document) so the
///   patch covers ~5% of a level, 90-degree, 16:9 frame on the medium suit -- more looking up,
///   less looking down. Framing bands (`projectedPatchFraction` from `eyePoint(holder)`, aim +x,
///   yaw 0, 90-degree horizontal FOV, 16:9): medium at pitch 0 within [0.04, 0.06]; medium at
///   pitch +30 degrees >= 0.06 and at -30 degrees <= 0.03; light and heavy at pitch 0 within
///   [0.03, 0.08].
/// \detail Measured (and only valid) against `heldFlagPose`'s foot at the flag's own dedicated
///   carry hand, i.e. a holder with `arm_item == ArmItem::k_flag`
///   (`arm_pose.hpp`'s `armKeyframes(ArmItem::k_flag)`, behind the backpack, see its doc) --
///   `heldFlagPose`'s own `\pre`. Fed the pole foot of a DIFFERENT `arm_item`'s own hand instead
///   (e.g. the default-constructed `ArmItem::k_grenade` idle fold, well below and behind the
///   root rather than above it), these same weights place the patch two to three times closer to
///   the eye than the Numbers-table figure, since the two hands sit at very different distances
///   from the eye and no single lean direction reconciles both -- there is no shared retuning of
///   these three weights that keeps both bands (verified: a grid search over the weights' own
///   ratios found none). A caller after the plan's own pinned percentage must use the flag's own
///   carry hand, not any other item's.
inline constexpr double k_flag_held_lean_forward_weight = 0.8;
/// \brief See `k_flag_held_lean_forward_weight`.
inline constexpr double k_flag_held_lean_right_weight = 0.2;
/// \brief See `k_flag_held_lean_forward_weight`.
inline constexpr double k_flag_held_lean_up_weight = 0.5;

/// \brief The pose of the flag `holder` carries: the pole's foot is the throwing arm's hand
///   (`armPose(holder, WeaponAim{aim_dir, eyePoint(holder) + aim_dir * k_view_aim_distance_mm},
///   now).hand`, `pose/arm_pose.hpp` -- so the pole starts where the
///   drawn arm ends, through idle, windup, throw and return), pulled straight back against the
///   holder's horizontal heading by `k_flag_charge_pullback_mm * progress` while
///   `armMotion(holder).phase == ArmPhase::k_windup` (`progress` its own 0..1 windup progress; 0
///   in every other phase); the pole leans from there along `normalize(forward *
///   k_flag_held_lean_forward_weight + right * k_flag_held_lean_right_weight + up *
///   k_flag_held_lean_up_weight)` in the YAW-ONLY frame (`detail::aimBasis(aimDirFromYawPitch(
///   yawFromQuantum(holder.view_yaw), 0))`) -- the lean never follows view pitch, so looking
///   down-left takes the patch out of the first-person frame and looking up-right brings more of
///   it in (draft ctf-stuff: "decouple from view port"); `tbar_axis` is that yaw-only frame's
///   `right`, `patch_center` hangs `k_flag_patch_mm / 2` below `pole_top`, `patch_normal =
///   cross(up, tbar_axis)`.
/// \pre `aim_dir` is a unit vector (`armPose`'s own precondition). For the foot to be the flag's
///   own dedicated carry hand (`arm_pose.hpp`'s `armKeyframes(ArmItem::k_flag)`, "above and behind
///   the right shoulder") rather than whatever OTHER item's idle/held hand `armPose` computes,
///   `holder.arm.item` must be `ArmItem::k_flag` -- true of every real carrier
///   (`physics/flag_step.hpp`'s `resolveFlagTouches` sets it on a grab) but NOT implied by any
///   other field on `holder` (a `PlayerState` constructed without it, e.g. a bare
///   default-constructed one, still returns a well-defined, finite pose -- just the OTHER item's
///   own hand position, not the flag's own).
/// \detail Pure. `|pole_top - pole_bottom| == k_flag_pole_height_mm` always. With
///   `arm.charge_ns == 0` and `arm.cooldown_remaining == 0` the foot is the idle hand exactly.
[[nodiscard]] inline FlagPose heldFlagPose(PlayerState const& holder, Vec3<double> const& aim_dir,
                                           TickPoint now) {
    WeaponAim const aim{aim_dir, eyePoint(holder) + aim_dir * k_view_aim_distance_mm};
    Vec3<Length> const hand = armPose(holder, aim, now).hand;
    Vec3<double> const yaw_forward = aimDirFromYawPitch(yawFromQuantum(holder.look.view_yaw), 0.0);
    detail::AimBasis const basis = detail::aimBasis(yaw_forward);
    ArmMotion const motion = armMotion(holder);
    double const pullback = motion.phase == ArmPhase::k_windup ? motion.progress : 0.0;
    Vec3<Length> const pole_bottom_len =
        hand - basis.forward * (k_flag_charge_pullback_mm * pullback);
    Vec3<double> const pole_bottom{pole_bottom_len.x.numerical_value_in(mm),
                                   pole_bottom_len.y.numerical_value_in(mm),
                                   pole_bottom_len.z.numerical_value_in(mm)};
    Vec3<double> const lean_dir = normalized(basis.forward * k_flag_held_lean_forward_weight +
                                             basis.right * k_flag_held_lean_right_weight +
                                             basis.up * k_flag_held_lean_up_weight);
    Vec3<double> const pole_top = pole_bottom + lean_dir * toMillimetersF64(k_flag_pole_height_mm);
    Vec3<double> const up{0.0, 0.0, 1.0};
    Vec3<double> const tbar_axis = basis.right;
    Vec3<double> const patch_center = pole_top - up * (toMillimetersF64(k_flag_patch_mm) / 2.0);
    return FlagPose{pole_bottom, pole_top, tbar_axis, patch_center, cross(up, tbar_axis)};
}

// unbound::detail rather than a nested pose detail: the helper names are shared with the other
// unbound::detail helpers, and a second nested detail namespace would make detail:: ambiguous.
namespace detail {

/// \brief A point carried through the flag patch's own projection pipeline: camera-space (right,
///   up, forward) before the perspective divide, or normalized-device-space (x, y) after it.
struct FlagProjectionPoint {
    double a;
    double b;
};

/// \brief `points` (a convex polygon, in order) clipped to the half-plane `signed_distance(p) >=
///   0`, cutting each edge that crosses it at the zero of the linear interpolation between its
///   two endpoints' own distances -- one Sutherland-Hodgman pass. Empty in, empty out.
template <typename DistanceFn>
[[nodiscard]] inline std::vector<FlagProjectionPoint> clipConvexPolygon(
    std::vector<FlagProjectionPoint> const& points, DistanceFn signed_distance) {
    std::vector<FlagProjectionPoint> result;
    std::size_t const n = points.size();
    if (n == 0) return result;
    for (std::size_t i = 0; i < n; ++i) {
        FlagProjectionPoint const& cur = points[i];
        FlagProjectionPoint const& prev = points[(i + n - 1) % n];
        double const cur_d = signed_distance(cur);
        double const prev_d = signed_distance(prev);
        bool const cur_in = cur_d >= 0.0;
        bool const prev_in = prev_d >= 0.0;
        if (cur_in != prev_in) {
            double const t = prev_d / (prev_d - cur_d);
            result.push_back({prev.a + (cur.a - prev.a) * t, prev.b + (cur.b - prev.b) * t});
        }
        if (cur_in) result.push_back(cur);
    }
    return result;
}

/// \brief The shoelace area of `points` (a simple polygon, in order); 0 for fewer than 3 points.
[[nodiscard]] inline double convexPolygonArea(std::vector<FlagProjectionPoint> const& points) {
    if (points.size() < 3) return 0.0;
    double area = 0.0;
    for (std::size_t i = 0; i < points.size(); ++i) {
        FlagProjectionPoint const& a = points[i];
        FlagProjectionPoint const& b = points[(i + 1) % points.size()];
        area += a.a * b.b - b.a * a.b;
    }
    return std::abs(area) * 0.5;
}

/// \brief Below this camera-space forward distance (mm) a patch corner is clipped as being at or
///   behind the eye -- avoids a division by (near) zero in the perspective divide.
inline constexpr double k_patch_projection_near_mm = 1.0;

}  // namespace detail

/// \brief The fraction of a `fov_h_deg`-horizontal-FOV, `aspect` (width/height) frame the flag
///   `pose`'s own 1m x 1m patch covers, viewed from `eye_mm` looking `(yaw_rad, pitch_rad)`:
///   pinhole-project the four patch corners (`patch_center` +/- half a patch along `tbar_axis`
///   and world up), clip to the camera's own near plane and then to the frame's own normalized
///   device square, and divide the clipped polygon's own area by the frame's (4 in normalized
///   device units, [-1, 1] on each axis). 0 when the clip leaves fewer than 3 points (e.g. the
///   whole patch behind the camera). In [0, 1].
/// \pre `fov_h_deg` in (0, 180); `aspect > 0`.
/// \detail The patch's own pose never depends on pitch (`heldFlagPose`'s own \detail) -- only the
///   camera does, so sweeping `pitch_rad` here moves the camera over a fixed patch, not the other
///   way around.
/// \detail To reproduce the first-person render's own number (Design "Flag framing", the plan's
///   pinned Numbers-table figure): `pose = heldFlagPose(holder, aim_dir)` with `holder.arm.item ==
///   ArmItem::k_flag` (`heldFlagPose`'s own `\pre` -- any other `arm_item` gives a DIFFERENT,
///   equally well-defined pose, not the flag's own carry posture, and this function has no way to
///   tell the difference); `eye_mm` = `physics/weapon_pose.hpp`'s `eyePoint(holder)` (the SAME eye
///   both renderers place the first-person camera at, `render/view_cameras.hpp`'s own
///   `firstPersonEyeHeightMm` shares `eyePoint`'s `eyeHeightMm` source); `yaw_rad`/`pitch_rad` =
///   the holder's own view angles (`yawFromQuantum(holder.view_yaw)` /
///   `pitchFromQuantum(holder.view_pitch)`), NOT `aim_dir` itself (`aim_dir` only drives
///   `heldFlagPose`'s own arm/heading placement -- see that function's own doc -- it need not be
///   the SAME direction the camera looks, though the plan's own worked example uses a level aim
///   equal to a level view for simplicity); `fov_h_deg`/`aspect` are the frame's own HORIZONTAL
///   FOV and width/height ratio (90 and 16/9 in the plan's pinned figures) -- passing the vertical
///   FOV instead, or `aspect` inverted, changes the result.
/// \detail Implementation: each patch corner's own camera-space (right, up, forward) triple
///   relative to `eye_mm` is clipped against the camera's own near plane first (`std::array<double,
///   3>`, not `detail::FlagProjectionPoint`, since the near-plane clip needs all three fields to
///   interpolate consistently at a clipped edge, unlike the later, post-perspective-divide clips
///   against the frame, which only need the two normalized-device fields `FlagProjectionPoint`
///   carries).
[[nodiscard]] inline double projectedPatchFraction(FlagPose const& pose, Vec3<double> const& eye_mm,
                                                   double yaw_rad, double pitch_rad,
                                                   double fov_h_deg, double aspect) {
    Vec3<double> const up{0.0, 0.0, 1.0};
    double const half_patch = toMillimetersF64(k_flag_patch_mm) / 2.0;
    std::array<Vec3<double>, 4> const corners = {
        pose.patch_center + pose.tbar_axis * half_patch + up * half_patch,
        pose.patch_center - pose.tbar_axis * half_patch + up * half_patch,
        pose.patch_center - pose.tbar_axis * half_patch - up * half_patch,
        pose.patch_center + pose.tbar_axis * half_patch - up * half_patch,
    };

    Vec3<double> const forward = aimDirFromYawPitch(yaw_rad, pitch_rad);
    detail::AimBasis const camera = detail::aimBasis(forward);

    std::vector<std::array<double, 3>> camera_space;
    camera_space.reserve(corners.size());
    for (Vec3<double> const& corner : corners) {
        Vec3<double> const relative = corner - eye_mm;
        camera_space.push_back(
            {dot(relative, camera.right), dot(relative, camera.up), dot(relative, camera.forward)});
    }

    std::vector<std::array<double, 3>> near_clipped;
    std::size_t const n = camera_space.size();
    for (std::size_t i = 0; i < n; ++i) {
        std::array<double, 3> const& cur = camera_space[i];
        std::array<double, 3> const& prev = camera_space[(i + n - 1) % n];
        bool const cur_in = cur[2] > detail::k_patch_projection_near_mm;
        bool const prev_in = prev[2] > detail::k_patch_projection_near_mm;
        if (cur_in != prev_in) {
            double const t = (detail::k_patch_projection_near_mm - prev[2]) / (cur[2] - prev[2]);
            near_clipped.push_back({prev[0] + (cur[0] - prev[0]) * t,
                                    prev[1] + (cur[1] - prev[1]) * t,
                                    detail::k_patch_projection_near_mm});
        }
        if (cur_in) near_clipped.push_back(cur);
    }
    if (near_clipped.size() < 3) return 0.0;

    double const tan_half_h = std::tan(fov_h_deg * std::numbers::pi_v<double> / 180.0 / 2.0);
    double const tan_half_v = tan_half_h / aspect;
    std::vector<detail::FlagProjectionPoint> ndc;
    ndc.reserve(near_clipped.size());
    for (std::array<double, 3> const& p : near_clipped) {
        ndc.push_back({p[0] / p[2] / tan_half_h, p[1] / p[2] / tan_half_v});
    }

    std::vector<detail::FlagProjectionPoint> clipped = detail::clipConvexPolygon(
        ndc, [](detail::FlagProjectionPoint const& p) { return p.a + 1.0; });
    clipped = detail::clipConvexPolygon(
        clipped, [](detail::FlagProjectionPoint const& p) { return 1.0 - p.a; });
    clipped = detail::clipConvexPolygon(
        clipped, [](detail::FlagProjectionPoint const& p) { return p.b + 1.0; });
    clipped = detail::clipConvexPolygon(
        clipped, [](detail::FlagProjectionPoint const& p) { return 1.0 - p.b; });
    if (clipped.size() < 3) return 0.0;

    return std::clamp(detail::convexPolygonArea(clipped) / 4.0, 0.0, 1.0);
}

}  // namespace unbound
