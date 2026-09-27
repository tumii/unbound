#pragma once

#include <array>
#include <cstdint>
#include <numbers>
#include <span>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

// Data leaf: the mount a held weapon hangs on and the eye-frame offset constants weapon_pose.hpp
// builds the envelope, muzzle and throw origin from. Constexpr only, no algorithm. Every weapon's
// box envelope and parts live in //unbound/modelling:weapon; the drawn-only constants (idle
// mounts, disc sizes, grip) live in pose/weapon_parts.hpp.
namespace unbound {

/// \brief Where a weapon box hangs on the capsule: in the hand (lower right of the first-person
///   view), on the shoulder (top left), standing at the left or right side, standing in the back
///   stack, on the right shoulder (top right, PLAN-arm-alternatives: the arm-slot weapon's own
///   held mount, mirroring the large slot's `k_shoulder`), or behind the left shoulder
///   (PLAN-weapon-presentation: the large-category weapon's own idle mount, replacing `k_back` for
///   that category so a heavy weapon no longer stands in the back stack). Which one applies is
///   `heldMount`/`idleMount` of the weapon's own category (`weapon::WeaponCategoryType`) -- read
///   straight off the melee slot's fixed category, or (PLAN-loadout-free-slots: the four numbered
///   weapon positions carry no category of their own) off the occupying weapon's own category via
///   `heldMountForSlot`/`idleMountForSlot` -- the same two functions `InventorySlot::k_arm` also
///   uses, forcing `k_right_shoulder` regardless of category.
enum class WeaponMount : std::uint8_t {
    k_hand,
    k_shoulder,
    k_left_side,
    k_right_side,
    k_back,
    k_right_shoulder,
    k_left_shoulder_stowed
};

/// \brief The mount of a weapon of `category` while it is the equipped slot: melee -> left side
///   (a swing moves it away from there, see weapon_pose.hpp's `meleeBladePose`), sidearm/small/
///   medium -> hand, large -> shoulder.
[[nodiscard]] constexpr WeaponMount heldMount(weapon::WeaponCategoryType category) {
    switch (category) {
        case weapon::WeaponCategoryType::k_melee:
            return WeaponMount::k_left_side;
        case weapon::WeaponCategoryType::k_side_arm:
        case weapon::WeaponCategoryType::k_small:
        case weapon::WeaponCategoryType::k_medium:
            return WeaponMount::k_hand;
        case weapon::WeaponCategoryType::k_large:
            return WeaponMount::k_shoulder;
        default:
            return WeaponMount::k_hand;
    }
}

/// \brief `heldMount(weapon::describe(weapons[slot]).category)`, except `slot ==
/// InventorySlot::k_arm` ->
///   `k_right_shoulder` (PLAN-arm-alternatives, draft: "weapon is drawn above right shoulder --
///   mirror large weapon slot") regardless of the arm weapon's own category. Keys on the WEAPON's
///   own catalogue category (PLAN-loadout-free-slots: a slot is a position, not a size), not on
///   which numbered position it sits in -- a mortar in `k_weapon_1` still hangs like a large
///   weapon.
/// \pre `slot < k_inventory_slot_count`.
[[nodiscard]] constexpr WeaponMount heldMountForSlot(
    InventorySlot slot, std::array<weapon::WeaponType, k_inventory_slot_count> const& weapons) {
    if (slot == InventorySlot::k_arm) return WeaponMount::k_right_shoulder;
    return heldMount(weapon::describe(weapons[static_cast<std::size_t>(slot)]).category);
}

/// \brief Ticks the weapon-swap animation lasts after `PlayerState::slots.switched_at` (15 = 150
/// ms) -- CSV
///   "Weapon switching will be almost instantaneously".
inline constexpr std::uint8_t k_slot_switch_ticks = 15;

/// \brief `weaponPose`'s hand-mount muzzle offset from the eye, in the aim frame: how far ahead of
///   the eye the muzzle sits (today's 300 mm back-face offset plus a 520 mm medium box).
inline constexpr MilliMeterF64 k_hand_muzzle_forward_mm = 800.0 * mm;
/// \brief `weaponPose`'s hand-mount muzzle offset to the right of the eye (lower-right of the
///   first-person view).
inline constexpr MilliMeterF64 k_hand_muzzle_right_mm = 220.0 * mm;
/// \brief `weaponPose`'s hand-mount muzzle offset below the eye (lower-right of the first-person
///   view).
inline constexpr MilliMeterF64 k_hand_muzzle_down_mm = 260.0 * mm;

/// \brief `weaponPose`'s shoulder-mount muzzle offset ahead of the eye.
inline constexpr MilliMeterF64 k_shoulder_muzzle_forward_mm = 700.0 * mm;
/// \brief `weaponPose`'s shoulder-mount muzzle offset to the left of the eye (top-left of the
///   first-person view; 26.6 degrees left of centre at the forward offset above). Shared with
///   `k_right_shoulder`'s own mirrored (right-of-eye) offset -- do not retune this in isolation:
///   `MuzzleIsOutsideTheCapsuleForEverySuitEveryDefaultLoadoutWeaponAndEveryAim`
///   (weapon_pose_test.cc) pins that this stays large enough to clear a heavy suit's capsule for
///   every aim. `throwOrigin`'s own offsets (`k_throw_origin_right_mm`/`up_mm`) no longer mirror
///   this one (2026-09-07 developer finding, "the throwing position does not have to be too far
///   forward" -- see `k_throw_origin_forward_mm`'s own doc). The right-shoulder mock's own
///   on-screen footprint (not this offset) is what PLAN-arm-alternatives fix round 1 shrinks for
///   the first-person HUD-corner overlap -- see `weaponBoxHalfExtents(k_railgun)`.
inline constexpr MilliMeterF64 k_shoulder_muzzle_left_mm = 350.0 * mm;
/// \brief `weaponPose`'s shoulder-mount muzzle offset above the eye (top-left of the first-person
///   view; 16 degrees up at the forward offset above). See `k_shoulder_muzzle_left_mm`'s own
///   doc for why this is shared, load-bearing, and not the fix round 1 retuned in isolation.
inline constexpr MilliMeterF64 k_shoulder_muzzle_up_mm = 200.0 * mm;

/// \brief `throwOrigin`'s offset ahead of the eye -- negative (behind the eye, near the shoulder)
///   since the 2026-09-07 developer finding "throwing position does maybe not have to be too far
///   forward of the capsule": the old 700mm (mirroring the shoulder muzzle) put the release point
///   far enough in front of the body that the `k_return` swing back to the idle fold had to cut
///   through the capsule to get there. Verified (arm_pose_test.cc / the "no frame intersects the
///   capsule" pin) together with `k_throw_origin_right_mm`/`up_mm` and the arm's own keyframes
///   (`arm_pose.hpp`'s `armKeyframes`) -- retuning any one of these in isolation can reopen the
///   same clipping.
inline constexpr MilliMeterF64 k_throw_origin_forward_mm = -200.0 * mm;
/// \brief `throwOrigin`'s offset to the right of the eye (top-right of the first-person view). No
///   longer required to equal `k_shoulder_muzzle_left_mm` (see that constant's own doc) -- grown
///   alongside `k_throw_origin_forward_mm`'s own retune to keep the release point clear of the
///   capsule now that it sits behind the eye instead of far ahead of it, and again (2026-09-07
///   art-critic fix round 1) once `k_arm_segment_length_mm` stopped scaling with `suitOffsetScale`
///   -- a fixed segment length reaches a fixed distance from `root` regardless of suit, so
///   `throwOrigin` needs more headroom now to clear a Medium/Heavy's own (still suit-scaled)
///   capsule at the same fixed reach.
inline constexpr MilliMeterF64 k_throw_origin_right_mm = 600.0 * mm;
/// \brief `throwOrigin`'s offset above the eye (top-right of the first-person view). See
///   `k_throw_origin_forward_mm`'s own doc.
inline constexpr MilliMeterF64 k_throw_origin_up_mm = 250.0 * mm;

/// \brief `weaponPose`'s left/right side mount's clearance beyond the capsule surface plus the
///   box's own half width: a mounted box's inner face sits this far off the capsule.
inline constexpr MilliMeterF64 k_side_mount_gap_mm = 40.0 * mm;

/// \brief `weaponPose`'s back mount distance behind a suit's own capsule radius (Phase B's holster
///   value, renamed): the boxes sit `suit::describe(suit).radius + k_back_mount_offset_extra_mm`
///   out from the spine.
inline constexpr MilliMeterF64 k_back_mount_offset_extra_mm = 60.0 * mm;
/// \brief `weaponPose`'s back mount lateral spacing between the small/medium/large slots (Phase
///   B's holster value, renamed).
inline constexpr MilliMeterF64 k_back_mount_spacing_mm = 100.0 * mm;

/// \brief `weaponPose`'s back mount: the gap between the back thruster sphere's top
///   (`thrusterLayout(suit)[0]`, physics/thruster_layout.hpp) and the lowest box face -- raises
///   the back stack clear of the main booster jet (draft: "weapons stored on the back sometimes
///   clip with the main booster jet").
inline constexpr MilliMeterF64 k_back_mount_thruster_gap_mm = 40.0 * mm;

/// \brief `WeaponMount::k_left_shoulder_stowed`'s own clearance beyond the capsule surface plus
///   the box's own half depth (`half_extents.y`) -- the stowed box's inner face sits this far off
///   the capsule (PLAN-weapon-presentation "Heavy weapon stow").
inline constexpr MilliMeterF64 k_stow_gap_mm = 60.0 * mm;

/// \brief `WeaponMount::k_left_shoulder_stowed`'s own drop below the shoulder thrusters' own
///   height (PLAN-weapon-presentation "Heavy weapon stow") -- pulls the stowed box down from the
///   thruster line so it reads as hanging off the shoulder rather than floating above it.
inline constexpr MilliMeterF64 k_stow_drop_mm = 150.0 * mm;

}  // namespace unbound
