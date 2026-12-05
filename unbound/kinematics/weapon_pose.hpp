/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>

#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/look_rig.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/hold_table.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"

// The weapon geometry the simulation reads: the eye point, the aim model (an aim frame from the
// eye toward the aim point, and the direction a round flies toward that point), the held gun (the
// hold table of //unbound/modelling:hold_table puts every gun in its holder's grip at every aim,
// its barrel along the view) whose muzzle a round or grapple cast leaves from, the throw point,
// and the melee swing frame. Pure, and a function of state (plus a caller-supplied aim) alone -- no
// camera state, no render types -- so the sim and both renderers compute the identical pose from
// the identical inputs. How a weapon is drawn (parts, spin, carrier rests, switch blends, the melee
// blade) lives in animation/weapon_motion.hpp.
namespace unbound {

/// \brief One weapon box in world space: an orthonormal basis (`forward`/`right`/`up`, unit
///   vectors, either handedness -- see `EntityRenderer::addOrientedBox`) plus its half extents
///   along that basis (`half_extents.x` along `right` = half width, `.y` along `up` = half
///   height, `.z` along `forward` = half length).
/// \todo ISSUE 26-09-03-21 Weapon geometry, pose and sidearm test/doc nits
struct WeaponBoxPose {
    Vec3<Length> center;
    Vec3<double> forward;
    Vec3<double> right;
    Vec3<double> up;
    Vec3<Length> half_extents;
};

/// \brief `offset` as a sim vector in the weapon-box convention of `WeaponBoxPose`:
///   `x = right`, `y = up`, `z = forward`, in mm.
[[nodiscard]] inline Vec3<Length> weaponFrameVec(FrameOffsetMm offset) {
    return Vec3<Length>{offset.right, offset.up, offset.forward};
}

/// \brief Below this magnitude, `aim_dir.z` is treated as vertical (world_up is parallel or
///   anti-parallel to it) -- `cross(aim_dir, world_up)` would otherwise be too short to
///   normalize. Matches `projectile.cpp`'s own near-vertical pellet-basis threshold.
inline constexpr double k_weapon_pose_near_vertical_dot = 0.999;

namespace detail {

/// \brief The aim-frame basis every firing point and held pose share: `forward` is
///   `aim_dir` itself, `right`/`up` complete a right-handed orthonormal frame.
struct AimBasis {
    Vec3<double> forward;
    Vec3<double> right;
    Vec3<double> up;
};

/// \brief Builds `aim_dir`'s `AimBasis`.
/// \pre `aim_dir` is a unit vector.
/// \detail When `|aim_dir.z| > k_weapon_pose_near_vertical_dot` (`cross(aim_dir, world_up)` would
///   otherwise be too short to normalize) `right` falls back to world +x made orthogonal to
///   `aim_dir` (`normalize(x - aim_dir * aim_dir.x)`), which is exactly world +x for the vertical
///   aims `(0, 0, +-1)`. The basis is orthonormal for every unit `aim_dir`.
inline AimBasis aimBasis(Vec3<double> const& aim_dir) {
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    Vec3<double> const world_x{1.0, 0.0, 0.0};
    bool const near_vertical = std::abs(aim_dir.z) > k_weapon_pose_near_vertical_dot;
    Vec3<double> const right = near_vertical ? normalized(world_x - aim_dir * aim_dir.x)
                                             : normalized(cross(aim_dir, world_up));
    Vec3<double> const up = cross(right, aim_dir);
    return {aim_dir, right, up};
}

/// \brief The heading-frame basis every idle position and body-frame point shares: `forward`
///   stands the box on end (world up), `right`/`up` come from `aim_dir`'s horizontal component,
///   `horizontal` is that component itself (the heading, before the `right`/`up` derivation).
///   `right = cross(horizontal, world_up)` is the viewer's right when facing `horizontal`
///   (facing +x, right is -y).
struct HeadingBasis {
    Vec3<double> forward;
    Vec3<double> right;
    Vec3<double> up;
    Vec3<double> horizontal;
};

/// \brief Builds `aim_dir`'s `HeadingBasis`.
/// \pre `aim_dir` is a unit vector.
/// \detail `horizontal` falls back to world +x when `aim_dir`'s horizontal component is
///   degenerate (e.g. a purely vertical `aim_dir`) -- the same fallback
///   `holsteredWeaponPose` applies.
inline HeadingBasis headingBasis(Vec3<double> const& aim_dir) {
    Vec3<double> const horizontal_raw{aim_dir.x, aim_dir.y, 0.0};
    Vec3<double> const horizontal = dot(horizontal_raw, horizontal_raw) > 1e-12
                                        ? normalized(horizontal_raw)
                                        : Vec3<double>{1.0, 0.0, 0.0};
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    Vec3<double> const side_right = normalized(cross(horizontal, world_up));
    return {world_up, side_right, -horizontal, horizontal};
}

/// \brief `aim_dir`'s `AimBasis` with its roll taken from the heading `heading` near vertical.
/// \pre `aim_dir` and `heading` are unit vectors, `heading` horizontal.
/// \detail When `|aim_dir.z| <= k_weapon_pose_near_vertical_dot` the result is exactly
///   `aimBasis(aim_dir)` (`right = normalize(cross(aim_dir, world_up))`). Steeper, with `s =
///   |aim_dir.xy|`, `s0 = sqrt(1 - k_weapon_pose_near_vertical_dot^2)` and `h = cross(heading,
///   world_up)` (the heading's right): `right` = `cross(aim_dir, world_up) + (s0 - s) * h` made
///   orthogonal to `aim_dir` and normalized (if that is shorter than 1e-9: `h` made orthogonal to
///   `aim_dir`, normalized). So `right` is continuous across the threshold, tends to the heading's
///   right as the aim reaches vertical (for `(0, 0, +-1)` it is exactly `h`), and for an `aim_dir`
///   whose horizontal part points along `heading` it is the heading's right at every pitch; unlike
///   `aimBasis`, it never falls back to a world axis. `up = cross(right, aim_dir)`; orthonormal.
///   The only discontinuity is the short-vector fallback, reachable only when the aim's horizontal
///   part points against `heading`'s right side (`cross(aim_dir, world_up)` anti-parallel to `h`)
///   at `s = s0 / 2`. Its two callers (`throwOrigin`, with the aim's own horizontal as heading,
///   and `speedLanceAxis`, with forward on the view-yaw heading) only pass aims whose horizontal
///   part points along `heading`, so the short-vector fallback is never reached from them.
inline AimBasis aimBasis(Vec3<double> const& aim_dir, Vec3<double> const& heading) {
    if (std::abs(aim_dir.z) <= k_weapon_pose_near_vertical_dot) return aimBasis(aim_dir);
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    double const s0 =
        std::sqrt(1.0 - k_weapon_pose_near_vertical_dot * k_weapon_pose_near_vertical_dot);
    double const s = std::hypot(aim_dir.x, aim_dir.y);
    Vec3<double> const heading_right = cross(heading, world_up);
    Vec3<double> const raw = cross(aim_dir, world_up) + heading_right * std::max(s0 - s, 0.0);
    Vec3<double> const orthogonal = raw - aim_dir * dot(aim_dir, raw);
    Vec3<double> const right =
        dot(orthogonal, orthogonal) > 1e-18
            ? normalized(orthogonal)
            : normalized(heading_right - aim_dir * dot(aim_dir, heading_right));
    return {aim_dir, right, cross(right, aim_dir)};
}

/// \brief The wielder's horizontal left at yaw \p yaw_rad: perpendicular to both the horizontal
///   heading `(cos yaw, sin yaw, 0)` and world up, unit length, independent of pitch -- the melee
///   swing plane's in-plane "sideways" axis.
[[nodiscard]] inline Vec3<double> meleeSwingLeft(double yaw_rad) {
    return {-std::sin(yaw_rad), std::cos(yaw_rad), 0.0};
}

}  // namespace detail

/// \brief The unit aim direction of `(yaw, pitch)` radians: `(cos p cos y, cos p sin y, sin p)` --
///   the formula `render/camera3d.hpp`'s camera basis and the first-person camera use.
[[nodiscard]] inline Vec3<double> aimDirFromYawPitch(double yaw_rad, double pitch_rad) {
    double const cos_pitch = std::cos(pitch_rad);
    return {cos_pitch * std::cos(yaw_rad), cos_pitch * std::sin(yaw_rad), std::sin(pitch_rad)};
}

/// \brief `aimDirFromYawPitch(yawFromQuantum(state.live.look.view_yaw),
///   pitchFromQuantum(state.live.look.view_pitch))` -- a remote agent's authoritative aim for every
///   presentation pose.
[[nodiscard]] inline Vec3<double> aimDirFromViewAngles(PlayerState const& state) {
    return aimDirFromYawPitch(yawFromQuantum(state.live.look.view_yaw),
                              pitchFromQuantum(state.live.look.view_pitch));
}

/// \brief Unit direction of the melee swing at sweep angle \p sweep_rad (0 = centre of the arc,
///   positive = toward the wielder's left), for a swing latched at (\p yaw_rad, \p pitch_rad).
/// \detail The swing plane contains the latched aim direction `f = aimDirFromYawPitch(yaw_rad,
///   pitch_rad)` and the wielder's horizontal left vector `l = detail::meleeSwingLeft(yaw_rad)`;
///   the result is `cos(sweep_rad) * f + sin(sweep_rad) * l`. With `pitch_rad == 0` this is
///   exactly the horizontal fan: `(cos(yaw_rad + sweep_rad), sin(yaw_rad + sweep_rad), 0)`.
///   `f` and `l` are always orthonormal (their dot product is 0 for every yaw/pitch pair), so the
///   result is unit length for every input, including `pitch_rad == +/-pi/2`.
[[nodiscard]] inline Vec3<double> meleeSwingDirection(double yaw_rad, double pitch_rad,
                                                      double sweep_rad) {
    Vec3<double> const forward = aimDirFromYawPitch(yaw_rad, pitch_rad);
    Vec3<double> const left = detail::meleeSwingLeft(yaw_rad);
    return forward * std::cos(sweep_rad) + left * std::sin(sweep_rad);
}

/// \brief The melee swing plane's unit normal for a swing latched at (\p yaw_rad, \p pitch_rad):
///   `aimDirFromYawPitch(yaw_rad, pitch_rad) x detail::meleeSwingLeft(yaw_rad)`, already unit
///   length since the two operands are always orthonormal (see `meleeSwingDirection`). Read by
///   `resolveMeleeHits`' thickness test and `meleeBladePose`'s `up`, so sim and every renderer
///   tilt the same wedge together.
[[nodiscard]] inline Vec3<double> meleeSwingNormal(double yaw_rad, double pitch_rad) {
    return cross(aimDirFromYawPitch(yaw_rad, pitch_rad), detail::meleeSwingLeft(yaw_rad));
}

/// \brief The eye point of `state`'s suit for a look of yaw `yaw` and elevation `pitch`
///   (radians): `feet + h * f + (0, 0, u)`, `h = (cos yaw, sin yaw, 0)`, `(f, u) =
///   lookEyeOffset(state.spawn.suit_type, pitch)` (kinematics/look_rig.hpp: the eye rigid in the
///   head of the body bent by `lookPose(pitch)`).
/// \pre `state.spawn.suit_type` valid; `yaw`, `pitch` finite.
/// \detail At `pitch == 0` the eye's rest point within rounding (`Length` is metres): `feet + h *
///   e.forward + (0, 0, eyeHeightMm(state.spawn.suit_type))` with `e = eyeRestPoint(body
///   proportions)` (in the helmet just behind the optics). Only `state.spawn.suit_type` and
///   `state.live.body.position` are read (not `state.look`). Translating `state.live.body.position`
///   translates the result; changing `yaw` turns it about the vertical through the feet. Pure.
[[nodiscard]] inline Vec3<Length> eyePointForLook(PlayerState const& state, double yaw,
                                                  double pitch) {
    Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                            state.live.body.position.z};
    LookOffset const offset = lookEyeOffset(state.spawn.suit_type, pitch);
    return feet +
           Vec3<Length>{offset.forward * std::cos(yaw), offset.forward * std::sin(yaw), offset.up};
}

