/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The speed lance held out end to end through the scene runner: a light with the lance and a
// pistol, `--slot 1`, scripted `melee_hold:300@0` and stepped tick by tick like scene_viewer. While
// the key is held the lance is out, both hands hold it and the pistol rests; after the release the
// right hand grips the pistol again.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <variant>

#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr auto k_weapon_1 = static_cast<std::size_t>(InventorySlot::k_weapon_1);

void expectSameBox(WeaponBoxPose const& a, WeaponBoxPose const& b) {
    EXPECT_QUANTITY_NEAR(a.center.x, b.center.x, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(a.center.y, b.center.y, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(a.center.z, b.center.z, 1e-6 * mm);
    for (auto const& [u, v] :
         {std::pair{a.forward, b.forward}, std::pair{a.right, b.right}, std::pair{a.up, b.up}}) {
        EXPECT_NEAR(u.x, v.x, 1e-9);
        EXPECT_NEAR(u.y, v.y, 1e-9);
        EXPECT_NEAR(u.z, v.z, 1e-9);
    }
}

TEST(SpeedLanceHoldSceneTest, HeldKeyPutsBothHandsOnTheLanceAndReleaseGivesThePistolBack) {
    std::variant<tools::SceneScript, std::string> const parsed = tools::parseSceneArgs(
        {"--out", "unwritten", "--map", "flat", "--suit", "light", "--weapons",
         "speed_lance,pistol", "--slot", "1", "--do", "melee_hold:300@0", "--at", "0"});
    ASSERT_TRUE(std::holds_alternative<tools::SceneScript>(parsed))
        << std::get<std::string>(parsed);
    tools::SceneScript const& script = std::get<tools::SceneScript>(parsed);
    tools::SceneSetup const setup = tools::buildSceneSetup(script, flatFloor(), GameConfig{});
    WorldState world = setup.world;
    ASSERT_FALSE(world.agents.empty());

    for (std::int64_t tick = 0; tick <= 40; ++tick) {
        world = tools::stepScene(script, world, setup.map, tick).world;
        ASSERT_FALSE(world.agents.empty());
        PlayerState const& ego = world.agents[0];
        WeaponAim const aim = weaponAimOf(ego);
        if (tick == 10) {
            ASSERT_TRUE(ego.live.melee.deployed);
            HumanArmPoses const arms = humanArmPoses(ego, aim, world.tick);
            EXPECT_EQ(arms.left.hold, HandHold::k_lance);
            EXPECT_EQ(arms.right.hold, HandHold::k_lance);
            auto const poses = weaponBoxPoses(ego, aim, world.tick);
            ASSERT_TRUE(poses[k_weapon_1].has_value());
            expectSameBox(*poses[k_weapon_1],
                          idleWeaponPose(ego, aim, world.tick, InventorySlot::k_weapon_1));
        }
        if (tick == 40) {
            EXPECT_FALSE(ego.live.melee.deployed);
            EXPECT_EQ(humanArmPoses(ego, aim, world.tick).right.hold, HandHold::k_grip);
            auto const poses = weaponBoxPoses(ego, aim, world.tick);
            ASSERT_TRUE(poses[k_weapon_1].has_value());
            expectSameBox(*poses[k_weapon_1], heldWeaponPose(ego, aim));
        }
    }
}

}  // namespace
}  // namespace unbound
