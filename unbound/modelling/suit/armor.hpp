#pragma once

#include <array>
#include <cstddef>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/body.hpp"

// The Deep armour each suit's body meshes carry (PLAN-deep-plates, PLAN-plate-redesign-first-pass),
// as integer data: scale mail, the thigh band, chevrons on the torso, the shoulders and the
// shins, the faceted helmet with its plates, and its optics. Data leaf; the generators that read it
// are render/suit_mesh.hpp.
namespace unbound {
inline namespace modelling {

/// \brief A band of plates on a limb segment: `rows` along it, `plates` per row around it, over
///   `arc_percent` of the circumference (100 = all around). `rows == 0`: no band.
struct PlateBand {
    U8 rows;
    U8 plates;
    U8 arc_percent;
    constexpr bool operator==(PlateBand const&) const = default;
};

/// \brief The armour a suit's body meshes carry. Counts of 0 and `false` mean "none".
///   `scale_mail`: chevron scales of `scale_width` x `scale_length`, `scale_thickness` thick, on
///   every part `scaleMailCovers` names; rows lap by `scale_overlap_percent` of a scale's length.
///   `strap_band_rows`: rows of the breast band the straps run into (0: no band). Spans are the
///   percentage of a torso part's half width at which a chevron's wing ends.
///   `chevron_overlap_percent`: how far a torso or shoulder chevron laps over the next, as a
///   percentage of its pitch.
struct ArmorLayout {
    MilliMeterI32 plate_thickness;
    MilliMeterI32 scale_thickness;
    MilliMeterI32 scale_width;
    MilliMeterI32 scale_length;
    U8 scale_overlap_percent;
    bool scale_mail;
    U8 strap_band_rows;
    bool chest_scales;
    PlateBand thigh;
    U8 chest_chevrons;
    U8 abdomen_chevrons;
    U8 chevron_overlap_percent;
    U8 neck_chevron_span_percent;
    U8 chest_chevron_span_percent;
    U8 abdomen_top_span_percent;
    U8 abdomen_bottom_span_percent;
    U8 shoulder_chevrons;
    U8 shin_chevrons;
    U8 helmet_facets;
    U8 helmet_optics;
    U8 helmet_crest_plates;
    constexpr bool operator==(ArmorLayout const&) const = default;
};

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
                    .chest_scales = true,
                    .thigh = {.rows = 0, .plates = 0, .arc_percent = 0},
                    .chest_chevrons = 0,
                    .abdomen_chevrons = 0,
                    .chevron_overlap_percent = 30,
                    .neck_chevron_span_percent = 70,
                    .chest_chevron_span_percent = 90,
                    .abdomen_top_span_percent = 70,
                    .abdomen_bottom_span_percent = 50,
                    .shoulder_chevrons = 2,
                    .shin_chevrons = 3,
                    .helmet_facets = 12,
                    .helmet_optics = 6,
                    .helmet_crest_plates = 3},
        ArmorLayout{.plate_thickness = 9 * mm,
                    .scale_thickness = 3 * mm,
                    .scale_width = 50 * mm,
                    .scale_length = 80 * mm,
                    .scale_overlap_percent = 40,
                    .scale_mail = true,
                    .strap_band_rows = 0,
                    .chest_scales = false,
                    .thigh = {.rows = 3, .plates = 8, .arc_percent = 100},
                    .chest_chevrons = 5,
                    .abdomen_chevrons = 4,
                    .chevron_overlap_percent = 30,
                    .neck_chevron_span_percent = 70,
                    .chest_chevron_span_percent = 90,
                    .abdomen_top_span_percent = 70,
                    .abdomen_bottom_span_percent = 50,
                    .shoulder_chevrons = 4,
                    .shin_chevrons = 4,
                    .helmet_facets = 12,
                    .helmet_optics = 8,
                    .helmet_crest_plates = 4},
        ArmorLayout{.plate_thickness = 10 * mm,
                    .scale_thickness = 3 * mm,
                    .scale_width = 50 * mm,
                    .scale_length = 80 * mm,
                    .scale_overlap_percent = 40,
                    .scale_mail = true,
                    .strap_band_rows = 0,
                    .chest_scales = false,
                    .thigh = {.rows = 3, .plates = 8, .arc_percent = 100},
                    .chest_chevrons = 5,
                    .abdomen_chevrons = 4,
                    .chevron_overlap_percent = 30,
                    .neck_chevron_span_percent = 70,
                    .chest_chevron_span_percent = 90,
                    .abdomen_top_span_percent = 70,
                    .abdomen_bottom_span_percent = 50,
                    .shoulder_chevrons = 4,
                    .shin_chevrons = 4,
                    .helmet_facets = 12,
                    .helmet_optics = 8,
                    .helmet_crest_plates = 4},
    }};

