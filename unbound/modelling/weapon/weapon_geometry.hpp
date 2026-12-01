#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/weapon/round_size.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"

// The geometric facts of every weapon, in integer mm and whole degrees: the class envelopes and
// bore floors, the box envelope, the solids it is built from, the chaingun barrel and crossbow
// limb counts, the trigger box, the large weapons' rail, the muzzles and the grapple launcher's
// envelope. Every offset here is in the weapon frame (the box's own right/forward/up). Constexpr
// data and lookups only.
namespace unbound {
inline namespace modelling {

/// \brief A chaingun barrel's drawn radius, the same for s/m/l (a visibility tune).
///   Every chaingun part table and bore floor is built from it.
/// \todo ISSUE 26-09-07-09 Chaingun barrels one flat colour; spin check unfalsifiable
inline constexpr MilliMeterI32 k_chaingun_barrel_draw_radius = 30 * mm;

/// \brief The gap between neighbouring chaingun barrels of one cluster (`chaingunRingRadius`).
inline constexpr MilliMeterI32 k_chaingun_barrel_gap = 5 * mm;

/// \brief The gap between the large chaingun's two barrel clusters (their outer circles).
inline constexpr MilliMeterI32 k_chaingun_cluster_gap = 6 * mm;

/// \brief The wall every bore keeps around its drawn round.
inline constexpr MilliMeterI32 k_weapon_bore_wall = 5 * mm;

/// \brief The gap between the shotgun's two barrel boxes.
inline constexpr MilliMeterI32 k_shotgun_barrel_gap = 2 * mm;

/// \brief The smallest half cross-section (`right`, `up`; `forward` unused, 0) of a gun's grip
///   box: a 40 x 40 mm stock, wider than the trigger box (`k_weapon_trigger_half_extents.right` 15
///   mm), whose bottom face the fist's top meets. Engineering choice: guns fit their
///   projectiles and have a valid grip.
inline constexpr FrameOffsetMm k_weapon_grip_min_half_section{
    .right = 20 * mm, .forward = 0 * mm, .up = 20 * mm};

/// \brief The smallest half cross-section of a side arm's grip box: 6/5 of
///   `k_weapon_grip_min_half_section` (side arms are 20 % larger).
inline constexpr FrameOffsetMm k_weapon_side_arm_grip_min_half_section{
    .right = 24 * mm, .forward = 0 * mm, .up = 24 * mm};

/// \brief The thumper's half length: its shell's half length plus the bore wall,
///   `weapon::k_launcher_grenade_half_length + k_weapon_bore_wall` (110 mm), so the box holds the
///   shell end to end with the wall the bore keeps around it.
inline constexpr MilliMeterI32 k_thumper_half_length =
    weapon::k_launcher_grenade_half_length + k_weapon_bore_wall;

/// \brief The grenade launchers' half cross-sections (right = up), S / M / L: 50 / 60 / 70 mm,
///   each above the 45 mm bore of their shell and increasing with size.
inline constexpr std::array<MilliMeterI32, 3> k_grenade_launcher_half_section{50 * mm, 60 * mm,
                                                                              70 * mm};

/// \brief The corner radius of a rounded box of `half_extents`: `min(right, up) / 3`, rounded
///   down to a multiple of 5 mm (`forward` unread). So the mortar's (155, _, 155) gives 50, the
///   thumper's (45, _, 45) 15 and the grenade launchers' 50 / 60 / 70 give 15 / 20 / 20. Greater
///   than 0 for every section with `min(right, up) >= 15 mm`; 0 below that. Pure, constexpr.
/// \pre `half_extents.right >= 0` and `half_extents.up >= 0`.
[[nodiscard]] constexpr MilliMeterI32 roundedCornerRadius(FrameOffsetMm const& half_extents) {
    MilliMeterI32 const third = std::min(half_extents.right, half_extents.up) / 3;
    return (third / 5) * 5;
}

/// \todo ISSUE 26-10-19-09 Boom blaster readability
/// \brief The boom blaster's half width (right), the largest multiple of 10 mm in [130, 400]
///   that the large-gun hold, clearance, idle and tube gates admit.
inline constexpr MilliMeterI32 k_boom_blaster_half_width = 180 * mm;

/// \brief The boom blaster's half thickness (up): a flat slab, above the grip minimum.
inline constexpr MilliMeterI32 k_boom_blaster_half_thickness = 40 * mm;

/// \brief Barrels per cluster: chaingun s 3, m 5, l 4 (design data); 0 for every other weapon.
///   A chaingun's `weaponParts` holds this many `spins` parts per distinct `spin_axis_offset`
///   (one cluster for s and m, two for l).
[[nodiscard]] constexpr U8 chaingunBarrelCount(weapon::WeaponType type) {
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

/// \brief Crossbow bars: impaler / imploder s 2, m 4, l 6 (design data); impaler XS /
///   imploder XS 1; 0 otherwise. Counts whole bars: equals
///   `(weaponParts(type).size() - 1) / 2` for those eight weapons.
[[nodiscard]] constexpr U8 crossbowLimbCount(weapon::WeaponType type) {
    switch (type) {
        case weapon::WeaponType::k_impaler_xs:
        case weapon::WeaponType::k_imploder_xs:
            return 1;
        case weapon::WeaponType::k_impaler_s:
        case weapon::WeaponType::k_imploder_s:
            return 2;
        case weapon::WeaponType::k_impaler_m:
        case weapon::WeaponType::k_imploder_m:
            return 4;
        case weapon::WeaponType::k_impaler_l:
        case weapon::WeaponType::k_imploder_l:
            return 6;
        default:
            return 0;
    }
}

/// \brief The class target envelope (half extents) of `category`: side arm (48, 115, 54), small
///   (80, 200, 80), medium (100, 250, 95), large (130, 300, 120) as (right, forward, up); zero
///   for every other category. Strictly increasing on every axis from side arm to large.
/// \detail The lengths are per-class median lengths rounded to 10 mm; the cross-sections an
///   engineering choice, except the side arm's length, which is 23 cm (developer); its
///   cross-section is 6/5 of (40, 45). It is a maximum: every gun's length is its class's `forward`
///   except the thumper's and the pistol's (shorter, see `weaponBoxHalfExtents`), and its
///   cross-section is what its bore and grip need (`weaponBoxHalfExtents`), which stays within the
///   class's `right`/`up` unless the bore itself is wider, except the grenade launchers s/m/l,
///   whose sections are their own
///   (`k_grenade_launcher_half_section`, 50 / 60 / 70 mm, within their classes).
[[nodiscard]] constexpr FrameOffsetMm weaponClassTarget(weapon::WeaponCategoryType category) {
    switch (category) {
        case weapon::WeaponCategoryType::k_side_arm:
            return {.right = 48 * mm, .forward = 115 * mm, .up = 54 * mm};
        case weapon::WeaponCategoryType::k_small:
            return {.right = 80 * mm, .forward = 200 * mm, .up = 80 * mm};
        case weapon::WeaponCategoryType::k_medium:
            return {.right = 100 * mm, .forward = 250 * mm, .up = 95 * mm};
        case weapon::WeaponCategoryType::k_large:
            return {.right = 130 * mm, .forward = 300 * mm, .up = 120 * mm};
        default:
            return {.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm};
    }
}

}  // namespace modelling

// unbound::detail rather than a nested modelling detail: a second detail namespace inside the
// inline namespace would make detail:: ambiguous everywhere.
namespace detail {

/// \brief `sin(x)` for any finite `x` (radians), usable in constant expressions: `x` reduced into
///   [-pi, pi], then its Taylor series to the 25th power (error below 1e-12).
[[nodiscard]] constexpr double constexprSin(double x) {
    double const two_pi = 2.0 * std::numbers::pi;
    while (x > std::numbers::pi) x -= two_pi;
    while (x < -std::numbers::pi) x += two_pi;
    double term = x;
    double sum = x;
    for (int k = 1; k <= 12; ++k) {
        term *= -(x * x) / static_cast<double>((2 * k) * ((2 * k) + 1));
        sum += term;
    }
    return sum;
}

/// \brief `cos(x)` as `constexprSin(x + pi/2)`.
[[nodiscard]] constexpr double constexprCos(double x) {
    return constexprSin(x + (std::numbers::pi / 2.0));
}

/// \brief `x` rounded to the nearest whole mm, halves away from zero.
[[nodiscard]] constexpr MilliMeterI32 roundedMm(double x) {
    return (x >= 0.0 ? static_cast<I32>(x + 0.5) : -static_cast<I32>(-x + 0.5)) * mm;
}

/// \brief The smallest integer `r >= 0` with `r * r >= value`.
/// \pre `value >= 0`.
[[nodiscard]] constexpr I64 ceilSqrt(I64 value) {
    I64 r = 0;
    while (r * r < value) ++r;
    return r;
}

}  // namespace detail

inline namespace modelling {

/// \brief The ring radius of `type`'s barrel cluster: the smallest integer mm `R` with `2 R sin(pi
///   / n) >= 2 * k_chaingun_barrel_draw_radius + k_chaingun_barrel_gap` (neighbouring barrels 5 mm
///   apart), `n = chaingunBarrelCount(type)`: 38 (s), 56 (m), 46 (l); 0 for a non-chaingun.
[[nodiscard]] constexpr MilliMeterI32 chaingunRingRadius(weapon::WeaponType type) {
    U8 const n = chaingunBarrelCount(type);
    if (n == 0) return 0 * mm;
    double const chord = static_cast<double>(
        ((2 * k_chaingun_barrel_draw_radius) + k_chaingun_barrel_gap).numerical_value_in(mm));
    double const half_angle_sin = detail::constexprSin(std::numbers::pi / static_cast<double>(n));
    I32 radius = 0;
    while (2.0 * static_cast<double>(radius) * half_angle_sin < chord) ++radius;
    return radius * mm;
}

/// \brief The `(right, up)` half cross-section (`forward` is 0) of `type`'s bore: for every type
///   but the ball launcher and the impaler XS the smallest that holds its drawn round (`r =
///   drawnRoundRadius(type)`) with `k_weapon_bore_wall` (`w`) around it; for those three their
///   muzzle, narrower than their round. By the constructions of this header:
///   - a single bore (on the envelope axis for the pistol, thumper, grenade launchers s/m/l,
///     mortar and railgun; for the revolver `k_revolver_chamber_ring_radius` above it, the top
///     chamber's line): `(r + w, r + w)`; the thumper and grenade launchers fire the 40 mm launcher
///     shell, so (45, 45);
///   - the ball launcher: its muzzle, the side-arm grip floor's section
///     `(k_weapon_side_arm_grip_min_half_section.right, 0,
///     k_weapon_side_arm_grip_min_half_section.up)` = (24, 0, 24), not its 150 mm ball plus wall;
///   - the impaler XS: the side-arm grip floor's section, like the ball launcher: the muzzle
///     is narrower than the bolt's physics radius, by intent;
///   - the shotgun (two barrels side by side, `k_shotgun_barrel_gap` apart): `(2 (r + w) +
///     k_shotgun_barrel_gap, r + w)`;
///   - a disc or shuriken launcher (a flat slot): `(r + w, r * 12 / 100 + w)` (`12/100` =
///     `k_disc_half_thickness_fraction`, integer mm, `/` truncating);
///   - a chaingun: its barrel clusters' outer bound, `c = chaingunRingRadius(type) +
///     k_chaingun_barrel_draw_radius`: s and m `(c, c)`; l (two clusters side by side, axes at
///     `right = +-(c + k_chaingun_cluster_gap / 2)`) `(2c + k_chaingun_cluster_gap / 2, c)`;
///   - an impaler or imploder: its spine's bore `(r + w, r + w)`;
///   - the boom blaster (its parts are push spheres, not solid rounds): its whole box section,
///     `(k_boom_blaster_half_width, k_boom_blaster_half_thickness)`.
///   Zero for every other type (`k_none`, melee, and every arm item but the railgun: none of
///   them fires through a bore).
[[nodiscard]] constexpr FrameOffsetMm weaponBoreHalfExtents(weapon::WeaponType type) {
    if (type == weapon::WeaponType::k_ball_launcher || type == weapon::WeaponType::k_impaler_xs ||
        type == weapon::WeaponType::k_imploder_xs) {
        return {.right = k_weapon_side_arm_grip_min_half_section.right,
                .forward = 0 * mm,
                .up = k_weapon_side_arm_grip_min_half_section.up};
    }
    if (type == weapon::WeaponType::k_boom_blaster) {
        return {.right = k_boom_blaster_half_width,
                .forward = 0 * mm,
                .up = k_boom_blaster_half_thickness};
    }
    MilliMeterI32 const bore = drawnRoundRadius(type) + k_weapon_bore_wall;
    if (chaingunBarrelCount(type) > 0) {
        MilliMeterI32 const cluster = chaingunRingRadius(type) + k_chaingun_barrel_draw_radius;
        if (type == weapon::WeaponType::k_chaingun_l) {
            return {.right = (2 * cluster) + (k_chaingun_cluster_gap / 2),
                    .forward = 0 * mm,
                    .up = cluster};
        }
        return {.right = cluster, .forward = 0 * mm, .up = cluster};
    }
    if (type == weapon::WeaponType::k_shotgun) {
        return {.right = (2 * bore) + k_shotgun_barrel_gap, .forward = 0 * mm, .up = bore};
    }
    weapon::WeaponCategoryType const category = weapon::describe(type).category;
    bool const gun = category == weapon::WeaponCategoryType::k_side_arm ||
                     category == weapon::WeaponCategoryType::k_small ||
                     category == weapon::WeaponCategoryType::k_medium ||
                     category == weapon::WeaponCategoryType::k_large;
    if (!gun && type != weapon::WeaponType::k_railgun) {
        return {.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm};
    }
    if (weapon::describe(type).projectile == weapon::ProjectileType::k_disc) {
        MilliMeterI32 const round = drawnRoundRadius(type);
        return {.right = bore, .forward = 0 * mm, .up = (round * 12 / 100) + k_weapon_bore_wall};
    }
    return {.right = bore, .forward = 0 * mm, .up = bore};
}

}  // namespace modelling

namespace detail {

/// \brief The class rule of `type` (a weapon of category side arm, small, medium or large):
///   `forward = weaponClassTarget(c).forward` (`c = weapon::describe(type).category`),
///   `right`/`up` the larger of `weaponBoreHalfExtents(type)`'s and the grip floor's: the grip
///   floor is `k_weapon_side_arm_grip_min_half_section` for a side arm,
///   `k_weapon_grip_min_half_section` for small, medium and large. The envelope of every such gun
///   except the impalers, the impaler XS, the thumper (shorter) and the grenade launchers
///   (their own sections), and the impalers' spine.
[[nodiscard]] constexpr FrameOffsetMm classRuleHalfExtents(weapon::WeaponType type) {
    weapon::WeaponCategoryType const category = weapon::describe(type).category;
    FrameOffsetMm const target = weaponClassTarget(category);
    FrameOffsetMm const bore = weaponBoreHalfExtents(type);
    FrameOffsetMm const grip = category == weapon::WeaponCategoryType::k_side_arm
                                   ? k_weapon_side_arm_grip_min_half_section
                                   : k_weapon_grip_min_half_section;
    return {.right = std::max(grip.right, bore.right),
            .forward = target.forward,
            .up = std::max(grip.up, bore.up)};
}

/// \brief A crossbow half-limb's half extents across the bar (`forward`) and its half thickness
///   (`up`); its half span is `impalerLimbHalfSpan`.
inline constexpr MilliMeterI32 k_impaler_limb_half_width = 25 * mm;
inline constexpr MilliMeterI32 k_impaler_limb_half_thickness = 8 * mm;

/// \brief How far a crossbow limb's hinge sits outside the spine's top face.
inline constexpr MilliMeterI32 k_impaler_hinge_standoff = 10 * mm;

/// \brief A impaler XS half-limb's half extents across the bar (`forward`) and its half
///   thickness (`up`): inside the spine's width when folded.
inline constexpr MilliMeterI32 k_impaler_xs_limb_half_width = 15 * mm;
inline constexpr MilliMeterI32 k_impaler_xs_limb_half_thickness = 5 * mm;

/// \brief How far the impaler XS's hinge sits outside the spine's top face.
inline constexpr MilliMeterI32 k_impaler_xs_hinge_standoff = 4 * mm;

/// \brief An impaler XS half-limb's half span: each half-limb spans 132 mm from hinge to tip
///   (developer).
/// \todo ISSUE 26-11-04-04 Side-arm look leftovers after the 23 cm side arms
inline constexpr MilliMeterI32 k_impaler_xs_limb_half_span = 66 * mm;

/// \brief A crossbow half-limb's half span: `k_impaler_xs_limb_half_span` for one bar,
///   s/m/l 90/110/130 mm; 0 for a non-crossbow.
[[nodiscard]] constexpr MilliMeterI32 impalerLimbHalfSpan(weapon::WeaponType type) {
    switch (crossbowLimbCount(type)) {
        case 1:
            return k_impaler_xs_limb_half_span;
        case 2:
            return 90 * mm;
        case 4:
            return 110 * mm;
        case 6:
            return 130 * mm;
        default:
            return 0 * mm;
    }
}

/// \brief The envelope of an impaler whose spine follows the class rule: `forward` the spine's,
///   `right == up == R` with `R` the smallest integer mm `>= max(spine.right, spine.up)` whose
///   square is `>= e^2 + (r + t)^2`, `e = 2 * impalerLimbHalfSpan(type)` (a limb's outer end), `r =
///   spine.up + k_impaler_hinge_standoff` (the hinge radius), `t =
///   k_impaler_limb_half_thickness`: it bounds a half-limb at every roll.
[[nodiscard]] constexpr FrameOffsetMm impalerEnvelope(weapon::WeaponType type) {
    FrameOffsetMm const spine = classRuleHalfExtents(type);
    I64 const e = (2 * impalerLimbHalfSpan(type)).numerical_value_in(mm);
    I64 const rt = (spine.up + k_impaler_hinge_standoff + k_impaler_limb_half_thickness)
                       .numerical_value_in(mm);
    I64 const radius = std::max<I64>(ceilSqrt((e * e) + (rt * rt)),
                                     std::max(spine.right, spine.up).numerical_value_in(mm));
    return {.right = static_cast<I32>(radius) * mm,
            .forward = spine.forward,
            .up = static_cast<I32>(radius) * mm};
}

/// \brief The folded radius of impaler or imploder s/m/l `type`: the smallest integer mm
///   `R >= max(spine.right, spine.up)` with `R^2 >= (spine.up + k_impaler_hinge_standoff +
///   k_impaler_limb_half_thickness)^2 + k_impaler_limb_half_width^2`, `spine =
///   classRuleHalfExtents(type)`. Pure, constexpr.
/// \pre `crossbowLimbCount(type) > 1`.
[[nodiscard]] constexpr MilliMeterI32 impalerFoldedRadius(weapon::WeaponType type) {
    FrameOffsetMm const spine = classRuleHalfExtents(type);
    I64 const w = k_impaler_limb_half_width.numerical_value_in(mm);
    I64 const rt = (spine.up + k_impaler_hinge_standoff + k_impaler_limb_half_thickness)
                       .numerical_value_in(mm);
    I64 const radius = std::max<I64>(ceilSqrt((w * w) + (rt * rt)),
                                     std::max(spine.right, spine.up).numerical_value_in(mm));
    return static_cast<I32>(radius) * mm;
}

}  // namespace detail

inline namespace modelling {

/// \brief The light pistol's envelope (half extents right, forward, up): 200 mm long, a 40 mm
///   section, smaller than the side-arm class rule on every axis; below the side-arm grip floor
///   because its grip is the trigger box, which keeps its size. Holds its bore
///   (`weaponBoreHalfExtents(k_pistol)`, static_asserted).
inline constexpr FrameOffsetMm k_pistol_half_extents{
    .right = 20 * mm, .forward = 100 * mm, .up = 20 * mm};

/// \brief Wall between two neighbouring chambers of the revolver's drum. Engineering.
inline constexpr MilliMeterI32 k_revolver_chamber_gap = 2 * mm;

/// \brief The revolver drum's outer wall beyond a chamber. Engineering.
inline constexpr MilliMeterI32 k_revolver_drum_wall = 3 * mm;

/// \brief Distance of each of the drum's six chamber axes from the drum axis:
///   `2 * k_bullet_draw_radius + k_revolver_chamber_gap` (six chambers 60 degrees apart are `R`
///   apart, so two drawn rounds and the gap fit between neighbours). Also the revolver's muzzle
///   height above its envelope axis (the barrel continues the top chamber).
inline constexpr MilliMeterI32 k_revolver_chamber_ring_radius =
    (2 * k_bullet_draw_radius) + k_revolver_chamber_gap;

/// \brief The drum's radius: `k_revolver_chamber_ring_radius + k_bullet_draw_radius +
///   k_revolver_drum_wall`.
inline constexpr MilliMeterI32 k_revolver_drum_radius =
    k_revolver_chamber_ring_radius + k_bullet_draw_radius + k_revolver_drum_wall;

/// \brief The light pistol's receiver half length: the receiver covers the rear of the envelope
///   and the trigger box below it. Engineering.
inline constexpr MilliMeterI32 k_pistol_receiver_half_length = 55 * mm;

/// \brief The light pistol's round barrel half length; its front face sits
///   on the envelope's front, its rear inside the receiver.
inline constexpr MilliMeterI32 k_pistol_barrel_half_length = 50 * mm;

/// \brief The revolver frame's half width (rear frame and straps); narrower than
///   `k_revolver_drum_radius`, so the drum bulges out of both sides. Engineering.
inline constexpr MilliMeterI32 k_revolver_frame_half_width = 20 * mm;

/// \brief The half length of the revolver's rear frame, behind the drum. Engineering.
inline constexpr MilliMeterI32 k_revolver_rear_half_length = 32 * mm;

/// \brief The half length of the revolver's drum. Engineering.
inline constexpr MilliMeterI32 k_revolver_drum_half_length = 30 * mm;

/// \brief The half thickness of the revolver's straps above and below the drum, flush with the
///   envelope's top and bottom faces. Engineering.
inline constexpr MilliMeterI32 k_revolver_strap_half_thickness = 4 * mm;

/// \brief The weapon's box envelope as half extents in the weapon frame (`right` = half width,
///   `up` = half height, `forward` = half length).
/// \detail For every weapon of category side arm, small, medium or large except the impalers, the
///   impaler XS, the thumper, the pistol, the revolver and the grenade launchers s/m/l (`c =
///   weapon::describe(type).category`): `forward == weaponClassTarget(c).forward` (the class
///   length) and per cross axis the larger of `weaponBoreHalfExtents(type)` and the grip floor,
///   `k_weapon_side_arm_grip_min_half_section` for a side arm and `k_weapon_grip_min_half_section`
///   for small, medium and large (just big enough for the round with its walls and for a valid
///   grip). So shotgun (36, 115, 24), ball launcher (24, 115, 24) (its bore
///   is its muzzle, the grip floor). The class target is a maximum: the cross-section stays within
///   `weaponClassTarget(c)` wherever the bore does; the wider bores set their own (the mortar,
///   chaingun L and the disc and shuriken launchers' width). So a disc or shuriken launcher is a
///   flat slot around its disc's bore (`up` 20, 20, 24 mm for the disc launchers s/m/l and 20, 20,
///   21 mm for the shuriken launchers s/m/l). `k_thumper`: the class rule's cross-section (its
///   bore, above the side-arm grip floor) with `forward = k_thumper_half_length` (its shell plus
///   wall), so (45, 110, 45). `k_pistol`: `k_pistol_half_extents` (shorter than the class length
///   and below the side-arm grip floor). `k_revolver`: centred on its drum axis: `right =
///   k_revolver_drum_radius`, `forward` the class length, `up = k_revolver_chamber_ring_radius +
///   weaponBoreHalfExtents(k_revolver).up` (the barrel above the drum axis with its wall), so
///   (41, 115, 43). Grenade launchers s/m/l: `right == up ==
///   k_grenade_launcher_half_section[0 / 1 / 2]` with the class length, so (50, 200, 50), (60, 250,
///   60), (70, 300, 70). `k_boom_blaster`: a flat slab
///   `(k_boom_blaster_half_width, class length, k_boom_blaster_half_thickness)`, as broad as the
///   heavy's large hold admits. The impaler XS: `(max(spine.right, 2 * s), spine.forward,
///   max(spine.up, r + t))` with `spine = classRuleHalfExtents(k_pistol)`, `s` the half span, `r`
///   the hinge's `up`, `t` the half thickness: the open bar at its one roll, not at every roll,
///   never longer than the side-arm class rule (static_asserted). Impalers and imploders (one
///   envelope per size): `forward` the class length, `right == up` the smallest integer mm bounding
///   every crossbow half-limb at every roll around a spine of that rule (see `weaponParts`), never
///   below the spine. `k_railgun` (60, 400, 60): 80 cm long. `k_sword`, `k_shock_baton`,
///   `k_speed_lance`, `k_buckler` (15, 350, 50). Zero on every axis for `k_none` and every other
///   `k_arm`-category weapon (throwables, grapple, protector, marker never occupy a drawn slot
///   box). Strictly positive on every axis for every other weapon. Within each s/m/l family
///   (chaingun, disc launcher, shuriken launcher, grenade launcher, impaler) `forward` strictly
///   increases with size and `right` never decreases; `up` never decreases except from chaingun M
///   to L (L's two clusters sit side by side, lower than M's single ring). Every weapon's
///   cross-section holds its bore (`right >= weaponBoreHalfExtents(type).right`, `up >=
///   weaponBoreHalfExtents(type).up`), and so its round, except the boom blaster, whose shockwave
///   parts are not solid rounds (its bore is its box section).
/// \todo ISSUE 26-09-03-21 Weapon geometry, pose and sidearm test/doc nits
[[nodiscard]] constexpr FrameOffsetMm weaponBoxHalfExtents(weapon::WeaponType type) {
    switch (type) {
        case weapon::WeaponType::k_sword:
        case weapon::WeaponType::k_shock_baton:
        case weapon::WeaponType::k_speed_lance:
        case weapon::WeaponType::k_buckler:
            return {.right = 15 * mm, .forward = 350 * mm, .up = 50 * mm};
        case weapon::WeaponType::k_railgun:
            return {.right = 60 * mm, .forward = 400 * mm, .up = 60 * mm};
        case weapon::WeaponType::k_grenade_launcher_s:
            return {.right = k_grenade_launcher_half_section[0],
                    .forward = weaponClassTarget(weapon::describe(type).category).forward,
                    .up = k_grenade_launcher_half_section[0]};
        case weapon::WeaponType::k_grenade_launcher_m:
            return {.right = k_grenade_launcher_half_section[1],
                    .forward = weaponClassTarget(weapon::describe(type).category).forward,
                    .up = k_grenade_launcher_half_section[1]};
        case weapon::WeaponType::k_grenade_launcher_l:
            return {.right = k_grenade_launcher_half_section[2],
                    .forward = weaponClassTarget(weapon::describe(type).category).forward,
                    .up = k_grenade_launcher_half_section[2]};
        case weapon::WeaponType::k_boom_blaster:
            return {.right = k_boom_blaster_half_width,
                    .forward = weaponClassTarget(weapon::WeaponCategoryType::k_large).forward,
                    .up = k_boom_blaster_half_thickness};
        case weapon::WeaponType::k_thumper: {
            FrameOffsetMm envelope = detail::classRuleHalfExtents(type);
            envelope.forward = k_thumper_half_length;
            return envelope;
        }
        case weapon::WeaponType::k_pistol:
            return k_pistol_half_extents;
        case weapon::WeaponType::k_revolver:
            return {.right = k_revolver_drum_radius,
                    .forward = weaponClassTarget(weapon::describe(type).category).forward,
                    .up = k_revolver_chamber_ring_radius + weaponBoreHalfExtents(type).up};
        default:
            break;
    }
    if (crossbowLimbCount(type) == 1) {
        FrameOffsetMm const spine = detail::classRuleHalfExtents(weapon::WeaponType::k_pistol);
        return {.right = std::max(spine.right, 2 * detail::impalerLimbHalfSpan(type)),
                .forward = spine.forward,
                .up = std::max(spine.up, spine.up + detail::k_impaler_xs_hinge_standoff +
                                             detail::k_impaler_xs_limb_half_thickness)};
    }
    if (crossbowLimbCount(type) > 0) return detail::impalerEnvelope(type);
    switch (weapon::describe(type).category) {
        case weapon::WeaponCategoryType::k_side_arm:
        case weapon::WeaponCategoryType::k_small:
        case weapon::WeaponCategoryType::k_medium:
        case weapon::WeaponCategoryType::k_large:
            return detail::classRuleHalfExtents(type);
        default:
            return {.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm};
    }
}

}  // namespace modelling

namespace detail {

/// \brief The shotgun's two barrel boxes: at `right = +-envelope.right / 2`, half extents
///   `(envelope.right / 2 - k_shotgun_barrel_gap / 2, envelope.forward, envelope.up)` (each
///   barrel holds one bore with its walls; the two `k_shotgun_barrel_gap` apart), the `+` barrel
///   first. Both are `breaks` (the break-action barrels).
[[nodiscard]] constexpr std::array<WeaponPart, 2> shotgunParts() {
    FrameOffsetMm const envelope = weaponBoxHalfExtents(weapon::WeaponType::k_shotgun);
    WeaponPart const plus{
        .shape = WeaponPartShape::k_box,
        .offset = {.right = envelope.right / 2, .forward = 0 * mm, .up = 0 * mm},
        .half_extents = {.right = (envelope.right / 2) - (k_shotgun_barrel_gap / 2),
                         .forward = envelope.forward,
                         .up = envelope.up},
        .breaks = true};
    WeaponPart minus = plus;
    minus.offset = mirroredAcrossRight(plus.offset);
    return {plus, minus};
}

inline constexpr std::array<WeaponPart, 2> k_shotgun_parts = shotgunParts();

inline constexpr std::array<WeaponPart, 1> k_ball_launcher_parts{{
    {.shape = WeaponPartShape::k_cylinder,
     .offset = {.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm},
     .half_extents = weaponBoxHalfExtents(weapon::WeaponType::k_ball_launcher)},
}};

/// \brief The single part of a rounded-box launcher `type` (mortar, thumper, grenade launcher
///   s/m/l): a `k_rounded_box` equal to its envelope with long edges rounded by
///   `roundedCornerRadius` of it.
[[nodiscard]] constexpr std::array<WeaponPart, 1> roundedLauncherParts(weapon::WeaponType type) {
    FrameOffsetMm const envelope = weaponBoxHalfExtents(type);
    return {{
        {.shape = WeaponPartShape::k_rounded_box,
         .offset = {.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm},
         .half_extents = envelope,
         .corner_radius = roundedCornerRadius(envelope)},
    }};
}

inline constexpr std::array<WeaponPart, 1> k_mortar_parts =
    roundedLauncherParts(weapon::WeaponType::k_mortar);
inline constexpr std::array<WeaponPart, 1> k_thumper_parts =
    roundedLauncherParts(weapon::WeaponType::k_thumper);
inline constexpr std::array<WeaponPart, 1> k_grenade_launcher_s_parts =
    roundedLauncherParts(weapon::WeaponType::k_grenade_launcher_s);
inline constexpr std::array<WeaponPart, 1> k_grenade_launcher_m_parts =
    roundedLauncherParts(weapon::WeaponType::k_grenade_launcher_m);
inline constexpr std::array<WeaponPart, 1> k_grenade_launcher_l_parts =
    roundedLauncherParts(weapon::WeaponType::k_grenade_launcher_l);

inline constexpr std::array<WeaponPart, 1> k_railgun_parts{{
    {.shape = WeaponPartShape::k_cylinder,
     .offset = {.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm},
     .half_extents = weaponBoxHalfExtents(weapon::WeaponType::k_railgun)},
}};

/// \brief The light pistol's two parts, with `E` its envelope: [0] the receiver box over the rear
///   (`(0, -E.forward + k_pistol_receiver_half_length, 0)`, half extents `(E.right,
///   k_pistol_receiver_half_length, E.up)`), [1] the round barrel on the axis (radius
///   `weaponBoreHalfExtents(k_pistol).right`, half length `k_pistol_barrel_half_length`, front
///   face at `E.forward`).
[[nodiscard]] constexpr std::array<WeaponPart, 2> pistolParts() {
    weapon::WeaponType const type = weapon::WeaponType::k_pistol;
    FrameOffsetMm const envelope = weaponBoxHalfExtents(type);
    MilliMeterI32 const barrel_radius = weaponBoreHalfExtents(type).right;
    return {{
        {.shape = WeaponPartShape::k_box,
         .offset = {.right = 0 * mm,
                    .forward = -envelope.forward + k_pistol_receiver_half_length,
                    .up = 0 * mm},
         .half_extents = {.right = envelope.right,
                          .forward = k_pistol_receiver_half_length,
                          .up = envelope.up}},
        {.shape = WeaponPartShape::k_cylinder,
         .offset = {.right = 0 * mm,
                    .forward = envelope.forward - k_pistol_barrel_half_length,
                    .up = 0 * mm},
         .half_extents = {.right = barrel_radius,
                          .forward = k_pistol_barrel_half_length,
                          .up = barrel_radius}},
    }};
}

inline constexpr std::array<WeaponPart, 2> k_pistol_parts = pistolParts();

/// \brief The revolver's five parts, with `E` its envelope, `R = k_revolver_chamber_ring_radius`
///   and `f = -E.forward + 2 * k_revolver_rear_half_length + k_revolver_drum_half_length` (the
///   drum's centre): [0] the rear frame box, [1] the top and [2] the bottom strap box, [3] the
///   square barrel box at `up = R` from the drum's front face `f + k_revolver_drum_half_length` to
///   `E.forward`, [4] the drum cylinder on the envelope axis at `forward = f`, radius
///   `k_revolver_drum_radius`. Only the drum reaches beyond `k_revolver_frame_half_width` in
///   `right`.
[[nodiscard]] constexpr std::array<WeaponPart, 5> revolverParts() {
    weapon::WeaponType const type = weapon::WeaponType::k_revolver;
    FrameOffsetMm const envelope = weaponBoxHalfExtents(type);
    MilliMeterI32 const barrel_half_section = weaponBoreHalfExtents(type).right;
    MilliMeterI32 const drum_forward =
        -envelope.forward + (2 * k_revolver_rear_half_length) + k_revolver_drum_half_length;
    MilliMeterI32 const strap_up = envelope.up - k_revolver_strap_half_thickness;
    MilliMeterI32 const barrel_rear = drum_forward + k_revolver_drum_half_length;
    MilliMeterI32 const barrel_front = envelope.forward;
    std::array<WeaponPart, 5> parts{};
    parts[0] = WeaponPart{.shape = WeaponPartShape::k_box,
                          .offset = {.right = 0 * mm,
                                     .forward = -envelope.forward + k_revolver_rear_half_length,
                                     .up = 0 * mm},
                          .half_extents = {.right = k_revolver_frame_half_width,
                                           .forward = k_revolver_rear_half_length,
                                           .up = envelope.up}};
    parts[1] = WeaponPart{.shape = WeaponPartShape::k_box,
                          .offset = {.right = 0 * mm, .forward = drum_forward, .up = strap_up},
                          .half_extents = {.right = k_revolver_frame_half_width,
                                           .forward = k_revolver_drum_half_length,
                                           .up = k_revolver_strap_half_thickness}};
    parts[2] = parts[1];
    parts[2].offset.up = -strap_up;
    parts[3] = WeaponPart{.shape = WeaponPartShape::k_box,
                          .offset = {.right = 0 * mm,
                                     .forward = (barrel_rear + barrel_front) / 2,
                                     .up = k_revolver_chamber_ring_radius},
                          .half_extents = {.right = barrel_half_section,
                                           .forward = (barrel_front - barrel_rear) / 2,
                                           .up = barrel_half_section}};
    parts[4] = WeaponPart{.shape = WeaponPartShape::k_cylinder,
                          .offset = {.right = 0 * mm, .forward = drum_forward, .up = 0 * mm},
                          .half_extents = {.right = k_revolver_drum_radius,
                                           .forward = k_revolver_drum_half_length,
                                           .up = k_revolver_drum_radius}};
    return parts;
}

inline constexpr std::array<WeaponPart, 5> k_revolver_parts = revolverParts();

/// \brief The large chaingun's cluster axis offset: `chaingunRingRadius(k_chaingun_l) +
///   k_chaingun_barrel_draw_radius + k_chaingun_cluster_gap / 2` (79 mm), right of the axis for
///   the right cluster, left for the left.
inline constexpr MilliMeterI32 k_chaingun_l_axis_right =
    chaingunRingRadius(weapon::WeaponType::k_chaingun_l) + k_chaingun_barrel_draw_radius +
    (k_chaingun_cluster_gap / 2);
inline constexpr FrameOffsetMm k_chaingun_l_right_axis{
    .right = k_chaingun_l_axis_right, .forward = 0 * mm, .up = 0 * mm};
inline constexpr FrameOffsetMm k_chaingun_l_left_axis{
    .right = -k_chaingun_l_axis_right, .forward = 0 * mm, .up = 0 * mm};

/// \brief The parts of chaingun `type` (`N` = 1 + barrels): the rear block, a box from
///   `-forward` to the barrels' rear end at `-forward / 5` (half extents `(right, forward * 2 / 5,
///   up)` of the envelope, centred at `-forward * 3 / 5`), then per cluster (s, m: one on the axis;
///   l: the right cluster, then the left, on `k_chaingun_l_right_axis`/`k_chaingun_l_left_axis`)
///   `chaingunBarrelCount(type)` spinning cylinders of radius `k_chaingun_barrel_draw_radius`,
///   half length `forward * 3 / 5`, front ends at `+forward`, on a ring of
///   `chaingunRingRadius(type)` about the cluster axis: barrel `k` at angle `2 pi k / n` from `+up`
///   toward `-right` (the first at the top), offsets rounded to whole mm.
template <std::size_t N>
[[nodiscard]] constexpr std::array<WeaponPart, N> chaingunParts(weapon::WeaponType type) {
    FrameOffsetMm const envelope = weaponBoxHalfExtents(type);
    U8 const n = chaingunBarrelCount(type);
    MilliMeterI32 const ring = chaingunRingRadius(type);
    MilliMeterI32 const half_length = envelope.forward * 3 / 5;
    std::array<WeaponPart, N> parts{};
    parts[0] = WeaponPart{
        .shape = WeaponPartShape::k_box,
        .offset = {.right = 0 * mm, .forward = -(envelope.forward * 3 / 5), .up = 0 * mm},
        .half_extents = {
            .right = envelope.right, .forward = envelope.forward * 2 / 5, .up = envelope.up}};
    FrameOffsetMm const on_axis{.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm};
    std::size_t const clusters = type == weapon::WeaponType::k_chaingun_l ? 2 : 1;
    std::size_t next = 1;
    for (std::size_t cluster = 0; cluster < clusters; ++cluster) {
        FrameOffsetMm const axis =
            clusters == 1 ? on_axis
                          : (cluster == 0 ? k_chaingun_l_right_axis : k_chaingun_l_left_axis);
        for (U8 k = 0; k < n; ++k) {
            double const angle =
                2.0 * std::numbers::pi * static_cast<double>(k) / static_cast<double>(n);
            double const ring_mm = static_cast<double>(ring.numerical_value_in(mm));
            parts[next++] = WeaponPart{
                .shape = WeaponPartShape::k_cylinder,
                .offset = {.right = axis.right + roundedMm(-ring_mm * constexprSin(angle)),
                           .forward = envelope.forward - half_length,
                           .up = axis.up + roundedMm(ring_mm * constexprCos(angle))},
                .half_extents = {.right = k_chaingun_barrel_draw_radius,
                                 .forward = half_length,
                                 .up = k_chaingun_barrel_draw_radius},
                .spins = true,
                .spin_axis_offset = axis};
        }
    }
    return parts;
}

inline constexpr std::array<WeaponPart, 4> k_chaingun_s_parts =
    chaingunParts<4>(weapon::WeaponType::k_chaingun_s);
inline constexpr std::array<WeaponPart, 6> k_chaingun_m_parts =
    chaingunParts<6>(weapon::WeaponType::k_chaingun_m);
inline constexpr std::array<WeaponPart, 9> k_chaingun_l_parts =
    chaingunParts<9>(weapon::WeaponType::k_chaingun_l);

/// \brief The two half-limbs of the bar `(0, forward, up)` with half span `2 * half_span`: one
///   part per side of the hinge, each `(half_span, k_impaler_limb_half_width,
///   k_impaler_limb_half_thickness)` half extents, spinning and folding.
[[nodiscard]] constexpr std::array<WeaponPart, 2> halfLimbs(MilliMeterI32 half_span,
                                                            MilliMeterI32 forward,
                                                            MilliMeterI32 up) {
    WeaponPart const plus{.shape = WeaponPartShape::k_box,
                          .offset = {.right = half_span, .forward = forward, .up = up},
                          .half_extents = {.right = half_span,
                                           .forward = k_impaler_limb_half_width,
                                           .up = k_impaler_limb_half_thickness},
                          .spins = true,
                          .folds = true};
    WeaponPart minus = plus;
    minus.offset = mirroredAcrossRight(plus.offset);
    return {plus, minus};
}

/// \brief The spine box of impaler `type` at offset 0: half extents `classRuleHalfExtents(type)`.
[[nodiscard]] constexpr WeaponPart impalerSpine(weapon::WeaponType type) {
    return WeaponPart{.shape = WeaponPartShape::k_box,
                      .offset = {.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm},
                      .half_extents = classRuleHalfExtents(type)};
}

/// \brief The half-limbs of impaler `type` on its spine: `halfLimbs(impalerLimbHalfSpan(type),
///   spine.forward * 3 / 5, spine.up + k_impaler_hinge_standoff)` (hinges on the spine's surface,
///   three fifths toward its front).
[[nodiscard]] constexpr std::array<WeaponPart, 2> impalerLimb(weapon::WeaponType type) {
    FrameOffsetMm const spine = classRuleHalfExtents(type);
    return halfLimbs(impalerLimbHalfSpan(type), spine.forward * 3 / 5,
                     spine.up + k_impaler_hinge_standoff);
}

/// \brief The impaler XS' spine box at offset 0: the side-arm class rule's half extents
///   (`classRuleHalfExtents(k_pistol)`).
inline constexpr WeaponPart k_impaler_xs_spine{
    .shape = WeaponPartShape::k_box,
    .offset = {.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm},
    .half_extents = classRuleHalfExtents(weapon::WeaponType::k_pistol)};

/// \brief The impaler XS' parts: `k_impaler_xs_spine`, then the two half-limbs of the one
///   bar at roll 0, folding and not spinning: half span `impalerLimbHalfSpan`, half width
///   `k_impaler_xs_limb_half_width`, half thickness `k_impaler_xs_limb_half_thickness`,
///   hinged at `up = spine.up + k_impaler_xs_hinge_standoff`, `forward = spine.forward * 3 /
///   5`.
[[nodiscard]] constexpr std::array<WeaponPart, 3> impalerXsParts() {
    FrameOffsetMm const spine = k_impaler_xs_spine.half_extents;
    MilliMeterI32 const half_span = impalerLimbHalfSpan(weapon::WeaponType::k_impaler_xs);
    WeaponPart const plus{.shape = WeaponPartShape::k_box,
                          .offset = {.right = half_span,
                                     .forward = spine.forward * 3 / 5,
                                     .up = spine.up + k_impaler_xs_hinge_standoff},
                          .half_extents = {.right = half_span,
                                           .forward = k_impaler_xs_limb_half_width,
                                           .up = k_impaler_xs_limb_half_thickness},
                          .folds = true};
    WeaponPart minus = plus;
    minus.offset = mirroredAcrossRight(plus.offset);
    return {k_impaler_xs_spine, plus, minus};
}

inline constexpr std::array<WeaponPart, 3> k_impaler_xs_parts = impalerXsParts();

inline constexpr std::array<WeaponPart, 2> k_impaler_s_limb =
    impalerLimb(weapon::WeaponType::k_impaler_s);
inline constexpr std::array<WeaponPart, 2> k_impaler_m_limb =
    impalerLimb(weapon::WeaponType::k_impaler_m);
inline constexpr std::array<WeaponPart, 2> k_impaler_l_limb =
    impalerLimb(weapon::WeaponType::k_impaler_l);

inline constexpr WeaponPart k_impaler_s_spine = impalerSpine(weapon::WeaponType::k_impaler_s);
inline constexpr WeaponPart k_impaler_m_spine = impalerSpine(weapon::WeaponType::k_impaler_m);
inline constexpr WeaponPart k_impaler_l_spine = impalerSpine(weapon::WeaponType::k_impaler_l);

/// \brief `limb` rolled to `roll`, every other field unchanged.
[[nodiscard]] constexpr WeaponPart rolledLimb(WeaponPart limb, DegreeI32 roll) {
    limb.roll = roll;
    return limb;
}

/// \brief The spine followed by both halves of `limb` at each of `rolls`, in order.
template <std::size_t N>
[[nodiscard]] constexpr std::array<WeaponPart, 1 + (2 * N)> impalerParts(
    WeaponPart spine, std::array<WeaponPart, 2> limb, std::array<DegreeI32, N> rolls) {
    std::array<WeaponPart, 1 + (2 * N)> parts{};
    parts[0] = spine;
    for (std::size_t i = 0; i < N; ++i) {
        parts[1 + (2 * i)] = rolledLimb(limb[0], rolls[i]);
        parts[2 + (2 * i)] = rolledLimb(limb[1], rolls[i]);
    }
    return parts;
}

inline constexpr std::array<WeaponPart, 5> k_impaler_s_parts =
    impalerParts(k_impaler_s_spine, k_impaler_s_limb, std::array{0 * deg, 180 * deg});

inline constexpr std::array<WeaponPart, 9> k_impaler_m_parts = impalerParts(
    k_impaler_m_spine, k_impaler_m_limb, std::array{0 * deg, 90 * deg, 180 * deg, 270 * deg});

inline constexpr std::array<WeaponPart, 13> k_impaler_l_parts =
    impalerParts(k_impaler_l_spine, k_impaler_l_limb,
                 std::array{0 * deg, 60 * deg, 120 * deg, 180 * deg, 240 * deg, 300 * deg});

/// \brief True when every folding part of `parts`, folded back from its hinge (forward `[f - 2s,
///   f]`), lies within the length of `spine`: its rear end no further back than the spine's rear
///   (`f - 2s >= -spine.forward`) and its hinge, the folded front end, no further forward than the
///   spine's front (`f <= spine.forward`).
[[nodiscard]] constexpr bool foldedLimbsStayOnTheSpine(std::span<WeaponPart const> parts,
                                                       WeaponPart const& spine) {
    for (WeaponPart const& part : parts) {
        if (!part.folds) continue;
        if (part.offset.forward - (2 * part.half_extents.right) < -spine.half_extents.forward) {
            return false;
        }
        if (part.offset.forward > spine.half_extents.forward) return false;
    }
    return true;
}
static_assert(foldedLimbsStayOnTheSpine(k_impaler_xs_parts, k_impaler_xs_spine));
static_assert(foldedLimbsStayOnTheSpine(k_impaler_s_parts, k_impaler_s_spine));
static_assert(foldedLimbsStayOnTheSpine(k_impaler_m_parts, k_impaler_m_spine));
static_assert(foldedLimbsStayOnTheSpine(k_impaler_l_parts, k_impaler_l_spine));

/// \brief The smallest integer mm `R >= max(spine.half_extents.right, spine.half_extents.up)` with
///   `R^2 >= (r + t)^2 + w^2` for every folding part of `parts` (`r = |offset.up|`, `t =
///   half_extents.up`, `w = half_extents.forward`).
[[nodiscard]] constexpr MilliMeterI32 foldedRadius(std::span<WeaponPart const> parts,
                                                   WeaponPart const& spine) {
    I64 radius = std::max(spine.half_extents.right, spine.half_extents.up).numerical_value_in(mm);
    for (WeaponPart const& part : parts) {
        if (!part.folds) continue;
        I64 const r = part.offset.up.numerical_value_in(mm);
        I64 const rt = (r < 0 ? -r : r) + part.half_extents.up.numerical_value_in(mm);
        I64 const w = part.half_extents.forward.numerical_value_in(mm);
        I64 const needed = (rt * rt) + (w * w);
        while (radius * radius < needed) ++radius;
    }
    return static_cast<I32>(radius) * mm;
}

}  // namespace detail

inline namespace modelling {

/// \brief The solids `type` is built from, around the envelope centre in the weapon frame;
///   empty means "one box equal to the envelope".
/// \detail Non-empty for the light pistol, the revolver, the shotgun, the chaingun s/m/l, the
///   railgun, the mortar, the thumper, the grenade launchers s/m/l, the ball launcher, the wrist
///   crossbows and the impaler / imploder s/m/l, each built by a stated construction inside
///   its envelope `E = weaponBoxHalfExtents(type)`:
///   - light pistol (`k_pistol`), 2 parts: a receiver box at `(0, -E.forward +
///     k_pistol_receiver_half_length, 0)`, half extents `(E.right, k_pistol_receiver_half_length,
///     E.up)`; a round barrel (`k_cylinder`) on the axis, radius
///     `weaponBoreHalfExtents(k_pistol).right`, half length `k_pistol_barrel_half_length`, front
///     face at `E.forward`;
///   - revolver (`k_revolver`), 5 parts, with `R = k_revolver_chamber_ring_radius`, `f =
///     -E.forward + 2 * k_revolver_rear_half_length + k_revolver_drum_half_length` (the drum's
///     centre): a rear frame box behind the drum (`(0, -E.forward + k_revolver_rear_half_length,
///     0)`, half extents `(k_revolver_frame_half_width, k_revolver_rear_half_length, E.up)`); a
///     top and a bottom strap box over the drum's length at `up = +-(E.up -
///     k_revolver_strap_half_thickness)`, half extents `(k_revolver_frame_half_width,
///     k_revolver_drum_half_length, k_revolver_strap_half_thickness)`; a square barrel box at `up
///     = R`, section half extents `weaponBoreHalfExtents(k_revolver)`, from `f +
///     k_revolver_drum_half_length` (the drum's front face) to `E.forward`; the drum, a
///     cylinder on the envelope axis at `forward = f`, radius `k_revolver_drum_radius`, half
///     length `k_revolver_drum_half_length`. Only the drum reaches beyond
///     `k_revolver_frame_half_width` in `right`; every other part of it lies within it. No part of
///     either pistol spins, rolls, folds or breaks;
///   - shotgun: 2 barrel boxes at `right = +-E.right / 2`, half extents `(E.right / 2 -
///     k_shotgun_barrel_gap / 2, E.forward, E.up)`;
///   - chaingun: 1 rear block, a box from `-E.forward` to the barrels' rear end (half extents
///     `(E.right, E.forward * 2 / 5, E.up)` centred at `forward = -E.forward * 3 / 5`), then
///     `chaingunBarrelCount` spinning cylinders per cluster, where a cluster is the set of barrels
///     sharing one `spin_axis_offset` (one cluster on the axis for s and m; two for l, the right
///     one first, axes at `right = +-(chaingunRingRadius + k_chaingun_barrel_draw_radius +
///     k_chaingun_cluster_gap / 2)`, so 3 / 5 / 8 barrels): radius
///     `k_chaingun_barrel_draw_radius`, half length `E.forward * 3 / 5`, front ends at
///     `+E.forward`, on a ring of `chaingunRingRadius(type)` about the cluster axis, barrel `k` at
///     `2 pi k / n` from `+up` toward `-right` (the first at the top), offsets rounded to whole mm;
///   - railgun: 1 cylinder filling the envelope;
///   - mortar, thumper, grenade launcher s/m/l: 1 `k_rounded_box` filling the envelope,
///     `corner_radius = roundedCornerRadius(E)` (mortar 50, thumper 15, grenade launchers
///     15 / 20 / 20 mm);
///   - ball launcher: 1 `k_cylinder` filling the envelope (24, 115, 24); its muzzle is the front
///     face centre;
///   - impaler XS / imploder XS (shared by both): 1 spine box at offset 0 with the
///     side-arm class rule's half extents, then 2 half-limbs of one bar at roll 0 with
///     `spins == false`, `folds == true`: the bar lies horizontal on the spine's top face, hinged
///     at `up = spine.up + k_impaler_xs_hinge_standoff`, `forward = spine.forward * 3 / 5`,
///     half width `k_impaler_xs_limb_half_width`, half thickness
///     `k_impaler_xs_limb_half_thickness`.
///     Non-spinning at roll 0, so these parts fall under the per-axis envelope rule, not the
///     every-roll limb rule;
///   - impaler / imploder (shared by both families of one size): 1 spine box at offset 0
///     whose half extents follow the class rule (`weaponGripHalfExtents`), then `2 *
///     crossbowLimbCount` spinning half-limbs with `folds == true`, consecutive pairs mirrored in
///     `offset.right` and sharing one `roll`, hinged at `up = spine.up + 10` (on the spine's
///     surface) and `forward = spine.forward * 3 / 5`, half spans 90 / 110 / 130 (s/m/l), half
///     width 25 and half thickness 8 mm.
///   Every other part of every weapon has `folds == false`.
///   Every part lies inside `weaponBoxHalfExtents(type)`: a part with `spins == false` and
///   `roll == 0 deg` satisfies `|offset| + half_extents <= envelope` per axis; a chaingun barrel
///   satisfies `|spin_axis_offset.right| + ring radius + barrel radius <= envelope.right + 1 mm`
///   and `ring radius + barrel radius <= envelope.up + 1 mm` (ring radius = the barrel's distance
///   from its spin axis; the 1 mm allows for the whole-mm rounding of the trig-derived barrel
///   offsets) with its front end (`offset.forward + half_extents.forward`) at `+envelope.forward`;
///   a spinning crossbow half-limb (outer end `e = |offset.right| + half_extents.right`, half
///   thickness `t` = its `half_extents.up`, radius `r` = its `offset.up`) satisfies `sqrt(e^2 + (r
///   + t)^2) <= envelope.right` and `<= envelope.up`, and folded back from its hinge (forward `[f -
///   2s, f]` with `f = offset.forward`, `s = half_extents.right`) it stays within the spine's
///   length: `f - 2s >= -spine.forward` and `f <= spine.forward` (both static_asserted). Every size
///   is at most `k_weapon_part_max`.
/// \todo ISSUE 26-09-29-03 Fix weapon model shapes and code nits
[[nodiscard]] constexpr std::span<WeaponPart const> weaponParts(weapon::WeaponType type) {
    switch (type) {
        case weapon::WeaponType::k_pistol:
            return detail::k_pistol_parts;
        case weapon::WeaponType::k_revolver:
            return detail::k_revolver_parts;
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
        case weapon::WeaponType::k_mortar:
            return detail::k_mortar_parts;
        case weapon::WeaponType::k_thumper:
            return detail::k_thumper_parts;
        case weapon::WeaponType::k_grenade_launcher_s:
            return detail::k_grenade_launcher_s_parts;
        case weapon::WeaponType::k_grenade_launcher_m:
            return detail::k_grenade_launcher_m_parts;
        case weapon::WeaponType::k_grenade_launcher_l:
            return detail::k_grenade_launcher_l_parts;
        case weapon::WeaponType::k_ball_launcher:
            return detail::k_ball_launcher_parts;
        case weapon::WeaponType::k_impaler_xs:
        case weapon::WeaponType::k_imploder_xs:
            return detail::k_impaler_xs_parts;
        case weapon::WeaponType::k_impaler_s:
        case weapon::WeaponType::k_imploder_s:
            return detail::k_impaler_s_parts;
        case weapon::WeaponType::k_impaler_m:
        case weapon::WeaponType::k_imploder_m:
            return detail::k_impaler_m_parts;
        case weapon::WeaponType::k_impaler_l:
        case weapon::WeaponType::k_imploder_l:
            return detail::k_impaler_l_parts;
        default:
            return {};
    }
}

/// \brief Upper bound of `weaponParts(t).size()` over every weapon.
inline constexpr std::size_t k_weapon_part_max = 13;

/// \brief The melee grip, the whole melee weapon at rest: half extents (right 15, forward 50,
///   up 10); `forward` the blade axis, flat across `up`; its length covers every suit's palm width
///   (`2 * suitHand(suit).palm_half.right <= 2 * forward`, static_asserted in suit_geometry.hpp).
inline constexpr FrameOffsetMm k_melee_grip_half_extents{
    .right = 15 * mm, .forward = 50 * mm, .up = 10 * mm};

/// \brief The blade's length when it starts to extend: the grip's, `2 *
///   k_melee_grip_half_extents.forward`.
inline constexpr MilliMeterI32 k_melee_folded_length = 2 * k_melee_grip_half_extents.forward;

/// \brief The envelope of `type` drawn folded (at rest), as half extents in the weapon frame.
/// \detail Impaler / imploder s/m/l: `(R, spine.forward, R)` with `spine =
///   detail::classRuleHalfExtents(type)` (the first `weaponParts` entry's half extents) and `R =
///   detail::impalerFoldedRadius(type)`, so every part of the impaler, the spine included and
///   every half-limb fully folded (`weaponPartPoses` at `fold = 1`) at every roll, lies inside
///   this envelope (drawn_weapon_parts.hpp static_asserts the equality with the parts).
///   `k_sword`, `k_shock_baton`, `k_speed_lance` and `k_buckler`: `k_melee_grip_half_extents`
///   (the grip alone; the blade is drawn only in the swing). The wrist crossbows (impaler and
///   imploder XS), with `spine = detail::classRuleHalfExtents(k_pistol)`: `(max(spine.right,
///   detail::k_impaler_xs_limb_half_width), spine.forward, max(spine.up, spine.up +
///   detail::k_impaler_xs_hinge_standoff + detail::k_impaler_xs_limb_half_thickness))`, the
///   folded bar at its one roll; its `right` never exceeds the side-arm class rule's
///   (static_asserted). Every other type: `weaponBoxHalfExtents(type)`. Never larger than
///   `weaponBoxHalfExtents(type)` on any axis. Pure, constexpr.
[[nodiscard]] constexpr FrameOffsetMm weaponFoldedHalfExtents(weapon::WeaponType type) {
    switch (type) {
        case weapon::WeaponType::k_sword:
        case weapon::WeaponType::k_shock_baton:
        case weapon::WeaponType::k_speed_lance:
        case weapon::WeaponType::k_buckler:
            return k_melee_grip_half_extents;
        case weapon::WeaponType::k_impaler_xs:
        case weapon::WeaponType::k_imploder_xs: {
            FrameOffsetMm const spine = detail::classRuleHalfExtents(weapon::WeaponType::k_pistol);
            return {.right = std::max(spine.right, detail::k_impaler_xs_limb_half_width),
                    .forward = spine.forward,
                    .up = std::max(spine.up, spine.up + detail::k_impaler_xs_hinge_standoff +
                                                 detail::k_impaler_xs_limb_half_thickness)};
        }
        case weapon::WeaponType::k_impaler_s:
        case weapon::WeaponType::k_imploder_s:
        case weapon::WeaponType::k_impaler_m:
        case weapon::WeaponType::k_imploder_m:
        case weapon::WeaponType::k_impaler_l:
        case weapon::WeaponType::k_imploder_l: {
            MilliMeterI32 const radius = detail::impalerFoldedRadius(type);
            return {.right = radius,
                    .forward = detail::classRuleHalfExtents(type).forward,
                    .up = radius};
        }
        default:
            return weaponBoxHalfExtents(type);
    }
}

static_assert(weaponBoxHalfExtents(weapon::WeaponType::k_impaler_xs).forward <=
                  detail::classRuleHalfExtents(weapon::WeaponType::k_pistol).forward,
              "the impaler XS is never longer than the side-arm class rule");
static_assert(weaponFoldedHalfExtents(weapon::WeaponType::k_impaler_xs).right <=
                  detail::classRuleHalfExtents(weapon::WeaponType::k_pistol).right,
              "the folded impaler XS is never wider than the side-arm class rule");
static_assert(weaponBoxHalfExtents(weapon::WeaponType::k_pistol).right >=
                      weaponBoreHalfExtents(weapon::WeaponType::k_pistol).right &&
                  weaponBoxHalfExtents(weapon::WeaponType::k_pistol).up >=
                      weaponBoreHalfExtents(weapon::WeaponType::k_pistol).up,
              "the light pistol holds its bore");

/// \brief The grapple launcher's own envelope (half extents, weapon frame); it has no slot row.
inline constexpr FrameOffsetMm k_grapple_launcher_half_extents{
    .right = 40 * mm, .forward = 250 * mm, .up = 40 * mm};

/// \brief The box the hands hold on `type` (and the box a rail runs under, `weaponRail`), as half
///   extents centred on the envelope and sharing its axes: the spine of an impaler, imploder
///   or impaler XS (the first `weaponParts` entry, offset 0); `k_grapple`: the launcher's own
///   envelope `k_grapple_launcher_half_extents` (its `weaponBoxHalfExtents` is zero), so the
///   launcher's rail follows the same rule as every gun's; `weaponBoxHalfExtents(type)` for every
///   other type. The spine's half extents are `detail::classRuleHalfExtents(k_pistol)` for the
///   impaler and imploder XS and `detail::classRuleHalfExtents(type)` for the impalers and
///   imploders s/m/l (drawn_weapon_parts.hpp static_asserts the equality with the parts). Pure,
///   constexpr.
[[nodiscard]] constexpr FrameOffsetMm weaponGripHalfExtents(weapon::WeaponType type) {
    if (type == weapon::WeaponType::k_grapple) return k_grapple_launcher_half_extents;
    if (crossbowLimbCount(type) == 1) {
        return detail::classRuleHalfExtents(weapon::WeaponType::k_pistol);
    }
    if (crossbowLimbCount(type) > 1) return detail::classRuleHalfExtents(type);
    return weaponBoxHalfExtents(type);
}

/// \brief The trigger box every gun carries under its grip: half extents (right 15, forward 25,
///   up 40), small enough for every suit's hand: the palm covers its height and the fingers reach
///   around its width (`suitHand`, static_asserted in suit_geometry.hpp).
inline constexpr FrameOffsetMm k_weapon_trigger_half_extents{
    .right = 15 * mm, .forward = 25 * mm, .up = 40 * mm};

/// \brief The light pistol's seated magazine (half extents, weapon frame): narrower than the
///   trigger box in `right` and `forward`, and taller, so it fills the grip and sticks out under
///   it (static_asserted). The loose magazine of a reload has the same size.
inline constexpr FrameOffsetMm k_pistol_magazine_half_extents{
    .right = 10 * mm, .forward = 20 * mm, .up = 63 * mm};

/// \brief How far the seated magazine's centre sits below the trigger box's centre:
///   `k_pistol_magazine_half_extents.up - k_weapon_trigger_half_extents.up`, so the magazine's top
///   face is the trigger box's top face and its bottom face lies `2 * k_pistol_magazine_seat_drop`
///   below the trigger box's bottom face.
inline constexpr MilliMeterI32 k_pistol_magazine_seat_drop =
    k_pistol_magazine_half_extents.up - k_weapon_trigger_half_extents.up;
static_assert(k_pistol_magazine_half_extents.right < k_weapon_trigger_half_extents.right &&
                  k_pistol_magazine_half_extents.forward < k_weapon_trigger_half_extents.forward &&
                  k_pistol_magazine_seat_drop > 0 * mm,
              "the magazine is narrower than the grip and sticks out under it");

/// \brief How far the shotgun's barrels tilt down about their hinge at the height of its break
///   Engineering: visibly open, the muzzles below the grip line.
inline constexpr DegreeI32 k_shotgun_break_deg = 35 * deg;

/// \brief Whether a gun carried by `carrier` hangs from a robotic weapon arm, and so rides a rail
///   instead of carrying a trigger box: true for `k_large` (the heavy's large arm) and `k_arm`
///   (the arm slot's weapon arm, which also carries the grapple launcher); false for every other
///   category (`k_side_arm`, `k_small`, `k_medium` are held in human hands; `k_melee`, `k_none`,
///   `k_count`). Pure, constexpr.
[[nodiscard]] constexpr bool carrierRidesRail(weapon::WeaponCategoryType carrier) {
    return carrier == weapon::WeaponCategoryType::k_large ||
           carrier == weapon::WeaponCategoryType::k_arm;
}

}  // namespace modelling

namespace detail {

/// \brief Whether `category` is one a human hand holds (`k_side_arm`, `k_small`, `k_medium`).
[[nodiscard]] constexpr bool handHeldCategory(weapon::WeaponCategoryType category) {
    return category == weapon::WeaponCategoryType::k_side_arm ||
           category == weapon::WeaponCategoryType::k_small ||
           category == weapon::WeaponCategoryType::k_medium;
}

}  // namespace detail

inline namespace modelling {

/// \brief The trigger box of `type` carried by `carrier`, as a `k_box` part in the weapon frame.
///   Engaged exactly when `carrierRidesRail(carrier)` is false, `carrier` is `k_side_arm`,
///   `k_small` or `k_medium`, and `weapon::describe(type).category` is `k_side_arm`, `k_small` or
///   `k_medium`; `nullopt` otherwise. That covers every `k_large` weapon, `k_railgun`,
///   `k_grapple`, melee, every other arm item and `k_none` on any carrier, and every type on
///   `k_large`, `k_arm`, `k_melee`, `k_none` or `k_count`. When engaged: `half_extents =
///   k_weapon_trigger_half_extents`, `offset = (0, -g.forward * n / 6, -(g.up +
///   k_weapon_trigger_half_extents.up))` with `g = weaponGripHalfExtents(type)` and `n = 3` for an
///   impaler or imploder (`crossbowLimbCount(type) > 1`), `n = 4` otherwise, the wrist
///   crossbows included (the side-arm class rule's grip) (integer mm, `/` truncating toward zero;
///   `4 g / 6 == 2 g / 3`). So its top face touches the grip box's bottom face, centred under the
///   grip box's rear third, or for the impalers half the spine's half length behind its centre (the
///   right arm holding the long spine less bent, inside the human joint ranges in every body
///   motion). For every type but the crossbows the grip box is the envelope and the trigger box
///   lies outside `weaponBoxHalfExtents(type)`, directly below it; for an impaler or imploder
///   it lies directly under the spine, inside the (taller) limb envelope; for a impaler XS it
///   lies directly under the spine with its top reaching into the envelope's `up`, its bottom below
///   the envelope. `spins`, `folds`, `breaks` false and `roll` 0: it never spins or folds. Not part
///   of `weaponParts`. Pure, constexpr.
[[nodiscard]] constexpr std::optional<WeaponPart> weaponTriggerBox(
    weapon::WeaponType type, weapon::WeaponCategoryType carrier) {
    if (!detail::handHeldCategory(carrier) ||
        !detail::handHeldCategory(weapon::describe(type).category)) {
        return std::nullopt;
    }
    FrameOffsetMm const grip = weaponGripHalfExtents(type);
    I32 const rear_sixths = crossbowLimbCount(type) > 1 ? 3 : 4;
    return WeaponPart{.shape = WeaponPartShape::k_box,
                      .offset = {.right = 0 * mm,
                                 .forward = -(grip.forward * rear_sixths / 6),
                                 .up = -(grip.up + k_weapon_trigger_half_extents.up)},
                      .half_extents = k_weapon_trigger_half_extents};
}

/// \brief The seated magazine of `type` carried by `carrier`, as a `k_box` part in the weapon
///   frame. Engaged exactly when `type` is `k_pistol` and `weaponTriggerBox(type, carrier)` is
///   engaged (a hand-held carrier: `k_side_arm`, `k_small`, `k_medium`); `nullopt` for every other
///   type (the revolver included) and on every other carrier. When engaged: half extents
///   `k_pistol_magazine_half_extents`, offset `(t.right, t.forward, t.up -
///   k_pistol_magazine_seat_drop)` with `t` the trigger box's offset: centred under the grip in
///   `right` and `forward`, top face on the trigger box's top face. `spins`, `folds`, `breaks`
///   false, `roll` 0. Not part of `weaponParts`; it lies outside the envelope, below it.
///   Pure, constexpr.
[[nodiscard]] constexpr std::optional<WeaponPart> weaponMagazineBox(
    weapon::WeaponType type, weapon::WeaponCategoryType carrier) {
    if (type != weapon::WeaponType::k_pistol) return std::nullopt;
    std::optional<WeaponPart> const trigger = weaponTriggerBox(type, carrier);
    if (!trigger.has_value()) return std::nullopt;
    return WeaponPart{.shape = WeaponPartShape::k_box,
                      .offset = {.right = trigger->offset.right,
                                 .forward = trigger->offset.forward,
                                 .up = trigger->offset.up - k_pistol_magazine_seat_drop},
                      .half_extents = k_pistol_magazine_half_extents};
}

/// \brief The rail cross-section every rail-carried gun shares (`weaponRail`): half width `right`
///   20 mm and half thickness `up` 10 mm (`forward` unused, 0). Engineering: the same rail
///   sits under every gun a robot arm carries, so one claw set fits all; its full width (40 mm) is
///   about 30 % of the large envelope's 130 mm half width; a thin slide.
inline constexpr FrameOffsetMm k_weapon_rail_half_section{
    .right = 20 * mm, .forward = 0 * mm, .up = 10 * mm};

/// \brief The rail under `type` carried by `carrier`, as a `k_box` part in the weapon frame.
///   Engaged exactly when `carrierRidesRail(carrier)` and `type` is a rail gun: category
///   `k_side_arm`, `k_small`, `k_medium` or `k_large` (`weapon::describe(type).category`), or
///   `type` is `k_railgun` or `k_grapple`; `nullopt` otherwise (every type on a carrier other than
///   `k_large` and `k_arm`; `k_none`, melee, the shock baton, the throwables, the protector and
///   the marker on any carrier). With `g = weaponGripHalfExtents(type)` and `q =
///   k_weapon_rail_half_section`: `half_extents = (q.right, f, q.up)` and `offset = (0, c, -(g.up +
///   q.up))` (right, forward, up), so its top face lies on the grip box's bottom face; the section
///   is the same for every gun (one claw set fits all). `f`, `c`:
///   - an impaler or imploder (`crossbowLimbCount(type) > 1`; its rail is its folded
///     limb): `f = s`, `c = (g.forward * 3 / 5) - s` with `s =
///     detail::impalerLimbHalfSpan(type)` (integer mm, `/` truncating), the place of the bottom
///     limb folded back from its hinge (`impalerLimb`: hinge `g.forward * 3 / 5` forward, `g.up +
///     k_impaler_hinge_standoff` under the spine's axis, a half-limb `2 s` long), widened to the
///     claws' section; it lies inside the spine's length;
///   - every other rail gun: `f = g.forward`, `c = 0`, the grip box's whole length.
///   `spins`, `folds`, `breaks` false, `roll` 0. Not part of `weaponParts`. For every type and
///   carrier at most one of `weaponTriggerBox` and `weaponRail` is engaged. On a robot carrier the
///   rail is engaged for every rail gun; on a hand-held carrier the trigger box is engaged for
///   every side-arm, small and medium type. Pure, constexpr.
[[nodiscard]] constexpr std::optional<WeaponPart> weaponRail(weapon::WeaponType type,
                                                             weapon::WeaponCategoryType carrier) {
    if (!carrierRidesRail(carrier)) return std::nullopt;
    weapon::WeaponCategoryType const category = weapon::describe(type).category;
    bool const rail_gun =
        detail::handHeldCategory(category) || category == weapon::WeaponCategoryType::k_large ||
        type == weapon::WeaponType::k_railgun || type == weapon::WeaponType::k_grapple;
    if (!rail_gun) return std::nullopt;
    FrameOffsetMm const grip = weaponGripHalfExtents(type);
    bool const impaler = crossbowLimbCount(type) > 1;
    MilliMeterI32 const limb = detail::impalerLimbHalfSpan(type);
    return WeaponPart{.shape = WeaponPartShape::k_box,
                      .offset = {.right = 0 * mm,
                                 .forward = impaler ? (grip.forward * 3 / 5) - limb : 0 * mm,
                                 .up = -(grip.up + k_weapon_rail_half_section.up)},
                      .half_extents = {.right = k_weapon_rail_half_section.right,
                                       .forward = impaler ? limb : grip.forward,
                                       .up = k_weapon_rail_half_section.up}};
}

}  // namespace modelling

namespace detail {

/// \brief True for every type when `weaponFoldedHalfExtents(type)` is no larger than
///   `weaponBoxHalfExtents(type)` on any axis, and every crossbow holds its spine at offset 0 plus
///   two half-limbs per `crossbowLimbCount` bar.
[[nodiscard]] constexpr bool foldedEnvelopesFitTheBox() {
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        FrameOffsetMm const folded = weaponFoldedHalfExtents(type);
        FrameOffsetMm const box = weaponBoxHalfExtents(type);
        if (folded.right > box.right || folded.forward > box.forward || folded.up > box.up) {
            return false;
        }
        if (crossbowLimbCount(type) == 0) continue;
        std::span<WeaponPart const> const parts = weaponParts(type);
        if (parts[0].offset != FrameOffsetMm{.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm}) {
            return false;
        }
        if (parts.size() != 1u + (2u * crossbowLimbCount(type))) return false;
    }
    return true;
}
static_assert(foldedEnvelopesFitTheBox());

/// \brief Every `k_rounded_box` part has `0 < corner_radius <= min(right, up)` of its half
///   extents; every other part has `corner_radius == 0`.
[[nodiscard]] constexpr bool cornerRadiiFitTheirParts() {
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        for (WeaponPart const& part : weaponParts(static_cast<weapon::WeaponType>(i))) {
            bool const rounded = part.shape == WeaponPartShape::k_rounded_box;
            if (!rounded && part.corner_radius != 0 * mm) return false;
            if (rounded &&
                (part.corner_radius <= 0 * mm ||
                 part.corner_radius > std::min(part.half_extents.right, part.half_extents.up))) {
                return false;
            }
        }
    }
    return true;
}
static_assert(cornerRadiiFitTheirParts());

}  // namespace detail

