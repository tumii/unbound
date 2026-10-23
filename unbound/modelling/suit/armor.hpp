#pragma once

#include <array>
#include <cstddef>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/body.hpp"

// The Deep armour each suit's body meshes carry, as integer data: chevron scale mail, the
// straps' breast band,
// chevrons on the torso, the shoulders and the shins, the helmet's plates and its optics, and how
// far the armour reaches outside each part (`armorReach`). Data leaf; the generators that read it
// are render/suit_mesh.hpp.
namespace unbound {
inline namespace modelling {

/// \brief The armour a suit's body meshes carry. Counts of 0 and `false` mean "none".
///   `scale_mail`: the suit's undersuit wears the scale-mail pattern (render/mail_pattern.hpp) on
///   every part `scaleMailCovers` names; `scale_thickness`: how far (`4 * scale_thickness`) the
///   plates of a mailed suit sit off the undersuit; `scale_width` x `scale_length` lapping by
///   `scale_overlap_percent`: the chevrons of the strap runs and the breast band.
///   `strap_band_rows`: rows of the breast band the straps run into (0: no band). Spans are the
///   percentage of a torso part's half width at which a chevron's wing ends.
///   `chevron_overlap_percent`: how far a torso or shoulder chevron laps over the next, as a
///   percentage of its pitch. `eyes_per_side`: helmet optics on each side (`buildEyeOrbs`); the
///   suit has twice as many. `shin_shell`: the double-layer shell plate on the shin's front;
///   `boot_shell`: the shell plate on the boot's instep and toe; `chest_shell`: the double-layer
///   shell plate over the chest cascade.
struct ArmorLayout {
    MilliMeterI32 plate_thickness;
    MilliMeterI32 scale_thickness;
    MilliMeterI32 scale_width;
    MilliMeterI32 scale_length;
    U8 scale_overlap_percent;
    bool scale_mail;
    U8 strap_band_rows;
    U8 chest_chevrons;
    U8 abdomen_chevrons;
    U8 chevron_overlap_percent;
    U8 neck_chevron_span_percent;
    U8 chest_chevron_span_percent;
    U8 abdomen_top_span_percent;
    U8 abdomen_bottom_span_percent;
    U8 shoulder_chevrons;
    U8 shin_chevrons;
    U8 eyes_per_side;
    bool shin_shell;
    bool boot_shell;
    bool chest_shell;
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
                    .scale_thickness = 3 * mm,
                    .scale_width = 50 * mm,
                    .scale_length = 80 * mm,
                    .scale_overlap_percent = 40,
                    .scale_mail = false,
                    .strap_band_rows = 3,
                    .chest_chevrons = 0,
                    .abdomen_chevrons = 0,
                    .chevron_overlap_percent = 30,
                    .neck_chevron_span_percent = 70,
                    .chest_chevron_span_percent = 90,
                    .abdomen_top_span_percent = 70,
                    .abdomen_bottom_span_percent = 50,
                    .shoulder_chevrons = 2,
                    .shin_chevrons = 3,
                    .eyes_per_side = 3,
                    .shin_shell = false,
                    .boot_shell = false,
                    .chest_shell = false},
        ArmorLayout{.plate_thickness = 9 * mm,
                    .scale_thickness = 3 * mm,
                    .scale_width = 50 * mm,
                    .scale_length = 80 * mm,
                    .scale_overlap_percent = 40,
                    .scale_mail = true,
                    .strap_band_rows = 0,
                    .chest_chevrons = 5,
                    .abdomen_chevrons = 4,
                    .chevron_overlap_percent = 30,
                    .neck_chevron_span_percent = 70,
                    .chest_chevron_span_percent = 90,
                    .abdomen_top_span_percent = 70,
                    .abdomen_bottom_span_percent = 50,
                    .shoulder_chevrons = 4,
                    .shin_chevrons = 4,
                    .eyes_per_side = 4,
                    .shin_shell = false,
                    .boot_shell = false,
                    .chest_shell = false},
        ArmorLayout{.plate_thickness = 10 * mm,
                    .scale_thickness = 3 * mm,
                    .scale_width = 50 * mm,
                    .scale_length = 80 * mm,
                    .scale_overlap_percent = 40,
                    .scale_mail = true,
                    .strap_band_rows = 0,
                    .chest_chevrons = 5,
                    .abdomen_chevrons = 4,
                    .chevron_overlap_percent = 30,
                    .neck_chevron_span_percent = 70,
                    .chest_chevron_span_percent = 90,
                    .abdomen_top_span_percent = 70,
                    .abdomen_bottom_span_percent = 50,
                    .shoulder_chevrons = 4,
                    .shin_chevrons = 4,
                    .eyes_per_side = 5,
                    .shin_shell = true,
                    .boot_shell = true,
                    .chest_shell = true},
    }};

