#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/melee_table.hpp"
#include "src/unbound/physics/slot.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/thruster_layout.hpp"
#include "src/unbound/physics/weapon_shape.hpp"
#include "src/unbound/physics/weapon_table.hpp"

// Every weapon box's world pose: held in the hand or on the shoulder when equipped, standing at
// the capsule's side or stacked on its back otherwise, plus the muzzle/throw origin a projectile
// or thrown item spawns from and the melee blade's swept pose. Pure, and a function of state (plus
// a caller-supplied aim direction) alone -- no camera state, no render types -- so the sim
// (projectile.cpp) and both renderers compute the identical pose from the identical inputs. See
// docs/plans/PLAN-weapon-models-2.md's Design section.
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

/// \brief `aimDirFromYawPitch(yawFromQuantum(state.view_yaw), pitchFromQuantum(state.view_pitch))`
///   -- a remote agent's authoritative aim for every presentation pose.
[[nodiscard]] inline Vec3<double> aimDirFromViewAngles(PlayerState const& state) {
    return aimDirFromYawPitch(yawFromQuantum(state.view_yaw), pitchFromQuantum(state.view_pitch));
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
    Vec3<Length> const feet{state.position.x, state.position.y, state.position.z};
    return feet + Vec3<Length>{0.0 * mm, 0.0 * mm, eyeHeightMm(state.suit_type)};
}

/// \brief The eye-frame offset scale for a suit: `suitRadiusMm(suit) / suitRadiusMm(k_light)`
///   (1 for Light, 5/3 Medium, 7/3 Heavy). Every hand/shoulder/throw offset is multiplied by it
///   so a muzzle sits at the same screen position on every suit.
[[nodiscard]] constexpr double suitOffsetScale(SuitType suit) {
    return suitRadiusMm(suit).numerical_value_in(mm) /
           suitRadiusMm(SuitType::k_light).numerical_value_in(mm);
}

/// \brief The box pose of the weapon in `slot` hung on `mount`, ignoring swaps and swings.
/// \pre `aim_dir` is a unit vector; `state.weapons[slot] != WeaponType::k_none` (an empty slot's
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
///   (suitHeightMm(suit) - 2 * radius) / 2`. For every suit and every weapon `validateLoadout`
///   lets it carry, the box top stays below the capsule top (`feet.z + suitHeightMm`).
///   `k_left_shoulder_stowed` (PLAN-weapon-presentation "Heavy weapon stow"): `forward` tilted 20
///   degrees back from vertical (`world_up * cos20 - heading.horizontal * sin20`), `right =
///   heading.right`, `up = cross(forward, right)` (which works out to `sin20 * world_up + cos20 *
///   heading.horizontal` -- forward FROM the body, opposite `forward`'s own backward lean); centre
///   pulled back by `radius + half_extents.y * cos20 + half_extents.z * sin20 + k_stow_gap_mm`
///   (cancelling the tilted box's own worst-case horizontal footprint exactly, so every corner
///   clears the capsule by at least `k_stow_gap_mm` regardless of the weapon's own half extents --
///   the plan's own literal `half_extents.y` alone left some suit/weapon combinations up to ~50mm
///   inside the capsule), left by `radius * 0.55`, and set to the shoulder thrusters' own height
///   (`shoulder_mid_fraction.z * half_segment`, as `arm_pose.hpp`'s root uses) plus `half_extents.z
///   * cos20 - k_stow_drop_mm`. Pure; either handedness may come out.
[[nodiscard]] inline WeaponBoxPose weaponPose(PlayerState const& state, Vec3<double> const& aim_dir,
                                              InventorySlot slot, WeaponMount mount) {
    WeaponType const weapon = state.weapons[static_cast<std::size_t>(slot)];
    Vec3<Length> const half_extents = weaponBoxHalfExtents(weapon);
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
    Vec3<Length> const feet{state.position.x, state.position.y, state.position.z};
    Vec3<Length> const capsule_center =
        feet + Vec3<Length>{0.0 * mm, 0.0 * mm, suitHeightMm(state.suit_type) * 0.5};
    Length const radius = suitRadiusMm(state.suit_type);

    if (mount == WeaponMount::k_left_shoulder_stowed) {
        Vec3<double> const world_up{0.0, 0.0, 1.0};
        double const tilt_rad = 20.0 * std::numbers::pi_v<double> / 180.0;
        Vec3<double> const stow_forward =
            normalized(world_up * std::cos(tilt_rad) - heading.horizontal * std::sin(tilt_rad));
        Vec3<double> const stow_right = heading.right;
        Vec3<double> const stow_up = cross(stow_forward, stow_right);
        Length const half_segment = (suitHeightMm(state.suit_type) - 2.0 * radius) * 0.5;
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
        Length const half_segment = (suitHeightMm(state.suit_type) - 2.0 * radius) * 0.5;
        ThrusterSpec const& back = thrusterLayout(state.suit_type)[0];
        Length const thruster_top_z = capsule_center.z + back.offset_fraction.z * half_segment +
                                      back.radius_fraction * radius;
        center.z = thruster_top_z + k_back_mount_thruster_gap_mm + half_extents.z;
    }
    return WeaponBoxPose{center, heading.forward, heading.right, heading.up, half_extents};
}

