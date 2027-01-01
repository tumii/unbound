/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/model_run.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <numbers>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/app/model_shot.hpp"
#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/serve/model_shot_spec.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// app/model_run.hpp: the suit that lives on while its description changes.
namespace unbound::app {
namespace {

bool const k_g_choices_installed = [] {
    installLoadoutChoices();
    return true;
}();

constexpr std::int64_t k_ms = 1'000'000;
constexpr std::array k_suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                             suit::SuitType::k_heavy};
constexpr std::size_t k_arm_item_key = 5;
constexpr std::size_t k_arm_weapon_key = 8;

/// \brief A spec that settles for nothing, so a new world is at tick 0.
ModelShotSpec quickSpec(suit::SuitType suit = suit::SuitType::k_heavy) {
    ModelShotSpec spec;
    spec.suit = suit;
    spec.settle_ms = 0;
    return spec;
}

ModelShotSpec withArmWeapon(ModelShotSpec spec, std::string const& weapon) {
    spec.loadout_tokens[k_arm_item_key] = "weapon";
    spec.loadout_tokens[k_arm_weapon_key] = weapon;
    return spec;
}

PlayerState const& agentOf(ModelRun const& run) { return run.world().agents.at(0); }
std::uint64_t idOf(ModelRun const& run) { return agentOf(run).spawn.agent_id; }
std::int64_t tickOf(ModelRun const& run) { return toNanos(run.world().tick); }
InventorySlot slotOf(ModelRun const& run) {
    return static_cast<InventorySlot>(agentOf(run).live.slots.current);
}

void expectFeetAt(Vec3Point<ExactLength> const& expected, ModelRun const& run,
                  std::string const& what = {}) {
    Vec3Point<ExactLength> const& feet = agentOf(run).live.body.position;
    EXPECT_QUANTITY_EQ(expected.x, feet.x) << what;
    EXPECT_QUANTITY_EQ(expected.y, feet.y) << what;
    EXPECT_QUANTITY_EQ(expected.z, feet.z) << what;
}

TEST(ModelRunTest, TheFirstUpdateStandsTheSuitOnTheStageWithItsLoadout) {
    for (suit::SuitType const suit : k_suits) {
        ModelShotSpec spec;
        spec.suit = suit;
        spec.team = 2;
        spec.settle_ms = 200;
        ModelRun run;
        ASSERT_EQ(run.update(spec, 0), "");
        PlayerState const placed = buildModelShotWorld(spec).agents.at(0);
        ASSERT_EQ(run.world().agents.size(), 1U);
        EXPECT_EQ(agentOf(run).spawn.suit_type, suit);
        EXPECT_EQ(agentOf(run).spawn.team_id, 2);
        EXPECT_EQ(agentOf(run).spawn.loadout.weapons, placed.spawn.loadout.weapons);
        EXPECT_EQ(agentOf(run).spawn.arm_weapon, placed.spawn.arm_weapon);
        EXPECT_EQ(agentOf(run).live.slots.current, placed.live.slots.current);
        expectFeetAt(placed.live.body.position, run, std::string(suit::name(suit)));
    }
}

TEST(ModelRunTest, ANewWorldIsSettledAndUsesNoElapsedTime) {
    for (int const settle_ms : {0, 10, 500}) {
        ModelShotSpec spec = quickSpec();
        spec.settle_ms = settle_ms;
        ModelRun run;
        ASSERT_EQ(run.update(spec, 70 * k_ms), "");
        EXPECT_EQ(tickOf(run), settle_ms * k_ms);
        spec.suit = suit::SuitType::k_light;
        ASSERT_EQ(run.update(spec, 70 * k_ms), "");
        EXPECT_EQ(tickOf(run), settle_ms * k_ms);
    }
}

TEST(ModelRunTest, OneTicksTimeMovesTheWorldByOneTick) {
    ModelRun run;
    ASSERT_EQ(run.update(quickSpec(), 0), "");
    std::uint64_t const id = idOf(run);
    ASSERT_EQ(run.update(quickSpec(), k_physics_tick_ns), "");
    EXPECT_EQ(tickOf(run), k_physics_tick_ns);
    EXPECT_EQ(idOf(run), id);
}

TEST(ModelRunTest, TimeIsHeldBetweenZeroAndTheLongestStep) {
    ModelRun run;
    ASSERT_EQ(run.update(quickSpec(), 0), "");
    for (std::int64_t const elapsed :
         {std::int64_t{-1}, -k_physics_tick_ns, std::numeric_limits<std::int64_t>::min()}) {
        ASSERT_EQ(run.update(quickSpec(), elapsed), "");
        EXPECT_EQ(tickOf(run), 0) << elapsed;
    }
    std::int64_t expected = 0;
    for (std::int64_t const elapsed :
         {k_model_run_max_step_ns, k_model_run_max_step_ns + 1, std::int64_t{3'600'000} * k_ms,
          std::numeric_limits<std::int64_t>::max()}) {
        ASSERT_EQ(run.update(quickSpec(), elapsed), "");
        expected += k_model_run_max_step_ns;
        EXPECT_EQ(tickOf(run), expected) << elapsed;
    }
}

TEST(ModelRunTest, RemaindersAddUp) {
    ModelRun run;
    ASSERT_EQ(run.update(quickSpec(), 0), "");
    for (int i = 1; i <= 10; ++i) {
        EXPECT_EQ(tickOf(run), 0);
        ASSERT_EQ(run.update(quickSpec(), k_physics_tick_ns / 10), "");
    }
    EXPECT_EQ(tickOf(run), k_physics_tick_ns);
    ASSERT_EQ(run.update(quickSpec(), k_physics_tick_ns * 3 / 2), "");
    EXPECT_EQ(tickOf(run), 2 * k_physics_tick_ns);
    ASSERT_EQ(run.update(quickSpec(), k_physics_tick_ns / 2), "");
    EXPECT_EQ(tickOf(run), 3 * k_physics_tick_ns);
}

TEST(ModelRunTest, TheSceneIsAtTheTickPlusTheRemainder) {
    ModelRun run;
    ASSERT_EQ(run.update(quickSpec(), 0), "");
    ASSERT_EQ(run.update(quickSpec(), k_physics_tick_ns + 3 * k_ms), "");
    FrameScene const scene = run.scene(ColorPalette{});
    EXPECT_EQ(scene.snapshot_ns, tickOf(run));
    EXPECT_EQ(scene.pose_ns, tickOf(run) + 3 * k_ms);
}

TEST(ModelRunTest, ANewWorldStartsWithoutARemainder) {
    ModelRun run;
    ASSERT_EQ(run.update(quickSpec(), 0), "");
    ASSERT_EQ(run.update(quickSpec(), k_physics_tick_ns - k_ms), "");
    ModelShotSpec const other = quickSpec(suit::SuitType::k_light);
    ASSERT_EQ(run.update(other, 0), "");
    EXPECT_EQ(run.scene(ColorPalette{}).pose_ns, 0);
    ASSERT_EQ(run.update(other, k_ms), "");
    EXPECT_EQ(tickOf(run), 0);
}

using Change = std::pair<std::string, std::function<void(ModelShotSpec&)>>;

TEST(ModelRunTest, SuitTokensTeamAndFlagEachGiveAWorldWithAnUnusedId) {
    std::vector<Change> changes = {
        {"suit", [](ModelShotSpec& s) { s.suit = suit::SuitType::k_light; }},
        {"team", [](ModelShotSpec& s) { s.team = 1; }},
        {"flag", [](ModelShotSpec& s) { s.flag_team = 2; }}};
    for (std::size_t i = 0; i < k_model_loadout_keys.size(); ++i) {
        changes.emplace_back(k_model_loadout_keys[i],
                             [i](ModelShotSpec& s) { s.loadout_tokens[i] = "none"; });
    }
    ModelRun run;
    ASSERT_EQ(run.update(quickSpec(), 0), "");
    std::set<std::uint64_t> used{idOf(run)};
    for (auto const& [what, change] : changes) {
        // There and back: the earlier spec's world is a new one too.
        ModelShotSpec changed = quickSpec();
        change(changed);
        for (ModelShotSpec const& spec : {changed, quickSpec()}) {
            ASSERT_EQ(run.update(spec, k_model_run_max_step_ns), "") << what;
            EXPECT_TRUE(used.insert(idOf(run)).second) << what;
            EXPECT_EQ(tickOf(run), 0) << what;
            EXPECT_EQ(agentOf(run).spawn.suit_type, spec.suit);
            EXPECT_EQ(agentOf(run).spawn.team_id, spec.team);
            EXPECT_EQ(run.world().flags.size(), spec.flag_team == 0 ? 0U : 1U);
        }
    }
}

TEST(ModelRunTest, EveryOtherKeyKeepsTheWorld) {
    std::vector<Change> const changes = {
        {"suit_model", [](ModelShotSpec& s) { s.suit_model = "capsule"; }},
        {"mesh_armor", [](ModelShotSpec& s) { s.mesh_armor = false; }},
        {"gender", [](ModelShotSpec& s) { s.gender = Gender::k_female; }},
        {"in_hand", [](ModelShotSpec& s) { s.in_hand = ModelInHand::k_melee; }},
        {"body_color", [](ModelShotSpec& s) { s.body_color = {1, 2, 3}; }},
        {"effect_color", [](ModelShotSpec& s) { s.effect_color = {1, 2, 3}; }},
        {"look_yaw", [](ModelShotSpec& s) { s.look_yaw_deg = 90.0; }},
        {"look_pitch", [](ModelShotSpec& s) { s.look_pitch_deg = 30.0; }},
        {"camera_at", [](ModelShotSpec& s) { s.camera_at = {3000.0, 0.0, 1500.0}; }},
        {"look_at", [](ModelShotSpec& s) { s.look_at = {0.0, 0.0, 900.0}; }},
        {"settle_ms", [](ModelShotSpec& s) { s.settle_ms = 3000; }}};
    ModelRun run;
    ASSERT_EQ(run.update(quickSpec(), 0), "");
    std::uint64_t const id = idOf(run);
    std::int64_t ticks = 0;
    for (auto const& [what, change] : changes) {
        ModelShotSpec changed = quickSpec();
        change(changed);
        ASSERT_EQ(run.update(changed, k_physics_tick_ns), "") << what;
        EXPECT_EQ(idOf(run), id) << what;
        EXPECT_EQ(tickOf(run), ++ticks * k_physics_tick_ns) << what;
    }
}

TEST(ModelRunTest, TheSceneShowsTheLatestSpec) {
    ModelRun run;
    ASSERT_EQ(run.update(quickSpec(), 0), "");
    CameraPose const before = run.scene(ColorPalette{}).camera_override.value();
    ModelShotSpec changed = quickSpec();
    changed.gender = Gender::k_female;
    changed.mesh_armor = false;
    changed.camera_at = {3000.0, 0.0, 1500.0};
    ASSERT_EQ(run.update(changed, 0), "");
    FrameScene const scene = run.scene(ColorPalette{});
    EXPECT_EQ(scene.ego_gender, Gender::k_female);
    EXPECT_FALSE(scene.mesh_armor);
    EXPECT_EQ(scene.ego.spawn.agent_id, idOf(run));
    CameraPose const expected = modelShotCamera(changed, agentOf(run));
    ASSERT_TRUE(scene.camera_override.has_value());
    EXPECT_DOUBLE_EQ(scene.camera_override->position_mm.x, expected.position_mm.x);
    EXPECT_DOUBLE_EQ(scene.camera_override->position_mm.y, expected.position_mm.y);
    EXPECT_DOUBLE_EQ(scene.camera_override->yaw_rad, expected.yaw_rad);
    EXPECT_NE(scene.camera_override->yaw_rad, before.yaw_rad);
    EXPECT_FALSE(scene.death_debris);
}

TEST(ModelRunTest, AChangedLookIsHeldFromTheNextTick) {
    ModelRun run;
    ASSERT_EQ(run.update(quickSpec(), 0), "");
    ModelShotSpec turned = quickSpec();
    turned.look_yaw_deg = 135.0;
    turned.look_pitch_deg = -40.0;
    ASSERT_EQ(run.update(turned, k_physics_tick_ns), "");
    EXPECT_EQ(agentOf(run).live.look.view_yaw, yawToQuantum(135.0 * std::numbers::pi / 180.0));
    EXPECT_EQ(agentOf(run).live.look.view_pitch, pitchToQuantum(-40.0 * std::numbers::pi / 180.0));
}

// --- the slot in hand ---

/// \brief Shows `spec` for one tick and expects `slot` in hand, reached by a switch on that tick.
void expectSwitch(ModelRun& run, ModelShotSpec const& spec, InventorySlot slot,
                  std::string const& what) {
    std::uint64_t const id = idOf(run);
    std::uint8_t const before = agentOf(run).live.slots.current;
    ASSERT_NE(before, static_cast<std::uint8_t>(slot)) << what;
    ASSERT_EQ(run.update(spec, k_physics_tick_ns), "") << what;
    EXPECT_EQ(slotOf(run), slot) << what;
    EXPECT_EQ(idOf(run), id) << what << ": a switch, not a new world";
    EXPECT_TRUE(agentOf(run).live.slots.switched_at.has_value()) << what;
    EXPECT_EQ(run.scene(ColorPalette{}).ego_presentation.previous_slot, before) << what;
}

TEST(ModelRunTest, AChangedInHandIsCurrentAfterOneTick) {
    ModelRun run;
    ModelShotSpec spec = quickSpec(suit::SuitType::k_heavy);
    ASSERT_EQ(run.update(spec, 0), "");
    auto const spawn_slot =
        static_cast<InventorySlot>(defaultSpawnSlot(agentOf(run).spawn.loadout.weapons));
    std::vector<std::pair<ModelInHand, InventorySlot>> const slots = {
        {ModelInHand::k_melee, InventorySlot::k_melee},
        {ModelInHand::k_weapon_1, InventorySlot::k_weapon_1},
        {ModelInHand::k_weapon_2, InventorySlot::k_weapon_2},
        {ModelInHand::k_weapon_3, InventorySlot::k_weapon_3},
        {ModelInHand::k_weapon_4, InventorySlot::k_weapon_4}};
    for (auto const& [in_hand, slot] : slots) {
        std::string const what = "slot " + std::to_string(static_cast<int>(slot));
        if (slot != spawn_slot) {
            spec.in_hand = in_hand;
            expectSwitch(run, spec, slot, what);
            spec.in_hand = ModelInHand::k_default;
            expectSwitch(run, spec, spawn_slot, what + " back to default");
        }
    }
}

/// \brief The tokens of every weapon an arm can hold in hand on `suit`.
std::vector<std::string> armWeaponsOf(suit::SuitType suit) {
    std::vector<std::string> names;
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (d.type == weapon::WeaponType::k_none || !fitsArmSlot(d.type)) continue;
        std::string const name{weapon::name(d.type)};
        ModelShotSpec spec = withArmWeapon(quickSpec(suit), name);
        spec.in_hand = ModelInHand::k_arm;
        if (!modelShotSpecError(spec).empty()) continue;
        if (buildModelShotWorld(spec).agents.at(0).spawn.arm_weapon == d.type) {
            names.push_back(name);
        }
    }
    return names;
}