/// \brief The Deep armour layout of `suit`: `k_armor_layouts[suit]`.
/// \pre `suit` valid.
/// \detail Static_asserted for every suit: `plate_thickness > 0`; `scale_thickness > 0`;
///   `0 < scale_width <= scale_length`; `scale_overlap_percent <= 50` and
///   `chevron_overlap_percent <= 50` (a lower-outside lap needs it, see `armorReach`); every span
///   in (0, 100); `neck <= chest` span; `abdomen_bottom <= abdomen_top <= chest` span; the breast
///   is covered exactly one way (`strap_band_rows > 0` exactly when `chest_chevrons == 0`);
///   `abdomen_chevrons > 0` only with `chest_chevrons > 0`; `shoulder_chevrons >= 1`;
///   `shin_chevrons >= 1`; `eyes_per_side` in [3, 5]. Across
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

/// \brief How far (mm) the armour of a part of `kind` may reach outside the part's primitive
///   solid on a suit with `layout` (`t = plate_thickness`, `g_s = k_plate_seat_gap`): for
///   `k_chest` `g_s + t` (the breastplate), plus `3 t` when `chest_chevrons > 0` (the cascade lies
///   `t` out on the breastplate and lifts `2 t`), plus `k_shell_gap + k_shell_layer_gap + 2
///   k_chest_shell_layer` when `chest_shell`; for `k_abdomen` `g_s + 3 t` when `abdomen_chevrons >
///   0`, else 0; for `k_yoke` `g_s + t` (the shoulder straps, measured against the union of the
///   core chest, yoke and pack parts). The other kinds add the scale layer `4 * scale_thickness`
///   when `layout.scale_mail && scaleMailCovers(kind)`, else 0, to their plate layer:
///   `4 * plate_thickness` for `k_shoulder_joint` when `shoulder_chevrons > 0`; `plate_thickness`
///   for `k_forearm`; 0 for every other kind. `k_shin` has no scale layer (its plates sit on the
///   undersuit): `4 * plate_thickness`, plus `2 * plate_thickness + k_shell_gap +
///   k_shell_layer_gap` when `shin_shell`.
/// \detail The torso plates are seated by casting onto the core surface, so they carry no scale
///   layer. A lapped layer of thickness `t` tilts each piece by a lift of `2 t` (its upper edge
///   further out than its lower), so the lower piece's inner face clears the upper piece's outer
///   face wherever they lap by at most half a piece; with the seat over a curved surface (at most
///   `t`) a layer reaches at most `4 t`. The forearm hull is one unlapped plate. The shin's shell
///   plate stands `k_shell_gap` off the chevrons' reach and is two layers of `plate_thickness`
///   `k_shell_layer_gap` apart. Pure integer arithmetic.
[[nodiscard]] constexpr MilliMeterI32 armorReach(ArmorLayout const& layout, BodyPartKind kind) {
    MilliMeterI32 const scale_layer =
        layout.scale_mail && scaleMailCovers(kind) ? 4 * layout.scale_thickness : 0 * mm;
    MilliMeterI32 const lapped_plate = 4 * layout.plate_thickness;
    MilliMeterI32 const seated_plate = k_plate_seat_gap + layout.plate_thickness;
    switch (kind) {
        case BodyPartKind::k_shin:
            return lapped_plate + (layout.shin_shell ? (2 * layout.plate_thickness) + k_shell_gap +
                                                           k_shell_layer_gap
                                                     : 0 * mm);
        case BodyPartKind::k_chest:
            return seated_plate +
                   (layout.chest_chevrons > 0 ? 3 * layout.plate_thickness : 0 * mm) +
                   (layout.chest_shell ? k_shell_gap + k_shell_layer_gap + (2 * k_chest_shell_layer)
                                       : 0 * mm);
        case BodyPartKind::k_abdomen:
            return layout.abdomen_chevrons > 0 ? k_plate_seat_gap + (3 * layout.plate_thickness)
                                               : 0 * mm;
        case BodyPartKind::k_yoke:
            return seated_plate;
        case BodyPartKind::k_shoulder_joint:
            return scale_layer + (layout.shoulder_chevrons > 0 ? lapped_plate : 0 * mm);
        case BodyPartKind::k_forearm:
            return scale_layer + layout.plate_thickness;
        case BodyPartKind::k_head:
        case BodyPartKind::k_jaw:
        case BodyPartKind::k_neck:
        case BodyPartKind::k_pelvis:
        case BodyPartKind::k_backpack:
        case BodyPartKind::k_upper_arm:
        case BodyPartKind::k_elbow_joint:
        case BodyPartKind::k_hand:
        case BodyPartKind::k_hip_joint:
        case BodyPartKind::k_thigh:
        case BodyPartKind::k_knee_joint:
        case BodyPartKind::k_ankle_joint:
        case BodyPartKind::k_foot:
            return scale_layer;
    }
    return scale_layer;
}

}  // namespace modelling