inline namespace modelling {

/// \brief Upper bound of `weaponMuzzles(t).size()` over every weapon.
inline constexpr std::size_t k_weapon_muzzle_max = 2;

}  // namespace modelling

namespace detail {

/// \brief How far every muzzle of `type` sits behind the envelope's front face, in whole 10 mm
///   steps; 0 for `k_none` and the zero-envelope arm items.
/// \detail Per weapon: chaingun s 60, m 180; disc launcher s 80, m 180; shuriken
///   launcher s 80, m 180; impaler and imploder s 40, m 110; grenade launcher s 90, m 170 mm;
///   every other weapon 0 (the large weapons, the side arms, the railgun).
/// \todo ISSUE 26-09-28-17 Muzzle, pellet and folding-weapon test gaps
[[nodiscard]] constexpr MilliMeterI32 weaponMuzzleInset(weapon::WeaponType type) {
    switch (type) {
        case weapon::WeaponType::k_chaingun_s:
            return 60 * mm;
        case weapon::WeaponType::k_impaler_s:
        case weapon::WeaponType::k_imploder_s:
            return 40 * mm;
        case weapon::WeaponType::k_grenade_launcher_s:
            return 90 * mm;
        case weapon::WeaponType::k_disc_launcher_s:
        case weapon::WeaponType::k_shuriken_launcher_s:
            return 80 * mm;
        case weapon::WeaponType::k_chaingun_m:
        case weapon::WeaponType::k_disc_launcher_m:
        case weapon::WeaponType::k_shuriken_launcher_m:
            return 180 * mm;
        case weapon::WeaponType::k_impaler_m:
        case weapon::WeaponType::k_imploder_m:
            return 110 * mm;
        case weapon::WeaponType::k_grenade_launcher_m:
            return 170 * mm;
        default:
            return 0 * mm;
    }
}

/// \brief The largest `offset.up` among the `spins` parts of `parts` (0 when there is none): the
///   height of a single-cluster chaingun's top barrel.
[[nodiscard]] constexpr MilliMeterI32 topSpinningPartUp(std::span<WeaponPart const> parts) {
    MilliMeterI32 top = 0 * mm;
    for (WeaponPart const& part : parts) {
        if (part.spins) top = std::max(top, part.offset.up);
    }
    return top;
}

/// \brief The large chaingun's cluster ring radius (a barrel's distance from its cluster's spin
///   axis), `chaingunRingRadius(k_chaingun_l)`; the `up` of both of its muzzles (each cluster's top
///   barrel).
inline constexpr MilliMeterI32 k_chaingun_l_ring_radius =
    chaingunRingRadius(weapon::WeaponType::k_chaingun_l);

/// \brief True when every `spins` part of the large chaingun lies at a squared distance `ring²`
///   from its `spin_axis_offset` with `(k_chaingun_l_ring_radius - 1)² < ring² <=
///   (k_chaingun_l_ring_radius + 1)²` (integer mm).
[[nodiscard]] constexpr bool chaingunLRingRadiusMatchesItsBarrels() {
    I64 const radius = k_chaingun_l_ring_radius.numerical_value_in(mm);
    for (WeaponPart const& part : k_chaingun_l_parts) {
        if (!part.spins) continue;
        I64 const right = (part.offset.right - part.spin_axis_offset.right).numerical_value_in(mm);
        I64 const up = (part.offset.up - part.spin_axis_offset.up).numerical_value_in(mm);
        I64 const ring_squared = (right * right) + (up * up);
        if (ring_squared <= (radius - 1) * (radius - 1)) return false;
        if (ring_squared > (radius + 1) * (radius + 1)) return false;
    }
    return true;
}
static_assert(chaingunLRingRadiusMatchesItsBarrels());

/// \brief The muzzles of one weapon: the first `count` entries of `muzzles` are live.
struct WeaponMuzzleSet {
    std::array<FrameOffsetMm, k_weapon_muzzle_max> muzzles{};
    std::size_t count = 1;
};

/// \brief `type`'s muzzle set as documented at `weaponMuzzles`.
[[nodiscard]] constexpr WeaponMuzzleSet weaponMuzzleSet(weapon::WeaponType type) {
    MilliMeterI32 const forward = -weaponMuzzleInset(type);
    switch (type) {
        case weapon::WeaponType::k_chaingun_s:
            return {.muzzles =
                        {{{.right = 0 * mm, .forward = forward, .up = chaingunRingRadius(type)}}},
                    .count = 1};
        case weapon::WeaponType::k_chaingun_m:
            return {.muzzles =
                        {{{.right = 0 * mm, .forward = forward, .up = chaingunRingRadius(type)}}},
                    .count = 1};
        case weapon::WeaponType::k_chaingun_l:
            return {.muzzles = {{{.right = k_chaingun_l_left_axis.right,
                                  .forward = forward,
                                  .up = k_chaingun_l_ring_radius},
                                 {.right = k_chaingun_l_right_axis.right,
                                  .forward = forward,
                                  .up = k_chaingun_l_ring_radius}}},
                    .count = 2};
        case weapon::WeaponType::k_shotgun: {
            MilliMeterI32 const half_right = weaponBoxHalfExtents(type).right / 2;
            return {.muzzles = {{{.right = -half_right, .forward = forward, .up = 0 * mm},
                                 {.right = half_right, .forward = forward, .up = 0 * mm}}},
                    .count = 2};
        }
        case weapon::WeaponType::k_revolver:
            return {.muzzles = {{{.right = 0 * mm,
                                  .forward = forward,
                                  .up = k_revolver_chamber_ring_radius}}},
                    .count = 1};
        default:
            return {.muzzles = {{{.right = 0 * mm, .forward = forward, .up = 0 * mm}}}, .count = 1};
    }
}

/// \brief `weaponMuzzleSet` of every `WeaponType`, indexed by its underlying value.
inline constexpr std::array<WeaponMuzzleSet, static_cast<std::size_t>(weapon::WeaponType::k_count)>
    k_weapon_muzzle_sets = [] {
        std::array<WeaponMuzzleSet, static_cast<std::size_t>(weapon::WeaponType::k_count)> sets{};
        for (std::size_t i = 0; i < sets.size(); ++i) {
            sets[i] = weaponMuzzleSet(static_cast<weapon::WeaponType>(i));
        }
        return sets;
    }();

/// \brief True when every muzzle of `type` sits inside its model and its anchor is exact: each
///   `forward <= 0`; for a chaingun `-forward < 2 *` its barrels' `half_extents.forward`; for any
///   other weapon with a non-zero envelope `-forward < 2 * weaponBoxHalfExtents(type).forward`;
///   `forward == 0` for a zero envelope; and every componentwise sum divides by the muzzle count.
[[nodiscard]] constexpr bool weaponMuzzlesInsideTheModel(weapon::WeaponType type) {
    WeaponMuzzleSet const& set = k_weapon_muzzle_sets[static_cast<std::size_t>(type)];
    MilliMeterI32 model_length = 2 * weaponBoxHalfExtents(type).forward;
    if (chaingunBarrelCount(type) > 0) {
        for (WeaponPart const& part : weaponParts(type)) {
            if (part.spins) model_length = 2 * part.half_extents.forward;
        }
    }
    I64 sum_right = 0;
    I64 sum_forward = 0;
    I64 sum_up = 0;
    for (std::size_t i = 0; i < set.count; ++i) {
        FrameOffsetMm const& muzzle = set.muzzles[i];
        if (muzzle.forward > 0 * mm) return false;
        if (model_length == 0 * mm && muzzle.forward != 0 * mm) return false;
        if (model_length > 0 * mm && -muzzle.forward >= model_length) return false;
        sum_right += muzzle.right.numerical_value_in(mm);
        sum_forward += muzzle.forward.numerical_value_in(mm);
        sum_up += muzzle.up.numerical_value_in(mm);
    }
    auto const count = static_cast<I64>(set.count);
    return sum_right % count == 0 && sum_forward % count == 0 && sum_up % count == 0;
}

/// \brief `weaponMuzzlesInsideTheModel` holds for every `WeaponType`.
[[nodiscard]] constexpr bool everyWeaponsMuzzlesInsideTheModel() {
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        if (!weaponMuzzlesInsideTheModel(static_cast<weapon::WeaponType>(i))) return false;
    }
    return true;
}
static_assert(everyWeaponsMuzzlesInsideTheModel());

}  // namespace detail

