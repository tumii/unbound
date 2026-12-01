/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/body.hpp"

// The Deep armour each suit's body meshes carry, as integer data: chevron scale mail, the
// breastplate and its chevrons, the shoulders' and the shins' chevrons, the shell plates, the
// helmet's plates and its optics, and how far the armour reaches outside each part (`armorReach`).
// Data leaf; the generators that read it are render/suit_mesh.hpp.
namespace unbound {
inline namespace modelling {

/// \brief The armour a suit's body meshes carry. Counts of 0 and `false` mean "none".
///   `scale_mail`: the suit's undersuit wears the scale-mail pattern (render/mail_pattern.hpp) on
///   every part `scaleMailCovers` names. Spans are the percentage of a torso part's half width at
///   which a chevron's wing ends. `chevron_overlap_percent`: how far a torso or shoulder chevron
///   laps over the next, as a percentage of its pitch. `eyes_per_side`: helmet optics on each side
///   (`buildEyeOrbs`); the suit has twice as many. `shin_shell`: the double-layer shell plate on
///   the shin's front; `boot_shell`: the shell plate on the boot's instep and toe; `chest_shell`:
///   the double-layer shell plate over the chest cascade. `upper_arm_chevrons`: down-pointing
///   chevrons on the outer upper arm; `shoulder_shell`: the double-layer shell plate over the
///   shoulder cap.
///   `pelvis_chevrons`: the front cascade's continuation on the pelvis, to the crotch;
///   `hip_tasset_chevrons`: the chevron stack on each hip's outer side; `thigh_chevrons`: the
///   chevron stack on each thigh's front-outer side; `hip_tasset_rear_percent`: how far the tasset
///   reaches behind the hip's centre line.
struct ArmorLayout {
    MilliMeterI32 plate_thickness;
    bool scale_mail;
    U8 chest_chevrons;
    U8 abdomen_chevrons;
    U8 chevron_overlap_percent;
    U8 neck_chevron_span_percent;
    U8 chest_chevron_span_percent;
    U8 abdomen_top_span_percent;
    U8 abdomen_bottom_span_percent;
    U8 shoulder_chevrons;
    U8 upper_arm_chevrons;
    U8 shin_chevrons;
    U8 pelvis_chevrons;
    U8 hip_tasset_chevrons;
    /// The hip tasset's half depth behind the pelvis' centre line, as a percentage of the pelvis'
    /// half depth at the row's height (its front half is 70 %). Read only with
    /// `hip_tasset_chevrons > 0`.
    U8 hip_tasset_rear_percent;
    U8 thigh_chevrons;
    U8 eyes_per_side;
    bool shin_shell;
    bool boot_shell;
    bool chest_shell;
    bool shoulder_shell;
    constexpr bool operator==(ArmorLayout const&) const = default;
};

/// \brief The visible gap (mm) between a shell plate and the armour under it (engineering).
inline constexpr MilliMeterI32 k_shell_gap = 4 * mm;
/// \brief The gap (mm) between a shell plate's two layers (engineering).
inline constexpr MilliMeterI32 k_shell_layer_gap = 3 * mm;

/// \brief The gap (mm) between the undersuit and a torso plate's inner face (engineering).
inline constexpr MilliMeterI32 k_plate_seat_gap = 1 * mm;
/// \brief The thickness (mm) of each layer of the chest shell plate: as thick as the heavy's
///   full-inflation room allows (static_asserted in suit_geometry.hpp).
inline constexpr MilliMeterI32 k_chest_shell_layer = 6 * mm;

/// \brief The layouts of the light, medium and heavy suit, indexed by `SuitType`.
inline constexpr std::array<ArmorLayout, static_cast<std::size_t>(suit::SuitType::k_count)>
    k_armor_layouts{{
        ArmorLayout{.plate_thickness = 6 * mm,
                    .scale_mail = false,
                    .chest_chevrons = 0,
                    .abdomen_chevrons = 0,
                    .chevron_overlap_percent = 30,
                    .neck_chevron_span_percent = 70,
                    .chest_chevron_span_percent = 90,
                    .abdomen_top_span_percent = 70,
                    .abdomen_bottom_span_percent = 50,
                    .shoulder_chevrons = 2,
                    .upper_arm_chevrons = 0,
                    .shin_chevrons = 3,
                    .pelvis_chevrons = 0,
                    .hip_tasset_chevrons = 0,
                    .hip_tasset_rear_percent = 70,
                    .thigh_chevrons = 0,
                    .eyes_per_side = 3,
                    .shin_shell = false,
                    .boot_shell = false,
                    .chest_shell = false,
                    .shoulder_shell = false},
        ArmorLayout{.plate_thickness = 9 * mm,
                    .scale_mail = true,
                    .chest_chevrons = 5,
                    .abdomen_chevrons = 4,
                    .chevron_overlap_percent = 30,
                    .neck_chevron_span_percent = 70,
                    .chest_chevron_span_percent = 90,
                    .abdomen_top_span_percent = 70,
                    .abdomen_bottom_span_percent = 50,
                    .shoulder_chevrons = 4,
                    .upper_arm_chevrons = 2,
                    .shin_chevrons = 4,
                    .pelvis_chevrons = 2,
                    .hip_tasset_chevrons = 2,
                    .hip_tasset_rear_percent = 50,
                    .thigh_chevrons = 3,
                    .eyes_per_side = 4,
                    .shin_shell = false,
                    .boot_shell = false,
                    .chest_shell = false,
                    .shoulder_shell = false},
        ArmorLayout{.plate_thickness = 10 * mm,
                    .scale_mail = true,
                    .chest_chevrons = 5,
                    .abdomen_chevrons = 4,
                    .chevron_overlap_percent = 30,
                    .neck_chevron_span_percent = 70,
                    .chest_chevron_span_percent = 90,
                    .abdomen_top_span_percent = 70,
                    .abdomen_bottom_span_percent = 50,
                    .shoulder_chevrons = 4,
                    .upper_arm_chevrons = 2,
                    .shin_chevrons = 4,
                    .pelvis_chevrons = 2,
                    .hip_tasset_chevrons = 2,
                    .hip_tasset_rear_percent = 70,
                    .thigh_chevrons = 3,
                    .eyes_per_side = 5,
                    .shin_shell = true,
                    .boot_shell = true,
                    .chest_shell = true,
                    .shoulder_shell = true},
    }};

/// \brief The Deep armour layout of `suit`: `k_armor_layouts[suit]`.
/// \pre `suit` valid.
/// \detail Static_asserted for every suit: `plate_thickness > 0`;
///   `chevron_overlap_percent <= 50` (a lower-outside lap needs it, see `armorReach`); every span
///   in (0, 100); `neck <= chest` span; `abdomen_bottom <= abdomen_top <= chest` span;
///   `abdomen_chevrons > 0` only with `chest_chevrons > 0`; `shoulder_chevrons >= 1`;
///   `upper_arm_chevrons <= 4`; `shin_chevrons >= 1`; `pelvis_chevrons`, `hip_tasset_chevrons` and
///   `thigh_chevrons` each `<= 4`; `hip_tasset_rear_percent <= 100`, and `> 0` when
///   `hip_tasset_chevrons > 0`; `pelvis_chevrons > 0` only with `abdomen_chevrons > 0` (it
///   continues that cascade); `eyes_per_side` in [3, 5]. Across
///   suits: the light has no `scale_mail`, no chest or abdomen chevrons and fewer shoulder chevrons
///   than the medium; the medium has `scale_mail`, more shin chevrons and more eyes per side than
///   the light; every heavier suit's layout extends every lighter one's
///   (`detail::armorLayoutExtends`).
[[nodiscard]] constexpr ArmorLayout armorLayout(suit::SuitType suit) {
    return k_armor_layouts[static_cast<std::size_t>(suit)];
}

/// \brief Whether a part of `kind` wears scale mail on a suit whose layout has `scale_mail`: true
///   for `k_neck`, `k_yoke`, `k_chest`, `k_abdomen`, `k_pelvis`, `k_upper_arm`, `k_forearm`,
///   `k_thigh`, `k_shin`; false for every other kind (head, jaw, backpack, joints, hands, feet).
[[nodiscard]] constexpr bool scaleMailCovers(BodyPartKind kind) {
    switch (kind) {
        case BodyPartKind::k_neck:
        case BodyPartKind::k_yoke:
        case BodyPartKind::k_chest:
        case BodyPartKind::k_abdomen:
        case BodyPartKind::k_pelvis:
        case BodyPartKind::k_upper_arm:
        case BodyPartKind::k_forearm:
        case BodyPartKind::k_thigh:
        case BodyPartKind::k_shin:
            return true;
        case BodyPartKind::k_head:
        case BodyPartKind::k_jaw:
        case BodyPartKind::k_backpack:
        case BodyPartKind::k_shoulder_joint:
        case BodyPartKind::k_elbow_joint:
        case BodyPartKind::k_hand:
        case BodyPartKind::k_hip_joint:
        case BodyPartKind::k_knee_joint:
        case BodyPartKind::k_ankle_joint:
        case BodyPartKind::k_foot:
            return false;
    }
    return false;
}

/// \brief How far (mm) the armour plates of a part of `kind` may reach outside the part's primitive
///   solid on a suit with `layout` (`t = plate_thickness`, `g_s = k_plate_seat_gap`): for `k_chest`
///   `g_s + t` (the breastplate), plus `3 t` when `chest_chevrons > 0` (the cascade lies `t` out on
///   the breastplate and lifts `2 t`), plus `k_shell_gap + k_shell_layer_gap + 2
///   k_chest_shell_layer` when `chest_shell`; for `k_abdomen` `g_s + 3 t` when `abdomen_chevrons >
///   0`, else 0; for `k_yoke` `g_s + 2 t` (the shoulder straps, whose front ends lie on the
///   breastplate, measured against the union of the core chest, yoke and pack parts); for
///   `k_shoulder_joint` `g_s + 3 t` when `shoulder_chevrons > 0` (the pauldron), plus `k_shell_gap
///   + k_shell_layer_gap + 2 t` when `shoulder_shell`, else 0; for `k_upper_arm` `g_s + 3 t` when
///   `upper_arm_chevrons > 0`, else 0; for `k_forearm` `t` (the hull); for `k_shin` `4 t`, plus `2
///   t + k_shell_gap + k_shell_layer_gap` when `shin_shell`; for `k_pelvis` `g_s + 3 t` when
///   `pelvis_chevrons > 0` or `hip_tasset_chevrons > 0` (the cascade and the tassets, measured
///   against the union of the core pelvis and each side's hip ball and core thigh; the cascade
///   is cast onto it and stays within this reach, the tassets rest on it as rigid plates and may
///   lie up to `k_tasset_overhang_mm` (src/unbound/render/suit_mesh.hpp) past it), else 0; for
///   `k_thigh` `g_s + 3 t` when `thigh_chevrons > 0`, else 0; 0 for every other kind.
/// \detail A lapped layer of thickness `t` tilts each piece by a lift of `2 t` (its upper edge
///   further out than its lower), so the lower piece's inner face clears the upper piece's outer
///   face wherever they lap by at most half a piece; with the seat over a curved surface (at most
///   `t`) a layer reaches at most `4 t`. Plates cast onto the core surface sit `g_s` off it, so a
///   lapped cast layer reaches `g_s + 3 t`. The forearm hull is one unlapped plate. A shell plate
///   stands `k_shell_gap` off the chevrons' reach and is two layers `k_shell_layer_gap` apart.
///   Pure integer arithmetic.
[[nodiscard]] constexpr MilliMeterI32 armorReach(ArmorLayout const& layout, BodyPartKind kind) {
    MilliMeterI32 const t = layout.plate_thickness;
    MilliMeterI32 const lapped_plate = 4 * t;
    MilliMeterI32 const seated_plate = k_plate_seat_gap + t;
    MilliMeterI32 const cast_chevrons = k_plate_seat_gap + (3 * t);
    switch (kind) {
        case BodyPartKind::k_shin:
            return lapped_plate +
                   (layout.shin_shell ? (2 * t) + k_shell_gap + k_shell_layer_gap : 0 * mm);
        case BodyPartKind::k_chest:
            return seated_plate + (layout.chest_chevrons > 0 ? 3 * t : 0 * mm) +
                   (layout.chest_shell ? k_shell_gap + k_shell_layer_gap + (2 * k_chest_shell_layer)
                                       : 0 * mm);
        case BodyPartKind::k_abdomen:
            return layout.abdomen_chevrons > 0 ? cast_chevrons : 0 * mm;
        case BodyPartKind::k_yoke:
            return seated_plate + t;
        case BodyPartKind::k_shoulder_joint:
            return layout.shoulder_chevrons > 0
                       ? cast_chevrons + (layout.shoulder_shell
                                              ? k_shell_gap + k_shell_layer_gap + (2 * t)
                                              : 0 * mm)
                       : 0 * mm;
        case BodyPartKind::k_upper_arm:
            return layout.upper_arm_chevrons > 0 ? cast_chevrons : 0 * mm;
        case BodyPartKind::k_forearm:
            return t;
        case BodyPartKind::k_pelvis:
            return layout.pelvis_chevrons > 0 || layout.hip_tasset_chevrons > 0 ? cast_chevrons
                                                                                : 0 * mm;
        case BodyPartKind::k_thigh:
            return layout.thigh_chevrons > 0 ? cast_chevrons : 0 * mm;
        case BodyPartKind::k_head:
        case BodyPartKind::k_jaw:
        case BodyPartKind::k_neck:
        case BodyPartKind::k_backpack:
        case BodyPartKind::k_elbow_joint:
        case BodyPartKind::k_hand:
        case BodyPartKind::k_hip_joint:
        case BodyPartKind::k_knee_joint:
        case BodyPartKind::k_ankle_joint:
        case BodyPartKind::k_foot:
            return 0 * mm;
    }
    return 0 * mm;
}

}  // namespace modelling

namespace detail {

/// \brief Whether `percent` is a span strictly between 0 and 100.
[[nodiscard]] constexpr bool spanValid(U8 percent) { return percent > 0 && percent < 100; }

/// \brief Whether `layout` keeps the per-suit clauses of `armorLayout`'s `\detail`.
[[nodiscard]] constexpr bool armorLayoutValid(ArmorLayout const& layout) {
    return layout.plate_thickness > 0 * mm && layout.chevron_overlap_percent <= 50 &&
           spanValid(layout.neck_chevron_span_percent) &&
           spanValid(layout.chest_chevron_span_percent) &&
           spanValid(layout.abdomen_top_span_percent) &&
           spanValid(layout.abdomen_bottom_span_percent) &&
           layout.neck_chevron_span_percent <= layout.chest_chevron_span_percent &&
           layout.abdomen_bottom_span_percent <= layout.abdomen_top_span_percent &&
           layout.abdomen_top_span_percent <= layout.chest_chevron_span_percent &&
           (layout.abdomen_chevrons == 0 || layout.chest_chevrons > 0) &&
           layout.shoulder_chevrons >= 1 && layout.upper_arm_chevrons <= 4 &&
           layout.shin_chevrons >= 1 && layout.pelvis_chevrons <= 4 &&
           layout.hip_tasset_chevrons <= 4 && layout.thigh_chevrons <= 4 &&
           layout.hip_tasset_rear_percent <= 100 &&
           (layout.hip_tasset_chevrons == 0 || layout.hip_tasset_rear_percent > 0) &&
           (layout.pelvis_chevrons == 0 || layout.abdomen_chevrons > 0) &&
           layout.eyes_per_side >= 3 && layout.eyes_per_side <= 5;
}

/// \brief Whether `heavier` extends `lighter`: `heavier` is at least as thick
///   (`plate_thickness`), has scale mail when `lighter` has, and at least as many chest, abdomen,
///   shoulder, upper-arm, shin, pelvis, hip-tasset and thigh chevrons and eyes per side, and has
///   every shell plate (`shin_shell`, `boot_shell`, `chest_shell`, `shoulder_shell`)
///   `lighter` has. Spans and overlaps are not compared. Pure.
[[nodiscard]] constexpr bool armorLayoutExtends(ArmorLayout const& lighter,
                                                ArmorLayout const& heavier) {
    return heavier.plate_thickness >= lighter.plate_thickness &&
           (!lighter.scale_mail || heavier.scale_mail) &&
           heavier.chest_chevrons >= lighter.chest_chevrons &&
           heavier.abdomen_chevrons >= lighter.abdomen_chevrons &&
           heavier.shoulder_chevrons >= lighter.shoulder_chevrons &&
           heavier.upper_arm_chevrons >= lighter.upper_arm_chevrons &&
           heavier.shin_chevrons >= lighter.shin_chevrons &&
           heavier.pelvis_chevrons >= lighter.pelvis_chevrons &&
           heavier.hip_tasset_chevrons >= lighter.hip_tasset_chevrons &&
           heavier.thigh_chevrons >= lighter.thigh_chevrons &&
           heavier.eyes_per_side >= lighter.eyes_per_side &&
           (!lighter.shin_shell || heavier.shin_shell) &&
           (!lighter.boot_shell || heavier.boot_shell) &&
           (!lighter.chest_shell || heavier.chest_shell) &&
           (!lighter.shoulder_shell || heavier.shoulder_shell);
}

}  // namespace detail

inline namespace modelling {

static_assert(detail::armorLayoutValid(armorLayout(suit::SuitType::k_light)));
static_assert(detail::armorLayoutValid(armorLayout(suit::SuitType::k_medium)));
static_assert(detail::armorLayoutValid(armorLayout(suit::SuitType::k_heavy)));
static_assert(!armorLayout(suit::SuitType::k_light).scale_mail &&
              armorLayout(suit::SuitType::k_light).chest_chevrons == 0 &&
              armorLayout(suit::SuitType::k_light).abdomen_chevrons == 0 &&
              armorLayout(suit::SuitType::k_light).shoulder_chevrons <
                  armorLayout(suit::SuitType::k_medium).shoulder_chevrons);
static_assert(armorLayout(suit::SuitType::k_medium).scale_mail &&
              armorLayout(suit::SuitType::k_medium).shin_chevrons >
                  armorLayout(suit::SuitType::k_light).shin_chevrons &&
              armorLayout(suit::SuitType::k_medium).eyes_per_side >
                  armorLayout(suit::SuitType::k_light).eyes_per_side);
static_assert(detail::armorLayoutExtends(armorLayout(suit::SuitType::k_light),
                                         armorLayout(suit::SuitType::k_medium)));
static_assert(detail::armorLayoutExtends(armorLayout(suit::SuitType::k_medium),
                                         armorLayout(suit::SuitType::k_heavy)));

}  // namespace modelling
}  // namespace unbound