/// \brief The Deep armour layout of `suit`: `k_armor_layouts[suit]`.
/// \pre `suit` valid.
/// \detail Static_asserted for every suit: `plate_thickness > 0`; `scale_thickness > 0`;
///   `0 < scale_width <= scale_length`; `scale_overlap_percent <= 50` and
///   `chevron_overlap_percent <= 50` (a lower-outside lap needs it, see `armorReach`); every span
///   in (0, 100); `neck <= chest` span; `abdomen_bottom <= abdomen_top <= chest` span; the breast
///   is covered exactly one way (`strap_band_rows > 0` exactly when `chest_chevrons == 0`, and
///   `chest_scales` exactly when `chest_chevrons == 0`); `abdomen_chevrons > 0` only with
///   `chest_chevrons > 0`; `shoulder_chevrons >= 1`; `shin_chevrons >= 1`; the thigh band valid
///   (`plateBandValid`); `helmet_facets >= 6`; `helmet_optics` even and in [6, 8];
///   `helmet_crest_plates >= 1`. Across suits: the light has no `scale_mail`, no chest or abdomen
///   chevrons and fewer shoulder chevrons than the medium; the medium has `scale_mail` and more
///   shin chevrons and more optics than the light; the heavy's layout equals the medium's in
///   every field but `plate_thickness`, which is not smaller.
[[nodiscard]] constexpr ArmorLayout armorLayout(suit::SuitType suit) {
    return k_armor_layouts[static_cast<std::size_t>(suit)];
}

/// \brief Whether a part of `kind` wears scale mail on a suit whose layout has `scale_mail`: true
///   for `k_neck`, `k_chest`, `k_abdomen`, `k_upper_arm`, `k_forearm`, `k_thigh`, `k_shin`; false
///   for every other kind (head, visor, pack, joints, feet: developer 2026-10-02 "everywhere
///   except the hands, feet and helmet"; joints stay bare undersuit).
[[nodiscard]] constexpr bool scaleMailCovers(BodyPartKind kind) {
    switch (kind) {
        case BodyPartKind::k_neck:
        case BodyPartKind::k_chest:
        case BodyPartKind::k_abdomen:
        case BodyPartKind::k_upper_arm:
        case BodyPartKind::k_forearm:
        case BodyPartKind::k_thigh:
        case BodyPartKind::k_shin:
            return true;
        case BodyPartKind::k_head:
        case BodyPartKind::k_visor:
        case BodyPartKind::k_backpack:
        case BodyPartKind::k_shoulder_joint:
        case BodyPartKind::k_elbow_joint:
        case BodyPartKind::k_wrist_joint:
        case BodyPartKind::k_hip_joint:
        case BodyPartKind::k_knee_joint:
        case BodyPartKind::k_foot:
            return false;
    }
    return false;
}

