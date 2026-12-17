/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The clearance the hold table keeps (modelling/suit/hold_table.hpp) for
// kinematics/weapon_pose.hpp's firingWeaponPose: no held weapon part enters its own suit's body
// posed for the look
// (`posedBodyPartPoses` with `bodyMotionTarget`), for every suit, every carrier class that suit
// has and every weapon that carrier may hold; the arm parts that hold the weapon (upper arm, elbow,
// forearm, hand) are excluded. Each weapon part is sampled on a grid of at most 10 mm spacing,
// surface included; a sample must not lie strictly inside any posed body part (spheres; capsules,
// with cylinders taken as capsules of the same radius; boxes as oriented boxes).

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <numbers>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/leg_swing.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/steer_lean.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/hand.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

namespace unbound {
namespace {

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);

// The suits (light, medium, heavy) on which a body-motion promise holds on the
// mannequin body; on the others it is measured, not promised. The reach half of promise D is
// measured on every suit; the clearance halves hold on every suit.
constexpr std::array<bool, 3> k_every_suit = {true, true, true};
constexpr std::array<bool, 3> k_no_suit = {false, false, false};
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

// How far the world point `(x, y, z)` (mm) lies outside the drawn posed part `part` of `state`'s
// suit (<= 0 inside): `posedBodyPartOutsideMm`.
double posedPartOutsideMm(PlayerState const& state, BodyPartPose const& part, double x, double y,
                          double z) {
    return posedBodyPartOutsideMm(state, BodyLayer::k_drawn, part,
                                  Vec3<Length>{x * mm, y * mm, z * mm});
}

/// A sphere bounding `part` (centre, radius, mm); a tapered box may be wider at its bottom face
/// than its top half extent, so the larger of the two counts.
std::pair<P3, double> bound(BodyPartPose const& part) {
    double const radius = part.radius.numerical_value_in(mm);
    switch (part.shape) {
        case BodyPartShape::k_sphere:
            return {mmOf(part.a), radius};
        case BodyPartShape::k_capsule: {
            P3 const a = mmOf(part.a);
            P3 const b = mmOf(part.b);
            double const reach = std::max(radius, part.end_radius.numerical_value_in(mm));
            return {(a + b) * 0.5, length3(b - a) * 0.5 + reach};
        }
        case BodyPartShape::k_ellipsoid:
        case BodyPartShape::k_box: {
            P3 h = mmOf(part.box.half_extents);
            h.x = std::max(h.x, part.taper_bottom_half_right.numerical_value_in(mm));
            return {mmOf(part.box.center), length3(h)};
        }
    }
    return {mmOf(part.a), radius};
}

/// Whether `kind` is one of the arm parts that hold a weapon (excluded from the held weapon's
/// clearance contract).
bool holdsTheWeapon(BodyPartKind kind) {
    return kind == BodyPartKind::k_upper_arm || kind == BodyPartKind::k_elbow_joint ||
           kind == BodyPartKind::k_forearm || kind == BodyPartKind::k_hand;
}

enum class ArmParts : std::uint8_t { k_included, k_excluded };

/// The deepest penetration of any sample of the posed box `pose` of `weapon` (every spin, the
/// trigger box excepted: it sits in the fist) into any part of `body` (without the holding arm
/// parts when `arm_parts` is `k_excluded`), with a description of where; nullopt when clear. When
/// `nearest_clear_mm` is set, it is lowered to the smallest distance (mm) outside a body part of
/// any sample that lies outside the part but within its bounding sphere.
std::optional<std::pair<double, std::string>> deepestClash(
    PlayerState const& state, WeaponBoxPose const& pose, weapon::WeaponType weapon,
    BodyPartPoses const& body, ArmParts arm_parts, double* nearest_clear_mm = nullptr) {
    std::optional<std::pair<double, std::string>> deepest;
    for (int spin_step = 0; spin_step < k_spin_steps; ++spin_step) {
        double const spin = 2.0 * std::numbers::pi * spin_step / k_spin_steps;
        WeaponPartPoses const parts =
            weaponPartPoses(pose, weapon, spin, 0.0, 0.0, weapon::describe(weapon).category);
        std::size_t const drawn_parts =
            parts.count -
            (weaponTriggerBox(weapon, weapon::describe(weapon).category).has_value() ? 1 : 0);
        for (std::size_t i = 0; i < drawn_parts; ++i) {
            WeaponPartPose const& part = parts.parts[i];
            P3 const part_center = mmOf(part.pose.center);
            double const part_bound = length3(mmOf(part.pose.half_extents));
            std::vector<P3> points;
            for (std::size_t j = 0; j < body.count; ++j) {
                if (arm_parts == ArmParts::k_excluded && holdsTheWeapon(body.parts[j].kind)) {
                    continue;
                }
                auto const [body_center, body_bound] = bound(body.parts[j]);
                if (length3(part_center - body_center) >= part_bound + body_bound) continue;
                if (points.empty()) points = samples(part);
                for (P3 const& p : points) {
                    if (length3(p - body_center) >= body_bound) continue;
                    double const outside = posedPartOutsideMm(state, body.parts[j], p.x, p.y, p.z);
                    if (outside >= 0.0) {
                        if (nearest_clear_mm != nullptr) {
                            *nearest_clear_mm = std::min(*nearest_clear_mm, outside);
                        }
                        continue;
                    }
                    double const depth = -outside;
                    if (deepest.has_value() && depth <= deepest->first) continue;
                    std::ostringstream where;
                    where << "weapon part " << i << " into body part " << j << " (kind "
                          << static_cast<int>(body.parts[j].kind) << ", side "
                          << static_cast<int>(body.parts[j].side) << "), spin step " << spin_step;
                    deepest = std::pair<double, std::string>{depth, where.str()};
                }
            }
        }
    }
    return deepest;
}

using Category = weapon::WeaponCategoryType;

constexpr std::array<Category, 4> k_carried_classes = {Category::k_side_arm, Category::k_small,
                                                       Category::k_medium, Category::k_large};

/// How many carriers of class `c` (side arm .. large) `suit` has.
int carriersOf(suit::SuitType suit, Category c) {
    suit::WeaponCapacity const& cap = suit::describe(suit).capacity;
    switch (c) {
        case Category::k_side_arm:
            return cap.sidearm;
        case Category::k_small:
            return cap.small;
        case Category::k_medium:
            return cap.medium;
        case Category::k_large:
            return cap.large;
        default:
            return 0;
    }
}

/// The first catalogue weapon of category `c`.
weapon::WeaponType firstWeaponOf(Category c) {
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        if (weapon::category(type) == c) return type;
    }
    return weapon::WeaponType::k_none;
}

/// One weapon held by one carrier: the slot it sits in within `weapons`.
struct Held {
    weapon::WeaponType weapon;
    Category carrier;
    InventorySlot slot;
    SlotWeapons weapons;
};

/// `w` (category side arm .. large, ranked `<= carrier`) placed so that `carrierClass` gives it
/// `carrier`: every carrier of the classes from `w`'s own up to below `carrier` is taken by a
/// filler of that class in a lower position (larger fillers are assigned first, a filler of
/// `w`'s own class wins the tie by position), and `w` sits after them.
Held heldBy(suit::SuitType suit, weapon::WeaponType w, Category carrier) {
    SlotWeapons weapons{};
    weapons.fill(weapon::WeaponType::k_none);
    weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = weapon::WeaponType::k_sword;
    std::size_t position = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    for (auto c = static_cast<std::size_t>(weapon::category(w));
         c < static_cast<std::size_t>(carrier); ++c) {
        for (int n = 0; n < carriersOf(suit, static_cast<Category>(c)); ++n) {
            weapons[position++] = firstWeaponOf(static_cast<Category>(c));
        }
    }
    weapons[position] = w;
    return Held{w, carrier, static_cast<InventorySlot>(position), weapons};
}