/// \brief The suit's eye point for its committed look: `eyePointForLook(state,
///   yawFromQuantum(state.live.look.view_yaw), pitchFromQuantum(state.live.look.view_pitch))`.
/// \pre `state.spawn.suit_type` valid.
[[nodiscard]] inline Vec3<Length> eyePoint(PlayerState const& state) {
    return eyePointForLook(state, yawFromQuantum(state.live.look.view_yaw),
                           pitchFromQuantum(state.live.look.view_pitch));
}

/// \brief Below this distance an aim point is too close to the point it is measured from to
///   define a direction.
inline constexpr MilliMeterF64 k_degenerate_aim_from_spawn_mm = 5.0 * mm;

/// \brief How far along the view an agent without an aim point aims (1 km).
inline constexpr MilliMeterF64 k_view_aim_distance_mm = 1'000'000.0 * mm;

/// \brief `aim_target` if present, else `eyePoint(state) + aimDirFromViewAngles(state) *
///   k_view_aim_distance_mm`, rounded to whole mm per axis.
[[nodiscard]] inline Vec3Point<ExactLength> effectiveAimTarget(
    PlayerState const& state, std::optional<Vec3Point<ExactLength>> const& aim_target) {
    if (aim_target.has_value()) return *aim_target;
    Vec3<Length> const point =
        eyePoint(state) + aimDirFromViewAngles(state) * k_view_aim_distance_mm;
    return Vec3Point<ExactLength>{std::llround(point.x.numerical_value_in(mm)) * mm,
                                  std::llround(point.y.numerical_value_in(mm)) * mm,
                                  std::llround(point.z.numerical_value_in(mm)) * mm};
}