inline namespace modelling {

/// \brief Where rounds leave `type`, in the weapon frame, relative to the envelope's front-face
///   centre; one entry per barrel a round can leave from, in firing order.
/// \detail Size 2 for `k_chaingun_l` ([0] left cluster, [1] right cluster) and `k_shotgun`
///   ([0] left barrel, [1] right barrel); size 1 for every other weapon, including `k_none` and
///   the zero-envelope arm items (whose single muzzle is all zero). Per entry:
///   - `k_chaingun_s`/`k_chaingun_m`: `right == 0`, `up = chaingunRingRadius(type)`, the ring's top
///     barrel (equal to the largest `offset.up` among the weapon's `spins` parts of `weaponParts`,
///     static_asserted in drawn_weapon_parts.hpp).
///   - `k_chaingun_l`: `right` = its cluster's `spin_axis_offset.right` (entry 0 negative, entry 1
///     positive, mirrored: equal `forward` and `up`, opposite `right`); `up` = that cluster's ring
///     radius (distance of a barrel's `offset` from its `spin_axis_offset`) rounded to whole mm,
///     i.e. `(up - 1)² < ring² <= (up + 1)²` in integer mm for every barrel.
///   - `k_shotgun`: with `E = weaponBoxHalfExtents(k_shotgun)`, entry 0 `(-(E.right / 2), forward,
///     0)`, entry 1 `(E.right / 2, forward, 0)`: the `offset.right`/`offset.up` of the two
///     `weaponParts` boxes ordered by increasing `right` (static_asserted in
///     drawn_weapon_parts.hpp).
///   - `k_revolver`: `right == 0`, `up = k_revolver_chamber_ring_radius` (the top chamber's line).
///   - every other weapon: `right == up == 0`.
///   `forward` is the same for all muzzles of one weapon, `<= 0` (the muzzle sits inside the
///   model), and strictly inside the model: for a chaingun `-forward < 2 * ` its barrels'
///   `half_extents.forward`; otherwise `-forward < 2 * weaponBoxHalfExtents(type).forward`.
///   `forward == 0` for `k_none` and the zero-envelope arm items. Every size is at most
///   `k_weapon_muzzle_max`. The drawn chaingun ring has a barrel on each of these at every shot
///   (animation `chaingunSpinAngle`).
[[nodiscard]] constexpr std::span<FrameOffsetMm const> weaponMuzzles(weapon::WeaponType type) {
    detail::WeaponMuzzleSet const& set =
        detail::k_weapon_muzzle_sets[static_cast<std::size_t>(type)];
    return std::span<FrameOffsetMm const>{set.muzzles.data(), set.count};
}

/// \brief The point a held gun's pose is built around (physics' `heldGunMuzzleAnchor`): the
///   componentwise mean of `weaponMuzzles(type)` (exact in integer mm), the muzzle itself for a
///   single-muzzle weapon.
/// \detail For `k_chaingun_l` and `k_shotgun` `right == 0` (the two muzzles are mirrored).
[[nodiscard]] constexpr FrameOffsetMm weaponMuzzleAnchor(weapon::WeaponType type) {
    std::span<FrameOffsetMm const> const muzzles = weaponMuzzles(type);
    FrameOffsetMm sum{.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm};
    for (FrameOffsetMm const& muzzle : muzzles) {
        sum.right += muzzle.right;
        sum.forward += muzzle.forward;
        sum.up += muzzle.up;
    }
    auto const count = static_cast<I32>(muzzles.size());
    return FrameOffsetMm{
        .right = sum.right / count, .forward = sum.forward / count, .up = sum.up / count};
}

/// \brief Which of `weaponMuzzles(weapon)` a shot leaves from, given the author's spawn count
///   before the shot: `(spawned_before / p) % weaponMuzzles(weapon).size()` with
///   `p = max(1, weapon::describe(weapon).firing.pellets)`.
/// \pre `weapon` is a valid `weapon::WeaponType` (below `k_count`).
/// \detail Always below `weaponMuzzles(weapon).size()`; 0 for every single-muzzle weapon, whatever
///   `spawned_before`. Two consecutive shots of a two-muzzle weapon (the second's `spawned_before`
///   = the first's plus `p`) get different indices. Usable in a constant expression.
[[nodiscard]] constexpr std::size_t muzzleIndexForShot(weapon::WeaponType weapon,
                                                       std::uint64_t spawned_before) {
    std::uint64_t const pellets =
        std::max<std::uint64_t>(1, weapon::describe(weapon).firing.pellets);
    return static_cast<std::size_t>((spawned_before / pellets) % weaponMuzzles(weapon).size());
}

/// \brief How far the claws' saddle reaches along a rail on either side of where they close:
///   `railClaw(k_utility_arm_segment_radius, k_weapon_rail_half_section).saddle_half.forward`
///   (modelling/suit/rail_claw.hpp static_asserts the equality).
inline constexpr MilliMeterI32 k_rail_grip_saddle_half_length = 70 * mm;

/// \brief Where along `rail` a robot arm's claws close on it, measured from the rail's centre
///   toward the gun's front (negative: toward its rear): `-(rail.half_extents.forward -
///   k_rail_grip_saddle_half_length)`, the rearmost point at which the claws' saddle stays on the
///   rail, so the gun reaches forward from the claws and the arm can come at them from behind. In
///   `[-h, 0]` (`h = rail.half_extents.forward`) for every rail at least
///   `k_rail_grip_saddle_half_length` long (every `weaponRail` result). Pure, constexpr.
[[nodiscard]] constexpr MilliMeterI32 railGripSlide(WeaponPart const& rail) {
    return k_rail_grip_saddle_half_length - rail.half_extents.forward;
}

/// \brief Where the holder touches `type` carried by `carrier`, in the weapon frame relative to
///   its muzzle anchor (`weaponMuzzleAnchor`): the point the hold table's grip (modelling/suit/
///   hold_table.hpp) puts in the world. With `E` the envelope's half extents
///   (`k_grapple_launcher_half_extents` for `k_grapple`, else `weaponBoxHalfExtents(type)`), the
///   envelope's centre lies at `(0, -E.forward, 0)` from the front-face centre, and:
///   - `weaponTriggerBox(type, carrier)` engaged (a side-arm, small or medium gun on a hand-held
///     carrier): the trigger box's centre, `(0, -E.forward, 0) + t.offset - a` (`t` the trigger
///     box, `a = weaponMuzzleAnchor(type)`): the grip the right hand closes on, inside the
///     trigger box;
///   - else `weaponRail(type, carrier)` engaged (a gun on the large carrier or the arm): the point
///     of the rail's bottom face centre line `railGripSlide(q)` along the rail from its centre,
///     `(0, -E.forward, 0) + (q.offset.right, q.offset.forward + railGripSlide(q), q.offset.up -
///     q.half_extents.up) - a` (`q` the rail): where the claws close, on the mount face;
///   - otherwise (`k_none`, melee, the throwables, the protector, the marker, or a type its carrier
///     never holds) `(0, 0, 0)`.
///   Integer mm; moves rigidly with the weapon frame. Pure, constexpr.
[[nodiscard]] constexpr FrameOffsetMm weaponGripPoint(weapon::WeaponType type,
                                                      weapon::WeaponCategoryType carrier) {
    FrameOffsetMm const envelope = type == weapon::WeaponType::k_grapple
                                       ? k_grapple_launcher_half_extents
                                       : weaponBoxHalfExtents(type);
    FrameOffsetMm const anchor = weaponMuzzleAnchor(type);
    auto const from_anchor = [&](FrameOffsetMm centred) {
        return FrameOffsetMm{.right = centred.right - anchor.right,
                             .forward = centred.forward - envelope.forward - anchor.forward,
                             .up = centred.up - anchor.up};
    };
    if (std::optional<WeaponPart> const trigger = weaponTriggerBox(type, carrier)) {
        return from_anchor(trigger->offset);
    }
    if (std::optional<WeaponPart> const rail = weaponRail(type, carrier)) {
        return from_anchor(FrameOffsetMm{.right = rail->offset.right,
                                         .forward = rail->offset.forward + railGripSlide(*rail),
                                         .up = rail->offset.up - rail->half_extents.up});
    }
    return FrameOffsetMm{.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm};
}

}  // namespace modelling