/// \brief One posed part: its solid kind and the world pose of that solid (for a cylinder:
///   `pose.forward` is the axis, `half_extents = (radius, radius, half_length)`).
struct WeaponPartPose {
    WeaponPartShape shape;
    WeaponBoxPose pose;
};

/// \brief A fixed-capacity list of posed parts (no allocation in the pose path).
struct WeaponPartPoses {
    std::array<WeaponPartPose, k_weapon_part_max> parts{};
    std::size_t count = 0;
};

/// \brief The parts of `type` placed in `envelope`'s frame: each part's centre is
///   `envelope.center + right*o.x + up*o.y + forward*o.z` with `o` the part's `offset` rotated by
///   `roll = part.roll_rad + (part.spins ? spin_rad : 0)` about the line through
///   `spin_axis_offset` parallel to `forward` (right-hand rule) -- the same offset-rotation shape
///   every part used before PLAN-impaler, just fed the more general `roll` angle instead of the
///   bare spin angle (a roll-free, non-spinning part has `roll == 0`, an identity rotation, so
///   every pre-existing box/shotgun part is unaffected). PLAN-impaler additionally rolls the
///   returned pose's own `right`/`up` basis by that same `roll` (`right' = right*cos(roll) +
///   up*sin(roll)`, `up' = up*cos(roll) - right*sin(roll)`) -- a cylinder's shape is unaffected by
///   this (its `half_extents.x == .y`), so a chaingun barrel's pose is unchanged; a non-cylinder
///   part (a crossbow limb) is rolled visibly, matching its own rotated position. `forward` and
///   `half_extents` are the part's own. When `weaponParts(type)` is empty the result is exactly one
///   `k_box` part equal to `envelope`. `count` equals `weaponParts(type).size()` or 1.
/// \pre `envelope`'s axes are unit and mutually orthogonal (as `weaponBoxPoses` yields).
[[nodiscard]] inline WeaponPartPoses weaponPartPoses(WeaponBoxPose const& envelope, WeaponType type,
                                                     double spin_rad) {
    WeaponPartPoses result;
    std::span<WeaponPart const> const parts = weaponParts(type);
    if (parts.empty()) {
        result.parts[0] = WeaponPartPose{WeaponPartShape::k_box, envelope};
        result.count = 1;
        return result;
    }

    std::size_t const n = std::min(parts.size(), k_weapon_part_max);
    for (std::size_t i = 0; i < n; ++i) {
        WeaponPart const& part = parts[i];
        double const roll = part.roll_rad + (part.spins ? spin_rad : 0.0);
        double const cos_roll = std::cos(roll);
        double const sin_roll = std::sin(roll);
        Vec3<Length> const rel = part.offset - part.spin_axis_offset;
        Length const rx = rel.x * cos_roll - rel.y * sin_roll;
        Length const ry = rel.x * sin_roll + rel.y * cos_roll;
        Vec3<Length> const local_offset = part.spin_axis_offset + Vec3<Length>{rx, ry, rel.z};

        Vec3<Length> const center = envelope.center + envelope.right * local_offset.x +
                                    envelope.up * local_offset.y +
                                    envelope.forward * local_offset.z;
        Vec3<double> const right_rolled = envelope.right * cos_roll + envelope.up * sin_roll;
        Vec3<double> const up_rolled = envelope.up * cos_roll - envelope.right * sin_roll;
        result.parts[i] = WeaponPartPose{
            part.shape,
            WeaponBoxPose{center, envelope.forward, right_rolled, up_rolled, part.half_extents}};
    }
    result.count = n;
    return result;
}

