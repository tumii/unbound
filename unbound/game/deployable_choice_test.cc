/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/deployable_choice.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"

// deployable_choice.hpp -- the list and its order, isDeployableArmItem
// over every ArmItem, deployableSelectable against armCapacity, and the label relation.
namespace unbound {
namespace {

constexpr suit::SuitType k_suits[] = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                      suit::SuitType::k_heavy};

TEST(DeployableChoiceTest, ListsProtectorThenMarker) {
    auto const items = deployableArmItems();
    ASSERT_EQ(items.size(), 2u);
    EXPECT_EQ(items[0], ArmItem::k_protector_turret);
    EXPECT_EQ(items[1], ArmItem::k_marker_turret);
}

TEST(DeployableChoiceTest, IsDeployableArmItemExactlyForTheListedItems) {
    auto const items = deployableArmItems();
    for (std::size_t i = 0; i < k_arm_item_count; ++i) {
        ArmItem const item = static_cast<ArmItem>(i);
        bool const listed = std::find(items.begin(), items.end(), item) != items.end();
        EXPECT_EQ(isDeployableArmItem(item), listed) << armItemToken(item);
    }
}

TEST(DeployableChoiceTest, DefaultDeployableIsListedAndSelectableOnEverySuit) {
    EXPECT_TRUE(isDeployableArmItem(defaultDeployable()));
    for (suit::SuitType const suit : k_suits) {
        EXPECT_TRUE(deployableSelectable(suit, defaultDeployable()));
    }
}

TEST(DeployableChoiceTest, SelectableExactlyWhenArmCapacityIsAtLeastOne) {
    for (suit::SuitType const suit : k_suits) {
        for (ArmItem const item : deployableArmItems()) {
            EXPECT_EQ(deployableSelectable(suit, item), armCapacity(suit, item) >= 1)
                << armItemToken(item);
        }
    }
}

TEST(DeployableChoiceTest, LabelReadsHeavyFormExactlyWhenTheProtectorIsNotSelectable) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_EQ(deployableLabel(suit, ArmItem::k_marker_turret), "Marker");
        EXPECT_EQ(deployableLabel(suit, ArmItem::k_protector_turret),
                  deployableSelectable(suit, ArmItem::k_protector_turret) ? "Protector"
                                                                          : "Protector (heavy)");
    }
}

TEST(DeployableChoiceTest, IsUsableInConstantExpressions) {
    static_assert(isDeployableArmItem(ArmItem::k_marker_turret));
    static_assert(!isDeployableArmItem(ArmItem::k_grenade));
    static_assert(deployableLabel(suit::SuitType::k_light, ArmItem::k_marker_turret) == "Marker");
    SUCCEED();
}

}  // namespace
}  // namespace unbound
