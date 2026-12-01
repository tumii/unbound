/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The hand-slot record (AgentPresentation::hand_slot) folded with foldWorldPresentation over states
// stepWorld produces from `select_slot` intents, on every suit, for every robot-carried slot the
// suit can hold and every in-hand slot it offers.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/hand_slot.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using suit::SuitType;
using weapon::WeaponType;

constexpr std::uint64_t k_id = 3;
/// Ticks to wait for a selected slot to become current before giving up.
constexpr int k_max_wait_ticks = 300;
/// Ticks stepped after a switch has landed, so the record is read on a settled state.
constexpr int k_settle_ticks = 20;

constexpr std::uint8_t idx(InventorySlot s) { return static_cast<std::uint8_t>(s); }
constexpr std::uint8_t k_melee = idx(InventorySlot::k_melee);
constexpr std::uint8_t k_side = idx(InventorySlot::k_weapon_1);
constexpr std::uint8_t k_small = idx(InventorySlot::k_weapon_2);
constexpr std::uint8_t k_medium = idx(InventorySlot::k_weapon_3);
constexpr std::uint8_t k_large = idx(InventorySlot::k_weapon_4);
constexpr std::uint8_t k_arm = idx(InventorySlot::k_arm);

/// sword, pistol, chaingun_s, plus chaingun_m (medium, heavy) and chaingun_l (heavy), `arm` in
/// the arm slot.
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

/// A world with one agent of `suit` standing on the floor, carrying `weapons` (its arm derived
/// as at a spawn) and on its spawn slot.
WorldState worldWith(SuitType suit, SlotWeapons const& weapons) {
    PlayerState a = makeAgent(0.0, 0.0, k_id, suit);
    a.spawn.loadout.weapons = weapons;
    a.spawn.arm_weapon = armWeapon(Loadout{suit, weapons});
    a.live.arm.item = armItemForWeapon(a.spawn.arm_weapon);
    a.live.arm.items_ready = armCapacity(suit, a.live.arm.item);
    a.live.slots.current = defaultSpawnSlot(weapons);
    WorldState world;
    world.tick = tickFromNanos(0);
    world.agents = {a};
    return world;
}

/// Steps a one-agent world and folds its presentation every tick.
class SlotRun {
   public:
    explicit SlotRun(WorldState world) : m_world(std::move(world)) {}

    /// Selects `slot` and steps until it is current, then a few settle ticks. False when the
    /// slot never became current.
    [[nodiscard]] bool select(std::uint8_t slot) {
        bool selected = false;
        for (int t = 0; t < k_max_wait_ticks; ++t) {
            step(t == 0 ? std::optional<std::uint8_t>{slot} : std::nullopt);
            if (agent().live.slots.current == slot) {
                selected = true;
                break;
            }
        }
        for (int t = 0; t < k_settle_ticks; ++t) step(std::nullopt);
        return selected && agent().live.slots.current == slot;
    }

    void idle(int ticks) {
        for (int t = 0; t < ticks; ++t) step(std::nullopt);
    }

    [[nodiscard]] PlayerState const& agent() const { return m_world.agents.at(0); }
    [[nodiscard]] AgentPresentation presentation() const {
        return presentationOf(m_presentation, k_id);
    }
    [[nodiscard]] std::uint8_t held() const { return heldHandSlot(agent(), presentation()); }

   private:
    void step(std::optional<std::uint8_t> select_slot) {
        WorldInput input;
        PlayerInputState in;
        in.controls.tick = tickFromNanos(static_cast<std::int64_t>(m_ticks + 1) * k_test_tick_ns);
        in.intents.select_slot = select_slot;
        input.agent_inputs.push_back(in);
        WorldStepEvents events;
        WorldState const next = stepWorld(m_world, input, m_map, nullptr, &events);
        m_presentation = foldWorldPresentation(m_presentation, m_world, next, events);
        m_world = next;
        ++m_ticks;
        ASSERT_EQ(m_world.agents.size(), 1U);
    }

    GameMap m_map = flatFloor();
    WorldState m_world;
    WorldPresentation m_presentation;
    int m_ticks = 0;
};

/// One loadout of the matrix: a suit, its weapons, the robot-carried slots it holds and the
/// in-hand slots it offers.
struct Case {
    SuitType suit;
    SlotWeapons weapons;
    std::vector<std::uint8_t> robot;
    std::vector<std::uint8_t> in_hand;
};

