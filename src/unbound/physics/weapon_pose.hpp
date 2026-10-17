#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/types.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/look_rig.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

// The weapon geometry the simulation reads: the eye point, the aim model (an aim frame from the
// eye toward the aim point, and the direction a round flies toward that point), the firing points
// a round, grapple cast or thrown item leaves from (the suit's firing positions in
// //unbound/modelling:suit, turning with the aim about the shoulder line, the hand-held ones
// swinging out in front of the body as the aim steepens), the held weapon box
// pointing from its firing point to the aim point with its muzzles on the drawn barrels, and the
// melee swing frame. Pure, and a function of state (plus a caller-supplied aim) alone -- no camera
// state, no render types -- so the sim and both renderers compute the identical pose from the
// identical inputs. How a weapon is drawn (parts, spin, carrier rests, switch blends, the melee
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
///   degenerate (e.g. a purely vertical `aim_dir`) -- the same fallback `holsteredWeaponPose`
///   applies.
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
///   at `s = s0 / 2`.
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
/// pitchFromQuantum(state.live.look.view_pitch))`
///   -- a remote agent's authoritative aim for every presentation pose.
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
///   lookEyeOffset(state.spawn.suit_type, pitch)` (physics/look_rig.hpp: the eye rigid in the head
///   of the body bent by `lookPose(pitch)`).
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
///   positions are rigid in, `target` the world point rounds converge on.
struct WeaponAim {
    Vec3<double> frame;
    Vec3<Length> target;
};

namespace detail {

/// \brief `angle_rad` wrapped into (-pi, pi].
[[nodiscard]] inline double wrapAngle(double angle_rad) {
    double const two_pi = 2.0 * std::numbers::pi;
    double wrapped = std::remainder(angle_rad, two_pi);
    if (wrapped <= -std::numbers::pi) wrapped += two_pi;
    return wrapped;
}

/// \brief The steep-band aim frame (see `weaponAim`) for the eye-to-target offset `d` (mm),
///   its elevation `elevation` and the view yaw `view_yaw_rad`.
/// \pre `d` is non-zero and `|elevation| > k_aim_frame_blend_start` (the domain `weaponAim` calls
///   it on).
/// \detail With `a_t` the azimuth of `d.xy` (`view_yaw_rad` when `|d.xy| < 1e-9 mm`), the
///   azimuth is `a_t + w * wrap(view_yaw_rad - a_t)` with `w = smoothstep(clamp((|elevation| - 75
///   deg) / 10 deg, 0, 1))`; the elevation is clamped to `+/-k_aim_frame_max_elevation`.
[[nodiscard]] inline Vec3<double> steepAimFrame(Vec3<double> const& d, double elevation,
                                                double view_yaw_rad) {
    double const horizontal = std::hypot(d.x, d.y);
    double const target_azimuth = horizontal < 1e-9 ? view_yaw_rad : std::atan2(d.y, d.x);
    double const x = std::clamp((std::abs(elevation) - k_aim_frame_blend_start) /
                                    (k_aim_frame_blend_end - k_aim_frame_blend_start),
                                0.0, 1.0);
    double const weight = x * x * (3.0 - 2.0 * x);
    double const azimuth = target_azimuth + weight * wrapAngle(view_yaw_rad - target_azimuth);
    return aimDirFromYawPitch(
        azimuth, std::clamp(elevation, -k_aim_frame_max_elevation, k_aim_frame_max_elevation));
}

}  // namespace detail

