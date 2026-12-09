/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/own_look_aim.hpp"

#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/heightfield_pick.hpp"
#include "src/unbound/render/view_tuning.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/weapon_pose.hpp"

namespace unbound::app {

Vec3d ownLookAim(PlayerState const& body, double yaw_rad, double pitch_rad, GameMap const& map) {
    Vec3<Length> const eye = eyePointForLook(body, yaw_rad, pitch_rad);
    Vec3<double> const dir = aimDirFromYawPitch(yaw_rad, pitch_rad);
    render3d::Ray const ray{
        render3d::Vec3{eye.x.numerical_value_in(mm), eye.y.numerical_value_in(mm),
                       eye.z.numerical_value_in(mm)},
        render3d::Vec3{dir.x, dir.y, dir.z}};
    render3d::Vec3 const aim = render3d::heightfieldHitOrFarPoint(
        ray, map, render::k_third_aim_max_distance_mm, render::k_third_aim_step_mm);
    return Vec3d{aim.x, aim.y, aim.z};
}

}  // namespace unbound::app
