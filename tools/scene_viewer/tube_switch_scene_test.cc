/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The tube switch end to end through the scene runner: a medium scripted `switch:1@0`,
// `switch:2@500`, `switch:1@1000`, stepped like scene_viewer with the presentation folded per tick
// and the tube poses read at every millisecond: the guns' holder sequences and the end poses.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

constexpr std::int64_t k_tick_ms = 10;
constexpr std::int64_t k_ns_per_ms = 1'000'000;
constexpr std::int64_t k_run_ms = 1'400;

// The holders a gun went through, consecutive repeats dropped.
void note(std::vector<Holder>& seq, std::optional<SwitchGunPose> const& gun) {
    if (gun.has_value() && (seq.empty() || seq.back() != gun->holder)) seq.push_back(gun->holder);
}

TEST(TubeSwitchSceneTest, AMediumSwitchingBackAndForthRunsBothPathsAndEndsWithTheGunsInPlace) {
    std::variant<tools::SceneScript, std::string> const parsed =
        tools::parseSceneArgs({"--out", "unwritten", "--suit", "medium", "--weapons",
                               "sword,chaingun_s,disc_launcher_m,pistol,none,none", "--do",
                               "switch:1@0,switch:2@500,switch:1@1000"});
    ASSERT_TRUE(std::holds_alternative<tools::SceneScript>(parsed))
        << std::get<std::string>(parsed);
    tools::SceneScript const& script = std::get<tools::SceneScript>(parsed);
    tools::SceneSetup const setup = tools::buildSceneSetup(script, flatFloor(), GameConfig{});
    WorldState world = setup.world;
    ASSERT_FALSE(world.agents.empty());
    std::uint64_t const id = world.agents[0].spawn.agent_id;
    ASSERT_TRUE(tubeSlotOf(world.agents[0], InventorySlot::k_weapon_1).has_value());
    ASSERT_TRUE(tubeSlotOf(world.agents[0], InventorySlot::k_weapon_2).has_value());

    WorldPresentation presentation;
    // Per switch window [start, start + 500): the holder sequences of the incoming and outgoing
    // gun, and their slots.
    struct Window {
        std::vector<Holder> incoming;
        std::vector<Holder> outgoing;
        std::optional<InventorySlot> incoming_slot;
        std::optional<InventorySlot> outgoing_slot;
    };
    std::vector<Window> windows(3);
    for (std::int64_t tick = 0; tick * k_tick_ms <= k_run_ms; ++tick) {
        WorldState const before = world;
        tools::SceneTick const stepped = tools::stepScene(script, world, setup.map, tick);
        world = stepped.world;
        presentation = foldWorldPresentation(presentation, before, world, stepped.events);
        ASSERT_FALSE(world.agents.empty());
        PlayerState const& ego = world.agents[0];
        AgentPresentation const ego_presentation = presentationOf(presentation, id);
        WeaponAim const aim = weaponAimOf(ego);
        for (std::int64_t sub = 0; sub < k_tick_ms; ++sub) {
            TickPoint const now = world.tick + sub * k_ns_per_ms * ns;
            std::int64_t const ms = tick * k_tick_ms + sub;
            TubeSwitchPoses const p = tubeSwitchPoses(ego, aim, now, {}, ego_presentation);
            Window& w = windows[static_cast<std::size_t>(std::min<std::int64_t>(ms / 500, 2))];
            note(w.incoming, p.incoming);
            note(w.outgoing, p.outgoing);
            if (p.incoming) w.incoming_slot = p.incoming->slot;
            if (p.outgoing) w.outgoing_slot = p.outgoing->slot;
        }
    }
    std::vector<Holder> const in_seq{Holder::k_right_tube, Holder::k_right_hand};
    std::vector<Holder> const out_seq{Holder::k_right_hand, Holder::k_left_hand,
                                      Holder::k_left_tube};
    std::vector<InventorySlot> const drawn{InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                           InventorySlot::k_weapon_1};
    for (std::size_t i = 0; i < windows.size(); ++i) {
        SCOPED_TRACE("switch " + std::to_string(i));
        EXPECT_EQ(windows[i].incoming_slot, drawn[i]);
        if (i == 0) {
            // The first switch may start from a non-tube slot or from slot 1 itself.
            EXPECT_TRUE(windows[i].incoming.empty() || windows[i].incoming == in_seq);
            continue;
        }
        EXPECT_EQ(windows[i].incoming, in_seq);
        EXPECT_EQ(windows[i].outgoing, out_seq);
        EXPECT_EQ(windows[i].outgoing_slot, drawn[i - 1]);
    }

    // The end: slot 1 drawn, no gun on a path, slot 1's tubes free, slot 2's holding its gun.
    PlayerState const& ego = world.agents[0];
    ASSERT_EQ(ego.live.slots.current, static_cast<std::uint8_t>(InventorySlot::k_weapon_1));
    AgentPresentation const end_presentation = presentationOf(presentation, id);
    WeaponAim const aim = weaponAimOf(ego);
    TubeSwitchPoses const end = tubeSwitchPoses(ego, aim, world.tick, {}, end_presentation);
    EXPECT_FALSE(end.incoming.has_value());
    EXPECT_FALSE(end.outgoing.has_value());
    StowSlot const one = *tubeSlotOf(ego, InventorySlot::k_weapon_1);
    StowSlot const two = *tubeSlotOf(ego, InventorySlot::k_weapon_2);
    ASSERT_NE(one, two);
    for (TubeCurve const& c : tubeCurves(ego, aim, world.tick, {}, end_presentation)) {
        if (c.slot == one) EXPECT_FALSE(c.attached) << "the drawn gun's tubes rest free";
        if (c.slot == two) EXPECT_TRUE(c.attached) << "the stowed gun is held by its tubes";
    }
}

