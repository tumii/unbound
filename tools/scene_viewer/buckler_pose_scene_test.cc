/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The buckler raised end to end through the scene runner: a light with the buckler and a pistol,
// `--slot 1`, scripted `melee_hold:300@0` and stepped tick by tick like scene_viewer. Through the
// setup the left fist holds the buckler's grip and both shells open; once set up it blocks; after
// the release the shells are gone and the grip rests on the forearm. The pistol stays in the right
// hand throughout.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include "src/unbound/animation/buckler_pose.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/buckler.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr auto k_weapon_1 = static_cast<std::size_t>(InventorySlot::k_weapon_1);
constexpr auto k_melee = static_cast<std::size_t>(InventorySlot::k_melee);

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

TEST(BucklerPoseSceneTest, HeldKeyRaisesTheBucklerInTheLeftFistAndReleaseRestsIt) {
    std::variant<tools::SceneScript, std::string> const parsed = tools::parseSceneArgs(
        {"--out", "unwritten", "--map", "flat", "--suit", "light", "--weapons", "buckler,pistol",
         "--slot", "1", "--do", "melee_hold:300@0", "--at", "0"});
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
            ASSERT_TRUE(bucklerUp(ego));
            HumanArmPoses const arms = humanArmPoses(ego, aim, world.tick);
            EXPECT_EQ(arms.left.hold, HandHold::k_buckler);
            EXPECT_EQ(arms.right.hold, HandHold::k_grip);
            auto const poses = weaponBoxPoses(ego, aim, world.tick);
            ASSERT_TRUE(poses[k_weapon_1].has_value());
            expectSameBox(*poses[k_weapon_1], heldWeaponPose(ego, aim));
            ASSERT_TRUE(poses[k_melee].has_value());
            expectSameBox(
                *poses[k_melee],
                meleeGripInHandBox(ego.spawn.suit_type, weapon::WeaponType::k_buckler, arms.left));
            std::optional<BucklerShell> const dome = bucklerDomeShell(ego, world.tick);
            std::optional<BucklerShell> const projector =
                bucklerProjectorShell(ego, arms.left, world.tick);
            ASSERT_TRUE(dome && projector);
            EXPECT_GT(dome->open, 0.0);
            EXPECT_LT(dome->open, 1.0);
            EXPECT_GT(projector->open, 0.0);
            EXPECT_LT(projector->open, 1.0);
        }
        if (tick == 25) {
            HumanArmPoses const arms = humanArmPoses(ego, aim, world.tick);
            std::optional<BucklerShell> const dome = bucklerDomeShell(ego, world.tick);
            std::optional<BucklerShell> const projector =
                bucklerProjectorShell(ego, arms.left, world.tick);
            ASSERT_TRUE(dome && projector);
            EXPECT_EQ(dome->open, 1.0);
            EXPECT_EQ(projector->open, 1.0);
            EXPECT_TRUE(bucklerBlocking(ego, world.tick));
        }
        if (tick == 40) {
            EXPECT_FALSE(bucklerUp(ego));
            HumanArmPoses const arms = humanArmPoses(ego, aim, world.tick);
            EXPECT_FALSE(bucklerDomeShell(ego, world.tick).has_value());
            EXPECT_FALSE(bucklerProjectorShell(ego, arms.left, world.tick).has_value());
            EXPECT_NE(arms.left.hold, HandHold::k_buckler);
            auto const poses = weaponBoxPoses(ego, aim, world.tick);
            ASSERT_TRUE(poses[k_melee].has_value());
            expectSameBox(*poses[k_melee], meleeSlotBox(ego, aim, world.tick));
        }
    }
}

}  // namespace
}  // namespace unbound
