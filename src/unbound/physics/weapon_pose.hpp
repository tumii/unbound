#pragma once

#include <cmath>
#include <cstddef>
#include <optional>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

// The weapon geometry the simulation reads: the eye point, the firing points a round, grapple cast
// or thrown item leaves from (the suit's firing positions in //unbound/modelling:suit, rigid in
// the aim frame), the held weapon box aligned to its firing point, and the melee swing frame.
// Pure, and a function of state (plus a caller-supplied aim direction) alone -- no camera state,
// no render types -- so the sim and both renderers compute the identical pose from the identical
// inputs. How a weapon is drawn (parts, spin, idle positions, switch blends, the melee blade)
// lives in pose/weapon_motion.hpp.
namespace unbound {

/// \brief One weapon box in world space: an orthonormal basis (`forward`/`right`/`up`, unit
///   vectors, either handedness -- see `EntityRenderer::addOrientedBox`) plus its half extents
///   along that basis (`half_extents.x` along `right` = half width, `.y` along `up` = half
///   height, `.z` along `forward` = half length).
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
/// \detail Falls back to world +x for `right` when `aim_dir` is within
///   `k_weapon_pose_near_vertical_dot` of vertical (`cross(aim_dir, world_up)` would otherwise be
///   too short to normalize).
inline AimBasis aimBasis(Vec3<double> const& aim_dir) {
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    bool const near_vertical = std::abs(aim_dir.z) > k_weapon_pose_near_vertical_dot;
    Vec3<double> const right =
        near_vertical ? Vec3<double>{1.0, 0.0, 0.0} : normalized(cross(aim_dir, world_up));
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
///   used to apply directly.
inline HeadingBasis headingBasis(Vec3<double> const& aim_dir) {
    Vec3<double> const horizontal_raw{aim_dir.x, aim_dir.y, 0.0};
    Vec3<double> const horizontal = dot(horizontal_raw, horizontal_raw) > 1e-12
                                        ? normalized(horizontal_raw)
                                        : Vec3<double>{1.0, 0.0, 0.0};
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    Vec3<double> const side_right = normalized(cross(horizontal, world_up));
    return {world_up, side_right, -horizontal, horizontal};
}

/// \brief The wielder's horizontal left at yaw \p yaw_rad: perpendicular to both the horizontal
///   heading `(cos yaw, sin yaw, 0)` and world up, unit length, independent of pitch -- the melee
///   swing plane's in-plane "sideways" axis (PLAN-night7-melee-pitch).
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

/// \brief `aimDirFromYawPitch(yawFromQuantum(state.look.view_yaw),
/// pitchFromQuantum(state.look.view_pitch))`
///   -- a remote agent's authoritative aim for every presentation pose.
[[nodiscard]] inline Vec3<double> aimDirFromViewAngles(PlayerState const& state) {
    return aimDirFromYawPitch(yawFromQuantum(state.look.view_yaw),
                              pitchFromQuantum(state.look.view_pitch));
}

/// \brief Unit direction of the melee swing at sweep angle \p sweep_rad (0 = centre of the arc,
///   positive = toward the wielder's left), for a swing latched at (\p yaw_rad, \p pitch_rad).
/// \detail The swing plane contains the latched aim direction `f = aimDirFromYawPitch(yaw_rad,
///   pitch_rad)` and the wielder's horizontal left vector `l = detail::meleeSwingLeft(yaw_rad)`;
///   the result is `cos(sweep_rad) * f + sin(sweep_rad) * l`. With `pitch_rad == 0` this is
///   exactly the old horizontal fan: `(cos(yaw_rad + sweep_rad), sin(yaw_rad + sweep_rad), 0)`.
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

/// \brief The suit's eye point: `feet + (0, 0, eyeHeightMm(state.suit_type))`.
[[nodiscard]] inline Vec3<Length> eyePoint(PlayerState const& state) {
    Vec3<Length> const feet{state.body.position.x, state.body.position.y, state.body.position.z};
    return feet + Vec3<Length>{0.0 * mm, 0.0 * mm, eyeHeightMm(state.suit_type)};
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

/// \brief The firing mount of the weapon in `slot`: `FiringMount::k_right_shoulder` for
///   `InventorySlot::k_arm` whatever it holds, otherwise
///   `firingMount(weapon::describe(weapons[slot]).category)` (//unbound/modelling:suit). Keys on
///   the weapon's own catalogue category, not on the numbered position: a large weapon in
///   `k_weapon_1` fires from the left shoulder.
/// \pre `slot < k_inventory_slot_count`.
[[nodiscard]] constexpr FiringMount firingMountForSlot(InventorySlot slot,
                                                       SlotWeapons const& weapons) {
    if (slot == InventorySlot::k_arm) return FiringMount::k_right_shoulder;
    return firingMount(weapon::describe(weapons[static_cast<std::size_t>(slot)]).category);
}

/// \brief The world point a round, cast or throw of `state`'s suit leaves from at `mount`:
///   `eyePoint(state) + b.right * o.right + b.up * o.up + b.forward * o.forward`, with
///   `b = detail::aimBasis(aim_dir)` and `o = firingOffset(state.suit_type, mount)`.
/// \pre `aim_dir` is a unit vector; `mount != FiringMount::k_count`; `state.suit_type` valid.
/// \detail Rigid in the aim frame: `|firingPoint - eyePoint| == |o|` for every aim whose basis is
///   orthonormal, i.e. every aim with `|aim_dir.z| <= k_weapon_pose_near_vertical_dot` and the
///   exactly vertical aims `(0, 0, +-1)`; translating `state.body.position` translates the result
///   by the same vector; for a level aim along world +x the result is
///   `eye + (o.forward, -o.right, o.up)`. Near-vertical aims use `aimBasis`' world +x fallback for
///   `right`; strictly inside the near-vertical band (`k_weapon_pose_near_vertical_dot <
///   |aim_dir.z| < 1`) that basis is not orthonormal and the result is finite but not rigid.
[[nodiscard]] inline Vec3<Length> firingPoint(PlayerState const& state, Vec3<double> const& aim_dir,
                                              FiringMount mount) {
    detail::AimBasis const basis = detail::aimBasis(aim_dir);
    FrameOffsetMm const offset = firingOffset(state.suit_type, mount);
    return eyePoint(state) + basis.right * MilliMeterF64{offset.right} +
           basis.up * MilliMeterF64{offset.up} + basis.forward * MilliMeterF64{offset.forward};
}

/// \brief The box of the weapon in `slot` held at its firing mount, aligned to the firing
///   point: `forward = aim_dir`, `right`/`up` from `detail::aimBasis(aim_dir)`,
///   `half_extents = weaponFrameVec(weaponBoxHalfExtents(weapon))`, and `center` such that
///   `center + forward * half_extents.z + right * m.right + up * m.up + forward * m.forward ==
///   firingPoint(state, aim_dir, firingMountForSlot(slot, state.loadout.weapons))` with
///   `m = weaponMuzzleOffset(weapon)` -- the weapon's own muzzle sits exactly on the firing
///   point. Clipping with the firer's capsule is accepted (developer 2026-09-27).
/// \pre `aim_dir` unit; `slot < k_inventory_slot_count`; `state.loadout.weapons[slot]` is not
///   `k_none` (for `k_none` the result is finite with zero half extents).
[[nodiscard]] inline WeaponBoxPose firingWeaponPose(PlayerState const& state,
                                                    Vec3<double> const& aim_dir,
                                                    InventorySlot slot) {
    weapon::WeaponType const weapon = state.loadout.weapons[static_cast<std::size_t>(slot)];
    detail::AimBasis const basis = detail::aimBasis(aim_dir);
    Vec3<Length> const half_extents = weaponFrameVec(weaponBoxHalfExtents(weapon));
    FrameOffsetMm const muzzle_offset = weaponMuzzleOffset(weapon);
    Vec3<Length> const point =
        firingPoint(state, aim_dir, firingMountForSlot(slot, state.loadout.weapons));
    Vec3<Length> const center = point - basis.right * MilliMeterF64{muzzle_offset.right} -
                                basis.up * MilliMeterF64{muzzle_offset.up} -
                                basis.forward * MilliMeterF64{muzzle_offset.forward} -
                                basis.forward * half_extents.z;
    return WeaponBoxPose{center, basis.forward, basis.right, basis.up, half_extents};
}

/// \brief `firingWeaponPose(state, aim_dir, state.slots.current)` -- the equipped weapon at its
///   firing position, unaffected by any swap in flight.
/// \pre as `firingWeaponPose` with `slot = state.slots.current`.
[[nodiscard]] inline WeaponBoxPose heldWeaponPose(PlayerState const& state,
                                                  Vec3<double> const& aim_dir) {
    return firingWeaponPose(state, aim_dir, static_cast<InventorySlot>(state.slots.current));
}

/// \brief Where a fired round spawns: exactly
///   `firingPoint(state, aim_dir, firingMountForSlot(current slot, state.loadout.weapons))`.
///   Independent of which weapon is held: two projectile weapons sharing a mount give the same
///   point for the same state and aim.
/// \pre as `heldWeaponPose`; the current weapon fires rounds (not melee category, not `k_none`).
[[nodiscard]] inline Vec3<Length> muzzlePoint(PlayerState const& state,
                                              Vec3<double> const& aim_dir) {
    auto const slot = static_cast<InventorySlot>(state.slots.current);
    return firingPoint(state, aim_dir, firingMountForSlot(slot, state.loadout.weapons));
}

/// \brief Where a thrown item or flag spawns: `firingPoint(state, aim_dir, FiringMount::k_throw)`
///   (the utility arm's release point, behind and to the right of the eye). At least
///   `suit::describe(suit).radius + 70 mm` from the capsule axis for every aim, the
///   straight-up/-down aims included (a grenade's own radius clears the body): the eye is on the
///   axis, the aim basis' `right` is always horizontal, and the throw position's `right` offset
///   alone exceeds that distance for every suit.
/// \pre `aim_dir` unit.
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
