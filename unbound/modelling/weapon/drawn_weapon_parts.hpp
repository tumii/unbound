/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <numbers>
#include <optional>
#include <span>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"

// The solids each weapon is drawn from (weaponParts and its tables), the pistol's magazine, the
// shotgun's break and the checks that bind them to the envelope, muzzles and folded extents of
// weapon_geometry.hpp. Presentation reads this header; nothing the simulation builds includes it.
namespace unbound {
inline namespace modelling {

/// \brief The corner radius of a rounded box of `half_extents`: `min(right, up) / 3`, rounded
///   down to a multiple of 5 mm (`forward` unread). So the mortar's (155, _, 155) gives 50, the
///   thumper's (45, _, 45) 15 and the grenade launchers' 50 / 60 / 70 give 15 / 20 / 20. Greater
///   than 0 for every section with `min(right, up) >= 15 mm`; 0 below that. Pure, constexpr.
/// \pre `half_extents.right >= 0` and `half_extents.up >= 0`.
[[nodiscard]] constexpr MilliMeterI32 roundedCornerRadius(FrameOffsetMm const& half_extents) {
    MilliMeterI32 const third = std::min(half_extents.right, half_extents.up) / 3;
    return (third / 5) * 5;
}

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

/// \brief The parts of chaingun `type` (`N` = 1 + barrels): the rear block, a box from
///   `-forward` to the barrels' rear end at `-forward / 5` (half extents `(right, forward * 2 / 5,
///   up)` of the envelope, centred at `-forward * 3 / 5`), then per cluster (s, m: one on the axis;
///   l: the right cluster, then the left, on `k_chaingun_l_right_axis`/`k_chaingun_l_left_axis`)
///   `chaingunBarrelCount(type)` spinning cylinders of radius `k_chaingun_barrel_draw_radius`,
///   half length `forward * 3 / 5`, front ends at `+forward`, on a ring of
///   `chaingunRingRadius(type)` about the cluster axis: barrel `k` at angle `2 pi k / n` from `+up`
///   toward `-right` (the first at the top), offsets rounded to whole mm.
/// \todo ISSUE 26-09-28-17 Chaingun L placement and round colour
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

}  // namespace modelling

namespace detail {

/// \brief True when every crossbow (`crossbowLimbCount(type) > 0`) holds its spine at offset 0
///   plus two half-limbs per `crossbowLimbCount` bar: `weaponParts(type)[0].offset == 0` and
///   `weaponParts(type).size() == 1 + 2 * crossbowLimbCount(type)`.
[[nodiscard]] constexpr bool crossbowsHoldTheirSpineAndLimbs() {
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        if (crossbowLimbCount(type) == 0) continue;
        std::span<WeaponPart const> const parts = weaponParts(type);
        if (parts[0].offset != FrameOffsetMm{.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm}) {
            return false;
        }
        if (parts.size() != 1u + (2u * crossbowLimbCount(type))) return false;
    }
    return true;
}
static_assert(crossbowsHoldTheirSpineAndLimbs());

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

/// \brief The largest `offset.up` among the `spins` parts of `parts` (0 when there is none): the
///   height of a single-cluster chaingun's top barrel.
[[nodiscard]] constexpr MilliMeterI32 topSpinningPartUp(std::span<WeaponPart const> parts) {
    MilliMeterI32 top = 0 * mm;
    for (WeaponPart const& part : parts) {
        if (part.spins) top = std::max(top, part.offset.up);
    }
    return top;
}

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