/// \brief `point` as a sim length vector (the same three components, exact).
[[nodiscard]] inline Vec3<Length> toLength(Vec3Point<ExactLength> const& point) {
    return Vec3<Length>{point.x, point.y, point.z};
}

/// \brief `point_mm` (untyped whole-world mm, e.g. a renderer's cursor or crosshair pick) as the
///   aim point the controls carry: each component rounded to the nearest whole mm (std::llround,
///   input/keymap.cpp's own rounding of the same point), as a sim length vector.
[[nodiscard]] inline Vec3<Length> roundedAimPoint(Vec3d const& point_mm) {
    return Vec3<Length>{static_cast<double>(std::llround(point_mm.x)) * mm,
                        static_cast<double>(std::llround(point_mm.y)) * mm,
                        static_cast<double>(std::llround(point_mm.z)) * mm};
}

/// \brief An agent's aim for posing and firing: `frame` is the unit direction the suit's firing
///   positions are rigid in, `target` the world point rounds converge on, `large_frame` the unit
///   frame the large carrier's gun is held in when that differs from `frame` (a presentation's
///   ballistic tilt; empty everywhere in the simulation).
struct WeaponAim {
    Vec3<double> frame;
    Vec3<Length> target;
    std::optional<Vec3<double>> large_frame{};
};

namespace detail {

/// \brief `angle_rad` wrapped into (-pi, pi].
[[nodiscard]] inline double wrapAngle(double angle_rad) {
    double const two_pi = 2.0 * std::numbers::pi;
    double wrapped = std::remainder(angle_rad, two_pi);
    if (wrapped <= -std::numbers::pi) wrapped += two_pi;
    return wrapped;
}

/// \brief The yaw (radians) the steep aim band blends a target's heading toward, for the
///   eye-to-target offset `d` (mm): `view_yaw_rad` without a clamp; with a clamp plane of
///   direction yaw `a_s = atan2(clamp->direction.y, clamp->direction.x)`, `a_s` when
///   `d.x * clamp->direction.x + d.y * clamp->direction.y >= 0` and `a_s + pi` otherwise,
///   wrapped into (-pi, pi]: the slice end on the target's side.
/// \pre With a clamp, `clamp->direction` has a non-zero horizontal part (`Slice` keeps it a
///   unit horizontal vector). Its length and `z` do not matter.
/// \detail A `d` with zero horizontal part (target straight above or below) gives `a_s`. The
///   result jumps by pi where the dot product changes sign: the target crossing the vertical
///   plane through the eye perpendicular to the slice. `clamp->origin` is not read. Pure.
[[nodiscard]] inline double steepBlendYaw(Vec3<double> const& d, double view_yaw_rad,
                                          std::optional<Slice> const& clamp) {
    if (!clamp) return view_yaw_rad;
    double const slice_yaw = std::atan2(clamp->direction.y, clamp->direction.x);
    if (d.x * clamp->direction.x + d.y * clamp->direction.y >= 0.0) return slice_yaw;
    return wrapAngle(slice_yaw + std::numbers::pi);
}

/// \brief The steep-band aim frame (see `weaponAim`) for the eye-to-target offset `d` (mm), its
///   elevation `elevation` and the yaw `toward_yaw_rad` the heading blends toward.
/// \pre `d` is non-zero and `|elevation| > k_aim_frame_blend_start` (the domain `weaponAim` calls
///   it on); `elevation` is `atan2(d.z, |d.xy|)`.
/// \detail With `a_t` the azimuth of `d.xy` (`toward_yaw_rad` when `|d.xy| < 1e-9 mm`) and `w =
///   smoothstep(clamp((|elevation| - 75 deg) / 10 deg, 0, 1))` (`smoothstep(x) = 3x^2 - 2x^3`):
///   azimuth `a_t + w * wrap(toward_yaw_rad - a_t)` (`wrap` into (-pi, pi]), elevation
///   `clamp(elevation, -k_aim_frame_max_elevation, k_aim_frame_max_elevation)`, as
///   `aimDirFromYawPitch`. Unit. At `|elevation| >= 85 deg` the azimuth is `toward_yaw_rad` up to
///   rounding. When `toward_yaw_rad` equals `a_t` (mod 2 pi) the azimuth is `a_t` at every
///   elevation. Continuous in `d` except where `wrap` switches arcs (`a_t` exactly opposite
///   `toward_yaw_rad`). Pure.
[[nodiscard]] inline Vec3<double> steepAimFrame(Vec3<double> const& d, double elevation,
                                                double toward_yaw_rad) {
    double const horizontal = std::hypot(d.x, d.y);
    double const target_azimuth = horizontal < 1e-9 ? toward_yaw_rad : std::atan2(d.y, d.x);
    double const x = std::clamp((std::abs(elevation) - k_aim_frame_blend_start) /
                                    (k_aim_frame_blend_end - k_aim_frame_blend_start),
                                0.0, 1.0);
    double const weight = x * x * (3.0 - 2.0 * x);
    double const azimuth = target_azimuth + weight * wrapAngle(toward_yaw_rad - target_azimuth);
    return aimDirFromYawPitch(
        azimuth, std::clamp(elevation, -k_aim_frame_max_elevation, k_aim_frame_max_elevation));
}

}  // namespace detail

