#pragma once

#include <cstdint>

#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "unbound/kinematics/weapon_pose.hpp"

// The tutorial's booth items as the 3D view poses them: a weapon turning about the vertical at
// twice its held size, or a suit's translucent capsule.
namespace unbound::render {

/// \brief One turn of a course prop, ns (4 s; engineering choice).
inline constexpr std::int64_t k_course_prop_period_ns = 4'000'000'000;
/// \brief How much larger than held a prop is drawn (engineering choice: readable from a few
///   metres).
inline constexpr double k_course_prop_scale = 2.0;
/// \brief The colour of a suit prop's capsule: pale blue at alpha 0.5 (engineering choice).
inline constexpr RenderColor k_course_prop_suit_color{0.6F, 0.8F, 1.0F, 0.5F};

/// \brief The prop's weapon envelope at `now_ns`: centre prop.center_mm; up +z; forward
///   (cos a, sin a, 0) with a = 2 pi * (now_ns mod k_course_prop_period_ns) /
///   k_course_prop_period_ns (a in [0, 2 pi)); right = cross(forward, up); half_extents =
///   weaponFrameVec(weaponBoxHalfExtents(prop.weapon)) * k_course_prop_scale. Pure.
/// \pre prop.weapon != k_none; now_ns >= 0.
[[nodiscard]] WeaponBoxPose coursePropEnvelope(CourseProp const& prop, std::int64_t now_ns);

/// \brief The prop's drawn parts at `now_ns`: weaponPartPoses(E1, prop.weapon, 0, 0, 0,
///   weapon::category(prop.weapon)) for E1 = coursePropEnvelope(prop, now_ns) with its held
///   (unscaled) half extents, every part then scaled by k_course_prop_scale about the envelope
///   centre (centre offset, half_extents and corner_radius times the scale; axes unchanged). So
///   the parts are the held weapon's own, k_course_prop_scale times as large, turning with the
///   envelope. Pure.
/// \pre As coursePropEnvelope.
[[nodiscard]] WeaponPartPoses coursePropParts(CourseProp const& prop, std::int64_t now_ns);

}  // namespace unbound::render