TEST(ModelRunTest, TheArmComesIntoHandAndGoesBackForEverySuitAndArmWeapon) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<std::string> const weapons = armWeaponsOf(suit);
        ASSERT_FALSE(weapons.empty()) << suit::name(suit);
        for (std::string const& weapon : weapons) {
            std::string const what = std::string(suit::name(suit)) + " with " + weapon;
            ModelShotSpec spec = withArmWeapon(quickSpec(suit), weapon);
            ModelRun run;
            ASSERT_EQ(run.update(spec, 0), "") << what;
            InventorySlot const spawn_slot = slotOf(run);
            EXPECT_EQ(agentOf(run).live.arm.item, ArmItem::k_weapon) << what;

            spec.in_hand = ModelInHand::k_arm;
            expectSwitch(run, spec, InventorySlot::k_arm, what + ", arm from default");
            spec.in_hand = ModelInHand::k_melee;
            expectSwitch(run, spec, InventorySlot::k_melee, what + ", melee from arm");
            spec.in_hand = ModelInHand::k_arm;
            expectSwitch(run, spec, InventorySlot::k_arm, what + ", arm from melee");
            spec.in_hand = ModelInHand::k_default;
            expectSwitch(run, spec, spawn_slot, what + ", default from arm");
        }
    }
}