/// \brief Barrel spin angle in radians for the weapon in `slot`: 0 unless the weapon is a chaingun
///   AND `state.slot_cooldown_remaining[slot] > 0` (the slot is cycling); then
///   `2*pi * ((toNanos(state.timestamp) mod period) / period)` with `period =
///   chaingunBarrelCount(w) * toNanos(weaponSpec(w).fire_cooldown)` -- one barrel step per shot.
///   Pure; in [0, 2*pi).
/// \pre `slot < k_inventory_slot_count`.
[[nodiscard]] inline double chaingunSpinAngle(PlayerState const& state, InventorySlot slot) {
    WeaponType const weapon = state.weapons[static_cast<std::size_t>(slot)];
    int const barrels = chaingunBarrelCount(weapon);
    if (barrels <= 0) return 0.0;
    if (state.slot_cooldown_remaining[static_cast<std::size_t>(slot)] <= 0 * ns) return 0.0;

    std::int64_t const period_ns = barrels * toNanos(weaponSpec(weapon).fire_cooldown);
    if (period_ns <= 0) return 0.0;
    std::int64_t const t_ns = toNanos(state.timestamp);
    std::int64_t const wrapped = ((t_ns % period_ns) + period_ns) % period_ns;
    double const fraction = static_cast<double>(wrapped) / static_cast<double>(period_ns);
    return 2.0 * std::numbers::pi_v<double> * fraction;
}

/// \brief Crossbow spin angle in radians for the weapon in `slot` (PLAN-impaler, Design "Spin"):
///   0 for a non-crossbow weapon (`crossbowLimbCount(w) <= 0`) or a full magazine (`fired == 0`
///   below). Otherwise, with `step = 2*pi / limbs` and `fired = spec.magazine -
///   state.magazine_rounds[slot]`: while `state.magazine_reload_remaining[slot] > 0` the angle is
///   frozen at `step * fired` (the crossbow rearms in place); otherwise it is `step * (fired - 1 +
///   progress)` with `progress = spec.fire_cooldown > 0 ? 1 - state.slot_cooldown_remaining[slot]
///   / spec.fire_cooldown : 1` -- one step advances smoothly over each burst interval. Wrapped to
///   [0, 2*pi). Positive is counter-clockwise looking along `forward` (right-hand rotation about
///   `forward`), matching `weaponPartPoses`' own `roll` convention. Pure.
/// \pre `slot < k_inventory_slot_count`.
[[nodiscard]] inline double crossbowSpinAngle(PlayerState const& state, InventorySlot slot) {
    std::size_t const i = static_cast<std::size_t>(slot);
    WeaponType const weapon = state.weapons[i];
    int const limbs = crossbowLimbCount(weapon);
    if (limbs <= 0) return 0.0;

    WeaponSpec const& spec = weaponSpec(weapon);
    double const step = 2.0 * std::numbers::pi_v<double> / static_cast<double>(limbs);
    std::uint8_t const fired = static_cast<std::uint8_t>(spec.magazine - state.magazine_rounds[i]);
    if (fired == 0) return 0.0;

    double angle;
    if (state.magazine_reload_remaining[i] > 0 * ns) {
        angle = step * static_cast<double>(fired);
    } else {
        std::int64_t const cooldown_ns = toNanos(spec.fire_cooldown);
        std::int64_t const remaining_ns = toNanos(state.slot_cooldown_remaining[i]);
        double const progress = cooldown_ns > 0 ? 1.0 - static_cast<double>(remaining_ns) /
                                                            static_cast<double>(cooldown_ns)
                                                : 1.0;
        angle = step * (static_cast<double>(fired) - 1.0 + progress);
    }
    double const two_pi = 2.0 * std::numbers::pi_v<double>;
    double const wrapped = std::fmod(angle, two_pi);
    return wrapped < 0.0 ? wrapped + two_pi : wrapped;
}

/// \brief `weaponPose` of the equipped weapon at `heldMountForSlot(slot, state.weapons)` -- the
///   pose the muzzle is read from, unaffected by any swap in flight. For
///   `state.current_slot == InventorySlot::k_arm` this is the right-shoulder mount
///   (PLAN-arm-alternatives).
/// \pre `aim_dir` is a unit vector; `state.current_slot < k_inventory_slot_count`.
[[nodiscard]] inline WeaponBoxPose heldWeaponPose(PlayerState const& state,
                                                  Vec3<double> const& aim_dir) {
    auto const slot = static_cast<InventorySlot>(state.current_slot);
    WeaponMount const mount = heldMountForSlot(slot, state.weapons);
    return weaponPose(state, aim_dir, slot, mount);
}

