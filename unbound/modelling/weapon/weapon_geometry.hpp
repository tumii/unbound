#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <span>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"

// The geometric facts of every weapon, in integer mm and whole degrees: the box envelope, the
// solids it is built from, the chaingun barrel and crossbow limb counts, the muzzles and the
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

/// \brief The two half-limbs of the bar `(0, forward, up)` with half span `2 * half_span`: one
///   part per side of the hinge, each `(half_span, 25, 8)` half extents, spinning and folding.
[[nodiscard]] constexpr std::array<WeaponPart, 2> halfLimbs(MilliMeterI32 half_span,
                                                            MilliMeterI32 forward,
                                                            MilliMeterI32 up) {
    WeaponPart const plus{.shape = WeaponPartShape::k_box,
                          .offset = {.right = half_span, .forward = forward, .up = up},
                          .half_extents = {.right = half_span, .forward = 25 * mm, .up = 8 * mm},
                          .spins = true,
                          .folds = true};
    WeaponPart minus = plus;
    minus.offset = mirroredAcrossRight(plus.offset);
    return {plus, minus};
}

inline constexpr std::array<WeaponPart, 2> k_impaler_s_limb = halfLimbs(90 * mm, 120 * mm, 60 * mm);
inline constexpr std::array<WeaponPart, 2> k_impaler_m_limb =
    halfLimbs(110 * mm, 150 * mm, 70 * mm);
inline constexpr std::array<WeaponPart, 2> k_impaler_l_limb =
    halfLimbs(130 * mm, 180 * mm, 80 * mm);

inline constexpr WeaponPart k_impaler_s_spine{
    .shape = WeaponPartShape::k_box,
    .offset = {.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm},
    .half_extents = {.right = 30 * mm, .forward = 220 * mm, .up = 30 * mm}};
inline constexpr WeaponPart k_impaler_m_spine{
    .shape = WeaponPartShape::k_box,
    .offset = {.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm},
    .half_extents = {.right = 30 * mm, .forward = 260 * mm, .up = 30 * mm}};
inline constexpr WeaponPart k_impaler_l_spine{
    .shape = WeaponPartShape::k_box,
    .offset = {.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm},
    .half_extents = {.right = 30 * mm, .forward = 300 * mm, .up = 30 * mm}};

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
/// \detail Non-empty for the shotgun (2 boxes), chaingun s/m/l (1 block plus
///   `chaingunBarrelCount` spinning cylinders per cluster, where a cluster is the set of barrels
///   sharing one `spin_axis_offset`: one cluster for s and m, two for l, so 3 / 5 / 8 barrels),
///   railgun (1 cylinder filling the envelope), impaler / ex-tip impaler
///   s/m/l (1 spine box at offset 0, then `2 * crossbowLimbCount` spinning half-limbs with `folds
///   == true`, consecutive pairs mirrored in `offset.right` and sharing one `roll`; shared by both
///   families of one size). Every other part of every weapon has `folds == false`.
///   Every part lies inside `weaponBoxHalfExtents(type)`: a part with `spins == false` and
///   `roll == 0 deg` satisfies `|offset| + half_extents <= envelope` per axis; a chaingun barrel
///   satisfies `|spin_axis_offset.right| + ring radius + barrel radius <= envelope.right + 1 mm`
///   and `ring radius + barrel radius <= envelope.up + 1 mm` (ring radius = the barrel's distance
///   from its spin axis; the 1 mm allows for the whole-mm rounding of the trig-derived barrel
///   offsets) with its front end (`offset.forward + half_extents.forward`) at `+envelope.forward`;
///   a crossbow half-limb (outer end `e = |offset.right| + half_extents.right`, half thickness `t`
///   = its `half_extents.up`, radius `r` = its `offset.up`) satisfies `sqrt(e^2 + (r + t)^2) <=
///   envelope.right` and `<= envelope.up`, and folded back from its hinge (forward `[f - 2s, f]`
///   with `f = offset.forward`, `s = half_extents.right`) it stays within the spine's length:
///   `f - 2s >= -spine.forward` and `f <= spine.forward` (both static_asserted). Every
///   size is at most `k_weapon_part_max`.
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
inline constexpr std::size_t k_weapon_part_max = 13;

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
///   Counts whole bars: equals `(weaponParts(type).size() - 1) / 2` for those six weapons.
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

/// \brief The strapped (idle) length of every melee weapon.
inline constexpr MilliMeterI32 k_melee_folded_length = 200 * mm;