/// \brief The aim of `state` toward `target` with view direction `view_dir`.
/// \pre `view_dir` is a unit vector.
/// \detail `target` is stored as given. With `d = target - eyePoint(state)` and its elevation
///   `e = atan2(d.z, |d.xy|)`:
///   - `|d| <= k_degenerate_aim_from_spawn_mm`: `frame = view_dir` exactly.
///   - `|e| <= k_aim_frame_blend_start` (75 deg): `frame = normalize(d)`, bit-identical to the
///     previous rule; it does not depend on `view_dir`, and on the view yaw and pitch only through
///     the eye `eyePoint(state)` (at a level look not at all; third person: the mount follows the
///     target direction, not the camera).
///   - steeper: with `a_t` the azimuth of `d.xy` (the view yaw when `|d.xy| < 1e-9 mm`), `a_v =
///     yawFromQuantum(state.live.look.view_yaw)` and `w = smoothstep(clamp((|e| - 75 deg) / (85 deg
///     - 75 deg), 0, 1))` (`smoothstep(x) = 3x^2 - 2x^3`), the azimuth is `a_t + w * wrap(a_v -
///     a_t)` (the shorter arc, `wrap` into (-pi, pi]) and `frame = aimDirFromYawPitch(azimuth,
///     clamp(e, -k_aim_frame_max_elevation, +k_aim_frame_max_elevation))`. So from 85 deg on the
///     heading is the view yaw up to floating-point rounding: a target straight below or above
///     gives heading = `a_v`, elevation -/+89 deg, and `detail::headingBasis(frame)` never takes
///     its fallback.
///   `view_dir` is read only in the degenerate case (the view yaw comes from `state`). `frame` is
///   always unit and unchanged when the body and the target are translated by the same vector.
///   It is continuous in `target` everywhere (including across 75 and 85 deg of elevation) except
///   for steep targets (`|e| > 75 deg`) whose azimuth is exactly `a_v + pi` (directly behind the
///   view yaw), where `wrap` switches arcs (a heading jump of up to `2 * w * 180 deg`). Neither
///   first person (target on the view ray) nor third person looking down in front of the body
///   produces such a target; side view, whose view yaw is always the slice direction, does when
///   the cursor is steeply up or down on the side behind that direction. For a target on the view
///   ray the target azimuth is the view yaw, so the band changes nothing but the elevation cap.
///   Rounds still fly at `target` (`roundDirection`).
[[nodiscard]] inline WeaponAim weaponAim(PlayerState const& state, Vec3<Length> const& target,
                                         Vec3<double> const& view_dir) {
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
    return WeaponAim{detail::steepAimFrame(d, elevation, yawFromQuantum(state.live.look.view_yaw)),
                     target};
}

/// \brief `weaponAim(state, toLength(effectiveAimTarget(state, state.live.look.aim_target)),
///   aimDirFromViewAngles(state))` -- the aim every viewer poses a remote agent with.
[[nodiscard]] inline WeaponAim weaponAimOf(PlayerState const& state) {
    return weaponAim(state, toLength(effectiveAimTarget(state, state.live.look.aim_target)),
                     aimDirFromViewAngles(state));
}

/// \brief The aim of `state` toward `target` under the look `(heading_yaw_rad, view_pitch_rad)`
///   instead of the tick's: `weaponAim(s, target, aimDirFromYawPitch(heading_yaw_rad,
///   view_pitch_rad))`, where `s` is `state` with `look.view_yaw = yawToQuantum(heading_yaw_rad)`,
///   `look.view_pitch = pitchToQuantum(view_pitch_rad)` (so `weaponAim` measures from the eye of
///   the given look, `eyePoint(s)`) and every other field as given. Presentation only: the 3D
///   renderer poses the own body in first and third person with it, from the frame's mouselook
///   angles and a crosshair point picked on the frame's own camera ray; the simulation never calls
///   it (it aims with `weaponAim` of the tick's state toward the controls' `aim_target`). Pure.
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
///   vector, as for `weaponAim`.
/// \todo ISSUE 26-09-29-07 Renderer aim wiring has no unit seam; weaponAimForLook placement
[[nodiscard]] inline WeaponAim weaponAimForLook(PlayerState state, Vec3<Length> const& target,
                                                double heading_yaw_rad, double view_pitch_rad) {
    state.live.look.view_yaw = yawToQuantum(heading_yaw_rad);
    state.live.look.view_pitch = pitchToQuantum(view_pitch_rad);
    return weaponAim(state, target, aimDirFromYawPitch(heading_yaw_rad, view_pitch_rad));
}

/// \brief The direction a round leaving `spawn` flies for `aim` (before any pellet pattern).
/// \detail `normalize(aim.target - spawn)` when `|aim.target - spawn| >
///   k_degenerate_aim_from_spawn_mm` and `dot(aim.target - spawn, aim.frame) > 0`; otherwise
///   `aim.frame` (too close, or behind the spawn along the frame, or exactly perpendicular to it).
///   Always unit. In the first case the ray from `spawn` along the result passes through
///   `aim.target`.
/// \pre `aim.frame` is a unit vector.
[[nodiscard]] inline Vec3<double> roundDirection(Vec3<Length> const& spawn, WeaponAim const& aim) {
    Vec3<Length> const spawn_to_target = aim.target - spawn;
    if (magnitude(spawn_to_target) > k_degenerate_aim_from_spawn_mm &&
        dot(spawn_to_target, aim.frame) > 0.0 * mm) {
        return normalized(spawn_to_target);
    }
    return aim.frame;
}

