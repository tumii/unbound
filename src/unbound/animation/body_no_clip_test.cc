// The no-clip check of the posed core mannequin over the driven
// set of states the body-motion promises A to E use (body_motion_drive.hpp's file comment).
//   A6 (asserted): with the arms at rest, `bodySelfOverlaps(state, torsoSkeletonPose(state,
//   aim.frame, motion), k_core, 4.0)` is empty for every motion of the driven set.
//   A7 (measured, not asserted): the same states posed by `posedSkeleton(state, aim, now, motion)`
//   with the suit's largest gun of each carrier class it has, and the pistol, drawn. The worst
//   depth per (suit, carrier class, state family) is logged; only finiteness is asserted.
// The motions are `bodyMotionTarget(state, aim)`; the walker's `stride_phase` and the skier's
// `foot_lift`, which the target leaves at 0 and the renderer sets, are swept.
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/body_overlap.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/skeleton_pose.hpp"
#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using Category = weapon::WeaponCategoryType;

constexpr double k_deg = std::numbers::pi / 180.0;
constexpr double k_lattice_mm = 4.0;
constexpr TickPoint k_now = tickFromNanos(1'000'000'000);

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

enum class Family : std::uint8_t { k_standing, k_walking, k_skiing, k_airborne, k_crouch, k_count };

constexpr std::array<char const*, 5> k_family_names = {"standing", "walking", "skiing", "airborne",
                                                       "crouch"};

// One state of the driven set: the state, its aim, its motion and a description.
struct Driven {
    Family family;
    PlayerState state;
    WeaponAim aim;
    BodyMotion motion;
    std::string where;
};

// Yaw 0: the heading is +x and its right -y (detail::headingBasis).
WeaponAim aimAt(PlayerState const& state, double pitch_deg) {
    Vec3<double> const view = aimDirFromYawPitch(0.0, pitch_deg * k_deg);
    return weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
}

PlayerState baseState(suit::SuitType suit, double pitch_deg) {
    PlayerState state;
    state.suit_type = suit;
    state.body.position = Vec3Point<ExactLength>{1200 * mm, -700 * mm, 300 * mm};
    state.body.prev_position = state.body.position;
    state.body.grounded = true;
    state.look.view_yaw = yawToQuantum(0.0);
    state.look.view_pitch = pitchToQuantum(pitch_deg * k_deg);
    return state;
}

void setVelocity(PlayerState& state, double speed_mm_s, double direction_rad) {
    state.body.velocity = Vec3<ExactSpeed>{
        static_cast<std::int32_t>(std::lround(speed_mm_s * std::cos(direction_rad))) * mm / s,
        static_cast<std::int32_t>(std::lround(speed_mm_s * std::sin(direction_rad))) * mm / s,
        0 * mm / s};
}

std::string describe(char const* family, double pitch_deg, std::string const& rest) {
    std::ostringstream out;
    out << family << " pitch " << pitch_deg << rest;
    return out.str();
}

Driven driven(Family family, PlayerState const& state, double pitch_deg, std::string const& rest) {
    WeaponAim const aim = aimAt(state, pitch_deg);
    return Driven{
        .family = family,
        .state = state,
        .aim = aim,
        .motion = bodyMotionTarget(state, aim),
        .where = describe(k_family_names[static_cast<std::size_t>(family)], pitch_deg, rest)};
}

/// The driven set of the no-clip test contract for `suit`, with the weapons of
/// `weapons` in `slot` (empty for A6): standing at nine pitches; walking just above the minimum
/// walking speed (`walksOnFoot`'s gate is strict, asserted per sample), at 3 m/s and at the top run
/// speed, 8 travel directions, every stride phase in 1/16 steps; skiing locked or not with the
/// normal level or tilted 30 degrees to either side and the foot lift at 0 and at its largest;
/// airborne at 0, 10, 20 and 40 m/s in 8 directions; the crouch drop at its cap
/// (`k_crouch_drop_cap_percent` of the suit height).
std::vector<Driven> drivenSet(suit::SuitType suit, SlotWeapons const& weapons, InventorySlot slot) {
    auto const make = [&](double pitch_deg) {
        PlayerState state = baseState(suit, pitch_deg);
        state.loadout.weapons = weapons;
        state.slots.current = static_cast<std::uint8_t>(slot);
        return state;
    };
    std::vector<Driven> set;
    for (double const pitch : {-89.0, -60.0, -45.0, -30.0, 0.0, 30.0, 45.0, 60.0, 89.0}) {
        set.push_back(driven(Family::k_standing, make(pitch), pitch, ""));
    }
    for (double const speed_mm_s : {k_walk_min_speed.numerical_value_in(mm / s) + 2.0, 3000.0,
                                    k_run_top_speed.numerical_value_in(mm / s)}) {
        for (int dir = 0; dir < 8; ++dir) {
            for (double const pitch : {-45.0, 0.0, 45.0}) {
                PlayerState state = make(pitch);
                setVelocity(state, speed_mm_s, dir * std::numbers::pi / 4.0);
                EXPECT_TRUE(walksOnFoot(state)) << suit::name(suit) << " " << speed_mm_s;
                for (int phase = 0; phase < 16; ++phase) {
                    std::ostringstream rest;
                    rest << " speed " << speed_mm_s << " mm/s dir " << dir * 45 << " phase "
                         << phase << "/16";
                    Driven d = driven(Family::k_walking, state, pitch, rest.str());
                    d.motion.stride_phase = phase / 16.0;
                    set.push_back(d);
                }
            }
        }
    }
    double const tilt = 30.0 * k_deg;
    std::array<Vec3<double>, 3> const normals = {
        Vec3<double>{0.0, 0.0, 1.0}, Vec3<double>{0.0, std::sin(tilt), std::cos(tilt)},
        Vec3<double>{0.0, -std::sin(tilt), std::cos(tilt)}};
    for (double const pitch : {-45.0, 0.0, 45.0}) {
        for (bool const locked : {false, true}) {
            for (std::size_t n = 0; n < normals.size(); ++n) {
                for (bool const lifted : {false, true}) {
                    PlayerState state = make(pitch);
                    state.body.skiing = true;
                    state.body.ski_locked = locked;
                    state.body.ski_normal = normals[n];
                    std::ostringstream rest;
                    rest << (locked ? " locked" : "") << " normal " << n
                         << (lifted ? " foot lift max" : "");
                    Driven d = driven(Family::k_skiing, state, pitch, rest.str());
                    if (lifted) d.motion.foot_lift = maxSkiFootLift(suit);
                    set.push_back(d);
                }
            }
        }
    }
    for (double const speed_mm_s : {0.0, 10'000.0, 20'000.0, 40'000.0}) {
        for (int dir = 0; dir < 8; ++dir) {
            for (double const pitch : {-45.0, 0.0, 45.0}) {
                PlayerState state = make(pitch);
                state.body.grounded = false;
                setVelocity(state, speed_mm_s, dir * std::numbers::pi / 4.0);
                std::ostringstream rest;
                rest << " speed " << speed_mm_s << " mm/s dir " << dir * 45;
                set.push_back(driven(Family::k_airborne, state, pitch, rest.str()));
            }
        }
    }
    Length const cap =
        MilliMeterF64{suit::describe(suit).height} * (k_crouch_drop_cap_percent / 100.0);
    for (double const pitch : {-45.0, 0.0, 45.0}) {
        PlayerState state = make(pitch);
        state.body.skiing = true;
        Driven d = driven(Family::k_crouch, state, pitch, " drop at the cap");
        d.motion.drop = cap;
        set.push_back(d);
    }
    return set;
}

std::string pairName(BodyPartPoses const& parts, PartOverlap const& o) {
    std::ostringstream out;
    out << "parts " << o.first << " (kind " << static_cast<int>(parts.parts[o.first].kind)
        << ", side " << static_cast<int>(parts.parts[o.first].side) << ") and " << o.second
        << " (kind " << static_cast<int>(parts.parts[o.second].kind) << ", side "
        << static_cast<int>(parts.parts[o.second].side) << ") depth " << o.depth_mm << " mm";
    return out.str();
}

SlotWeapons noWeapons() {
    SlotWeapons weapons{};
    weapons.fill(weapon::WeaponType::k_none);
    return weapons;
}

// ISSUE 26-09-29-13 Heavy large-arm root joint dips into chest box; no body test
// ISSUE 26-10-05-06 Joint limits constants, helpers and smoke nits
TEST(BodyNoClipTest, TheCoreMannequinNeverClipsItselfOverTheDrivenSetWithTheArmsAtRest) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<Driven> const set = drivenSet(suit, noWeapons(), InventorySlot::k_weapon_1);
        ASSERT_GT(set.size(), 1000u);
        int clipped = 0;
        for (Driven const& d : set) {
            SkeletonPose const pose = torsoSkeletonPose(d.state, d.aim.frame, d.motion);
            std::vector<PartOverlap> const overlaps =
                bodySelfOverlaps(d.state, pose, BodyLayer::k_core, k_lattice_mm);
            if (overlaps.empty()) continue;
            ++clipped;
            BodyPartPoses const parts = bodyPartPosesOn(d.state, pose, BodyLayer::k_core);
            ADD_FAILURE() << suit::name(suit) << " " << d.where << ": "
                          << pairName(parts, overlaps.front()) << " (" << overlaps.size()
                          << " pairs)";
            if (clipped >= 10) break;
        }
    }
}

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

