/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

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

// The geometric facts of every weapon the simulation reads, in integer mm and whole degrees: the
// class envelopes and bore floors, the box envelope, the chaingun barrel and crossbow limb counts,
// the folded envelope, the trigger box, the large weapons' rail, the muzzles and the grapple
// launcher's envelope. The solids each weapon is drawn from live in drawn_weapon_parts.hpp. Every
// offset here is in the weapon frame (the box's own right/forward/up). Constexpr data and lookups
// only.
namespace unbound {
inline namespace modelling {

/// \brief A chaingun barrel's drawn radius, the same for s/m/l (a visibility tune).
///   Every chaingun part table and bore floor is built from it.
/// \todo ISSUE 26-09-07-09 Chaingun barrels one flat colour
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

/// \brief The helpers behind the weapon geometry lookups, not for callers.
/// \detail `unbound::detail` rather than a nested modelling detail: a second detail namespace
///   inside the inline namespace would make `detail::` ambiguous everywhere.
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
///   - a disc or shuriken launcher (a flat slot): `(r + w, r * k_disc_half_thickness_percent / 100
///     + w)` (integer mm, `/` truncating);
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
        return {.right = bore,
                .forward = 0 * mm,
                .up = (round * k_disc_half_thickness_percent / 100) + k_weapon_bore_wall};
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

}  // namespace detail

inline namespace modelling {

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
///   `weaponBoxHalfExtents(type)` on any axis.
[[nodiscard]] constexpr bool foldedEnvelopesFitTheBox() {
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        FrameOffsetMm const folded = weaponFoldedHalfExtents(type);
        FrameOffsetMm const box = weaponBoxHalfExtents(type);
        if (folded.right > box.right || folded.forward > box.forward || folded.up > box.up) {
            return false;
        }
    }
    return true;
}
static_assert(foldedEnvelopesFitTheBox());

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

/// \brief The large chaingun's cluster ring radius (a barrel's distance from its cluster's spin
///   axis), `chaingunRingRadius(k_chaingun_l)`; the `up` of both of its muzzles (each cluster's top
///   barrel).
inline constexpr MilliMeterI32 k_chaingun_l_ring_radius =
    chaingunRingRadius(weapon::WeaponType::k_chaingun_l);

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
}  // namespace unbound
