/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The shipped hand carry against the carry probe (animation/hand_carry.hpp's probe identity and
// in-band clearance): for every suit, hand-held carrier, gun and layout pitch, handCarryPose of the
// layout state is the probe's carryBox of the four constants, and carryGaps of that candidate on
// the full samples passes at every in-band pitch.

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/hand_carry.hpp"
#include "src/unbound/animation/held_arm_model.hpp"
#include "tools/arm_layout/carry_probe.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound::tools {
namespace {

using namespace mp_units::si::unit_symbols;
using Category = weapon::WeaponCategoryType;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

constexpr CarryCandidate shippedFor(Category carrier) {
    return CarryCandidate{.drop_mm = handCarryDropMm(*holdClass(carrier)),
                          .back_mm = k_hand_carry_back_mm,
                          .tilt_deg = k_hand_carry_tilt_deg,
                          .lateral_mm = k_hand_carry_lateral_mm,
                          .follow = 0.0};
}

std::vector<Category> handCarriers(suit::SuitType suit) {
    auto const& cap = suit::describe(suit).capacity;
    std::vector<Category> out;
    if (cap.sidearm > 0) out.push_back(Category::k_side_arm);
    if (cap.small > 0) out.push_back(Category::k_small);
    if (cap.medium > 0) out.push_back(Category::k_medium);
    return out;
}

std::vector<weapon::WeaponType> carrierGuns(Category carrier) {
    std::vector<weapon::WeaponType> out;
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        Category const c = weapon::category(w);
        if (c != Category::k_side_arm && c != Category::k_small && c != Category::k_medium) {
            continue;
        }
        if (carrierTakes(carrier, c)) out.push_back(w);
    }
    return out;
}

TEST(HandCarryProbeTest, HandCarryPoseIsTheProbesCarryBoxOfItsClassDropEverywhere) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        for (Category const carrier : handCarriers(suit)) {
            for (weapon::WeaponType const w : carrierGuns(carrier)) {
                auto const [weapons, slot] = placedOn(suit, w, carrier);
                for (I32 const p : k_arm_layout_pitches) {
                    SCOPED_TRACE(std::string(suit::name(suit)) + " carrier " +
                                 std::to_string(static_cast<int>(carrier)) + " gun " +
                                 std::to_string(static_cast<int>(w)) + " pitch " +
                                 std::to_string(p));
                    PlayerState state = armLayoutState(suit, p);
                    state.spawn.loadout.weapons = weapons;
                    state.live.slots.current = static_cast<std::uint8_t>(slot);
                    WeaponBoxPose const got =
                        handCarryPose(state, armLayoutAim(suit, p), slot, armLayoutMotion(p));
                    WeaponBoxPose const want = carryBox(suit, w, carrier, shippedFor(carrier), p);
                    EXPECT_QUANTITY_NEAR(want.center.x, got.center.x, 1e-6 * mm);
                    EXPECT_QUANTITY_NEAR(want.center.y, got.center.y, 1e-6 * mm);
                    EXPECT_QUANTITY_NEAR(want.center.z, got.center.z, 1e-6 * mm);
                    for (auto const& [a, b] :
                         {std::pair{want.forward, got.forward}, std::pair{want.right, got.right},
                          std::pair{want.up, got.up}}) {
                        EXPECT_NEAR(a.x, b.x, 1e-9);
                        EXPECT_NEAR(a.y, b.y, 1e-9);
                        EXPECT_NEAR(a.z, b.z, 1e-9);
                    }
                    ++checked;
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

TEST(HandCarryProbeTest, TheShippedCarryClearsEveryHardGapInTheFireBand) {
    std::vector<I32> in_band;
    for (I32 const p : k_arm_layout_pitches) {
        if (std::abs(p) <= k_arm_fire_band_deg) in_band.push_back(p);
    }
    for (suit::SuitType const suit : k_suits) {
        for (Category const carrier : handCarriers(suit)) {
            CarryGaps const gaps = carryGaps(suit, carrier, shippedFor(carrier), in_band, true);
            EXPECT_TRUE(gaps.passes())
                << suit::name(suit) << " carrier " << static_cast<int>(carrier) << ": "
                << gaps.failing_guns << " failing guns, worst " << gaps.minHardMm() << " mm";
        }
    }
}

}  // namespace
}  // namespace unbound::tools
