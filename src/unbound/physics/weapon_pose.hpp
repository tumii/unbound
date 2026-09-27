#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <span>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/thruster_layout.hpp"
#include "src/unbound/physics/weapon_shape.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

// The weapon geometry the simulation reads: the eye point, every weapon box's envelope pose on its
// mount, and the muzzle, throw origin and grapple muzzle a projectile, thrown item or grapple
// spawns from, plus the melee swing frame and the weapon-swap progress. Pure, and a function of
// state (plus a caller-supplied aim direction) alone -- no camera state, no render types -- so the
// sim and both renderers compute the identical pose from the identical inputs. How a weapon is
// drawn (parts, spin, switch blends, the melee blade) lives in pose/weapon_motion.hpp.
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

/// \brief The aim-frame basis every hand/shoulder pose and `throwOrigin` share: `forward` is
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

/// \brief The heading-frame basis every side/back mount shares: `forward` stands the box on end
///   (world up), `right`/`up` come from `aim_dir`'s horizontal component, `horizontal` is that
///   component itself (the heading, before the `right`/`up` derivation).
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

/// \brief The eye-frame offset scale for a suit: `suit::describe(suit).radius /
///   suit::describe(k_light).radius` (1 for Light, 5/3 Medium, 7/3 Heavy). Every
///   hand/shoulder/throw offset is multiplied by it so a muzzle sits at the same screen position
///   on every suit.
/// \pre `suit` is a valid suit (`suit < suit::SuitType::k_count`, see suit::describe).
[[nodiscard]] constexpr double suitOffsetScale(suit::SuitType suit) {
    return static_cast<double>(suit::describe(suit).radius.numerical_value_in(mm)) /
           static_cast<double>(
               suit::describe(suit::SuitType::k_light).radius.numerical_value_in(mm));
}