/// \brief The aim of `state` toward `target` with view direction `view_dir`, under the clamp
///   plane `clamp` of the world it acts in (none: a free-heading world).
/// \pre `view_dir` is a unit vector; with a clamp, as `detail::steepBlendYaw`.
/// \detail `target` is stored as given. With `d = target - eyePoint(state)` and its elevation
///   `e = atan2(d.z, |d.xy|)`:
///   - `|d| <= k_degenerate_aim_from_spawn_mm`: `frame = view_dir` exactly.
///   - `|e| <= k_aim_frame_blend_start` (75 deg): `frame = normalize(d)`, bit-identical to the
///     previous rule; it does not depend on `view_dir`, and on the view yaw and pitch only through
///     the eye `eyePoint(state)` (at a level look not at all; third person: the mount follows the
///     target direction, not the camera).
///   - steeper: `frame = detail::steepAimFrame(d, e, detail::steepBlendYaw(d, a_v, clamp))` with
///     `a_v = yawFromQuantum(state.live.look.view_yaw)`. Without a clamp this is bit-identical to
///     the rule before the clamp existed: with `a_t` the azimuth of `d.xy` (the view yaw when
///     `|d.xy| < 1e-9 mm`) and `w = smoothstep(clamp((|e| - 75 deg) / (85 deg
///     - 75 deg), 0, 1))` (`smoothstep(x) = 3x^2 - 2x^3`), the azimuth is `a_t + w * wrap(a_v -
///     a_t)` (the shorter arc, `wrap` into (-pi, pi]) and `frame = aimDirFromYawPitch(azimuth,
///     clamp(e, -k_aim_frame_max_elevation, +k_aim_frame_max_elevation))`. So from 85 deg on the
///     heading is the view yaw up to floating-point rounding: a target straight below or above
///     gives heading = `a_v`, elevation -/+89 deg, and `detail::headingBasis(frame)` never takes
///     its fallback. With a clamp, for a target whose `d.xy` is parallel or anti-parallel to the
///     clamp direction (every target in a clamped world, where bodies and aim points lie in the
///     plane), the frame's azimuth is the azimuth of `d.xy` and its heading lies in the plane at
///     every elevation. The facing flips between the two slice ends where the target crosses
///     straight above or below the eye (see `detail::steepBlendYaw`).
///   `view_dir` is read only in the degenerate case (the view yaw comes from `state`). `frame` is
///   always unit and unchanged when the body and the target are translated by the same vector.
///   It is continuous in `target` everywhere (including across 75 and 85 deg of elevation) except
///   for steep targets (`|e| > 75 deg`) whose azimuth is exactly `a_v + pi` (directly behind the
///   view yaw), where `wrap` switches arcs (a heading jump of up to `2 * w * 180 deg`). Neither
///   first person (target on the view ray) nor third person looking down in front of the body
///   produces such a target; a caller that passes no clamp in a clamped world sees the
///   discontinuity behind the slice direction; the sim and the renderers pass the world's
///   plane. For a target on the view ray the target azimuth is the view yaw, so the band changes
///   nothing but the elevation cap. Rounds still fly at `target` (`roundDirection`).
[[nodiscard]] inline WeaponAim weaponAim(PlayerState const& state, Vec3<Length> const& target,
                                         Vec3<double> const& view_dir,
                                         std::optional<Slice> const& clamp = std::nullopt) {
    Vec3<Length> const eye_to_target = target - eyePoint(state);
    if (magnitude(eye_to_target) <= k_degenerate_aim_from_spawn_mm) {
        return WeaponAim{view_dir, target};
    }
    Vec3<double> const d{eye_to_target.x.numerical_value_in(mm),
                         eye_to_target.y.numerical_value_in(mm),
                         eye_to_target.z.numerical_value_in(mm)};
    double const elevation = std::atan2(d.z, std::hypot(d.x, d.y));
    if (std::abs(elevation) <= k_aim_frame_blend_start) {
        return WeaponAim{normalized(eye_to_target), target};
    }
    return WeaponAim{detail::steepAimFrame(
                         d, elevation,
                         detail::steepBlendYaw(d, yawFromQuantum(state.live.look.view_yaw), clamp)),
                     target};
}

/// \brief `weaponAim(state, toLength(effectiveAimTarget(state, state.live.look.aim_target)),
///   aimDirFromViewAngles(state), clamp)`: the aim every viewer poses an agent with.
[[nodiscard]] inline WeaponAim weaponAimOf(PlayerState const& state,
                                           std::optional<Slice> const& clamp = std::nullopt) {
    return weaponAim(state, toLength(effectiveAimTarget(state, state.live.look.aim_target)),
                     aimDirFromViewAngles(state), clamp);
}

/// \brief `aim` with `large_frame` set to the frame the simulation holds the large carrier's gun
///   in for a shot launched toward `launch_aim_point`: `weaponAim(look_state, launch_aim_point,
///   aimDirFromViewAngles(look_state), clamp).frame`. `frame` and `target` are returned as given.
///   Pure.
/// \pre as `weaponAim` (`look_state.spawn.suit_type` valid; with a clamp, as
///   `detail::steepBlendYaw`).
/// \detail `look_state` supplies the eye (`eyePoint(look_state)`: body position and committed
///   look) and the view yaw of the steep band. With the tick's state and `launch_aim_point =
///   toLength(ballisticLaunch(...)->aim_point)`, `muzzlePoint(look_state, result, n)` is the
///   origin `fireLaunchBasis(look_state, aim_point, id)` fires from, within its 1 mm rounding
///   (`n` the low half of `id`), whenever the current slot is the large carrier's. Applies to
///   every suit and weapon; an aim whose current slot is not on the large carrier is posed
///   exactly as without `large_frame`. Translating `look_state`'s body and `launch_aim_point` by
///   the same vector leaves `large_frame` unchanged. A `launch_aim_point` within
///   `k_degenerate_aim_from_spawn_mm` of the eye gives `aimDirFromViewAngles(look_state)`.
[[nodiscard]] inline WeaponAim withLaunchFrame(WeaponAim aim, PlayerState const& look_state,
                                               Vec3<Length> const& launch_aim_point,
                                               std::optional<Slice> const& clamp = std::nullopt) {
    aim.large_frame =
        weaponAim(look_state, launch_aim_point, aimDirFromViewAngles(look_state), clamp).frame;
    return aim;
}

