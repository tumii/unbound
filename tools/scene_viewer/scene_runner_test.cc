/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/scene_viewer/scene_runner.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <numbers>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/physics/laser_ray.hpp"
#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/render/look_at.hpp"
#include "src/unbound/shell/spawn_hold.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/color_scheme.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "src/unbound/world/viewer_stage.hpp"
#include "tools/scene_viewer/scene_map.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/flag.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace {

using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces) -- mm, s, ... unqualified

using unbound::ArmItem;
using unbound::DamageEvent;
using unbound::DamageSource;
using unbound::DeployableKind;
using unbound::DeployableState;
using unbound::ExactLength;
using unbound::exactLengthFromMm;
using unbound::ExactSpeed;
using unbound::FireEvent;
using unbound::FlagPhase;
using unbound::FlagState;
using unbound::flagTeam;
using unbound::flatFloor;
using unbound::GameConfig;
using unbound::InventorySlot;
using unbound::isZoneFlag;
using unbound::k_inventory_slot_count;
using unbound::Loadout;
using unbound::PlayerState;
using unbound::ProjectileState;
using unbound::tickFromNanos;
using unbound::toMillimeters;
using unbound::validateLoadout;
using unbound::Vec3;
using unbound::Vec3Point;
using unbound::worldSignature;
using unbound::WorldState;
using unbound::WorldStepEvents;
using unbound::yawToQuantum;
using unbound::tools::agentCapsuleCentre;
using unbound::tools::aimTargetFor;
using unbound::tools::appendTrace;
using unbound::tools::buildSceneSetup;
using unbound::tools::firstDivergingSignature;
using unbound::tools::firstDivergingTick;
using unbound::tools::k_aim_distance_mm;
using unbound::tools::lastSceneTick;
using unbound::tools::SceneAction;
using unbound::tools::SceneCamera;
using unbound::tools::sceneInputsForTick;
using unbound::tools::SceneScript;
using unbound::tools::SceneSetup;
using unbound::tools::sceneShotsInTick;
using unbound::tools::stepScene;
using unbound::weapon::ImpactBehavior;
using unbound::weapon::PayloadType;
using unbound::weapon::ProjectileType;
using unbound::weapon::WeaponType;

// -- buildSceneSetup ------------------------------------------------------------------------

TEST(BuildSceneSetupTest, AgentsGetSequentialIdsAndTheirOwnTeams) {
    SceneScript script;
    script.agents.resize(3);
    script.agents[1].team = 2;
    script.agents[2].team = 3;

    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    ASSERT_EQ(setup.world.agents.size(), 3u);
    for (std::uint64_t i = 0; i < 3; ++i) {
        EXPECT_EQ(setup.world.agents[i].spawn.agent_id, i);
    }
    EXPECT_EQ(setup.world.agents[1].spawn.team_id, 2);
    EXPECT_EQ(setup.world.agents[2].spawn.team_id, 3);
}

TEST(BuildSceneSetupTest, YawDegBecomesTheSameQuantumAngleHppWouldProduce) {
    SceneScript script;
    script.agents.resize(2);
    script.agents[1].yaw_deg = 90.0;

    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    EXPECT_EQ(setup.world.agents[1].live.look.view_yaw, yawToQuantum(std::numbers::pi / 2.0));
}

TEST(BuildSceneSetupTest, NoZGivenRestsOnTheFlatFloorsSurface) {
    SceneScript script;
    script.agents.resize(2);
    script.agents[1].x_mm = 1234.0;
    script.agents[1].y_mm = -500.0;

    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    // flatFloor()'s ground is 0 mm everywhere.
    EXPECT_EQ(toMillimeters(setup.world.agents[1].live.body.position.z), 0);
}

TEST(BuildSceneSetupTest, ExplicitZOverridesTheSurface) {
    SceneScript script;
    script.agents.resize(2);
    script.agents[1].z_mm = 4000.0;

    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    EXPECT_EQ(toMillimeters(setup.world.agents[1].live.body.position.z), 4000);
}

// --flag-ahead seeds exactly one team-2 home flag that many mm along +x from the ego's spawn, at
// its height, and the ego does not carry it.
TEST(BuildSceneSetupTest, FlagAheadSeedsOneTeamTwoHomeFlagStraightAheadOfTheEgo) {
    SceneScript script;
    script.agents.resize(1);
    script.flag_ahead_mm = 1800.0;

    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    ASSERT_EQ(setup.world.flags.size(), 1u);
    FlagState const& flag = setup.world.flags[0];
    PlayerState const& ego = setup.world.agents[0];
    EXPECT_EQ(flag.spawn.team_id, 2);
    EXPECT_EQ(flag.live.phase, FlagPhase::k_home);
    EXPECT_EQ(toMillimeters(flag.spawn.stand.x) - toMillimeters(ego.live.body.position.x), 1800);
    EXPECT_EQ(toMillimeters(flag.spawn.stand.y), toMillimeters(ego.live.body.position.y));
    EXPECT_EQ(toMillimeters(flag.spawn.stand.z), toMillimeters(ego.live.body.position.z));
    EXPECT_EQ(toMillimeters(flag.live.position.x), toMillimeters(flag.spawn.stand.x));
    EXPECT_NE(ego.live.arm.item, ArmItem::k_flag);
}

// --zone-owner makes the --flag-ahead flag zone 0's with that owner, on a map without zones too,
// and leaves its stand and phase as they are without the option.
TEST(BuildSceneSetupTest, ZoneOwnerMakesTheFlagAheadZoneZerosFlagOfThatOwner) {
    SceneScript script;
    script.agents.resize(1);
    script.flag_ahead_mm = 1800.0;
    SceneSetup const plain = buildSceneSetup(script, flatFloor(), GameConfig{});
    ASSERT_EQ(plain.world.flags.size(), 1u);
    EXPECT_FALSE(isZoneFlag(plain.world.flags[0]));
    EXPECT_EQ(flagTeam(plain.world.flags[0]), 2);

    for (int const owner : {0, 1, 2, 3, 4}) {
        SCOPED_TRACE(owner);
        script.zone_owner = owner;
        SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
        ASSERT_EQ(setup.world.flags.size(), 1u);
        FlagState const& flag = setup.world.flags[0];
        EXPECT_EQ(flag.spawn.team_id, 0);
        EXPECT_EQ(flag.spawn.zone_index, 0);
        EXPECT_EQ(flag.live.owner_team, owner);
        EXPECT_EQ(flag.live.phase, FlagPhase::k_home);
        FlagState const& unstaged = plain.world.flags[0];
        EXPECT_QUANTITY_EQ(flag.spawn.stand.x, unstaged.spawn.stand.x);
        EXPECT_QUANTITY_EQ(flag.spawn.stand.y, unstaged.spawn.stand.y);
        EXPECT_QUANTITY_EQ(flag.spawn.stand.z, unstaged.spawn.stand.z);
        EXPECT_QUANTITY_EQ(flag.live.position.x, unstaged.live.position.x);
        EXPECT_NE(setup.world.agents[0].live.arm.item, ArmItem::k_flag);
    }
}

TEST(BuildSceneSetupTest, ZoneOwnerWithoutFlagAheadSeedsNoFlag) {
    SceneScript script;
    script.agents.resize(1);
    script.zone_owner = 1;
    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    EXPECT_TRUE(setup.world.flags.empty());
}

TEST(BuildSceneSetupTest, WithoutFlagAheadOrFlagsNoFlagIsSeeded) {
    SceneScript script;
    script.agents.resize(1);
    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    EXPECT_TRUE(setup.world.flags.empty());
}

TEST(BuildSceneSetupTest, FlagTeamSeedsACarriedFlagHeldByThatAgent) {
    SceneScript script;
    script.agents.resize(2);
    script.agents[1].flag_team = 2;

    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    ASSERT_EQ(setup.world.agents.size(), 2u);
    EXPECT_EQ(setup.world.agents[1].live.arm.item, ArmItem::k_flag);

    bool found = false;
    for (FlagState const& flag : setup.world.flags) {
        if (flag.live.phase != FlagPhase::k_carried) continue;
        if (flag.live.holder != setup.world.agents[1].spawn.agent_id) continue;
        found = true;
        EXPECT_EQ(flag.spawn.team_id, 2);
    }
    EXPECT_TRUE(found);
}

// armor_pct/energy_pct: llround(full x pct / 100) of the agent's own spawned value, per suit.
TEST(BuildSceneSetupTest, ArmorAndEnergyPercentScaleEachSuitsFullValues) {
    for (unbound::suit::SuitType const suit :
         {unbound::suit::SuitType::k_light, unbound::suit::SuitType::k_medium,
          unbound::suit::SuitType::k_heavy}) {
        SceneScript full;
        full.agents.resize(2);
        full.agents[1].suit = suit;
        SceneSetup const base = buildSceneSetup(full, flatFloor(), GameConfig{});
        std::int32_t const full_armor = base.world.agents[1].live.vitals.armor;
        std::int32_t const full_energy = base.world.agents[1].live.vitals.energy;
        ASSERT_GT(full_armor, 0);
        ASSERT_GT(full_energy, 0);
        for (int const pct : {1, 30, 33, 99, 100}) {
            SceneScript staged = full;
            staged.agents[1].armor_pct = pct;
            staged.agents[1].energy_pct = pct;
            SceneSetup const setup = buildSceneSetup(staged, flatFloor(), GameConfig{});
            EXPECT_EQ(setup.world.agents[1].live.vitals.armor,
                      std::llround(full_armor * pct / 100.0))
                << static_cast<int>(suit) << " " << pct;
            EXPECT_EQ(setup.world.agents[1].live.vitals.energy,
                      std::llround(full_energy * pct / 100.0))
                << static_cast<int>(suit) << " " << pct;
        }
    }
}

// hold_ms: the agent starts held for unbound::spawnHoldFromDelay(ms / 1000); unset means no hold.
TEST(BuildSceneSetupTest, AgentHoldStartsThatAgentInsideASpawnHold) {
    for (int const ms : {1, 1500, 10000}) {
        SceneScript script;
        script.agents.resize(3);
        script.agents[1].hold_ms = ms;
        SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
        EXPECT_EQ(setup.world.agents[1].live.vitals.spawn_hold_remaining_ns,
                  unbound::spawnHoldFromDelay(ms / 1000.0))
            << ms;
        EXPECT_EQ(setup.world.agents[2].live.vitals.spawn_hold_remaining_ns, 0 * ns) << ms;
    }
}

TEST(BuildSceneSetupTest, NoAgentIsHeldWithoutHoldAndTheEgoNeverIs) {
    SceneScript script;
    script.agents.resize(2);
    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    for (auto const& agent : setup.world.agents) {
        EXPECT_EQ(agent.live.vitals.spawn_hold_remaining_ns, 0 * ns);
    }
    SceneScript const parsed = [] {
        auto const result = unbound::tools::parseSceneArgs(
            {"--out", "/tmp/s", "--agent", "hold=800", "--agent", "x=1"});
        EXPECT_TRUE(std::holds_alternative<SceneScript>(result));
        return std::get<SceneScript>(result);
    }();
    SceneSetup const held = buildSceneSetup(parsed, flatFloor(), GameConfig{});
    ASSERT_FALSE(held.world.agents.empty());
    EXPECT_EQ(held.world.agents[0].live.vitals.spawn_hold_remaining_ns, 0 * ns);
}

TEST(BuildSceneSetupTest, ZeroEnergyPercentEmptiesEnergyAndLeavesArmorFull) {
    SceneScript script;
    script.agents.resize(1);
    SceneSetup const base = buildSceneSetup(script, flatFloor(), GameConfig{});
    script.agents[0].energy_pct = 0;
    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    EXPECT_EQ(setup.world.agents[0].live.vitals.energy, 0);
    EXPECT_EQ(setup.world.agents[0].live.vitals.armor, base.world.agents[0].live.vitals.armor);
}

