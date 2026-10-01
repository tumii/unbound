#pragma once

#include <array>
#include <cstddef>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"

// The Deep armour each suit's body meshes carry (PLAN-deep-plates), as integer data: plate bands
// on the limb segments, chevrons on the torso, shoulder caps, neck rings, the faceted helmet and
// its optics, boots. Data leaf; the generators that read it are render/suit_mesh.hpp.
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
///   `limb_overlap_percent` and `chevron_overlap_percent`: how far a row of plates or a chevron
///   laps over the next, as a percentage of its pitch.
struct ArmorLayout {
    PlateBand upper_arm;
    PlateBand forearm;
    PlateBand thigh;
    PlateBand shin;
    U8 limb_overlap_percent;
    U8 chest_chevrons;
    U8 abdomen_chevrons;
    U8 chevron_overlap_percent;
    MilliMeterI32 plate_thickness;
    bool shoulder_caps;
    U8 neck_rings;
    U8 helmet_facets;
    U8 helmet_optics;
    bool boots;
    constexpr bool operator==(ArmorLayout const&) const = default;
};

/// \brief The layouts of the light, medium and heavy suit, indexed by `SuitType`.
inline constexpr std::array<ArmorLayout, static_cast<std::size_t>(suit::SuitType::k_count)>
    k_armor_layouts{{
        ArmorLayout{.upper_arm = {.rows = 0, .plates = 0, .arc_percent = 0},
                    .forearm = {.rows = 2, .plates = 5, .arc_percent = 60},
                    .thigh = {.rows = 0, .plates = 0, .arc_percent = 0},
                    .shin = {.rows = 2, .plates = 5, .arc_percent = 60},
                    .limb_overlap_percent = 40,
                    .chest_chevrons = 2,
                    .abdomen_chevrons = 0,
                    .chevron_overlap_percent = 30,
                    .plate_thickness = 6 * mm,
                    .shoulder_caps = true,
                    .neck_rings = 0,
                    .helmet_facets = 8,
                    .helmet_optics = 6,
                    .boots = false},
        ArmorLayout{.upper_arm = {.rows = 2, .plates = 8, .arc_percent = 100},
                    .forearm = {.rows = 3, .plates = 8, .arc_percent = 100},
                    .thigh = {.rows = 3, .plates = 8, .arc_percent = 100},
                    .shin = {.rows = 3, .plates = 8, .arc_percent = 100},
                    .limb_overlap_percent = 40,
                    .chest_chevrons = 4,
                    .abdomen_chevrons = 3,
                    .chevron_overlap_percent = 30,
                    .plate_thickness = 9 * mm,
                    .shoulder_caps = true,
                    .neck_rings = 3,
                    .helmet_facets = 8,
                    .helmet_optics = 8,
                    .boots = true},
        ArmorLayout{.upper_arm = {.rows = 2, .plates = 8, .arc_percent = 100},
                    .forearm = {.rows = 3, .plates = 8, .arc_percent = 100},
                    .thigh = {.rows = 3, .plates = 8, .arc_percent = 100},
                    .shin = {.rows = 3, .plates = 8, .arc_percent = 100},
                    .limb_overlap_percent = 40,
                    .chest_chevrons = 4,
                    .abdomen_chevrons = 3,
                    .chevron_overlap_percent = 30,
                    .plate_thickness = 10 * mm,
                    .shoulder_caps = true,
                    .neck_rings = 3,
                    .helmet_facets = 8,
                    .helmet_optics = 8,
                    .boots = true},
    }};

/// \brief The Deep armour layout of `suit`: `k_armor_layouts[suit]`.
/// \pre `suit` valid.
/// \detail Static_asserted for every suit: `plate_thickness > 0`; every band with `rows > 0` has
///   `plates >= 3` and `0 < arc_percent <= 100`; both overlaps below 100; `helmet_facets >= 6`;
///   `helmet_optics` in [6, 8]; the forearm and shin bands and `chest_chevrons` are present on
///   every suit; the light has no upper-arm band, no thigh band and no abdomen chevrons; the
///   heavy's layout equals the medium's in every field but `plate_thickness`, which is not
///   smaller.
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

/// \brief Whether `layout` keeps the per-suit clauses of `armorLayout`'s `\detail`.
[[nodiscard]] constexpr bool armorLayoutValid(ArmorLayout const& layout) {
    return layout.plate_thickness > 0 * mm && plateBandValid(layout.upper_arm) &&
           plateBandValid(layout.forearm) && plateBandValid(layout.thigh) &&
           plateBandValid(layout.shin) && layout.limb_overlap_percent < 100 &&
           layout.chevron_overlap_percent < 100 && layout.helmet_facets >= 6 &&
           layout.helmet_optics >= 6 && layout.helmet_optics <= 8 && layout.forearm.rows > 0 &&
           layout.shin.rows > 0 && layout.chest_chevrons > 0;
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
static_assert(armorLayout(suit::SuitType::k_light).upper_arm.rows == 0 &&
              armorLayout(suit::SuitType::k_light).thigh.rows == 0 &&
              armorLayout(suit::SuitType::k_light).abdomen_chevrons == 0);
static_assert(detail::withPlateThickness(armorLayout(suit::SuitType::k_heavy),
                                         armorLayout(suit::SuitType::k_medium).plate_thickness) ==
              armorLayout(suit::SuitType::k_medium));
static_assert(armorLayout(suit::SuitType::k_heavy).plate_thickness >=
              armorLayout(suit::SuitType::k_medium).plate_thickness);

}  // namespace modelling
}  // namespace unbound