std::vector<Case> cases() {
    std::vector<Case> out;
    for (SuitType suit : {SuitType::k_light, SuitType::k_medium, SuitType::k_heavy}) {
        std::vector<std::uint8_t> in_hand = {k_melee, k_side, k_small};
        if (suit != SuitType::k_light) in_hand.push_back(k_medium);
        for (WeaponType arm : {WeaponType::k_railgun, WeaponType::k_disc_launcher_s}) {
            std::vector<std::uint8_t> robot = {k_arm};
            if (suit == SuitType::k_heavy) robot.push_back(k_large);
            out.push_back(Case{suit, fullWeapons(suit, arm), robot, in_hand});
        }
        if (suit == SuitType::k_heavy) {
            // the large carrier alone, with an empty arm slot
            out.push_back(Case{suit, fullWeapons(suit, WeaponType::k_none), {k_large}, in_hand});
        }
    }
    return out;
}

void checkCase(Case const& c) {
    ASSERT_TRUE(validateLoadout(Loadout{c.suit, c.weapons})) << "test setup: valid loadout";
    for (std::uint8_t r : c.robot) {
        ASSERT_TRUE(robotCarried(c.suit, c.weapons, static_cast<InventorySlot>(r)))
            << "test setup: " << int{r} << " is robot-carried";
    }
    for (std::size_t xi = 0; xi < c.in_hand.size(); ++xi) {
        std::uint8_t const x = c.in_hand[xi];
        std::uint8_t const y = c.in_hand[(xi + 1) % c.in_hand.size()];
        for (std::uint8_t r : c.robot) {
            SCOPED_TRACE(testing::Message() << "suit " << static_cast<int>(c.suit) << " X "
                                            << int{x} << " R " << int{r} << " Y " << int{y});
            WorldState const start = worldWith(c.suit, c.weapons);
            // X -> R
            {
                SlotRun run(start);
                ASSERT_TRUE(run.select(x));
                ASSERT_TRUE(run.select(r));
                EXPECT_EQ(run.held(), x) << "X -> R";
            }
            // X -> R -> R'
            for (std::uint8_t r2 : c.robot) {
                if (r2 == r) continue;
                SlotRun run(start);
                ASSERT_TRUE(run.select(x));
                ASSERT_TRUE(run.select(r));
                ASSERT_TRUE(run.select(r2));
                EXPECT_EQ(run.held(), x) << "X -> R -> R' " << int{r2};
            }
            // X -> R -> X
            {
                SlotRun run(start);
                ASSERT_TRUE(run.select(x));
                ASSERT_TRUE(run.select(r));
                ASSERT_TRUE(run.select(x));
                EXPECT_EQ(run.held(), x) << "X -> R -> X";
                EXPECT_EQ(run.presentation().hand_slot,
                          std::optional<std::uint8_t>{run.agent().live.slots.current});
            }
            // X -> R -> Y
            {
                SlotRun run(start);
                ASSERT_TRUE(run.select(x));
                ASSERT_TRUE(run.select(r));
                ASSERT_TRUE(run.select(y));
                EXPECT_EQ(run.held(), y) << "X -> R -> Y";
                EXPECT_EQ(run.presentation().hand_slot, std::optional<std::uint8_t>{x});
            }
        }
    }
}

TEST(HandSlotFoldScenarioTest, TheHandsKeepTheLastInHandSlotThroughRobotCarriedSlots) {
    for (Case const& c : cases()) checkCase(c);
}

TEST(HandSlotFoldScenarioTest, AHeavySpawnedOnItsLargeCarrierHoldsTheFallback) {
    SlotWeapons const w = fullWeapons(SuitType::k_heavy, WeaponType::k_railgun);
    ASSERT_TRUE(validateLoadout(Loadout{SuitType::k_heavy, w}));
    SlotRun run(worldWith(SuitType::k_heavy, w));
    ASSERT_TRUE(robotCarried(SuitType::k_heavy, w,
                             static_cast<InventorySlot>(run.agent().live.slots.current)))
        << "test setup: the heavy spawns on its large carrier";
    run.idle(k_settle_ticks);
    EXPECT_FALSE(run.presentation().hand_slot.has_value());
    EXPECT_EQ(run.held(), fallbackHandSlot(SuitType::k_heavy, w));
    EXPECT_TRUE(isHandSlot(SuitType::k_heavy, w, static_cast<InventorySlot>(run.held())));
}

}  // namespace
}  // namespace unbound
