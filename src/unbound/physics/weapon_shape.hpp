#pragma once

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/slot.hpp"
#include "src/unbound/physics/weapon_table.hpp"

// Data leaf: every weapon's own box silhouette, which mount on the capsule it hangs on (held vs.
// idle), and the eye-frame offset constants weapon_pose.hpp builds a pose from. Constexpr only, no
// algorithm -- see weapon_pose.hpp for the poses these numbers feed and
// docs/plans/PLAN-weapon-models-2.md's Design section (Mounts / Numbers tables) for the reasoning
// behind every value here.
namespace unbound {

/// \brief Where a weapon box hangs on the capsule: in the hand (lower right of the first-person
///   view), on the shoulder (top left), standing at the left or right side, or standing in the
///   back stack. Which one applies is `heldMount`/`idleMount` of the weapon's own category.
enum class WeaponMount : std::uint8_t { k_hand, k_shoulder, k_left_side, k_right_side, k_back };

/// \brief Box half extents per `WeaponType` -- (half width along `right`, half height along `up`,
///   half length along `forward`), the silhouette table (PLAN-weapon-models-2.md's Numbers table).
/// \detail `k_arm_throw` and `k_none` are never drawn and return (0, 0, 0); every other row is
///   strictly positive in every component; within each s/m/l family (chaingun, disc launcher,
///   grenade launcher) every component strictly increases with size; the pistol is longer and
///   narrower than the shotgun (draft: "shotgun short and broad, pistol long and thin").
[[nodiscard]] constexpr Vec3<Length> weaponBoxHalfExtents(WeaponType type) {
    switch (type) {
        case WeaponType::k_melee:
            return {15.0 * mm, 50.0 * mm, 350.0 * mm};
        case WeaponType::k_pistol:
            return {25.0 * mm, 35.0 * mm, 160.0 * mm};
        case WeaponType::k_shotgun:
            return {60.0 * mm, 50.0 * mm, 110.0 * mm};
        case WeaponType::k_thumper:
            return {55.0 * mm, 55.0 * mm, 130.0 * mm};
        case WeaponType::k_ball_launcher:
            return {55.0 * mm, 55.0 * mm, 130.0 * mm};
        case WeaponType::k_chaingun_s:
            return {60.0 * mm, 60.0 * mm, 200.0 * mm};
        case WeaponType::k_chaingun_m:
            return {70.0 * mm, 70.0 * mm, 260.0 * mm};
        case WeaponType::k_chaingun_l:
            return {110.0 * mm, 75.0 * mm, 320.0 * mm};
        case WeaponType::k_disc_launcher_s:
            return {90.0 * mm, 40.0 * mm, 180.0 * mm};
        case WeaponType::k_disc_launcher_m:
            return {105.0 * mm, 45.0 * mm, 230.0 * mm};
        case WeaponType::k_disc_launcher_l:
            return {120.0 * mm, 50.0 * mm, 280.0 * mm};
        case WeaponType::k_grenade_launcher_s:
            return {65.0 * mm, 70.0 * mm, 170.0 * mm};
        case WeaponType::k_grenade_launcher_m:
            return {75.0 * mm, 80.0 * mm, 220.0 * mm};
        case WeaponType::k_grenade_launcher_l:
            return {85.0 * mm, 90.0 * mm, 270.0 * mm};
        case WeaponType::k_mortar:
            return {100.0 * mm, 100.0 * mm, 360.0 * mm};
        case WeaponType::k_arm_throw:
        case WeaponType::k_none:
            break;
    }
    return {0.0 * mm, 0.0 * mm, 0.0 * mm};
}

/// \brief The mount of a weapon of `category` while it is the equipped slot: melee -> left side
///   (a swing moves it away from there, see weapon_pose.hpp's `meleeBladePose`), sidearm/small/
///   medium -> hand, large -> shoulder.
[[nodiscard]] constexpr WeaponMount heldMount(SlotCategory category) {
    switch (category) {
        case SlotCategory::k_melee:
            return WeaponMount::k_left_side;
        case SlotCategory::k_sidearm:
        case SlotCategory::k_small:
        case SlotCategory::k_medium:
            return WeaponMount::k_hand;
        case SlotCategory::k_large:
            return WeaponMount::k_shoulder;
    }
    return WeaponMount::k_hand;
}

/// \brief The mount of a weapon of `category` while it is NOT the equipped slot: melee -> left
///   side, sidearm -> right side, small/medium/large -> back.
[[nodiscard]] constexpr WeaponMount idleMount(SlotCategory category) {
    switch (category) {
        case SlotCategory::k_melee:
            return WeaponMount::k_left_side;
        case SlotCategory::k_sidearm:
            return WeaponMount::k_right_side;
        case SlotCategory::k_small:
        case SlotCategory::k_medium:
        case SlotCategory::k_large:
            return WeaponMount::k_back;
    }
    return WeaponMount::k_back;
}

/// \brief Ticks `PlayerState::slot_switch_ticks` starts at on a slot change (15 = 150 ms) -- CSV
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
///   first-person view; 26.6 degrees left of centre at the forward offset above).
inline constexpr MilliMeterF64 k_shoulder_muzzle_left_mm = 350.0 * mm;
/// \brief `weaponPose`'s shoulder-mount muzzle offset above the eye (top-left of the first-person
///   view; 16 degrees up at the forward offset above).
inline constexpr MilliMeterF64 k_shoulder_muzzle_up_mm = 200.0 * mm;

/// \brief `throwOrigin`'s offset ahead of the eye -- mirrors the shoulder muzzle (draft: "throws
///   spawn from the top-right for symmetry").
inline constexpr MilliMeterF64 k_throw_origin_forward_mm = 700.0 * mm;
/// \brief `throwOrigin`'s offset to the right of the eye (top-right of the first-person view).
inline constexpr MilliMeterF64 k_throw_origin_right_mm = 350.0 * mm;
/// \brief `throwOrigin`'s offset above the eye (top-right of the first-person view).
inline constexpr MilliMeterF64 k_throw_origin_up_mm = 200.0 * mm;

/// \brief `weaponPose`'s left/right side mount's clearance beyond the capsule surface plus the
///   box's own half width: a mounted box's inner face sits this far off the capsule.
inline constexpr MilliMeterF64 k_side_mount_gap_mm = 40.0 * mm;

/// \brief `weaponPose`'s back mount distance behind a suit's own capsule radius (Phase B's holster
///   value, renamed): the boxes sit `suitRadiusMm(suit) + k_back_mount_offset_extra_mm` out from
///   the spine.
inline constexpr MilliMeterF64 k_back_mount_offset_extra_mm = 60.0 * mm;
/// \brief `weaponPose`'s back mount lateral spacing between the small/medium/large slots (Phase
///   B's holster value, renamed).
inline constexpr MilliMeterF64 k_back_mount_spacing_mm = 100.0 * mm;

/// \brief `weaponPose`'s back mount: the gap between the back thruster sphere's top
///   (`thrusterLayout(suit)[0]`, physics/thruster_layout.hpp) and the lowest box face -- raises
///   the back stack clear of the main booster jet (draft: "weapons stored on the back sometimes
///   clip with the main booster jet").
inline constexpr MilliMeterF64 k_back_mount_thruster_gap_mm = 40.0 * mm;

/// \brief `meleeBladePose`'s pivot height below the eye -- shoulder height, readable in first
///   person (the blade tip sits 17 degrees below the eye line at full reach).
inline constexpr MilliMeterF64 k_melee_pivot_below_eye_mm = 400.0 * mm;

}  // namespace unbound
