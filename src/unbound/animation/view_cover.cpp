/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/view_cover.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <optional>

#include "src/unbound/animation/arm_ready_pose.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/suit/hold_table.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {
namespace {

using Category = weapon::WeaponCategoryType;
using P = Vec3<double>;

constexpr double k_no_hit = std::numeric_limits<double>::infinity();

/// \brief `v` in untyped mm.
P mmOf(Vec3<Length> const& v) {
    return P{v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

/// \brief The smallest `t >= 0` at which `o + d t` lies in the oriented box `box`, or `k_no_hit`.
double boxHit(P const& o, P const& d, WeaponBoxPose const& box) {
    P const rel = o - mmOf(box.center);
    std::array<P, 3> const axes = {box.right, box.up, box.forward};
    std::array<double, 3> const half = {box.half_extents.x.numerical_value_in(mm),
                                        box.half_extents.y.numerical_value_in(mm),
                                        box.half_extents.z.numerical_value_in(mm)};
    double enter = 0.0;
    double leave = k_no_hit;
    for (std::size_t k = 0; k < 3; ++k) {
        double const start = dot(rel, axes[k]);
        double const speed = dot(d, axes[k]);
        if (std::abs(speed) < 1e-12) {
            if (std::abs(start) > half[k]) return k_no_hit;
            continue;
        }
        double const a = (-half[k] - start) / speed;
        double const b = (half[k] - start) / speed;
        enter = std::max(enter, std::min(a, b));
        leave = std::min(leave, std::max(a, b));
        if (enter > leave) return k_no_hit;
    }
    return enter;
}

/// \brief The smallest `t >= 0` at which `o + d t` (unit `d`) lies within `radius` of `center`,
///   or `k_no_hit`.
double sphereHit(P const& o, P const& d, P const& center, double radius) {
    P const rel = o - center;
    double const c = dot(rel, rel) - (radius * radius);
    if (c <= 0.0) return 0.0;
    double const b = dot(rel, d);
    double const disc = (b * b) - c;
    if (disc < 0.0) return k_no_hit;
    double const t = -b - std::sqrt(disc);
    return t >= 0.0 ? t : k_no_hit;
}

/// \brief The smallest `t >= 0` at which `o + d t` (unit `d`) lies within `radius` of the segment
///   `a`-`b`, or `k_no_hit`.
double capsuleHit(P const& o, P const& d, P const& a, P const& b, double radius) {
    P const axis = b - a;
    double const length = magnitude(axis);
    if (length < 1e-9) return sphereHit(o, d, a, radius);
    P const w = axis * (1.0 / length);
    P const rel = o - a;
    double const along_o = dot(rel, w);
    P const radial_o = rel - w * along_o;
    if (along_o >= 0.0 && along_o <= length && dot(radial_o, radial_o) <= radius * radius) {
        return 0.0;
    }
    double best = std::min(sphereHit(o, d, a, radius), sphereHit(o, d, b, radius));
    double const along_d = dot(d, w);
    P const radial_d = d - w * along_d;
    double const qa = dot(radial_d, radial_d);
    if (qa > 1e-12) {
        double const qb = dot(radial_o, radial_d);
        double const qc = dot(radial_o, radial_o) - (radius * radius);
        double const disc = (qb * qb) - (qa * qc);
        if (disc >= 0.0) {
            double const t = (-qb - std::sqrt(disc)) / qa;
            double const s = along_o + (along_d * t);
            if (t >= 0.0 && s >= 0.0 && s <= length) best = std::min(best, t);
        }
    }
    return best;
}

/// \brief Whether `weapon` has a grip on `carrier`: a hold class and a trigger box or a rail.
bool holdsGun(weapon::WeaponType weapon, Category carrier) {
    return holdClass(carrier).has_value() && (weaponTriggerBox(weapon, carrier).has_value() ||
                                              weaponRail(weapon, carrier).has_value());
}

/// \brief The robot arm side holding the current slot's gun: +1 for the arm slot, -1 for the
///   large carrier, none otherwise.
std::optional<double> robotSide(Category carrier) {
    if (carrier == Category::k_arm) return 1.0;
    if (carrier == Category::k_large) return -1.0;
    return std::nullopt;
}

}  // namespace

ViewCover viewCoverOf(Vec3<Length> const& eye, double yaw_rad, double pitch_rad,
                      HeldViewSolids const& solids) {
    P const origin = mmOf(eye);
    P const forward = aimDirFromYawPitch(yaw_rad, pitch_rad);
    P const right{std::sin(yaw_rad), -std::cos(yaw_rad), 0.0};
    P const up = cross(right, forward);
    double const half_width = std::tan(k_view_cover_fov_deg * 0.5 * std::numbers::pi / 180.0);
    double const half_height = half_width * 9.0 / 16.0;
    double const range = k_view_cover_range_mm.numerical_value_in(mm);
    int covered = 0;
    int gun = 0;
    for (int j = 0; j < k_view_cover_rows; ++j) {
        double const y = (1.0 - (2.0 * (j + 0.5) / k_view_cover_rows)) * half_height;
        for (int i = 0; i < k_view_cover_columns; ++i) {
            double const x = ((2.0 * (i + 0.5) / k_view_cover_columns) - 1.0) * half_width;
            P const ray = normalized(forward + right * x + up * y);
            double gun_t = k_no_hit;
            for (WeaponBoxPose const& part : solids.gun) {
                gun_t = std::min(gun_t, boxHit(origin, ray, part));
            }
            double other_t = k_no_hit;
            for (ViewCapsule const& c : solids.capsules) {
                other_t = std::min(other_t, capsuleHit(origin, ray, mmOf(c.a), mmOf(c.b),
                                                       c.radius.numerical_value_in(mm)));
            }
            for (ViewSphere const& s : solids.spheres) {
                other_t = std::min(other_t, sphereHit(origin, ray, mmOf(s.center),
                                                      s.radius.numerical_value_in(mm)));
            }
            bool const gun_hit = gun_t <= range;
            bool const other_hit = other_t <= range;
            if (gun_hit || other_hit) ++covered;
            if (gun_hit && gun_t <= other_t) ++gun;
        }
    }
    double const total = static_cast<double>(k_view_cover_columns * k_view_cover_rows);
    return ViewCover{.cover = covered / total, .gun = gun / total};
}

HeldViewSolids heldViewSolidsOf(suit::SuitType suit, std::optional<WeaponBoxPose> const& gun,
                                weapon::WeaponType weapon, Category carrier,
                                HumanArmPoses const& arms,
                                std::optional<std::array<Vec3<Length>, 3>> const& robot) {
    HeldViewSolids solids;
    if (gun.has_value()) {
        WeaponPartPoses const parts = weaponPartPoses(*gun, weapon, 0.0, 0.0, 0.0, carrier);
        for (std::size_t i = 0; i < parts.count; ++i) {
            WeaponBoxPose part = parts.parts[i].pose;
            if (checkedShape(parts.parts[i].shape) != WeaponPartShape::k_box) {
                Length const radial = std::max(part.half_extents.x, part.half_extents.y);
                part.half_extents.x = radial;
                part.half_extents.y = radial;
            }
            solids.gun.push_back(part);
        }
    }
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    Length const upper = MilliMeterF64{std::max(p.upper_arm_radius.start, p.upper_arm_radius.end) +
                                       (p.inflation / 2)};
    Length const lower =
        MilliMeterF64{std::max(p.forearm_radius.start, p.forearm_radius.end) + (p.inflation / 2)};
    Length const palm = MilliMeterF64{suitHand(suit).palm_half.forward};
    for (HumanArmPose const* arm : {&arms.left, &arms.right}) {
        solids.capsules.push_back(
            ViewCapsule{.a = arm->shoulder, .b = arm->elbow, .radius = upper});
        solids.capsules.push_back(ViewCapsule{.a = arm->elbow, .b = arm->wrist, .radius = lower});
        solids.spheres.push_back(ViewSphere{.center = palmCenter(suit, *arm), .radius = palm});
    }
    if (robot.has_value()) {
        Length const radius = MilliMeterF64{k_utility_arm_segment_radius};
        solids.capsules.push_back(
            ViewCapsule{.a = (*robot)[0], .b = (*robot)[1], .radius = radius});
        solids.capsules.push_back(
            ViewCapsule{.a = (*robot)[1], .b = (*robot)[2], .radius = radius});
    }
    return solids;
}

HeldViewSolids heldViewSolids(PlayerState const& state) {
    suit::SuitType const suit = state.spawn.suit_type;
    WeaponAim const aim = weaponAimOf(state);
    auto const current = static_cast<InventorySlot>(state.live.slots.current);
    Category const carrier = carrierClass(suit, state.spawn.loadout.weapons, current);
    weapon::WeaponType const weapon =
        state.spawn.loadout.weapons[static_cast<std::size_t>(current)];
    WeaponBoxPose held{};
    std::optional<WeaponBoxPose> gun;
    bool const holding = holdsGun(weapon, carrier);
    if (holding) {
        held = firingWeaponPose(state, aim, current);
        gun = held;
    }
    std::optional<std::array<Vec3<Length>, 3>> robot;
    std::optional<double> const side = robotSide(carrier);
    if (holding && side.has_value()) robot = armReadyPose(state, aim, *side, weapon, 1.0).joint;
    return heldViewSolidsOf(suit, gun, weapon, carrier, settledHoldArms(state, aim, held), robot);
}

ViewCover viewCover(PlayerState const& state) {
    return viewCoverOf(eyePoint(state), yawFromQuantum(state.live.look.view_yaw),
                       pitchFromQuantum(state.live.look.view_pitch), heldViewSolids(state));
}

}  // namespace unbound