namespace detail {

/// \brief Whether `percent` is a span strictly between 0 and 100.
[[nodiscard]] constexpr bool spanValid(U8 percent) { return percent > 0 && percent < 100; }

/// \brief Whether `layout` keeps the per-suit clauses of `armorLayout`'s `\detail`.
[[nodiscard]] constexpr bool armorLayoutValid(ArmorLayout const& layout) {
    return layout.plate_thickness > 0 * mm && layout.scale_thickness > 0 * mm &&
           layout.scale_width > 0 * mm && layout.scale_width <= layout.scale_length &&
           layout.scale_overlap_percent <= 50 && layout.chevron_overlap_percent <= 50 &&
           spanValid(layout.neck_chevron_span_percent) &&
           spanValid(layout.chest_chevron_span_percent) &&
           spanValid(layout.abdomen_top_span_percent) &&
           spanValid(layout.abdomen_bottom_span_percent) &&
           layout.neck_chevron_span_percent <= layout.chest_chevron_span_percent &&
           layout.abdomen_bottom_span_percent <= layout.abdomen_top_span_percent &&
           layout.abdomen_top_span_percent <= layout.chest_chevron_span_percent &&
           (layout.strap_band_rows > 0) == (layout.chest_chevrons == 0) &&
           (layout.abdomen_chevrons == 0 || layout.chest_chevrons > 0) &&
           layout.shoulder_chevrons >= 1 && layout.shin_chevrons >= 1 &&
           layout.eyes_per_side >= 3 && layout.eyes_per_side <= 5;
}

/// \brief Whether `heavier` extends `lighter`: `heavier` is at least as thick
///   (`plate_thickness`), has scale mail when `lighter` has, and at least as many chest, abdomen,
///   shoulder and shin chevrons and eyes per side, and has every shell plate (`shin_shell`,
///   `boot_shell`, `chest_shell`) `lighter` has. `strap_band_rows`, spans and overlaps are not
///   compared. Pure.
[[nodiscard]] constexpr bool armorLayoutExtends(ArmorLayout const& lighter,
                                                ArmorLayout const& heavier) {
    return heavier.plate_thickness >= lighter.plate_thickness &&
           (!lighter.scale_mail || heavier.scale_mail) &&
           heavier.chest_chevrons >= lighter.chest_chevrons &&
           heavier.abdomen_chevrons >= lighter.abdomen_chevrons &&
           heavier.shoulder_chevrons >= lighter.shoulder_chevrons &&
           heavier.shin_chevrons >= lighter.shin_chevrons &&
           heavier.eyes_per_side >= lighter.eyes_per_side &&
           (!lighter.shin_shell || heavier.shin_shell) &&
           (!lighter.boot_shell || heavier.boot_shell) &&
           (!lighter.chest_shell || heavier.chest_shell);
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