/// \brief The box pose of the weapon in `slot` hung on `mount`, ignoring swaps and swings.
/// \pre `aim_dir` is a unit vector; `state.loadout.weapons[slot] != weapon::WeaponType::k_none` (an
/// empty slot's
///   pose is meaningless -- callers skip it; the function still returns a finite pose with zero
///   half extents).
/// \detail Hand and shoulder: muzzle-anchored in the aim frame per the "Eye-frame poses" section
///   (`center = muzzle - forward * half_extents.z`, `forward = aim_dir`). `k_right_shoulder`
///   (PLAN-arm-alternatives, the arm-slot weapon's held mount) is the `k_shoulder` formula
///   mirrored about the aim plane: `+ basis.right * k_shoulder_muzzle_left_mm` instead of `-`
///   (top-RIGHT instead of top-left). Left/right side and back: standing (`forward = world_up`)
///   in the heading frame of `aim_dir`'s horizontal component (world +x when that is degenerate);
///   `slot` only matters for `k_back` (its lateral index). `k_back`'s box stands behind the spine
///   at `radius + k_back_mount_offset_extra_mm`, laterally at `(slot_index - 3) *
///   k_back_mount_spacing_mm` along `right`, and its LOWEST face sits
///   `k_back_mount_thruster_gap_mm` above the back thruster sphere's top: `center.z =
///   capsule_center.z + back.offset_fraction.z * half_segment + back.radius_fraction * radius +
///   gap + half_extents.z`, with `back = thrusterLayout(suit)[0]` and `half_segment =
///   (suit::describe(suit).height - 2 * radius) / 2`. For every suit and every weapon
///   `validateLoadout` lets it carry, the box top stays below the capsule top (`feet.z +
///   suit::describe(suit).height`). `k_left_shoulder_stowed` (PLAN-weapon-presentation "Heavy
///   weapon stow"): `forward` tilted 20 degrees back from vertical (`world_up * cos20 -
///   heading.horizontal * sin20`), `right = heading.right`, `up = cross(forward, right)` (which
///   works out to `sin20 * world_up + cos20 * heading.horizontal` -- forward FROM the body,
///   opposite `forward`'s own backward lean); centre pulled back by `radius + half_extents.y *
///   cos20 + half_extents.z * sin20 + k_stow_gap_mm` (cancelling the tilted box's own worst-case
///   horizontal footprint exactly, so every corner clears the capsule by at least `k_stow_gap_mm`
///   regardless of the weapon's own half extents -- the plan's own literal `half_extents.y` alone
///   left some suit/weapon combinations up to ~50mm inside the capsule), left by `radius * 0.55`,
///   and set to the shoulder thrusters' own height
///   (`shoulder_mid_fraction.z * half_segment`, as `arm_pose.hpp`'s root uses) plus `half_extents.z
///   * cos20 - k_stow_drop_mm`. Pure; either handedness may come out.
[[nodiscard]] inline WeaponBoxPose weaponPose(PlayerState const& state, Vec3<double> const& aim_dir,
                                              InventorySlot slot, WeaponMount mount) {
    weapon::WeaponType const weapon = state.loadout.weapons[static_cast<std::size_t>(slot)];
    Vec3<Length> const half_extents = weaponFrameVec(weaponBoxHalfExtents(weapon));
    double const f = suitOffsetScale(state.suit_type);

    if (mount == WeaponMount::k_hand || mount == WeaponMount::k_shoulder ||
        mount == WeaponMount::k_right_shoulder) {
        Vec3<Length> const eye = eyePoint(state);
        detail::AimBasis const basis = detail::aimBasis(aim_dir);
        Vec3<Length> muzzle;
        if (mount == WeaponMount::k_hand) {
            muzzle =
                eye + f * (basis.forward * k_hand_muzzle_forward_mm +
                           basis.right * k_hand_muzzle_right_mm - basis.up * k_hand_muzzle_down_mm);
        } else if (mount == WeaponMount::k_shoulder) {
            muzzle = eye + f * (basis.forward * k_shoulder_muzzle_forward_mm -
                                basis.right * k_shoulder_muzzle_left_mm +
                                basis.up * k_shoulder_muzzle_up_mm);
        } else {
            muzzle = eye + f * (basis.forward * k_shoulder_muzzle_forward_mm +
                                basis.right * k_shoulder_muzzle_left_mm +
                                basis.up * k_shoulder_muzzle_up_mm);
        }
        Vec3<Length> const center = muzzle - basis.forward * half_extents.z;
        return WeaponBoxPose{center, basis.forward, basis.right, basis.up, half_extents};
    }

    detail::HeadingBasis const heading = detail::headingBasis(aim_dir);
    Vec3<Length> const feet{state.body.position.x, state.body.position.y, state.body.position.z};
    Vec3<Length> const capsule_center =
        feet + Vec3<Length>{0.0 * mm, 0.0 * mm, suit::describe(state.suit_type).height * 0.5};
    Length const radius = suit::describe(state.suit_type).radius;

    if (mount == WeaponMount::k_left_shoulder_stowed) {
        Vec3<double> const world_up{0.0, 0.0, 1.0};
        double const tilt_rad = 20.0 * std::numbers::pi_v<double> / 180.0;
        Vec3<double> const stow_forward =
            normalized(world_up * std::cos(tilt_rad) - heading.horizontal * std::sin(tilt_rad));
        Vec3<double> const stow_right = heading.right;
        Vec3<double> const stow_up = cross(stow_forward, stow_right);
        Length const half_segment = (suit::describe(state.suit_type).height - 2.0 * radius) * 0.5;
        std::span<ThrusterSpec const> const thrusters = thrusterLayout(state.suit_type);
        Vec3<double> const shoulder_mid_fraction =
            (thrusters[1].offset_fraction + thrusters[2].offset_fraction) * 0.5;
        Length const shoulder_z = shoulder_mid_fraction.z * half_segment;
        Vec3<Length> const stow_center =
            capsule_center -
            heading.horizontal * (radius + half_extents.y * std::cos(tilt_rad) +
                                  half_extents.z * std::sin(tilt_rad) + k_stow_gap_mm) -
            heading.right * (radius * 0.55) +
            world_up * (shoulder_z + half_extents.z * std::cos(tilt_rad) - k_stow_drop_mm);
        return WeaponBoxPose{stow_center, stow_forward, stow_right, stow_up, half_extents};
    }

    Vec3<Length> center{};
    if (mount == WeaponMount::k_left_side) {
        center = capsule_center - heading.right * (radius + half_extents.x + k_side_mount_gap_mm);
    } else if (mount == WeaponMount::k_right_side) {
        center = capsule_center + heading.right * (radius + half_extents.x + k_side_mount_gap_mm);
    } else {
        double const slot_index = static_cast<double>(static_cast<std::uint8_t>(slot));
        center = capsule_center - heading.horizontal * (radius + k_back_mount_offset_extra_mm) +
                 heading.right * (slot_index - 3.0) * k_back_mount_spacing_mm;
        Length const half_segment = (suit::describe(state.suit_type).height - 2.0 * radius) * 0.5;
        ThrusterSpec const& back = thrusterLayout(state.suit_type)[0];
        Length const thruster_top_z = capsule_center.z + back.offset_fraction.z * half_segment +
                                      back.radius_fraction * radius;
        center.z = thruster_top_z + k_back_mount_thruster_gap_mm + half_extents.z;
    }
    return WeaponBoxPose{center, heading.forward, heading.right, heading.up, half_extents};
}

/// \brief `weaponPose` of the equipped weapon at `heldMountForSlot(slot, state.loadout.weapons)` --
/// the
///   pose the muzzle is read from, unaffected by any swap in flight. For
///   `state.slots.current == InventorySlot::k_arm` this is the right-shoulder mount
///   (PLAN-arm-alternatives).
/// \pre `aim_dir` is a unit vector; `state.slots.current < k_inventory_slot_count`.
[[nodiscard]] inline WeaponBoxPose heldWeaponPose(PlayerState const& state,
                                                  Vec3<double> const& aim_dir) {
    auto const slot = static_cast<InventorySlot>(state.slots.current);
    WeaponMount const mount = heldMountForSlot(slot, state.loadout.weapons);
    return weaponPose(state, aim_dir, slot, mount);
}

