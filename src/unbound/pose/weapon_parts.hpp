#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/weapon_shape.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/loadout.hpp"

// Data leaf for how a weapon, the arm and a disc are drawn, never read by the simulation: the idle
// mounts, the parts-list capacity, crossbow limb counts, the arm's segment and joint sizes, the
// grip inset, the grapple launcher's box, the melee blade's pivot height and the drawn disc size.
// Constexpr only, no algorithm. The geometry the simulation reads stays in
// physics/weapon_shape.hpp.
namespace unbound {

/// \brief The mount of a weapon of `category` while it is NOT the equipped slot: melee -> left
///   side, sidearm -> right side, small/medium -> back, large -> behind the left shoulder
///   (PLAN-weapon-presentation: the large-category weapon no longer stands in the back stack).
[[nodiscard]] constexpr WeaponMount idleMount(weapon::WeaponCategoryType category) {
    switch (category) {
        case weapon::WeaponCategoryType::k_melee:
            return WeaponMount::k_left_side;
        case weapon::WeaponCategoryType::k_side_arm:
            return WeaponMount::k_right_side;
        case weapon::WeaponCategoryType::k_small:
        case weapon::WeaponCategoryType::k_medium:
            return WeaponMount::k_back;
        case weapon::WeaponCategoryType::k_large:
            return WeaponMount::k_left_shoulder_stowed;
        default:
            return WeaponMount::k_back;
    }
}

/// \brief `idleMount(weapon::describe(weapons[slot]).category)`, except `slot ==
/// InventorySlot::k_arm` ->
///   `k_right_shoulder` (PLAN-weapon-presentation: the arm-slot weapon is never in the back stack
///   -- its idle presentation is the arm-held pose `arm_pose.hpp`'s `armWeaponBoxPose` computes,
///   not a `weaponPose` mount; this fallback only keeps the function total for a direct caller).
///   Keys on the WEAPON's own catalogue category, same as `heldMountForSlot`.
/// \pre `slot < k_inventory_slot_count`.
[[nodiscard]] constexpr WeaponMount idleMountForSlot(
    InventorySlot slot, std::array<weapon::WeaponType, k_inventory_slot_count> const& weapons) {
    if (slot == InventorySlot::k_arm) return WeaponMount::k_right_shoulder;
    return idleMount(weapon::describe(weapons[static_cast<std::size_t>(slot)]).category);
}

/// \brief `meleeBladePose`'s pivot height below the eye -- shoulder height, readable in first
///   person (the blade tip sits 17 degrees below the eye line at full reach).
inline constexpr MilliMeterF64 k_melee_pivot_below_eye_mm = 400.0 * mm;

/// \brief How far forward of a held box's own rear face the arm's hand grips it (`arm_pose.hpp`'s
///   `armWeaponBoxPose`/the grapple's own held grip) -- PLAN-weapon-presentation "Railgun held by
///   the arm". Zero (the hand sits exactly on the box's own rear face): fix round 2 (art critic,
///   `railgun_idle_side_heavy`) found the original 150mm inset left the box's own tail extending
///   150mm PAST the hand back through the forearm segment, poking through it -- a positive inset
///   pulls the grip forward of the rear face, which only reads correctly if something (a real
///   hand mesh) fills the gap behind it; the arm has no such mesh, so the rear face itself must
///   be at the hand.
inline constexpr MilliMeterF64 k_arm_grip_inset_mm = 0.0 * mm;

/// \brief The grapple launcher's own box envelope (`ArmItem::k_grapple`, `arm_pose.hpp`'s
///   `armWeaponBoxPose`) -- fix round 2 (art critic, `grapple_side_light`/`grapple_first`): there
///   was no launcher drawn at all, so the cord appeared to start in empty air. There is no
///   `weapon::WeaponType` for the grapple (it never occupies an inventory slot), so this is its own
///   named envelope rather than a `weaponBoxHalfExtents` row -- a plain box, similar scale to the
///   sidearm/small weapon boxes, grip at the hand, muzzle end exactly `grappleMuzzlePoint`.
inline constexpr Vec3<Length> k_grapple_launcher_half_extents_mm{40.0 * mm, 40.0 * mm, 250.0 * mm};

/// \brief Upper bound of `weaponParts(...).size()` over every weapon (chaingun L: 1 block + 8
///   barrels).
inline constexpr std::size_t k_weapon_part_max = 9;

/// \brief Crossbow limbs (PLAN-impaler): impaler / ex-tip impaler s 2, m 4, l 6; 0 for every other
///   weapon.
[[nodiscard]] constexpr int crossbowLimbCount(weapon::WeaponType type) {
    switch (type) {
        case weapon::WeaponType::k_impaler_s:
        case weapon::WeaponType::k_impaler_ex_s:
            return 2;
        case weapon::WeaponType::k_impaler_m:
        case weapon::WeaponType::k_impaler_ex_m:
            return 4;
        case weapon::WeaponType::k_impaler_l:
        case weapon::WeaponType::k_impaler_ex_l:
            return 6;
        default:
            return 0;
    }
}

/// \brief The drawn radius of a `k_disc` or the shuriken (a kinetic disc) launched by `weapon`:
/// disc s/m/l
///   100/130/160 mm, shuriken s/m/l (PLAN-shuriken-launcher) 90/115/140 mm, 160 mm for any other
///   weapon. Never above the kind's own physics radius.
[[nodiscard]] constexpr MilliMeterF64 discRenderRadiusMm(weapon::WeaponType weapon) {
    switch (weapon) {
        case weapon::WeaponType::k_disc_launcher_s:
            return 100.0 * mm;
        case weapon::WeaponType::k_disc_launcher_m:
            return 130.0 * mm;
        case weapon::WeaponType::k_disc_launcher_l:
            return 160.0 * mm;
        case weapon::WeaponType::k_shuriken_launcher_s:
            return 90.0 * mm;
        case weapon::WeaponType::k_shuriken_launcher_m:
            return 115.0 * mm;
        case weapon::WeaponType::k_shuriken_launcher_l:
            return 140.0 * mm;
        default:
            return 160.0 * mm;
    }
}

/// \brief Whether `kind` is drawn as a flat disc (`render::discPose`): `k_disc` or the shuriken (a
/// kinetic disc)
///   (PLAN-shuriken-launcher) -- everything else draws as a sphere/capsule instead.
[[nodiscard]] constexpr bool isDiscLikeProjectile(weapon::ProjectileType kind) {
    return kind == weapon::ProjectileType::k_disc || kind == weapon::ProjectileType::k_disc;
}

/// \brief A drawn disc's half thickness as a fraction of its drawn radius.
inline constexpr double k_disc_half_thickness_fraction = 0.12;

/// \brief Arm segment length for a Light; multiplied by `suitOffsetScale(suit)` like every other
///   arm/eye-frame distance in this header. PLAN-arm-kinematics retuned this to the draft's
///   "3x 30cm instead of 2x 40cm" for the three-segment chain (`physics/arm_chain.hpp`) that
///   replaced the old two-link elbow IK; the developer's 2026-09-15 decision (unblocking the
///   art-critic) made it suit-scaled again ("same overall picture" at every size, so the hand
///   still reaches the suit-scaled `throwOrigin`) after the 2026-09-07 art-critic fix round 1 had
///   made the old two-link length a literal.
inline constexpr MilliMeterF64 k_arm_segment_length_mm = 300.0 * mm;
/// \brief Arm segment (cylinder/joint-sphere) radius for a Light; multiplied by
///   `suitOffsetScale(suit)`.
inline constexpr MilliMeterF64 k_arm_segment_radius_mm = 40.0 * mm;

/// \brief Hand sphere radius as a multiple of the segment radius -- developer's 2026-09-15
///   decision: "not much thicker than the segments" (down from 1.4, alongside the joint spheres'
///   own drop from 1.75).
inline constexpr double k_arm_hand_radius_scale = 1.2;

/// \brief The root joint's drawn sphere radius, as a multiple of the segment radius
///   (`k_arm_segment_radius_mm`) -- stands proud of the segment cylinders (both render backends
///   trim the first cylinder's drawn start to this sphere's own surface) without reading as much
///   thicker than the arm itself. Developer's 2026-09-15 decision ("joints shall not be much
///   thicker than the segments... the spheres are stand-ins, don't over-invest") dropped this
///   from 1.75 (originally sized to clear the back-mounted weapon stack) into the 1.0-1.2 range.
inline constexpr double k_arm_root_joint_radius_scale = 1.1;

/// \brief The elbow joint's drawn sphere radius, as a multiple of the segment radius
///   (`k_arm_segment_radius_mm`). Shares `k_arm_root_joint_radius_scale`'s own value (both read
///   as "a joint, barely thicker than the segment"); kept as its own named constant because the
///   two read differently even though they currently agree numerically. Both render backends trim
///   each of the two segment cylinders' end nearest the elbow to this sphere's own surface, same
///   as the root's own single trimmed segment.
inline constexpr double k_arm_elbow_joint_radius_scale = k_arm_root_joint_radius_scale;

/// \brief `armPose`'s own clearance above the feet and below the head for `hand`, `joint_1` and
///   `joint_2` (round-2 art-critic finding: the windup/return swing put the forearm's hand below
///   the feet, into the ground): the floor is `feet.z + this`, the ceiling is
///   `feet.z + suit::describe(suit).height - this`.
inline constexpr MilliMeterF64 k_arm_pose_z_margin_mm = 80.0 * mm;

/// \brief How far inside `suit::describe(suit).radius + segment_radius` a point on an arm segment
///   may sit before `armPose` is considered to be clipping the capsule -- developer's 2026-09-15
///   decision: "slight clipping with the capsule is accepted (the capsule over-approximates the
///   suit)", so capsule clearance is a tolerance rather than a hard rule. ~60mm: comfortably more
///   than the worst measured dip (PLAN-arm-kinematics fix round 2, ~24mm for a Medium/Heavy during
///   `k_return`) while still catching a genuinely broken pose (a joint buried deep inside the
///   capsule, not just grazing its own over-approximation).
inline constexpr MilliMeterF64 k_arm_capsule_clip_tolerance_mm = 60.0 * mm;

}  // namespace unbound
