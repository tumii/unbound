/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// sceneInputsForTick's `aim_lead` resolution (lead aim, melee facing, a pruned target, the
// laser tap that switches a guided heavy to unguided) and the end-to-end smoke: a medium leading a
// strafing medium at 50 m.

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tools/scene_viewer/scene_aim_lead.hpp"
#include "tools/scene_viewer/scene_map.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

namespace {

using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces) -- mm unqualified

using unbound::InventorySlot;
using unbound::PlayerControls;
using unbound::PlayerState;
using unbound::WorldInput;
using unbound::WorldState;
using unbound::tools::agentCapsuleCentre;
using unbound::tools::buildSceneSetup;
using unbound::tools::leadAim;
using unbound::tools::SceneAim;
using unbound::tools::sceneInputsForTick;
using unbound::tools::SceneScript;
using unbound::tools::SceneSetup;
using unbound::tools::stepScene;
using unbound::weapon::WeaponType;

SceneScript parsed(std::vector<std::string_view> args) {
    args.insert(args.begin(), {"--out", "/tmp/s"});
    std::variant<SceneScript, std::string> result = unbound::tools::parseSceneArgs(args);
    if (std::holds_alternative<std::string>(result)) {
        ADD_FAILURE() << "parse failed: " << std::get<std::string>(result);
        SceneScript fallback;
        fallback.agents.resize(1);
        return fallback;
    }
    return std::get<SceneScript>(std::move(result));
}

SceneSetup setupOf(SceneScript const& script) {
    return buildSceneSetup(script, unbound::flatFloor(), unbound::GameConfig{});
}

PlayerControls const& controlsOf(WorldInput const& input, std::size_t k) {
    return input.agent_inputs[k].controls;
}

// `aim_at`'s facing of `target`'s capsule centre from `shooter`'s eye.
std::pair<std::uint16_t, std::int16_t> facing(PlayerState const& shooter,
                                              PlayerState const& target) {
    auto const centre = agentCapsuleCentre(target);
    auto const eye = unbound::eyePoint(shooter);
    double const dx =
        static_cast<double>(unbound::toMillimeters(centre.x)) - eye.x.numerical_value_in(mm);
    double const dy =
        static_cast<double>(unbound::toMillimeters(centre.y)) - eye.y.numerical_value_in(mm);
    double const dz =
        static_cast<double>(unbound::toMillimeters(centre.z)) - eye.z.numerical_value_in(mm);
    return {unbound::yawToQuantum(std::atan2(dy, dx)),
            unbound::pitchToQuantum(std::atan2(dz, std::hypot(dx, dy)))};
}

constexpr std::uint8_t slotIndex(InventorySlot slot) { return static_cast<std::uint8_t>(slot); }

TEST(SceneInputsAimLeadTest, AWeaponHeldTakesViewAndAimFromLeadAim) {
    SceneScript const script =
        parsed({"--suit", "medium", "--weapons", "sword,disc_launcher_m", "--slot", "1", "--agent",
                "suit=medium,x=30000,y=4000,yaw=180", "--do", "aim_lead:1@0"});
    SceneSetup const setup = setupOf(script);
    ASSERT_EQ(setup.world.agents.size(), 2u);
    std::optional<SceneAim> const lead = leadAim(
        setup.world.agents[0], setup.world.agents[0].live.slots.current, setup.world.agents[1]);
    ASSERT_TRUE(lead.has_value());
    WorldInput const input = sceneInputsForTick(script, setup.world, 0);
    ASSERT_EQ(input.agent_inputs.size(), 2u);
    PlayerControls const& controls = controlsOf(input, 0);
    EXPECT_EQ(controls.view_yaw, lead->view_yaw);
    EXPECT_EQ(controls.view_pitch, lead->view_pitch);
    ASSERT_TRUE(controls.aim_target.has_value());
    EXPECT_EQ(controls.aim_target->x, lead->aim_target.x);
    EXPECT_EQ(controls.aim_target->y, lead->aim_target.y);
    EXPECT_EQ(controls.aim_target->z, lead->aim_target.z);
}