// An idle frame on every suit, after a switch has settled: the utility arm (`--arm-item grenade`,
// a three-segment arm at rest) hangs
// its hand end below its root.
TEST(TubeSwitchSceneTest, AfterASettledSwitchTheIdleUtilityArmsHandIsBelowItsRoot) {
    for (char const* suit_name : {"light", "medium", "heavy"}) {
        SCOPED_TRACE(suit_name);
        std::variant<tools::SceneScript, std::string> const parsed =
            tools::parseSceneArgs({"--out", "unwritten", "--suit", suit_name, "--arm-item",
                                   "grenade", "--do", "switch:1@0"});
        ASSERT_TRUE(std::holds_alternative<tools::SceneScript>(parsed))
            << std::get<std::string>(parsed);
        tools::SceneScript const& script = std::get<tools::SceneScript>(parsed);
        tools::SceneSetup const setup = tools::buildSceneSetup(script, flatFloor(), GameConfig{});
        WorldState world = setup.world;
        ASSERT_FALSE(world.agents.empty());
        std::uint64_t const id = world.agents[0].spawn.agent_id;
        WorldPresentation presentation;
        for (std::int64_t tick = 0; tick * k_tick_ms <= 1'000; ++tick) {
            WorldState const before = world;
            tools::SceneTick const stepped = tools::stepScene(script, world, setup.map, tick);
            world = stepped.world;
            presentation = foldWorldPresentation(presentation, before, world, stepped.events);
            ASSERT_FALSE(world.agents.empty());
        }
        PlayerState const& ego = world.agents[0];
        AgentPresentation const ego_presentation = presentationOf(presentation, id);
        WeaponAim const aim = weaponAimOf(ego);
        TubeSwitchPoses const p = tubeSwitchPoses(ego, aim, world.tick, {}, ego_presentation);
        ASSERT_FALSE(p.incoming.has_value()) << "the switch has settled";
        ASSERT_FALSE(p.outgoing.has_value());
        ArmPose const arm =
            armPose(ego, aim, world.tick, {}, bodyMotionTarget(ego, aim, ego_presentation));
        ASSERT_EQ(arm.segment_count, 3u) << "the idle utility arm";
        EXPECT_LT(arm.joint[3].z, arm.joint[0].z) << "the hand end is below the root";
    }
}

}  // namespace
}  // namespace unbound