/// \brief The aim of `state` toward `target` under the look `(heading_yaw_rad, view_pitch_rad)`
///   instead of the tick's: `weaponAim(s, target, aimDirFromYawPitch(heading_yaw_rad,
///   view_pitch_rad), clamp)`, where `s` is `state` with `look.view_yaw =
///   yawToQuantum(heading_yaw_rad)`, `look.view_pitch = pitchToQuantum(view_pitch_rad)` (so
///   `weaponAim` measures from the eye of the given look, `eyePoint(s)`) and every other field as
///   given. Presentation only: the 3D renderer poses the own body in first and third person with
///   it, from the frame's mouselook angles and a crosshair point picked on the frame's own camera
///   ray; the simulation never calls it (it aims with `weaponAim` of the tick's state toward the
///   controls' `aim_target`). Pure.
/// \pre `heading_yaw_rad` finite; `|view_pitch_rad| <= pi/2`.
/// \detail `state.look` is never read (`view_pitch` and `aim_target` play no part), so two states
///   that differ only in `look` give the same result. With `v = aimDirFromYawPitch(heading_yaw_rad,
///   view_pitch_rad)`, a target on the view ray from the eye (`target` equal to `e + v * D` with
///   `e = eyePointForLook(state, heading_yaw_rad, view_pitch_rad)`, rounded to whole mm per axis as
///   `roundedAimPoint` does, `D >= 1 m`) gives a `frame` within 2e-3 rad of `v` for every
///   `|view_pitch_rad| <= k_aim_frame_max_elevation`, steep pitches included (the steep band's
///   heading is the given heading, not the tick's `view_yaw`), whatever `state.look` and
///   `state.live.body.position` hold. So a viewmodel drawn from this aim, with the eye and the
///   crosshair point taken from the same frame, sits still relative to that frame's camera however
///   far the sub-tick blend has moved the body; only `D` (the distance to what the crosshair is on)
///   and the look angles move it. Translating `state.live.body.position` and `target` by the same
///   vector leaves `frame` unchanged (up to floating-point rounding) and moves `target` by that
///   vector, as for `weaponAim`. The 2e-3 rad promise for a target on the view ray holds for
///   `clamp` none, and for a clamp whose direction is parallel or anti-parallel to the heading.
/// \todo ISSUE 26-09-29-07 Renderer aim wiring has no unit seam; weaponAimForLook placement
[[nodiscard]] inline WeaponAim weaponAimForLook(PlayerState state, Vec3<Length> const& target,
                                                double heading_yaw_rad, double view_pitch_rad,
                                                std::optional<Slice> const& clamp = std::nullopt) {
    state.live.look.view_yaw = yawToQuantum(heading_yaw_rad);
    state.live.look.view_pitch = pitchToQuantum(view_pitch_rad);
    return weaponAim(state, target, aimDirFromYawPitch(heading_yaw_rad, view_pitch_rad), clamp);
}

/// \brief The direction a round leaving `spawn` flies for `aim` (before any pellet pattern).
/// \detail `normalize(aim.target - spawn)` when `|aim.target - spawn| >
///   k_degenerate_aim_from_spawn_mm` and `dot(aim.target - spawn, aim.frame) > 0`; otherwise
///   `aim.frame` (too close, or behind the spawn along the frame, or exactly perpendicular to it).
///   Always unit. In the first case the ray from `spawn` along the result passes
///   through `aim.target`.
/// \pre `aim.frame` is a unit vector.
[[nodiscard]] inline Vec3<double> roundDirection(Vec3<Length> const& spawn, WeaponAim const& aim) {
    Vec3<Length> const spawn_to_target = aim.target - spawn;
    if (magnitude(spawn_to_target) > k_degenerate_aim_from_spawn_mm &&
        dot(spawn_to_target, aim.frame) > 0.0 * mm) {
        return normalized(spawn_to_target);
    }
    return aim.frame;
}

/// \brief The hold class of the gun in `slot` of a `suit` loadout: `k_arm` for
///   `InventorySlot::k_arm` whatever it holds; otherwise `holdClass(carrierClass(suit, weapons,
///   slot))` -- keyed on the carrier that holds it, not on the weapon's own category: a medium
///   weapon riding the heavy's large carrier is held as `k_large`, a pistol riding the small
///   carrier as `k_small`. An empty slot or the melee slot gives `k_small` (a placeholder: nothing
///   is held there). Pure.
/// \pre `suit` valid; `slot < k_inventory_slot_count`; every entry of `weapons` a valid
///   `weapon::WeaponType`.
[[nodiscard]] constexpr HoldClass holdClassForSlot(suit::SuitType suit, InventorySlot slot,
                                                   SlotWeapons const& weapons) {
    if (slot == InventorySlot::k_arm) return HoldClass::k_arm;
    return holdClass(carrierClass(suit, weapons, slot)).value_or(HoldClass::k_small);
}

/// \brief The frame a gun of hold class `cls` is held in for `aim`: `*aim.large_frame` when it
///   has a value and `cls == HoldClass::k_large`, else `aim.frame`. Pure.
/// \pre `cls != HoldClass::k_count`.
[[nodiscard]] inline Vec3<double> holdAimFrame(WeaponAim const& aim, HoldClass cls) {
    if (cls == HoldClass::k_large && aim.large_frame.has_value()) return *aim.large_frame;
    return aim.frame;
}