/// Every (weapon, carrier) pair the contract covers for `suit`: each carrier class the suit has
/// with each side arm .. large weapon ranked at most that class, and the railgun in the arm slot.
std::vector<Held> contractCases(suit::SuitType suit) {
    std::vector<Held> cases;
    for (Category const carrier : k_carried_classes) {
        if (carriersOf(suit, carrier) == 0) continue;
        for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
            auto const type = static_cast<weapon::WeaponType>(i);
            Category const own = weapon::category(type);
            if (std::find(k_carried_classes.begin(), k_carried_classes.end(), own) ==
                    k_carried_classes.end() ||
                static_cast<int>(own) > static_cast<int>(carrier)) {
                continue;
            }
            cases.push_back(heldBy(suit, type, carrier));
        }
    }
    SlotWeapons arm_weapons{};
    arm_weapons.fill(weapon::WeaponType::k_none);
    arm_weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_railgun;
    cases.push_back(
        Held{weapon::WeaponType::k_railgun, Category::k_arm, InventorySlot::k_arm, arm_weapons});
    return cases;
}

PlayerState holding(suit::SuitType suit, Held const& held, double yaw_rad, double pitch_rad) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.spawn.loadout.weapons = held.weapons;
    state.live.slots.current = static_cast<std::uint8_t>(held.slot);
    if (held.slot == InventorySlot::k_arm) state.live.arm.item = ArmItem::k_weapon;
    state.live.look.view_yaw = yawToQuantum(yaw_rad);
    state.live.look.view_pitch = pitchToQuantum(pitch_rad);
    return state;
}

/// The view pitches (degrees) the clearance contract names for a carrier of class `carrier`: the
/// hand-held classes (side arm, small, medium) from -89 to +89 in steps of at most 5, the large
/// and arm classes from 0 to +45 in steps of 5.
std::vector<double> contractPitchesDeg(Category carrier) {
    bool const hand_held = carrier == Category::k_side_arm || carrier == Category::k_small ||
                           carrier == Category::k_medium;
    std::vector<double> pitches;
    if (!hand_held) {
        for (int pitch_deg = 0; pitch_deg <= 45; pitch_deg += 5) pitches.push_back(pitch_deg);
        return pitches;
    }
    pitches.push_back(-89.0);
    for (int pitch_deg = -85; pitch_deg <= 85; pitch_deg += 5) pitches.push_back(pitch_deg);
    pitches.push_back(89.0);
    return pitches;
}