/// \brief The envelope of `type` drawn folded (at rest), as half extents in the weapon frame.
/// \detail Impaler / ex-tip impaler: `(R, spine.forward, R)` with `spine` the half extents of the
///   first `weaponParts` entry and `R` the smallest integer mm `>= max(spine.right, spine.up)`
///   whose square is `>= (r + t)^2 + w^2` for every folding part (`r = |offset.up|`, `t =
///   half_extents.up`, `w = half_extents.forward`). So every part of the impaler, the spine
///   included and every half-limb fully folded (`weaponPartPoses` at `fold = 1`) at every roll,
///   lies inside this envelope. `k_melee` and `k_shock_lance`: `(15, k_melee_folded_length / 2,
///   50)`. Every other type: `weaponBoxHalfExtents(type)`. Never larger than
///   `weaponBoxHalfExtents(type)` on any axis.
[[nodiscard]] constexpr FrameOffsetMm weaponFoldedHalfExtents(weapon::WeaponType type) {
    switch (type) {
        case weapon::WeaponType::k_melee:
        case weapon::WeaponType::k_shock_lance:
            return {.right = 15 * mm, .forward = k_melee_folded_length / 2, .up = 50 * mm};
        case weapon::WeaponType::k_impaler_s:
        case weapon::WeaponType::k_impaler_ex_s:
        case weapon::WeaponType::k_impaler_m:
        case weapon::WeaponType::k_impaler_ex_m:
        case weapon::WeaponType::k_impaler_l:
        case weapon::WeaponType::k_impaler_ex_l: {
            std::span<WeaponPart const> const parts = weaponParts(type);
            MilliMeterI32 const radius = detail::foldedRadius(parts, parts[0]);
            return {.right = radius, .forward = parts[0].half_extents.forward, .up = radius};
        }
        default:
            return weaponBoxHalfExtents(type);
    }
}

/// \brief The box the hands hold on `type`, as half extents centred on the envelope and sharing
///   its axes: the impaler / ex-tip impaler spine (the first `weaponParts` entry, offset 0);
///   `weaponBoxHalfExtents(type)` for every other type.
[[nodiscard]] constexpr FrameOffsetMm weaponGripHalfExtents(weapon::WeaponType type) {
    if (crossbowLimbCount(type) > 0) return weaponParts(type)[0].half_extents;
    return weaponBoxHalfExtents(type);
}

/// \brief The trigger box every gun carries under its grip: half extents (right 15, forward 25,
///   up 40), small enough that the smallest suit's hand sphere contains it (its half diagonal,
///   `sqrt(15^2 + 25^2 + 40^2)` = 49.5 mm, is below every suit's hand radius; static_asserted in
///   suit_geometry.hpp).
inline constexpr FrameOffsetMm k_weapon_trigger_half_extents{
    .right = 15 * mm, .forward = 25 * mm, .up = 40 * mm};

/// \brief The trigger box of `type` as a `k_box` part in the weapon frame: `half_extents =
///   k_weapon_trigger_half_extents`, `offset = (0, -g.forward * 2 / 3, -(g.up +
///   k_weapon_trigger_half_extents.up))` with `g = weaponGripHalfExtents(type)` (integer mm, `/`
///   truncating toward zero). So its top face touches the grip box's bottom face, centred under
///   the grip box's rear third, and it lies outside `weaponBoxHalfExtents(type)` (below it; for an
///   impaler, whose envelope is taller than its spine, below the spine). Engaged for every weapon
///   of category side arm, small, medium, large (`weapon::describe(type).category`) and for
///   `k_railgun`; `nullopt` for every other type (`k_none`, melee, shock lance, every other arm
///   item). `spins`, `folds` false and `roll` 0: it never spins or folds. Not part of
///   `weaponParts`.
[[nodiscard]] constexpr std::optional<WeaponPart> weaponTriggerBox(weapon::WeaponType type) {
    switch (weapon::describe(type).category) {
        case weapon::WeaponCategoryType::k_side_arm:
        case weapon::WeaponCategoryType::k_small:
        case weapon::WeaponCategoryType::k_medium:
        case weapon::WeaponCategoryType::k_large:
            break;
        default:
            if (type != weapon::WeaponType::k_railgun) return std::nullopt;
            break;
    }
    FrameOffsetMm const grip = weaponGripHalfExtents(type);
    return WeaponPart{.shape = WeaponPartShape::k_box,
                      .offset = {.right = 0 * mm,
                                 .forward = -(grip.forward * 2 / 3),
                                 .up = -(grip.up + k_weapon_trigger_half_extents.up)},
                      .half_extents = k_weapon_trigger_half_extents};
}

}  // namespace modelling

namespace detail {

/// \brief True for every type when `weaponFoldedHalfExtents(type)` is no larger than
///   `weaponBoxHalfExtents(type)` on any axis, and every impaler holds its spine at offset 0 plus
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

}  // namespace detail

inline namespace modelling {

/// \brief Upper bound of `weaponMuzzles(t).size()` over every weapon.
inline constexpr std::size_t k_weapon_muzzle_max = 2;

}  // namespace modelling

