#pragma once

#include <array>
#include <cstdint>
#include <numbers>
#include <span>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/weapon_table.hpp"

// Data leaf: every weapon's own box silhouette, which mount on the capsule it hangs on (held vs.
// idle), and the eye-frame offset constants weapon_pose.hpp builds a pose from. Constexpr only, no
// algorithm -- see weapon_pose.hpp for the poses these numbers feed and
// docs/plans/PLAN-weapon-models-2.md's Design section (Mounts / Numbers tables) for the reasoning
// behind every value here.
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

/// \brief A chaingun barrel's own drawn radius (every size fires the same `k_bullet_light`, so
///   this is one value for s/m/l alike) -- PLAN-weapon-presentation, draft "barrels too thick":
///   decoupled from the round's own physics radius (`weapon::describe`, unchanged),
///   which the previous `k_chaingun_barrel_radius_mm` (round radius plus a wall clearance) was
///   sized to contain. Purely a drawn thickness now; the part tables (`k_chaingun_{s,m,l}_parts`)
///   and the derived envelope (`weaponBoxHalfExtents`) are regrown from this smaller value.
inline constexpr MilliMeterF64 k_chaingun_barrel_draw_radius_mm = 30.0 * mm;

/// \brief Box half extents per `weapon::WeaponType` -- (half width along `right`, half height along
/// `up`,
///   half length along `forward`), the silhouette table (PLAN-weapon-models-2.md's Numbers table).
/// \detail an arm throwable (`weapon::isArmThrowable`) and `k_none` are never drawn and return (0,
/// 0, 0); every other row is
///   strictly positive in every component; within each s/m/l family (chaingun, disc launcher,
///   shuriken launcher, grenade launcher) every component strictly increases with size; the
///   pistol is longer and narrower than the shotgun (draft: "shotgun short and broad, pistol long
///   and thin"). The shuriken launcher (PLAN-shuriken-launcher) is the disc launcher's own shape
///   one step thinner on every axis, s/m/l, so the two families read alike but distinct. The
///   railgun (PLAN-arm-alternatives) is a plain cylinder envelope (draft "cylinder as mock"). The
///   impaler / ex-tip impaler s/m/l (PLAN-impaler) share one envelope per size between the two
///   families -- a crossbow, long flat boxes overhanging perpendicular to the main box (see
///   `crossbowLimbCount`/the detail parts tables below).
///   PLAN-weapon-presentation grows it again (draft "larger than its beam") now that the arm holds
///   it rather than a HUD-corner-constrained mock. The chaingun s/m/l width/height (x/y) is grown
///   from the barrel cluster's own bound (ring radius plus `k_chaingun_barrel_draw_radius_mm`, plus
///   L's own cluster axis offset): S 85 + 30 = 115, M 125 + 30 = 155, L 190 + 105 + 30 = 325 (x);
///   the forward length (z) is unchanged. L's own height (y) keeps a margin over its own tight
///   bound (105 + 30 = 135) so the family stays strictly increasing s->m->l on every axis (115 <
///   155 < 160) rather than sitting at that bound.
[[nodiscard]] constexpr Vec3<Length> weaponBoxHalfExtents(weapon::WeaponType type) {
    switch (type) {
        // The shock lance (PLAN-night8-shock-lance) shares the blade's own box -- same feel,
        // colour is the only presentation difference (render/visuals.hpp's weaponColor).
        case weapon::WeaponType::k_melee:
        case weapon::WeaponType::k_shock_lance:
            return {15.0 * mm, 50.0 * mm, 350.0 * mm};
        case weapon::WeaponType::k_pistol:
            return {25.0 * mm, 35.0 * mm, 160.0 * mm};
        case weapon::WeaponType::k_shotgun:
            return {60.0 * mm, 50.0 * mm, 110.0 * mm};
        case weapon::WeaponType::k_thumper:
            return {55.0 * mm, 55.0 * mm, 130.0 * mm};
        case weapon::WeaponType::k_ball_launcher:
            return {55.0 * mm, 55.0 * mm, 130.0 * mm};
        case weapon::WeaponType::k_chaingun_s:
            return {115.0 * mm, 115.0 * mm, 200.0 * mm};
        case weapon::WeaponType::k_chaingun_m:
            return {155.0 * mm, 155.0 * mm, 260.0 * mm};
        case weapon::WeaponType::k_chaingun_l:
            return {325.0 * mm, 160.0 * mm, 320.0 * mm};
        case weapon::WeaponType::k_disc_launcher_s:
            return {90.0 * mm, 22.0 * mm, 200.0 * mm};
        case weapon::WeaponType::k_disc_launcher_m:
            return {105.0 * mm, 27.0 * mm, 250.0 * mm};
        case weapon::WeaponType::k_disc_launcher_l:
            return {120.0 * mm, 32.0 * mm, 300.0 * mm};
        case weapon::WeaponType::k_shuriken_launcher_s:
            return {85.0 * mm, 20.0 * mm, 190.0 * mm};
        case weapon::WeaponType::k_shuriken_launcher_m:
            return {100.0 * mm, 25.0 * mm, 240.0 * mm};
        case weapon::WeaponType::k_shuriken_launcher_l:
            return {115.0 * mm, 30.0 * mm, 290.0 * mm};
        case weapon::WeaponType::k_grenade_launcher_s:
            return {65.0 * mm, 70.0 * mm, 170.0 * mm};
        case weapon::WeaponType::k_grenade_launcher_m:
            return {75.0 * mm, 80.0 * mm, 220.0 * mm};
        case weapon::WeaponType::k_grenade_launcher_l:
            return {85.0 * mm, 90.0 * mm, 270.0 * mm};
        case weapon::WeaponType::k_mortar:
            return {100.0 * mm, 100.0 * mm, 360.0 * mm};
        case weapon::WeaponType::k_railgun:
            return {60.0 * mm, 60.0 * mm, 550.0 * mm};
        // impaler / ex-tip impaler s/m/l (PLAN-impaler fix round 1): a limb is a flat box, offset
        // limb_radius out along its own rolled `up` and spanning +-limb_half_span along its own
        // rolled `right`, so at an ARBITRARY roll angle (not just an axis-aligned one) its farthest
        // corner from the stock's axis, projected onto any one fixed envelope axis, is
        // limb_half_span * |cos(roll)| + (limb_radius + 8) * |sin(roll)| (8mm = the limb's own
        // thin half_extents.y) -- maximized at sqrt(limb_half_span^2 + (limb_radius + 8)^2), not
        // the axis-aligned limb_radius + limb_half_span this used before the fix (that bound only
        // holds at roll == a multiple of 90 degrees, which every discrete test angle happens to
        // be, but crossbowSpinAngle sweeps continuously through every angle during a burst).
        // sqrt(180^2 + 68^2) = 192.42, sqrt(220^2 + 78^2) = 233.42, sqrt(260^2 + 88^2) = 274.49 --
        // 193/234/275 round each up with a small margin. The stock's own 220/260/300 half-length
        // is unchanged as the z half extent (crossbowLimbCount/detail::k_impaler_*_parts below).
        case weapon::WeaponType::k_impaler_s:
        case weapon::WeaponType::k_impaler_ex_s:
            return {193.0 * mm, 193.0 * mm, 220.0 * mm};
        case weapon::WeaponType::k_impaler_m:
        case weapon::WeaponType::k_impaler_ex_m:
            return {234.0 * mm, 234.0 * mm, 260.0 * mm};
        case weapon::WeaponType::k_impaler_l:
        case weapon::WeaponType::k_impaler_ex_l:
            return {275.0 * mm, 275.0 * mm, 300.0 * mm};
        default:  // arm items (throwables, grapple, protector)
        case weapon::WeaponType::k_none:
            break;
    }
    return {0.0 * mm, 0.0 * mm, 0.0 * mm};
}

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