/// \brief The firing mount of the weapon in `slot` of a `suit` loadout: `k_right_shoulder` for
///   `InventorySlot::k_arm` whatever it holds; otherwise `firingMount(carrierClass(suit, weapons,
///   slot))` -- keyed on the carrier that holds it, not on the weapon's own category: a medium
///   weapon riding the heavy's large carrier fires from the left shoulder, a pistol riding the
///   small carrier fires from `k_hand`. An empty slot or the melee slot gives `k_hand`
///   (`firingMount`'s placeholder).
/// \pre `suit` valid; `slot < k_inventory_slot_count`; every entry of `weapons` a valid
///   `weapon::WeaponType`.
[[nodiscard]] constexpr FiringMount firingMountForSlot(suit::SuitType suit, InventorySlot slot,
                                                       SlotWeapons const& weapons) {
    if (slot == InventorySlot::k_arm) return FiringMount::k_right_shoulder;
    return firingMount(carrierClass(suit, weapons, slot));
}

namespace detail {

/// \brief The mount point for feet `feet`, aim `aim_dir`, offset `offset` (aim frame), eye height
///   `eye_height`, shoulder height `shoulder_up` and steep standoff `steep`: `pivot +
///   b.right*offset.right + b.up*(offset.up + eye_height - shoulder_up) + b.forward*offset.forward
///   + h.horizontal * S * aim_dir.z^2` with `pivot = feet + (0, 0, shoulder_up)`, `h =
///   headingBasis(aim_dir)`, `b = aimBasis(aim_dir, h.horizontal)` and `S = steep.up` when
///   `aim_dir.z >= 0`, else `steep.down`. Exactly `firingPoint`'s non-throw formula (`firingPoint`
///   calls it, so the two are bit-identical). Pure.
/// \pre `aim_dir` unit.
[[nodiscard]] inline Vec3<Length> mountPoint(Vec3<Length> const& feet, Vec3<double> const& aim_dir,
                                             FrameOffsetMm offset, MilliMeterF64 eye_height,
                                             MilliMeterF64 shoulder_up, SteepStandoff steep) {
    HeadingBasis const heading = headingBasis(aim_dir);
    AimBasis const basis = aimBasis(aim_dir, heading.horizontal);
    MilliMeterF64 const eye_above_shoulder = eye_height - shoulder_up;
    Vec3<Length> const pivot = feet + Vec3<Length>{0.0 * mm, 0.0 * mm, shoulder_up};
    MilliMeterF64 const standoff{aim_dir.z >= 0.0 ? steep.up : steep.down};
    return pivot + basis.right * MilliMeterF64{offset.right} +
           basis.up * (MilliMeterF64{offset.up} + eye_above_shoulder) +
           basis.forward * MilliMeterF64{offset.forward} +
           heading.horizontal * (standoff * (aim_dir.z * aim_dir.z));
}

/// \brief The box of weapon `w` whose muzzle anchor sits on `firing` for `aim`: `forward =
///   roundDirection(firing, aim)`, `right`/`up` those of `aimBasis(forward,
///   headingBasis(aim.frame).horizontal)`, `half_extents = weaponFrameVec(weaponBoxHalfExtents(w))`
///   and the centre such that `center + forward * half_extents.z + right * a.right + up * a.up +
///   forward * a.forward == firing` (`a = weaponMuzzleAnchor(w)`). Exactly `firingWeaponPose`'s
///   construction after its firing point (it calls this; bit-identical). Pure.
/// \pre `aim.frame` unit.
[[nodiscard]] inline WeaponBoxPose weaponPoseAt(Vec3<Length> const& firing, WeaponAim const& aim,
                                                weapon::WeaponType w) {
    AimBasis const basis =
        aimBasis(roundDirection(firing, aim), headingBasis(aim.frame).horizontal);
    Vec3<Length> const half_extents = weaponFrameVec(weaponBoxHalfExtents(w));
    FrameOffsetMm const anchor = weaponMuzzleAnchor(w);
    Vec3<Length> const center =
        firing - basis.right * MilliMeterF64{anchor.right} - basis.up * MilliMeterF64{anchor.up} -
        basis.forward * MilliMeterF64{anchor.forward} - basis.forward * half_extents.z;
    return WeaponBoxPose{center, basis.forward, basis.right, basis.up, half_extents};
}

/// \brief The grapple launcher's box with its muzzle end on `firing`: a
///   `weaponFrameVec(k_grapple_launcher_half_extents)` box, `forward = roundDirection(firing,
///   aim)`, `right`/`up` those of `aimBasis(forward, headingBasis(aim.frame).horizontal)`, `center
///   = firing - forward * half_extents.z`. The factored body of animation's
///   `detail::grappleLauncherHeldPose` (bit-identical). Pure.
/// \pre `aim.frame` unit.
[[nodiscard]] inline WeaponBoxPose grappleBoxAt(Vec3<Length> const& firing, WeaponAim const& aim) {
    Vec3<Length> const half_extents = weaponFrameVec(k_grapple_launcher_half_extents);
    AimBasis const basis =
        aimBasis(roundDirection(firing, aim), headingBasis(aim.frame).horizontal);
    Vec3<Length> const center = firing - basis.forward * half_extents.z;
    return WeaponBoxPose{center, basis.forward, basis.right, basis.up, half_extents};
}

}  // namespace detail

