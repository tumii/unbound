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

// PLAN-shuriken-launcher's own smoke scenario (tools/scene_viewer/scenes/trace_b_shuriken_hit.sh's
// own args): agent 0 (heavy, team 1, shuriken launcher L in the large slot) aims at agent 1
// (light, team 2, standing still 15m out on +x) from tick 0, switches to the large slot, and
// fires once at 50ms. Expect exactly the direct-hit damage line (>= 700 hp, the L row's own
// flat_hit_damage of 748) and NO explosion line at all (the shuriken has no splash --
// yieldPropertiesForProjectile(k_shuriken).has_explosion is false), and a deterministic replay.
TEST(SceneTraceSmokeTest, ShurikenDirectHitDealsAtLeast700DamageWithNoExplosion) {
    SceneScript script;
    // The ego's (agents[0]) own suit/weapons are resolved through resolveLoadout off the
    // SceneScript's TOP-LEVEL suit/weapons fields (its own doc comment), not agents[0]'s own --
    // those only carry team/placement/yaw for the ego; agents[1] (i >= 1) uses its own fields.
    script.suit = SuitType::k_heavy;
    script.weapons =
        std::array<WeaponType, k_inventory_slot_count>{WeaponType::k_melee,
                                                       WeaponType::k_pistol,
                                                       WeaponType::k_chaingun_s,
                                                       WeaponType::k_disc_launcher_m,
                                                       WeaponType::k_shuriken_launcher_l,
                                                       WeaponType::k_none};
    script.agents.resize(2);
    script.agents[0].team = 1;
    script.agents[1].suit = SuitType::k_light;
    script.agents[1].team = 2;
    script.agents[1].x_mm = 15000.0;
    script.actions.push_back(SceneAction{
        .kind = SceneAction::Kind::k_aim_at, .at_ms = 0, .agent = 0, .target_agent = 1});
    script.actions.push_back(SceneAction{.kind = SceneAction::Kind::k_switch,
                                         .at_ms = 0,
                                         .slot = static_cast<int>(unbound::InventorySlot::k_large),
                                         .agent = 0});
    script.actions.push_back(
        SceneAction{.kind = SceneAction::Kind::k_fire, .at_ms = 50, .agent = 0});
    script.until_ms = 1500;

    GameConfig const config;
    std::int64_t const last_tick = lastSceneTick(script);

    SceneSetup const setup = buildSceneSetup(script, flatFloor(), config);
    WorldState world = setup.world;
    std::string trace;
    for (std::int64_t tick = 0; tick <= last_tick; ++tick) {
        SceneTick const stepped = stepScene(script, world, setup.map, tick);
        appendTrace(&trace, stepped.world, stepped.events);
        world = stepped.world;
    }

    bool found_direct_hit = false;
    std::int64_t hit_damage = 0;
    bool found_explosion = false;
    std::istringstream stream(trace);
    std::string line;
    while (std::getline(stream, line)) {
        std::istringstream ls(line);
        std::string tag;
        std::string sub;
        ls >> tag;
        if (tag != "event") continue;
        ls >> sub;
        if (sub == "explosion") {
            found_explosion = true;
            continue;
        }
        if (sub != "damage") continue;
        std::uint64_t source = 0;
        std::uint64_t target = 0;
        std::int64_t amount = 0;
        ls >> source >> target >> amount;
        if (source == 0 && target == 1) {
            found_direct_hit = true;
            hit_damage = amount;
        }
    }
    ASSERT_TRUE(found_direct_hit) << trace;
    EXPECT_GE(hit_damage, 700) << trace;
    EXPECT_FALSE(found_explosion) << trace;

    EXPECT_EQ(firstDivergingTick(script, flatFloor(), config, last_tick), std::nullopt);
}

}  // namespace