/// \brief `meleeBladePose`'s pivot height below the eye -- shoulder height, readable in first
///   person (the blade tip sits 17 degrees below the eye line at full reach).
inline constexpr MilliMeterF64 k_melee_pivot_below_eye_mm = 400.0 * mm;

/// \brief `WeaponMount::k_left_shoulder_stowed`'s own clearance beyond the capsule surface plus
///   the box's own half depth (`half_extents.y`) -- the stowed box's inner face sits this far off
///   the capsule (PLAN-weapon-presentation "Heavy weapon stow").
inline constexpr MilliMeterF64 k_stow_gap_mm = 60.0 * mm;

/// \brief `WeaponMount::k_left_shoulder_stowed`'s own drop below the shoulder thrusters' own
///   height (PLAN-weapon-presentation "Heavy weapon stow") -- pulls the stowed box down from the
///   thruster line so it reads as hanging off the shoulder rather than floating above it.
inline constexpr MilliMeterF64 k_stow_drop_mm = 150.0 * mm;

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

/// \brief A weapon part's solid: a box (half extents along right/up/forward) or a cylinder whose
///   axis is the weapon's `forward` (`half_extents = (radius, radius, half_length)`).
enum class WeaponPartShape : std::uint8_t { k_box, k_cylinder };

/// \brief One solid of a weapon in the weapon's own frame (`WeaponBoxPose`'s right/up/forward):
///   `offset` is the part centre from the envelope centre; `spins` marks a chaingun barrel or a
///   crossbow limb (PLAN-impaler), whose `offset` `weaponPartPoses` rotates about the line through
///   `spin_axis_offset` parallel to `forward` by `roll_rad + the spin angle` (a chaingun barrel's
///   own `roll_rad` is 0, so this is unchanged from before PLAN-impaler for that family).
///   `roll_rad` (PLAN-impaler) additionally rolls the part's own `right`/`up` basis (and, since
///   `weaponPartPoses` rotates the offset by the very same angle for a `spins` part, its own
///   position too) about `forward` -- a crossbow limb's static placement around the ring (0 for a
///   non-rolled part, e.g. every box/cylinder before this plan).
struct WeaponPart {
    WeaponPartShape shape = WeaponPartShape::k_box;
    Vec3<Length> offset{};
    Vec3<Length> half_extents{};
    bool spins = false;
    Vec3<Length> spin_axis_offset{};
    double roll_rad = 0.0;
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
     {60.0 * mm, 60.0 * mm, 550.0 * mm}},
}};