TEST(BuildSceneSetupTest, StagingOneAgentLeavesTheOthersFull) {
    SceneScript script;
    script.agents.resize(2);
    SceneSetup const base = buildSceneSetup(script, flatFloor(), GameConfig{});
    script.agents[0].armor_pct = 50;
    script.agents[0].energy_pct = 50;
    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    EXPECT_EQ(setup.world.agents[1].live.vitals.armor, base.world.agents[1].live.vitals.armor);
    EXPECT_EQ(setup.world.agents[1].live.vitals.energy, base.world.agents[1].live.vitals.energy);
    EXPECT_LT(setup.world.agents[0].live.vitals.armor, base.world.agents[0].live.vitals.armor);
}

// shield_pct: llround(spawned x pct / 100) per suit, with the regen gate closed at world.tick.
TEST(BuildSceneSetupTest, ShieldPercentScalesEachSuitsSpawnedShieldAndStampsLastDamage) {
    for (unbound::suit::SuitType const suit :
         {unbound::suit::SuitType::k_light, unbound::suit::SuitType::k_medium,
          unbound::suit::SuitType::k_heavy}) {
        SceneScript full;
        full.agents.resize(2);
        full.agents[1].suit = suit;
        SceneSetup const base = buildSceneSetup(full, flatFloor(), GameConfig{});
        auto const& base_vitals = base.world.agents[1].live.vitals;
        ASSERT_GT(base_vitals.shield, 0);
        for (int const pct : {0, 37, 100}) {
            SceneScript staged = full;
            staged.agents[1].shield_pct = pct;
            SceneSetup const setup = buildSceneSetup(staged, flatFloor(), GameConfig{});
            auto const& vitals = setup.world.agents[1].live.vitals;
            EXPECT_EQ(vitals.shield, std::llround(base_vitals.shield * pct / 100.0))
                << static_cast<int>(suit) << " " << pct;
            ASSERT_TRUE(vitals.last_damage.has_value()) << static_cast<int>(suit) << " " << pct;
            EXPECT_EQ(*vitals.last_damage, setup.world.tick);
            EXPECT_EQ(vitals.armor, base_vitals.armor);
            EXPECT_EQ(vitals.energy, base_vitals.energy);
        }
    }
}

TEST(BuildSceneSetupTest, AgentWithoutShieldKeyKeepsSpawnedShieldAndNoDamageTime) {
    SceneScript script;
    script.agents.resize(2);
    SceneSetup const base = buildSceneSetup(script, flatFloor(), GameConfig{});
    EXPECT_FALSE(base.world.agents[0].live.vitals.last_damage.has_value());
    EXPECT_FALSE(base.world.agents[1].live.vitals.last_damage.has_value());
    script.agents[0].shield_pct = 20;
    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    EXPECT_EQ(setup.world.agents[1].live.vitals.shield, base.world.agents[1].live.vitals.shield);
    EXPECT_FALSE(setup.world.agents[1].live.vitals.last_damage.has_value());
}

// --ego-flag sets agents[0].flag_team: the ego carries it like any `--agent flag=` agent.
TEST(BuildSceneSetupTest, EgoFlagSeedsACarriedFlagHeldByTheEgo) {
    std::variant<SceneScript, std::string> const parsed =
        unbound::tools::parseSceneArgs({"--out", "/tmp/s", "--ego-team", "1", "--ego-flag", "2"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(parsed));
    SceneSetup const setup =
        buildSceneSetup(std::get<SceneScript>(parsed), flatFloor(), GameConfig{});
    ASSERT_FALSE(setup.world.agents.empty());
    PlayerState const& ego = setup.world.agents[0];
    EXPECT_EQ(ego.live.arm.item, ArmItem::k_flag);
    int carried = 0;
    for (FlagState const& flag : setup.world.flags) {
        if (flag.live.phase != FlagPhase::k_carried) continue;
        ++carried;
        EXPECT_EQ(flag.live.holder, ego.spawn.agent_id);
        EXPECT_EQ(flag.spawn.team_id, 2);
    }
    EXPECT_EQ(carried, 1);
}

// An invalid per-agent weapons list (a large-only weapon in the small slot) still yields a
// validateLoadout-satisfying agent -- buildSceneSetup's own sanitizeLoadout step for i >= 1.
TEST(BuildSceneSetupTest, InvalidWeaponsListIsSanitizedIntoAValidLoadout) {
    SceneScript script;
    script.agents.resize(2);
    script.agents[1].suit = unbound::suit::SuitType::k_light;
    std::array<WeaponType, k_inventory_slot_count> bad_weapons{};
    bad_weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] = WeaponType::k_mortar;
    script.agents[1].weapons = bad_weapons;

    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    PlayerState const& agent = setup.world.agents[1];
    Loadout loadout{agent.spawn.suit_type, agent.spawn.loadout.weapons};
    setArmChoices(loadout, agent.live.arm.item, unbound::weapon::behavior(agent.spawn.arm_weapon),
                  unbound::weapon::payload(agent.spawn.arm_weapon),
                  agent.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)]);
    EXPECT_TRUE(validateLoadout(loadout));
    EXPECT_NE(agent.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)],
              WeaponType::k_mortar);
}

// -- aimTargetFor -----------------------------------------------------------------------------

TEST(AimTargetForTest, LiesOnTheEyeRayWhenLookingLevelUpAndDown) {
    PlayerState agent;
    agent.spawn.suit_type = unbound::suit::SuitType::k_medium;
    agent.live.body.position = Vec3Point<ExactLength>{1000 * mm, -2000 * mm, 300 * mm};
    for (double const pitch : {0.0, std::numbers::pi / 4.0, -std::numbers::pi / 4.0}) {
        std::uint16_t const yaw = yawToQuantum(0.7);
        std::int16_t const pitch_q = unbound::pitchToQuantum(pitch);
        Vec3Point<ExactLength> const target = aimTargetFor(agent, yaw, pitch_q);
        Vec3<unbound::Length> const eye = eyePoint(agent);
        Vec3<double> const dir = unbound::aimDirFromYawPitch(unbound::yawFromQuantum(yaw),
                                                             unbound::pitchFromQuantum(pitch_q));
        Vec3<unbound::Length> const offset =
            Vec3<unbound::Length>{target.x, target.y, target.z} - eye;
        Vec3<unbound::Length> const off_ray = offset - dir * dot(offset, dir);
        EXPECT_QUANTITY_NEAR(0.0 * mm, magnitude(off_ray), 1.0 * mm) << pitch;
        EXPECT_QUANTITY_NEAR(k_aim_distance_mm * mm, dot(offset, dir), 1.0 * mm) << pitch;
    }
}

// -- sceneInputsForTick -------------------------------------------------------------------------

TEST(SceneInputsForTickTest, AimAtResolvesToTheTargetsCapsuleCentreAndFacesIt) {
    SceneScript script;
    script.agents.resize(2);
    script.agents[0].suit = unbound::suit::SuitType::k_light;
    script.agents[1].suit = unbound::suit::SuitType::k_medium;
    script.agents[1].y_mm = 6000.0;
    script.actions.push_back(SceneAction{
        .kind = SceneAction::Kind::k_aim_at, .at_ms = 0, .agent = 0, .target_agent = 1});

    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    ASSERT_EQ(setup.world.agents.size(), 2u);

    unbound::WorldInput const input = sceneInputsForTick(script, setup.world, 0);
    ASSERT_EQ(input.agent_inputs.size(), 2u);

    Vec3Point<ExactLength> const expected_centre = agentCapsuleCentre(setup.world.agents[1]);
    unbound::PlayerInputState const aimer_input{
        input.agent_inputs[0].controls,
        std::get<unbound::PlayerIntents>(input.agent_inputs[0].decisions)};
    EXPECT_QUANTITY_EQ(expected_centre.x, aimer_input.controls.aim_target->x);
    EXPECT_QUANTITY_EQ(expected_centre.y, aimer_input.controls.aim_target->y);
    EXPECT_QUANTITY_EQ(expected_centre.z, aimer_input.controls.aim_target->z);
    unbound::Vec3<unbound::Length> const eye = unbound::eyePoint(setup.world.agents[0]);
    double const dx =
        static_cast<double>(toMillimeters(expected_centre.x)) - eye.x.numerical_value_in(mm);
    double const dy =
        static_cast<double>(toMillimeters(expected_centre.y)) - eye.y.numerical_value_in(mm);
    double const dz =
        static_cast<double>(toMillimeters(expected_centre.z)) - eye.z.numerical_value_in(mm);
    EXPECT_EQ(aimer_input.controls.view_yaw, yawToQuantum(std::atan2(dy, dx)));
    EXPECT_EQ(aimer_input.controls.view_pitch,
              unbound::pitchToQuantum(std::atan2(dz, std::hypot(dx, dy))));
}