/// \brief `weaponPose` of `slot` at its `idleMountForSlot`.
/// \pre As `weaponPose`.
[[nodiscard]] inline WeaponBoxPose idleWeaponPose(PlayerState const& state,
                                                  Vec3<double> const& aim_dir, InventorySlot slot) {
    WeaponMount const mount = idleMountForSlot(slot, state.weapons);
    return weaponPose(state, aim_dir, slot, mount);
}

/// \brief Where a fired round spawns: `heldWeaponPose(...).center + forward * half_extents.z`,
///   i.e. `eye + suitOffsetScale * (hand or shoulder muzzle offset)`, plus `up *
///   chaingunRingRadiusMm(currentWeapon(state))` for `k_chaingun_s/m/l` (PLAN-weapon-presentation:
///   a round leaves the topmost barrel of the ring rather than the envelope's own centre; 0 for
///   every other weapon, so the formula is unchanged for them). Outside the firer's own capsule
///   for every suit and every aim direction (the Light lateral offsets exceed the Light radius in
///   the straight-up/-down worst case; other suits follow by similarity).
/// \pre As `heldWeaponPose`; `currentWeapon(state)` is a projectile weapon (not a melee-category
/// weapon, i.e. not `k_melee`/`k_shock_lance`, nor `k_none`).
[[nodiscard]] inline Vec3<Length> muzzlePoint(PlayerState const& state,
                                              Vec3<double> const& aim_dir) {
    WeaponBoxPose const pose = heldWeaponPose(state, aim_dir);
    MilliMeterF64 const ring_radius = chaingunRingRadiusMm(currentWeapon(state));
    return pose.center + pose.forward * pose.half_extents.z + pose.up * ring_radius;
}

/// \brief `muzzlePoint(firer, normalized(velocity))` -- the muzzle a beam-style round (the
///   railgun's slug) actually left from, recomputed fresh from `firer`'s own current pose and the
///   round's own fired direction rather than trusted from anything recorded on the round itself.
/// \detail A beam kind never bounces or gains gravity/drag (`physicsPropertiesForProjectile`), so
///   `velocity` at ANY tick of its flight is already its fired direction, unchanged since spawn --
///   callers (the render backends' own beam-trail draw) may read it off the round's last-live
///   `ProjectileState::velocity` even long after it has despawned. `firer` is the owner agent's
///   PlayerState for whichever tick the caller is drawing (its position may have moved since the
///   round was actually fired; the mount's own translation follows, same as any other held-weapon
///   draw). Pure.
/// \pre `velocity` is nonzero.
/// \detail `velocity` is converted to a plain double `Vec3` (mm/s) before normalizing rather than
///   calling `normalized` on the `Vec3<ExactSpeed>` directly: `core/vec3.hpp`'s generic
///   `normalized` divides component-by-component (`v.x / len`), and for an INTEGER-rep quantity
///   like `ExactSpeed` that division truncates in C++'s own integer-division sense -- almost any
///   real fired velocity's own component ends up smaller in magnitude than the vector's own total
///   magnitude, so `component / magnitude` truncates to exactly `0` for every axis but the (rare)
///   single dominant one, collapsing the whole direction to `{0,0,0}` (2026-09-08 art-critic fix
///   round 3; `render/visuals.hpp`'s `beamSegment` had the identical latent bug, fixed alongside
///   this one).
[[nodiscard]] inline Vec3<Length> beamMuzzlePoint(PlayerState const& firer,
                                                  Vec3<ExactSpeed> const& velocity) {
    Vec3<double> const velocity_mm_per_s{
        static_cast<double>(velocity.x.numerical_value_in(mm / s)),
        static_cast<double>(velocity.y.numerical_value_in(mm / s)),
        static_cast<double>(velocity.z.numerical_value_in(mm / s))};
    return muzzlePoint(firer, normalized(velocity_mm_per_s));
}