TEST(SceneInputsAimLeadTest, WithMeleeHeldItFacesTheTargetAsAimAtDoes) {
    SceneScript const script =
        parsed({"--suit", "medium", "--weapons", "sword,disc_launcher_m", "--slot", "0", "--agent",
                "suit=medium,x=30000,y=4000,yaw=180", "--do", "aim_lead:1@0"});
    SceneSetup const setup = setupOf(script);
    ASSERT_EQ(setup.world.agents.size(), 2u);
    ASSERT_EQ(setup.world.agents[0].live.slots.current, slotIndex(InventorySlot::k_melee));
    WorldInput const input = sceneInputsForTick(script, setup.world, 0);
    PlayerControls const& controls = controlsOf(input, 0);
    auto const [yaw, pitch] = facing(setup.world.agents[0], setup.world.agents[1]);
    EXPECT_EQ(controls.view_yaw, yaw);
    EXPECT_EQ(controls.view_pitch, pitch);
    auto const centre = agentCapsuleCentre(setup.world.agents[1]);
    ASSERT_TRUE(controls.aim_target.has_value());
    EXPECT_EQ(controls.aim_target->x, centre.x);
    EXPECT_EQ(controls.aim_target->y, centre.y);
    EXPECT_EQ(controls.aim_target->z, centre.z);
}

TEST(SceneInputsAimLeadTest, APrunedTargetTakesTheLookRay) {
    SceneScript const script =
        parsed({"--suit", "medium", "--weapons", "sword,disc_launcher_m", "--slot", "1", "--agent",
                "suit=medium,x=30000,y=4000,yaw=180", "--do", "aim_lead:1@0"});
    SceneSetup const setup = setupOf(script);
    ASSERT_EQ(setup.world.agents.size(), 2u);
    WorldState pruned = setup.world;
    pruned.agents.pop_back();
    WorldInput const input = sceneInputsForTick(script, pruned, 0);
    ASSERT_EQ(input.agent_inputs.size(), 1u);
    PlayerControls const& controls = controlsOf(input, 0);
    unbound::PlayerInputState const plain = unbound::tools::inputForTick(script, 0, 0);
    EXPECT_EQ(controls.view_yaw, plain.controls.view_yaw);
    EXPECT_EQ(controls.view_pitch, plain.controls.view_pitch);
    auto const ray =
        unbound::tools::aimTargetFor(pruned.agents[0], controls.view_yaw, controls.view_pitch);
    ASSERT_TRUE(controls.aim_target.has_value());
    EXPECT_EQ(controls.aim_target->x, ray.x);
    EXPECT_EQ(controls.aim_target->y, ray.y);
    EXPECT_EQ(controls.aim_target->z, ray.z);
}

// Steps `script` for up to `ticks`, recording on which ticks the ego's input held the laser and
// the ego's `!guided` after each step.
struct TapRun {
    std::vector<std::int64_t> tap_ticks;
    std::vector<bool> latch_after;  ///< indexed by tick
};

TapRun runTaps(SceneScript const& script, int ticks) {
    SceneSetup const setup = setupOf(script);
    WorldState world = setup.world;
    TapRun run;
    for (std::int64_t tick = 0; tick < ticks; ++tick) {
        if (world.agents.empty()) break;
        WorldInput const input = sceneInputsForTick(script, world, tick);
        if (controlsOf(input, 0).laser_held) run.tap_ticks.push_back(tick);
        world = stepScene(script, world, setup.map, tick).world;
        run.latch_after.push_back(!world.agents.empty() && !world.agents[0].live.look.guided);
    }
    return run;
}

std::vector<std::string_view> tapArgs(std::string_view suit, std::string_view weapons) {
    return {"--suit", suit,          "--weapons", weapons,
            "--slot", "1",           "--agent",   "suit=medium,x=40000,y=3000,yaw=180",
            "--do",   "aim_lead:1@0"};
}

TEST(SceneInputsAimLeadTest, AnUnguidedHeavysGrenadeLauncherNeverTaps) {
    SceneScript const script = parsed(tapArgs("heavy", "sword,grenade_launcher_l"));
    ASSERT_EQ(setupOf(script).world.agents[0].spawn.loadout.weapons[1],
              WeaponType::k_grenade_launcher_l);
    TapRun const run = runTaps(script, 400);
    EXPECT_TRUE(run.tap_ticks.empty());
    for (std::size_t t = 0; t < run.latch_after.size(); ++t) EXPECT_TRUE(run.latch_after[t]) << t;
}