namespace {

// One flat layer at z = 0, 4 m cells, 81 x 81 vertices (320 m square): room for a 150 m sight
// line on level ground.
unbound::GameMap wideLevelMap() {
    constexpr std::uint32_t k_n = 81;
    constexpr double k_cell = 4000.0;
    unbound::GameMap map;
    unbound::map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(unbound::map_fixtures_detail::buildLayer(
        k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    unbound::buildRegionIndex(&map);
    return map;
}

}  // namespace

// The facing rule seen end to end: the angles sceneInputsForTick gives the acting agent, applied
// to it, put a laser ray from its eye on the target, near and far, for every suit pairing.
TEST(SceneInputsForTickTest, AimAtFacingPutsTheEyeLaserOnTheTargetForEverySuitPair) {
    using unbound::suit::SuitType;
    unbound::GameMap const map = wideLevelMap();
    double const bearing = 0.3;
    for (SuitType acting : {SuitType::k_light, SuitType::k_medium, SuitType::k_heavy}) {
        for (SuitType target : {SuitType::k_light, SuitType::k_medium, SuitType::k_heavy}) {
            for (double distance_mm : {6000.0, 150'000.0}) {
                SCOPED_TRACE(::testing::Message()
                             << "acting " << static_cast<int>(acting) << " target "
                             << static_cast<int>(target) << " distance " << distance_mm);
                SceneScript script;
                script.agents.resize(2);
                script.agents[0].suit = acting;
                script.agents[0].x_mm = -74'000.0;
                script.agents[1].suit = target;
                script.agents[1].x_mm = -74'000.0 + distance_mm * std::cos(bearing);
                script.agents[1].y_mm = distance_mm * std::sin(bearing);
                script.actions.push_back(SceneAction{.kind = SceneAction::Kind::k_aim_at,
                                                     .at_ms = 0,
                                                     .agent = 0,
                                                     .target_agent = 1});
                SceneSetup const setup = buildSceneSetup(script, map, GameConfig{});
                ASSERT_EQ(setup.world.agents.size(), 2u);
                unbound::WorldInput const input = sceneInputsForTick(script, setup.world, 0);
                ASSERT_EQ(input.agent_inputs.size(), 2u);
                auto const& controls = input.agent_inputs[0].controls;

                PlayerState const& aimer = setup.world.agents[0];
                Vec3Point<ExactLength> const centre = agentCapsuleCentre(setup.world.agents[1]);
                Vec3<unbound::Length> const eye = unbound::eyePoint(aimer);
                double const dx =
                    static_cast<double>(toMillimeters(centre.x)) - eye.x.numerical_value_in(mm);
                double const dy =
                    static_cast<double>(toMillimeters(centre.y)) - eye.y.numerical_value_in(mm);
                double const dz =
                    static_cast<double>(toMillimeters(centre.z)) - eye.z.numerical_value_in(mm);
                EXPECT_EQ(controls.view_yaw, yawToQuantum(std::atan2(dy, dx)));
                EXPECT_EQ(controls.view_pitch,
                          unbound::pitchToQuantum(std::atan2(dz, std::hypot(dx, dy))));

                PlayerState turned = aimer;
                turned.live.look.view_yaw = controls.view_yaw;
                turned.live.look.view_pitch = controls.view_pitch;
                unbound::LaserRayHit const hit = unbound::castLaserRay(
                    setup.world.agents, map, aimer.spawn.agent_id, unbound::eyePoint(turned),
                    unbound::aimDirFromYawPitch(unbound::yawFromQuantum(controls.view_yaw),
                                                unbound::pitchFromQuantum(controls.view_pitch)),
                    unbound::k_marker_laser_range_mm, unbound::k_marker_laser_solid_step_mm);
                ASSERT_TRUE(hit.agent_id.has_value());
                EXPECT_EQ(*hit.agent_id, setup.world.agents[1].spawn.agent_id);
            }
        }
    }
}

TEST(SceneInputsForTickTest, WithoutAimAtUsesThePlainLookRay) {
    SceneScript script;
    script.agents.resize(1);

    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    unbound::WorldInput const input = sceneInputsForTick(script, setup.world, 0);
    ASSERT_EQ(input.agent_inputs.size(), 1u);

    PlayerState const& agent = setup.world.agents[0];
    unbound::PlayerInputState const agent_input{
        input.agent_inputs[0].controls,
        std::get<unbound::PlayerIntents>(input.agent_inputs[0].decisions)};
    Vec3Point<ExactLength> const expected =
        aimTargetFor(agent, agent_input.controls.view_yaw, agent_input.controls.view_pitch);
    EXPECT_QUANTITY_EQ(expected.x, agent_input.controls.aim_target->x);
    EXPECT_QUANTITY_EQ(expected.y, agent_input.controls.aim_target->y);
    EXPECT_QUANTITY_EQ(expected.z, agent_input.controls.aim_target->z);
}

// -- sceneFreeCameraPose ------------------------------------------------------------------------

unbound::Vec3d feetMm(PlayerState const& agent) {
    return unbound::Vec3d{static_cast<double>(toMillimeters(agent.live.body.position.x)),
                          static_cast<double>(toMillimeters(agent.live.body.position.y)),
                          static_cast<double>(toMillimeters(agent.live.body.position.z))};
}

PlayerState const* agentById(WorldState const& world, std::uint64_t id) {
    for (PlayerState const& agent : world.agents) {
        if (agent.spawn.agent_id == id) return &agent;
    }
    return nullptr;
}

SceneScript freeScript(unbound::tools::SceneCameraFrame frame) {
    SceneScript script;
    script.agents.resize(2);
    script.agents[1].x_mm = 3000.0;
    script.agents[1].yaw_deg = 40.0;
    script.camera = unbound::tools::SceneCamera::k_free;
    script.camera_frame = frame;
    script.camera_agent = 1;
    script.camera_at = unbound::Vec3d{500.0, -2500.0, 1600.0};
    script.look_at = unbound::Vec3d{0.0, 0.0, 1000.0};
    return script;
}

void expectPoseNear(unbound::CameraPose const& expected, unbound::CameraPose const& actual) {
    EXPECT_NEAR(expected.position_mm.x, actual.position_mm.x, 1e-6);
    EXPECT_NEAR(expected.position_mm.y, actual.position_mm.y, 1e-6);
    EXPECT_NEAR(expected.position_mm.z, actual.position_mm.z, 1e-6);
    EXPECT_NEAR(expected.yaw_rad, actual.yaw_rad, 1e-9);
    EXPECT_NEAR(expected.pitch_rad, actual.pitch_rad, 1e-9);
}

TEST(SceneFreeCameraPoseTest, EveryOtherCameraHasNoFreePose) {
    SceneScript script = freeScript(unbound::tools::SceneCameraFrame::k_world);
    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    using unbound::tools::SceneCamera;
    for (SceneCamera const camera :
         {SceneCamera::k_front, SceneCamera::k_side, SceneCamera::k_back, SceneCamera::k_top,
          SceneCamera::k_first, SceneCamera::k_third}) {
        script.camera = camera;
        EXPECT_FALSE(unbound::tools::sceneFreeCameraPose(script, setup.world).has_value())
            << static_cast<int>(camera);
    }
}

TEST(SceneFreeCameraPoseTest, WorldFrameLooksFromTheRawEyeAtTheRawTarget) {
    SceneScript const script = freeScript(unbound::tools::SceneCameraFrame::k_world);
    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    std::optional<unbound::CameraPose> const pose =
        unbound::tools::sceneFreeCameraPose(script, setup.world);
    std::optional<unbound::CameraPose> const expected =
        unbound::render::lookAtCameraPose(*script.camera_at, *script.look_at);
    ASSERT_TRUE(pose.has_value());
    ASSERT_TRUE(expected.has_value());
    expectPoseNear(*expected, *pose);
}

TEST(SceneFreeCameraPoseTest, WorldFrameIgnoresAMissingCameraAgent) {
    SceneScript script = freeScript(unbound::tools::SceneCameraFrame::k_world);
    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    script.camera_agent = 7;
    EXPECT_TRUE(unbound::tools::sceneFreeCameraPose(script, setup.world).has_value());
}

TEST(SceneFreeCameraPoseTest, BodyFrameSitsAtTheOffsetFromTheCameraAgent) {
    SceneScript const script = freeScript(unbound::tools::SceneCameraFrame::k_body);
    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    PlayerState const* agent = agentById(setup.world, 1);
    ASSERT_NE(agent, nullptr);
    double const yaw = unbound::yawFromQuantum(agent->live.look.view_yaw);
    unbound::Vec3d const eye =
        unbound::render::bodyFramePoint(feetMm(*agent), yaw, *script.camera_at);
    std::optional<unbound::CameraPose> const pose =
        unbound::tools::sceneFreeCameraPose(script, setup.world);
    ASSERT_TRUE(pose.has_value());
    EXPECT_NEAR(pose->position_mm.x, eye.x, 1e-6);
    EXPECT_NEAR(pose->position_mm.y, eye.y, 1e-6);
    EXPECT_NEAR(pose->position_mm.z, eye.z, 1e-6);
}

TEST(SceneFreeCameraPoseTest, BodyFrameTurnsWithTheAgentsYaw) {
    SceneScript const script = freeScript(unbound::tools::SceneCameraFrame::k_body);
    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    WorldState turned = setup.world;
    PlayerState const* original = agentById(setup.world, 1);
    ASSERT_NE(original, nullptr);
    double const yaw0 = unbound::yawFromQuantum(original->live.look.view_yaw);
    for (PlayerState& agent : turned.agents) {
        if (agent.spawn.agent_id == 1) agent.live.look.view_yaw = yawToQuantum(yaw0 + 0.5);
    }
    double const turn = unbound::yawFromQuantum(agentById(turned, 1)->live.look.view_yaw) - yaw0;

    std::optional<unbound::CameraPose> const a =
        unbound::tools::sceneFreeCameraPose(script, setup.world);
    std::optional<unbound::CameraPose> const b =
        unbound::tools::sceneFreeCameraPose(script, turned);
    ASSERT_TRUE(a.has_value());
    ASSERT_TRUE(b.has_value());
    double const diff = std::remainder(b->yaw_rad - a->yaw_rad - turn, 2.0 * std::numbers::pi);
    EXPECT_NEAR(diff, 0.0, 1e-9);
    EXPECT_NEAR(a->pitch_rad, b->pitch_rad, 1e-9);
}

TEST(SceneFreeCameraPoseTest, AbsentCameraAgentHasNoBodyFramePose) {
    SceneScript const script = freeScript(unbound::tools::SceneCameraFrame::k_body);
    SceneSetup setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    std::erase_if(setup.world.agents,
                  [](PlayerState const& agent) { return agent.spawn.agent_id == 1; });
    EXPECT_FALSE(unbound::tools::sceneFreeCameraPose(script, setup.world).has_value());
}

TEST(SceneFreeCameraPoseTest, CoincidentPointsHaveNoPose) {
    for (unbound::tools::SceneCameraFrame const frame :
         {unbound::tools::SceneCameraFrame::k_body, unbound::tools::SceneCameraFrame::k_world}) {
        SceneScript script = freeScript(frame);
        script.look_at = script.camera_at;
        SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
        EXPECT_FALSE(unbound::tools::sceneFreeCameraPose(script, setup.world).has_value());
    }
}

// Smoke: a parsed `--camera free` script stepped through the real sim keeps the camera at the
// scripted body-frame offset from the moving, turning ego.
TEST(SceneFreeCameraPoseTest, SmokeFreeCameraFollowsTheMovingEgoFor50Ticks) {
    std::variant<unbound::tools::SceneScript, std::string> const parsed =
        unbound::tools::parseSceneArgs({"--out", "/tmp/s", "--camera", "free", "--camera-at",
                                        "0,-3000,1500", "--look-at", "0,0,1000", "--do",
                                        "move:f:500@0", "--do", "look:60,0@200"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(parsed)) << std::get<std::string>(parsed);
    SceneScript const& script = std::get<SceneScript>(parsed);
    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    WorldState world = setup.world;
    unbound::Vec3d const start = feetMm(world.agents[0]);
    double const start_yaw = unbound::yawFromQuantum(world.agents[0].live.look.view_yaw);
    for (std::int64_t tick = 0; tick < 50; ++tick) {
        world = stepScene(script, world, setup.map, tick).world;
        PlayerState const* ego = agentById(world, 0);
        ASSERT_NE(ego, nullptr);
        double const yaw = unbound::yawFromQuantum(ego->live.look.view_yaw);
        unbound::Vec3d const eye =
            unbound::render::bodyFramePoint(feetMm(*ego), yaw, *script.camera_at);
        std::optional<unbound::CameraPose> const pose =
            unbound::tools::sceneFreeCameraPose(script, world);
        ASSERT_TRUE(pose.has_value()) << tick;
        EXPECT_NEAR(pose->position_mm.x, eye.x, 1e-6) << tick;
        EXPECT_NEAR(pose->position_mm.y, eye.y, 1e-6) << tick;
        EXPECT_NEAR(pose->position_mm.z, eye.z, 1e-6) << tick;
    }
    // The scene really moved and turned the ego, so the follow was exercised.
    unbound::Vec3d const moved = feetMm(world.agents[0]) - start;
    EXPECT_GT(dot(moved, moved), 1.0);
    EXPECT_NE(unbound::yawFromQuantum(world.agents[0].live.look.view_yaw), start_yaw);
}

// -- appendTrace --------------------------------------------------------------------------------

TEST(AppendTraceTest, EmitsExactlyTheDocumentedLinesInOrder) {
    WorldState world;
    world.tick = tickFromNanos(250'000'000);

    PlayerState agent;
    agent.spawn.agent_id = 7;
    agent.spawn.team_id = 1;
    agent.live.body.position = Vec3Point<ExactLength>{1000 * mm, 2000 * mm, 3000 * mm};
    agent.live.body.velocity = Vec3<ExactSpeed>{10 * (mm / s), 20 * (mm / s), 30 * (mm / s)};
    agent.live.vitals.armor = 400;
    agent.live.vitals.shield = 500;
    agent.live.vitals.energy = 900;
    agent.live.slots.current = 2;
    agent.spawn.loadout.weapons[2] = WeaponType::k_chaingun_s;
    agent.live.arm.items_ready = 3;
    agent.live.arm.item = ArmItem::k_grenade;
    world.agents.push_back(agent);

    ProjectileState projectile;
    projectile.spawn.id = 42;
    projectile.spawn.owner = 7;
    projectile.spawn.weapon =
        unbound::referenceWeapon(unbound::weapon::ProjectileType::k_bullet_light);
    projectile.live.position = Vec3Point<ExactLength>{4000 * mm, 5000 * mm, 6000 * mm};
    projectile.live.velocity = Vec3<ExactSpeed>{1 * (mm / s), 2 * (mm / s), 3 * (mm / s)};
    world.projectiles.push_back(projectile);

    DeployableState mine;
    mine.spawn.id = 1;
    mine.spawn.owner = 7;
    mine.spawn.kind = DeployableKind::k_mine;
    mine.live.center = Vec3Point<ExactLength>{7000 * mm, 8000 * mm, 9000 * mm};
    mine.live.hitpoints = 1;
    mine.live.mine_armed = true;
    world.deployables.push_back(mine);

    FlagState flag;
    flag.spawn.team_id = 2;
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 7;
    flag.live.position = Vec3Point<ExactLength>{100 * mm, 200 * mm, 300 * mm};
    world.flags.push_back(flag);

    WorldStepEvents events;
    DamageEvent damage;
    damage.source_owner = 7;
    damage.target_agent = 9;
    damage.amount = 55;
    damage.source = DamageSource::k_projectile;
    events.damage.push_back(damage);

    FireEvent fire;
    fire.owner = 7;
    fire.projectile_id = 42;
    fire.weapon = unbound::referenceWeapon(unbound::weapon::ProjectileType::k_bullet_light);
    events.fires.push_back(fire);

    std::string trace;
    appendTrace(&trace, world, events);

    std::vector<std::string> lines;
    {
        std::istringstream stream(trace);
        std::string line;
        while (std::getline(stream, line)) {
            if (!line.empty()) lines.push_back(line);
        }
    }
    ASSERT_EQ(lines.size(), 7u);

    auto const tokens_of = [](std::string const& l) {
        std::istringstream ls(l);
        std::vector<std::string> tokens;
        std::string tok;
        while (ls >> tok) tokens.push_back(tok);
        return tokens;
    };

    EXPECT_EQ(tokens_of(lines[0])[0], "tick");

    std::vector<std::string> const agent_tokens = tokens_of(lines[1]);
    EXPECT_EQ(agent_tokens[0], "agent");
    // "agent" plus the 22 documented fields (id, team, x, y, z, vx, vy, vz, armor, shield, energy,
    // current_slot, weapon_token, arm.items_ready, arm_item_token, skiing, ski_locked,
    // ski_lock_assisting, ski_preparing, ski_axis x/y/z in thousandths).
    EXPECT_EQ(agent_tokens.size(), 23u);

    EXPECT_EQ(tokens_of(lines[2])[0], "projectile");
    EXPECT_EQ(tokens_of(lines[3])[0], "deployable");
    EXPECT_EQ(tokens_of(lines[4])[0], "flag");

    std::vector<std::string> const damage_tokens = tokens_of(lines[5]);
    ASSERT_GE(damage_tokens.size(), 2u);
    EXPECT_EQ(damage_tokens[0], "event");
    EXPECT_EQ(damage_tokens[1], "damage");

    std::vector<std::string> const fire_tokens = tokens_of(lines[6]);
    ASSERT_GE(fire_tokens.size(), 2u);
    EXPECT_EQ(fire_tokens[0], "event");
    EXPECT_EQ(fire_tokens[1], "fire");

    // Every field is a plain integer (mm/mm-per-s/ns) or a lowercase token -- no '.' anywhere.
    for (std::string const& l : lines) {
        EXPECT_EQ(l.find('.'), std::string::npos) << l;
    }
}

// The agent line's last seven fields: the four ski flags as 0/1 (skiing and ski_locked from the
// body, ski_lock_assisting and ski_preparing from the agent's presentation sample), then the
// sample's ski_axis x, y, z in thousandths, rounded.
TEST(AppendTraceTest, TheSkiColumnsAreTheFlagsAndTheAxisInThousandths) {
    auto const ski_columns = [](PlayerState const& agent,
                                unbound::PresentationSample const& sample) {
        WorldState world;
        world.agents.push_back(agent);
        WorldStepEvents events;
        events.presentation.push_back(sample);
        std::string trace;
        appendTrace(&trace, world, events);
        std::istringstream stream(trace);
        std::string line;
        while (std::getline(stream, line)) {
            if (line.rfind("agent", 0) == 0) break;
        }
        std::istringstream ls(line);
        std::vector<std::string> tokens;
        std::string tok;
        while (ls >> tok) tokens.push_back(tok);
        EXPECT_EQ(tokens.size(), 23u);
        return std::vector<std::string>(tokens.end() - 7, tokens.end());
    };
    PlayerState a;
    a.spawn.agent_id = 3;
    a.live.body.skiing = true;
    unbound::PresentationSample a_sample;
    a_sample.agent_id = 3;
    a_sample.ski_lock_assisting = true;
    a_sample.ski_axis = Vec3<double>{0.6, -0.8, 0.0016};
    EXPECT_EQ(ski_columns(a, a_sample),
              (std::vector<std::string>{"1", "0", "1", "0", "600", "-800", "2"}));
    PlayerState b;
    b.spawn.agent_id = 4;
    b.live.body.ski_locked = true;
    unbound::PresentationSample b_sample;
    b_sample.agent_id = 4;
    b_sample.ski_preparing = true;
    b_sample.ski_axis = Vec3<double>{-0.0004, 0.0, -0.9996};
    EXPECT_EQ(ski_columns(b, b_sample),
              (std::vector<std::string>{"0", "1", "0", "1", "0", "0", "-1000"}));
}

// One `event buckler_block <source_owner> <target_agent> <absorbed> <weapon> <x> <y> <z> <dropped>`
// line per BucklerBlockEvent, in order, after every other event line (flag included).
TEST(AppendTraceTest, BucklerBlocksAreTheLastEventLinesWithTheDocumentedFields) {
    WorldState world;
    WorldStepEvents events;
    DamageEvent damage;
    damage.source_owner = 1;
    damage.target_agent = 0;
    damage.amount = 5;
    damage.source = DamageSource::k_projectile;
    events.damage.push_back(damage);
    unbound::FlagEvent flag_event;
    flag_event.agent = 0;
    flag_event.flag_team = 2;
    flag_event.agent_team = 1;
    events.flags.push_back(flag_event);
    unbound::BucklerBlockEvent first;
    first.source_owner = 1;
    first.target_agent = 0;
    first.absorbed = 12;
    first.position = Vec3Point<ExactLength>{100 * mm, -200 * mm, 300 * mm};
    first.weapon = WeaponType::k_chaingun_s;
    first.dropped = false;
    unbound::BucklerBlockEvent second;
    second.source_owner = 2;
    second.target_agent = 3;
    second.absorbed = 40;
    second.position = Vec3Point<ExactLength>{-7 * mm, 8 * mm, 9 * mm};
    second.weapon = WeaponType::k_disc_launcher_s;
    second.dropped = true;
    events.buckler_blocks = {first, second};

    std::string trace;
    appendTrace(&trace, world, events);
    std::vector<std::string> event_lines;
    std::istringstream stream(trace);
    std::string line;
    while (std::getline(stream, line)) {
        if (line.rfind("event ", 0) == 0) event_lines.push_back(line);
    }
    ASSERT_EQ(event_lines.size(), 4u);
    EXPECT_EQ(event_lines[0].rfind("event damage", 0), 0u);
    EXPECT_EQ(event_lines[1].rfind("event flag", 0), 0u);
    EXPECT_EQ(event_lines[2], "event buckler_block 1 0 12 " +
                                  std::string(unbound::weapon::name(WeaponType::k_chaingun_s)) +
                                  " 100 -200 300 0");
    EXPECT_EQ(event_lines[3],
              "event buckler_block 2 3 40 " +
                  std::string(unbound::weapon::name(WeaponType::k_disc_launcher_s)) + " -7 8 9 1");
}

// Whitespace-separated tokens of `line`.
std::vector<std::string> tokensOf(std::string const& line) {
    std::istringstream ls(line);
    std::vector<std::string> tokens;
    std::string tok;
    while (ls >> tok) tokens.push_back(tok);
    return tokens;
}

// `token` is a plain decimal integer with an optional leading '-'.
bool isInteger(std::string const& token) {
    std::size_t const first = (!token.empty() && token[0] == '-') ? 1 : 0;
    if (token.size() <= first) return false;
    for (std::size_t i = first; i < token.size(); ++i) {
        if (token[i] < '0' || token[i] > '9') return false;
    }
    return true;
}

// Every event kind's line: `event <kind>` then the documented fields, the token columns where the
// contract names a word, every other column an integer; kinds in the documented order.
TEST(AppendTraceTest, EveryEventLineHasItsDocumentedFieldCountAndTokenColumns) {
    WorldState world;
    WorldStepEvents events;
    for (DamageSource const source :
         {DamageSource::k_projectile, DamageSource::k_explosion, DamageSource::k_melee,
          DamageSource::k_environment, DamageSource::k_collision}) {
        DamageEvent damage;
        damage.source_owner = 1;
        damage.target_agent = 2;
        damage.amount = 17;
        damage.source = source;
        events.damage.push_back(damage);
    }
    unbound::DeathEvent death;
    death.killer = 1;
    death.victim = 2;
    events.deaths.push_back(death);
    FireEvent fire;
    fire.owner = 1;
    fire.projectile_id = 9;
    fire.weapon = WeaponType::k_chaingun_s;
    events.fires.push_back(fire);
    unbound::ExplosionEvent explosion;
    explosion.owner = 1;
    explosion.projectile_id = 9;
    explosion.weapon = WeaponType::k_disc_launcher_s;
    explosion.position = Vec3Point<ExactLength>{-1500 * mm, 2 * mm, 30 * mm};
    events.explosions.push_back(explosion);
    unbound::DespawnEvent despawn;
    despawn.owner = 1;
    despawn.projectile_id = 9;
    despawn.weapon = WeaponType::k_chaingun_s;
    events.despawns.push_back(despawn);
    unbound::MeleeSwingEvent melee;
    melee.owner = 2;
    events.melee_swings.push_back(melee);
    unbound::DeployableDamageEvent deployable_damage;
    deployable_damage.source_owner = 1;
    deployable_damage.deployable_id = 4;
    deployable_damage.amount = 8;
    events.deployable_damage.push_back(deployable_damage);
    unbound::DeployableDestroyedEvent destroyed;
    destroyed.killer = 1;
    destroyed.deployable_id = 4;
    events.deployable_destroyed.push_back(destroyed);
    for (unbound::FlagEventKind const kind :
         {unbound::FlagEventKind::k_grabbed, unbound::FlagEventKind::k_dropped,
          unbound::FlagEventKind::k_thrown, unbound::FlagEventKind::k_returned,
          unbound::FlagEventKind::k_captured}) {
        unbound::FlagEvent flag;
        flag.kind = kind;
        flag.agent = 2;
        flag.flag_team = 1;
        flag.agent_team = 2;
        if (kind == unbound::FlagEventKind::k_captured) flag.zone_index = 3;
        events.flags.push_back(flag);
    }
    unbound::BucklerBlockEvent block;
    block.source_owner = 1;
    block.target_agent = 2;
    block.absorbed = 5;
    block.weapon = WeaponType::k_chaingun_s;
    events.buckler_blocks.push_back(block);

    std::string trace;
    appendTrace(&trace, world, events);
    std::vector<std::vector<std::string>> lines;
    {
        std::istringstream stream(trace);
        std::string line;
        while (std::getline(stream, line)) {
            if (line.rfind("event ", 0) == 0) lines.push_back(tokensOf(line));
        }
    }

    // kind, total token count, and the columns that hold a word (all others are integers).
    struct Expected {
        std::string kind;
        std::size_t tokens;
        std::map<std::size_t, std::string> words;
    };
    std::string const chaingun(unbound::weapon::name(WeaponType::k_chaingun_s));
    // fire/explosion/despawn `<weapon>` is the projectile's name, weapon::name(projectile(w)).
    auto const round_of = [](WeaponType w) {
        return std::string(unbound::weapon::name(unbound::weapon::projectile(w)));
    };
    std::vector<Expected> const expected{
        {"damage", 6, {{5, "projectile"}}},
        {"damage", 6, {{5, "explosion"}}},
        {"damage", 6, {{5, "melee"}}},
        {"damage", 6, {{5, "environment"}}},
        {"damage", 6, {{5, "environment"}}},  // k_collision prints environment
        {"death", 4, {}},
        {"fire", 5, {{4, round_of(WeaponType::k_chaingun_s)}}},
        {"explosion", 8, {{4, round_of(WeaponType::k_disc_launcher_s)}}},
        {"despawn", 5, {{4, round_of(WeaponType::k_chaingun_s)}}},
        {"melee", 3, {}},
        {"deployable_damage", 5, {}},
        {"deployable_destroyed", 4, {}},
        {"flag", 7, {{2, "grabbed"}}},
        {"flag", 7, {{2, "dropped"}}},
        {"flag", 7, {{2, "thrown"}}},
        {"flag", 7, {{2, "returned"}}},
        {"flag", 7, {{2, "captured"}}},
        {"buckler_block", 10, {{5, chaingun}}},
    };
    ASSERT_EQ(lines.size(), expected.size()) << trace;
    for (std::size_t i = 0; i < expected.size(); ++i) {
        std::vector<std::string> const& tokens = lines[i];
        Expected const& e = expected[i];
        ASSERT_EQ(tokens.size(), e.tokens) << "line " << i << " (" << e.kind << ")";
        EXPECT_EQ(tokens[1], e.kind) << "line " << i;
        for (std::size_t c = 2; c < tokens.size(); ++c) {
            auto const word = e.words.find(c);
            if (word != e.words.end()) {
                EXPECT_EQ(tokens[c], word->second) << e.kind << " column " << c;
            } else {
                EXPECT_TRUE(isInteger(tokens[c])) << e.kind << " column " << c << ": " << tokens[c];
            }
        }
    }
    // The ids sit where the contract puts them.
    EXPECT_EQ(lines[0][2], "1");
    EXPECT_EQ(lines[0][3], "2");
    EXPECT_EQ(lines[5][2], "1");
    EXPECT_EQ(lines[5][3], "2");
    EXPECT_EQ(lines[6][3], "9");
    EXPECT_EQ(lines[9][2], "2");
    EXPECT_EQ(lines[10][3], "4");
    EXPECT_EQ(lines[11][3], "4");
    EXPECT_EQ(lines[12][3], "2");
    EXPECT_EQ(lines[12][4], "1");
    EXPECT_EQ(lines[12][5], "2");
    EXPECT_EQ(lines[12][6], "-1");  // a flag without a zone
    EXPECT_EQ(lines[16][6], "3");
}

// -- firstDivergingTick / firstDivergingSignature ------------------------------------------------

TEST(FirstDivergingTickTest, AgreesForATwoAgentDamageSceneOver150Ticks) {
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
    script.actions.push_back(SceneAction{.kind = SceneAction::Kind::k_switch,
                                         .at_ms = 0,
                                         .slot = static_cast<int>(InventorySlot::k_weapon_2),
                                         .agent = 0});
    script.actions.push_back(SceneAction{
        .kind = SceneAction::Kind::k_fire_hold, .at_ms = 50, .duration_ms = 800, .agent = 0});

    EXPECT_EQ(firstDivergingTick(script, flatFloor(), GameConfig{}, 150), std::nullopt);
}

TEST(FirstDivergingSignatureTest, ReturnsTheIndexOfTheFirstDifference) {
    SceneScript script;
    script.agents.resize(2);
    script.agents[1].x_mm = 3000.0;
    script.actions.push_back(
        SceneAction{.kind = SceneAction::Kind::k_jet, .at_ms = 0, .duration_ms = 1000, .agent = 0});

    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    std::vector<std::vector<std::int64_t>> signatures_a;
    WorldState world = setup.world;
    for (std::int64_t tick = 0; tick <= 50; ++tick) {
        world = stepScene(script, world, setup.map, tick).world;
        signatures_a.push_back(worldSignature(world));
    }

    std::vector<std::vector<std::int64_t>> signatures_b = signatures_a;
    ASSERT_GT(signatures_b[40].size(), 2u);
    signatures_b[40][2] += 1;  // perturb one field of tick 40's signature only

    EXPECT_EQ(firstDivergingSignature(signatures_a, signatures_a), std::nullopt);
    EXPECT_EQ(firstDivergingSignature(signatures_a, signatures_b), 40);
}

// -- lastSceneTick --------------------------------------------------------------------------

TEST(LastSceneTickTest, EmptyScriptIsZero) {
    SceneScript script;
    EXPECT_EQ(lastSceneTick(script), 0);
}

TEST(LastSceneTickTest, UntilMsConvertsToTicks) {
    SceneScript script;
    script.until_ms = 1500;
    EXPECT_EQ(lastSceneTick(script), 150);
}

TEST(LastSceneTickTest, AnActionsOwnEndTimeAloneSetsTheLastTick) {
    SceneScript script;
    script.actions.push_back(
        SceneAction{.kind = SceneAction::Kind::k_fire_hold, .at_ms = 50, .duration_ms = 800});
    EXPECT_EQ(lastSceneTick(script), 85);
}

// -- sceneShotsInTick -----------------------------------------------------------------------

TEST(SceneShotsInTickTest, EveryShotFallsInTheTickOfItsWholeTensOfMsAscending) {
    SceneScript script;
    script.shots_ms = {0, 9, 10, 15, 19, 20, 123};
    EXPECT_EQ(sceneShotsInTick(script, 0), (std::vector<std::int64_t>{0, 9}));
    EXPECT_EQ(sceneShotsInTick(script, 1), (std::vector<std::int64_t>{10, 15, 19}));
    EXPECT_EQ(sceneShotsInTick(script, 2), (std::vector<std::int64_t>{20}));
    EXPECT_EQ(sceneShotsInTick(script, 12), (std::vector<std::int64_t>{123}));
}

TEST(SceneShotsInTickTest, ATickWithoutShotsAndAnEmptyScriptGiveNone) {
    SceneScript script;
    EXPECT_TRUE(sceneShotsInTick(script, 0).empty());
    script.shots_ms = {5, 40};
    EXPECT_TRUE(sceneShotsInTick(script, 1).empty());
    EXPECT_TRUE(sceneShotsInTick(script, 5).empty());
}

TEST(SceneShotsInTickTest, EachShotLandsInExactlyOneTick) {
    SceneScript script;
    script.shots_ms = {1, 2, 13, 27, 28, 29, 30, 99};
    std::vector<std::int64_t> all;
    for (std::int64_t tick = 0; tick <= lastSceneTick(script); ++tick) {
        for (std::int64_t const m : sceneShotsInTick(script, tick)) all.push_back(m);
    }
    EXPECT_EQ(all, script.shots_ms);
}

// --rubber-patch seeding: one k_grenade_impact_rubber patch per point, at the first tick, in order.
TEST(BuildSceneSetupTest, NoRubberPatchesByDefault) {
    SceneScript script;
    script.agents.resize(1);
    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    EXPECT_TRUE(setup.world.rubber_patches.empty());
}

TEST(BuildSceneSetupTest, SeedsEachRubberPatchAtTheFirstTickInOrder) {
    SceneScript script;
    script.agents.resize(1);
    script.rubber_patches = {unbound::Vec3d{0.0, 2000.0, 500.0}, unbound::Vec3d{-300.4, 10.6, 7.0}};
    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    auto const& patches = setup.world.rubber_patches;
    ASSERT_EQ(patches.size(), 2u);
    for (auto const& p : patches) {
        EXPECT_EQ(p.source_weapon, WeaponType::k_grenade_impact_rubber);
        EXPECT_EQ(p.spawn_tick, setup.world.tick);
    }
    EXPECT_QUANTITY_EQ(patches[0].center.x, 0 * mm);
    EXPECT_QUANTITY_EQ(patches[0].center.y, 2000 * mm);
    EXPECT_QUANTITY_EQ(patches[0].center.z, 500 * mm);
    // Rounded to whole mm.
    EXPECT_QUANTITY_EQ(patches[1].center.x, -300 * mm);
    EXPECT_QUANTITY_EQ(patches[1].center.y, 11 * mm);
    EXPECT_QUANTITY_EQ(patches[1].center.z, 7 * mm);
}

// -- Parsed scenes -----------------------------------------------------------------------------

constexpr std::array<std::string_view, 3> k_suit_names{"light", "medium", "heavy"};

SceneScript parsedScript(std::vector<std::string_view> args) {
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

std::int64_t surfaceMm(unbound::GameMap const& map, double x_mm, double y_mm) {
    return std::llround(
        unbound::spawnSurfaceHeight(map, x_mm * mm, y_mm * mm).numerical_value_in(mm));
}

unbound::StructurePrimitive boxAt(double x_mm, double z_mm) {
    unbound::StructurePrimitive box;
    box.center_x_mm = x_mm;
    box.center_z_mm = z_mm;
    box.half_x_mm = box.half_y_mm = box.half_z_mm = 1000.0;
    return box;
}

// -- spawnOnSurface -----------------------------------------------------------------------------

TEST(SpawnOnSurfaceTest, TheEgoStandsOnThePillarOfTheStage) {
    unbound::GameMap const stage = unbound::viewerStageMap();
    SceneSetup const setup = buildSceneSetup(parsedScript({}), stage, GameConfig{});
    EXPECT_EQ(toMillimeters(setup.world.agents[0].live.body.position.z), surfaceMm(stage, 0, 0));
}

TEST(SpawnOnSurfaceTest, AStructureToppedColumnLandsOnTheStructure) {
    unbound::GameMap map = flatFloor();
    map.structures.push_back(boxAt(2000.0, 3000.0));
    std::int64_t const top = surfaceMm(map, 2000, 0);
    ASSERT_GT(top, surfaceMm(map, -6000, 0));

    SceneSetup const setup = buildSceneSetup(parsedScript({}), map, GameConfig{});
    PlayerState const moved = unbound::tools::spawnOnSurface(map, [&] {
        PlayerState state = setup.world.agents[0];
        state.live.body.position.x = exactLengthFromMm(2000);
        return state;
    }());
    EXPECT_EQ(toMillimeters(moved.live.body.position.z), top);
}

// -- buildSceneSetup, staging -------------------------------------------------------------------

TEST(BuildSceneSetupTest, SpawnXyZWinsOverSpawnAir) {
    SceneScript const script = parsedScript({"--spawn", "air", "--spawn-xy", "100,200,750"});
    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    EXPECT_EQ(toMillimeters(setup.world.agents[0].live.body.position.z), 750);
}

TEST(BuildSceneSetupTest, ASlotAppliesWhenOccupiedAndKeepsTheDefaultWhenEmptyForEverySuit) {
    for (std::string_view const suit : k_suit_names) {
        bool saw_occupied = false;
        bool saw_empty = false;
        for (int slot = 0; slot < static_cast<int>(k_inventory_slot_count); ++slot) {
            SCOPED_TRACE(std::string(suit) + " slot " + std::to_string(slot));
            std::string const token = std::to_string(slot);
            SceneScript const script = parsedScript({"--suit", suit, "--slot", token});
            SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
            PlayerState const& ego = setup.world.agents[0];
            auto const& weapons = ego.spawn.loadout.weapons;
            bool const occupied = weapons[static_cast<std::size_t>(slot)] != WeaponType::k_none;
            (occupied ? saw_occupied : saw_empty) = true;
            EXPECT_EQ(ego.live.slots.current, occupied ? slot : unbound::defaultSpawnSlot(weapons));
        }
        EXPECT_TRUE(saw_occupied) << suit;
        EXPECT_TRUE(saw_empty) << suit;
    }
}

TEST(BuildSceneSetupTest, PoleIsAnUprightCylinderAheadOfTheEgoFromItsSpawnHeight) {
    SceneScript const script = parsedScript({"--pole", "4000,250,6000"});
    unbound::GameMap const base = flatFloor();
    SceneSetup const setup = buildSceneSetup(script, base, GameConfig{});
    ASSERT_EQ(setup.map.structures.size(), base.structures.size() + 1);
    PlayerState const& ego = setup.world.agents[0];
    double const ego_x = static_cast<double>(toMillimeters(ego.live.body.position.x));
    double const ego_y = static_cast<double>(toMillimeters(ego.live.body.position.y));
    double const ego_z = static_cast<double>(toMillimeters(ego.live.body.position.z));

    unbound::StructurePrimitive const& pole = setup.map.structures.back();
    EXPECT_EQ(pole.kind, unbound::StructureKind::k_frustum);
    EXPECT_DOUBLE_EQ(pole.center_x_mm, ego_x + 4000.0);
    EXPECT_DOUBLE_EQ(pole.center_y_mm, ego_y);
    EXPECT_DOUBLE_EQ(pole.center_z_mm - pole.half_z_mm, ego_z);
    EXPECT_DOUBLE_EQ(pole.center_z_mm + pole.half_z_mm, ego_z + 6000.0);
    EXPECT_DOUBLE_EQ(pole.radius_mm, 250.0);
    EXPECT_DOUBLE_EQ(pole.top_radius_mm, 250.0);
}

TEST(BuildSceneSetupTest, PoleWithOnlyADistanceTakesTheDefaultRadiusAndHeight) {
    SceneScript const script = parsedScript({"--pole", "5000"});
    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    unbound::StructurePrimitive const& pole = setup.map.structures.back();
    unbound::tools::PoleSpec const defaults;
    EXPECT_EQ(pole.kind, unbound::StructureKind::k_frustum);
    EXPECT_DOUBLE_EQ(pole.radius_mm, defaults.radius_mm);
    EXPECT_DOUBLE_EQ(pole.top_radius_mm, defaults.radius_mm);
    EXPECT_DOUBLE_EQ(2.0 * pole.half_z_mm, defaults.height_mm);
}

TEST(BuildSceneSetupTest, BoxIsATwoMetreCubeAheadOfTheEgoOnItsSpawnHeightYawedAsAsked) {
    SceneScript const script = parsedScript({"--box", "3000", "--box-yaw", "30"});
    unbound::GameMap const base = flatFloor();
    SceneSetup const setup = buildSceneSetup(script, base, GameConfig{});
    ASSERT_EQ(setup.map.structures.size(), base.structures.size() + 1);
    PlayerState const& ego = setup.world.agents[0];

    unbound::StructurePrimitive const& box = setup.map.structures.back();
    EXPECT_EQ(box.kind, unbound::StructureKind::k_box);
    EXPECT_DOUBLE_EQ(box.center_x_mm,
                     static_cast<double>(toMillimeters(ego.live.body.position.x)) + 3000.0);
    EXPECT_DOUBLE_EQ(box.center_y_mm, static_cast<double>(toMillimeters(ego.live.body.position.y)));
    EXPECT_DOUBLE_EQ(box.half_x_mm, 1000.0);
    EXPECT_DOUBLE_EQ(box.half_y_mm, 1000.0);
    EXPECT_DOUBLE_EQ(box.half_z_mm, 1000.0);
    EXPECT_DOUBLE_EQ(box.center_z_mm - box.half_z_mm,
                     static_cast<double>(toMillimeters(ego.live.body.position.z)));
    EXPECT_NEAR(box.yaw_rad, std::numbers::pi / 6.0, 1e-9);
}

TEST(BuildSceneSetupTest, EachStructureReachesTheMapInOrderAfterTheBox) {
    SceneScript const script = parsedScript({"--box", "3000", "--structure", "box:1,2,3,4,5,6",
                                             "--structure", "wedge:-1,-2,-3,10,20,30,90"});
    unbound::GameMap const base = flatFloor();
    SceneSetup const setup = buildSceneSetup(script, base, GameConfig{});
    std::size_t const before = base.structures.size();
    ASSERT_EQ(setup.map.structures.size(), before + 3);

    unbound::StructurePrimitive const& box = setup.map.structures[before + 1];
    EXPECT_EQ(box.kind, unbound::StructureKind::k_box);
    EXPECT_DOUBLE_EQ(box.center_x_mm, 1.0);
    EXPECT_DOUBLE_EQ(box.center_y_mm, 2.0);
    EXPECT_DOUBLE_EQ(box.center_z_mm, 3.0);
    EXPECT_DOUBLE_EQ(box.half_x_mm, 4.0);
    EXPECT_DOUBLE_EQ(box.half_y_mm, 5.0);
    EXPECT_DOUBLE_EQ(box.half_z_mm, 6.0);
    EXPECT_DOUBLE_EQ(box.yaw_rad, 0.0);

    unbound::StructurePrimitive const& wedge = setup.map.structures[before + 2];
    EXPECT_EQ(wedge.kind, unbound::StructureKind::k_wedge);
    EXPECT_DOUBLE_EQ(wedge.center_x_mm, -1.0);
    EXPECT_DOUBLE_EQ(wedge.half_z_mm, 30.0);
    EXPECT_NEAR(wedge.yaw_rad, std::numbers::pi / 2.0, 1e-9);
}

TEST(BuildSceneSetupTest, AnAgentWithoutZStandsOnAStructureEntryOverItsSpawnColumn) {
    SceneScript script = parsedScript({"--structure", "box:5000,0,1000,1500,1500,1000"});
    script.agents.resize(2);
    script.agents[1].x_mm = 5000.0;
    script.agents[1].y_mm = 0.0;

    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    // flatFloor()'s ground is 0 mm; the box's top is at 1000 + 1000 mm.
    EXPECT_EQ(toMillimeters(setup.world.agents[1].live.body.position.z), 2000);
}

TEST(BuildSceneSetupTest, PoleAndBoxSitAheadOfTheStructureEntries) {
    SceneScript const script =
        parsedScript({"--pole", "3000", "--box", "6000", "--structure", "box:1,2,3,4,5,6"});
    unbound::GameMap const base = flatFloor();
    SceneSetup const setup = buildSceneSetup(script, base, GameConfig{});
    std::size_t const before = base.structures.size();
    ASSERT_EQ(setup.map.structures.size(), before + 3);
    EXPECT_EQ(setup.map.structures[before].kind, unbound::StructureKind::k_frustum);
    EXPECT_EQ(setup.map.structures[before + 1].kind, unbound::StructureKind::k_box);
    EXPECT_DOUBLE_EQ(setup.map.structures[before + 1].half_x_mm, 1000.0);
    EXPECT_DOUBLE_EQ(setup.map.structures[before + 2].half_x_mm, 4.0);
}

// -- resolveLoadout -----------------------------------------------------------------------------

TEST(ResolveLoadoutTest, WeaponsSetOnAgentZeroAfterParsingReachTheLoadout) {
    SceneScript script = parsedScript({"--suit", "light"});
    script.agents[0].weapons = std::array<WeaponType, k_inventory_slot_count>{
        WeaponType::k_sword, WeaponType::k_pistol, WeaponType::k_chaingun_s,
        WeaponType::k_none,  WeaponType::k_none,   WeaponType::k_none};
    Loadout const loadout = unbound::tools::resolveLoadout(script, GameConfig{});
    EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)],
              WeaponType::k_pistol);
    EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)],
              WeaponType::k_chaingun_s);
}

