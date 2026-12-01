/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke scenario through stepWorld: a light suit settled on its melee slot draws the pistol, then
// puts it away again. At every tick of the draw and of the put-away the pistol's box
// (`weaponBoxPoses`) is the gun of its snap pose (`sidearmSnapPoseOf`), finite and orthonormal;
// after the draw it is the held pistol.
#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

#include "src/unbound/animation/sidearm_hand.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr std::uint64_t k_id = 23;
constexpr suit::SuitType k_suit = suit::SuitType::k_light;
constexpr InventorySlot k_pistol_slot = InventorySlot::k_weapon_1;
constexpr std::size_t k_index = static_cast<std::size_t>(k_pistol_slot);
constexpr int k_max_ticks = 2'000;

PlayerState onTheMeleeSlot() {
    PlayerState state;
    state.spawn.agent_id = k_id;
    state.spawn.suit_type = k_suit;
    state.live.vitals.energy = suit::describe(k_suit).energy;
    state.live.vitals.armor = suit::describe(k_suit).armor;
    state.live.body.grounded = true;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        WeaponType::k_sword;
    state.spawn.loadout.weapons[k_index] = WeaponType::k_pistol;
    state.live.slots.magazine_rounds[k_index] = magazineRounds(WeaponType::k_pistol);
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
    return state;
}

PlayerState const& agentIn(WorldState const& world) {
    for (PlayerState const& a : world.agents) {
        if (a.spawn.agent_id == k_id) return a;
    }
    ADD_FAILURE() << "agent missing";
    return world.agents.front();
}

// One tick, selecting `select` when given; the presentation folded over it.
void step(WorldState& world, AgentPresentation& presentation, GameMap const& map,
          std::optional<InventorySlot> select = std::nullopt) {
    PlayerInputState in;
    if (select.has_value()) in.intents.select_slot = static_cast<std::uint8_t>(*select);
    in.controls.tick = world.tick + k_physics_tick_ns * ns;
    WorldInput wi;
    wi.agent_inputs.push_back(AgentInput(in));
    PlayerState const before = agentIn(world);
    world = stepWorld(world, wi, map, nullptr, nullptr);
    presentation = foldPresentation(presentation, before, agentIn(world), nullptr, world.tick);
}

void expectBoxNear(WeaponBoxPose const& expected, WeaponBoxPose const& actual) {
    for (auto [e, a] : {std::pair{expected.center, actual.center},
                        std::pair{expected.half_extents, actual.half_extents}}) {
        EXPECT_QUANTITY_NEAR(e.x, a.x, 1e-6 * mm);
        EXPECT_QUANTITY_NEAR(e.y, a.y, 1e-6 * mm);
        EXPECT_QUANTITY_NEAR(e.z, a.z, 1e-6 * mm);
    }
    for (auto [e, a] :
         {std::pair{expected.forward, actual.forward}, std::pair{expected.right, actual.right},
          std::pair{expected.up, actual.up}}) {
        EXPECT_NEAR(e.x, a.x, 1e-9);
        EXPECT_NEAR(e.y, a.y, 1e-9);
        EXPECT_NEAR(e.z, a.z, 1e-9);
    }
}

void expectFiniteOrthonormal(WeaponBoxPose const& b) {
    EXPECT_TRUE(std::isfinite(b.center.x.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(b.center.y.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(b.center.z.numerical_value_in(mm)));
    EXPECT_NEAR(magnitude(b.forward), 1.0, 1e-9);
    EXPECT_NEAR(magnitude(b.right), 1.0, 1e-9);
    EXPECT_NEAR(magnitude(b.up), 1.0, 1e-9);
    EXPECT_NEAR(dot(b.forward, b.right), 0.0, 1e-9);
    EXPECT_NEAR(dot(b.forward, b.up), 0.0, 1e-9);
    EXPECT_NEAR(dot(b.right, b.up), 0.0, 1e-9);
}

// The pistol's box this tick is its snap pose's gun, finite and orthonormal.
void expectOnItsLink(WorldState const& world, AgentPresentation const& presentation) {
    PlayerState const& agent = agentIn(world);
    WeaponAim const aim = weaponAimOf(agent);
    std::optional<WeaponBoxPose> const box =
        weaponBoxPoses(agent, aim, world.tick, {}, presentation)[k_index];
    std::optional<SidearmSnapPose> const snap =
        sidearmSnapPoseOf(agent, aim, world.tick, {}, presentation);
    ASSERT_TRUE(box.has_value());
    ASSERT_TRUE(snap.has_value());
    expectBoxNear(snap->gun, *box);
    expectFiniteOrthonormal(*box);
}

TEST(SidearmDrawSmokeTest, ThePistolRidesItsLinkThroughTheDrawAndThePutAway) {
    GameMap const map = flatFloor();
    WorldState world;
    world.agents.push_back(onTheMeleeSlot());
    AgentPresentation presentation;
    for (int i = 0; i < 5; ++i) step(world, presentation, map);

    step(world, presentation, map, k_pistol_slot);
    ASSERT_EQ(agentIn(world).live.slots.current, static_cast<std::uint8_t>(k_pistol_slot));
    int draw_ticks = 0;
    for (; draw_ticks < k_max_ticks && slotSwitchProgress(agentIn(world), world.tick) < 1.0;
         ++draw_ticks) {
        SCOPED_TRACE(draw_ticks);
        expectOnItsLink(world, presentation);
        step(world, presentation, map);
    }
    ASSERT_LT(draw_ticks, k_max_ticks) << "the draw never ended";
    EXPECT_GT(draw_ticks, 1);
    {
        PlayerState const& agent = agentIn(world);
        WeaponAim const aim = weaponAimOf(agent);
        std::optional<WeaponBoxPose> const box =
            weaponBoxPoses(agent, aim, world.tick, {}, presentation)[k_index];
        ASSERT_TRUE(box.has_value());
        expectBoxNear(heldWeaponPose(agent, aim), *box);
    }

    step(world, presentation, map, InventorySlot::k_melee);
    ASSERT_EQ(agentIn(world).live.slots.current, static_cast<std::uint8_t>(InventorySlot::k_melee));
    int away_ticks = 0;
    for (; away_ticks < k_max_ticks &&
           slotStowProgress(agentIn(world), presentation, world.tick) < 1.0;
         ++away_ticks) {
        SCOPED_TRACE(away_ticks);
        expectOnItsLink(world, presentation);
        step(world, presentation, map);
    }
    ASSERT_LT(away_ticks, k_max_ticks) << "the put-away never ended";
    EXPECT_GT(away_ticks, draw_ticks);
}

}  // namespace
}  // namespace unbound