namespace detail {

/// \brief A hold table row's frame (modelling/suit/hold_table.hpp) placed for one aim: `pivot` its
///   origin, `right`, `forward` and `up` its unit axes.
struct HoldFrame {
    Vec3<Length> pivot;
    Vec3<double> right;
    Vec3<double> forward;
    Vec3<double> up;
};

/// \brief The hold frame of `state` for the aim frame `aim_frame`: `pivot = feet + (0, 0,
///   shoulder_up) + forward * o.forward + (0, 0, o.up)` with `o = lookHipOffset(suit,
///   lookPose(e).hip_back)`, `e = asin(clamp(aim_frame.z, -1, 1))` (the elevation the hold curve
///   is read at), so the frame moves with the hips of the look-posed body (`feet` the body
///   position, `shoulder_up` of the suit's body proportions: the capsule axis at shoulder
///   height); `right = headingBasis(aim_frame).right`, `forward =
///   headingBasis(aim_frame).horizontal` (the aim heading) and `up = (0, 0, 1)`. Where
///   `lookPose(e).hip_back == 0` the pivot is exactly `feet + (0, 0, shoulder_up)` (the shift is
///   skipped). Reads only `state.spawn.suit_type` and `state.live.body.position`; turning
///   `aim_frame` about the vertical turns the axes with it. Pure.
/// \pre `aim_frame` unit; `state.spawn.suit_type` valid.
[[nodiscard]] inline HoldFrame holdFrame(PlayerState const& state, Vec3<double> const& aim_frame) {
    HeadingBasis const heading = headingBasis(aim_frame);
    Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                            state.live.body.position.z};
    MilliMeterF64 const shoulder_up{
        suitGeometry(state.spawn.suit_type).body_proportions.shoulder_up};
    Vec3<Length> pivot = feet + Vec3<Length>{0.0 * mm, 0.0 * mm, shoulder_up};
    double const hip_back = lookPose(std::asin(std::clamp(aim_frame.z, -1.0, 1.0))).hip_back;
    if (hip_back != 0.0) {
        LookOffset const hip = lookHipOffset(state.spawn.suit_type, hip_back);
        pivot = pivot + heading.horizontal * hip.forward + Vec3<Length>{0.0 * mm, 0.0 * mm, hip.up};
    }
    return HoldFrame{.pivot = pivot,
                     .right = heading.right,
                     .forward = heading.horizontal,
                     .up = Vec3<double>{0.0, 0.0, 1.0}};
}

/// \brief The hold-frame point `offset_mm` (`right`, `forward`, `up` in mm as `x`, `y`, `z`; a
///   `HoldSample`'s `grip_mm` or `elbow_hint_mm`) in the world: `frame.pivot + frame.right *
///   offset_mm.x + frame.forward * offset_mm.y + frame.up * offset_mm.z`. Pure.
[[nodiscard]] inline Vec3<Length> holdFramePoint(HoldFrame const& frame,
                                                 Vec3<double> const& offset_mm) {
    return frame.pivot + frame.right * (offset_mm.x * mm) + frame.forward * (offset_mm.y * mm) +
           frame.up * (offset_mm.z * mm);
}

/// \brief The aim elevation of `aim_frame` in degrees, `asin(clamp(aim_frame.z, -1, 1)) * 180 /
///   pi`: the pitch a hold curve is read at. Pure.
[[nodiscard]] inline double aimElevationDeg(Vec3<double> const& aim_frame) {
    return std::asin(std::clamp(aim_frame.z, -1.0, 1.0)) * (180.0 / std::numbers::pi);
}

}  // namespace detail

/// \brief A held gun: its muzzle anchor (`weaponMuzzleAnchor`'s point) in the world and its basis
///   (`forward` the barrel, `right` and `up` completing a right-handed orthonormal frame).
struct HeldGun {
    Vec3<Length> muzzle_anchor;
    detail::AimBasis basis;
};

namespace detail {

/// \brief The gun `weapon` held on `carrier` by the hold `sample` placed in `frame`: with `g =
///   holdFramePoint(frame, sample.grip_mm)`, the barrel `f = frame.right * b.x + frame.forward *
///   b.y + frame.up * b.z` (`b = sample.barrel`), the basis `B` with `B.forward = f`, `B.right =
///   normalize(cross(f, frame.up))` (horizontal) and `B.up = cross(B.right, f)`, and `c =
///   weaponGripPoint(weapon, carrier)`: `muzzle_anchor = g - B.right * c.right - B.forward *
///   c.forward - B.up * c.up`, `basis = B`. So the gun's contact point `c` sits exactly on `g` and
///   its barrel lies along `f`. Pure.
/// \pre `sample.barrel` unit and not vertical (`|barrel.z| < 1`; every shipped row keeps it
///   within `sin 89` degrees, so the cross product is never degenerate); `frame` a `holdFrame`
///   result.
[[nodiscard]] inline HeldGun heldGunAt(HoldFrame const& frame, HoldSample const& sample,
                                       weapon::WeaponType weapon,
                                       weapon::WeaponCategoryType carrier) {
    Vec3<Length> const grip = holdFramePoint(frame, sample.grip_mm);
    Vec3<double> const barrel = frame.right * sample.barrel.x + frame.forward * sample.barrel.y +
                                frame.up * sample.barrel.z;
    Vec3<double> const right = normalized(cross(barrel, frame.up));
    AimBasis const basis{.forward = barrel, .right = right, .up = cross(right, barrel)};
    FrameOffsetMm const contact = weaponGripPoint(weapon, carrier);
    return HeldGun{.muzzle_anchor = grip - basis.right * MilliMeterF64{contact.right} -
                                    basis.forward * MilliMeterF64{contact.forward} -
                                    basis.up * MilliMeterF64{contact.up},
                   .basis = basis};
}

/// \brief The envelope a held `weapon` is drawn as, in the weapon-box convention
///   (`weaponFrameVec`): `k_grapple_launcher_half_extents` for `k_grapple`, else
///   `weaponBoxHalfExtents(weapon)` (zero for `k_none` and the other arm items). Pure.
[[nodiscard]] inline Vec3<Length> heldGunHalfExtents(weapon::WeaponType weapon) {
    return weaponFrameVec(weapon == weapon::WeaponType::k_grapple ? k_grapple_launcher_half_extents
                                                                  : weaponBoxHalfExtents(weapon));
}

/// \brief The box of `weapon` held as `gun`: axes those of `gun.basis`, `half_extents =
///   heldGunHalfExtents(weapon)`, and the centre such that `center + forward * half_extents.z +
///   right * a.right + up * a.up + forward * a.forward == gun.muzzle_anchor` (`a =
///   weaponMuzzleAnchor(weapon)`; the front-face centre lies `half_extents.z` ahead of the centre).
///   Pure.
[[nodiscard]] inline WeaponBoxPose heldGunBox(HeldGun const& gun, weapon::WeaponType weapon) {
    Vec3<Length> const half_extents = heldGunHalfExtents(weapon);
    FrameOffsetMm const anchor = weaponMuzzleAnchor(weapon);
    AimBasis const& basis = gun.basis;
    Vec3<Length> const center = gun.muzzle_anchor - basis.right * MilliMeterF64{anchor.right} -
                                basis.up * MilliMeterF64{anchor.up} -
                                basis.forward * MilliMeterF64{anchor.forward} -
                                basis.forward * half_extents.z;
    return WeaponBoxPose{center, basis.forward, basis.right, basis.up, half_extents};
}

}  // namespace detail