/// \brief Where a thrown item spawns: `eye + suitOffsetScale * (forward * k_throw_origin_forward_mm
///   + right * k_throw_origin_right_mm + up * k_throw_origin_up_mm)` in the aim frame -- near the
///   shoulder rather than far out in front (2026-09-07 developer finding, see
///   `k_throw_origin_forward_mm`'s own doc). At least `suitRadiusMm + 70 mm` from the capsule
///   axis in the straight-up/-down worst case (a grenade's own radius clears the body).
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
///   independently of whatever `state.weapons[k_arm]`/`state.current_slot` actually are: `eye +
///   suitOffsetScale * (forward * k_shoulder_muzzle_forward_mm + right * k_shoulder_muzzle_left_mm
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

/// \brief Fraction of the swap animation elapsed: `1 - slot_switch_ticks / k_slot_switch_ticks`,
///   so 0 on the tick of the switch and 1 (idle) when `slot_switch_ticks == 0`.
[[nodiscard]] constexpr double slotSwitchProgress(PlayerState const& state) {
    return 1.0 -
           static_cast<double>(state.slot_switch_ticks) / static_cast<double>(k_slot_switch_ticks);
}

/// \brief `from` at `t == 0`, `to` at `t == 1`, in between a lerp of `center` and of the
///   `forward`/`right` axes re-orthonormalised (`forward` normalised, `right` made orthogonal to
///   it and normalised, `up = cross(right, forward)`); `half_extents` are `to`'s. `t` is clamped
///   to [0, 1]. If a lerped axis is shorter than 1e-6 (anti-parallel ends) the basis is `to`'s.
///   The result's axes are always unit length and mutually orthogonal.
[[nodiscard]] inline WeaponBoxPose blendWeaponPose(WeaponBoxPose const& from,
                                                   WeaponBoxPose const& to, double t) {
    double const clamped_t = std::clamp(t, 0.0, 1.0);
    Vec3<Length> const center = from.center + (to.center - from.center) * clamped_t;
    Vec3<double> const forward_lerp = from.forward * (1.0 - clamped_t) + to.forward * clamped_t;
    Vec3<double> const right_lerp = from.right * (1.0 - clamped_t) + to.right * clamped_t;

    Vec3<double> forward = to.forward;
    Vec3<double> right = to.right;
    Vec3<double> up = to.up;
    double const forward_len = magnitude(forward_lerp);
    if (forward_len >= 1e-6) {
        Vec3<double> const forward_unit = forward_lerp * (1.0 / forward_len);
        Vec3<double> const right_ortho = right_lerp - forward_unit * dot(right_lerp, forward_unit);
        double const right_len = magnitude(right_ortho);
        if (right_len >= 1e-6) {
            forward = forward_unit;
            right = right_ortho * (1.0 / right_len);
            up = cross(right, forward);
        }
    }
    return WeaponBoxPose{center, forward, right, up, to.half_extents};
}

/// \brief Progress of the melee swing in flight or fading, per the "Melee swing" section:
///   `nullopt` when `state.melee_cooldown_remaining <= 0`, else `clamp((cooldown - remaining) /
///   swing, 0, 1)` with `cooldown`/`swing` from `meleeSpec` of the weapon in the melee slot.
[[nodiscard]] inline std::optional<double> meleeSwingProgress(PlayerState const& state) {
    if (state.melee_cooldown_remaining <= 0 * ns) return std::nullopt;
    MeleeSpec const& spec =
        meleeSpec(state.weapons[static_cast<std::size_t>(InventorySlot::k_melee)]);
    if (spec.swing <= 0 * ns) return std::nullopt;
    NanosecondI64 const elapsed = spec.cooldown - state.melee_cooldown_remaining;
    double const progress =
        static_cast<double>(toNanos(elapsed)) / static_cast<double>(toNanos(spec.swing));
    return std::clamp(progress, 0.0, 1.0);
}