/// \brief The world point a round, cast or throw of `state`'s suit leaves from at `mount`.
///   `k_throw`: `eyePoint(state) + b.right*o.right + b.up*o.up + b.forward*o.forward`. Every other
///   mount: `pivot + b.right*o.right + b.up*(o.up + e - s) + b.forward*o.forward + h.horizontal *
///   S * aim_dir.z^2` with `pivot = feet + (0, 0, s)`, `h = detail::headingBasis(aim_dir)`, `T =
///   lookSteepStandoff(state.spawn.suit_type, mount)` (physics/look_rig.hpp) and `S = T.up` when
///   `aim_dir.z >= 0`, else `T.down` (mm). `T.down` clears the body bent by `lookPose` at a
///   vertical downward look (`lookSteepStandoff`). Here `b = detail::aimBasis(aim_dir,
///   h.horizontal)`, `o = firingOffset(state.spawn.suit_type, mount)`, `e =
///   eyeHeightMm(state.spawn.suit_type)`, `s =
///   suitGeometry(state.spawn.suit_type).body_proportions.shoulder_up`.
/// \pre `aim_dir` unit; `mount != FiringMount::k_count`; `state.spawn.suit_type` valid.
/// \detail For a level aim (`aim_dir.z == 0`) the standoff term is zero: every mount gives exactly
///   the point it gave without it (for the aim `(1, 0, 0)`: `feet + (o.forward, -o.right, o.up +
///   e)`: the non-throw offsets are laid out from the rest eye height on the capsule axis, while
///   the eye itself rests `eyeRestPoint(...).forward` ahead of it; the
///   throw offset is relative to the eye, `derivedThrowOffset`).
///   The standoff term (a hand-held gun swings out
///   in front of the body as the aim steepens) is zero with zero slope at level, `S / 4` at 30
///   degrees, `S / 2` at 45 degrees and `S` at a vertical aim; the blend factor is the plain square
///   of `aim_dir.z` and `k_steep_aim_margin` is 20 mm. The point is continuous in `aim_dir`,
///   including through level (where `S` switches between `T.up` and `T.down` while its factor is
///   zero), wherever `b` and `h` are (every aim with a horizontal part longer than 1e-6). With `F`
///   the result and `Q = F - h.horizontal * S * aim_dir.z^2`: for every non-throw mount `Q` turns
///   about the horizontal line through both shoulder joint centres (`(+-shoulder_half_width, 0,
///   shoulder_up)` in the body frame): for two aims of the same yaw whose `|aim_dir.z| <=
///   k_weapon_pose_near_vertical_dot` (pitches within about +-87 degrees, where `b.right` is
///   horizontal), the distance from either shoulder joint centre to `Q` is the same (the mount
///   without its standoff turns about the shoulder line). For the mounts with a zero standoff
///   (`k_left_shoulder`, `k_right_shoulder`) `F == Q` exactly, the point they gave before the
///   standoff existed. `k_throw` has no standoff and is rigid about the eye (`|result - eye| ==
///   |o|`). At the vertical aim `(0, 0, -1)` the point lies `lift + T.down` in front of the capsule
///   axis along `h.horizontal`, and at `(0, 0, 1)` `T.up - lift`, with `lift = o.up + e - s` (the
///   heading being `headingBasis`'s fallback, world +x, there); for the hand and sidearm mounts
///   that is at least `L.chest_front + clear` and `max(L.chest_front, L.head_front) + clear`
///   (`clear = steepAimClear(h)` of `lookSteepStandoff`, `L = bodyLandmarks(body_proportions)`),
///   and at `(0, 0, -1)` also at least `max(F_head, F_chest) + clear` (`lookSteepStandoff`'s
///   forward reach of the bent head and chest). `k_throw` moves with `eyePoint(state)`, which
///   follows the committed look (`eyePointForLook`); the other mounts read only the rest eye height
///   `e`. Translating `state.live.body.position` translates the result by the same vector.
///   `b.right` is horizontal and the heading's right for every aim with a horizontal part
///   (including aims steeper than about 87 degrees, e.g. the 89 degree aim-frame cap), so the point
///   turns with the aim's yaw alike at every yaw (rotating the aim about the vertical rotates the
///   point about the vertical through the feet); for the vertical aims `(0, 0, +-1)` `b.right` is
///   world -y (the `headingBasis` fallback heading +x) and the result is finite.
/// \todo ISSUE 26-09-28-01 Chaingun L and shoulder weapons block first-person view
/// \todo ISSUE 26-09-28-12 Held weapon box vs chest and forearm; insets
/// \todo ISSUE 26-09-16-11 Round spawn point and aim offset
[[nodiscard]] inline Vec3<Length> firingPoint(PlayerState const& state, Vec3<double> const& aim_dir,
                                              FiringMount mount) {
    FrameOffsetMm const offset = firingOffset(state.spawn.suit_type, mount);
    if (mount == FiringMount::k_throw) {
        detail::AimBasis const basis =
            detail::aimBasis(aim_dir, detail::headingBasis(aim_dir).horizontal);
        return eyePoint(state) + basis.right * MilliMeterF64{offset.right} +
               basis.up * MilliMeterF64{offset.up} + basis.forward * MilliMeterF64{offset.forward};
    }
    Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                            state.live.body.position.z};
    return detail::mountPoint(
        feet, aim_dir, offset, eyeHeightMm(state.spawn.suit_type),
        MilliMeterF64{suitGeometry(state.spawn.suit_type).body_proportions.shoulder_up},
        lookSteepStandoff(state.spawn.suit_type, mount));
}