TEST(ResolveLoadoutTest, TheTopLevelFieldsAreNotRead) {
    SceneScript script = parsedScript({"--suit", "light"});
    Loadout const before = unbound::tools::resolveLoadout(script, GameConfig{});
    script.weapons = std::array<WeaponType, k_inventory_slot_count>{
        WeaponType::k_sword, WeaponType::k_none, WeaponType::k_none,
        WeaponType::k_none,  WeaponType::k_none, WeaponType::k_none};
    script.grenade =
        unbound::weapon::armThrowWeapon(ImpactBehavior::k_sticky, PayloadType::k_impulse);
    Loadout const after = unbound::tools::resolveLoadout(script, GameConfig{});
    EXPECT_EQ(after.weapons, before.weapons);
    EXPECT_EQ(unbound::armWeapon(after), unbound::armWeapon(before));
}

TEST(ResolveLoadoutTest, NoGrenadeKeepsTheLoadoutsThrowableAndASetOneReplacesIt) {
    SceneScript script = parsedScript({"--suit", "medium"});
    EXPECT_EQ(unbound::armWeapon(unbound::tools::resolveLoadout(script, GameConfig{})),
              unbound::armWeapon(unbound::defaultLoadout(unbound::suit::SuitType::k_medium)));

    WeaponType const sticky =
        unbound::weapon::armThrowWeapon(ImpactBehavior::k_sticky, PayloadType::k_impulse);
    ASSERT_NE(sticky,
              unbound::armWeapon(unbound::defaultLoadout(unbound::suit::SuitType::k_medium)));
    script.agents[0].grenade = sticky;
    EXPECT_EQ(unbound::armWeapon(unbound::tools::resolveLoadout(script, GameConfig{})), sticky);
}

