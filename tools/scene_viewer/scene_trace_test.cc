#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <optional>
#include <sstream>
#include <string>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"

// PLAN-scene-trajectories: the plan's own smoke scenario, built directly through the runner
// library the sandbox-runnable `scene_trace` binary wraps -- exercises the whole feature (N-agent
// setup, per-agent aim_at/switch/fire_hold scripting, real stepWorld, the trace format,
// --verify-determinism) with no GPU/display, matching tools/scene_viewer/scenes/
// trace_a_two_agents.sh's own args.
namespace {

using unbound::flatFloor;
using unbound::GameConfig;
using unbound::k_inventory_slot_count;
using unbound::SuitType;
using unbound::WeaponType;
using unbound::WorldState;
using unbound::tools::appendTrace;
using unbound::tools::buildSceneSetup;
using unbound::tools::firstDivergingTick;
using unbound::tools::lastSceneTick;
using unbound::tools::SceneAction;
using unbound::tools::SceneScript;
using unbound::tools::SceneSetup;
using unbound::tools::SceneTick;
using unbound::tools::stepScene;

TEST(SceneTraceSmokeTest, TwoAgentSceneProducesPositiveDamageAndStaysDeterministic) {
    SceneScript script;
    script.agents.resize(2);
    script.agents[0].suit = SuitType::k_light;
    script.agents[0].team = 1;
    script.agents[0].weapons = std::array<WeaponType, k_inventory_slot_count>{
        WeaponType::k_melee, WeaponType::k_pistol, WeaponType::k_chaingun_s,
        WeaponType::k_none,  WeaponType::k_none,   WeaponType::k_none};
    script.agents[1].suit = SuitType::k_medium;
    script.agents[1].team = 2;
    script.agents[1].x_mm = 6000.0;
    script.actions.push_back(SceneAction{
        .kind = SceneAction::Kind::k_aim_at, .at_ms = 0, .agent = 0, .target_agent = 1});
    script.actions.push_back(SceneAction{.kind = SceneAction::Kind::k_switch,
                                         .at_ms = 0,
                                         .slot = static_cast<int>(unbound::InventorySlot::k_small),
                                         .agent = 0});
    script.actions.push_back(SceneAction{
        .kind = SceneAction::Kind::k_fire_hold, .at_ms = 50, .duration_ms = 800, .agent = 0});
    script.until_ms = 1500;

    GameConfig const config;
    std::int64_t const last_tick = lastSceneTick(script);
    ASSERT_EQ(last_tick, 150);

    SceneSetup const setup = buildSceneSetup(script, flatFloor(), config);
    WorldState world = setup.world;
    std::string trace;
    for (std::int64_t tick = 0; tick <= last_tick; ++tick) {
        SceneTick const stepped = stepScene(script, world, setup.map, tick);
        appendTrace(&trace, stepped.world, stepped.events);
        world = stepped.world;
    }

    bool found_positive_damage_zero_to_one = false;
    std::istringstream stream(trace);
    std::string line;
    while (std::getline(stream, line)) {
        std::istringstream ls(line);
        std::string tag;
        std::string sub;
        ls >> tag;
        if (tag != "event") continue;
        ls >> sub;
        if (sub != "damage") continue;
        std::uint64_t source = 0;
        std::uint64_t target = 0;
        std::int64_t amount = 0;
        ls >> source >> target >> amount;
        if (source == 0 && target == 1 && amount > 0) {
            found_positive_damage_zero_to_one = true;
            break;
        }
    }
    EXPECT_TRUE(found_positive_damage_zero_to_one) << trace;

    EXPECT_EQ(firstDivergingTick(script, flatFloor(), config, last_tick), std::nullopt);
}

}  // namespace