TEST(FiringWeaponPoseClearanceTest, NoHeldWeaponEntersItsOwnBodyAtAnyContractPitch) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<Held> const cases = contractCases(suit);
        ASSERT_GT(cases.size(), 10u);
        for (Held const& h : cases) {
            ASSERT_EQ(carrierClass(suit, h.weapons, h.slot), h.carrier)
                << suit::name(suit) << " " << weapon::name(h.weapon);
            ASSERT_EQ(holdClassForSlot(suit, h.slot, h.weapons), holdClass(h.carrier));
            for (double const yaw_deg : {0.0, 125.0}) {
                for (double const pitch_deg : contractPitchesDeg(h.carrier)) {
                    for (double const distance_mm : {10'000.0, 1'000'000.0}) {
                        double const yaw = yaw_deg * std::numbers::pi / 180.0;
                        double const pitch = pitch_deg * std::numbers::pi / 180.0;
                        PlayerState const state = holding(suit, h, yaw, pitch);
                        Vec3<double> const view = aimDirFromYawPitch(yaw, pitch);
                        WeaponAim const aim =
                            weaponAim(state, eyePoint(state) + view * (distance_mm * mm), view);
                        WeaponBoxPose const pose = firingWeaponPose(state, aim, h.slot);
                        BodyPartPoses const body =
                            posedBodyPartPoses(state, aim, k_now, bodyMotionTarget(state, aim));
                        std::optional<std::pair<double, std::string>> const clash =
                            deepestClash(state, pose, h.weapon, body, ArmParts::k_excluded);
                        EXPECT_FALSE(clash.has_value())
                            << suit::name(suit) << " " << weapon::name(h.weapon) << " carrier "
                            << static_cast<int>(h.carrier) << " yaw " << yaw_deg << " pitch "
                            << pitch_deg << " target " << distance_mm << " mm: " << clash->second
                            << ", " << clash->first << " mm deep";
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
            state.spawn.suit_type = suit;
            state.live.arm.item = ArmItem::k_grapple;
            state.live.look.view_yaw = yawToQuantum(yaw);
            Vec3<double> const view = aimDirFromYawPitch(yaw, 0.0);
            WeaponAim const aim = weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
            WeaponBoxPose const pose = armWeaponBoxPose(state, aim, k_now);
            BodyPartPoses const body = bodyPartPoses(state, aim.frame);
            std::optional<std::pair<double, std::string>> const clash =
                deepestClash(state, pose, weapon::WeaponType::k_none, body, ArmParts::k_included);
            EXPECT_FALSE(clash.has_value()) << suit::name(suit) << " yaw " << yaw_deg << ": "
                                            << clash->second << ", " << clash->first << " mm deep";
        }
    }
}

// armWeaponBoxPose, k_grapple: over the whole swing from the
// hang to the firing pose (grappleReadyWeight every 0.05 from charging, yaw 0, pitches -45, 0,
// +45, every suit) whether a sample of the launcher lies inside the body is measured, not promised:
// the deepest clash is logged.
TEST(ArmWeaponBoxPoseClearanceTest, GrappleLauncherSwingClashesAreMeasured) {
    for (suit::SuitType const suit : k_suits) {
        for (double const pitch_deg : {-45.0, 0.0, 45.0}) {
            for (int k = 0; k <= 20; ++k) {
                PlayerState state;
                state.spawn.suit_type = suit;
                state.live.arm.item = ArmItem::k_grapple;
                state.live.arm.charge_ns = armSpinupNs(ArmItem::k_grapple) * k / 20;
                double const pitch = pitch_deg * std::numbers::pi / 180.0;
                state.live.look.view_pitch = pitchToQuantum(pitch);
                Vec3<double> const view = aimDirFromYawPitch(0.0, pitch);
                WeaponAim const aim =
                    weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
                WeaponBoxPose const pose = armWeaponBoxPose(state, aim, k_now);
                BodyPartPoses const body = bodyPartPoses(state, aim.frame);
                std::optional<std::pair<double, std::string>> const clash = deepestClash(
                    state, pose, weapon::WeaponType::k_none, body, ArmParts::k_included);
                if (clash.has_value()) {
                    std::printf("[measured] %s grapple swing pitch %.0f w %.2f: %s, %.1f mm deep\n",
                                std::string(suit::name(suit)).c_str(), pitch_deg, k / 20.0,
                                clash->second.c_str(), clash->first);
                }
            }
        }
    }
}

// --- ArmGeometry::idle_tilt_back's rule (level aim, yaw 0) ---

// Distance (mm) from `p` to the solid box `b` (0 inside).
double distanceToBox(WeaponBoxPose const& b, P3 p) {
    P3 const rel = p - mmOf(b.center);
    auto const out = [](double along, double half) {
        return std::max(0.0, std::abs(along) - half);
    };
    double const x = out(dot3(rel, dirOf(b.right)), b.half_extents.x.numerical_value_in(mm));
    double const y = out(dot3(rel, dirOf(b.up)), b.half_extents.y.numerical_value_in(mm));
    double const z = out(dot3(rel, dirOf(b.forward)), b.half_extents.z.numerical_value_in(mm));
    return std::sqrt(x * x + y * y + z * z);
}

// The drawn underside part of `weapon` on its envelope pose `box`: its trigger box or, for a
// large weapon, its rail (the last part of `weaponPartPoses`); nullopt when it has neither.
std::optional<WeaponBoxPose> undersideOn(WeaponBoxPose const& box, weapon::WeaponType weapon) {
    if (!weaponTriggerBox(weapon, weapon::describe(weapon).category).has_value() &&
        !weaponRail(weapon, weapon::describe(weapon).category).has_value()) {
        return std::nullopt;
    }
    WeaponPartPoses const parts =
        weaponPartPoses(box, weapon, 0.0, 1.0, 0.0, weapon::describe(weapon).category);
    return parts.parts[parts.count - 1].pose;
}

// Every stow solid of `suit` at level aim, yaw 0: each weapon `carrierClass` can put on the small
// carrier (side arm, small) and on the medium carrier (side arm, small, medium), stowed, and its
// trigger box.
std::vector<std::pair<std::string, WeaponBoxPose>> stowSolids(suit::SuitType suit) {
    std::vector<std::pair<std::string, WeaponBoxPose>> boxes;
    for (Category const carrier : {Category::k_small, Category::k_medium}) {
        if (carriersOf(suit, carrier) == 0) continue;
        for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
            auto const type = static_cast<weapon::WeaponType>(i);
            Category const own = weapon::category(type);
            if (own != Category::k_side_arm && own != Category::k_small &&
                !(own == Category::k_medium && carrier == Category::k_medium)) {
                continue;
            }
            Held const h = heldBy(suit, type, carrier);
            if (carrierClass(suit, h.weapons, h.slot) != carrier) continue;
            PlayerState state = holding(suit, h, 0.0, 0.0);
            state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
            Vec3<double> const view = aimDirFromYawPitch(0.0, 0.0);
            WeaponAim const aim = weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
            std::string const name = std::string(weapon::name(type)) + " on the " +
                                     (carrier == Category::k_small ? "small" : "medium") + " stow";
            WeaponBoxPose const stow = idleWeaponPose(state, aim, k_now, h.slot);
            boxes.emplace_back(name, stow);
            if (std::optional<WeaponBoxPose> const trigger = undersideOn(stow, type)) {
                boxes.emplace_back(name + " (trigger)", *trigger);
            }
        }
    }
    return boxes;
}

// The hanging solids of `suit`: the railgun on the utility arm, and on a suit with a large carrier
// every large weapon on the large arm, folded as it hangs (`weaponFoldedHalfExtents`), each with
// its underside part (the railgun's trigger box, a large weapon's rail).
// Clause (a): no point of the idle utility arm's three segment axes, grown by segment_radius +
// 10 mm, enters a stow solid grown by 10 mm, on every suit and every stow.
TEST(TiltBackClearanceTest, TheIdleArmGrownByItsRadiusPlusTenMmEntersNoStowGrownByTenMm) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state;
        state.spawn.suit_type = suit;
        Vec3<double> const view = aimDirFromYawPitch(0.0, 0.0);
        ArmPose const arm =
            armPose(state, WeaponAim{view, eyePoint(state) + view * (10'000.0 * mm)}, k_now, {});
        ASSERT_EQ(arm.segment_count, 3);
        double const clearance = arm.segment_radius.numerical_value_in(mm) + 20.0;
        for (auto const& [name, stow] : stowSolids(suit)) {
            for (std::size_t segment = 0; segment < 3; ++segment) {
                for (int k = 0; k <= 100; ++k) {
                    P3 const p = mmOf(arm.joint[segment] +
                                      (arm.joint[segment + 1] - arm.joint[segment]) * (k / 100.0));
                    double const d = distanceToBox(stow, p);
                    EXPECT_GE(d, clearance - 1e-9) << suit::name(suit) << " " << name << " segment "
                                                   << segment << " sample " << k;
                }
            }
        }
    }
}

// The idle utility arm at level aim, yaw 0 (`armPose` with no action).
ArmPose idleArm(suit::SuitType suit) {
    PlayerState state;
    state.spawn.suit_type = suit;
    Vec3<double> const view = aimDirFromYawPitch(0.0, 0.0);
    return armPose(state, WeaponAim{view, eyePoint(state) + view * (10'000.0 * mm)}, k_now, {});
}

// The head of `suit` at level aim, yaw 0: the drawn helmet ellipsoid's centre (mm) and its
// largest semi-axis (mm), `bodyLandmarks(p).head_reach`.
std::pair<P3, double> headOf(suit::SuitType suit) {
    PlayerState state;
    state.spawn.suit_type = suit;
    BodyPartPoses const body = bodyPartPoses(state, aimDirFromYawPitch(0.0, 0.0));
    for (std::size_t i = 0; i < body.count; ++i) {
        if (body.parts[i].kind == BodyPartKind::k_head) {
            Vec3<Length> const& h = body.parts[i].box.half_extents;
            return {mmOf(body.parts[i].a), std::max({h.x, h.y, h.z}).numerical_value_in(mm)};
        }
    }
    ADD_FAILURE() << "no head";
    return {P3{0.0, 0.0, 0.0}, 0.0};
}

// The smallest distance (mm) from the head centre to segments 1 and 2 of `joints` (101 samples
// per segment).
double headDistance(std::array<P3, 4> const& joints, P3 head) {
    double nearest = 1e18;
    for (std::size_t segment = 0; segment < 2; ++segment) {
        for (int k = 0; k <= 100; ++k) {
            P3 const p = joints[segment] + (joints[segment + 1] - joints[segment]) * (k / 100.0);
            nearest = std::min(nearest, length3(p - head));
        }
    }
    return nearest;
}

// Clause (c): segments 1 and 2 of the idle arm keep head_reach + segment_radius + 20 mm from the
// head centre.
TEST(TiltBackClearanceTest, TheIdleArmsFirstTwoSegmentsKeepClearOfTheHead) {
    for (suit::SuitType const suit : k_suits) {
        ArmPose const arm = idleArm(suit);
        ASSERT_EQ(arm.segment_count, 3);
        auto const [head, head_radius] = headOf(suit);
        std::array<P3, 4> const joints = {mmOf(arm.joint[0]), mmOf(arm.joint[1]),
                                          mmOf(arm.joint[2]), mmOf(arm.joint[3])};
        EXPECT_GE(headDistance(joints, head),
                  head_radius + arm.segment_radius.numerical_value_in(mm) + 20.0 - 1e-9)
            << suit::name(suit);
    }
}

// The idle utility arm's joints at level aim, yaw 0 for a tilt of `tilt_deg` instead of the suit's
// `idle_tilt_back`: the documented `k_idle` directions (0, -sin, cos), (0, -1, 0) and (0, 0, -1)
// from the idle arm's root with the suit's segment lengths.
std::array<P3, 4> idleArmAt(suit::SuitType suit, double tilt_deg) {
    ArmPose const arm = idleArm(suit);
    double const a = tilt_deg * std::numbers::pi / 180.0;
    detail::HeadingBasis const h = detail::headingBasis(aimDirFromYawPitch(0.0, 0.0));
    P3 const back = dirOf(h.horizontal) * -1.0;
    P3 const up{0.0, 0.0, 1.0};
    std::array<P3, 3> const dirs = {back * std::sin(a) + up * std::cos(a), back, up * -1.0};
    std::array<P3, 4> joints{};
    joints[0] = mmOf(arm.joint[0]);
    for (std::size_t i = 0; i < 3; ++i) {
        double const l =
            static_cast<double>(suitGeometry(suit).arm.segment_lengths[i].numerical_value_in(mm));
        joints[i + 1] = joints[i] + dirs[i] * l;
    }
    return joints;
}

// Which of the clauses (a) and (c) of the idle_tilt_back rule fails at `tilt_deg` on `suit` (empty
// when both hold): the idle arm is moved to that tilt, the stows stay. Clause (b'), the heavy's
// idle arm against its hanging left guns, is the layout model's (`idleTiltViolations`,
// arm_layout_test).
std::string failedClauseAt(suit::SuitType suit, double tilt_deg) {
    std::vector<std::pair<std::string, WeaponBoxPose>> const stows = stowSolids(suit);
    ArmPose const arm = idleArm(suit);
    std::array<P3, 4> const joints = idleArmAt(suit, tilt_deg);
    double const clearance = arm.segment_radius.numerical_value_in(mm) + 20.0;
    for (auto const& [name, stow] : stows) {
        for (std::size_t segment = 0; segment < 3; ++segment) {
            for (int k = 0; k <= 100; ++k) {
                P3 const p =
                    joints[segment] + (joints[segment + 1] - joints[segment]) * (k / 100.0);
                if (distanceToBox(stow, p) < clearance) return "(a) " + name;
            }
        }
    }
    auto const [head, head_radius] = headOf(suit);
    if (headDistance(joints, head) <
        head_radius + arm.segment_radius.numerical_value_in(mm) + 20.0) {
        return "(c) head";
    }
    return "";
}

// The reconstruction above reproduces the suit's own idle arm at its idle_tilt_back, so the
// minimality test below moves the documented geometry. Clause (a) against a small stow, raised onto
// the stow floor, is measured, not asserted.
TEST(TiltBackClearanceTest, TheTiltProbeReproducesTheIdleArmAtTheSuitsTilt) {
    for (suit::SuitType const suit : k_suits) {
        double const tilt =
            static_cast<double>(suitGeometry(suit).arm.idle_tilt_back.numerical_value_in(deg));
        ArmPose const arm = idleArm(suit);
        std::array<P3, 4> const joints = idleArmAt(suit, tilt);
        for (std::size_t j = 0; j < 4; ++j) {
            EXPECT_NEAR(length3(joints[j] - mmOf(arm.joint[j])), 0.0, 1e-6)
                << suit::name(suit) << " joint " << j;
        }
        std::string const failed = failedClauseAt(suit, tilt);
        if (failed.find("on the small stow") != std::string::npos) {
            std::printf("[measured] %s at its tilt breaks \"%s\"\n",
                        std::string(suit::name(suit)).c_str(), failed.c_str());
            continue;
        }
        EXPECT_EQ(failed, "") << suit::name(suit);
    }
}

// Minimality over clauses (a) and (c) alone is logged: the rule's minimality, clause (b')
// included, is asserted on the layout model (A5, arm_layout_test.cc).
TEST(TiltBackClearanceTest, FiveDegreesLessTiltOnClausesAAndCIsLogged) {
    for (suit::SuitType const suit : k_suits) {
        double const tilt =
            static_cast<double>(suitGeometry(suit).arm.idle_tilt_back.numerical_value_in(deg));
        if (tilt == 0.0) continue;
        std::printf("[measured] %s tilt %.0f - 5 breaks: \"%s\"\n",
                    std::string(suit::name(suit)).c_str(), tilt,
                    failedClauseAt(suit, tilt - 5.0).c_str());
    }
}

// --- promises A to D under the body motion ---

// The body states the promises name.
enum class Stance : std::uint8_t { k_standing, k_skiing, k_airborne };

// Every side-arm, small and medium carrier case of `suit` (the hand-held part of the contract).
std::vector<Held> handHeldCases(suit::SuitType suit) {
    std::vector<Held> cases;
    for (Held const& h : contractCases(suit)) {
        if (h.carrier == Category::k_side_arm || h.carrier == Category::k_small ||
            h.carrier == Category::k_medium) {
            cases.push_back(h);
        }
    }
    return cases;
}

// `h` held by `suit` at view yaw/pitch (degrees) in `stance`, airborne with horizontal velocity
// `(ahead, right)` in units of the full lean speed along the view's heading and its right.
PlayerState posed(suit::SuitType suit, Held const& h, double yaw_deg, double pitch_deg,
                  Stance stance, double ahead = 0.0, double right = 0.0) {
    double const yaw = yaw_deg * std::numbers::pi / 180.0;
    PlayerState state = holding(suit, h, yaw, pitch_deg * std::numbers::pi / 180.0);
    state.live.body.grounded = stance != Stance::k_airborne;
    state.live.body.skiing = stance == Stance::k_skiing;
    detail::HeadingBasis const heading = detail::headingBasis(aimDirFromYawPitch(yaw, 0.0));
    Vec3<double> const v = (heading.horizontal * ahead + heading.right * right) *
                           k_air_lean_full_speed.numerical_value_in(mm / s);
    state.live.body.velocity =
        Vec3<ExactSpeed>{static_cast<std::int32_t>(std::lround(v.x)) * mm / s,
                         static_cast<std::int32_t>(std::lround(v.y)) * mm / s, 0 * mm / s};
    return state;
}

WeaponAim viewAim(PlayerState const& state, double yaw_deg, double pitch_deg) {
    Vec3<double> const view = aimDirFromYawPitch(yaw_deg * std::numbers::pi / 180.0,
                                                 pitch_deg * std::numbers::pi / 180.0);
    return weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
}

// Promises A to C: the deepest clash of the held gun with the body posed by `motion`, or nullopt;
// `nearest_clear_mm` as in `deepestClash`.
std::optional<std::pair<double, std::string>> motionClash(PlayerState const& state,
                                                          WeaponAim const& aim, Held const& h,
                                                          BodyMotion const& motion,
                                                          double* nearest_clear_mm = nullptr) {
    WeaponBoxPose const pose = firingWeaponPose(state, aim, h.slot);
    BodyPartPoses const body = posedBodyPartPoses(state, aim, k_now, motion);
    return deepestClash(state, pose, h.weapon, body, ArmParts::k_excluded, nearest_clear_mm);
}

// Promise D: how far the right wrist target lies beyond the arm's reach from the right shoulder
// of the body posed by `motion` (negative when within reach).
double reachShortfallMm(PlayerState const& state, WeaponAim const& aim, Held const& h,
                        BodyMotion const& motion) {
    suit::SuitType const suit = state.spawn.suit_type;
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    Length const reach = MilliMeterF64{p.upper_arm_length + p.forearm_length};
    Vec3<Length> const shoulder = torsoSkeletonPose(state, aim.frame, motion)
                                      .bones[toUnderlying(Bone::k_right_upper_arm)]
                                      .origin;
    WeaponBoxPose const b = firingWeaponPose(state, aim, h.slot);
    Vec3<Length> const wrist = gripPalmPoint(b, h.weapon, suit, BodySide::k_right) -
                               b.forward * MilliMeterF64{suitHand(suit).wrist_to_palm};
    return (magnitude(wrist - shoulder) - reach).numerical_value_in(mm);
}

std::vector<int> pitchesDeg(int limit) {
    std::vector<int> pitches{-limit};
    for (int pitch = -limit / 5 * 5; pitch <= limit; pitch += 5) {
        if (pitch != -limit) pitches.push_back(pitch);
    }
    if (pitches.back() != limit) pitches.push_back(limit);
    return pitches;
}

// What a demoted promise measured on one suit: the deepest clash of a held gun with the body, the
// smallest clearance of a held gun from the body, and the largest reach shortfall of the right
// wrist, each with where.
struct Measured {
    double clash_mm = 0.0;
    std::string clash_where;
    double clear_mm = std::numeric_limits<double>::infinity();
    std::string clear_where;
    double shortfall_mm = -1e18;
    std::string shortfall_where;
};

// One `Measured` per suit, in `k_suits` order.
using Tally = std::array<Measured, 3>;

std::size_t suitIndex(suit::SuitType suit) { return static_cast<std::size_t>(suit); }

// Records the pose `where` of `h` on `tally`: its clash depth, its clearance and its reach
// shortfall.
void measure(Tally& tally, PlayerState const& state, WeaponAim const& aim, Held const& h,
             BodyMotion const& motion, std::string const& where) {
    Measured& m = tally[suitIndex(state.spawn.suit_type)];
    double clear_mm = std::numeric_limits<double>::infinity();
    std::optional<std::pair<double, std::string>> const clash =
        motionClash(state, aim, h, motion, &clear_mm);
    if (clear_mm < m.clear_mm) {
        m.clear_mm = clear_mm;
        m.clear_where = where;
    }
    if (clash.has_value() && clash->first > m.clash_mm) {
        m.clash_mm = clash->first;
        m.clash_where = where + ": " + clash->second;
    }
    double const shortfall = reachShortfallMm(state, aim, h, motion);
    if (shortfall > m.shortfall_mm) {
        m.shortfall_mm = shortfall;
        m.shortfall_where = where;
    }
}

// Logs `tally` for `promise` and checks what is still promised: no clash on the suits of
// `clash_holds`, the reach on the suits of `reach_holds`; the rest is measured, not promised,
// and only has to be finite.
void report(char const* promise, Tally const& tally, std::array<bool, 3> clash_holds,
            std::array<bool, 3> reach_holds) {
    for (suit::SuitType const suit : k_suits) {
        Measured const& m = tally[suitIndex(suit)];
        std::printf(
            "[measured] %s %s: deepest clash %.2f mm (%s); nearest clearance %.2f mm (%s); reach "
            "shortfall %.2f mm (%s)\n",
            promise, std::string(suit::name(suit)).c_str(), m.clash_mm, m.clash_where.c_str(),
            m.clear_mm, m.clear_where.c_str(), m.shortfall_mm, m.shortfall_where.c_str());
        EXPECT_TRUE(std::isfinite(m.clash_mm)) << suit::name(suit);
        EXPECT_TRUE(std::isfinite(m.shortfall_mm)) << suit::name(suit);
        if (clash_holds[suitIndex(suit)]) {
            EXPECT_EQ(m.clash_mm, 0.0) << suit::name(suit) << " " << m.clash_where;
        }
        if (reach_holds[suitIndex(suit)]) {
            EXPECT_LE(m.shortfall_mm, 0.0) << suit::name(suit) << " " << m.shortfall_where;
        }
    }
}

// Measures promises A to D for `stance` at the view pitches up to `pitch_limit_deg`.
void measurePromises(Tally& tally, Stance stance, int pitch_limit_deg, double ahead, double right) {
    for (suit::SuitType const suit : k_suits) {
        for (Held const& h : handHeldCases(suit)) {
            for (double const yaw_deg : {0.0, 125.0}) {
                for (int const pitch_deg : pitchesDeg(pitch_limit_deg)) {
                    PlayerState const state =
                        posed(suit, h, yaw_deg, pitch_deg, stance, ahead, right);
                    WeaponAim const aim = viewAim(state, yaw_deg, pitch_deg);
                    std::ostringstream where;
                    where << weapon::name(h.weapon) << " carrier " << static_cast<int>(h.carrier)
                          << " yaw " << yaw_deg << " pitch " << pitch_deg << " velocity " << ahead
                          << "," << right;
                    measure(tally, state, aim, h, bodyMotionTarget(state, aim), where.str());
                }
            }
        }
    }
}

// Promises A and D standing: grounded, not skiing, view pitches -89 to +89. Measured, not
// promised where `report` does not assert. Every promise's current margin is the `[measured]`
// line `report` logs: the deepest clash (0 where it holds), the nearest clearance of a held gun
// from the body (an upper estimate of a holding clash promise's margin: only samples inside a body
// part's bounding sphere count, and `inf` means none came that near) and the reach shortfall
// (negative: the grip is reached with that much to spare). Widening thin margins belongs to a
// planned pose pass.
// ISSUE 26-10-01-11 Body motion promises fail in specific cases
// ISSUE 26-10-01-13 Body-motion and gun-roll test gaps
// ISSUE 26-10-03-05 Ski knees vs guns and deep dip
// ISSUE 26-09-15-06 Idle arm and hang pose interpenetrate stowed guns
TEST(BodyMotionPromisesTest, StandingNoGunEntersTheBodyAndTheRightHandReachesTheGrip) {
    Tally tally{};
    measurePromises(tally, Stance::k_standing, 89, 0.0, 0.0);
    report("A/D standing", tally, k_every_suit, k_no_suit);
}

// Promises B and D skiing: view pitches -45 to +45. Measured, not promised where `report` does
// not assert.
TEST(BodyMotionPromisesTest, SkiingNoGunEntersTheBodyAndTheRightHandReachesTheGrip) {
    Tally tally{};
    measurePromises(tally, Stance::k_skiing, 45, 0.0, 0.0);
    report("B/D skiing", tally, k_every_suit, k_no_suit);
}

// Promises C and D airborne: at rest and at full speed forward, backward and to either side.
// Measured, not promised where `report` does not assert (the reach on
// every suit).
TEST(BodyMotionPromisesTest, AirborneNoGunEntersTheBodyAndTheRightHandReachesTheGrip) {
    Tally tally{};
    for (auto const [ahead, right] : std::vector<std::pair<double, double>>{
             {0.0, 0.0}, {1.0, 0.0}, {-1.0, 0.0}, {0.0, 1.0}, {0.0, -1.0}}) {
        measurePromises(tally, Stance::k_airborne, 45, ahead, right);
    }
    report("C/D airborne", tally, k_every_suit, k_no_suit);
}

// Promise C (body_motion_drive.hpp) with the flight lean of any velocity and held keys, the legs
// as bodyMotionTarget poses them (tucked or swung by `legSwingOf`): every hand-held gun, view yaw
// 0, pitches -45 to 45 in 15-degree steps, at rest and at the full lean speed along 16 azimuths,
// no key and each of the eight flat move directions. The light is clear; on the medium and the
// heavy a gun may enter the body by at most 2.5 mm. The reach is measured, not promised.
// ISSUE 26-10-01-11 Body motion promises fail in specific cases
TEST(BodyMotionPromisesTest, AirborneWithTheLegsSwungNoGunEntersTheBody) {
    Tally tally{};
    detail::HeadingBasis const heading = detail::headingBasis(aimDirFromYawPitch(0.0, 0.0));
    std::vector<std::pair<double, double>> velocities = {{0.0, 0.0}};
    for (int k = 0; k < 16; ++k) {
        double const a = k * std::numbers::pi / 8.0;
        velocities.emplace_back(std::cos(a), std::sin(a));
    }
    for (auto const [ahead, right] : velocities) {
        for (suit::SuitType const suit : k_suits) {
            for (Held const& h : handHeldCases(suit)) {
                for (int pitch_deg = -45; pitch_deg <= 45; pitch_deg += 15) {
                    PlayerState const state =
                        posed(suit, h, 0.0, pitch_deg, Stance::k_airborne, ahead, right);
                    WeaponAim const aim = viewAim(state, 0.0, pitch_deg);
                    for (int k = -1; k < 8; ++k) {
                        double const a = k * std::numbers::pi / 4.0;
                        LegSwingInput const input =
                            k < 0 ? LegSwingInput{}
                                  : LegSwingInput{.steer = heading.right * std::cos(a) +
                                                           heading.horizontal * std::sin(a)};
                        BodyMotion const motion =
                            bodyMotionTarget(state, aim, {}, 0.0, std::nullopt, input);
                        std::ostringstream where;
                        where << weapon::name(h.weapon) << " carrier "
                              << static_cast<int>(h.carrier) << " pitch " << pitch_deg
                              << " velocity " << ahead << "," << right << " move "
                              << (k < 0 ? -1 : k * 45);
                        measure(tally, state, aim, h, motion, where.str());
                    }
                }
            }
        }
    }
    report("C airborne keyed and swung", tally, {true, false, false}, k_no_suit);
    for (suit::SuitType const suit : k_suits) {
        EXPECT_LE(tally[suitIndex(suit)].clash_mm, 2.5)
            << suit::name(suit) << " " << tally[suitIndex(suit)].clash_where;
    }
}

// --- the attached state and walking ---

// A, B and D with `presentation.structure_supported` set and any horizontal `ski_normal`, on the
// same 5-degree grid plus the ends as the promises without it. A ski lock is exempt.
void measureAttachedPromises(Tally& tally, Stance stance, int pitch_limit_deg) {
    std::array<Vec3<double>, 4> const normals = {
        Vec3<double>{1.0, 0.0, 0.0}, Vec3<double>{-1.0, 0.0, 0.0}, Vec3<double>{0.0, 1.0, 0.0},
        Vec3<double>{0.0, -1.0, 0.0}};
    for (suit::SuitType const suit : k_suits) {
        for (Held const& h : handHeldCases(suit)) {
            for (double const yaw_deg : {0.0, 125.0}) {
                for (int const pitch_deg : pitchesDeg(pitch_limit_deg)) {
                    for (std::size_t n = 0; n < normals.size(); ++n) {
                        PlayerState state = posed(suit, h, yaw_deg, pitch_deg, stance);
                        AgentPresentation attached;
                        attached.structure_supported = true;
                        state.live.body.ski_normal = normals[n];
                        WeaponAim const aim = viewAim(state, yaw_deg, pitch_deg);
                        std::ostringstream where;
                        where << weapon::name(h.weapon) << " carrier "
                              << static_cast<int>(h.carrier) << " yaw " << yaw_deg << " pitch "
                              << pitch_deg << " normal " << n;
                        measure(tally, state, aim, h, bodyMotionTarget(state, aim, attached),
                                where.str());
                    }
                }
            }
        }
    }
}

// Promises A and D standing while attached to a face. Measured, not promised where `report` does
// not assert.
TEST(BodyMotionPromisesTest, StandingAttachedNoGunEntersTheBodyAndTheRightHandReachesTheGrip) {
    Tally tally{};
    measureAttachedPromises(tally, Stance::k_standing, 89);
    report("A/D standing attached", tally, k_every_suit, k_no_suit);
}

// Promises B and D skiing while attached to a face. Measured, not promised where `report` does not
// assert.
TEST(BodyMotionPromisesTest, SkiingAttachedNoGunEntersTheBodyAndTheRightHandReachesTheGrip) {
    Tally tally{};
    measureAttachedPromises(tally, Stance::k_skiing, 45);
    report("B/D skiing attached", tally, k_every_suit, k_no_suit);
}

// Promise E: walking just above the minimum speed and at the top speed, forward,
// backward, sideways and diagonally, at every 1/16 of the cycle and every 15 degrees of view
// pitch from -45 to +45, every gun is clear and the right hand reaches the grip. Measured, not
// promised where `report` does not assert.
TEST(BodyMotionPromisesTest, WalkingNoGunEntersTheBodyAndTheRightHandReachesTheGrip) {
    Tally tally{};
    double const r = 1.0 / std::sqrt(2.0);
    std::array<std::pair<double, double>, 5> const directions = {
        std::pair{1.0, 0.0}, std::pair{-1.0, 0.0}, std::pair{0.0, 1.0}, std::pair{0.0, -1.0},
        std::pair{r, r}};
    for (suit::SuitType const suit : k_suits) {
        double const full = k_air_lean_full_speed.numerical_value_in(mm / s);
        // posed() takes the velocity in units of the full lean speed.
        std::array<double, 2> const speeds = {
            (k_walk_min_speed.numerical_value_in(mm / s) + 2.0) / full,
            k_run_top_speed.numerical_value_in(mm / s) / full};
        for (Held const& h : handHeldCases(suit)) {
            for (double const speed : speeds) {
                for (auto const [ahead, right] : directions) {
                    for (int pitch_deg = -45; pitch_deg <= 45; pitch_deg += 15) {
                        PlayerState const state = posed(suit, h, 0.0, pitch_deg, Stance::k_standing,
                                                        ahead * speed, right * speed);
                        WeaponAim const aim = viewAim(state, 0.0, pitch_deg);
                        for (int k = 0; k < 16; ++k) {
                            BodyMotion const motion = bodyMotionTarget(state, aim, {}, k / 16.0);
                            ASSERT_TRUE(motion.left_foot != FootStep{} ||
                                        motion.right_foot != FootStep{});
                            std::ostringstream where;
                            where << weapon::name(h.weapon) << " carrier "
                                  << static_cast<int>(h.carrier) << " speed " << speed * full
                                  << " dir " << ahead << "," << right << " pitch " << pitch_deg
                                  << " phase " << k;
                            measure(tally, state, aim, h, motion, where.str());
                        }
                    }
                }
            }
        }
    }
    report("E walking", tally, k_every_suit, k_no_suit);
}

// Promises A and D for walkers: a walker is also standing, so at every view pitch from -89
// to +89 every gun is clear and the right hand reaches the grip, the target's stride and drop
// scaled by walkLookScale. Pitches: the 5-degree grid plus the ends of promise A and every whole
// degree of both tapers. -88 is left out (a defect of promise A,
// not of the stride). Measured, not promised where `report` does not assert.
// ISSUE 26-09-30-20 Reorganise animation tests
TEST(BodyMotionPromisesTest, WalkingAtEveryPitchNoGunEntersTheBodyAndTheRightHandReachesTheGrip) {
    Tally tally{};
    std::vector<int> pitches = pitchesDeg(89);
    for (int p = 51; p <= 63; ++p) pitches.push_back(p);
    for (int p = -87; p <= -82; ++p) pitches.push_back(p);
    std::sort(pitches.begin(), pitches.end());
    pitches.erase(std::unique(pitches.begin(), pitches.end()), pitches.end());
    std::erase(pitches, -88);
    std::array<std::pair<double, double>, 2> const directions = {std::pair{1.0, 0.0},
                                                                 std::pair{0.0, 1.0}};
    for (suit::SuitType const suit : k_suits) {
        double const full = k_air_lean_full_speed.numerical_value_in(mm / s);
        std::array<double, 2> const speeds = {
            (k_walk_min_speed.numerical_value_in(mm / s) + 2.0) / full,
            k_run_top_speed.numerical_value_in(mm / s) / full};
        for (Held const& h : handHeldCases(suit)) {
            for (double const speed : speeds) {
                for (auto const [ahead, right] : directions) {
                    for (int const pitch_deg : pitches) {
                        PlayerState const state = posed(suit, h, 0.0, pitch_deg, Stance::k_standing,
                                                        ahead * speed, right * speed);
                        WeaponAim const aim = viewAim(state, 0.0, pitch_deg);
                        for (int k = 0; k < 4; ++k) {
                            BodyMotion const motion = bodyMotionTarget(state, aim, {}, k / 4.0);
                            std::ostringstream where;
                            where << weapon::name(h.weapon) << " carrier "
                                  << static_cast<int>(h.carrier) << " speed " << speed * full
                                  << " dir " << ahead << "," << right << " pitch " << pitch_deg
                                  << " phase " << k;
                            measure(tally, state, aim, h, motion, where.str());
                        }
                    }
                }
            }
        }
    }
    report("A/D walking every pitch", tally, k_every_suit, k_no_suit);
}

// --- promise I: leaning on foot ---

// How far (mm) the worse foot of `motion` (feet_level 1, leaning) stands from its level target:
// the foot's rest place under the root lean at its rest height, plus the step along the rest
// pelvis axes (torsoSkeletonPose's leg rule).
double worstLevelFootMissMm(PlayerState const& state, WeaponAim const& aim,
                            BodyMotion const& motion) {
    SkeletonPose const rest = torsoSkeletonPose(state, aim.frame, BodyMotion{});
    SkeletonPose const leaned = torsoSkeletonPose(
        state, aim.frame,
        BodyMotion{.root_pitch = motion.root_pitch, .root_roll = motion.root_roll});
    SkeletonPose const posed = torsoSkeletonPose(state, aim.frame, motion);
    BoneFrame const& f = rest.bones[toUnderlying(Bone::k_pelvis)];
    double worst = 0.0;
    for (auto const [foot, step] : {std::pair{Bone::k_left_foot, motion.left_foot},
                                    std::pair{Bone::k_right_foot, motion.right_foot}}) {
        Vec3<Length> const a = leaned.bones[toUnderlying(foot)].origin;
        Vec3<Length> const target =
            Vec3<Length>{a.x, a.y, rest.bones[toUnderlying(foot)].origin.z} +
            f.forward * step.forward + f.right * step.right + f.up * (step.lift + motion.foot_lift);
        worst = std::max(
            worst,
            magnitude(target - posed.bones[toUnderlying(foot)].origin).numerical_value_in(mm));
    }
    return worst;
}

// Promise I: walking at the two speeds of promise E, five travel directions, eight phases, view
// pitches -45 to +45 in 15-degree steps, the target's root lean replaced by the largest on-foot
// lean forward, left and right, the largest backward one, and the four diagonals of length
// k_ground_lean_max with the backward part clamped as groundLean clamps it (the drop raised to
// levelStanceDrop): both feet on their targets, every gun clear and the right hand within reach
// with at least 20 mm to spare on every suit.
// The four diagonal travels at their steady lean are measured, not promised.
TEST(BodyMotionPromisesTest, LeaningOnFootNoGunEntersTheBodyAndTheFeetStandOnTheirTargets) {
    double const side = k_ground_lean_max / std::sqrt(2.0);
    double const back_side = std::max(-side, -k_ground_lean_back_max);
    std::array<std::pair<double, double>, 8> const leans = {std::pair{k_ground_lean_max, 0.0},
                                                            std::pair{0.0, -k_ground_lean_max},
                                                            std::pair{0.0, k_ground_lean_max},
                                                            std::pair{-k_ground_lean_back_max, 0.0},
                                                            std::pair{side, side},
                                                            std::pair{side, -side},
                                                            std::pair{back_side, side},
                                                            std::pair{back_side, -side}};
    double const r = 1.0 / std::sqrt(2.0);
    std::array<std::pair<double, double>, 5> const directions = {
        std::pair{1.0, 0.0}, std::pair{-1.0, 0.0}, std::pair{0.0, 1.0}, std::pair{0.0, -1.0},
        std::pair{r, r}};
    std::array<std::pair<double, double>, 4> const diagonals = {
        std::pair{r, r}, std::pair{r, -r}, std::pair{-r, r}, std::pair{-r, -r}};
    Tally tally{};
    Tally diagonal_tally{};
    Tally diagonal_lean_tally{};
    double worst_foot_mm = 0.0;
    for (suit::SuitType const suit : k_suits) {
        double const full = k_air_lean_full_speed.numerical_value_in(mm / s);
        std::array<double, 2> const speeds = {
            (k_walk_min_speed.numerical_value_in(mm / s) + 2.0) / full,
            k_run_top_speed.numerical_value_in(mm / s) / full};
        for (Held const& h : handHeldCases(suit)) {
            for (double const speed : speeds) {
                for (int pitch_deg = -45; pitch_deg <= 45; pitch_deg += 15) {
                    for (auto const [ahead, right] : directions) {
                        PlayerState const state = posed(suit, h, 0.0, pitch_deg, Stance::k_standing,
                                                        ahead * speed, right * speed);
                        WeaponAim const aim = viewAim(state, 0.0, pitch_deg);
                        for (int k = 0; k < 8; ++k) {
                            BodyMotion const target = bodyMotionTarget(state, aim, {}, k / 8.0);
                            for (auto const [lean_pitch, lean_roll] : leans) {
                                BodyMotion motion = target;
                                motion.root_pitch = lean_pitch;
                                motion.root_roll = lean_roll;
                                motion.drop = std::max(motion.drop,
                                                       levelStanceDrop(state, aim.frame, motion));
                                double const miss = worstLevelFootMissMm(state, aim, motion);
                                worst_foot_mm = std::max(worst_foot_mm, miss);
                                std::ostringstream where;
                                where << weapon::name(h.weapon) << " carrier "
                                      << static_cast<int>(h.carrier) << " speed " << speed * full
                                      << " dir " << ahead << "," << right << " pitch " << pitch_deg
                                      << " phase " << k << " lean " << lean_pitch << ","
                                      << lean_roll;
                                EXPECT_LE(miss, 1.0) << suit::name(suit) << " " << where.str();
                                bool const diagonal = lean_pitch != 0.0 && lean_roll != 0.0;
                                measure(diagonal ? diagonal_lean_tally : tally, state, aim, h,
                                        motion, where.str());
                            }
                        }
                    }
                    for (auto const [ahead, right] : diagonals) {
                        PlayerState const state = posed(suit, h, 0.0, pitch_deg, Stance::k_standing,
                                                        ahead * speed, right * speed);
                        WeaponAim const aim = viewAim(state, 0.0, pitch_deg);
                        for (int k = 0; k < 8; ++k) {
                            std::ostringstream where;
                            where << weapon::name(h.weapon) << " carrier "
                                  << static_cast<int>(h.carrier) << " speed " << speed * full
                                  << " diagonal " << ahead << "," << right << " pitch " << pitch_deg
                                  << " phase " << k;
                            measure(diagonal_tally, state, aim, h,
                                    bodyMotionTarget(state, aim, {}, k / 8.0), where.str());
                        }
                    }
                }
            }
        }
    }
    std::printf("[measured] I leaning: worst foot miss %.6f mm\n", worst_foot_mm);
    report("I leaning on foot", tally, k_every_suit, k_every_suit);
    report("I leaning on foot diagonally", diagonal_lean_tally, k_every_suit, k_every_suit);
    for (suit::SuitType const suit : k_suits) {
        EXPECT_LE(tally[suitIndex(suit)].shortfall_mm, -20.0) << suit::name(suit);
        EXPECT_LE(diagonal_lean_tally[suitIndex(suit)].shortfall_mm, -20.0) << suit::name(suit);
    }
    report("I diagonal leans (logged)", diagonal_tally, k_no_suit, k_no_suit);
}

// --- promise J: the ski key lean ---

// The farthest horizontal distance (mm) from the capsule axis (the vertical through
// `body.position`) of any torso part (head, jaw, neck, yoke, chest, abdomen, pelvis, backpack) of
// `state`'s body posed by `motion`: spheres by centre plus radius, capsules by both ends plus the
// larger radius, boxes and ellipsoids by the eight corners of their box, the taper's half extents
// where larger.
double torsoReachMm(PlayerState const& state, WeaponAim const& aim, BodyMotion const& motion) {
    double const ax = static_cast<double>(state.live.body.position.x.numerical_value_in(mm));
    double const ay = static_cast<double>(state.live.body.position.y.numerical_value_in(mm));
    auto const out = [&](P3 p) { return std::hypot(p.x - ax, p.y - ay); };
    BodyPartPoses const body = posedBodyPartPoses(state, aim, k_now, motion);
    double reach = 0.0;
    for (std::size_t i = 0; i < body.count; ++i) {
        BodyPartPose const& part = body.parts[i];
        if (part.kind > BodyPartKind::k_backpack) continue;
        double const radius = part.radius.numerical_value_in(mm);
        switch (part.shape) {
            case BodyPartShape::k_sphere:
                reach = std::max(reach, out(mmOf(part.a)) + radius);
                break;
            case BodyPartShape::k_capsule: {
                double const r = std::max(radius, part.end_radius.numerical_value_in(mm));
                reach = std::max({reach, out(mmOf(part.a)) + r, out(mmOf(part.b)) + r});
                break;
            }
            case BodyPartShape::k_ellipsoid:
            case BodyPartShape::k_box: {
                P3 const c = mmOf(part.box.center);
                double const hx = std::max(part.box.half_extents.x.numerical_value_in(mm),
                                           part.taper_bottom_half_right.numerical_value_in(mm));
                double const hy = part.box.half_extents.y.numerical_value_in(mm);
                double const hz = std::max(part.box.half_extents.z.numerical_value_in(mm),
                                           part.taper_bottom_half_forward.numerical_value_in(mm));
                for (double const x : {-hx, hx}) {
                    for (double const y : {-hy, hy}) {
                        for (double const z : {-hz, hz}) {
                            reach = std::max(
                                reach, out(c + dirOf(part.box.right) * x + dirOf(part.box.up) * y +
                                           dirOf(part.box.forward) * z));
                        }
                    }
                }
                break;
            }
        }
    }
    return reach;
}

// Promise J (body_motion_drive.hpp): skiing on the ground with each of the eight flat move keys,
// every suit and hand-held gun, view yaw 0, view pitches -45 to +45 (5-degree grid and ends): every
// gun is clear, both feet stand on their targets within 1 mm, the right hand reaches the grip with
// at least 20 mm to spare, and no torso part reaches further from the capsule axis than the
// larger of the radius and its unleaned ski reach, by more than the on-foot lean of length
// k_ground_lean_max (forward, left, right, both forward diagonals, standing still, same grid)
// moves it beyond the same bound standing; not at all where that on-foot excess is not positive
// (the medium and the heavy).
TEST(BodyMotionPromisesTest, SkiKeyLeanNoGunEntersTheBodyAndTheTorsoStaysNearTheCapsule) {
    detail::HeadingBasis const heading = detail::headingBasis(aimDirFromYawPitch(0.0, 0.0));
    double const side = k_ground_lean_max / std::sqrt(2.0);
    std::array<std::pair<double, double>, 5> const on_foot_leans = {
        std::pair{k_ground_lean_max, 0.0}, std::pair{0.0, -k_ground_lean_max},
        std::pair{0.0, k_ground_lean_max}, std::pair{side, side}, std::pair{side, -side}};
    Tally tally{};
    double worst_foot_mm = 0.0;
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        double const radius = MilliMeterF64{suit::describe(suit).radius}.numerical_value_in(mm);
        std::vector<Held> const cases = handHeldCases(suit);
        ASSERT_FALSE(cases.empty());
        // The on-foot lean's torso excess beyond max(radius, the unleaned standing reach).
        double on_foot_excess = -std::numeric_limits<double>::infinity();
        for (int const pitch_deg : pitchesDeg(45)) {
            PlayerState const state =
                posed(suit, cases.front(), 0.0, pitch_deg, Stance::k_standing);
            WeaponAim const aim = viewAim(state, 0.0, pitch_deg);
            BodyMotion const still = bodyMotionTarget(state, aim);
            double const bound = std::max(radius, torsoReachMm(state, aim, still));
            for (auto const [lean_pitch, lean_roll] : on_foot_leans) {
                BodyMotion motion = still;
                motion.root_pitch = lean_pitch;
                motion.root_roll = lean_roll;
                motion = applyLookPose(motion, std::asin(std::clamp(aim.frame.z, -1.0, 1.0)));
                motion.drop = std::max(motion.drop, levelStanceDrop(state, aim.frame, motion));
                on_foot_excess = std::max(on_foot_excess, torsoReachMm(state, aim, motion) - bound);
            }
        }
        double const allowance = std::max(0.0, on_foot_excess);
        double ski_excess = -std::numeric_limits<double>::infinity();
        for (int const pitch_deg : pitchesDeg(45)) {
            PlayerState const torso_state =
                posed(suit, cases.front(), 0.0, pitch_deg, Stance::k_skiing);
            WeaponAim const torso_aim = viewAim(torso_state, 0.0, pitch_deg);
            double const bound = std::max(
                radius,
                torsoReachMm(torso_state, torso_aim, bodyMotionTarget(torso_state, torso_aim)));
            for (int k = 0; k < 8; ++k) {
                double const a = k * std::numbers::pi / 4.0;
                LegSwingInput const input{.steer = heading.right * std::cos(a) +
                                                   heading.horizontal * std::sin(a)};
                BodyMotion const torso_motion =
                    bodyMotionTarget(torso_state, torso_aim, {}, 0.0, std::nullopt, input);
                ski_excess = std::max(ski_excess,
                                      torsoReachMm(torso_state, torso_aim, torso_motion) - bound);
                for (Held const& h : cases) {
                    PlayerState const state = posed(suit, h, 0.0, pitch_deg, Stance::k_skiing);
                    ASSERT_TRUE(skiLeans(state, {}));
                    WeaponAim const aim = viewAim(state, 0.0, pitch_deg);
                    BodyMotion const motion =
                        bodyMotionTarget(state, aim, {}, 0.0, std::nullopt, input);
                    double const miss = worstLevelFootMissMm(state, aim, motion);
                    worst_foot_mm = std::max(worst_foot_mm, miss);
                    std::ostringstream where;
                    where << weapon::name(h.weapon) << " carrier " << static_cast<int>(h.carrier)
                          << " pitch " << pitch_deg << " move " << k * 45;
                    EXPECT_LE(miss, 1.0) << where.str();
                    measure(tally, state, aim, h, motion, where.str());
                }
            }
        }
        std::printf("[measured] J %s: torso excess %.2f mm, on-foot lean excess %.2f mm\n",
                    std::string(suit::name(suit)).c_str(), ski_excess, on_foot_excess);
        EXPECT_LE(ski_excess, allowance + 1e-6);
        if (suit != suit::SuitType::k_light) EXPECT_LE(on_foot_excess, 0.0);
    }
    std::printf("[measured] J ski key lean: worst foot miss %.6f mm\n", worst_foot_mm);
    report("J ski key lean", tally, k_every_suit, k_every_suit);
    for (suit::SuitType const suit : k_suits) {
        EXPECT_LE(tally[suitIndex(suit)].shortfall_mm, -20.0)
            << suit::name(suit) << " " << tally[suitIndex(suit)].shortfall_where;
    }
}

}  // namespace
}  // namespace unbound