/// \brief The muzzle anchor of `weapon` held by `cls` for the aim frame `aim_frame`, and the gun's
///   basis.
/// \detail `detail::heldGunAt(H, holdAt(state.spawn.suit_type, cls, aimElevationDeg(aim_frame)),
///   weapon, holdClassCarrier(cls))` with `H = detail::holdFrame(state, aim_frame)`: `grip_world =
///   pivot + H * hold.grip` (`pivot` as `detail::holdFrame` states it (the capsule axis at
///   shoulder height, moved with the hips of the look)), `forward = H * hold.barrel`,
///   the basis `right = normalize(cross(forward, world up))`, `up = cross(right, forward)`, and
///   the anchor `grip_world` minus the basis applied
///   to `weaponGripPoint(weapon, holdClassCarrier(cls))`. Translating the body (and with it any
///   target) translates the result; turning `aim_frame` about the vertical turns it about the
///   vertical through the pivot (the feet); it depends on the aim only through `aim_frame`'s
///   heading and elevation (never on the view or the target). The barrel never reaches vertical
///   (every row keeps `|barrel.up| <= sin 89 degrees`), so the basis' `right` is horizontal at
///   every aim and turns continuously with the pitch: no roll flip at any aim. With `b` the hold
///   row's barrel and `(R, F, U)` the hold frame's right, forward and up, `basis.right =
///   normalize(b.y * R - b.x * F)`: horizontal at every aim, at the angle `atan2(b.x, b.y)` from
///   the hold frame's right (which turns with the aim heading), however close to vertical the
///   barrel is (`|b.z| < 1`). Pure.
/// \pre `aim_frame` unit; `state.spawn.suit_type` valid; `cls != HoldClass::k_count`.
[[nodiscard]] inline HeldGun heldGunMuzzleAnchor(PlayerState const& state,
                                                 Vec3<double> const& aim_frame,
                                                 weapon::WeaponType weapon, HoldClass cls) {
    return detail::heldGunAt(detail::holdFrame(state, aim_frame),
                             holdAt(state.spawn.suit_type, cls, detail::aimElevationDeg(aim_frame)),
                             weapon, holdClassCarrier(cls));
}

/// \brief The world pole point the elbow of the limb holding a `cls` gun bends toward for the aim
///   frame `aim_frame`: `detail::holdFramePoint(detail::holdFrame(state, aim_frame),
///   holdAt(state.spawn.suit_type, cls, detail::aimElevationDeg(aim_frame)).elbow_hint_mm)` (the
///   human right arm's for `k_side_arm`, `k_small` and `k_medium`, the utility arm's for `k_arm`,
///   the large arm's for `k_large`). Moves with the body and turns with the aim heading like
///   `heldGunMuzzleAnchor`. Pure.
/// \pre as `heldGunMuzzleAnchor`.
[[nodiscard]] inline Vec3<Length> holdElbowPole(PlayerState const& state,
                                                Vec3<double> const& aim_frame, HoldClass cls) {
    return detail::holdFramePoint(
        detail::holdFrame(state, aim_frame),
        holdAt(state.spawn.suit_type, cls, detail::aimElevationDeg(aim_frame)).elbow_hint_mm);
}

/// \brief The box of the weapon in `slot` held by its hold class for `aim`: `w` the slot's
///   weapon, `detail::heldGunBox(heldGunMuzzleAnchor(state, holdAimFrame(aim, c), w, c), w)` with
///   `c = holdClassForSlot(state.spawn.suit_type, slot, state.spawn.loadout.weapons)`. Reads `aim`
///   only through `holdAimFrame(aim, c)`: `aim.frame` for every hold class but `k_large`, which
///   reads `aim.large_frame` when set.
/// \pre `holdAimFrame(aim, c)` unit; `slot < k_inventory_slot_count`;
/// `state.spawn.loadout.weapons[slot]` is
///   not `k_none` (for `k_none` the result is finite with zero half extents).
/// \detail `forward` is the hold's barrel (not the round's direction: rounds leave the muzzle
///   toward `aim.target`, `roundDirection`), `right`/`up` complete it as `heldGunMuzzleAnchor`'s
///   basis (`right` horizontal, `up` the world up made orthogonal to the barrel), `half_extents
///   = detail::heldGunHalfExtents(w)` (the launcher's envelope for the grapple), and `center +
///   forward * half_extents.z + right * a.right + up * a.up + forward * a.forward` is the muzzle
///   anchor (`a = weaponMuzzleAnchor(w)`). So the gun's holder contact point
///   (`weaponGripPoint(w, c)`, `c` the hold class's carrier) lies on the hold table's grip, the box
///   does not depend on which muzzle fires next, and `muzzlePoint` is a point of this box. A slot
///   that is not current is posed as if it were (the switch blends read it). Clearance the
///   shipped hold rows keep (animation/weapon_clearance_test): for every suit, every carrier class
///   it has and every weapon that carrier may hold, and the railgun in the arm slot, view yaws 0
///   and 125 degrees, the target 10 m and 1 km out on the view ray, the body at rest (zero
///   velocity), at every view pitch of the contract set (hand-held carriers: -89, -85, -80, ...,
///   85, 89; the large carrier and the arm slot: 0, 5,
///   ..., 45), no point of a weapon part but the trigger box, at any spin, lies strictly inside a
///   part of `posedBodyPartPoses(state, aim, now, bodyMotionTarget(state, aim))` other than the
///   human arm parts (`k_upper_arm`, `k_elbow_joint`, `k_forearm`, `k_hand`). The clearance
///   statement is for an aim without `large_frame`. Pure.
[[nodiscard]] inline WeaponBoxPose firingWeaponPose(PlayerState const& state, WeaponAim const& aim,
                                                    InventorySlot slot) {
    weapon::WeaponType const weapon = state.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
    HoldClass const cls =
        holdClassForSlot(state.spawn.suit_type, slot, state.spawn.loadout.weapons);
    return detail::heldGunBox(heldGunMuzzleAnchor(state, holdAimFrame(aim, cls), weapon, cls),
                              weapon);
}

