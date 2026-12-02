/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

// Smoke scenario, built directly through the runner library the sandbox-runnable `scene_trace`
// binary wraps -- exercises the whole feature (N-agent setup, per-agent aim_at/switch/fire_hold
// scripting, real stepWorld, the trace format, --verify-determinism) with no GPU/display, matching
// tools/scene_viewer/scenes/trace_a_two_agents.sh's own args.
namespace {

using unbound::DeployableKind;
using unbound::DeployableState;
using unbound::FlagEvent;
using unbound::FlagEventKind;
using unbound::flatFloor;
using unbound::GameConfig;
using unbound::k_inventory_slot_count;
using unbound::k_mine_arm_delay_ns;
using unbound::k_test_tick_ns;
using unbound::toMillimeters;
using unbound::toNanos;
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
using unbound::weapon::ImpactBehavior;
using unbound::weapon::PayloadType;
using unbound::weapon::WeaponDescription;
using unbound::weapon::WeaponType;

TEST(SceneTraceSmokeTest, TwoAgentSceneProducesPositiveDamageAndStaysDeterministic) {
    SceneScript script;
    script.agents.resize(2);
    script.agents[0].suit = unbound::suit::SuitType::k_light;
    script.agents[0].team = 1;
    script.agents[0].weapons = std::array<WeaponType, k_inventory_slot_count>{
        WeaponType::k_sword, WeaponType::k_pistol, WeaponType::k_chaingun_s,
        WeaponType::k_none,  WeaponType::k_none,   WeaponType::k_none};
    script.agents[1].suit = unbound::suit::SuitType::k_medium;
    script.agents[1].team = 2;
    script.agents[1].x_mm = 6000.0;
    script.actions.push_back(SceneAction{
        .kind = SceneAction::Kind::k_aim_at, .at_ms = 0, .agent = 0, .target_agent = 1});
    script.actions.push_back(
        SceneAction{.kind = SceneAction::Kind::k_switch,
                    .at_ms = 0,
                    .slot = static_cast<int>(unbound::InventorySlot::k_weapon_2),
                    .agent = 0});
    script.actions.push_back(SceneAction{
        .kind = SceneAction::Kind::k_fire_hold, .at_ms = 50, .duration_ms = 800, .agent = 0});
    script.until_ms = 1500;

    GameConfig const config;
    std::int64_t const last_tick = lastSceneTick(script);
    ASSERT_EQ(last_tick, 150);

    SceneSetup const setup = buildSceneSetup(script, flatFloor(), config);
    // The damage below proves nothing unless the ego really carries what agents[0] names.
    std::size_t const scripted_slot = static_cast<std::size_t>(unbound::InventorySlot::k_weapon_2);
    EXPECT_EQ(setup.world.agents[0].spawn.loadout.weapons[scripted_slot], WeaponType::k_chaingun_s);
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

// Smoke scenario (tools/scene_viewer/scenes/trace_b_shuriken_hit.sh's own args): agent 0 (heavy,
// team 1, shuriken launcher L in the large slot) aims at agent 1 (light, team 2, standing still 15m
// out on +x) from tick 0, switches to the large slot, and fires once at 50ms. Expect exactly the
// direct-hit damage line and NO
// explosion line at all (the shuriken has no splash -- yieldPropertiesForWeapon(referenceWeapon(the
// shuriken)).has_explosion is false), and a deterministic replay.
TEST(SceneTraceSmokeTest, ShurikenDirectHitDealsDamageWithNoExplosion) {
    SceneScript script;
    script.suit = unbound::suit::SuitType::k_heavy;
    script.weapons =
        std::array<WeaponType, k_inventory_slot_count>{WeaponType::k_sword,
                                                       WeaponType::k_pistol,
                                                       WeaponType::k_chaingun_s,
                                                       WeaponType::k_disc_launcher_m,
                                                       WeaponType::k_shuriken_launcher_l,
                                                       WeaponType::k_none};
    script.agents.resize(2);
    script.agents[0].suit = script.suit;
    script.agents[0].weapons = script.weapons;
    script.agents[0].grenade = script.grenade;
    script.agents[0].team = 1;
    script.agents[1].suit = unbound::suit::SuitType::k_light;
    script.agents[1].team = 2;
    script.agents[1].x_mm = 15000.0;
    script.actions.push_back(SceneAction{
        .kind = SceneAction::Kind::k_aim_at, .at_ms = 0, .agent = 0, .target_agent = 1});
    script.actions.push_back(
        SceneAction{.kind = SceneAction::Kind::k_switch,
                    .at_ms = 0,
                    .slot = static_cast<int>(unbound::InventorySlot::k_weapon_4),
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
    EXPECT_GT(hit_damage, 0) << trace;
    EXPECT_FALSE(found_explosion) << trace;

    EXPECT_EQ(firstDivergingTick(script, flatFloor(), config, last_tick), std::nullopt);
}

// Smoke scenario (tools/scene_viewer/scenes/trace_c_impaler_burst.sh's own args): agent 0 (medium,
// team 1, impaler M in the medium slot) aims at agent 1 (light, team 2, standing still 12m out on
// +x) from tick 0, switches to the medium slot, and holds fire from 50ms until halfway through the
// reload after its last round. Expect exactly `magazine` fire events, spaced one burst interval
// apart, starting at the fire-hold's own tick -- and, since the reload does not finish before
// fire_hold itself ends, no second burst at all over the whole run.
TEST(SceneTraceSmokeTest, ImpalerBurstFiresExactlyOneMagazineWithinTheDocumentedBurstWindow) {
    SceneScript script;
    script.suit = unbound::suit::SuitType::k_medium;
    script.ego_team = 1;
    script.weapons = std::array<WeaponType, k_inventory_slot_count>{
        WeaponType::k_sword,     WeaponType::k_pistol, WeaponType::k_chaingun_s,
        WeaponType::k_impaler_m, WeaponType::k_none,   WeaponType::k_none};
    script.agents.resize(2);
    script.agents[0].suit = script.suit;
    script.agents[0].weapons = script.weapons;
    script.agents[0].grenade = script.grenade;
    script.agents[1].suit = unbound::suit::SuitType::k_light;
    script.agents[1].team = 2;
    script.agents[1].x_mm = 12000.0;
    script.actions.push_back(SceneAction{
        .kind = SceneAction::Kind::k_aim_at, .at_ms = 0, .agent = 0, .target_agent = 1});
    script.actions.push_back(
        SceneAction{.kind = SceneAction::Kind::k_switch,
                    .at_ms = 0,
                    .slot = static_cast<int>(unbound::InventorySlot::k_weapon_3),
                    .agent = 0});
    std::int64_t const fire_start_ms = 50;
    std::int64_t const ns_per_ms = 1'000'000;
    std::int64_t const burst_ms =
        (unbound::magazineRounds(WeaponType::k_impaler_m) - 1) *
        toNanos(unbound::weapon::describe(WeaponType::k_impaler_m).cooldown) / ns_per_ms;
    std::int64_t const reload_ms =
        toNanos(unbound::magazineReload(WeaponType::k_impaler_m)) / ns_per_ms;
    script.actions.push_back(SceneAction{.kind = SceneAction::Kind::k_fire_hold,
                                         .at_ms = fire_start_ms,
                                         .duration_ms = burst_ms + reload_ms / 2,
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

    unbound::weapon::WeaponDescription const& spec =
        unbound::weapon::describe(WeaponType::k_impaler_m);
    std::int64_t const cooldown_ticks = toNanos(spec.cooldown) / k_test_tick_ns;
    std::int64_t const fire_start_tick = fire_start_ms / 10;

    ASSERT_EQ(fire_ticks.size(), static_cast<std::size_t>(unbound::magazineRounds(spec.type)))
        << trace;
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
    EXPECT_EQ(fire_line_count, static_cast<std::int64_t>(unbound::magazineRounds(spec.type)))
        << trace;

    EXPECT_EQ(firstDivergingTick(script, flatFloor(), config, last_tick), std::nullopt);
}

// Two trace scenes (tools/scene_viewer/scenes/trace_d_kinetic_conc.sh / trace_e_shock_drop.sh's
// own args): agent 1 (light, team 2, `flag=1` -- carries a freshly-seeded team-1 flag) stands still
// at x=4000mm; the ego (light, team 1, the arm's own grenade set to `impact:<payload>`) aims at
// agent 1 from tick 0 and charges/releases the arm's throw (`throw_hold` 600ms, past the arm's
// spin-up so releasing launches immediately). The direct hit forces the flag out (`event flag
// dropped 1 1 0`, FlagEventKind::k_dropped, agent 1, flag_team 1) -- this shared runner collects
// the flag's own x position every tick plus every tick a matching FlagEvent fires, for either
// payload.
SceneScript buildKineticOrShockFlagDropScript(unbound::weapon::PayloadType payload) {
    SceneScript script;
    script.suit = unbound::suit::SuitType::k_light;
    script.grenade =
        unbound::weapon::armThrowWeapon(unbound::weapon::ImpactBehavior::k_impact, payload);
    script.agents.resize(2);
    script.agents[0].suit = script.suit;
    script.agents[0].weapons = script.weapons;
    script.agents[0].grenade = script.grenade;
    script.agents[0].team = 1;
    script.agents[1].suit = unbound::suit::SuitType::k_light;
    script.agents[1].team = 2;
    script.agents[1].x_mm = 4000.0;
    script.agents[1].flag_team = 1;
    script.actions.push_back(SceneAction{
        .kind = SceneAction::Kind::k_aim_at, .at_ms = 0, .agent = 0, .target_agent = 1});
    script.actions.push_back(SceneAction{
        .kind = SceneAction::Kind::k_throw_hold, .at_ms = 0, .duration_ms = 600, .agent = 0});
    script.until_ms = 1500;
    return script;
}

// The in-place bound of a shock drop: the flag moves at most this far in the 50 ticks after the
// drop. A kinetic conc must move it farther.
constexpr double k_flag_dropped_in_place_mm = 500.0;

struct KineticOrShockDropRun {
    std::vector<double> flag_x_mm;
    std::vector<std::int64_t> drop_ticks;  // ticks whose events carried `k_dropped`, agent == 1
};

KineticOrShockDropRun runKineticOrShockFlagDropScene(SceneScript const& script,
                                                     GameConfig const& config,
                                                     std::int64_t last_tick) {
    SceneSetup const setup = buildSceneSetup(script, flatFloor(), config);
    WorldState world = setup.world;
    KineticOrShockDropRun run;
    for (std::int64_t tick = 0; tick <= last_tick; ++tick) {
        SceneTick const stepped = stepScene(script, world, setup.map, tick);
        world = stepped.world;
        run.flag_x_mm.push_back(world.flags.empty() ? 0.0
                                                    : static_cast<double>(toMillimeters(
                                                          world.flags[0].live.position.x)));
        for (FlagEvent const& e : stepped.events.flags) {
            if (e.kind == FlagEventKind::k_dropped && e.agent == 1) run.drop_ticks.push_back(tick);
        }
    }
    return run;
}

TEST(SceneTraceSmokeTest,
     KineticGrenadeDirectHitConcsTheFlagFartherThanAShockDropMayMoveItWithinFiftyTicks) {
    SceneScript const script =
        buildKineticOrShockFlagDropScript(unbound::weapon::PayloadType::k_impulse);
    GameConfig const config;
    std::int64_t const last_tick = lastSceneTick(script);

    KineticOrShockDropRun const run = runKineticOrShockFlagDropScene(script, config, last_tick);

    ASSERT_FALSE(run.drop_ticks.empty()) << "the kinetic direct hit never forced the flag drop";
    std::int64_t const drop_tick = run.drop_ticks.front();
    std::int64_t const later_tick =
        std::min<std::int64_t>(drop_tick + 50, static_cast<std::int64_t>(run.flag_x_mm.size()) - 1);
    ASSERT_GT(later_tick, drop_tick) << "the scene did not run 50 ticks past the drop";

    double const delta_mm = std::abs(run.flag_x_mm[later_tick] - run.flag_x_mm[drop_tick]);
    EXPECT_GT(delta_mm, k_flag_dropped_in_place_mm)
        << "a kinetic direct hit must conc the flag farther within 50 ticks of the drop than a "
           "shock hit's in-place drop may move it";

    EXPECT_EQ(firstDivergingTick(script, flatFloor(), config, last_tick), std::nullopt);
}

TEST(SceneTraceSmokeTest, ShockGrenadeDirectHitDropsTheFlagInPlaceWithinFiftyTicks) {
    SceneScript const script =
        buildKineticOrShockFlagDropScript(unbound::weapon::PayloadType::k_shock);
    GameConfig const config;
    std::int64_t const last_tick = lastSceneTick(script);

    KineticOrShockDropRun const run = runKineticOrShockFlagDropScene(script, config, last_tick);

    ASSERT_FALSE(run.drop_ticks.empty()) << "the shock direct hit never forced the flag drop";
    std::int64_t const drop_tick = run.drop_ticks.front();
    std::int64_t const later_tick =
        std::min<std::int64_t>(drop_tick + 50, static_cast<std::int64_t>(run.flag_x_mm.size()) - 1);
    ASSERT_GT(later_tick, drop_tick) << "the scene did not run 50 ticks past the drop";

    double const delta_mm = std::abs(run.flag_x_mm[later_tick] - run.flag_x_mm[drop_tick]);
    EXPECT_LE(delta_mm, k_flag_dropped_in_place_mm)
        << "a shock direct hit must drop the flag without extra impulse (stays within 500mm over "
           "the following 50 ticks)";

    EXPECT_EQ(firstDivergingTick(script, flatFloor(), config, last_tick), std::nullopt);
}

// Smoke scenario (tools/scene_viewer/scenes/trace_f_mine_alert.sh's own args): agent 0 (the ego,
// heavy, team 1) throws a ground mine at tick 0 (the arm places it ahead along its own default
// facing); agent 1 (light, the SAME team 1 -- no friend-or-foe) closes to well inside the mine's
// capture radius, holds, then retreats. Expects: a mine deployable exists; it stays inert (unarmed)
// for at least its whole k_mine_arm_delay_ns before `mine_armed` rises; and an explosion follows
// only once the teammate's own retreat begins (never before, from either the placer's earlier
// contact while placing it or the teammate's approach) -- a teammate retreating from an armed
// mine's alert detonates it exactly like anyone else.
TEST(SceneTraceSmokeTest, GroundMineArmsOnATimerAndDetonatesOnATeammatesRetreat) {
    SceneScript script;
    script.suit = unbound::suit::SuitType::k_heavy;
    script.grenade = unbound::weapon::armThrowWeapon(unbound::weapon::ImpactBehavior::k_placed,
                                                     unbound::weapon::PayloadType::k_explosive);
    script.agents.resize(2);
    script.agents[0].suit = script.suit;
    script.agents[0].weapons = script.weapons;
    script.agents[0].grenade = script.grenade;
    script.agents[0].team = 1;
    script.agents[1].suit = unbound::suit::SuitType::k_light;
    script.agents[1].team = 1;  // no friend-or-foe: same team as the placer
    script.agents[1].x_mm = 8000.0;
    script.actions.push_back(SceneAction{
        .kind = SceneAction::Kind::k_throw_hold, .at_ms = 0, .duration_ms = 600, .agent = 0});
    // The placer backs far away once the mine is placed, so it never again reads as the mine's own
    // nearest agent (see the scene script's own comment for why that matters).
    script.actions.push_back(SceneAction{.kind = SceneAction::Kind::k_move,
                                         .at_ms = 700,
                                         .duration_ms = 2000,
                                         .move_dir = 'b',
                                         .agent = 0});
    // The teammate closes in, holds well inside the capture radius, then retreats.
    script.actions.push_back(SceneAction{.kind = SceneAction::Kind::k_move,
                                         .at_ms = 0,
                                         .duration_ms = 400,
                                         .move_dir = 'b',
                                         .agent = 1});
    std::int64_t const retreat_start_ms = 4000;
    script.actions.push_back(SceneAction{.kind = SceneAction::Kind::k_move,
                                         .at_ms = retreat_start_ms,
                                         .duration_ms = 2000,
                                         .move_dir = 'f',
                                         .agent = 1});
    script.until_ms = 4300;

    GameConfig const config;
    std::int64_t const last_tick = lastSceneTick(script);

    SceneSetup const setup = buildSceneSetup(script, flatFloor(), config);
    WorldState world = setup.world;
    bool saw_mine = false;
    std::optional<std::int64_t> arm_tick;
    std::optional<std::int64_t> explosion_tick;
    for (std::int64_t tick = 0; tick <= last_tick; ++tick) {
        SceneTick const stepped = stepScene(script, world, setup.map, tick);
        for (DeployableState const& d : stepped.world.deployables) {
            if (d.spawn.kind != DeployableKind::k_mine) continue;
            saw_mine = true;
            if (!arm_tick.has_value() && d.live.mine_armed) arm_tick = tick;
        }
        if (!explosion_tick.has_value() && !stepped.events.explosions.empty()) {
            explosion_tick = tick;
        }
        world = stepped.world;
    }

    ASSERT_TRUE(saw_mine) << "the arm's ground_mine throw never placed a mine deployable";

    std::int64_t const min_arm_tick = toNanos(k_mine_arm_delay_ns) / k_test_tick_ns;
    ASSERT_TRUE(arm_tick.has_value()) << "the mine never armed";
    EXPECT_GE(*arm_tick, min_arm_tick)
        << "a mine must stay inert for its whole k_mine_arm_delay_ns before arming";

    std::int64_t const retreat_start_tick = retreat_start_ms / 10;
    ASSERT_TRUE(explosion_tick.has_value())
        << "the armed mine never detonated once its teammate retreated";
    EXPECT_GE(*explosion_tick, retreat_start_tick)
        << "no friend-or-foe: the mine must not detonate on the teammate's approach, only once it "
           "actually retreats";

    EXPECT_EQ(firstDivergingTick(script, flatFloor(), config, last_tick), std::nullopt);
}

}  // namespace