namespace detail {

/// \brief True when the values weapon_geometry.hpp states without reading the part tables equal
///   the part-derived ones, for every `WeaponType`: the chaingun s/m muzzle `up` is
///   `topSpinningPartUp(weaponParts(t))`; the shotgun's two muzzles' `(right, up)` are the
///   `(offset.right, offset.up)` of its two `weaponParts` boxes ordered by increasing `right`; for
///   every crossbow `weaponGripHalfExtents(t)` is its first part's half extents; for every crossbow
///   with `crossbowLimbCount(t) > 1`, `weaponFoldedHalfExtents(t) == (r, parts[0].forward, r)` with
///   `r = foldedRadius(parts, parts[0])`; for every crossbow with `crossbowLimbCount(t) == 1`,
///   `weaponFoldedHalfExtents(t) == (max(spine.right, limb.forward), spine.forward, max(spine.up,
///   limb.offset.up + limb.up))` with `spine = k_impaler_xs_spine.half_extents` and `limb =
///   k_impaler_xs_parts[1]` (half extents unless named `offset`).
[[nodiscard]] constexpr bool restatedValuesMatchTheParts() {
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        std::span<WeaponPart const> const parts = weaponParts(type);
        if (type == weapon::WeaponType::k_chaingun_s || type == weapon::WeaponType::k_chaingun_m) {
            if (weaponMuzzles(type)[0].up != topSpinningPartUp(parts)) return false;
        }
        if (type == weapon::WeaponType::k_shotgun) {
            bool const first_is_left = parts[0].offset.right < parts[1].offset.right;
            WeaponPart const& left = first_is_left ? parts[0] : parts[1];
            WeaponPart const& right = first_is_left ? parts[1] : parts[0];
            std::span<FrameOffsetMm const> const muzzles = weaponMuzzles(type);
            if (muzzles[0].right != left.offset.right || muzzles[0].up != left.offset.up ||
                muzzles[1].right != right.offset.right || muzzles[1].up != right.offset.up) {
                return false;
            }
        }
        if (crossbowLimbCount(type) > 0 && weaponGripHalfExtents(type) != parts[0].half_extents) {
            return false;
        }
        if (crossbowLimbCount(type) > 1) {
            MilliMeterI32 const r = foldedRadius(parts, parts[0]);
            if (weaponFoldedHalfExtents(type) !=
                FrameOffsetMm{.right = r, .forward = parts[0].half_extents.forward, .up = r}) {
                return false;
            }
        }
        if (crossbowLimbCount(type) == 1) {
            FrameOffsetMm const& spine = k_impaler_xs_spine.half_extents;
            WeaponPart const& limb = k_impaler_xs_parts[1];
            FrameOffsetMm const expected{
                .right = std::max(spine.right, limb.half_extents.forward),
                .forward = spine.forward,
                .up = std::max(spine.up, limb.offset.up + limb.half_extents.up)};
            if (weaponFoldedHalfExtents(type) != expected) return false;
        }
    }
    return true;
}
static_assert(restatedValuesMatchTheParts());

}  // namespace detail
}  // namespace unbound
