#pragma once

#include <cmath>
#include <cstdint>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/slot.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon_table.hpp"

// The weapon box's world pose: held in front of and below the eye when
// equipped, stacked on the back otherwise, plus the muzzle point a fired
// round spawns from. Pure, trig-free (only dot/cross/normalize), and a
// function of state + a caller-supplied aim direction alone -- no camera
// state, no render types -- so the sim (projectile.cpp) and both renderers
// compute the identical pose from the identical inputs. See
// docs/plans/PLAN-weapon-models.md's Phase B design section.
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

/// \brief `heldWeaponPose`'s forward offset from the eye (seed, docs/plans/PLAN-weapon-models.md's
///   Numbers table) -- how far ahead of the eye the box's own BACK face sits.
inline constexpr MilliMeterF64 k_held_forward_mm = 300.0 * mm;
/// \brief `heldWeaponPose`'s rightward offset from the eye (seed), scaled per suit -- see its own
///   doc comment. Puts the box toward the lower-right of the first-person view.
inline constexpr MilliMeterF64 k_held_right_mm = 220.0 * mm;
/// \brief `heldWeaponPose`'s downward offset from the eye (seed), scaled per suit -- see its own
///   doc comment. Puts the box toward the lower-right of the first-person view.
inline constexpr MilliMeterF64 k_held_down_mm = 260.0 * mm;

/// \brief `holsteredWeaponPose`'s mount distance behind a suit's own capsule radius (seed): the
///   boxes sit `suitRadiusMm(suit) + k_holster_back_offset_extra_mm` out from the spine.
inline constexpr MilliMeterF64 k_holster_back_offset_extra_mm = 60.0 * mm;
/// \brief `holsteredWeaponPose`'s lateral spacing between adjacent inventory slots (seed).
inline constexpr MilliMeterF64 k_holster_spacing_mm = 100.0 * mm;

/// \brief Box half extents per slot category: s (60,60,200), m (70,70,260), l (80,80,320),
///   sidearm (40,40,120), melee (30,30,300) mm -- (half_width, half_height, half_length). Loose
///   seeds (docs/plans/PLAN-weapon-models.md's Numbers table); `s`/`m`/`l` are strictly
///   increasing in every component.
[[nodiscard]] constexpr Vec3<Length> weaponBoxHalfExtents(SlotCategory slot) {
    switch (slot) {
        case SlotCategory::k_melee:
            return {30.0 * mm, 30.0 * mm, 300.0 * mm};
        case SlotCategory::k_sidearm:
            return {40.0 * mm, 40.0 * mm, 120.0 * mm};
        case SlotCategory::k_small:
            return {60.0 * mm, 60.0 * mm, 200.0 * mm};
        case SlotCategory::k_medium:
            return {70.0 * mm, 70.0 * mm, 260.0 * mm};
        case SlotCategory::k_large:
            return {80.0 * mm, 80.0 * mm, 320.0 * mm};
    }
    return {60.0 * mm, 60.0 * mm, 200.0 * mm};
}

/// \brief The held pose: the currently-equipped weapon's box in front of and below the eye, to
///   the right, aligned with the aim.
/// \pre `aim_dir` is a unit vector (the sim's launch direction, i.e. `normalize(aim_target -
///   capsule center)` or its pellet-mixed variant -- see projectile.cpp's spawnFiredProjectile).
/// \detail `eye = feet + eyeHeightMm(state.suit_type)`; `right = normalize(aim_dir x world_up)`,
///   falling back to world +x when `aim_dir` is within `k_weapon_pose_near_vertical_dot` of
///   vertical (world_up parallel/anti-parallel to it, where the cross product degenerates);
///   `up = right x aim_dir`. The box's own half extents come from
///   `weaponBoxHalfExtents(weaponSpec(currentWeapon(state)).slot)` -- the WEAPON's own catalogue
///   size, not the inventory slot's capacity, so e.g. a small disc launcher in a heavy's large
///   slot still draws small. `right`/`down` offsets scale with the firer's own
///   `suitRadiusMm(state.suit_type) / suitRadiusMm(SuitType::k_light)` (1.0 for Light itself, so
///   the Light numbers below are exact) -- a straight-up/down aim's muzzle offset is otherwise a
///   FIXED lateral distance from the (suit-radius-dependent) capsule axis, so a wide-enough suit
///   (medium/heavy) would place it back inside its own body; scaling both offsets by the same
///   factor keeps the offset-to-radius ratio (and therefore "outside the capsule") invariant
///   across suits. `center = eye + aim_dir * k_held_forward_mm + right * (k_held_right_mm *
///   suit_scale) - up * (k_held_down_mm * suit_scale) + aim_dir * half_extents.z` -- pushed
///   forward by its own half length so the box's BACK face sits `k_held_forward_mm` ahead of the
///   eye and its FRONT face (the muzzle, see `muzzlePoint`) `k_held_forward_mm + 2 *
///   half_extents.z` ahead. `forward` is `aim_dir` itself. Pure; the same numbers for every
///   caller (sim and both renderers) given the same `state`/`aim_dir`. `right`/`up`/`forward` may
///   come out either handedness (aim-direction-dependent); `EntityRenderer::addOrientedBox`
///   accepts both.
[[nodiscard]] inline WeaponBoxPose heldWeaponPose(PlayerState const& state,
                                                  Vec3<double> const& aim_dir) {
    Vec3<Length> const feet{state.position.x, state.position.y, state.position.z};
    Vec3<Length> const eye = feet + Vec3<Length>{0.0 * mm, 0.0 * mm, eyeHeightMm(state.suit_type)};

    Vec3<double> const world_up{0.0, 0.0, 1.0};
    bool const near_vertical = std::abs(aim_dir.z) > k_weapon_pose_near_vertical_dot;
    Vec3<double> const right =
        near_vertical ? Vec3<double>{1.0, 0.0, 0.0} : normalized(cross(aim_dir, world_up));
    Vec3<double> const up = cross(right, aim_dir);

    WeaponType const weapon = currentWeapon(state);
    Vec3<Length> const half_extents = weaponBoxHalfExtents(weaponSpec(weapon).slot);

    double const suit_scale = suitRadiusMm(state.suit_type).numerical_value_in(mm) /
                              suitRadiusMm(SuitType::k_light).numerical_value_in(mm);
    Vec3<Length> const center = eye + aim_dir * k_held_forward_mm +
                                right * (k_held_right_mm * suit_scale) -
                                up * (k_held_down_mm * suit_scale) + aim_dir * half_extents.z;

    return WeaponBoxPose{center, aim_dir, right, up, half_extents};
}