/// \brief `firingWeaponPose(state, aim, state.live.slots.current)` -- the equipped weapon at its
///   firing position, unaffected by any swap in flight.
/// \pre as `firingWeaponPose` with `slot = state.live.slots.current`.
/// \todo ISSUE 26-09-16-02 Fix stowed/drawn weapon placement and trigger boxes
[[nodiscard]] inline WeaponBoxPose heldWeaponPose(PlayerState const& state, WeaponAim const& aim) {
    return firingWeaponPose(state, aim, static_cast<InventorySlot>(state.live.slots.current));
}

/// \brief Where the current weapon's shot with spawn count `spawned_before` leaves: with `G =
///   heldGunMuzzleAnchor(state, holdAimFrame(aim, c), w, c)` (`c = holdClassForSlot(...)`) of the
///   current slot's weapon `w`, `m = weaponMuzzles(w)[muzzleIndexForShot(w, spawned_before)]` and
///   `a = weaponMuzzleAnchor(w)`: `G.muzzle_anchor + B.right * (m.right - a.right) + B.up * (m.up -
///   a.up) + B.forward * (m.forward - a.forward)` with `B = G.basis` -- the muzzle `m` of the drawn
///   box `heldWeaponPose(state, aim)` (`b.center + b.forward * b.half_extents.z + b.right * m.right
///   + b.up * m.up + b.forward * m.forward`, up to rounding).
/// \detail For a single-muzzle weapon this is the muzzle anchor `G.muzzle_anchor` for every
///   `spawned_before`. For chaingun L and shotgun two consecutive shots leave
///   points `|m1 - m0|` apart along the box's `right`. Reads `aim` only through `holdAimFrame(aim,
///   c)`; the round then flies toward `aim.target` (`roundDirection`).
/// \pre as `heldWeaponPose`; the current weapon fires rounds (not melee, not `k_none`).
[[nodiscard]] inline Vec3<Length> muzzlePoint(PlayerState const& state, WeaponAim const& aim,
                                              std::uint64_t spawned_before) {
    auto const slot = static_cast<InventorySlot>(state.live.slots.current);
    weapon::WeaponType const weapon = state.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
    HoldClass const cls =
        holdClassForSlot(state.spawn.suit_type, slot, state.spawn.loadout.weapons);
    HeldGun const held = heldGunMuzzleAnchor(state, holdAimFrame(aim, cls), weapon, cls);
    FrameOffsetMm const muzzle = weaponMuzzles(weapon)[muzzleIndexForShot(weapon, spawned_before)];
    FrameOffsetMm const anchor = weaponMuzzleAnchor(weapon);
    return held.muzzle_anchor + held.basis.right * MilliMeterF64{muzzle.right - anchor.right} +
           held.basis.up * MilliMeterF64{muzzle.up - anchor.up} +
           held.basis.forward * MilliMeterF64{muzzle.forward - anchor.forward};
}

/// \brief Where a thrown item or flag spawns: `eyePoint(state) + b.right * o.right + b.up * o.up +
///   b.forward * o.forward` with `b = detail::aimBasis(aim_dir,
///   detail::headingBasis(aim_dir).horizontal)` and `o = throwOffset(state.spawn.suit_type)`:
///   rigid about the eye (`|result - eye| == |o|`), following the committed look through
///   `eyePoint` (a point inside the first-person frame, right of and above the view centre, which
///   the utility arm's hand reaches at the end of the throw swing). Translating
///   `state.live.body.position` translates the result by the same vector; for the vertical aims
///   `(0, 0, +-1)` the heading is `headingBasis`'s fallback (world +x) and the result is finite. At
///   least `throwOffset(suit).right` from the vertical line through `eyePoint(state)` for every
///   aim, the straight-up/-down aims included (the aim basis' `right` is always horizontal); that
///   may be inside the capsule radius. The eye lies `lookEyeOffset(suit, pitch).forward` from the
///   capsule axis along the view heading (`eyePointForLook`).
/// \detail The spawn is inside the thrower's capsule on some aims; the round passes through its
///   owner while its age is below `k_owner_collision_grace` (physics/projectile.hpp). The first
///   un-graced step sweeps from the round's position at age `k_owner_collision_grace -
///   k_physics_tick_ns` (its last graced position), and a sweep that starts inside the capsule hits
///   at once. Invariant: for every aim pitch
///   >= -60 degrees, every thrown arm item (every arm throwable that is thrown, not placed; the
///   thrown flag is not covered: a flying flag passes through every agent, physics/flag_step.hpp)
///   is clear of the thrower's capsule (its sphere outside it) at that last graced position, on
///   every suit and yaw, for a thrower standing still in the air. Below -60 degrees the round can
///   still be inside the thrower at its last graced position and then hits its own thrower
///   (measured, not promised).
/// \pre `aim_dir` unit.
/// \todo ISSUE 26-09-29-08 Throw origin inside thrower capsule or solid
/// \todo ISSUE 26-09-07-10 Throw release point and arm swing envelope geometry
/// \todo ISSUE 26-11-16-16 Grenade trail covers the first-person view after a throw
[[nodiscard]] inline Vec3<Length> throwOrigin(PlayerState const& state,
                                              Vec3<double> const& aim_dir) {
    FrameOffsetMm const offset = throwOffset(state.spawn.suit_type);
    detail::AimBasis const basis =
        detail::aimBasis(aim_dir, detail::headingBasis(aim_dir).horizontal);
    return eyePoint(state) + basis.right * MilliMeterF64{offset.right} +
           basis.up * MilliMeterF64{offset.up} + basis.forward * MilliMeterF64{offset.forward};
}

/// \brief The grapple's cast origin and the rope's player end: the launcher's muzzle held on the
///   arm, `heldGunMuzzleAnchor(state, aim_dir, k_grapple, HoldClass::k_arm).muzzle_anchor` (the
///   front-face centre of the launcher held by the arm's hold curve), whatever the arm slot holds.
/// \pre `aim_dir` unit.
[[nodiscard]] inline Vec3<Length> grappleMuzzlePoint(PlayerState const& state,
                                                     Vec3<double> const& aim_dir) {
    return heldGunMuzzleAnchor(state, aim_dir, weapon::WeaponType::k_grapple, HoldClass::k_arm)
        .muzzle_anchor;
}

}  // namespace unbound
