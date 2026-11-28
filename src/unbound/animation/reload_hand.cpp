#include "src/unbound/animation/reload_hand.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "src/unbound/animation/grip_point.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {

namespace detail {

namespace {

Vec3<Length> lerped(Vec3<Length> const& a, Vec3<Length> const& b, double t) {
    return a + (b - a) * t;
}

Length revolverDrumTravel() {
    return MilliMeterF64{k_revolver_frame_half_width + k_revolver_drum_radius} +
           k_revolver_drum_clearance;
}

Length pistolMagazineDepth(suit::SuitType suit, double p) {
    double const q = std::max(p, 0.0);
    if (q >= k_pistol_magazine_seated_from) return 0.0 * mm;
    Length const travel = pistolMagazineTravel(suit);
    if (q < k_pistol_magazine_turn) return travel * (q / k_pistol_magazine_turn);
    return travel * ((k_pistol_magazine_seated_from - q) / k_pistol_magazine_turn);
}

Vec3<Length> pistolMagazineSeat(WeaponBoxPose const& box) {
    return triggerGripPoint(box, weapon::WeaponType::k_pistol) -
           box.up * MilliMeterF64{k_pistol_magazine_seat_drop};
}

}  // namespace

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

Length pistolMagazineTravel(suit::SuitType suit) {
    HandGeometry const& hand = suitHand(suit);
    return MilliMeterF64{hand.grip_span + hand.palm_half.right} + k_pistol_magazine_clearance;
}

std::optional<Vec3<Length>> pistolMagazineCenter(WeaponBoxPose const& box, suit::SuitType suit,
                                                 double p) {
    if (std::max(p, 0.0) >= k_pistol_magazine_seated_from) return std::nullopt;
    return pistolMagazineSeat(box) - box.up * pistolMagazineDepth(suit, p);
}

HandTarget pistolMagazineHand(WeaponBoxPose const& box, suit::SuitType suit, double p) {
    Length const depth = std::max<Length>(pistolMagazineDepth(suit, p), k_pistol_magazine_hand_gap);
    Length const below = depth + MilliMeterF64{k_pistol_magazine_half_extents.up} +
                         MilliMeterF64{suitHand(suit).palm_half.up};
    return HandTarget{.palm = pistolMagazineSeat(box) - box.up * below,
                      .forward = box.forward,
                      .up = -box.up,
                      .grip = HandGrip::k_open};
}

Vec3<Length> revolverDrumSeat(WeaponBoxPose const& box) {
    WeaponPart const& drum = weaponParts(weapon::WeaponType::k_revolver)[5];
    double const roll =
        static_cast<double>(drum.roll.numerical_value_in(deg)) * std::numbers::pi_v<double> / 180.0;
    Vec3<Length> const axis = weaponFrameVec(drum.spin_axis_offset);
    Vec3<Length> const rel = weaponFrameVec(drum.offset) - axis;
    Vec3<Length> const local =
        axis + Vec3<Length>{(rel.x * std::cos(roll)) - (rel.y * std::sin(roll)),
                            (rel.x * std::sin(roll)) + (rel.y * std::cos(roll)), rel.z};
    return box.center + box.right * local.x + box.up * local.y + box.forward * local.z;
}

std::optional<Vec3<Length>> revolverOldDrumCenter(WeaponBoxPose const& box, double p) {
    double const q = std::max(p, 0.0);
    double const fifth = k_reload_hand_in;
    if (q >= 2.0 * fifth) return std::nullopt;
    Vec3<Length> const seat = revolverDrumSeat(box);
    Length const travel = revolverDrumTravel();
    if (q < fifth) return seat + box.right * (travel * (q / fifth));
    double const s = (q - fifth) / fifth;
    return seat + box.right * (travel * (1.0 + s)) -
           Vec3<Length>{0.0 * mm, 0.0 * mm, k_revolver_drum_fall * (s * s)};
}

std::optional<Vec3<Length>> revolverNewDrumCenter(WeaponBoxPose const& box, double p) {
    double const fifth = k_reload_hand_in;
    if (p < 2.0 * fifth || p >= k_reload_hand_out) return std::nullopt;
    Vec3<Length> const seat = revolverDrumSeat(box);
    Vec3<Length> const approach = seat - box.right * revolverDrumTravel();
    Vec3<Length> const fetch = approach - box.right * k_revolver_drum_fetch;
    if (p < 3.0 * fifth) return lerped(fetch, approach, (p - (2.0 * fifth)) / fifth);
    return lerped(approach, seat, (p - (3.0 * fifth)) / fifth);
}

HandTarget revolverDrumHand(WeaponBoxPose const& box, suit::SuitType suit, double p) {
    double const q = std::max(p, 0.0);
    double const fifth = k_reload_hand_in;
    Vec3<Length> const seat = revolverDrumSeat(box);
    Vec3<Length> const approach = seat - box.right * revolverDrumTravel();
    Vec3<Length> const fetch = approach - box.right * k_revolver_drum_fetch;
    Vec3<Length> carry = seat;
    if (q < fifth) {
        carry = approach;
    } else if (q < 2.0 * fifth) {
        carry = lerped(approach, fetch, (q - fifth) / fifth);
    } else if (q < k_reload_hand_out) {
        carry = *revolverNewDrumCenter(box, q);
    }
    Length const out =
        MilliMeterF64{k_revolver_drum_radius} + MilliMeterF64{suitHand(suit).palm_half.up};
    return HandTarget{.palm = carry - box.right * out,
                      .forward = box.forward,
                      .up = -box.right,
                      .grip = HandGrip::k_open};
}

Vec3<Length> shotgunBreechPoint(WeaponBoxPose const& box, double break_rad) {
    Length const y = box.half_extents.y;
    Length const z = box.half_extents.z;
    return box.center + box.up * (y * std::cos(break_rad) - y) +
           box.forward * (y * std::sin(break_rad) - z);
}

}  // namespace detail

}  // namespace unbound
