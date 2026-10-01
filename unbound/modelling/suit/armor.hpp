#pragma once

#include <array>
#include <cstddef>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"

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

/// \brief The armour a suit's body meshes carry. Counts of 0 and `false` mean "none". Spans are
///   the percentage of a torso part's half width at which a chevron's wing ends.
///   `scale_overlap_percent` and `chevron_overlap_percent`: how far a row of scales (or a band's
///   row) or a chevron laps over the next, as a percentage of its pitch.
struct ArmorLayout {
    MilliMeterI32 plate_thickness;
    MilliMeterI32 scale_width;
    MilliMeterI32 scale_length;
    U8 scale_overlap_percent;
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
                    .scale_width = 50 * mm,
                    .scale_length = 80 * mm,
                    .scale_overlap_percent = 40,
                    .chest_scales = true,
                    .thigh = {.rows = 0, .plates = 0, .arc_percent = 0},
                    .chest_chevrons = 0,
                    .abdomen_chevrons = 0,
                    .chevron_overlap_percent = 30,
                    .neck_chevron_span_percent = 70,
                    .chest_chevron_span_percent = 90,
                    .abdomen_top_span_percent = 70,
                    .abdomen_bottom_span_percent = 50,
                    .shoulder_chevrons = 0,
                    .shin_chevrons = 3,
                    .helmet_facets = 12,
                    .helmet_optics = 6,
                    .helmet_crest_plates = 3},
        ArmorLayout{.plate_thickness = 9 * mm,
                    .scale_width = 50 * mm,
                    .scale_length = 80 * mm,
                    .scale_overlap_percent = 40,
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
                    .scale_width = 50 * mm,
                    .scale_length = 80 * mm,
                    .scale_overlap_percent = 40,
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
/// \detail Static_asserted for every suit: `plate_thickness > 0`; `0 < scale_width <=
///   scale_length`; `scale_overlap_percent < 100` and `chevron_overlap_percent < 100`; the thigh
///   band valid (`plateBandValid`); every span in (0, 100); `neck_chevron_span_percent <=
///   chest_chevron_span_percent`; `abdomen_bottom_span_percent <= abdomen_top_span_percent <=
///   chest_chevron_span_percent`; the breast is covered exactly one way (`chest_scales` exactly
///   when `chest_chevrons == 0`); `abdomen_chevrons > 0` only with `chest_chevrons > 0`; the
///   `shin_chevrons >= 1`; `helmet_facets >= 6`; `helmet_optics` even and in [6, 8];
///   `helmet_crest_plates >= 1`. Across
///   suits: the light has `chest_scales`, no chevrons on chest, abdomen or shoulders and no thigh
///   band; the medium has more shin chevrons and more optics than the light; the heavy's layout
///   equals the medium's in every field but `plate_thickness`, which is not smaller.
[[nodiscard]] constexpr ArmorLayout armorLayout(suit::SuitType suit) {
    return k_armor_layouts[static_cast<std::size_t>(suit)];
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
    return layout.plate_thickness > 0 * mm && layout.scale_width > 0 * mm &&
           layout.scale_width <= layout.scale_length && layout.scale_overlap_percent < 100 &&
           layout.chevron_overlap_percent < 100 && plateBandValid(layout.thigh) &&
           spanValid(layout.neck_chevron_span_percent) &&
           spanValid(layout.chest_chevron_span_percent) &&
           spanValid(layout.abdomen_top_span_percent) &&
           spanValid(layout.abdomen_bottom_span_percent) &&
           layout.neck_chevron_span_percent <= layout.chest_chevron_span_percent &&
           layout.abdomen_bottom_span_percent <= layout.abdomen_top_span_percent &&
           layout.abdomen_top_span_percent <= layout.chest_chevron_span_percent &&
           layout.chest_scales == (layout.chest_chevrons == 0) &&
           (layout.abdomen_chevrons == 0 || layout.chest_chevrons > 0) &&
           layout.shin_chevrons >= 1 && layout.helmet_facets >= 6 &&
           layout.helmet_optics % 2 == 0 && layout.helmet_optics >= 6 &&
           layout.helmet_optics <= 8 && layout.helmet_crest_plates >= 1;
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
static_assert(armorLayout(suit::SuitType::k_light).chest_scales &&
              armorLayout(suit::SuitType::k_light).chest_chevrons == 0 &&
              armorLayout(suit::SuitType::k_light).abdomen_chevrons == 0 &&
              armorLayout(suit::SuitType::k_light).shoulder_chevrons == 0 &&
              armorLayout(suit::SuitType::k_light).thigh.rows == 0);
static_assert(armorLayout(suit::SuitType::k_medium).shin_chevrons >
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
