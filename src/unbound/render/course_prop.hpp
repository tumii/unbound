/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <vector>

#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "unbound/kinematics/weapon_pose.hpp"

// The tutorial's booth items as the 3D view poses them: a weapon turning about the vertical at
// twice its held size, a thrown round, a hover mine, a placed deployable, or a suit's translucent
// capsule; and the glowing outline of the booth on its floor.
namespace unbound::render {

/// \brief One turn of a course prop, ns (4 s; engineering choice).
inline constexpr std::int64_t k_course_prop_period_ns = 4'000'000'000;
/// \brief How much larger than held a prop is drawn (engineering choice: readable from a few
///   metres).
inline constexpr double k_course_prop_scale = 2.0;
/// \brief The colour of a suit prop's capsule: pale blue at alpha 0.5 (engineering choice).
inline constexpr RenderColor k_course_prop_suit_color{0.6F, 0.8F, 1.0F, 0.5F};

/// \brief The colour of a booth's floor outline and of a placed figure's owner colours: the booth
///   tags' gold (engineering choice).
inline constexpr RenderColor k_course_prop_outline_color{0.85F, 0.65F, 0.2F, 1.0F};
/// \brief Width of an outline bar, mm (engineering choice).
inline constexpr double k_course_prop_outline_width_mm = 80.0;
/// \brief Height of an outline bar, mm (engineering choice).
inline constexpr double k_course_prop_outline_height_mm = 20.0;
/// \brief How far above the floor an outline bar's bottom sits, mm (engineering choice: clear of
///   the floor's face, no z-fight).
inline constexpr double k_course_prop_outline_lift_mm = 5.0;

/// \brief How a course prop is drawn.
enum class CoursePropFigure : std::uint8_t {
    k_none,
    k_suit,
    k_gun,
    k_grenade,
    k_hover_mine,
    k_placed
};

/// \brief The figure of `prop`: k_suit when prop.suit is set; else by prop.weapon: k_none for
///   k_none; k_hover_mine for a weapon whose weapon::behavior is k_hover; k_placed for
///   k_protector, k_marker and every weapon whose behavior is k_placed (ground mines);
///   k_grenade for every other weapon::isArmThrowable weapon (impact, bouncy, sticky
///   grenades); k_gun for every other weapon (slot guns, melee weapons, railgun, grapple), each
///   with detail::heldGunHalfExtents > 0 on every axis. Pure.
[[nodiscard]] CoursePropFigure coursePropFigure(CourseProp const& prop);

/// \brief The prop's weapon envelope at `now_ns`: centre prop.center_mm; up +z; forward
///   (cos a, sin a, 0) with a = 2 pi * (now_ns mod k_course_prop_period_ns) /
///   k_course_prop_period_ns (a in [0, 2 pi)); right = cross(forward, up); half_extents =
///   detail::heldGunHalfExtents(prop.weapon) * k_course_prop_scale (zero for k_none and every
///   arm item but the grapple, so a non-gun figure gets the same turning frame with zero half
///   extents). Pure.
/// \pre now_ns >= 0.
[[nodiscard]] WeaponBoxPose coursePropEnvelope(CourseProp const& prop, std::int64_t now_ns);

/// \brief The prop's drawn parts at `now_ns`: weaponPartPoses(E1, prop.weapon, 0, 0, 0,
///   weapon::category(prop.weapon)) for E1 = coursePropEnvelope(prop, now_ns) with its held
///   (unscaled) half extents detail::heldGunHalfExtents(prop.weapon), every part then scaled by
///   k_course_prop_scale about the envelope centre (centre offset, half_extents and corner_radius
///   times the scale; axes unchanged). So the parts are the held weapon's own, k_course_prop_scale
///   times as large, turning with the envelope. Pure.
/// \pre coursePropFigure(prop) == k_gun; now_ns >= 0.
[[nodiscard]] WeaponPartPoses coursePropParts(CourseProp const& prop, std::int64_t now_ns);

/// \brief One axis-aligned bar of a booth's floor outline, world mm.
struct CourseOutlineBar {
    Vec3d center_mm;
    Vec3d half_extents_mm;
};

/// \brief The floor outline of `prop`: empty unless outline_half_x_mm > 0 and
///   outline_half_y_mm > 0; else four bars, k_course_prop_outline_height_mm tall, bottoms at
///   floor_z_mm + k_course_prop_outline_lift_mm, k_course_prop_outline_width_mm wide, their
///   outer faces on the rectangle center_mm.xy +- (outline_half_x_mm, outline_half_y_mm): north
///   and south bars spanning the full x extent, east and west bars between them (no overlap).
///   Pure.
[[nodiscard]] std::vector<CourseOutlineBar> coursePropOutline(CourseProp const& prop);

}  // namespace unbound::render