GameConfig configWithProtectorRowOne() {
    Loadout saved = unbound::defaultLoadout(unbound::suit::SuitType::k_heavy);
    unbound::setArmItem(saved, ArmItem::k_protector_turret);
    GameConfig config;
    unbound::loadoutToConfig(config, 1, "protector", saved);
    return config;
}

TEST(ResolveLoadoutTest, NoArmItemKeepsTheSavedRowsArmItem) {
    GameConfig const config = configWithProtectorRowOne();
    ASSERT_EQ(unbound::armItem(unbound::loadoutFromConfig(config, 1)), ArmItem::k_protector_turret);
    Loadout const loadout =
        unbound::tools::resolveLoadout(parsedScript({"--loadout", "1"}), config);
    EXPECT_EQ(unbound::armItem(loadout), ArmItem::k_protector_turret);
}

TEST(ResolveLoadoutTest, AnExplicitGrenadeArmItemReplacesTheSavedRowsArmItem) {
    GameConfig const config = configWithProtectorRowOne();
    Loadout const loadout = unbound::tools::resolveLoadout(
        parsedScript({"--loadout", "1", "--arm-item", "grenade"}), config);
    EXPECT_EQ(unbound::armItem(loadout), ArmItem::k_grenade);
}

// -- sceneOrbitCameraPose -----------------------------------------------------------------------