/// \brief The box of the weapon in `slot` held at its firing position for `aim`.
/// \pre `aim.frame` unit; `slot < k_inventory_slot_count`; `state.spawn.loadout.weapons[slot]` is
/// not
///   `k_none` (for `k_none` the result is finite with zero half extents).
/// \detail With `w` the weapon, `F = firingPoint(state, aim.frame,
///   firingMountForSlot(state.spawn.suit_type, slot, state.spawn.loadout.weapons))`, `a =
///   weaponMuzzleAnchor(w)`:
///   - `forward = roundDirection(F, aim)`; `right`/`up` = `detail::aimBasis(forward,
///     detail::headingBasis(aim.frame).horizontal)`'s (identical to `detail::aimBasis(forward)`
///     unless the barrel is within about 2.6 degrees of vertical; there the box's roll follows the
///     aim frame's heading, the view yaw for steep aims, the same way at every yaw);
///     `half_extents = weaponFrameVec(weaponBoxHalfExtents(w))`;
///   - `center + forward * half_extents.z + right * a.right + up * a.up + forward * a.forward
///     == F` (the anchor sits on the firing position).
///   Hence the box does not depend on which muzzle fires next, and for a single-muzzle weapon the
///   round of `muzzlePoint` flies exactly along `forward`.
///   Clearance contract: for every suit and every carrier class `c` of
///   `k_side_arm`, `k_small` and `k_medium` that suit has (per `suit::describe(suit).capacity`),
///   every weapon `w` whose category ranks `<= c`, held at the mount `firingMount(c)` -- in a
///   loadout where `carrierClass` returns `c` for `w`'s slot -- at every view pitch in [-89, +89]
///   degrees with the target on the view ray at least 10 m from the eye (`aim = weaponAim(state,
///   eye + view * d, view)`): no point of any part of `weaponPartPoses(pose, w, spin, 0, 0, c)`
///   at any `spin`, except its trigger box when engaged (the last part when `weaponTriggerBox(w,
///   c)` is engaged; it sits in the fist), lies strictly inside any part of `bodyPartPoses(state,
///   aim.frame)` other than the arm parts that hold the weapon (the kinds `k_upper_arm`,
///   `k_elbow_joint`, `k_forearm` and `k_hand`) -- each part's solid as `bodyPartOutsideMm`
///   (modelling/suit/body_solid.hpp) defines it. For `c =
///   k_large` (where the suit has it, every `k_large` weapon) and `c = k_arm` (the railgun) the
///   same holds at view pitches in [0, +45] degrees; there the gun's rail
///   (`weaponRail(w, c)`, the last part) is not excepted and clears the body like every other
///   part.
///   Reach contract:
///   for every suit, carrier class `c` and weapon `w` as in the clearance contract's hand-held
///   part, except the ball launcher (a development tool that never blocks; outside this
///   contract), with the target 10 m out on the view ray and `state.live.look.view_yaw` the view's
///   yaw (first and third person; side view with the target behind its view yaw is not covered),
///   the right wrist target the animation package's `humanArmPoses` derives from this pose for the
///   right hand's grip (the palm point on the grip, moved back along `pose.forward` by the suit
///   hand's wrist-to-palm distance) lies within `k_hold_reach_fraction` of `upper_arm_length +
///   forearm_length` from the right shoulder of the body posed by the animation package's body
///   motion (`bodyMotionTarget`: standing, walking, skiing, airborne, crouching, the torso bending
///   and leaning with the look, physics/look_rig.hpp), so the right hand holds the grip, at every
///   view pitch up to the gun's grip top (`gripPitchTop`, modelling/suit/steady_pitch.hpp, searched
///   against the animation package's held-arm model, `heldArmReport` on its full set). Above the
///   top (looking steeply up, the torso leaning back, the grip leaving comfortable reach) the
///   animation package's settled hold eases the right hand off the grip toward its resting pose and
///   keeps it off up to +89 degrees (`settledHoldArms`' eased grip): the hand may leave the gun,
///   but no arm passes through it. The upright body (the zero motion, the `body_motion = off`
///   graphics setting) is not covered: there the grip also leaves comfortable reach looking steeply
///   down (the medium's and the heavy's chaingun M near -89 degrees), and the right arm stretches
///   toward it. The hand and sidearm mounts start from the search's output (tools/arm_layout
///   `search --hands`, the right arm of that model); the rows differ from that output where the
///   airborne gun clearance above (no gun enters the body leaning in flight) or the view ray below
///   requires it (the light's side-arm and the medium's hand mount sit further right, the medium's
///   and the heavy's hand mount higher). View ray (measured, not promised): standing (the drawn
///   body of `bodyMotionTarget`), view yaws 0, 37 and 200 degrees, every whole view pitch and both
///   quarter turns, the target 10 m and 1 km out on the view ray, the ray from `eyePoint(state)`
///   along the view sampled every 5 mm to 3 m: every hand-held gun's box stays off the ray except
///   the impalers and the ball launcher, whose box the ray crosses over these view pitches: light,
///   impaler S and EX S on the small carrier -90..+34, ball launcher on the side-arm carrier
///   -90..+28; medium, impaler S and EX S on the small and medium carriers -90..+27, impaler M and
///   EX M -90..+37; heavy, impaler M and EX M -89..+29.
/// \todo ISSUE 26-09-30-18 Weapon pose and suit geometry doc bounds
/// \todo ISSUE 26-10-01-10 firingWeaponPose rolls the held gun about its barrel below -87 degrees
/// \todo ISSUE 26-10-01-11 Body motion promises fail in specific cases
[[nodiscard]] inline WeaponBoxPose firingWeaponPose(PlayerState const& state, WeaponAim const& aim,
                                                    InventorySlot slot) {
    weapon::WeaponType const weapon = state.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
    Vec3<Length> const firing =
        firingPoint(state, aim.frame,
                    firingMountForSlot(state.spawn.suit_type, slot, state.spawn.loadout.weapons));
    return detail::weaponPoseAt(firing, aim, weapon);
}