TEST(SceneInputsAimLeadTest, AGuidedHeavysGrenadeLauncherTapsTheLaserOnceAndGoesUnguided) {
    std::vector<std::string_view> args = tapArgs("heavy", "sword,grenade_launcher_l");
    args.push_back("--do");
    args.push_back("laser:10@0");
    SceneScript const script = parsed(args);
    TapRun const run = runTaps(script, 400);
    ASSERT_FALSE(run.tap_ticks.empty());
    ASSERT_EQ(run.tap_ticks.front(), 0) << "the scripted tap switches guided on";
    ASSERT_FALSE(run.latch_after.empty());
    EXPECT_FALSE(run.latch_after[0]) << "guided after the scripted tap";
    ASSERT_EQ(run.tap_ticks.size(), 2u) << "expected exactly one aim_lead tap within 400 ticks";
    std::int64_t const tap = run.tap_ticks[1];
    ASSERT_LT(static_cast<std::size_t>(tap), run.latch_after.size());
    for (std::size_t t = static_cast<std::size_t>(tap); t < run.latch_after.size(); ++t) {
        EXPECT_TRUE(run.latch_after[t]) << t;
    }
}

TEST(SceneInputsAimLeadTest, AMediumSuitNeverTaps) {
    SceneScript const script = parsed(tapArgs("medium", "sword,grenade_launcher_m"));
    ASSERT_EQ(setupOf(script).world.agents[0].spawn.loadout.weapons[1],
              WeaponType::k_grenade_launcher_m);
    EXPECT_TRUE(runTaps(script, 400).tap_ticks.empty());
}

TEST(SceneInputsAimLeadTest, AHeavysDiscLauncherNeverTaps) {
    SceneScript const script = parsed(tapArgs("heavy", "sword,disc_launcher_l"));
    ASSERT_EQ(setupOf(script).world.agents[0].spawn.loadout.weapons[1],
              WeaponType::k_disc_launcher_l);
    EXPECT_TRUE(runTaps(script, 400).tap_ticks.empty());
}

// -- Smoke ---------------------------------------------------------------------------------------

struct DuelOutcome {
    int direct_hits = 0;  ///< projectile DamageEvents from 0 on 1 with amount > 0
    bool target_died = false;
};

DuelOutcome strafeDuel(std::string_view aim_action) {
    std::string const actions =
        "0:" + std::string(aim_action) + ":1@0,0:fire_hold:6000@500,1:move:l:6500@0";
    SceneScript const script =
        parsed({"--map", "flat", "--suit", "medium", "--ego-team", "1", "--weapons",
                "sword,pistol,impaler_m", "--slot", "2", "--agent",
                "suit=medium,team=2,x=50000,y=0,yaw=180", "--do", actions, "--until", "6500"});
    unbound::GameMap const map = unbound::tools::resolveSceneMap(script.map_name);
    SceneSetup const setup = buildSceneSetup(script, map, unbound::GameConfig{});
    WorldState world = setup.world;
    DuelOutcome outcome;
    for (std::int64_t tick = 0; tick < 650; ++tick) {
        unbound::tools::SceneTick const stepped = stepScene(script, world, setup.map, tick);
        for (unbound::DamageEvent const& hit : stepped.events.damage) {
            if (hit.source == unbound::DamageSource::k_projectile && hit.source_owner == 0 &&
                hit.target_agent == 1 && hit.amount > 0) {
                ++outcome.direct_hits;
            }
        }
        for (unbound::DeathEvent const& death : stepped.events.deaths) {
            if (death.victim == 1) outcome.target_died = true;
        }
        world = stepped.world;
    }
    return outcome;
}

TEST(SceneAimLeadSmokeTest, LeadingAStrafingMediumHitsMoreThanAimAtAndKillsIt) {
    DuelOutcome const lead = strafeDuel("aim_lead");
    DuelOutcome const plain = strafeDuel("aim_at");
    EXPECT_GT(lead.direct_hits, plain.direct_hits);
    EXPECT_TRUE(lead.target_died);
}

}  // namespace
