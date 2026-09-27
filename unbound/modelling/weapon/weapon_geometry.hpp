#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"

// The geometric facts of every weapon, in integer mm and whole degrees: the box envelope, the
// solids it is built from, the chaingun barrel and crossbow limb counts, the muzzle offset and the
// grapple launcher's envelope. Every offset here is in the weapon frame (the box's own
// right/forward/up). Constexpr data and lookups only.
namespace unbound {
inline namespace modelling {

/// \brief A chaingun barrel's drawn radius, the same for s/m/l. Every chaingun part table and
///   envelope is built from it.
inline constexpr MilliMeterI32 k_chaingun_barrel_draw_radius = 30 * mm;

/// \brief The weapon's box envelope as half extents in the weapon frame (`right` = half width,
///   `up` = half height, `forward` = half length).
/// \detail Zero on every axis for `k_none` and every `k_arm`-category weapon except `k_railgun`
///   (throwables, grapple, protector never occupy a drawn slot box); strictly positive on every
///   axis for every other weapon, including `k_railgun`. Within each s/m/l family (chaingun, disc
///   launcher, shuriken launcher, grenade launcher, impaler) every axis strictly increases with
///   size. The impaler and ex-tip impaler of one size share one envelope. The pistol is longer
///   (`forward`) and narrower (`right`) than the shotgun. A chaingun's `right`/`up` bound its
///   barrel clusters to within 1 mm (ring radius plus `k_chaingun_barrel_draw_radius`, plus the
///   large chaingun's cluster axis offset; the 1 mm is the rounding allowance of `weaponParts`);
///   an impaler's bound a crossbow limb at every roll (see `weaponParts`).
[[nodiscard]] constexpr FrameOffsetMm weaponBoxHalfExtents(weapon::WeaponType type) {
    switch (type) {
        case weapon::WeaponType::k_melee:
        case weapon::WeaponType::k_shock_lance:
            return {.right = 15 * mm, .forward = 350 * mm, .up = 50 * mm};
        case weapon::WeaponType::k_pistol:
            return {.right = 25 * mm, .forward = 160 * mm, .up = 35 * mm};
        case weapon::WeaponType::k_shotgun:
            return {.right = 60 * mm, .forward = 110 * mm, .up = 50 * mm};
        case weapon::WeaponType::k_thumper:
            return {.right = 55 * mm, .forward = 130 * mm, .up = 55 * mm};
        case weapon::WeaponType::k_ball_launcher:
            return {.right = 55 * mm, .forward = 130 * mm, .up = 55 * mm};
        case weapon::WeaponType::k_chaingun_s:
            return {.right = 115 * mm, .forward = 200 * mm, .up = 115 * mm};
        case weapon::WeaponType::k_chaingun_m:
            return {.right = 155 * mm, .forward = 260 * mm, .up = 155 * mm};
        case weapon::WeaponType::k_chaingun_l:
            return {.right = 325 * mm, .forward = 320 * mm, .up = 160 * mm};
        case weapon::WeaponType::k_disc_launcher_s:
            return {.right = 90 * mm, .forward = 200 * mm, .up = 22 * mm};
        case weapon::WeaponType::k_disc_launcher_m:
            return {.right = 105 * mm, .forward = 250 * mm, .up = 27 * mm};
        case weapon::WeaponType::k_disc_launcher_l:
            return {.right = 120 * mm, .forward = 300 * mm, .up = 32 * mm};
        case weapon::WeaponType::k_shuriken_launcher_s:
            return {.right = 85 * mm, .forward = 190 * mm, .up = 20 * mm};
        case weapon::WeaponType::k_shuriken_launcher_m:
            return {.right = 100 * mm, .forward = 240 * mm, .up = 25 * mm};
        case weapon::WeaponType::k_shuriken_launcher_l:
            return {.right = 115 * mm, .forward = 290 * mm, .up = 30 * mm};
        case weapon::WeaponType::k_grenade_launcher_s:
            return {.right = 65 * mm, .forward = 170 * mm, .up = 70 * mm};
        case weapon::WeaponType::k_grenade_launcher_m:
            return {.right = 75 * mm, .forward = 220 * mm, .up = 80 * mm};
        case weapon::WeaponType::k_grenade_launcher_l:
            return {.right = 85 * mm, .forward = 270 * mm, .up = 90 * mm};
        case weapon::WeaponType::k_mortar:
            return {.right = 100 * mm, .forward = 360 * mm, .up = 100 * mm};
        case weapon::WeaponType::k_railgun:
            return {.right = 60 * mm, .forward = 550 * mm, .up = 60 * mm};
        case weapon::WeaponType::k_impaler_s:
        case weapon::WeaponType::k_impaler_ex_s:
            return {.right = 193 * mm, .forward = 220 * mm, .up = 193 * mm};
        case weapon::WeaponType::k_impaler_m:
        case weapon::WeaponType::k_impaler_ex_m:
            return {.right = 234 * mm, .forward = 260 * mm, .up = 234 * mm};
        case weapon::WeaponType::k_impaler_l:
        case weapon::WeaponType::k_impaler_ex_l:
            return {.right = 275 * mm, .forward = 300 * mm, .up = 275 * mm};
        default:
            break;
    }
    return {.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm};
}

}  // namespace modelling

// unbound::detail rather than a nested modelling detail: a second detail namespace inside the
// inline namespace would make detail:: ambiguous everywhere.
namespace detail {

inline constexpr std::array<WeaponPart, 2> k_shotgun_parts{{
    {.shape = WeaponPartShape::k_box,
     .offset = {.right = 32 * mm, .forward = 0 * mm, .up = 0 * mm},
     .half_extents = {.right = 25 * mm, .forward = 110 * mm, .up = 45 * mm}},
    {.shape = WeaponPartShape::k_box,
     .offset = {.right = -32 * mm, .forward = 0 * mm, .up = 0 * mm},
     .half_extents = {.right = 25 * mm, .forward = 110 * mm, .up = 45 * mm}},
}};

inline constexpr std::array<WeaponPart, 1> k_railgun_parts{{
    {.shape = WeaponPartShape::k_cylinder,
     .offset = {.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm},
     .half_extents = {.right = 60 * mm, .forward = 550 * mm, .up = 60 * mm}},
}};

inline constexpr FrameOffsetMm k_chaingun_s_barrel_half_extents{
    .right = k_chaingun_barrel_draw_radius,
    .forward = 120 * mm,
    .up = k_chaingun_barrel_draw_radius};
inline constexpr FrameOffsetMm k_chaingun_m_barrel_half_extents{
    .right = k_chaingun_barrel_draw_radius,
    .forward = 160 * mm,
    .up = k_chaingun_barrel_draw_radius};
inline constexpr FrameOffsetMm k_chaingun_l_barrel_half_extents{
    .right = k_chaingun_barrel_draw_radius,
    .forward = 200 * mm,
    .up = k_chaingun_barrel_draw_radius};

inline constexpr std::array<WeaponPart, 4> k_chaingun_s_parts{{
    {.shape = WeaponPartShape::k_box,
     .offset = {.right = 0 * mm, .forward = -120 * mm, .up = 0 * mm},
     .half_extents = {.right = 97 * mm, .forward = 80 * mm, .up = 97 * mm}},
    {.shape = WeaponPartShape::k_cylinder,
     .offset = {.right = 0 * mm, .forward = 80 * mm, .up = 85 * mm},
     .half_extents = k_chaingun_s_barrel_half_extents,
     .spins = true},
    {.shape = WeaponPartShape::k_cylinder,
     .offset = {.right = -74 * mm, .forward = 80 * mm, .up = -43 * mm},
     .half_extents = k_chaingun_s_barrel_half_extents,
     .spins = true},
    {.shape = WeaponPartShape::k_cylinder,
     .offset = {.right = 74 * mm, .forward = 80 * mm, .up = -43 * mm},
     .half_extents = k_chaingun_s_barrel_half_extents,
     .spins = true},
}};

inline constexpr std::array<WeaponPart, 6> k_chaingun_m_parts{{
    {.shape = WeaponPartShape::k_box,
     .offset = {.right = 0 * mm, .forward = -160 * mm, .up = 0 * mm},
     .half_extents = {.right = 137 * mm, .forward = 100 * mm, .up = 137 * mm}},
    {.shape = WeaponPartShape::k_cylinder,
     .offset = {.right = 0 * mm, .forward = 100 * mm, .up = 125 * mm},
     .half_extents = k_chaingun_m_barrel_half_extents,
     .spins = true},
    {.shape = WeaponPartShape::k_cylinder,
     .offset = {.right = -119 * mm, .forward = 100 * mm, .up = 39 * mm},
     .half_extents = k_chaingun_m_barrel_half_extents,
     .spins = true},
    {.shape = WeaponPartShape::k_cylinder,
     .offset = {.right = -73 * mm, .forward = 100 * mm, .up = -101 * mm},
     .half_extents = k_chaingun_m_barrel_half_extents,
     .spins = true},
    {.shape = WeaponPartShape::k_cylinder,
     .offset = {.right = 73 * mm, .forward = 100 * mm, .up = -101 * mm},
     .half_extents = k_chaingun_m_barrel_half_extents,
     .spins = true},
    {.shape = WeaponPartShape::k_cylinder,
     .offset = {.right = 119 * mm, .forward = 100 * mm, .up = 39 * mm},
     .half_extents = k_chaingun_m_barrel_half_extents,
     .spins = true},
}};

inline constexpr FrameOffsetMm k_chaingun_l_right_axis{
    .right = 190 * mm, .forward = 0 * mm, .up = 0 * mm};
inline constexpr FrameOffsetMm k_chaingun_l_left_axis{
    .right = -190 * mm, .forward = 0 * mm, .up = 0 * mm};

inline constexpr std::array<WeaponPart, 9> k_chaingun_l_parts{{
    {.shape = WeaponPartShape::k_box,
     .offset = {.right = 0 * mm, .forward = -200 * mm, .up = 0 * mm},
     .half_extents = {.right = 190 * mm, .forward = 120 * mm, .up = 140 * mm}},
    {.shape = WeaponPartShape::k_cylinder,
     .offset = {.right = 264 * mm, .forward = 120 * mm, .up = 74 * mm},
     .half_extents = k_chaingun_l_barrel_half_extents,
     .spins = true,
     .spin_axis_offset = k_chaingun_l_right_axis},
    {.shape = WeaponPartShape::k_cylinder,
     .offset = {.right = 116 * mm, .forward = 120 * mm, .up = 74 * mm},
     .half_extents = k_chaingun_l_barrel_half_extents,
     .spins = true,
     .spin_axis_offset = k_chaingun_l_right_axis},
    {.shape = WeaponPartShape::k_cylinder,
     .offset = {.right = 116 * mm, .forward = 120 * mm, .up = -74 * mm},
     .half_extents = k_chaingun_l_barrel_half_extents,
     .spins = true,
     .spin_axis_offset = k_chaingun_l_right_axis},
    {.shape = WeaponPartShape::k_cylinder,
     .offset = {.right = 264 * mm, .forward = 120 * mm, .up = -74 * mm},
     .half_extents = k_chaingun_l_barrel_half_extents,
     .spins = true,
     .spin_axis_offset = k_chaingun_l_right_axis},
    {.shape = WeaponPartShape::k_cylinder,
     .offset = {.right = -116 * mm, .forward = 120 * mm, .up = 74 * mm},
     .half_extents = k_chaingun_l_barrel_half_extents,
     .spins = true,
     .spin_axis_offset = k_chaingun_l_left_axis},
    {.shape = WeaponPartShape::k_cylinder,
     .offset = {.right = -264 * mm, .forward = 120 * mm, .up = 74 * mm},
     .half_extents = k_chaingun_l_barrel_half_extents,
     .spins = true,
     .spin_axis_offset = k_chaingun_l_left_axis},
    {.shape = WeaponPartShape::k_cylinder,
     .offset = {.right = -264 * mm, .forward = 120 * mm, .up = -74 * mm},
     .half_extents = k_chaingun_l_barrel_half_extents,
     .spins = true,
     .spin_axis_offset = k_chaingun_l_left_axis},
    {.shape = WeaponPartShape::k_cylinder,
     .offset = {.right = -116 * mm, .forward = 120 * mm, .up = -74 * mm},
     .half_extents = k_chaingun_l_barrel_half_extents,
     .spins = true,
     .spin_axis_offset = k_chaingun_l_left_axis},
}};

inline constexpr WeaponPart k_impaler_s_limb{
    .shape = WeaponPartShape::k_box,
    .offset = {.right = 0 * mm, .forward = 120 * mm, .up = 60 * mm},
    .half_extents = {.right = 180 * mm, .forward = 25 * mm, .up = 8 * mm},
    .spins = true};
inline constexpr WeaponPart k_impaler_m_limb{
    .shape = WeaponPartShape::k_box,
    .offset = {.right = 0 * mm, .forward = 150 * mm, .up = 70 * mm},
    .half_extents = {.right = 220 * mm, .forward = 25 * mm, .up = 8 * mm},
    .spins = true};
inline constexpr WeaponPart k_impaler_l_limb{
    .shape = WeaponPartShape::k_box,
    .offset = {.right = 0 * mm, .forward = 180 * mm, .up = 80 * mm},
    .half_extents = {.right = 260 * mm, .forward = 25 * mm, .up = 8 * mm},
    .spins = true};

/// \brief `limb` rolled to `roll`, every other field unchanged.
[[nodiscard]] constexpr WeaponPart rolledLimb(WeaponPart limb, DegreeI32 roll) {
    limb.roll = roll;
    return limb;
}

inline constexpr std::array<WeaponPart, 3> k_impaler_s_parts{{
    {.shape = WeaponPartShape::k_box,
     .offset = {.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm},
     .half_extents = {.right = 30 * mm, .forward = 220 * mm, .up = 30 * mm}},
    rolledLimb(k_impaler_s_limb, 0 * deg),
    rolledLimb(k_impaler_s_limb, 180 * deg),
}};

inline constexpr std::array<WeaponPart, 5> k_impaler_m_parts{{
    {.shape = WeaponPartShape::k_box,
     .offset = {.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm},
     .half_extents = {.right = 30 * mm, .forward = 260 * mm, .up = 30 * mm}},
    rolledLimb(k_impaler_m_limb, 0 * deg),
    rolledLimb(k_impaler_m_limb, 90 * deg),
    rolledLimb(k_impaler_m_limb, 180 * deg),
    rolledLimb(k_impaler_m_limb, 270 * deg),
}};

inline constexpr std::array<WeaponPart, 7> k_impaler_l_parts{{
    {.shape = WeaponPartShape::k_box,
     .offset = {.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm},
     .half_extents = {.right = 30 * mm, .forward = 300 * mm, .up = 30 * mm}},
    rolledLimb(k_impaler_l_limb, 0 * deg),
    rolledLimb(k_impaler_l_limb, 60 * deg),
    rolledLimb(k_impaler_l_limb, 120 * deg),
    rolledLimb(k_impaler_l_limb, 180 * deg),
    rolledLimb(k_impaler_l_limb, 240 * deg),
    rolledLimb(k_impaler_l_limb, 300 * deg),
}};

}  // namespace detail

inline namespace modelling {

/// \brief The solids `type` is built from, around the envelope centre in the weapon frame;
///   empty means "one box equal to the envelope".
/// \detail Non-empty for the shotgun (2 boxes), chaingun s/m/l (1 block plus
///   `chaingunBarrelCount` spinning cylinders per cluster, where a cluster is the set of barrels
///   sharing one `spin_axis_offset`: one cluster for s and m, two for l, so 3 / 5 / 8 barrels),
///   railgun (1 cylinder filling the envelope), impaler / ex-tip impaler
///   s/m/l (1 stock + `crossbowLimbCount` spinning limbs, shared by both families of one size).
///   Every part lies inside `weaponBoxHalfExtents(type)`: a part with `spins == false` and
///   `roll == 0 deg` satisfies `|offset| + half_extents <= envelope` per axis; a chaingun barrel
///   satisfies `|spin_axis_offset.right| + ring radius + barrel radius <= envelope.right + 1 mm`
///   and `ring radius + barrel radius <= envelope.up + 1 mm` (ring radius = the barrel's distance
///   from its spin axis; the 1 mm allows for the whole-mm rounding of the trig-derived barrel
///   offsets) with its front end (`offset.forward + half_extents.forward`) at `+envelope.forward`;
///   a crossbow limb (half span `s` = its `half_extents.right`, half thickness `t` = its
///   `half_extents.up`, radius `r` = its `offset.up`) satisfies `sqrt(s^2 + (r + t)^2) <=
///   envelope.right` and `<= envelope.up`. Every size is at most `k_weapon_part_max`.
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

/// \brief Upper bound of `weaponParts(t).size()` over every weapon.
inline constexpr std::size_t k_weapon_part_max = 9;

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

/// \brief Crossbow limbs: impaler / ex-tip impaler s 2, m 4, l 6 (design data); 0 otherwise.
///   Equals `weaponParts(type).size() - 1` for those six weapons.
[[nodiscard]] constexpr U8 crossbowLimbCount(weapon::WeaponType type) {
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

/// \brief Where a round leaves the weapon, relative to the envelope's front-face centre, in the
///   weapon frame.
/// \detail For `k_chaingun_s/m/l`: `right == 0`, `forward == 0`, `up` = the largest `offset.up`
///   among that weapon's `spins` parts (> 0). For s and m, whose single cluster sits on the
///   envelope axis, that is the top of the barrel ring; for l, whose two clusters sit left and
///   right of the axis, it is the height of the topmost barrels, centred between the clusters.
///   All zero for every other weapon.
[[nodiscard]] constexpr FrameOffsetMm weaponMuzzleOffset(weapon::WeaponType type) {
    FrameOffsetMm muzzle{.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm};
    if (chaingunBarrelCount(type) == 0) return muzzle;
    for (WeaponPart const& part : weaponParts(type)) {
        if (part.spins) muzzle.up = std::max(muzzle.up, part.offset.up);
    }
    return muzzle;
}

/// \brief The grapple launcher's own envelope (half extents, weapon frame); it has no slot row.
inline constexpr FrameOffsetMm k_grapple_launcher_half_extents{
    .right = 40 * mm, .forward = 250 * mm, .up = 40 * mm};

}  // namespace modelling
}  // namespace unbound
