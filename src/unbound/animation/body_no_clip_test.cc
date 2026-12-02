/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The no-clip check of the posed core mannequin over the driven
// set of states the body-motion promises A to E use (body_motion_drive.hpp's file comment), built
// by `drivenMotionSet` (animation/held_arm_model.hpp).
//   A6 (asserted): with the arms at rest, `bodySelfOverlaps(state, torsoSkeletonPose(state,
//   aim.frame, motion), k_core, 4.0)` is empty for every motion of the driven set.
//   A7: the same states posed by `posedSkeleton(state, aim, now, motion)` with the suit's largest
//   gun of each carrier class it has, and the pistol, drawn: with a hand-held gun no arm part
//   overlaps another part (asserted); the worst depth per (suit, carrier class, state family) is
//   logged, the large carrier's only measured.
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/body_overlap.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/held_arm_model.hpp"
#include "src/unbound/animation/skeleton_pose.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {
namespace {

using Category = weapon::WeaponCategoryType;

constexpr double k_lattice_mm = 4.0;
constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr std::size_t k_family_count = 5;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

constexpr std::array<char const*, k_family_count> k_family_names = {"standing", "walking", "skiing",
                                                                    "airborne", "crouch"};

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

// The walking samples walk on foot (`walksOnFoot`'s gate is strict).
TEST(BodyNoClipTest, TheDrivenWalkersWalkOnFoot) {
    for (suit::SuitType const suit : k_suits) {
        for (DrivenMotion const& d :
             drivenMotionSet(suit, noWeapons(), InventorySlot::k_weapon_1)) {
            if (d.family != HeldMotionFamily::k_walking) continue;
            EXPECT_TRUE(walksOnFoot(d.state)) << suit::name(suit) << " " << d.label;
        }
    }
}

// The walking samples sweep the steady gait: neighbouring samples of one state differ in their
// feet.
TEST(BodyNoClipTest, TheDrivenWalkersSweepTheSteadyGait) {
    for (suit::SuitType const suit : k_suits) {
        int walkers = 0;
        int phases_differ = 0;
        BodyMotion previous{};
        for (DrivenMotion const& d :
             drivenMotionSet(suit, noWeapons(), InventorySlot::k_weapon_1)) {
            if (d.family != HeldMotionFamily::k_walking) continue;
            if (walkers % 16 != 0 && d.motion.right_foot != previous.right_foot) ++phases_differ;
            previous = d.motion;
            ++walkers;
        }
        EXPECT_EQ(walkers, 1152);
        EXPECT_GT(phases_differ, 1000) << suit::name(suit);
    }
}

// ISSUE 26-09-29-13 Heavy large-arm root joint dips into chest box; no body test
// ISSUE 26-10-05-06 Joint limits constants, helpers and smoke nits
TEST(BodyNoClipTest, TheCoreMannequinNeverClipsItselfOverTheDrivenSetWithTheArmsAtRest) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<DrivenMotion> const set =
            drivenMotionSet(suit, noWeapons(), InventorySlot::k_weapon_1);
        ASSERT_GT(set.size(), 1000u);
        int clipped = 0;
        for (DrivenMotion const& d : set) {
            SkeletonPose const pose = torsoSkeletonPose(d.state, d.aim.frame, d.motion);
            std::vector<PartOverlap> const overlaps =
                bodySelfOverlaps(d.state, pose, BodyLayer::k_core, k_lattice_mm);
            if (overlaps.empty()) continue;
            ++clipped;
            BodyPartPoses const parts = bodyPartPosesOn(d.state, pose, BodyLayer::k_core);
            ADD_FAILURE() << suit::name(suit) << " " << d.label << ": "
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

bool armPart(BodyPartKind kind) {
    return kind == BodyPartKind::k_upper_arm || kind == BodyPartKind::k_elbow_joint ||
           kind == BodyPartKind::k_forearm || kind == BodyPartKind::k_hand;
}

// A7: with a hand-held gun (side arm, small, medium carrier) no arm part overlaps another part
// (held_arm_model's A4, its limb and trunk part, on this coarser lattice); the large carrier's rows
// are measured only. The driven states heldArmRecordedDeviation names for the gun drawn are
// measured, not asserted.
TEST(BodyNoClipTest, NoArmClipsWithAHandHeldGunAndTheLargeSetIsMeasured) {
    for (suit::SuitType const suit : k_suits) {
        for (Held const& gun : heldGuns(suit)) {
            auto const [weapons, slot] = placedOn(suit, gun.weapon, gun.carrier);
            bool const hand_held = gun.carrier != Category::k_large;
            ASSERT_EQ(carrierClass(suit, weapons, slot), gun.carrier)
                << suit::name(suit) << " " << gun.name;
            std::vector<DrivenMotion> const set = drivenMotionSet(suit, weapons, slot);
            std::vector<double> worst(k_family_count, 0.0);
            std::vector<std::string> worst_where(k_family_count);
            std::vector<int> clipped(k_family_count, 0);
            for (DrivenMotion const& d : set) {
                SkeletonPose const pose = posedSkeleton(d.state, d.aim, k_now, d.motion);
                std::vector<PartOverlap> const overlaps =
                    bodySelfOverlaps(d.state, pose, BodyLayer::k_core, k_lattice_mm);
                if (overlaps.empty()) continue;
                std::size_t const f = toUnderlying(d.family);
                ++clipped[f];
                BodyPartPoses const parts = bodyPartPosesOn(d.state, pose, BodyLayer::k_core);
                for (PartOverlap const& o : overlaps) {
                    EXPECT_TRUE(std::isfinite(o.depth_mm)) << d.label;
                    if (hand_held && !heldArmRecordedDeviation(suit, gun.weapon, gun.carrier, d) &&
                        (armPart(parts.parts[o.first].kind) ||
                         armPart(parts.parts[o.second].kind))) {
                        ADD_FAILURE() << suit::name(suit) << " " << gun.name << " " << d.label
                                      << ": " << pairName(parts, o);
                    }
                    if (o.depth_mm > worst[f]) {
                        worst[f] = o.depth_mm;
                        worst_where[f] = d.label + ": " + pairName(parts, o);
                    }
                }
            }
            for (std::size_t f = 0; f < k_family_count; ++f) {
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