// A switch begun and finished: the arm stays in hand, fires nothing, and the suit stays as it was.
// Looked at after every tick, since a round may be gone a few ticks after its shot.
TEST(ModelRunTest, TheArmStaysInHand) {
    for (suit::SuitType const suit : k_suits) {
        ModelShotSpec spec = withArmWeapon(quickSpec(suit), "railgun");
        ModelRun run;
        ASSERT_EQ(run.update(spec, 0), "");
        Vec3Point<ExactLength> const feet = agentOf(run).live.body.position;
        spec.in_hand = ModelInHand::k_arm;
        ASSERT_EQ(run.update(spec, k_physics_tick_ns), "");
        std::optional<TickPoint> const switched_at = agentOf(run).live.slots.switched_at;
        for (int i = 0; i < 500; ++i) {
            ASSERT_TRUE(run.world().projectiles.empty()) << suit::name(suit) << " tick " << i;
            ASSERT_EQ(run.update(spec, k_physics_tick_ns), "");
            ASSERT_EQ(slotOf(run), InventorySlot::k_arm) << suit::name(suit) << " tick " << i;
        }
        EXPECT_EQ(agentOf(run).live.slots.switched_at, switched_at) << "one switch only";
        EXPECT_EQ(agentOf(run).live.arm.item, ArmItem::k_weapon);
        EXPECT_TRUE(run.world().projectiles.empty());
        EXPECT_EQ(agentOf(run).live.projectiles_spawned, 0U);
        expectFeetAt(feet, run, std::string(suit::name(suit)));
    }
}

