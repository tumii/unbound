#include "src/unbound/animation/reload_hand.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "src/unbound/animation/grip_point.hpp"

namespace unbound {

namespace detail {

double shotgunBreakShare(double p) {
    double const q = std::clamp(p, 0.0, 1.0);
    if (q < k_shotgun_break_open_at) return q / k_shotgun_break_open_at;
    if (q < k_shotgun_break_close_from) return 1.0;
    return (1.0 - q) / (1.0 - k_shotgun_break_close_from);
}

double shotgunBreakMaxRad() {
    return mp_units::value_cast<double>(k_shotgun_break_deg)
        .numerical_value_in(mp_units::si::radian);
}

std::optional<Vec3<Length>> pistolMagazineCenter(WeaponBoxPose const& box,
                                                 weapon::WeaponType weapon, double p) {
    double const q = std::max(p, 0.0);
    if (q >= k_pistol_magazine_seated_from) return std::nullopt;
    Vec3<Length> const seated =
        triggerGripPoint(box, weapon) - box.up * MilliMeterF64{k_pistol_magazine_seat_drop};
    Vec3<Length> const out = seated - box.up * k_pistol_magazine_out_mm;
    Vec3<Length> const dropped = out - Vec3<Length>{0.0 * mm, 0.0 * mm, k_pistol_magazine_drop_mm};
    auto const lerp = [](Vec3<Length> const& a, Vec3<Length> const& b, double t) {
        return a + (b - a) * t;
    };
    double const fifth = k_reload_hand_in;
    if (q < fifth) return lerp(seated, out, q / fifth);
    if (q < 2.0 * fifth) return lerp(out, dropped, (q - fifth) / fifth);
    if (q < 3.0 * fifth) return lerp(dropped, out, (q - (2.0 * fifth)) / fifth);
    return lerp(out, seated, (q - (3.0 * fifth)) / fifth);
}

Vec3<Length> shotgunBreechPoint(WeaponBoxPose const& box, double break_rad) {
    Length const y = box.half_extents.y;
    Length const z = box.half_extents.z;
    return box.center + box.up * (y * std::cos(break_rad) - y) +
           box.forward * (y * std::sin(break_rad) - z);
}

}  // namespace detail

}  // namespace unbound