/// \brief The muzzle: the held box's front-face centre, `center + forward * half_extents.z` --
///   where a fired round spawns (`projectile.cpp`'s `spawnProjectileFromWeapon`). Guaranteed
///   outside the firer's own capsule for every suit and every aim direction (see
///   `heldWeaponPose`'s suit-scaled right/down offsets).
/// \pre Same as `heldWeaponPose`: `aim_dir` is a unit vector.
[[nodiscard]] inline Vec3<Length> muzzlePoint(PlayerState const& state,
                                              Vec3<double> const& aim_dir) {
    WeaponBoxPose const pose = heldWeaponPose(state, aim_dir);
    return pose.center + pose.forward * pose.half_extents.z;
}

/// \brief The holstered pose of inventory slot `slot` on the back: vertical boxes side by side
///   behind the capsule, yaw from `heading_dir`'s horizontal component, slot order left to right.
/// \detail `forward` is always world up (the box stands on end, its own half-length axis
///   vertical) -- `heading_dir` only decides yaw. `right = normalize(cross(horizontal, world_up))`
///   where `horizontal` is `heading_dir` with its z zeroed then renormalized (world +x when that
///   is degenerate, e.g. a purely vertical `heading_dir`); `up = -horizontal` (the "behind the
///   body" direction the boxes are pushed along). Mount point:
///   `capsule_center = feet + (0, 0, suitHeightMm(state.suit_type) / 2)`, pushed back by
///   `suitRadiusMm(state.suit_type) + k_holster_back_offset_extra_mm` along `up`, then spread
///   along `right` by `(slot_index - (k_inventory_slot_count - 1) / 2) * k_holster_spacing_mm` so
///   the five slots sit evenly either side of the spine. Half extents come from
///   `weaponBoxHalfExtents(weaponSpec(state.weapons[slot]).slot)` -- meaningless for an empty
///   slot (`k_none`), whose box the caller skips drawing rather than this function returning
///   nothing for it. Pure.
[[nodiscard]] inline WeaponBoxPose holsteredWeaponPose(PlayerState const& state,
                                                       Vec3<double> const& heading_dir,
                                                       InventorySlot slot) {
    Vec3<Length> const feet{state.position.x, state.position.y, state.position.z};
    Vec3<Length> const capsule_center =
        feet + Vec3<Length>{0.0 * mm, 0.0 * mm, suitHeightMm(state.suit_type) * 0.5};

    Vec3<double> const horizontal_raw{heading_dir.x, heading_dir.y, 0.0};
    Vec3<double> const horizontal = dot(horizontal_raw, horizontal_raw) > 1e-12
                                        ? normalized(horizontal_raw)
                                        : Vec3<double>{1.0, 0.0, 0.0};
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    Vec3<double> const forward = world_up;
    Vec3<double> const right = normalized(cross(horizontal, world_up));
    Vec3<double> const up = -horizontal;

    WeaponType const weapon = state.weapons[static_cast<std::size_t>(slot)];
    Vec3<Length> const half_extents = weaponBoxHalfExtents(weaponSpec(weapon).slot);

    Length const back_offset = suitRadiusMm(state.suit_type) + k_holster_back_offset_extra_mm;
    double const slot_index = static_cast<double>(static_cast<std::uint8_t>(slot));
    double const center_index = (static_cast<double>(k_inventory_slot_count) - 1.0) / 2.0;
    Length const lateral = (slot_index - center_index) * k_holster_spacing_mm;

    Vec3<Length> const center = capsule_center + up * back_offset + right * lateral;

    return WeaponBoxPose{center, forward, right, up, half_extents};
}

}  // namespace unbound
