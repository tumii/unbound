#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

// Data leaf for how a weapon, the arm and a disc are drawn, never read by the simulation: the arm's
// joint sizes, the grip inset, the melee blade's pivot height and
// the drawn disc size. Constexpr only, no algorithm. Every weapon's envelope, parts, part-count
// bound, crossbow limb count and the grapple launcher's box live in //unbound/modelling:weapon;
// carrier rests in //unbound/modelling:suit.
namespace unbound {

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

/// \brief Where the utility arm holds its arm-slot weapon while it is idle (not drawn), as a
///   fraction of the box's length (`2 * half_extents.z`) forward of its rear face: the idle grip
///   inset is `k_arm_idle_grip_fraction * 2 * half_extents.z` (`armWeaponBoxPose`,
///   `detail::idleArmWeaponDrop`). Source: developer 2026-09-28, "the railgun need not be gripped
///   at its end"; the value is the smallest multiple of 1/20 for which the light suit's idle
///   railgun top stays at or below `idleArmWeaponTopZ` with the derived utility arm
///   (PLAN-weapon-carrier-arms), applied to every suit and weapon alike. The drawn (firing) hold
///   keeps `k_arm_grip_inset_mm`.
inline constexpr double k_arm_idle_grip_fraction = 0.2;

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

/// \brief Hand sphere radius as a multiple of the segment radius -- developer's 2026-09-15
///   decision: "not much thicker than the segments" (down from 1.4, alongside the joint spheres'
///   own drop from 1.75).
inline constexpr double k_arm_hand_radius_scale = 1.2;

/// \brief The root joint's drawn sphere radius, as a multiple of the segment radius
///   (`ArmGeometry::segment_radius`, //unbound/modelling:suit) -- stands proud of the segment
///   cylinders (both render backends trim the first cylinder's drawn start to this sphere's own
///   surface) without reading as much thicker than the arm itself. Developer's 2026-09-15 decision
///   ("joints shall not be much thicker than the segments... the spheres are stand-ins, don't
///   over-invest") dropped this from 1.75 (originally sized to clear the back-mounted weapon stack)
///   into the 1.0-1.2 range.
inline constexpr double k_arm_root_joint_radius_scale = 1.1;

/// \brief The elbow joint's drawn sphere radius, as a multiple of the segment radius
///   (`ArmGeometry::segment_radius`). Shares `k_arm_root_joint_radius_scale`'s own value (both read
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

/// \brief How far a point on an arm segment may sit inside the suit's body (every `suitBody` part
///   except the backpack the arm is mounted on, grown by `segment_radius`) before `armPose` is
///   considered to be clipping it. The developer's 2026-09-15 decision ("slight clipping ... is
///   accepted") allowed 60 mm against the capsule, which over-approximated the suit. Against the
///   body (PLAN-suit-body-model) no dip needs absorbing: for grenade, protector and flag, every
///   suit, phase and progress at the four cardinal aims, every segment point clears those parts by
///   at least `segment_radius`, so the tolerance is 0.
inline constexpr MilliMeterF64 k_arm_body_clip_tolerance_mm = 0.0 * mm;

}  // namespace unbound