// The weapon of category `c` with the largest box volume (`weaponBoxHalfExtents`).
weapon::WeaponType largestWeaponOf(Category c) {
    weapon::WeaponType best = weapon::WeaponType::k_none;
    double best_volume = -1.0;
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        if (weapon::category(type) != c) continue;
        FrameOffsetMm const h = weaponBoxHalfExtents(type);
        double const volume = static_cast<double>(h.right.numerical_value_in(mm)) *
                              static_cast<double>(h.forward.numerical_value_in(mm)) *
                              static_cast<double>(h.up.numerical_value_in(mm));
        if (volume > best_volume) {
            best_volume = volume;
            best = type;
        }
    }
    return best;
}

struct Held {
    weapon::WeaponType weapon;
    Category carrier;
    std::string name;
};

// The largest gun of every carrier class `suit` has, each on a carrier of its own class, then the
// pistol on the side-arm carrier.
std::vector<Held> heldGuns(suit::SuitType suit) {
    std::vector<Held> guns;
    for (Category const c :
         {Category::k_side_arm, Category::k_small, Category::k_medium, Category::k_large}) {
        if (carriersOf(suit, c) == 0) continue;
        weapon::WeaponType const w = largestWeaponOf(c);
        if (w == weapon::WeaponType::k_none) continue;
        guns.push_back({w, c, std::string(weapon::name(w))});
    }
    if (carriersOf(suit, Category::k_side_arm) > 0) {
        guns.push_back({weapon::WeaponType::k_pistol, Category::k_side_arm, "pistol"});
    }
    return guns;
}