TEST(ModelRunTest, ANewWorldStartsWithTheArmInHandWhenAskedFor) {
    ModelRun run;
    ASSERT_EQ(run.update(quickSpec(), 0), "");
    ModelShotSpec spec = withArmWeapon(quickSpec(suit::SuitType::k_light), "railgun");
    spec.in_hand = ModelInHand::k_arm;
    spec.settle_ms = 300;
    ASSERT_EQ(run.update(spec, 0), "");
    EXPECT_EQ(slotOf(run), InventorySlot::k_arm);
}

TEST(ModelRunTest, AnUpdateOfNoTimeSwitchesNothingYet) {
    ModelRun run;
    ModelShotSpec spec = quickSpec();
    ASSERT_EQ(run.update(spec, 0), "");
    InventorySlot const before = slotOf(run);
    ASSERT_NE(before, InventorySlot::k_melee);
    spec.in_hand = ModelInHand::k_melee;
    ASSERT_EQ(run.update(spec, 0), "");
    EXPECT_EQ(slotOf(run), before);
    ASSERT_EQ(run.update(spec, k_physics_tick_ns), "");
    EXPECT_EQ(slotOf(run), InventorySlot::k_melee);
}

// --- refusals ---

/// \brief Expects `actual` to show the same suit at the same time in the same look.
void expectSameScene(FrameScene const& expected, FrameScene const& actual) {
    EXPECT_EQ(actual.snapshot_ns, expected.snapshot_ns);
    EXPECT_EQ(actual.pose_ns, expected.pose_ns);
    EXPECT_EQ(actual.ego.spawn.agent_id, expected.ego.spawn.agent_id);
    EXPECT_EQ(actual.ego.spawn.suit_type, expected.ego.spawn.suit_type);
    EXPECT_EQ(actual.ego.live.slots.current, expected.ego.live.slots.current);
    EXPECT_EQ(actual.ego.live.look.view_yaw, expected.ego.live.look.view_yaw);
    EXPECT_EQ(actual.flags.size(), expected.flags.size());
    EXPECT_EQ(actual.suit_model, expected.suit_model);
    EXPECT_EQ(actual.mesh_armor, expected.mesh_armor);
    EXPECT_EQ(actual.ego_gender, expected.ego_gender);
    EXPECT_EQ(actual.ego_colors.player.r, expected.ego_colors.player.r);
    EXPECT_EQ(actual.ego_colors.effect.r, expected.ego_colors.effect.r);
    ASSERT_TRUE(actual.camera_override.has_value());
    ASSERT_TRUE(expected.camera_override.has_value());
    EXPECT_EQ(actual.camera_override->position_mm.x, expected.camera_override->position_mm.x);
    EXPECT_EQ(actual.camera_override->position_mm.y, expected.camera_override->position_mm.y);
    EXPECT_EQ(actual.camera_override->yaw_rad, expected.camera_override->yaw_rad);
}

