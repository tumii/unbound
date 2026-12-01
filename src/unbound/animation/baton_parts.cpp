/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/baton_parts.hpp"

#include <algorithm>

#include "unbound/common/vec3.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

namespace unbound {

WeaponPartPoses drawnWeaponParts(WeaponBoxPose const& box, weapon::WeaponType type, double spin_rad,
                                 double fold, double break_rad,
                                 weapon::WeaponCategoryType carrier) {
    Length const length = 2.0 * box.half_extents.z;
    Length const folded_length{k_melee_folded_length};
    Length const margin = 1.0 * mm;
    if (type != weapon::WeaponType::k_shock_baton || length <= folded_length + margin) {
        return weaponPartPoses(box, type, spin_rad, fold, break_rad, carrier);
    }
    Length const head_length = std::min(Length{k_shock_baton_head_length}, length - folded_length);
    Length const rod_length = length - head_length;
    Vec3<Length> const rear = box.center - box.forward * box.half_extents.z;
    Length const rod_radius{k_shock_baton_rod_radius};
    Length const head_radius{k_shock_baton_head_radius};

    WeaponPartPoses result;
    result.parts[0] = WeaponPartPose{
        WeaponPartShape::k_cylinder,
        WeaponBoxPose{rear + box.forward * (rod_length / 2.0), box.forward, box.right, box.up,
                      Vec3<Length>{rod_radius, rod_radius, rod_length / 2.0}},
        Length{}};
    result.parts[1] = WeaponPartPose{
        WeaponPartShape::k_cylinder,
        WeaponBoxPose{rear + box.forward * (length - head_length / 2.0), box.forward, box.right,
                      box.up, Vec3<Length>{head_radius, head_radius, head_length / 2.0}},
        Length{}};
    result.count = 2;
    return result;
}

}  // namespace unbound
