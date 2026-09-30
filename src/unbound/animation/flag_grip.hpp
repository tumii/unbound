#pragma once

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/flag_standing_pose.hpp"
#include "unbound/game/flag.hpp"

// Where the utility arm grips a flag's pole (PLAN-utility-arm-rig): a data-and-one-formula leaf
// shared by the arm pose (reach and pull-in, animation/arm_pose.hpp) and the held flag
// (animation/flag_pose.hpp, which includes this header), split out because flag_pose.hpp itself
// depends on arm_pose.hpp. Pure, header-only.
namespace unbound {

/// \brief How far below the cloth's bottom edge the carrying hand grips the pole (draft "shortly
///   below the cloths").
inline constexpr MilliMeterF64 k_flag_grip_below_patch_mm = 100.0 * mm;

/// \brief The grip point on `pose`'s pole (mm): `pole_top + unit(pole_bottom - pole_top) *
///   (k_flag_patch_mm + k_flag_grip_below_patch_mm)`. Pure.
/// \pre `pose.pole_top != pose.pole_bottom`.
[[nodiscard]] inline Vec3<double> flagGripPoint(FlagPose const& pose) {
    return pose.pole_top +
           normalized(pose.pole_bottom - pose.pole_top) *
               (toMillimetersF64(k_flag_patch_mm) + toMillimetersF64(k_flag_grip_below_patch_mm));
}

}  // namespace unbound
