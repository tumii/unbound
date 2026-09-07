#pragma once

#include <array>
#include <cstdint>
#include <span>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/projectile_properties.hpp"
#include "src/unbound/physics/slot.hpp"
#include "src/unbound/physics/weapon_table.hpp"

// Data leaf: every weapon's own box silhouette, which mount on the capsule it hangs on (held vs.
// idle), and the eye-frame offset constants weapon_pose.hpp builds a pose from. Constexpr only, no
// algorithm -- see weapon_pose.hpp for the poses these numbers feed and
// docs/plans/PLAN-weapon-models-2.md's Design section (Mounts / Numbers tables) for the reasoning
// behind every value here.
namespace unbound {

/// \brief Where a weapon box hangs on the capsule: in the hand (lower right of the first-person
///   view), on the shoulder (top left), standing at the left or right side, standing in the back
///   stack, or on the right shoulder (top right, PLAN-arm-alternatives: the arm-slot weapon's own
///   held mount, mirroring the large slot's `k_shoulder`). Which one applies is
///   `heldMount`/`idleMount` of the weapon's own category for slots `k_sidearm`..`k_large`, or
///   `heldMountForSlot`/`idleMountForSlot` for `InventorySlot::k_arm`.
enum class WeaponMount : std::uint8_t {
    k_hand,
    k_shoulder,
    k_left_side,
    k_right_side,
    k_back,
    k_right_shoulder
};

/// \brief Clearance a chaingun barrel's own tube wall keeps beyond the round it fires, added to
///   the round's physics radius below to get the barrel's own drawn radius.
inline constexpr MilliMeterF64 k_chaingun_barrel_wall_mm = 10.0 * mm;

/// \brief A chaingun barrel's own drawn radius (every size fires the same `k_chaingun_round`,
///   so this is one value for s/m/l alike): the round's own physics radius
///   (`physicsPropertiesForProjectile`) plus `k_chaingun_barrel_wall_mm`, so the barrel can
///   plausibly contain the round it fires (2026-09-07 developer finding "increase their size so
///   they would fit the bullets" -- the previous 14mm barrels were thinner than half the round's
///   own 60mm radius).
inline constexpr MilliMeterF64 k_chaingun_barrel_radius_mm =
    physicsPropertiesForProjectile(ProjectileKind::k_chaingun_round).radius_mm +
    k_chaingun_barrel_wall_mm;

/// \brief Box half extents per `WeaponType` -- (half width along `right`, half height along `up`,
///   half length along `forward`), the silhouette table (PLAN-weapon-models-2.md's Numbers table).
/// \detail `k_arm_throw` and `k_none` are never drawn and return (0, 0, 0); every other row is
///   strictly positive in every component; within each s/m/l family (chaingun, disc launcher,
///   grenade launcher) every component strictly increases with size; the pistol is longer and
///   narrower than the shotgun (draft: "shotgun short and broad, pistol long and thin"). The
///   railgun (PLAN-arm-alternatives) is a plain cylinder envelope (draft "cylinder as mock") --
///   deliberately compact (smaller than every other weapon's own envelope): fix round 1
///   (art-critic) shrank it from 40/40/300mm to 22/22/170mm and fix round 2 shrinks it again to
///   16/16/130mm, so the shoulder-mounted mock's first-person footprint clears the HUD's own
///   top-right ping/fps corner text without touching the shared muzzle-offset constants
///   (`k_shoulder_muzzle_left_mm`/`up_mm`) other weapons, the pinned right-shoulder/shoulder
///   mirror (`WeaponPoseTest.RightShoulderMirrorsTheShoulderMountForALevelAimOnEverySuit`), and
///   `throwOrigin` all depend on. The chaingun s/m/l width/height (x/y) grew (2026-09-07 developer
///   finding, see `k_chaingun_barrel_radius_mm`) to stay wide enough to contain the enlarged
///   barrel cluster (`weaponParts`) at every spin angle; the forward length (z) is unchanged.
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
            return {160.0 * mm, 160.0 * mm, 200.0 * mm};
        case WeaponType::k_chaingun_m:
            return {200.0 * mm, 200.0 * mm, 260.0 * mm};
        case WeaponType::k_chaingun_l:
            return {370.0 * mm, 225.0 * mm, 320.0 * mm};
        case WeaponType::k_disc_launcher_s:
            return {90.0 * mm, 22.0 * mm, 200.0 * mm};
        case WeaponType::k_disc_launcher_m:
            return {105.0 * mm, 27.0 * mm, 250.0 * mm};
        case WeaponType::k_disc_launcher_l:
            return {120.0 * mm, 32.0 * mm, 300.0 * mm};
        case WeaponType::k_grenade_launcher_s:
            return {65.0 * mm, 70.0 * mm, 170.0 * mm};
        case WeaponType::k_grenade_launcher_m:
            return {75.0 * mm, 80.0 * mm, 220.0 * mm};
        case WeaponType::k_grenade_launcher_l:
            return {85.0 * mm, 90.0 * mm, 270.0 * mm};
        case WeaponType::k_mortar:
            return {100.0 * mm, 100.0 * mm, 360.0 * mm};
        case WeaponType::k_railgun:
            return {16.0 * mm, 16.0 * mm, 130.0 * mm};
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

/// \brief `heldMount(category)`, except `slot == InventorySlot::k_arm` -> `k_right_shoulder`
///   (PLAN-arm-alternatives, draft: "weapon is drawn above right shoulder -- mirror large weapon
///   slot") regardless of the arm weapon's own category.
[[nodiscard]] constexpr WeaponMount heldMountForSlot(InventorySlot slot, SlotCategory category) {
    if (slot == InventorySlot::k_arm) return WeaponMount::k_right_shoulder;
    return heldMount(category);
}

/// \brief `idleMount(category)`, except `slot == InventorySlot::k_arm` -> `k_back` (the arm
///   weapon idles in the back stack at its own lateral index, `InventorySlot::k_arm`'s wire
///   index).
[[nodiscard]] constexpr WeaponMount idleMountForSlot(InventorySlot slot, SlotCategory category) {
    if (slot == InventorySlot::k_arm) return WeaponMount::k_back;
    return idleMount(category);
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
///   first-person view; 26.6 degrees left of centre at the forward offset above). Shared with
///   `k_right_shoulder`'s own mirrored (right-of-eye) offset and with `throwOrigin`'s own
///   constants (`k_throw_origin_right_mm`/`up_mm`, chosen to equal these) -- do not retune this
///   in isolation: `MuzzleIsOutsideTheCapsuleForEverySuitEveryDefaultLoadoutWeaponAndEveryAim`
///   (weapon_pose_test.cc) pins that this stays large enough to clear a heavy suit's capsule for
///   every aim, and `ThrowOriginTest.MatchesTheFormulaAndIsTheMirrorOfTheShoulderMuzzle` pins the
///   `throwOrigin` mirror. The right-shoulder mock's own on-screen footprint (not this offset) is
///   what PLAN-arm-alternatives fix round 1 shrinks for the first-person HUD-corner overlap --
///   see `weaponBoxHalfExtents(k_railgun)`.
inline constexpr MilliMeterF64 k_shoulder_muzzle_left_mm = 350.0 * mm;
/// \brief `weaponPose`'s shoulder-mount muzzle offset above the eye (top-left of the first-person
///   view; 16 degrees up at the forward offset above). See `k_shoulder_muzzle_left_mm`'s own
///   doc for why this is shared, load-bearing, and not the fix round 1 retuned in isolation.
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

/// \brief A weapon part's solid: a box (half extents along right/up/forward) or a cylinder whose
///   axis is the weapon's `forward` (`half_extents = (radius, radius, half_length)`).
enum class WeaponPartShape : std::uint8_t { k_box, k_cylinder };

/// \brief One solid of a weapon in the weapon's own frame (`WeaponBoxPose`'s right/up/forward):
///   `offset` is the part centre from the envelope centre; `spins` marks a chaingun barrel, whose
///   `offset` `weaponPartPoses` rotates about the line through `spin_axis_offset` parallel to
///   `forward` by the spin angle.
struct WeaponPart {
    WeaponPartShape shape = WeaponPartShape::k_box;
    Vec3<Length> offset{};
    Vec3<Length> half_extents{};
    bool spins = false;
    Vec3<Length> spin_axis_offset{};
};

/// \brief Upper bound of `weaponParts(...).size()` over every weapon (chaingun L: 1 block + 8
///   barrels).
inline constexpr std::size_t k_weapon_part_max = 9;

namespace detail {

inline constexpr std::array<WeaponPart, 2> k_shotgun_parts{{
    {WeaponPartShape::k_box, {32.0 * mm, 0.0 * mm, 0.0 * mm}, {25.0 * mm, 45.0 * mm, 110.0 * mm}},
    {WeaponPartShape::k_box, {-32.0 * mm, 0.0 * mm, 0.0 * mm}, {25.0 * mm, 45.0 * mm, 110.0 * mm}},
}};

// The railgun's mock body (PLAN-arm-alternatives, draft "cylinder as mock"): one cylinder filling
// the envelope exactly (weaponBoxHalfExtents(k_railgun)), so it draws as a cyan tube rather than
// weaponPartPoses' default box fallback.
inline constexpr std::array<WeaponPart, 1> k_railgun_parts{{
    {WeaponPartShape::k_cylinder,
     {0.0 * mm, 0.0 * mm, 0.0 * mm},
     {16.0 * mm, 16.0 * mm, 130.0 * mm}},
}};

// Ring offsets (right, up) for each family's barrel angles, precomputed (CSV barrel counts;
// angles per the Design section's "Numbers" table) so weaponParts stays data-only, no trig. Ring
// radii grew alongside the envelope (weaponBoxHalfExtents) to keep k_chaingun_barrel_radius_mm's
// enlarged barrels both clear of each other and inside their envelope at every spin angle
// (2026-09-07 developer finding, "increase their size so they would fit the bullets").
inline constexpr std::array<WeaponPart, 4> k_chaingun_s_parts{{
    {WeaponPartShape::k_box,
     {0.0 * mm, 0.0 * mm, -120.0 * mm},
     {160.0 * mm, 160.0 * mm, 80.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {0.0 * mm, 85.0 * mm, 80.0 * mm},
     {k_chaingun_barrel_radius_mm, k_chaingun_barrel_radius_mm, 120.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {-73.61215932167728 * mm, -42.50000000000001 * mm, 80.0 * mm},
     {k_chaingun_barrel_radius_mm, k_chaingun_barrel_radius_mm, 120.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {73.61215932167727 * mm, -42.500000000000036 * mm, 80.0 * mm},
     {k_chaingun_barrel_radius_mm, k_chaingun_barrel_radius_mm, 120.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm}},
}};

inline constexpr std::array<WeaponPart, 6> k_chaingun_m_parts{{
    {WeaponPartShape::k_box,
     {0.0 * mm, 0.0 * mm, -160.0 * mm},
     {200.0 * mm, 200.0 * mm, 100.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {0.0 * mm, 125.0 * mm, 100.0 * mm},
     {k_chaingun_barrel_radius_mm, k_chaingun_barrel_radius_mm, 160.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {-118.88206453689419 * mm, 38.62712429686844 * mm, 100.0 * mm},
     {k_chaingun_barrel_radius_mm, k_chaingun_barrel_radius_mm, 160.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {-73.47315653655916 * mm, -101.12712429686842 * mm, 100.0 * mm},
     {k_chaingun_barrel_radius_mm, k_chaingun_barrel_radius_mm, 160.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {73.47315653655912 * mm, -101.12712429686844 * mm, 100.0 * mm},
     {k_chaingun_barrel_radius_mm, k_chaingun_barrel_radius_mm, 160.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {118.8820645368942 * mm, 38.627124296868395 * mm, 100.0 * mm},
     {k_chaingun_barrel_radius_mm, k_chaingun_barrel_radius_mm, 160.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm}},
}};

inline constexpr std::array<WeaponPart, 9> k_chaingun_l_parts{{
    {WeaponPartShape::k_box,
     {0.0 * mm, 0.0 * mm, -200.0 * mm},
     {190.0 * mm, 190.0 * mm, 120.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {190.0 * mm + 74.24621202458749 * mm, 74.24621202458748 * mm, 120.0 * mm},
     {k_chaingun_barrel_radius_mm, k_chaingun_barrel_radius_mm, 200.0 * mm},
     true,
     {190.0 * mm, 0.0 * mm, 0.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {190.0 * mm + -74.24621202458748 * mm, 74.24621202458749 * mm, 120.0 * mm},
     {k_chaingun_barrel_radius_mm, k_chaingun_barrel_radius_mm, 200.0 * mm},
     true,
     {190.0 * mm, 0.0 * mm, 0.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {190.0 * mm + -74.2462120245875 * mm, -74.24621202458748 * mm, 120.0 * mm},
     {k_chaingun_barrel_radius_mm, k_chaingun_barrel_radius_mm, 200.0 * mm},
     true,
     {190.0 * mm, 0.0 * mm, 0.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {190.0 * mm + 74.24621202458748 * mm, -74.2462120245875 * mm, 120.0 * mm},
     {k_chaingun_barrel_radius_mm, k_chaingun_barrel_radius_mm, 200.0 * mm},
     true,
     {190.0 * mm, 0.0 * mm, 0.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {-190.0 * mm + 74.24621202458749 * mm, 74.24621202458748 * mm, 120.0 * mm},
     {k_chaingun_barrel_radius_mm, k_chaingun_barrel_radius_mm, 200.0 * mm},
     true,
     {-190.0 * mm, 0.0 * mm, 0.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {-190.0 * mm + -74.24621202458748 * mm, 74.24621202458749 * mm, 120.0 * mm},
     {k_chaingun_barrel_radius_mm, k_chaingun_barrel_radius_mm, 200.0 * mm},
     true,
     {-190.0 * mm, 0.0 * mm, 0.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {-190.0 * mm + -74.2462120245875 * mm, -74.24621202458748 * mm, 120.0 * mm},
     {k_chaingun_barrel_radius_mm, k_chaingun_barrel_radius_mm, 200.0 * mm},
     true,
     {-190.0 * mm, 0.0 * mm, 0.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {-190.0 * mm + 74.24621202458748 * mm, -74.2462120245875 * mm, 120.0 * mm},
     {k_chaingun_barrel_radius_mm, k_chaingun_barrel_radius_mm, 200.0 * mm},
     true,
     {-190.0 * mm, 0.0 * mm, 0.0 * mm}},
}};

}  // namespace detail

/// \brief The parts of `type` (Design "Numbers" table): shotgun two boxes side by side, chaingun
///   s/m/l a block plus 3/5/2x4 spinning barrel cylinders; EMPTY for every other weapon,
///   meaning "one box, the envelope as posed" (`weaponPartPoses`). Every part lies inside the
///   envelope `weaponBoxHalfExtents(type)` (barrels: ring radius + barrel radius + cluster offset
///   <= half width/height; the barrel tips sit exactly at `+half_extents.z`, the muzzle).
[[nodiscard]] constexpr std::span<WeaponPart const> weaponParts(WeaponType type) {
    switch (type) {
        case WeaponType::k_shotgun:
            return detail::k_shotgun_parts;
        case WeaponType::k_chaingun_s:
            return detail::k_chaingun_s_parts;
        case WeaponType::k_chaingun_m:
            return detail::k_chaingun_m_parts;
        case WeaponType::k_chaingun_l:
            return detail::k_chaingun_l_parts;
        case WeaponType::k_railgun:
            return detail::k_railgun_parts;
        default:
            return {};
    }
}

/// \brief Barrels per cluster: chaingun s 3, m 5, l 4; 0 for every other weapon.
[[nodiscard]] constexpr int chaingunBarrelCount(WeaponType type) {
    switch (type) {
        case WeaponType::k_chaingun_s:
            return 3;
        case WeaponType::k_chaingun_m:
            return 5;
        case WeaponType::k_chaingun_l:
            return 4;
        default:
            return 0;
    }
}

/// \brief The drawn radius of a `k_disc` launched by `weapon`: 100 / 130 / 160 mm for the s/m/l
///   disc launcher, 160 mm (the physics radius) for any other weapon. Never above the physics
///   radius.
[[nodiscard]] constexpr MilliMeterF64 discRenderRadiusMm(WeaponType weapon) {
    switch (weapon) {
        case WeaponType::k_disc_launcher_s:
            return 100.0 * mm;
        case WeaponType::k_disc_launcher_m:
            return 130.0 * mm;
        case WeaponType::k_disc_launcher_l:
            return 160.0 * mm;
        default:
            return 160.0 * mm;
    }
}

/// \brief A drawn disc's half thickness as a fraction of its drawn radius.
inline constexpr double k_disc_half_thickness_fraction = 0.12;

/// \brief Arm segment length for a Light; multiplied by `suitOffsetScale(suit)`. `2L` exceeds the
///   root-to-`throwOrigin` distance for every suit (CSV "approximately the same size as a normal
///   arm" sets the radius) -- this is what forces every fold, however tucked its hand keyframe,
///   to bend the elbow out by nearly `L` (see `k_arm_elbow_hint_idle`'s own doc for why that bend
///   is biased sideways rather than up or down); `armPose`'s own z-bound clamp (round-2
///   art-critic finding) is what keeps that unavoidable bend from ever leaving the suit's own
///   height band regardless of this length.
inline constexpr MilliMeterF64 k_arm_segment_length_mm = 600.0 * mm;
/// \brief Arm segment (cylinder/joint-sphere) radius for a Light; multiplied by
///   `suitOffsetScale(suit)`.
inline constexpr MilliMeterF64 k_arm_segment_radius_mm = 40.0 * mm;

/// \brief Hand sphere radius as a multiple of the segment radius.
inline constexpr double k_arm_hand_radius_scale = 1.4;

/// \brief The root joint's drawn sphere radius, as a multiple of the segment radius
///   (`k_arm_segment_radius_mm`) -- 2026-09-07 developer playtest: "origin between the shoulder
///   thrusters" moved the root onto the capsule's own back surface (see `armPose`'s own root
///   formula, round-5 re-shoot correction: `armPose` itself pushes `root` out by `radius +
///   this * segment_radius` so the sphere sits ON the surface, never inside it), right where the
///   idle fold's first segment now runs close beside the raised back-mounted weapon stack
///   (`k_back_mount_offset_extra_mm`); a plain elbow-sized joint (scale 1) would read as flush
///   with the stack rather than standing proud of it. Larger than the elbow joint (which stays at
///   scale 1, i.e. `k_arm_segment_radius_mm` itself) so the first segment's drawn start -- both
///   render backends trim the first cylinder's drawn start to this sphere's own surface -- clears
///   the stack with margin.
inline constexpr double k_arm_root_joint_radius_scale = 1.75;

/// \brief `armPose`'s own clearance above the feet and below the head for both `hand` and
///   `elbow` (round-2 art-critic finding: the windup/return swing put the forearm's hand below
///   the feet, into the ground): the floor is `feet.z + this`, the ceiling is
///   `feet.z + suitHeightMm(suit) - this`.
inline constexpr MilliMeterF64 k_arm_pose_z_margin_mm = 80.0 * mm;

/// \brief Hand keyframes in the arm's body frame (right, forward, up), in units of the segment
///   length, relative to the root: folded idle. Round-3 developer correction ("fold back
///   TIGHTLY... so the silhouette is barely changed"): almost no sideways (right) component --
///   the fold is a near-vertical zigzag down the back, not a sideways reach -- with a small
///   negative (behind) and negative (down) component so the hand sits close beside and just
///   below the root, never coincident with it (`armPose`'s two-link IK needs a nonzero hand-root
///   distance to pick a bend plane).
inline constexpr Vec3<double> k_arm_hand_idle_fraction{0.05, -0.15, -0.05};
/// \brief Hand keyframe at the end of windup, held (down and slightly right of root, the forearm
///   "cocked" beneath the raised first segment). Round-4 developer correction (2026-09-07
///   playtest): "the second segment rotates first down" during windup, before the throw phase's
///   own half circle carries it up and over -- so this keyframe sits BELOW the root rather than
///   above it (round-3's `{0.05, 0.80, 0.30}` reach). `armPose`'s `k_throw` phase starts its
///   Bezier arc here (continuous with windup's own end pose) and ends at `throwOrigin`, passing
///   through `k_arm_throw_arc_apex_fraction`.
inline constexpr Vec3<double> k_arm_hand_windup_fraction{0.05, -0.20, -0.65};
/// \brief The `k_throw` phase's own Bezier control point (body frame, in units of the segment
///   length, relative to the root): the apex the "half circle" swings the forearm through on its
///   way from the cocked-down windup pose (`k_arm_hand_windup_fraction`) up and OVER THE RIGHT
///   SHOULDER to `throwOrigin` (the release point, "the top point"). Up and to the right of both
///   endpoints so the quadratic blend (`armPose`'s own `k_throw` case) bulges the swing upward
///   over the shoulder rather than cutting a straight line between them.
inline constexpr Vec3<double> k_arm_throw_arc_apex_fraction{0.05, 0.30, 1.05};

/// \brief Elbow bend direction hint in the body frame (normalised by `armPose`) for the windup/
///   throw/return phases. Round-4 developer correction (2026-09-07 playtest): "the first joint
///   tilts up, slightly to the right (over the right shoulder)" -- dominant up component, a
///   secondary right component, forward only enough to keep the bend plane well-defined; held
///   fixed through the whole `k_throw` phase (unlike windup/return, which blend toward/from
///   `k_arm_elbow_hint_idle`) so the upper arm stays raised while the forearm alone sweeps the
///   throw's own half circle (`k_arm_throw_arc_apex_fraction`).
inline constexpr Vec3<double> k_arm_elbow_hint{0.05, 0.25, 0.95};
/// \brief Elbow bend direction hint for the idle phase (and blended toward/from
///   `k_arm_elbow_hint` across the windup/return phases, continuously with the hand's own
///   blend). Round-3 developer correction: almost straight down along the back (the first
///   segment's own fold direction), a small sideways/behind component only to keep the bend
///   plane well-defined. `k_arm_hand_idle_fraction`'s hand sits close to the root, so `armPose`'s
///   two-link IK bends the elbow out by close to a full segment length regardless of which
///   direction this hint names (a short hand-to-root distance forces a wide bend, the one part of
///   the fold this data cannot shrink -- see `k_arm_segment_length_mm`'s own doc); pointing that
///   unavoidable bend straight down rather than sideways is what keeps the idle fold's silhouette
///   change to almost nothing laterally, at the cost of the elbow dropping well below the root
///   (round-3: "idle first segment pointing down along the back, second segment pointing up").
inline constexpr Vec3<double> k_arm_elbow_hint_idle{0.05, -0.05, -0.95};

/// \brief Throw swing (windup pose -> release) and return (release -> idle) durations after a
///   launch; their sum must stay below `weaponSpec(k_arm_throw).fire_cooldown` (the arm's own
///   reload) so the arm is idle again before the next commit can start -- pinned by the
///   static_assert below rather than derived from any one hardcoded reload figure, since that
///   reload is itself tuned independently.
inline constexpr NanosecondI64 k_arm_throw_swing_ns = 60'000'000 * ns;
inline constexpr NanosecondI64 k_arm_throw_return_ns = 200'000'000 * ns;
static_assert(k_arm_throw_swing_ns + k_arm_throw_return_ns <
                  weaponSpec(WeaponType::k_arm_throw).fire_cooldown,
              "the throw+return cycle must finish inside one arm reload");

}  // namespace unbound