TEST(ModelRunTest, AConflictLeavesWorldAndSceneAlone) {
    ModelRun run;
    ModelShotSpec const good = quickSpec(suit::SuitType::k_light);
    ASSERT_EQ(run.update(good, 0), "");
    ASSERT_EQ(run.update(good, 3 * k_physics_tick_ns + k_ms), "");
    std::uint64_t const id = idOf(run);
    FrameScene const before = run.scene(ColorPalette{});

    ModelShotSpec empty_slot = good;
    empty_slot.in_hand = ModelInHand::k_weapon_3;
    ModelShotSpec no_arm_weapon = quickSpec(suit::SuitType::k_heavy);
    no_arm_weapon.in_hand = ModelInHand::k_arm;
    ModelShotSpec flag_in_the_arm = withArmWeapon(good, "railgun");
    flag_in_the_arm.in_hand = ModelInHand::k_arm;
    flag_in_the_arm.flag_team = 1;
    for (ModelShotSpec bad : {empty_slot, no_arm_weapon, flag_in_the_arm}) {
        // Every key that only the scene reads differs too.
        bad.suit_model = "capsule";
        bad.mesh_armor = false;
        bad.gender = Gender::k_female;
        bad.body_color = {1, 2, 3};
        bad.effect_color = {200, 2, 3};
        bad.look_yaw_deg = 90.0;
        bad.camera_at = {3000.0, 500.0, 1500.0};
        std::string const message = modelShotSpecError(bad);
        ASSERT_NE(message, "");
        EXPECT_EQ(run.update(bad, k_model_run_max_step_ns), message);
        EXPECT_EQ(idOf(run), id);
        EXPECT_EQ(tickOf(run), 3 * k_physics_tick_ns);
        EXPECT_EQ(agentOf(run).spawn.suit_type, suit::SuitType::k_light);
        expectSameScene(before, run.scene(ColorPalette{}));
    }

    // The spec before is still the last accepted one.
    ASSERT_EQ(run.update(good, 0), "");
    EXPECT_EQ(idOf(run), id);
    expectSameScene(before, run.scene(ColorPalette{}));
}