/// \brief `firingWeaponPose(state, aim, state.live.slots.current)` -- the equipped weapon at its
///   firing position, unaffected by any swap in flight.
/// \pre as `firingWeaponPose` with `slot = state.live.slots.current`.
/// \todo ISSUE 26-09-16-02 Fix stowed/drawn weapon placement and trigger boxes
/// \todo ISSUE 26-09-19-04 Decide: idle railgun tip sits above the capsule top
[[nodiscard]] inline WeaponBoxPose heldWeaponPose(PlayerState const& state, WeaponAim const& aim) {
    return firingWeaponPose(state, aim, static_cast<InventorySlot>(state.live.slots.current));
}

/// \brief Where the current weapon's shot with spawn count `spawned_before` leaves: with `b =
///   heldWeaponPose(state, aim)`, `m = weaponMuzzles(w)[muzzleIndexForShot(w, spawned_before)]`
///   and `a = weaponMuzzleAnchor(w)`: `b.center + b.forward * b.half_extents.z + b.right *
///   m.right + b.up * m.up + b.forward * m.forward` -- a point of the drawn box, computed as
///   `firingPoint(...) + b.right * (m.right - a.right) + b.up * (m.up - a.up) + b.forward *
///   (m.forward - a.forward)`.
/// \detail For a single-muzzle weapon this is exactly the firing position of the current slot's
///   mount for every `spawned_before`. For chaingun L and shotgun two consecutive shots leave
///   points `|m1 - m0|` apart along `b.right`.
/// \pre as `heldWeaponPose`; the current weapon fires rounds (not melee, not `k_none`).
[[nodiscard]] inline Vec3<Length> muzzlePoint(PlayerState const& state, WeaponAim const& aim,
                                              std::uint64_t spawned_before) {
    auto const slot = static_cast<InventorySlot>(state.live.slots.current);
    weapon::WeaponType const weapon = state.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
    Vec3<Length> const firing =
        firingPoint(state, aim.frame,
                    firingMountForSlot(state.spawn.suit_type, slot, state.spawn.loadout.weapons));
    detail::AimBasis const basis =
        detail::aimBasis(roundDirection(firing, aim), detail::headingBasis(aim.frame).horizontal);
    FrameOffsetMm const muzzle = weaponMuzzles(weapon)[muzzleIndexForShot(weapon, spawned_before)];
    FrameOffsetMm const anchor = weaponMuzzleAnchor(weapon);
    return firing + basis.right * MilliMeterF64{muzzle.right - anchor.right} +
           basis.up * MilliMeterF64{muzzle.up - anchor.up} +
           basis.forward * MilliMeterF64{muzzle.forward - anchor.forward};
}

