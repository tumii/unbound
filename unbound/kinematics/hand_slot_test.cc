/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/hand_slot.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

// The hand-slot rule (kinematics/hand_slot.hpp) over loadouts validateLoadout accepts, on every
// suit.
namespace unbound {
namespace {

using suit::SuitType;
using weapon::WeaponType;

constexpr std::array<SuitType, 3> k_suits = {SuitType::k_light, SuitType::k_medium,
                                             SuitType::k_heavy};

constexpr std::uint8_t idx(InventorySlot s) { return static_cast<std::uint8_t>(s); }
constexpr std::uint8_t k_melee = idx(InventorySlot::k_melee);
constexpr std::uint8_t k_side = idx(InventorySlot::k_weapon_1);
constexpr std::uint8_t k_small = idx(InventorySlot::k_weapon_2);
constexpr std::uint8_t k_medium = idx(InventorySlot::k_weapon_3);
constexpr std::uint8_t k_large = idx(InventorySlot::k_weapon_4);
constexpr std::uint8_t k_arm = idx(InventorySlot::k_arm);
constexpr std::uint8_t k_last = static_cast<std::uint8_t>(k_inventory_slot_count - 1);

/// A full loadout of `suit`: sword, pistol, chaingun_s, plus chaingun_m (medium, heavy) and
/// chaingun_l (heavy), with `arm` in the arm slot.
SlotWeapons fullWeapons(SuitType suit, WeaponType arm) {
    SlotWeapons w{};
    w.fill(WeaponType::k_none);
    w[k_melee] = WeaponType::k_sword;
    w[k_side] = WeaponType::k_pistol;
    w[k_small] = WeaponType::k_chaingun_s;
    if (suit != SuitType::k_light) w[k_medium] = WeaponType::k_chaingun_m;
    if (suit == SuitType::k_heavy) w[k_large] = WeaponType::k_chaingun_l;
    w[k_arm] = arm;
    return w;
}

void expectValid(SuitType suit, SlotWeapons const& w) {
    ASSERT_TRUE(validateLoadout(Loadout{suit, w})) << "test setup: loadout must be valid";
}

/// Every arm slot entry a light can hold that leaves the arm slot occupied or empty.
constexpr std::array<WeaponType, 3> k_arm_entries = {
    WeaponType::k_railgun, WeaponType::k_disc_launcher_s, WeaponType::k_none};

// --- robotCarried / isHandSlot -------------------------------------------------------------------

TEST(HandSlotTest, AnOccupiedArmSlotIsRobotCarriedOnEverySuit) {
    for (SuitType suit : k_suits) {
        for (WeaponType arm : {WeaponType::k_railgun, WeaponType::k_disc_launcher_s}) {
            SlotWeapons const w = fullWeapons(suit, arm);
            expectValid(suit, w);
            EXPECT_TRUE(robotCarried(suit, w, InventorySlot::k_arm));
            EXPECT_FALSE(isHandSlot(suit, w, InventorySlot::k_arm));
        }
    }
}

TEST(HandSlotTest, TheHeavysLargeCarriedPositionIsRobotCarried) {
    SlotWeapons const w = fullWeapons(SuitType::k_heavy, WeaponType::k_none);
    expectValid(SuitType::k_heavy, w);
    EXPECT_TRUE(robotCarried(SuitType::k_heavy, w, InventorySlot::k_weapon_4));
    EXPECT_FALSE(isHandSlot(SuitType::k_heavy, w, InventorySlot::k_weapon_4));
}

TEST(HandSlotTest, AMediumOnTheHeavysLargeCarrierIsRobotCarried) {
    SlotWeapons w = fullWeapons(SuitType::k_heavy, WeaponType::k_none);
    w[k_large] = WeaponType::k_disc_launcher_m;
    expectValid(SuitType::k_heavy, w);
    std::vector<std::uint8_t> large_carried;
    for (std::uint8_t s : {k_medium, k_large}) {
        auto const slot = static_cast<InventorySlot>(s);
        if (carrierClass(SuitType::k_heavy, w, slot) == weapon::WeaponCategoryType::k_large) {
            large_carried.push_back(s);
            EXPECT_TRUE(robotCarried(SuitType::k_heavy, w, slot)) << int{s};
            EXPECT_FALSE(isHandSlot(SuitType::k_heavy, w, slot)) << int{s};
        } else {
            EXPECT_FALSE(robotCarried(SuitType::k_heavy, w, slot)) << int{s};
            EXPECT_TRUE(isHandSlot(SuitType::k_heavy, w, slot)) << int{s};
        }
    }
    EXPECT_EQ(large_carried.size(), 1U) << "exactly one of the two mediums rides the large carrier";
}

TEST(HandSlotTest, MeleeSideArmSmallAndMediumCarriedPositionsAreInHand) {
    for (SuitType suit : k_suits) {
        SlotWeapons const w = fullWeapons(suit, WeaponType::k_railgun);
        expectValid(suit, w);
        std::vector<std::uint8_t> in_hand = {k_melee, k_side, k_small};
        if (suit != SuitType::k_light) in_hand.push_back(k_medium);
        for (std::uint8_t s : in_hand) {
            auto const slot = static_cast<InventorySlot>(s);
            EXPECT_TRUE(isHandSlot(suit, w, slot)) << int{s};
            EXPECT_FALSE(robotCarried(suit, w, slot)) << int{s};
        }
    }
}

TEST(HandSlotTest, EmptyPositionsAndAnEmptyArmSlotAreNeither) {
    for (SuitType suit : k_suits) {
        for (WeaponType arm : {WeaponType::k_none, WeaponType::k_grapple}) {
            SlotWeapons w = fullWeapons(suit, arm);
            // a grapple arm leaves weapons[k_arm] empty (the fresh-spawn rule)
            w[k_arm] = WeaponType::k_none;
            w[k_small] = WeaponType::k_none;
            expectValid(suit, w);
            for (std::uint8_t s : {k_small, k_arm}) {
                auto const slot = static_cast<InventorySlot>(s);
                EXPECT_FALSE(robotCarried(suit, w, slot)) << int{s};
                EXPECT_FALSE(isHandSlot(suit, w, slot)) << int{s};
            }
        }
    }
}

TEST(HandSlotTest, ForAnOccupiedSlotExactlyOneOfRobotCarriedAndInHandHolds) {
    for (SuitType suit : k_suits) {
        for (WeaponType arm : k_arm_entries) {
            SlotWeapons const w = fullWeapons(suit, arm);
            expectValid(suit, w);
            for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
                auto const slot = static_cast<InventorySlot>(i);
                bool const carried = robotCarried(suit, w, slot);
                bool const hand = isHandSlot(suit, w, slot);
                if (w[i] == WeaponType::k_none) {
                    EXPECT_FALSE(carried || hand) << i;
                } else {
                    EXPECT_NE(carried, hand) << i;
                }
            }
        }
    }
}

// --- fallbackHandSlot ----------------------------------------------------------------------------

TEST(HandSlotTest, FallbackEqualsTheSpawnSlotOnLightAndMediumLoadouts) {
    for (SuitType suit : {SuitType::k_light, SuitType::k_medium}) {
        for (WeaponType arm : k_arm_entries) {
            SlotWeapons const full = fullWeapons(suit, arm);
            std::vector<SlotWeapons> variants = {full};
            SlotWeapons no_small = full;
            no_small[k_small] = WeaponType::k_none;
            variants.push_back(no_small);
            SlotWeapons melee_only = full;
            for (std::uint8_t s : {k_side, k_small, k_medium}) melee_only[s] = WeaponType::k_none;
            variants.push_back(melee_only);
            for (SlotWeapons const& w : variants) {
                expectValid(suit, w);
                EXPECT_EQ(fallbackHandSlot(suit, w), defaultSpawnSlot(w));
            }
        }
    }
}

TEST(HandSlotTest, HeavyFallbackIsTheBestRankedInHandPosition) {
    SlotWeapons const w = fullWeapons(SuitType::k_heavy, WeaponType::k_railgun);
    expectValid(SuitType::k_heavy, w);
    ASSERT_TRUE(robotCarried(SuitType::k_heavy, w, static_cast<InventorySlot>(defaultSpawnSlot(w))))
        << "test setup: the heavy spawns on its large carrier";
    // defaultSpawnSlot's ranking over the in-hand positions alone
    SlotWeapons in_hand_only = w;
    in_hand_only[k_large] = WeaponType::k_none;
    std::uint8_t const fallback = fallbackHandSlot(SuitType::k_heavy, w);
    EXPECT_EQ(fallback, defaultSpawnSlot(in_hand_only));
    EXPECT_TRUE(isHandSlot(SuitType::k_heavy, w, static_cast<InventorySlot>(fallback)));
    EXPECT_NE(fallback, k_melee);
}

TEST(HandSlotTest, HeavyWhoseOnlyNumberedWeaponIsLargeCarriedFallsBackToMelee) {
    SlotWeapons w{};
    w.fill(WeaponType::k_none);
    w[k_melee] = WeaponType::k_sword;
    w[k_large] = WeaponType::k_chaingun_l;
    expectValid(SuitType::k_heavy, w);
    ASSERT_TRUE(robotCarried(SuitType::k_heavy, w, InventorySlot::k_weapon_4));
    EXPECT_EQ(fallbackHandSlot(SuitType::k_heavy, w), k_melee);
}

TEST(HandSlotTest, HeavyWithTwoMediumsFallsBackToTheOneOnTheMediumCarrier) {
    SlotWeapons w{};
    w.fill(WeaponType::k_none);
    w[k_melee] = WeaponType::k_sword;
    w[k_medium] = WeaponType::k_chaingun_m;
    w[k_large] = WeaponType::k_disc_launcher_m;
    expectValid(SuitType::k_heavy, w);
    std::uint8_t const fallback = fallbackHandSlot(SuitType::k_heavy, w);
    ASSERT_NE(fallback, k_melee);
    EXPECT_EQ(carrierClass(SuitType::k_heavy, w, static_cast<InventorySlot>(fallback)),
              weapon::WeaponCategoryType::k_medium);
}

TEST(HandSlotTest, FallbackIsAlwaysInHandOrMelee) {
    for (SuitType suit : k_suits) {
        for (WeaponType arm : k_arm_entries) {
            SlotWeapons const full = fullWeapons(suit, arm);
            // every subset of the numbered positions
            for (unsigned mask = 0; mask < 16U; ++mask) {
                SlotWeapons w = full;
                for (std::uint8_t s = k_side; s <= k_large; ++s) {
                    if ((mask & (1U << (s - k_side))) == 0U) w[s] = WeaponType::k_none;
                }
                if (!validateLoadout(Loadout{suit, w})) continue;
                std::uint8_t const fallback = fallbackHandSlot(suit, w);
                EXPECT_TRUE(fallback == k_melee ||
                            isHandSlot(suit, w, static_cast<InventorySlot>(fallback)))
                    << "mask " << mask << " fallback " << int{fallback};
                EXPECT_FALSE(robotCarried(suit, w, static_cast<InventorySlot>(fallback)));
            }
        }
    }
}

// --- handSlotOf ----------------------------------------------------------------------------------

TEST(HandSlotTest, AnInHandCurrentIsTheHandSlotWhateverIsRecorded) {
    for (SuitType suit : k_suits) {
        SlotWeapons const w = fullWeapons(suit, WeaponType::k_railgun);
        expectValid(suit, w);
        for (std::uint8_t current = 0; current < k_inventory_slot_count; ++current) {
            if (!isHandSlot(suit, w, static_cast<InventorySlot>(current))) continue;
            EXPECT_EQ(handSlotOf(suit, w, current, std::nullopt), current);
            for (std::uint8_t rec = 0; rec < k_inventory_slot_count; ++rec) {
                EXPECT_EQ(handSlotOf(suit, w, current, rec), current)
                    << int{current} << " rec " << int{rec};
            }
        }
    }
}

TEST(HandSlotTest, ARobotCarriedCurrentKeepsAnInHandRecord) {
    for (SuitType suit : k_suits) {
        SlotWeapons const w = fullWeapons(suit, WeaponType::k_railgun);
        expectValid(suit, w);
        std::vector<std::uint8_t> robot = {k_arm};
        if (suit == SuitType::k_heavy) robot.push_back(k_large);
        for (std::uint8_t current : robot) {
            for (std::uint8_t rec = 0; rec < k_inventory_slot_count; ++rec) {
                if (!isHandSlot(suit, w, static_cast<InventorySlot>(rec))) continue;
                EXPECT_EQ(handSlotOf(suit, w, current, rec), rec)
                    << int{current} << " rec " << int{rec};
            }
        }
    }
}

TEST(HandSlotTest, ARobotCarriedCurrentWithoutAUsableRecordFallsBack) {
    for (SuitType suit : k_suits) {
        SlotWeapons w = fullWeapons(suit, WeaponType::k_railgun);
        w[k_small] = WeaponType::k_none;
        expectValid(suit, w);
        std::uint8_t const fallback = fallbackHandSlot(suit, w);
        std::vector<std::uint8_t> robot = {k_arm};
        if (suit == SuitType::k_heavy) robot.push_back(k_large);
        for (std::uint8_t current : robot) {
            EXPECT_EQ(handSlotOf(suit, w, current, std::nullopt), fallback) << "empty record";
            EXPECT_EQ(handSlotOf(suit, w, current, k_small), fallback) << "empty position";
            for (std::uint8_t rec : robot) {
                EXPECT_EQ(handSlotOf(suit, w, current, rec), fallback) << "robot record";
            }
        }
    }
}

TEST(HandSlotTest, RecordBoundariesMeleeIsKeptAndTheArmSlotFallsBack) {
    for (SuitType suit : k_suits) {
        SlotWeapons const w = fullWeapons(suit, WeaponType::k_railgun);
        expectValid(suit, w);
        EXPECT_EQ(handSlotOf(suit, w, k_arm, std::uint8_t{0}), std::uint8_t{0});
        ASSERT_EQ(k_last, k_arm);
        EXPECT_EQ(handSlotOf(suit, w, k_arm, k_last), fallbackHandSlot(suit, w));
    }
}

TEST(HandSlotTest, HandSlotOfIsNeverRobotCarried) {
    for (SuitType suit : k_suits) {
        for (WeaponType arm : k_arm_entries) {
            SlotWeapons const w = fullWeapons(suit, arm);
            expectValid(suit, w);
            for (std::uint8_t current = 0; current < k_inventory_slot_count; ++current) {
                std::vector<std::optional<std::uint8_t>> records = {std::nullopt};
                for (std::uint8_t rec = 0; rec < k_inventory_slot_count; ++rec) {
                    records.emplace_back(rec);
                }
                for (std::optional<std::uint8_t> const& rec : records) {
                    std::uint8_t const hand = handSlotOf(suit, w, current, rec);
                    EXPECT_FALSE(robotCarried(suit, w, static_cast<InventorySlot>(hand)));
                }
            }
        }
    }
}

// --- heldHandSlot --------------------------------------------------------------------------------

TEST(HandSlotTest, HeldHandSlotIsHandSlotOfTheStatesFields) {
    for (SuitType suit : k_suits) {
        SlotWeapons const w = fullWeapons(suit, WeaponType::k_railgun);
        expectValid(suit, w);
        PlayerState state;
        state.spawn.suit_type = suit;
        state.spawn.loadout.weapons = w;
        for (std::uint8_t current = 0; current < k_inventory_slot_count; ++current) {
            state.live.slots.current = current;
            std::vector<std::optional<std::uint8_t>> records = {std::nullopt};
            for (std::uint8_t rec = 0; rec < k_inventory_slot_count; ++rec) {
                records.emplace_back(rec);
            }
            for (std::optional<std::uint8_t> const& rec : records) {
                AgentPresentation presentation;
                presentation.hand_slot = rec;
                EXPECT_EQ(heldHandSlot(state, presentation), handSlotOf(suit, w, current, rec));
            }
        }
    }
}

}  // namespace
}  // namespace unbound