unbound::Vec3d centreMm(PlayerState const& agent) {
    unbound::Vec3<unbound::Length> const c = unbound::toLength(agentCapsuleCentre(agent));
    return {c.x.numerical_value_in(mm), c.y.numerical_value_in(mm), c.z.numerical_value_in(mm)};
}

unbound::Vec3d poseForward(unbound::CameraPose const& pose) {
    return {std::cos(pose.pitch_rad) * std::cos(pose.yaw_rad),
            std::cos(pose.pitch_rad) * std::sin(pose.yaw_rad), std::sin(pose.pitch_rad)};
}

double length(unbound::Vec3d const& v) { return std::sqrt(unbound::dot(v, v)); }

double rayMissMm(unbound::CameraPose const& pose, unbound::Vec3d const& point) {
    unbound::Vec3d const to_point = point - pose.position_mm;
    unbound::Vec3d const forward = poseForward(pose);
    return length(to_point - forward * unbound::dot(to_point, forward));
}

std::optional<unbound::CameraPose> orbitPose(std::string_view camera, std::string_view suit,
                                             double yaw_deg, PlayerState* agent) {
    SceneScript script = parsedScript({"--suit", suit, "--camera", camera});
    script.agents[0].yaw_deg = yaw_deg;
    WorldState const world = buildSceneSetup(script, flatFloor(), GameConfig{}).world;
    *agent = world.agents[0];
    return unbound::tools::sceneOrbitCameraPose(script, world);
}

TEST(SceneOrbitCameraPoseTest, EveryOtherCameraHasNoOrbitPose) {
    for (SceneCamera const camera : {SceneCamera::k_first, SceneCamera::k_third}) {
        SceneScript script = parsedScript({});
        script.camera = camera;
        WorldState const world = buildSceneSetup(script, flatFloor(), GameConfig{}).world;
        EXPECT_FALSE(unbound::tools::sceneOrbitCameraPose(script, world).has_value());
    }
}

TEST(SceneOrbitCameraPoseTest, AnAbsentCameraAgentHasNoPose) {
    SceneScript const script = parsedScript({"--agent", "x=3000", "--camera-agent", "1"});
    WorldState world = buildSceneSetup(script, flatFloor(), GameConfig{}).world;
    world.agents.pop_back();
    EXPECT_FALSE(unbound::tools::sceneOrbitCameraPose(script, world).has_value());
}

TEST(SceneOrbitCameraPoseTest, EachCameraStandsItsDistanceOffAndLooksThroughTheCapsuleCentre) {
    double const distance_mm = SceneScript{}.distance_mm;
    for (std::string_view const camera : {"front", "back", "side", "top"}) {
        for (std::string_view const suit : k_suit_names) {
            for (double const yaw_deg : {0.0, 70.0}) {
                SCOPED_TRACE(std::string(camera) + " " + std::string(suit));
                PlayerState agent;
                std::optional<unbound::CameraPose> const pose =
                    orbitPose(camera, suit, yaw_deg, &agent);
                ASSERT_TRUE(pose.has_value());
                unbound::Vec3d const centre = centreMm(agent);
                double const from_centre = length(pose->position_mm - centre);
                if (camera == "top") {
                    EXPECT_GE(from_centre, distance_mm - 1.0);
                    EXPECT_NEAR(pose->position_mm.z - centre.z, distance_mm, 1.0);
                } else {
                    EXPECT_NEAR(from_centre, distance_mm, 1.0);
                }
                EXPECT_LE(rayMissMm(*pose, centre), 1.0);
            }
        }
    }
}