/// \brief How far (mm) the armour of a part of `kind` may reach outside the part's primitive
///   solid on a suit with `layout`: the scale layer `4 * scale_thickness` when `layout.scale_mail
///   && scaleMailCovers(kind)`, else 0, plus the plate layer: `4 * plate_thickness` for `k_shin`
///   and `k_chest`, for `k_abdomen` when `abdomen_chevrons > 0` and for `k_shoulder_joint` when
///   `shoulder_chevrons > 0`; `plate_thickness` for `k_forearm`; 0 for every other kind.
/// \detail A lapped layer of thickness `t` tilts each piece by a lift of `2 t` (its upper edge
///   further out than its lower), so the lower piece's inner face clears the upper piece's outer
///   face wherever they lap by at most half a piece; with the seat over a curved surface (at most
///   `t`) a layer reaches at most `4 t`. The forearm hull is one unlapped plate. Pure integer
///   arithmetic.
[[nodiscard]] constexpr MilliMeterI32 armorReach(ArmorLayout const& layout, BodyPartKind kind) {
    MilliMeterI32 const scale_layer =
        layout.scale_mail && scaleMailCovers(kind) ? 4 * layout.scale_thickness : 0 * mm;
    MilliMeterI32 const lapped_plate = 4 * layout.plate_thickness;
    switch (kind) {
        case BodyPartKind::k_shin:
        case BodyPartKind::k_chest:
            return scale_layer + lapped_plate;
        case BodyPartKind::k_abdomen:
            return scale_layer + (layout.abdomen_chevrons > 0 ? lapped_plate : 0 * mm);
        case BodyPartKind::k_shoulder_joint:
            return scale_layer + (layout.shoulder_chevrons > 0 ? lapped_plate : 0 * mm);
        case BodyPartKind::k_forearm:
            return scale_layer + layout.plate_thickness;
        case BodyPartKind::k_head:
        case BodyPartKind::k_visor:
        case BodyPartKind::k_neck:
        case BodyPartKind::k_backpack:
        case BodyPartKind::k_upper_arm:
        case BodyPartKind::k_elbow_joint:
        case BodyPartKind::k_wrist_joint:
        case BodyPartKind::k_hip_joint:
        case BodyPartKind::k_thigh:
        case BodyPartKind::k_knee_joint:
        case BodyPartKind::k_foot:
            return scale_layer;
    }
    return scale_layer;
}

}  // namespace modelling

namespace detail {

/// \brief Whether `band` is no band (`rows == 0`) or a valid one: `plates >= 3`, `0 < arc_percent
///   <= 100`.
[[nodiscard]] constexpr bool plateBandValid(PlateBand band) {
    return band.rows == 0 || (band.plates >= 3 && band.arc_percent > 0 && band.arc_percent <= 100);
}

/// \brief Whether `percent` is a span strictly between 0 and 100.
[[nodiscard]] constexpr bool spanValid(U8 percent) { return percent > 0 && percent < 100; }

/// \brief Whether `layout` keeps the per-suit clauses of `armorLayout`'s `\detail`.
[[nodiscard]] constexpr bool armorLayoutValid(ArmorLayout const& layout) {
    return layout.plate_thickness > 0 * mm && layout.scale_thickness > 0 * mm &&
           layout.scale_width > 0 * mm && layout.scale_width <= layout.scale_length &&
           layout.scale_overlap_percent <= 50 && layout.chevron_overlap_percent <= 50 &&
           plateBandValid(layout.thigh) && spanValid(layout.neck_chevron_span_percent) &&
           spanValid(layout.chest_chevron_span_percent) &&
           spanValid(layout.abdomen_top_span_percent) &&
           spanValid(layout.abdomen_bottom_span_percent) &&
           layout.neck_chevron_span_percent <= layout.chest_chevron_span_percent &&
           layout.abdomen_bottom_span_percent <= layout.abdomen_top_span_percent &&
           layout.abdomen_top_span_percent <= layout.chest_chevron_span_percent &&
           (layout.strap_band_rows > 0) == (layout.chest_chevrons == 0) &&
           layout.chest_scales == (layout.chest_chevrons == 0) &&
           (layout.abdomen_chevrons == 0 || layout.chest_chevrons > 0) &&
           layout.shoulder_chevrons >= 1 && layout.shin_chevrons >= 1 &&
           layout.helmet_facets >= 6 && layout.helmet_optics % 2 == 0 &&
           layout.helmet_optics >= 6 && layout.helmet_optics <= 8 &&
           layout.helmet_crest_plates >= 1;
}

/// \brief `layout` with `plate_thickness` replaced by `thickness`.
[[nodiscard]] constexpr ArmorLayout withPlateThickness(ArmorLayout layout,
                                                       MilliMeterI32 thickness) {
    layout.plate_thickness = thickness;
    return layout;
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
              armorLayout(suit::SuitType::k_medium).helmet_optics >
                  armorLayout(suit::SuitType::k_light).helmet_optics);
static_assert(detail::withPlateThickness(armorLayout(suit::SuitType::k_heavy),
                                         armorLayout(suit::SuitType::k_medium).plate_thickness) ==
              armorLayout(suit::SuitType::k_medium));
static_assert(armorLayout(suit::SuitType::k_heavy).plate_thickness >=
              armorLayout(suit::SuitType::k_medium).plate_thickness);

}  // namespace modelling
}  // namespace unbound
