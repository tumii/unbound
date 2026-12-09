/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// slotPathAt (kinematics/slot_path.hpp) with every record k_none agrees with the switch clocks the
// pose rules read today (weapon_progress.hpp): on every suit and loadout, for every pair of
// distinct occupied slots and every hands' record, at every 10 ms through the longest switch.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/animation/weapon_progress.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/hand_carry_slot.hpp"
#include "unbound/kinematics/slot_path.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

namespace unbound {
namespace {

using suit::SuitType;
using weapon::WeaponType;

constexpr std::uint8_t idx(InventorySlot s) { return static_cast<std::uint8_t>(s); }

/// sword, pistol, chaingun_s, plus chaingun_m (medium, heavy) and chaingun_l (heavy), `arm` in
/// the arm slot.
SlotWeapons fullWeapons(SuitType suit, WeaponType arm) {
    SlotWeapons w{};
    w.fill(WeaponType::k_none);
    w[idx(InventorySlot::k_melee)] = WeaponType::k_sword;
    w[idx(InventorySlot::k_weapon_1)] = WeaponType::k_pistol;
    w[idx(InventorySlot::k_weapon_2)] = WeaponType::k_chaingun_s;
    if (suit != SuitType::k_light) w[idx(InventorySlot::k_weapon_3)] = WeaponType::k_chaingun_m;
    if (suit == SuitType::k_heavy) w[idx(InventorySlot::k_weapon_4)] = WeaponType::k_chaingun_l;
    w[idx(InventorySlot::k_arm)] = arm;
    return w;
}

void checkLoadout(SuitType suit, SlotWeapons const& w) {
    ASSERT_TRUE(validateLoadout(Loadout{suit, w})) << "test setup: valid loadout";
    TickPoint const t0 = tickFromNanos(2'000'000'000);
    std::vector<std::optional<std::uint8_t>> hands = {std::nullopt};
    for (std::uint8_t s = 0; s < k_inventory_slot_count; ++s) hands.emplace_back(s);
    for (std::uint8_t current = 0; current < k_inventory_slot_count; ++current) {
        if (w[current] == WeaponType::k_none) continue;
        for (std::uint8_t previous = 0; previous < k_inventory_slot_count; ++previous) {
            if (previous == current || w[previous] == WeaponType::k_none) continue;
            for (std::optional<std::uint8_t> const hand : hands) {
                PlayerState s;
                s.spawn.suit_type = suit;
                s.spawn.loadout.weapons = w;
                s.live.slots.current = current;
                s.live.slots.switched_at = t0;
                AgentPresentation p;
                p.previous_slot = previous;
                p.hand_slot = hand;
                bool const raised = drawnFromCarry(s, p);
                bool const kept =
                    carriedHandSlot(s, p) ==
                    std::optional<InventorySlot>{static_cast<InventorySlot>(previous)};
                InventorySlot const current_slot = static_cast<InventorySlot>(current);
                InventorySlot const previous_slot = static_cast<InventorySlot>(previous);
                NanosecondI64 const longest = std::max({slotSwitchDuration(suit, w, current_slot),
                                                        slotStowDuration(suit, w, current_slot),
                                                        slotSwitchDuration(suit, w, previous_slot),
                                                        slotStowDuration(suit, w, previous_slot)});
                std::int64_t const end_ms = (longest.numerical_value_in(ns) + 999'999) / 1'000'000;
                for (std::int64_t ms = 0; ms <= end_ms + 10; ms += 10) {
                    NanosecondI64 const e = ms * 1'000'000 * ns;
                    TickPoint const now = t0 + e;
                    SCOPED_TRACE(::testing::Message()
                                 << "suit " << static_cast<int>(suit) << " current " << int{current}
                                 << " previous " << int{previous} << " hand "
                                 << (hand ? int{*hand} : -1) << " e " << ms << " ms");
                    std::optional<SlotPathPoint> const draw =
                        slotPathAt(s, p, static_cast<InventorySlot>(current), now);
                    if (slotSwitchProgress(s, now) < 1.0 && !raised) {
                        EXPECT_EQ(draw, (SlotPathPoint{SlotPathKind::k_draw, e, false}));
                    } else {
                        EXPECT_EQ(draw, std::nullopt);
                    }
                    std::optional<SlotPathPoint> const stow =
                        slotPathAt(s, p, static_cast<InventorySlot>(previous), now);
                    if (slotStowProgress(s, p, now) < 1.0 && !kept) {
                        EXPECT_EQ(stow, (SlotPathPoint{SlotPathKind::k_stow, e, false}));
                    } else {
                        EXPECT_EQ(stow, std::nullopt);
                    }
                }
            }
        }
    }
}

TEST(SlotPathProgressTest, WithoutRecordsTheFreshPathsFollowTheSwitchAndStowClocks) {
    for (SuitType suit : {SuitType::k_light, SuitType::k_medium, SuitType::k_heavy}) {
        for (WeaponType arm :
             {WeaponType::k_railgun, WeaponType::k_disc_launcher_s, WeaponType::k_none}) {
            checkLoadout(suit, fullWeapons(suit, arm));
        }
    }
}

}  // namespace
}  // namespace unbound