namespace detail {

/// \brief How far every muzzle of `type` sits behind the envelope's front face, in whole 10 mm
///   steps: the smallest such value that keeps the held weapon out of its own body at level and
///   upward aims on every suit and carrier allowed to hold it (the clearance contract of
///   `firingWeaponPose`, //src/unbound/physics:weapon_pose); 0 for every weapon that already
///   clears and for `k_none` and the zero-envelope arm items.
[[nodiscard]] constexpr MilliMeterI32 weaponMuzzleInset(weapon::WeaponType type) {
    switch (type) {
        case weapon::WeaponType::k_chaingun_s:
            return 70 * mm;
        case weapon::WeaponType::k_chaingun_m:
            return 200 * mm;
        case weapon::WeaponType::k_chaingun_l:
            return 250 * mm;
        case weapon::WeaponType::k_disc_launcher_s:
            return 80 * mm;
        case weapon::WeaponType::k_disc_launcher_m:
            return 180 * mm;
        case weapon::WeaponType::k_shuriken_launcher_s:
            return 60 * mm;
        case weapon::WeaponType::k_shuriken_launcher_m:
            return 160 * mm;
        case weapon::WeaponType::k_impaler_s:
        case weapon::WeaponType::k_impaler_ex_s:
            return 20 * mm;
        case weapon::WeaponType::k_impaler_m:
        case weapon::WeaponType::k_impaler_ex_m:
            return 100 * mm;
        case weapon::WeaponType::k_grenade_launcher_s:
            return 20 * mm;
        case weapon::WeaponType::k_grenade_launcher_m:
            return 110 * mm;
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
///   axis), rounded to whole mm; the `up` of both of its muzzles.
inline constexpr MilliMeterI32 k_chaingun_l_ring_radius = 105 * mm;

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
            return {.muzzles = {{{.right = 0 * mm,
                                  .forward = forward,
                                  .up = topSpinningPartUp(k_chaingun_s_parts)}}},
                    .count = 1};
        case weapon::WeaponType::k_chaingun_m:
            return {.muzzles = {{{.right = 0 * mm,
                                  .forward = forward,
                                  .up = topSpinningPartUp(k_chaingun_m_parts)}}},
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
            WeaponPart const& first = k_shotgun_parts[0];
            WeaponPart const& second = k_shotgun_parts[1];
            bool const first_is_left = first.offset.right < second.offset.right;
            WeaponPart const& left = first_is_left ? first : second;
            WeaponPart const& right = first_is_left ? second : first;
            return {
                .muzzles =
                    {{{.right = left.offset.right, .forward = forward, .up = left.offset.up},
                      {.right = right.offset.right, .forward = forward, .up = right.offset.up}}},
                .count = 2};
        }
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
///   - `k_chaingun_s`/`k_chaingun_m`: `right == 0`, `up` = the largest `offset.up` among the
///     weapon's `spins` parts (the ring's top barrel).
///   - `k_chaingun_l`: `right` = its cluster's `spin_axis_offset.right` (entry 0 negative, entry 1
///     positive, mirrored: equal `forward` and `up`, opposite `right`); `up` = that cluster's ring
///     radius (distance of a barrel's `offset` from its `spin_axis_offset`) rounded to whole mm,
///     i.e. `(up - 1)² < ring² <= (up + 1)²` in integer mm for every barrel.
///   - `k_shotgun`: `right`/`up` = the `offset.right`/`offset.up` of the two `weaponParts` boxes,
///     ordered by increasing `right`.
///   - every other weapon: `right == up == 0`.
///   `forward` is the same for all muzzles of one weapon, `<= 0` (the muzzle sits inside the
///   model), and strictly inside the model: for a chaingun `-forward < 2 * ` its barrels'
///   `half_extents.forward`; otherwise `-forward < 2 * weaponBoxHalfExtents(type).forward`.
///   `forward == 0` for `k_none` and the zero-envelope arm items. Every size is at most
///   `k_weapon_muzzle_max`.
[[nodiscard]] constexpr std::span<FrameOffsetMm const> weaponMuzzles(weapon::WeaponType type) {
    detail::WeaponMuzzleSet const& set =
        detail::k_weapon_muzzle_sets[static_cast<std::size_t>(type)];
    return std::span<FrameOffsetMm const>{set.muzzles.data(), set.count};
}

/// \brief The point of `type` placed on its suit firing position: the componentwise mean of
///   `weaponMuzzles(type)` (exact in integer mm), the muzzle itself for a single-muzzle weapon.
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

/// \brief The grapple launcher's own envelope (half extents, weapon frame); it has no slot row.
inline constexpr FrameOffsetMm k_grapple_launcher_half_extents{
    .right = 40 * mm, .forward = 250 * mm, .up = 40 * mm};

}  // namespace modelling
}  // namespace unbound