/// \brief Where a fired round spawns: `heldWeaponPose(...).center + forward * half_extents.z`,
///   i.e. `eye + suitOffsetScale * (hand or shoulder muzzle offset)`, plus `up *
///   weaponMuzzleOffset(currentWeapon(state)).up` for `k_chaingun_s/m/l` (PLAN-weapon-presentation:
///   a round leaves the topmost barrel of the ring rather than the envelope's own centre; 0 for
///   every other weapon, so the formula is unchanged for them). Outside the firer's own capsule
///   for every suit and every aim direction (the Light lateral offsets exceed the Light radius in
///   the straight-up/-down worst case; other suits follow by similarity).
/// \pre As `heldWeaponPose`; `currentWeapon(state)` is a projectile weapon (not a melee-category
/// weapon, i.e. not `k_melee`/`k_shock_lance`, nor `k_none`).
[[nodiscard]] inline Vec3<Length> muzzlePoint(PlayerState const& state,
                                              Vec3<double> const& aim_dir) {
    WeaponBoxPose const pose = heldWeaponPose(state, aim_dir);
    MilliMeterF64 const ring_radius = weaponMuzzleOffset(currentWeapon(state)).up;
    return pose.center + pose.forward * pose.half_extents.z + pose.up * ring_radius;
}

/// \brief Where a thrown item spawns: `eye + suitOffsetScale * (forward * k_throw_origin_forward_mm
///   + right * k_throw_origin_right_mm + up * k_throw_origin_up_mm)` in the aim frame -- near the
///   shoulder rather than far out in front (2026-09-07 developer finding, see
///   `k_throw_origin_forward_mm`'s own doc). At least `suit::describe(suit).radius + 70 mm` from
///   the capsule axis in the straight-up/-down worst case (a grenade's own radius clears the body).
/// \pre `aim_dir` is a unit vector.
[[nodiscard]] inline Vec3<Length> throwOrigin(PlayerState const& state,
                                              Vec3<double> const& aim_dir) {
    Vec3<Length> const eye = eyePoint(state);
    detail::AimBasis const basis = detail::aimBasis(aim_dir);
    double const f = suitOffsetScale(state.suit_type);
    return eye + f * (basis.forward * k_throw_origin_forward_mm +
                      basis.right * k_throw_origin_right_mm + basis.up * k_throw_origin_up_mm);
}

/// \brief The arm-slot launcher's own muzzle -- today's `k_right_shoulder` muzzle formula, read
///   independently of whatever `state.loadout.weapons[k_arm]`/`state.slots.current` actually are:
///   `eye + suitOffsetScale * (forward * k_shoulder_muzzle_forward_mm + right *
///   k_shoulder_muzzle_left_mm
///   + up * k_shoulder_muzzle_up_mm)`. The grapple's own cast origin (PLAN-weapon-presentation,
///   `world_step.cpp`) and the rope's player end in both renderers (`grappleRopeGeometry(state,
///   grappleMuzzlePoint(state, aim_dir))`).
/// \pre `aim_dir` is a unit vector.
[[nodiscard]] inline Vec3<Length> grappleMuzzlePoint(PlayerState const& state,
                                                     Vec3<double> const& aim_dir) {
    Vec3<Length> const eye = eyePoint(state);
    detail::AimBasis const basis = detail::aimBasis(aim_dir);
    double const f = suitOffsetScale(state.suit_type);
    return eye + f * (basis.forward * k_shoulder_muzzle_forward_mm +
                      basis.right * k_shoulder_muzzle_left_mm + basis.up * k_shoulder_muzzle_up_mm);
}

/// \brief Fraction of the weapon-swap animation elapsed at `now`: 0 on the switch tick, rising
///   linearly to 1 after `k_slot_switch_ticks` ticks, 1 when `state.slots.switched_at` is empty.
/// \detail `clamp((now - switched_at) / (k_slot_switch_ticks * one tick), 0, 1)`.
/// \pre `now >= *state.slots.switched_at` when it is set.
[[nodiscard]] inline double slotSwitchProgress(PlayerState const& state, TickPoint now) {
    if (!state.slots.switched_at.has_value()) return 1.0;
    double const elapsed_ns = static_cast<double>(toNanos(now - *state.slots.switched_at));
    double const duration_ns =
        static_cast<double>(k_slot_switch_ticks) * static_cast<double>(k_physics_tick_ns);
    return std::clamp(elapsed_ns / duration_ns, 0.0, 1.0);
}

}  // namespace unbound
