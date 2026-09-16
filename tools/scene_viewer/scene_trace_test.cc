#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/core/types.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon_table.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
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
using unbound::k_test_tick_ns;
using unbound::SuitType;
using unbound::toNanos;
using unbound::weaponSpec;
using unbound::WeaponSpec;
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

// PLAN-impaler's own smoke scenario (tools/scene_viewer/scenes/trace_c_impaler_burst.sh's own
// args): agent 0 (medium, team 1, impaler M in the medium slot) aims at agent 1 (light, team 2,
// standing still 12m out on +x) from tick 0, switches to the medium slot, and holds fire from
// 50ms for 1500ms. Expect exactly `magazine` fire events, spaced one burst interval apart,
// starting at the fire-hold's own tick -- and, since the 2000ms reload does not finish before
// fire_hold itself ends (150 ticks after it starts), no second burst at all over the whole run.
TEST(SceneTraceSmokeTest, ImpalerBurstFiresExactlyOneMagazineWithinTheDocumentedBurstWindow) {
    SceneScript script;
    script.suit = SuitType::k_medium;
    script.ego_team = 1;
    script.weapons = std::array<WeaponType, k_inventory_slot_count>{
        WeaponType::k_melee,     WeaponType::k_pistol, WeaponType::k_chaingun_s,
        WeaponType::k_impaler_m, WeaponType::k_none,   WeaponType::k_none};
    script.agents.resize(2);
    script.agents[1].suit = SuitType::k_light;
    script.agents[1].team = 2;
    script.agents[1].x_mm = 12000.0;
    script.actions.push_back(SceneAction{
        .kind = SceneAction::Kind::k_aim_at, .at_ms = 0, .agent = 0, .target_agent = 1});
    script.actions.push_back(SceneAction{.kind = SceneAction::Kind::k_switch,
                                         .at_ms = 0,
                                         .slot = static_cast<int>(unbound::InventorySlot::k_medium),
                                         .agent = 0});
    std::int64_t const fire_start_ms = 50;
    script.actions.push_back(SceneAction{.kind = SceneAction::Kind::k_fire_hold,
                                         .at_ms = fire_start_ms,
                                         .duration_ms = 1500,
                                         .agent = 0});
    script.until_ms = 4000;

    GameConfig const config;
    std::int64_t const last_tick = lastSceneTick(script);

    SceneSetup const setup = buildSceneSetup(script, flatFloor(), config);
    WorldState world = setup.world;
    std::string trace;
    std::vector<std::int64_t> fire_ticks;
    for (std::int64_t tick = 0; tick <= last_tick; ++tick) {
        SceneTick const stepped = stepScene(script, world, setup.map, tick);
        appendTrace(&trace, stepped.world, stepped.events);
        for (std::size_t i = 0; i < stepped.events.fires.size(); ++i) fire_ticks.push_back(tick);
        world = stepped.world;
    }

    WeaponSpec const& spec = weaponSpec(WeaponType::k_impaler_m);
    std::int64_t const cooldown_ticks = toNanos(spec.fire_cooldown) / k_test_tick_ns;
    std::int64_t const fire_start_tick = fire_start_ms / 10;

    ASSERT_EQ(fire_ticks.size(), static_cast<std::size_t>(spec.magazine)) << trace;
    for (std::size_t i = 0; i < fire_ticks.size(); ++i) {
        EXPECT_EQ(fire_ticks[i], fire_start_tick + static_cast<std::int64_t>(i) * cooldown_ticks)
            << "shot " << i << "\n"
            << trace;
    }

    // The trace text's own "event fire" line count matches the in-memory event count -- the wire
    // format actually carries the same burst a consumer would grep for.
    std::int64_t fire_line_count = 0;
    std::istringstream stream(trace);
    std::string line;
    while (std::getline(stream, line)) {
        std::istringstream ls(line);
        std::string tag;
        std::string sub;
        ls >> tag;
        if (tag != "event") continue;
        ls >> sub;
        if (sub == "fire") ++fire_line_count;
    }
    EXPECT_EQ(fire_line_count, static_cast<std::int64_t>(spec.magazine)) << trace;

    EXPECT_EQ(firstDivergingTick(script, flatFloor(), config, last_tick), std::nullopt);
}

}  // namespace
