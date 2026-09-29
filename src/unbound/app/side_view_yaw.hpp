#pragma once

#include <cmath>

// The side view's view yaw: the slice direction, turned to face the cursor's side of the ego.
// Pure leaf (no deps) so main.cpp and any test can share it.
namespace unbound::app {

/// \brief A side-view view yaw and the facing sign it was built from.
struct SideViewYaw {
    double yaw_radians = 0.0;
    int sign = 1;
};

/// \brief The side view's view yaw: the slice direction `(dir_x, dir_y)` when the aim point lies
///   ahead of the eye along it, the opposite direction when it lies behind.
/// \pre `(dir_x, dir_y)` is non-zero; `previous_sign` is +1 or -1.
/// \detail `(offset_x, offset_y)` is the aim point minus the eye (horizontal part, any unit).
///   `sign = +1` when `dot(offset, dir) > 0`, `-1` when `< 0`, `previous_sign` on an exact tie
///   (the aim point straight above or below the eye); `yaw_radians = atan2(sign * dir_y, sign *
///   dir_x)`. So the aim point never lies behind the view yaw, and `weaponAim`'s steep-band
///   blend toward the view yaw never turns the frame out of the slice plane.
[[nodiscard]] inline SideViewYaw sideViewYaw(double dir_x, double dir_y, double offset_x,
                                             double offset_y, int previous_sign) {
    double const along = dir_x * offset_x + dir_y * offset_y;
    int const sign = along > 0.0 ? 1 : (along < 0.0 ? -1 : previous_sign);
    return SideViewYaw{std::atan2(sign * dir_y, sign * dir_x), sign};
}

}  // namespace unbound::app
