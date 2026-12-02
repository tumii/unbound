/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

// Data leaf for how a weapon, the arm and a disc are drawn, never read by the simulation: the arm's
// joint sizes and the melee blade's pivot height. Constexpr only, no
// algorithm. Every weapon's envelope, parts, part-count bound, crossbow limb count, the grapple
// launcher's box and the drawn round sizes live in //unbound/modelling:weapon; carrier rests in
// //unbound/modelling:suit.
// ISSUE 26-11-14-12 Placeholder weapon looks in first person and on the suit
namespace unbound {

/// \brief `meleeBladePose`'s pivot height below the eye -- shoulder height, readable in first
///   person (the blade tip sits 17 degrees below the eye line at full reach).
inline constexpr MilliMeterF64 k_melee_pivot_below_eye_mm = 400.0 * mm;

/// \brief The root joint's drawn sphere radius, as a multiple of the segment radius
///   (`ArmGeometry::segment_radius`, //unbound/modelling:suit) -- stands proud of the segment
///   cylinders (both render backends draw every cylinder from joint centre to joint centre, so the
///   sphere covers the segment's start) without reading as much thicker than the arm itself.
///   The joints are not much thicker than the segments (the spheres are stand-ins): the scale is
///   in the 1.0-1.2 range.
/// \todo ISSUE 26-09-07-07 Fix arm joint, cap and hand sphere art
inline constexpr double k_arm_root_joint_radius_scale = 1.1;

/// \brief The elbow joint's drawn sphere radius, as a multiple of the segment radius
///   (`ArmGeometry::segment_radius`). Shares `k_arm_root_joint_radius_scale`'s own value (both read
///   as "a joint, barely thicker than the segment"); kept as its own named constant because the
///   two read differently even though they currently agree numerically. Both render backends draw
///   the segment cylinders to the joint centres, so this sphere covers both segment ends meeting
///   at the elbow.
inline constexpr double k_arm_elbow_joint_radius_scale = k_arm_root_joint_radius_scale;

/// \brief How far a point on an arm segment may sit inside the suit's body (every `suitBody` part
///   except the backpack the arm is mounted on, grown by `segment_radius`) before `armPose` is
///   considered to be clipping it. Slight clipping is accepted, but against the
///   body no dip needs absorbing: for grenade, protector and flag, every
///   suit, phase and progress at the four cardinal aims, every segment point clears those parts by
///   at least `segment_radius`, so the tolerance is 0.
inline constexpr MilliMeterF64 k_arm_body_clip_tolerance_mm = 0.0 * mm;

}  // namespace unbound