TEST(ModelRunTest, AConflictOnTheFirstUpdateLeavesTheRunReadyForAGoodSpec) {
    ModelShotSpec bad = quickSpec();
    bad.in_hand = ModelInHand::k_arm;
    ModelRun run;
    EXPECT_EQ(run.update(bad, 0), modelShotSpecError(bad));
    ASSERT_EQ(run.update(quickSpec(), 0), "");
    EXPECT_EQ(run.world().agents.size(), 1U);
}

TEST(ModelRunTest, CoincidingCameraPointsAreReportedAndTheWorldMovesOn) {
    ModelRun run;
    ASSERT_EQ(run.update(quickSpec(), 0), "");
    std::uint64_t const first = idOf(run);
    ModelShotSpec blind = quickSpec();
    blind.camera_at = blind.look_at;
    EXPECT_EQ(run.update(blind, k_physics_tick_ns), "camera_at and look_at coincide");
    EXPECT_EQ(tickOf(run), k_physics_tick_ns);
    EXPECT_EQ(idOf(run), first);

    // With another suit it is a new world, and the last accepted spec.
    blind.suit = suit::SuitType::k_light;
    EXPECT_EQ(run.update(blind, 0), "camera_at and look_at coincide");
    std::uint64_t const second = idOf(run);
    EXPECT_NE(second, first);
    ASSERT_EQ(run.update(quickSpec(suit::SuitType::k_light), k_physics_tick_ns), "");
    EXPECT_EQ(idOf(run), second);
    EXPECT_EQ(tickOf(run), k_physics_tick_ns);
}

// --- a minute on the stage ---

TEST(ModelRunTest, AMinuteLeavesTheFeetAndTheFlagWhereTheyWere) {
    for (suit::SuitType const suit : k_suits) {
        for (U8 const team : {U8{0}, U8{1}, U8{2}}) {
            for (int const flag : {0, 1, 2}) {
                ModelShotSpec spec = quickSpec(suit);
                spec.team = team;
                spec.flag_team = flag;
                std::string const what = std::string(suit::name(suit)) + " team " +
                                         std::to_string(team) + " flag " + std::to_string(flag);
                ModelRun run;
                ASSERT_EQ(run.update(spec, 0), "") << what;
                Vec3Point<ExactLength> const feet =
                    buildModelShotWorld(spec).agents.at(0).live.body.position;
                while (tickOf(run) < 60'000 * k_ms) {
                    ASSERT_EQ(run.update(spec, k_model_run_max_step_ns), "") << what;
                    ASSERT_EQ(run.world().agents.size(), 1U) << what;
                }
                expectFeetAt(feet, run, what);
                ASSERT_EQ(run.world().flags.size(), flag == 0 ? 0U : 1U) << what;
                if (flag == 0) continue;
                FlagState const& carried = run.world().flags[0];
                EXPECT_EQ(carried.spawn.team_id, flag) << what;
                EXPECT_EQ(carried.live.phase, FlagPhase::k_carried) << what;
                EXPECT_EQ(carried.live.holder, idOf(run)) << what;
                EXPECT_EQ(agentOf(run).live.arm.item, ArmItem::k_flag) << what;
            }
        }
    }
}

}  // namespace
}  // namespace unbound::app