/// \brief The blade slab at swing `progress` in [0, 1]: tilted to the swing plane latched at
///   (`state.melee_swing_yaw`, `state.melee_swing_pitch`) -- `forward =
///   meleeSwingDirection(swing_yaw, swing_pitch, half_angle - 2 * half_angle * progress)` (left
///   end at 0, right end at 1), pivot `eyePoint - (0, 0, k_melee_pivot_below_eye_mm)`, spanning
///   the pivot to `meleeSpec(...).range_mm` (`half_extents.z = range / 2`), blade half
///   width/height from `weaponBoxHalfExtents` of the melee slot's own occupant (PLAN-night8-shock-
///   lance: the shock lance shares the blade's own box, so this reads identically for either).
///   `up = meleeSwingNormal(swing_yaw, swing_pitch)`, `right = forward x up` -- at
///   `swing_pitch == 0` this reduces exactly to the old horizontal fan (`up` world up,
///   `right = (sin yaw, -cos yaw, 0)`).
/// \pre `progress` in [0, 1].
[[nodiscard]] inline WeaponBoxPose meleeBladePose(PlayerState const& state, double progress) {
    WeaponType const melee_weapon = state.weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
    MeleeSpec const& spec = meleeSpec(melee_weapon);
    double const swing_yaw = yawFromQuantum(state.melee_swing_yaw);
    double const swing_pitch = pitchFromQuantum(state.melee_swing_pitch);
    double const half_angle = std::acos(std::clamp(spec.half_angle_cos, -1.0, 1.0));
    double const sweep = half_angle - 2.0 * half_angle * progress;

    Vec3<Length> const pivot =
        eyePoint(state) - Vec3<Length>{0.0 * mm, 0.0 * mm, k_melee_pivot_below_eye_mm};
    Vec3<double> const forward = meleeSwingDirection(swing_yaw, swing_pitch, sweep);
    Vec3<double> const up = meleeSwingNormal(swing_yaw, swing_pitch);
    Vec3<double> const right = cross(forward, up);

    Vec3<Length> const silhouette = weaponBoxHalfExtents(melee_weapon);
    Vec3<Length> const half_extents{silhouette.x, silhouette.y, spec.range_mm * 0.5};
    Vec3<Length> const center = pivot + forward * (spec.range_mm * 0.5);
    return WeaponBoxPose{center, forward, right, up, half_extents};
}

/// \brief Every box to draw for `state` this frame, indexed by `InventorySlot`; `nullopt` for a
///   slot holding `k_none` and, always, for `InventorySlot::k_arm` (PLAN-weapon-presentation: the
///   arm-slot weapon's box is `arm_pose.hpp`'s `armWeaponBoxPose`, hand-attached rather than
///   mount-based -- callers draw it separately, the same way they draw the arm itself).
/// \detail Per other occupied slot: the melee slot -> `meleeBladePose` while `meleeSwingProgress`
///   is below 1, else its idle pose; the current slot -> `blendWeaponPose(idle, held,
///   slotSwitchProgress)`; `previous_slot` (when it differs from `current_slot`, is occupied and
///   `slot_switch_ticks > 0`) -> `blendWeaponPose(held-as-if-current, idle, slotSwitchProgress)`;
///   every other slot -> its idle pose. Colour is the caller's (`weaponColor(state.weapons[i])`).
///   Pure; both renderers draw exactly this set (plus their own separate `armWeaponBoxPose` draw).
/// \pre `aim_dir` is a unit vector; `state.current_slot`, `state.previous_slot` <
///   `k_inventory_slot_count`.
[[nodiscard]] inline std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count>
weaponBoxPoses(PlayerState const& state, Vec3<double> const& aim_dir) {
    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> result{};
    double const progress = slotSwitchProgress(state);
    std::optional<double> const swing = meleeSwingProgress(state);

    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        if (state.weapons[i] == WeaponType::k_none) continue;
        auto const slot = static_cast<InventorySlot>(i);
        if (slot == InventorySlot::k_arm) continue;

        if (slot == InventorySlot::k_melee) {
            result[i] = (swing.has_value() && *swing < 1.0) ? meleeBladePose(state, *swing)
                                                            : idleWeaponPose(state, aim_dir, slot);
            continue;
        }

        if (i == state.current_slot) {
            WeaponBoxPose const idle = idleWeaponPose(state, aim_dir, slot);
            WeaponBoxPose const held = heldWeaponPose(state, aim_dir);
            result[i] = blendWeaponPose(idle, held, progress);
            continue;
        }

        if (state.previous_slot != state.current_slot && i == state.previous_slot &&
            state.slot_switch_ticks > 0) {
            WeaponMount const held_mount = heldMountForSlot(slot, state.weapons);
            WeaponBoxPose const held_as_if_current = weaponPose(state, aim_dir, slot, held_mount);
            WeaponBoxPose const idle = idleWeaponPose(state, aim_dir, slot);
            result[i] = blendWeaponPose(held_as_if_current, idle, progress);
            continue;
        }

        result[i] = idleWeaponPose(state, aim_dir, slot);
    }
    return result;
}

}  // namespace unbound