TEST(SceneOrbitCameraPoseTest, FrontAndBackFaceAcrossThePivotAndSideIsPerpendicular) {
    for (double const yaw_deg : {0.0, 70.0}) {
        SCOPED_TRACE(yaw_deg);
        PlayerState agent;
        std::optional<unbound::CameraPose> const front =
            orbitPose("front", "medium", yaw_deg, &agent);
        std::optional<unbound::CameraPose> const back =
            orbitPose("back", "medium", yaw_deg, &agent);
        std::optional<unbound::CameraPose> const side =
            orbitPose("side", "medium", yaw_deg, &agent);
        ASSERT_TRUE(front.has_value() && back.has_value() && side.has_value());
        unbound::Vec3d const centre = centreMm(agent);
        unbound::Vec3d const front_arm = front->position_mm - centre;
        unbound::Vec3d const back_arm = back->position_mm - centre;
        EXPECT_NEAR(length(front_arm + back_arm), 0.0, 1.0);

        double const yaw = unbound::yawFromQuantum(agent.live.look.view_yaw);
        unbound::Vec3d const forward{std::cos(yaw), std::sin(yaw), 0.0};
        EXPECT_GT(unbound::dot(front_arm, forward), 0.0);
        EXPECT_NEAR(unbound::dot(side->position_mm - centre, forward), 0.0, 1.0);
    }
}

TEST(SceneOrbitCameraPoseTest, AScriptedLookTurnsTheOrbitWithTheSuit) {
    SceneScript const script = parsedScript({"--camera", "side", "--do", "look:90,0@0"});
    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    WorldState const world = stepScene(script, setup.world, setup.map, 0).world;
    std::optional<unbound::CameraPose> const pose =
        unbound::tools::sceneOrbitCameraPose(script, world);
    ASSERT_TRUE(pose.has_value());
    double const yaw = unbound::yawFromQuantum(world.agents[0].live.look.view_yaw);
    ASSERT_NEAR(yaw, std::numbers::pi / 2.0, 0.01);
    unbound::Vec3d const arm = pose->position_mm - centreMm(world.agents[0]);
    EXPECT_NEAR(unbound::dot(arm, {std::cos(yaw), std::sin(yaw), 0.0}), 0.0, 1.0);
}

TEST(SceneOrbitCameraPoseTest, CameraAgentMovesThePivot) {
    SceneScript const script = parsedScript({"--agent", "x=3000", "--camera-agent", "1"});
    WorldState const world = buildSceneSetup(script, flatFloor(), GameConfig{}).world;
    std::optional<unbound::CameraPose> const pose =
        unbound::tools::sceneOrbitCameraPose(script, world);
    ASSERT_TRUE(pose.has_value());
    EXPECT_LE(rayMissMm(*pose, centreMm(world.agents[1])), 1.0);
    EXPECT_NEAR(length(pose->position_mm - centreMm(world.agents[1])), script.distance_mm, 1.0);
}

TEST(SceneOrbitCameraPoseTest, ADistanceWellPastTwentyMetresIsHonoured) {
    SceneScript const script = parsedScript({"--distance", "400000"});
    WorldState const world = buildSceneSetup(script, flatFloor(), GameConfig{}).world;
    std::optional<unbound::CameraPose> const pose =
        unbound::tools::sceneOrbitCameraPose(script, world);
    ASSERT_TRUE(pose.has_value());
    EXPECT_NEAR(length(pose->position_mm - centreMm(world.agents[0])), 400000.0, 1.0);
}

// -- sceneInputsForTick, laser and aim_point --------------------------------------------------

unbound::PlayerControls const& egoControls(unbound::WorldInput const& input) {
    return input.agent_inputs[0].controls;
}

TEST(SceneInputsForTickTest, LaserOnATickZeroSwitchToTheLargeCarrierLeavesItUnguided) {
    Loadout const loadout = unbound::tools::resolveLoadout(parsedScript({"--suit", "heavy"}), {});
    std::optional<int> large;
    std::optional<int> plain;
    for (int slot = 1; slot <= static_cast<int>(InventorySlot::k_weapon_4); ++slot) {
        if (loadout.weapons[static_cast<std::size_t>(slot)] == WeaponType::k_none) continue;
        bool const is_large =
            unbound::carrierClass(unbound::suit::SuitType::k_heavy, loadout.weapons,
                                  static_cast<InventorySlot>(slot)) ==
            unbound::weapon::WeaponCategoryType::k_large;
        (is_large ? large : plain) = slot;
    }
    ASSERT_TRUE(large.has_value());
    ASSERT_TRUE(plain.has_value());

    std::string const plain_token = std::to_string(*plain);
    std::string const action = "switch:" + std::to_string(*large) + "@0";
    SceneScript const script =
        parsedScript({"--suit", "heavy", "--slot", plain_token, "--laser", "--do", action});
    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    ASSERT_EQ(setup.world.agents[0].live.slots.current, *plain);
    WorldState world = setup.world;
    for (std::int64_t tick = 0; tick < 30; ++tick) {
        world = stepScene(script, world, setup.map, tick).world;
    }
    EXPECT_EQ(world.agents[0].live.slots.current, *large);
    EXPECT_FALSE(world.agents[0].live.look.guided);
}

TEST(SceneInputsForTickTest, LaserIsHeldOnAPlainSlot) {
    SceneScript const script = parsedScript({"--suit", "medium", "--laser"});
    SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
    WorldState world = setup.world;
    for (std::int64_t tick = 0; tick < 5; ++tick) {
        EXPECT_TRUE(egoControls(sceneInputsForTick(script, world, tick)).laser_held) << tick;
        world = stepScene(script, world, setup.map, tick).world;
    }
}

TEST(SceneInputsForTickTest, AWinningAimPointIsRoundedAndLeavesTheScriptedView) {
    SceneScript const script =
        parsedScript({"--do", "look:30,10@0,aim_point:1000.4,-2000.6,750@0"});
    WorldState const world = buildSceneSetup(script, flatFloor(), GameConfig{}).world;
    unbound::PlayerControls const controls = egoControls(sceneInputsForTick(script, world, 5));
    unbound::PlayerInputState const look = unbound::tools::inputForTick(script, 0, 5);
    ASSERT_TRUE(controls.aim_target.has_value());
    EXPECT_QUANTITY_EQ(controls.aim_target->x, 1000 * mm);
    EXPECT_QUANTITY_EQ(controls.aim_target->y, -2001 * mm);
    EXPECT_QUANTITY_EQ(controls.aim_target->z, 750 * mm);
    EXPECT_EQ(controls.view_yaw, look.controls.view_yaw);
    EXPECT_EQ(controls.view_pitch, look.controls.view_pitch);
}

TEST(SceneInputsForTickTest, ALaterAimAtWinsBackAndATieGoesToAimAt) {
    for (std::string_view const actions :
         {"aim_point:1,2,3@0,aim_at:1@100", "aim_at:1@100,aim_point:1,2,3@100"}) {
        SCOPED_TRACE(actions);
        SceneScript const script = parsedScript({"--agent", "x=6000", "--do", actions});
        WorldState const world = buildSceneSetup(script, flatFloor(), GameConfig{}).world;
        unbound::PlayerControls const controls = egoControls(sceneInputsForTick(script, world, 20));
        Vec3Point<ExactLength> const centre = agentCapsuleCentre(world.agents[1]);
        ASSERT_TRUE(controls.aim_target.has_value());
        EXPECT_QUANTITY_EQ(controls.aim_target->x, centre.x);
        EXPECT_QUANTITY_EQ(controls.aim_target->z, centre.z);
    }
}

TEST(SceneInputsForTickTest, ALaterAimPointBeatsAnEarlierLiveAimAt) {
    SceneScript const script = parsedScript(
        {"--agent", "x=6000", "--do", "look:30,10@0,aim_at:1@0,aim_point:1000.4,-2000.6,750@100"});
    WorldState const world = buildSceneSetup(script, flatFloor(), GameConfig{}).world;

    unbound::PlayerControls const before = egoControls(sceneInputsForTick(script, world, 9));
    Vec3Point<ExactLength> const centre = agentCapsuleCentre(world.agents[1]);
    ASSERT_TRUE(before.aim_target.has_value());
    EXPECT_QUANTITY_EQ(before.aim_target->x, centre.x);
    EXPECT_QUANTITY_EQ(before.aim_target->y, centre.y);
    EXPECT_QUANTITY_EQ(before.aim_target->z, centre.z);

    unbound::PlayerControls const after = egoControls(sceneInputsForTick(script, world, 10));
    unbound::PlayerInputState const look = unbound::tools::inputForTick(script, 0, 10);
    ASSERT_TRUE(after.aim_target.has_value());
    EXPECT_QUANTITY_EQ(after.aim_target->x, 1000 * mm);
    EXPECT_QUANTITY_EQ(after.aim_target->y, -2001 * mm);
    EXPECT_QUANTITY_EQ(after.aim_target->z, 750 * mm);
    EXPECT_EQ(after.view_yaw, look.controls.view_yaw);
    EXPECT_EQ(after.view_pitch, look.controls.view_pitch);
}

TEST(SceneInputsForTickTest, AWinningAimAtOnAnAbsentAgentHoldsTheViewOverAnEarlierAimPoint) {
    SceneScript const script =
        parsedScript({"--agent", "x=6000", "--do", "look:30,10@0,aim_point:1,2,3@0,aim_at:1@100"});
    WorldState world = buildSceneSetup(script, flatFloor(), GameConfig{}).world;
    world.agents.pop_back();

    unbound::PlayerControls const controls = egoControls(sceneInputsForTick(script, world, 20));
    Vec3Point<ExactLength> const ray =
        aimTargetFor(world.agents[0], controls.view_yaw, controls.view_pitch);
    EXPECT_EQ(controls.view_yaw, world.agents[0].live.look.view_yaw);
    EXPECT_EQ(controls.view_pitch, world.agents[0].live.look.view_pitch);
    ASSERT_TRUE(controls.aim_target.has_value());
    EXPECT_QUANTITY_EQ(controls.aim_target->x, ray.x);
    EXPECT_QUANTITY_EQ(controls.aim_target->y, ray.y);
    EXPECT_QUANTITY_EQ(controls.aim_target->z, ray.z);
}

// -- Smoke --------------------------------------------------------------------------------------

TEST(SceneSmokeTest, AHeldLaserAimedAtARunnerKeepsItsMarkOnEveryTickPastTheWarmUp) {
    SceneScript const script =
        parsedScript({"--map", "flat", "--ego-team", "1", "--suit", "medium", "--laser", "--agent",
                      "suit=light,team=2,x=20000,y=-6000", "--do", "aim_at:1@0,1:move:l:2000@0"});
    SceneSetup const setup =
        buildSceneSetup(script, unbound::tools::resolveSceneMap(script.map_name), GameConfig{});
    WorldState world = setup.world;
    std::int64_t const warm_up_ticks =
        unbound::k_laser_warmup_ns.numerical_value_in(ns) / unbound::k_physics_tick_ns;
    for (std::int64_t tick = 0; tick < 200; ++tick) {
        world = stepScene(script, world, setup.map, tick).world;
        if (tick <= warm_up_ticks) continue;
        ASSERT_EQ(world.agents[0].live.look.laser_mark, std::optional<std::uint64_t>(1))
            << "tick " << tick;
    }
}