// Ring offsets (right, up) for each family's barrel angles, precomputed (CSV barrel counts;
// angles per the Design section's "Numbers" table) so weaponParts stays data-only, no trig. The
// ring radii themselves are unchanged by PLAN-weapon-presentation's barrel-radius shrink (only
// each barrel's own drawn thickness, k_chaingun_barrel_draw_radius_mm, shrank) -- the block's own
// half extents and the derived envelope (weaponBoxHalfExtents) are what shrank to match.
inline constexpr std::array<WeaponPart, 4> k_chaingun_s_parts{{
    {WeaponPartShape::k_box, {0.0 * mm, 0.0 * mm, -120.0 * mm}, {97.0 * mm, 97.0 * mm, 80.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {0.0 * mm, 85.0 * mm, 80.0 * mm},
     {k_chaingun_barrel_draw_radius_mm, k_chaingun_barrel_draw_radius_mm, 120.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {-73.61215932167728 * mm, -42.50000000000001 * mm, 80.0 * mm},
     {k_chaingun_barrel_draw_radius_mm, k_chaingun_barrel_draw_radius_mm, 120.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {73.61215932167727 * mm, -42.500000000000036 * mm, 80.0 * mm},
     {k_chaingun_barrel_draw_radius_mm, k_chaingun_barrel_draw_radius_mm, 120.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm}},
}};

inline constexpr std::array<WeaponPart, 6> k_chaingun_m_parts{{
    {WeaponPartShape::k_box,
     {0.0 * mm, 0.0 * mm, -160.0 * mm},
     {137.0 * mm, 137.0 * mm, 100.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {0.0 * mm, 125.0 * mm, 100.0 * mm},
     {k_chaingun_barrel_draw_radius_mm, k_chaingun_barrel_draw_radius_mm, 160.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {-118.88206453689419 * mm, 38.62712429686844 * mm, 100.0 * mm},
     {k_chaingun_barrel_draw_radius_mm, k_chaingun_barrel_draw_radius_mm, 160.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {-73.47315653655916 * mm, -101.12712429686842 * mm, 100.0 * mm},
     {k_chaingun_barrel_draw_radius_mm, k_chaingun_barrel_draw_radius_mm, 160.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {73.47315653655912 * mm, -101.12712429686844 * mm, 100.0 * mm},
     {k_chaingun_barrel_draw_radius_mm, k_chaingun_barrel_draw_radius_mm, 160.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {118.8820645368942 * mm, 38.627124296868395 * mm, 100.0 * mm},
     {k_chaingun_barrel_draw_radius_mm, k_chaingun_barrel_draw_radius_mm, 160.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm}},
}};

inline constexpr std::array<WeaponPart, 9> k_chaingun_l_parts{{
    {WeaponPartShape::k_box,
     {0.0 * mm, 0.0 * mm, -200.0 * mm},
     {190.0 * mm, 140.0 * mm, 120.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {190.0 * mm + 74.24621202458749 * mm, 74.24621202458748 * mm, 120.0 * mm},
     {k_chaingun_barrel_draw_radius_mm, k_chaingun_barrel_draw_radius_mm, 200.0 * mm},
     true,
     {190.0 * mm, 0.0 * mm, 0.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {190.0 * mm + -74.24621202458748 * mm, 74.24621202458749 * mm, 120.0 * mm},
     {k_chaingun_barrel_draw_radius_mm, k_chaingun_barrel_draw_radius_mm, 200.0 * mm},
     true,
     {190.0 * mm, 0.0 * mm, 0.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {190.0 * mm + -74.2462120245875 * mm, -74.24621202458748 * mm, 120.0 * mm},
     {k_chaingun_barrel_draw_radius_mm, k_chaingun_barrel_draw_radius_mm, 200.0 * mm},
     true,
     {190.0 * mm, 0.0 * mm, 0.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {190.0 * mm + 74.24621202458748 * mm, -74.2462120245875 * mm, 120.0 * mm},
     {k_chaingun_barrel_draw_radius_mm, k_chaingun_barrel_draw_radius_mm, 200.0 * mm},
     true,
     {190.0 * mm, 0.0 * mm, 0.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {-190.0 * mm + 74.24621202458749 * mm, 74.24621202458748 * mm, 120.0 * mm},
     {k_chaingun_barrel_draw_radius_mm, k_chaingun_barrel_draw_radius_mm, 200.0 * mm},
     true,
     {-190.0 * mm, 0.0 * mm, 0.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {-190.0 * mm + -74.24621202458748 * mm, 74.24621202458749 * mm, 120.0 * mm},
     {k_chaingun_barrel_draw_radius_mm, k_chaingun_barrel_draw_radius_mm, 200.0 * mm},
     true,
     {-190.0 * mm, 0.0 * mm, 0.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {-190.0 * mm + -74.2462120245875 * mm, -74.24621202458748 * mm, 120.0 * mm},
     {k_chaingun_barrel_draw_radius_mm, k_chaingun_barrel_draw_radius_mm, 200.0 * mm},
     true,
     {-190.0 * mm, 0.0 * mm, 0.0 * mm}},
    {WeaponPartShape::k_cylinder,
     {-190.0 * mm + 74.24621202458748 * mm, -74.2462120245875 * mm, 120.0 * mm},
     {k_chaingun_barrel_draw_radius_mm, k_chaingun_barrel_draw_radius_mm, 200.0 * mm},
     true,
     {-190.0 * mm, 0.0 * mm, 0.0 * mm}},
}};

// Crossbow limbs (PLAN-impaler): one main box (the stock, offset 0 -- rolling it is a no-op on its
// position) plus `limbs` flat boxes evenly spaced by roll, every part `spins = true` so
// weaponPartPoses' spin angle (crossbowSpinAngle, weapon_pose.hpp) turns the whole assembly rigidly
// while each limb keeps its own static roll offset. A limb's own offset {0, limb_radius,
// limb_forward} rotates with its `roll_rad` exactly like its basis does (weaponPartPoses applies
// one combined angle to both), so it ends up `limb_radius` out along its own rolled `up` and
// `limb_forward` along the shared `forward` -- "overhanging perpendicular to the main box". Shared
// by the impaler and ex-tip impaler families of the same size (weaponParts below).
inline constexpr double k_pi = std::numbers::pi_v<double>;

inline constexpr std::array<WeaponPart, 3> k_impaler_s_parts{{
    {WeaponPartShape::k_box, {0.0 * mm, 0.0 * mm, 0.0 * mm}, {30.0 * mm, 30.0 * mm, 220.0 * mm}},
    {WeaponPartShape::k_box,
     {0.0 * mm, 60.0 * mm, 120.0 * mm},
     {180.0 * mm, 8.0 * mm, 25.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm},
     0.0},
    {WeaponPartShape::k_box,
     {0.0 * mm, 60.0 * mm, 120.0 * mm},
     {180.0 * mm, 8.0 * mm, 25.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm},
     k_pi},
}};

inline constexpr std::array<WeaponPart, 5> k_impaler_m_parts{{
    {WeaponPartShape::k_box, {0.0 * mm, 0.0 * mm, 0.0 * mm}, {30.0 * mm, 30.0 * mm, 260.0 * mm}},
    {WeaponPartShape::k_box,
     {0.0 * mm, 70.0 * mm, 150.0 * mm},
     {220.0 * mm, 8.0 * mm, 25.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm},
     0.0},
    {WeaponPartShape::k_box,
     {0.0 * mm, 70.0 * mm, 150.0 * mm},
     {220.0 * mm, 8.0 * mm, 25.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm},
     k_pi / 2.0},
    {WeaponPartShape::k_box,
     {0.0 * mm, 70.0 * mm, 150.0 * mm},
     {220.0 * mm, 8.0 * mm, 25.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm},
     k_pi},
    {WeaponPartShape::k_box,
     {0.0 * mm, 70.0 * mm, 150.0 * mm},
     {220.0 * mm, 8.0 * mm, 25.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm},
     3.0 * k_pi / 2.0},
}};

inline constexpr std::array<WeaponPart, 7> k_impaler_l_parts{{
    {WeaponPartShape::k_box, {0.0 * mm, 0.0 * mm, 0.0 * mm}, {30.0 * mm, 30.0 * mm, 300.0 * mm}},
    {WeaponPartShape::k_box,
     {0.0 * mm, 80.0 * mm, 180.0 * mm},
     {260.0 * mm, 8.0 * mm, 25.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm},
     0.0},
    {WeaponPartShape::k_box,
     {0.0 * mm, 80.0 * mm, 180.0 * mm},
     {260.0 * mm, 8.0 * mm, 25.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm},
     k_pi / 3.0},
    {WeaponPartShape::k_box,
     {0.0 * mm, 80.0 * mm, 180.0 * mm},
     {260.0 * mm, 8.0 * mm, 25.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm},
     2.0 * k_pi / 3.0},
    {WeaponPartShape::k_box,
     {0.0 * mm, 80.0 * mm, 180.0 * mm},
     {260.0 * mm, 8.0 * mm, 25.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm},
     k_pi},
    {WeaponPartShape::k_box,
     {0.0 * mm, 80.0 * mm, 180.0 * mm},
     {260.0 * mm, 8.0 * mm, 25.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm},
     4.0 * k_pi / 3.0},
    {WeaponPartShape::k_box,
     {0.0 * mm, 80.0 * mm, 180.0 * mm},
     {260.0 * mm, 8.0 * mm, 25.0 * mm},
     true,
     {0.0 * mm, 0.0 * mm, 0.0 * mm},
     5.0 * k_pi / 3.0},
}};

}  // namespace detail

/// \brief The parts of `type` (Design "Numbers" table): shotgun two boxes side by side, chaingun
///   s/m/l a block plus 3/5/2x4 spinning barrel cylinders, impaler / ex-tip impaler s/m/l
///   (PLAN-impaler, shared between the two families of the same size) a stock plus 2/4/6 spinning
///   limbs; EMPTY for every other weapon, meaning "one box, the envelope as posed"
///   (`weaponPartPoses`). Every part lies inside the envelope `weaponBoxHalfExtents(type)`
///   (barrels: ring radius + barrel radius + cluster offset <= half width/height, the barrel tips
///   sitting exactly at `+half_extents.z`, the muzzle; limbs: `sqrt(limb_half_span^2 +
///   (limb_radius + 8)^2)` <= half width/height at every roll -- see `weaponBoxHalfExtents`'s own
///   derivation comment -- since a limb's own offset and basis roll together).
[[nodiscard]] constexpr std::span<WeaponPart const> weaponParts(weapon::WeaponType type) {
    switch (type) {
        case weapon::WeaponType::k_shotgun:
            return detail::k_shotgun_parts;
        case weapon::WeaponType::k_chaingun_s:
            return detail::k_chaingun_s_parts;
        case weapon::WeaponType::k_chaingun_m:
            return detail::k_chaingun_m_parts;
        case weapon::WeaponType::k_chaingun_l:
            return detail::k_chaingun_l_parts;
        case weapon::WeaponType::k_railgun:
            return detail::k_railgun_parts;
        case weapon::WeaponType::k_impaler_s:
        case weapon::WeaponType::k_impaler_ex_s:
            return detail::k_impaler_s_parts;
        case weapon::WeaponType::k_impaler_m:
        case weapon::WeaponType::k_impaler_ex_m:
            return detail::k_impaler_m_parts;
        case weapon::WeaponType::k_impaler_l:
        case weapon::WeaponType::k_impaler_ex_l:
            return detail::k_impaler_l_parts;
        default:
            return {};
    }
}

/// \brief Barrels per cluster: chaingun s 3, m 5, l 4; 0 for every other weapon.
[[nodiscard]] constexpr int chaingunBarrelCount(weapon::WeaponType type) {
    switch (type) {
        case weapon::WeaponType::k_chaingun_s:
            return 3;
        case weapon::WeaponType::k_chaingun_m:
            return 5;
        case weapon::WeaponType::k_chaingun_l:
            return 4;
        default:
            return 0;
    }
}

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

/// \brief The largest `up` offset (`WeaponPart::offset.y`) among `type`'s spinning barrel parts --
///   the topmost point of the barrel cluster, independent of the spin angle -- 0 for a non-
///   chaingun (`chaingunBarrelCount(type) <= 0`). `muzzlePoint` uses this so a chaingun round
///   spawns at the top of the barrel ring rather than the envelope's own centre. PLAN-impaler
///   gates this on `chaingunBarrelCount` explicitly (rather than "`weaponParts` has no spinning
///   parts", true only before that plan) now that a crossbow's own limbs also spin -- without the
///   gate this would wrongly read a crossbow's own limb radius as a "ring radius". Pure, constexpr.
[[nodiscard]] constexpr MilliMeterF64 chaingunRingRadiusMm(weapon::WeaponType type) {
    if (chaingunBarrelCount(type) <= 0) return 0.0 * mm;
    MilliMeterF64 max_up = 0.0 * mm;
    for (WeaponPart const& part : weaponParts(type)) {
        if (!part.spins) continue;
        if (part.offset.y > max_up) max_up = part.offset.y;
    }
    return max_up;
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

/// \brief Throw swing (windup pose -> release) and return (release -> idle) durations after a
///   launch; their sum must stay below `weapon::describe(an arm throwable).cooldown` (the arm's own
///   reload) so the arm is idle again before the next commit can start -- pinned by the
///   static_assert below rather than derived from any one hardcoded reload figure, since that
///   reload is itself tuned independently.
inline constexpr NanosecondI64 k_arm_throw_swing_ns = 60'000'000 * ns;
inline constexpr NanosecondI64 k_arm_throw_return_ns = 200'000'000 * ns;
static_assert(k_arm_throw_swing_ns + k_arm_throw_return_ns <
                  weapon::describe(weapon::k_default_arm_throw).cooldown,
              "the throw+return cycle must finish inside one arm reload");

}  // namespace unbound