/// \brief Where a thrown item or flag spawns: `firingPoint(state, aim_dir, FiringMount::k_throw)`
///   (the utility arm's fling-end tip: at level aim `derivedArmReleaseOffset(l)` from the arm root,
///   above and to the right of the head). At least
///   `firingOffset(suit, k_throw).right` from the vertical line through `eyePoint(state)` for every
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
///   every suit and yaw, for a thrower standing still in the air. Below -60 degrees it is
///   measured, not promised (yaw sampled in 15-degree steps, the
///   thrower's look along the aim so the eye is that look's): the round is still inside at its
///   last graced position for pitches -87..-82 on the light, -86..-83 on the medium and -89..-81
///   on the heavy, at worst 47.4 (pitch -83), 18.5 (-84) and 89.5 mm (-83) deep, and then hits its
///   own thrower on the first un-graced step.
/// \pre `aim_dir` unit.
/// \todo ISSUE 26-09-29-08 Throw origin inside thrower capsule or solid
/// \todo ISSUE 26-09-07-10 Throw release point and arm swing envelope geometry
[[nodiscard]] inline Vec3<Length> throwOrigin(PlayerState const& state,
                                              Vec3<double> const& aim_dir) {
    return firingPoint(state, aim_dir, FiringMount::k_throw);
}

/// \brief The grapple's cast origin and the rope's player end:
///   `firingPoint(state, aim_dir, FiringMount::k_right_shoulder)`, whatever the arm slot holds.
/// \pre `aim_dir` unit.
[[nodiscard]] inline Vec3<Length> grappleMuzzlePoint(PlayerState const& state,
                                                     Vec3<double> const& aim_dir) {
    return firingPoint(state, aim_dir, FiringMount::k_right_shoulder);
}

}  // namespace unbound
