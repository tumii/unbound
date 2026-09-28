// The clearance contract of physics/weapon_pose.hpp's firingWeaponPose (PLAN-weapon-muzzle-
// alignment, criterion 6): at level and upward aims no held weapon part enters its own suit's
// body, for every suit/weapon pair the loadout rule lets that suit carry. Each weapon part is
// sampled on a grid of at most 10 mm spacing, surface included; a sample must not lie strictly
// inside any posed body part (spheres; capsules, with cylinders taken as capsules of the same
// radius; boxes as oriented boxes).

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/pose/arm_pose.hpp"
#include "src/unbound/pose/body_pose.hpp"
#include "src/unbound/pose/weapon_motion.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"

namespace unbound {
namespace {

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr double k_sample_spacing_mm = 10.0;
constexpr int k_spin_steps = 24;

std::array<suit::SuitType, 3> const k_suits = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                               suit::SuitType::k_heavy};

struct P3 {
    double x;
    double y;
    double z;
};

P3 operator+(P3 a, P3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
P3 operator-(P3 a, P3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
P3 operator*(P3 a, double k) { return {a.x * k, a.y * k, a.z * k}; }
double dot3(P3 a, P3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
double length3(P3 a) { return std::sqrt(dot3(a, a)); }

P3 mmOf(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}
P3 dirOf(Vec3<double> const& v) { return {v.x, v.y, v.z}; }

/// Evenly spaced values over [-half, +half], endpoints included, at most `k_sample_spacing_mm`
/// apart.
std::vector<double> span1d(double half) {
    int const steps = std::max(1, static_cast<int>(std::ceil(2.0 * half / k_sample_spacing_mm)));
    std::vector<double> values;
    for (int i = 0; i <= steps; ++i) values.push_back(-half + 2.0 * half * i / steps);
    return values;
}

/// Sample points of one posed weapon part, surface included.
std::vector<P3> samples(WeaponPartPose const& part) {
    P3 const c = mmOf(part.pose.center);
    P3 const f = dirOf(part.pose.forward);
    P3 const r = dirOf(part.pose.right);
    P3 const u = dirOf(part.pose.up);
    double const hx = part.pose.half_extents.x.numerical_value_in(mm);
    double const hy = part.pose.half_extents.y.numerical_value_in(mm);
    double const hz = part.pose.half_extents.z.numerical_value_in(mm);
    std::vector<P3> points;
    std::vector<double> const zs = span1d(hz);
    if (part.shape == WeaponPartShape::k_box) {
        for (double const x : span1d(hx)) {
            for (double const y : span1d(hy)) {
                for (double const z : zs) points.push_back(c + r * x + u * y + f * z);
            }
        }
        return points;
    }
    double const radius = hx;
    int const rim = std::max(
        8, static_cast<int>(std::ceil(2.0 * std::numbers::pi * radius / k_sample_spacing_mm)));
    for (double const z : zs) {
        for (double const x : span1d(radius)) {
            for (double const y : span1d(radius)) {
                if (x * x + y * y <= radius * radius) points.push_back(c + r * x + u * y + f * z);
            }
        }
        for (int i = 0; i < rim; ++i) {
            double const a = 2.0 * std::numbers::pi * i / rim;
            points.push_back(c + r * (radius * std::cos(a)) + u * (radius * std::sin(a)) + f * z);
        }
    }
    return points;
}

/// Whether `p` lies strictly inside `part`, and how deep (mm) when it does.
std::optional<double> penetration(BodyPartPose const& part, P3 p) {
    P3 const a = mmOf(part.a);
    double const radius = part.radius.numerical_value_in(mm);
    switch (part.shape) {
        case BodyPartShape::k_sphere: {
            double const d = length3(p - a);
            if (d < radius) return radius - d;
            return std::nullopt;
        }
        case BodyPartShape::k_capsule:
        case BodyPartShape::k_cylinder: {
            P3 const b = mmOf(part.b);
            P3 const ab = b - a;
            double const len2 = dot3(ab, ab);
            double const t = len2 > 0.0 ? std::clamp(dot3(p - a, ab) / len2, 0.0, 1.0) : 0.0;
            double const d = length3(p - (a + ab * t));
            if (d < radius) return radius - d;
            return std::nullopt;
        }
        case BodyPartShape::k_box: {
            P3 const rel = p - mmOf(part.box.center);
            double const dx = part.box.half_extents.x.numerical_value_in(mm) -
                              std::abs(dot3(rel, dirOf(part.box.right)));
            double const dy = part.box.half_extents.y.numerical_value_in(mm) -
                              std::abs(dot3(rel, dirOf(part.box.up)));
            double const dz = part.box.half_extents.z.numerical_value_in(mm) -
                              std::abs(dot3(rel, dirOf(part.box.forward)));
            if (dx > 0.0 && dy > 0.0 && dz > 0.0) return std::min({dx, dy, dz});
            return std::nullopt;
        }
    }
    return std::nullopt;
}

/// A sphere bounding `part` (centre, radius, mm).
std::pair<P3, double> bound(BodyPartPose const& part) {
    double const radius = part.radius.numerical_value_in(mm);
    switch (part.shape) {
        case BodyPartShape::k_sphere:
            return {mmOf(part.a), radius};
        case BodyPartShape::k_capsule:
        case BodyPartShape::k_cylinder: {
            P3 const a = mmOf(part.a);
            P3 const b = mmOf(part.b);
            return {(a + b) * 0.5, length3(b - a) * 0.5 + radius};
        }
        case BodyPartShape::k_box:
            return {mmOf(part.box.center), length3(mmOf(part.box.half_extents))};
    }
    return {mmOf(part.a), radius};
}

/// The deepest penetration of any sample of the posed box `pose` of `weapon` (every spin) into
/// any part of `body`, with a description of where; nullopt when clear.
std::optional<std::pair<double, std::string>> deepestClash(WeaponBoxPose const& pose,
                                                           weapon::WeaponType weapon,
                                                           BodyPartPoses const& body) {
    std::optional<std::pair<double, std::string>> deepest;
    for (int spin_step = 0; spin_step < k_spin_steps; ++spin_step) {
        double const spin = 2.0 * std::numbers::pi * spin_step / k_spin_steps;
        WeaponPartPoses const parts = weaponPartPoses(pose, weapon, spin);
        for (std::size_t i = 0; i < parts.count; ++i) {
            WeaponPartPose const& part = parts.parts[i];
            P3 const part_center = mmOf(part.pose.center);
            double const part_bound = length3(mmOf(part.pose.half_extents));
            std::vector<P3> points;
            for (std::size_t j = 0; j < body.count; ++j) {
                auto const [body_center, body_bound] = bound(body.parts[j]);
                if (length3(part_center - body_center) >= part_bound + body_bound) continue;
                if (points.empty()) points = samples(part);
                for (P3 const& p : points) {
                    std::optional<double> const depth = penetration(body.parts[j], p);
                    if (!depth.has_value() || (deepest.has_value() && *depth <= deepest->first)) {
                        continue;
                    }
                    std::ostringstream where;
                    where << "weapon part " << i << " into body part " << j << " (kind "
                          << static_cast<int>(body.parts[j].kind) << ", side "
                          << static_cast<int>(body.parts[j].side) << "), spin step " << spin_step;
                    deepest = std::pair<double, std::string>{*depth, where.str()};
                }
            }
        }
    }
    return deepest;
}

/// Every weapon the contract covers in a numbered slot: its category fires from the hand or the
/// left shoulder, melee excluded.
std::vector<weapon::WeaponType> numberedSlotWeapons() {
    std::vector<weapon::WeaponType> weapons;
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        weapon::WeaponCategoryType const category = weapon::category(type);
        if (category == weapon::WeaponCategoryType::k_side_arm ||
            category == weapon::WeaponCategoryType::k_small ||
            category == weapon::WeaponCategoryType::k_medium ||
            category == weapon::WeaponCategoryType::k_large) {
            weapons.push_back(type);
        }
    }
    return weapons;
}

struct Held {
    weapon::WeaponType weapon;
    InventorySlot slot;
};

/// Whether `suit` may carry `held.weapon` in `held.slot` at all: the loadout rule
/// (`weaponFitsLoadout`) applied to an otherwise empty loadout of that suit.
bool suitMayCarry(suit::SuitType suit, Held held) {
    Loadout loadout;
    loadout.suit = suit;
    loadout.weapons.fill(weapon::WeaponType::k_none);
    return weaponFitsLoadout(loadout, held.slot, held.weapon);
}

PlayerState holding(suit::SuitType suit, Held held, double yaw_rad, double pitch_rad) {
    PlayerState state;
    state.suit_type = suit;
    state.loadout.weapons[static_cast<std::size_t>(held.slot)] = held.weapon;
    state.slots.current = static_cast<std::uint8_t>(held.slot);
    if (held.slot == InventorySlot::k_arm) state.arm.item = ArmItem::k_weapon;
    state.look.view_yaw = yawToQuantum(yaw_rad);
    state.look.view_pitch = pitchToQuantum(pitch_rad);
    return state;
}

TEST(FiringWeaponPoseClearanceTest, NoHeldWeaponEntersItsOwnBodyAtLevelAndUpwardAims) {
    std::vector<Held> held;
    for (weapon::WeaponType const w : numberedSlotWeapons()) {
        held.push_back(Held{w, InventorySlot::k_weapon_1});
    }
    held.push_back(Held{weapon::WeaponType::k_railgun, InventorySlot::k_arm});
    ASSERT_GT(held.size(), 10u);

    for (suit::SuitType const suit : k_suits) {
        for (Held const& h : held) {
            if (!suitMayCarry(suit, h)) continue;
            for (double const yaw_deg : {0.0, 125.0}) {
                for (double const pitch_deg : {0.0, 15.0, 30.0, 45.0}) {
                    for (double const distance_mm : {10'000.0, 1'000'000.0}) {
                        double const yaw = yaw_deg * std::numbers::pi / 180.0;
                        double const pitch = pitch_deg * std::numbers::pi / 180.0;
                        PlayerState const state = holding(suit, h, yaw, pitch);
                        Vec3<double> const view = aimDirFromYawPitch(yaw, pitch);
                        WeaponAim const aim =
                            weaponAim(state, eyePoint(state) + view * (distance_mm * mm), view);
                        WeaponBoxPose const pose = firingWeaponPose(state, aim, h.slot);
                        BodyPartPoses const body = bodyPartPoses(state, aim.frame);
                        std::optional<std::pair<double, std::string>> const clash =
                            deepestClash(pose, h.weapon, body);
                        EXPECT_FALSE(clash.has_value())
                            << suit::name(suit) << " " << weapon::name(h.weapon) << " yaw "
                            << yaw_deg << " pitch " << pitch_deg << " target " << distance_mm
                            << " mm: " << clash->second << ", " << clash->first << " mm deep";
                    }
                }
            }
        }
    }
}

TEST(ArmWeaponBoxPoseClearanceTest, GrappleLauncherDoesNotEnterItsOwnBodyAtLevelAim) {
    for (suit::SuitType const suit : k_suits) {
        for (double const yaw_deg : {0.0, 125.0}) {
            double const yaw = yaw_deg * std::numbers::pi / 180.0;
            PlayerState state;
            state.suit_type = suit;
            state.arm.item = ArmItem::k_grapple;
            state.look.view_yaw = yawToQuantum(yaw);
            Vec3<double> const view = aimDirFromYawPitch(yaw, 0.0);
            WeaponAim const aim = weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
            WeaponBoxPose const pose = armWeaponBoxPose(state, aim, k_now);
            BodyPartPoses const body = bodyPartPoses(state, aim.frame);
            std::optional<std::pair<double, std::string>> const clash =
                deepestClash(pose, weapon::WeaponType::k_none, body);
            EXPECT_FALSE(clash.has_value()) << suit::name(suit) << " yaw " << yaw_deg << ": "
                                            << clash->second << ", " << clash->first << " mm deep";
        }
    }
}

}  // namespace
}  // namespace unbound