// `w` alone in the first weapon slot (the melee in its own), so its carrier is its own class.
std::pair<SlotWeapons, InventorySlot> placed(weapon::WeaponType w) {
    SlotWeapons weapons = noWeapons();
    weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = weapon::WeaponType::k_melee;
    weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] = w;
    return {weapons, InventorySlot::k_weapon_1};
}

TEST(BodyNoClipTest, TheHeldSetIsMeasured) {
    std::size_t const families = static_cast<std::size_t>(Family::k_count);
    for (suit::SuitType const suit : k_suits) {
        for (Held const& gun : heldGuns(suit)) {
            auto const [weapons, slot] = placed(gun.weapon);
            ASSERT_EQ(carrierClass(suit, weapons, slot), gun.carrier)
                << suit::name(suit) << " " << gun.name;
            std::vector<Driven> const set = drivenSet(suit, weapons, slot);
            std::vector<double> worst(families, 0.0);
            std::vector<std::string> worst_where(families);
            std::vector<int> clipped(families, 0);
            for (Driven const& d : set) {
                SkeletonPose const pose = posedSkeleton(d.state, d.aim, k_now, d.motion);
                std::vector<PartOverlap> const overlaps =
                    bodySelfOverlaps(d.state, pose, BodyLayer::k_core, k_lattice_mm);
                if (overlaps.empty()) continue;
                std::size_t const f = static_cast<std::size_t>(d.family);
                ++clipped[f];
                BodyPartPoses const parts = bodyPartPosesOn(d.state, pose, BodyLayer::k_core);
                for (PartOverlap const& o : overlaps) {
                    EXPECT_TRUE(std::isfinite(o.depth_mm)) << d.where;
                    if (o.depth_mm > worst[f]) {
                        worst[f] = o.depth_mm;
                        worst_where[f] = d.where + ": " + pairName(parts, o);
                    }
                }
            }
            for (std::size_t f = 0; f < families; ++f) {
                std::printf(
                    "[measured] A7 %s %s carrier %d %s: worst depth %.2f mm, %d poses "
                    "clip (%s)\n",
                    std::string(suit::name(suit)).c_str(), gun.name.c_str(),
                    static_cast<int>(gun.carrier), k_family_names[f], worst[f], clipped[f],
                    worst_where[f].c_str());
                EXPECT_TRUE(std::isfinite(worst[f]));
            }
        }
    }
}

}  // namespace
}  // namespace unbound