TEST(SceneSmokeTest, AThrownFlagFliesThenRestsAndIsNotGrabbedAgain) {
    SceneScript const script =
        parsedScript({"--map", "flat", "--flags", "--do", "throw@100", "--until", "2500"});
    SceneSetup const setup =
        buildSceneSetup(script, unbound::tools::resolveSceneMap(script.map_name), GameConfig{});
    WorldState world = setup.world;
    std::optional<std::size_t> carried;
    for (std::size_t i = 0; i < world.flags.size(); ++i) {
        if (world.flags[i].live.phase == FlagPhase::k_carried) carried = i;
    }
    ASSERT_TRUE(carried.has_value());

    bool flew = false;
    bool rested_after_flying = false;
    for (std::int64_t tick = 0; tick <= lastSceneTick(script); ++tick) {
        unbound::tools::SceneTick const stepped = stepScene(script, world, setup.map, tick);
        world = stepped.world;
        flew = flew || world.flags[*carried].live.phase == FlagPhase::k_flying;
        rested_after_flying = rested_after_flying ||
                              (flew && world.flags[*carried].live.phase == FlagPhase::k_dropped);
        for (unbound::FlagEvent const& event : stepped.events.flags) {
            EXPECT_NE(event.kind, unbound::FlagEventKind::k_grabbed) << "tick " << tick;
        }
    }
    EXPECT_TRUE(flew);
    EXPECT_TRUE(rested_after_flying);
}

// The whole path the scene tools take: arguments, the shipped side-base map, the staged flag.
TEST(SceneSmokeTest, ZoneOwnerOnTheSideBaseMapStagesAZoneFlagOfThatTeam) {
    SceneScript const script =
        parsedScript({"--map", "ubdev_side_base", "--flag-ahead", "6000", "--zone-owner", "1"});
    SceneSetup const setup =
        buildSceneSetup(script, unbound::tools::resolveSceneMap(script.map_name), GameConfig{});

    ASSERT_EQ(setup.world.flags.size(), 1u);
    FlagState const& flag = setup.world.flags[0];
    ASSERT_TRUE(isZoneFlag(flag));
    EXPECT_EQ(flagTeam(flag), 1);
    // The zone it names is the map's flag zone.
    ASSERT_LT(static_cast<std::size_t>(flag.spawn.zone_index), setup.map.zones.size());
    EXPECT_EQ(setup.map.zones[static_cast<std::size_t>(flag.spawn.zone_index)].kind,
              unbound::MapZoneKind::k_flag);
}

// -- loadSceneConfig ----------------------------------------------------------------------------

class ScopedConfigDir {
   public:
    explicit ScopedConfigDir(std::string const& name)
        : m_dir(std::filesystem::path(::testing::TempDir()) / name) {
        // loadSceneConfig's \pre, met by every test that holds a config directory.
        unbound::installLoadoutChoices();
        std::filesystem::remove_all(m_dir);
        std::filesystem::create_directories(m_dir);
        ::setenv("UNBOUND_CONFIG_DIR", m_dir.c_str(), 1);
    }
    ~ScopedConfigDir() { ::unsetenv("UNBOUND_CONFIG_DIR"); }
    ScopedConfigDir(ScopedConfigDir const&) = delete;
    ScopedConfigDir& operator=(ScopedConfigDir const&) = delete;

    [[nodiscard]] std::string path() const { return m_dir.string(); }
    void write(std::string const& name, std::string const& text) const {
        std::ofstream(m_dir / name, std::ios::binary) << text;
    }
    [[nodiscard]] std::map<std::string, std::string> contents() const {
        std::map<std::string, std::string> files;
        for (std::filesystem::directory_entry const& entry :
             std::filesystem::directory_iterator(m_dir)) {
            std::ifstream in(entry.path(), std::ios::binary);
            std::ostringstream text;
            text << in.rdbuf();
            files[entry.path().filename().string()] = text.str();
        }
        return files;
    }

   private:
    std::filesystem::path m_dir;
};

std::string loadoutsFile(unbound::suit::SuitType suit) {
    GameConfig config;
    unbound::loadoutToConfig(config, 1, "fixture", unbound::defaultLoadout(suit));
    return unbound::serializeGameConfigDomain(unbound::ConfigSection::k_loadouts, config);
}

TEST(SceneConfigDirTest, FollowsUnboundConfigDir) {
    ScopedConfigDir const dir("scene_config_dir");
    EXPECT_EQ(unbound::tools::sceneConfigDir(), dir.path());
}

TEST(LoadSceneConfigTest, AnAllDefaultScriptTakesNoSavedLoadoutAndWritesNothing) {
    ScopedConfigDir const dir("scene_config_default");
    dir.write("default.loadouts.cfg", loadoutsFile(unbound::suit::SuitType::k_heavy));
    auto const before = dir.contents();

    GameConfig const config = unbound::tools::loadSceneConfig(parsedScript({}));
    EXPECT_FALSE(unbound::domainDiffers(unbound::ConfigSection::k_loadouts, config, GameConfig{}));
    EXPECT_EQ(dir.contents(), before);
}

TEST(LoadSceneConfigTest, ASavedLoadoutReadsTheDefaultSetAndLeavesTheDirectoryUntouched) {
    ScopedConfigDir const dir("scene_config_saved");
    dir.write("default.loadouts.cfg", loadoutsFile(unbound::suit::SuitType::k_heavy));
    dir.write("mine.loadouts.cfg", loadoutsFile(unbound::suit::SuitType::k_medium));
    ASSERT_TRUE(unbound::writeActiveSelectionForName(dir.path(), "mine"));
    auto const before = dir.contents();
    ASSERT_TRUE(before.contains("active.cfg"));

    SceneScript const script = parsedScript({"--loadout", "1"});
    GameConfig const config = unbound::tools::loadSceneConfig(script);
    EXPECT_EQ(unbound::loadoutFromConfig(config, 1).suit, unbound::suit::SuitType::k_heavy);
    EXPECT_EQ(dir.contents(), before);
}

TEST(LoadSceneConfigTest, ASavedLoadoutInAnEmptyDirectoryFallsToSchemaDefaultsAndWritesNothing) {
    ScopedConfigDir const dir("scene_config_empty");
    GameConfig const config = unbound::tools::loadSceneConfig(parsedScript({"--loadout", "1"}));
    EXPECT_FALSE(unbound::domainDiffers(unbound::ConfigSection::k_loadouts, config, GameConfig{}));
    EXPECT_TRUE(dir.contents().empty());
}

std::string ownProjectileOverrideGameFile(int percent) {
    GameConfig config;
    config.color_scheme = "override";
    config.color_own_projectile_r = 255;
    config.color_own_projectile_g = 0;
    config.color_own_projectile_b = 0;
    config.color_own_projectile_percent = percent;
    config.fov_deg = GameConfig{}.fov_deg + 10;
    return unbound::serializeGameConfigDomain(unbound::ConfigSection::k_game, config);
}

TEST(LoadSceneConfigTest, AnAllDefaultScriptTakesOnlyTheDefaultSetsColourKeys) {
    ScopedConfigDir const dir("scene_config_colours");
    dir.write("default.game.cfg", ownProjectileOverrideGameFile(50));
    dir.write("default.loadouts.cfg", loadoutsFile(unbound::suit::SuitType::k_heavy));

    GameConfig const config = unbound::tools::loadSceneConfig(parsedScript({}));
    EXPECT_EQ(config.color_scheme, "override");
    EXPECT_EQ(config.color_own_projectile_r, 255);
    EXPECT_EQ(config.color_own_projectile_g, 0);
    EXPECT_EQ(config.color_own_projectile_b, 0);
    EXPECT_EQ(config.color_own_projectile_percent, 50);
    EXPECT_EQ(config.fov_deg, GameConfig{}.fov_deg);
    EXPECT_FALSE(unbound::domainDiffers(unbound::ConfigSection::k_loadouts, config, GameConfig{}));
}

// -- scenePalette -------------------------------------------------------------------------------

TEST(ScenePaletteTest, AHalfOwnProjectileOverrideTintsTheEgosRound) {
    ScopedConfigDir const dir("scene_palette_override");
    dir.write("default.game.cfg", ownProjectileOverrideGameFile(50));
    GameConfig const config = unbound::tools::loadSceneConfig(parsedScript({}));
    SceneSetup const setup = buildSceneSetup(parsedScript({}), flatFloor(), config);
    ASSERT_FALSE(setup.world.agents.empty());
    unbound::PlayerState const& ego = setup.world.agents.front();
    unbound::Color const weapon_color{0, 200, 0, 255};

    unbound::ColorPalette const tinted = unbound::tools::scenePalette(config, setup.world);
    unbound::ColorPalette const plain = unbound::tools::scenePalette(GameConfig{}, setup.world);
    EXPECT_NE(
        unbound::paletteProjectile(tinted, ego.spawn.agent_id, ego.spawn.team_id, weapon_color),
        weapon_color);
    EXPECT_EQ(
        unbound::paletteProjectile(plain, ego.spawn.agent_id, ego.spawn.team_id, weapon_color),
        weapon_color);
}

TEST(ScenePaletteTest, ViewsAsTheEgoOrAsASpectatorWithoutAgents) {
    SceneSetup const setup = buildSceneSetup(parsedScript({}), flatFloor(), GameConfig{});
    ASSERT_FALSE(setup.world.agents.empty());
    unbound::PlayerState const& ego = setup.world.agents.front();
    unbound::ColorPalette const palette = unbound::tools::scenePalette(GameConfig{}, setup.world);
    EXPECT_EQ(palette.viewer, (unbound::ColorViewer{ego.spawn.agent_id, ego.spawn.team_id}));

    unbound::ColorPalette const empty =
        unbound::tools::scenePalette(GameConfig{}, unbound::WorldState{});
    EXPECT_EQ(empty.viewer, (unbound::ColorViewer{std::nullopt, unbound::k_spectator_team}));
}

// -- writeSceneTrace ----------------------------------------------------------------------------

TEST(WriteSceneTraceTest, CreatesParentDirectoriesAndHoldsTheText) {
    std::filesystem::path const root =
        std::filesystem::path(::testing::TempDir()) / "scene_trace_nested";
    std::filesystem::remove_all(root);
    std::filesystem::path const path = root / "a" / "b" / "trace.txt";

    ASSERT_TRUE(unbound::tools::writeSceneTrace("test", path.string(), "tick 0\n"));
    std::ifstream in(path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    EXPECT_EQ(text.str(), "tick 0\n");
}

TEST(WriteSceneTraceTest, AnUnwritablePathReturnsFalse) {
    std::filesystem::path const file =
        std::filesystem::path(::testing::TempDir()) / "scene_trace_plain_file";
    std::ofstream(file) << "x";
    EXPECT_FALSE(
        unbound::tools::writeSceneTrace("test", (file / "trace.txt").string(), "tick 0\n"));
}

}  // namespace

// The melee key from a script: a tap presses and holds on its start tick only; a hold keeps the
// level for its duration and presses on its start tick only.
TEST(SceneInputsForTickTest, MeleeTapAndHoldDriveTheMeleeKey) {
    struct Case {
        char const* action;
        std::int64_t held_last;
    };
    for (Case const c : {Case{"melee@100", 10}, Case{"melee_hold:300@100", 39}}) {
        SCOPED_TRACE(c.action);
        std::variant<SceneScript, std::string> const parsed =
            unbound::tools::parseSceneArgs({"--out", "unwritten", "--do", c.action});
        ASSERT_TRUE(std::holds_alternative<SceneScript>(parsed)) << std::get<std::string>(parsed);
        SceneScript const& script = std::get<SceneScript>(parsed);
        SceneSetup const setup = buildSceneSetup(script, flatFloor(), GameConfig{});
        for (std::int64_t tick = 0; tick <= 50; ++tick) {
            unbound::WorldInput const input = sceneInputsForTick(script, setup.world, tick);
            ASSERT_FALSE(input.agent_inputs.empty());
            bool const held = input.agent_inputs[0].controls.melee_held;
            bool const pressed =
                std::get<unbound::PlayerIntents>(input.agent_inputs[0].decisions).melee_pressed;
            EXPECT_EQ(held, tick >= 10 && tick <= c.held_last) << "tick " << tick;
            EXPECT_EQ(pressed, tick == 10) << "tick " << tick;
        }
    }
}
