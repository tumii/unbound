/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The buckler block flash end to end through the scene runner: the light runs of the block flash
// scene (scenes/buckler_c_block_flash.sh), parsed with the scene_script parser, stepped with
// stepScene, folded with foldWorldPresentation and traced with appendTrace, as scene_viewer and
// scene_trace do. Block run: one chaingun_s burst lands one round on the raised buckler, which
// flashes and fades. Break run: a held burst drains the buckler until a block breaks it; the break
// flash shows while the dome is gone.

#include <gtest/gtest.h>

#include <cstdint>
#include <initializer_list>
#include <optional>
#include <sstream>
#include <string>
#include <variant>
#include <vector>

#include "src/unbound/animation/buckler_pose.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/render/buckler_flash.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

// One tick of a run: the stepped world, the ego's folded presentation and the tick's block lines.
struct RunTick {
    WorldState world;
    AgentPresentation ego;
    std::vector<std::vector<std::string>> blocks;
};

std::vector<std::vector<std::string>> blockLines(std::string const& trace) {
    std::vector<std::vector<std::string>> out;
    std::istringstream stream(trace);
    std::string line;
    while (std::getline(stream, line)) {
        if (line.rfind("event buckler_block ", 0) != 0) continue;
        std::istringstream ls(line);
        std::vector<std::string> tokens;
        std::string tok;
        while (ls >> tok) tokens.push_back(tok);
        out.push_back(tokens);
    }
    return out;
}

// The light run of the scene with `actions`, ticks 0 to `last_tick`.
std::vector<RunTick> runLight(std::string const& actions, std::int64_t last_tick) {
    std::variant<tools::SceneScript, std::string> const parsed = tools::parseSceneArgs(
        {"--out", "unwritten", "--map", "flat", "--ego-team", "1", "--suit", "light", "--weapons",
         "buckler,pistol,disc_launcher_s", "--slot", "2", "--agent",
         "suit=light,team=2,x=4240,y=0,yaw=180,weapons=sword;chaingun_s", "--do", actions, "--at",
         "0"});
    EXPECT_TRUE(std::holds_alternative<tools::SceneScript>(parsed))
        << std::get<std::string>(parsed);
    if (!std::holds_alternative<tools::SceneScript>(parsed)) return {};
    tools::SceneScript const& script = std::get<tools::SceneScript>(parsed);
    tools::SceneSetup const setup = tools::buildSceneSetup(script, flatFloor(), GameConfig{});
    WorldState world = setup.world;
    WorldPresentation presentation;
    std::vector<RunTick> run;
    for (std::int64_t tick = 0; tick <= last_tick; ++tick) {
        tools::SceneTick const stepped = tools::stepScene(script, world, setup.map, tick);
        presentation = foldWorldPresentation(presentation, world, stepped.world, stepped.events);
        std::string trace;
        tools::appendTrace(&trace, stepped.world, stepped.events);
        world = stepped.world;
        run.push_back(RunTick{world, presentationOf(presentation, 0), blockLines(trace)});
    }
    return run;
}

std::optional<std::size_t> tickAt(std::vector<RunTick> const& run, TickPoint when) {
    for (std::size_t i = 0; i < run.size(); ++i) {
        if (run[i].world.tick == when) return i;
    }
    return std::nullopt;
}

PlayerState const* egoOf(WorldState const& world) {
    for (PlayerState const& agent : world.agents) {
        if (agent.spawn.agent_id == 0) return &agent;
    }
    return nullptr;
}

TEST(BucklerBlockFlashSceneTest, OneBlockedRoundFlashesTheDomeAndFadesOut) {
    std::vector<RunTick> const run =
        runLight("melee_hold:1500@100,1:aim_at:0@0,1:switch:1@0,1:fire_hold:260@500", 150);
    ASSERT_FALSE(run.empty());

    std::optional<std::size_t> block_index;
    int block_ticks = 0;
    for (std::size_t i = 0; i < run.size(); ++i) {
        if (run[i].blocks.empty()) continue;
        ++block_ticks;
        if (!block_index) block_index = i;
    }
    ASSERT_EQ(block_ticks, 1);
    ASSERT_TRUE(block_index.has_value());
    ASSERT_GT(*block_index, 0u);
    RunTick const& at = run[*block_index];
    ASSERT_EQ(at.blocks.size(), 1u);
    std::vector<std::string> const& line = at.blocks[0];
    ASSERT_EQ(line.size(), 10u);
    EXPECT_EQ(line[2], "1");  // the shooter
    EXPECT_EQ(line[3], "0");  // the ego
    EXPECT_EQ(line[5], weapon::name(weapon::WeaponType::k_chaingun_s));
    EXPECT_EQ(line[9], "0");

    PlayerState const* before = egoOf(run[*block_index - 1].world);
    PlayerState const* after = egoOf(at.world);
    ASSERT_TRUE(before != nullptr && after != nullptr);
    EXPECT_EQ(after->live.vitals.shield, before->live.vitals.shield);
    EXPECT_EQ(after->live.vitals.armor, before->live.vitals.armor);

    EXPECT_EQ(render::bucklerFlash(at.ego, at.world.tick), 1.0f);
    TickPoint const faded = at.world.tick + render::k_buckler_flash_duration_ns;
    std::optional<std::size_t> const faded_index = tickAt(run, faded);
    ASSERT_TRUE(faded_index.has_value());
    EXPECT_EQ(render::bucklerFlash(run[*faded_index].ego, faded), 0.0f);
}

TEST(BucklerBlockFlashSceneTest, TheBreakingBlockFlashesWhileTheDomeIsGone) {
    std::vector<RunTick> const run =
        runLight("melee_hold:7000@100,1:aim_at:0@0,1:switch:1@0,1:fire_hold:6000@500", 400);
    ASSERT_FALSE(run.empty());

    std::optional<std::size_t> break_index;
    for (std::size_t i = 0; i < run.size() && !break_index; ++i) {
        for (std::vector<std::string> const& line : run[i].blocks) {
            ASSERT_EQ(line.size(), 10u);
            if (line[9] == "1") break_index = i;
        }
    }
    ASSERT_TRUE(break_index.has_value()) << "no breaking block within the run";
    RunTick const& at = run[*break_index];

    EXPECT_EQ(render::bucklerBreakFlash(at.ego, at.world.tick), 1.0f);
    TickPoint const faded = at.world.tick + render::k_buckler_break_flash_duration_ns;
    std::optional<std::size_t> const faded_index = tickAt(run, faded);
    ASSERT_TRUE(faded_index.has_value());
    EXPECT_EQ(render::bucklerBreakFlash(run[*faded_index].ego, faded), 0.0f);

    PlayerState const* ego = egoOf(at.world);
    ASSERT_TRUE(ego != nullptr);
    EXPECT_FALSE(bucklerDomeShell(*ego, at.world.tick).has_value());
    BucklerShell const full = bucklerFullDomeShell(*ego);
    EXPECT_EQ(full.open, 1.0);
    EXPECT_QUANTITY_NEAR(full.radius, bucklerDomeRadius(ego->spawn.suit_type), 1e-9 * mm);
}

}  // namespace
}  // namespace unbound
