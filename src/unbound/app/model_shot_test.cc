#include "src/unbound/app/model_shot.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/render/look_at.hpp"
#include "src/unbound/serve/model_shot_spec.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/viewer_stage.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// app/model_shot.hpp's pure parts: the one-agent world the shot draws, the held look and the
// camera placed in the agent's body frame. The render itself needs a GPU and is not tested here.
namespace unbound::app {
namespace {

bool const k_g_choices_installed = [] {
    installLoadoutChoices();
    return true;
}();

/// \brief The spec's loadout token for `key` (one of `k_model_loadout_keys`).
std::string& loadoutToken(ModelShotSpec& spec, std::string_view key) {
    auto const index = std::ranges::find(k_model_loadout_keys, key) - k_model_loadout_keys.begin();
    return spec.loadout_tokens.at(static_cast<std::size_t>(index));
}

double degToRad(double deg) { return deg * std::numbers::pi / 180.0; }

Vec3d feetMm(PlayerState const& agent) {
    auto const& p = agent.live.body.position;
    return Vec3d{static_cast<double>(toMillimeters(p.x)), static_cast<double>(toMillimeters(p.y)),
                 static_cast<double>(toMillimeters(p.z))};
}

TEST(BuildModelShotWorldTest, OneAgentStandsAtTheOriginOnThePillarTopForEverySuit) {
    for (suit::SuitType const s :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        ModelShotSpec spec;
        spec.suit = s;
        WorldState const world = buildModelShotWorld(spec);
        ASSERT_EQ(world.agents.size(), 1U);
        PlayerState const& agent = world.agents[0];
        EXPECT_EQ(agent.spawn.agent_id, 1U);
        EXPECT_EQ(agent.spawn.team_id, 0U);
        EXPECT_EQ(agent.spawn.suit_type, s);
        EXPECT_QUANTITY_EQ(exactLengthFromMm(0), agent.live.body.position.x);
        EXPECT_QUANTITY_EQ(exactLengthFromMm(0), agent.live.body.position.y);
        EXPECT_QUANTITY_EQ(
            exactLengthFromMm(std::llround(
                spawnSurfaceHeight(viewerStageMap(), 0.0 * mm, 0.0 * mm).numerical_value_in(mm))),
            agent.live.body.position.z);
        EXPECT_QUANTITY_EQ(0 * ns, agent.live.vitals.spawn_hold_remaining_ns);
        EXPECT_TRUE(world.flags.empty());
        EXPECT_EQ(world.tick, tickFromNanos(0));
    }
}

TEST(BuildModelShotWorldTest, AllDefaultTokensAreTheSuitDefault) {
    ModelShotSpec spec;
    spec.suit = suit::SuitType::k_heavy;
    WorldState const world = buildModelShotWorld(spec);
    ASSERT_EQ(world.agents.size(), 1U);
    Loadout const expected = defaultLoadout(suit::SuitType::k_heavy);
    EXPECT_EQ(world.agents[0].spawn.suit_type, expected.suit);
    EXPECT_EQ(world.agents[0].spawn.loadout.weapons, expected.weapons);
    EXPECT_EQ(world.agents[0].spawn.arm_weapon, armWeapon(expected));
}

TEST(BuildModelShotWorldTest, TheViewIsTheSpecDegreesQuantised) {
    ModelShotSpec spec;
    spec.look_yaw_deg = 135.0;
    spec.look_pitch_deg = -60.0;
    WorldState const world = buildModelShotWorld(spec);
    ASSERT_EQ(world.agents.size(), 1U);
    AgentLook const& look = world.agents[0].live.look;
    EXPECT_EQ(look.view_yaw, yawToQuantum(degToRad(135.0)));
    EXPECT_EQ(look.view_pitch, pitchToQuantum(degToRad(-60.0)));
    ASSERT_TRUE(look.aim_target.has_value());
    Vec3Point<ExactLength> const aim =
        modelShotAimTarget(world.agents[0], look.view_yaw, look.view_pitch);
    EXPECT_QUANTITY_EQ(aim.x, look.aim_target->x);
    EXPECT_QUANTITY_EQ(aim.y, look.aim_target->y);
    EXPECT_QUANTITY_EQ(aim.z, look.aim_target->z);
}

TEST(BuildModelShotWorldTest, AFlagTeamGivesTheAgentThatTeamsCarriedFlag) {
    for (int const team : {1, 2}) {
        ModelShotSpec spec;
        spec.flag_team = team;
        WorldState const world = buildModelShotWorld(spec);
        ASSERT_EQ(world.agents.size(), 1U);
        PlayerState const& agent = world.agents[0];
        EXPECT_EQ(agent.live.arm.item, ArmItem::k_flag);
        EXPECT_EQ(agent.live.arm.items_ready, 1U);
        ASSERT_EQ(world.flags.size(), 1U);
        FlagState const& flag = world.flags[0];
        EXPECT_EQ(flag.spawn.team_id, team);
        EXPECT_EQ(flag.live.phase, FlagPhase::k_carried);
        EXPECT_EQ(flag.live.holder, agent.spawn.agent_id);
        EXPECT_QUANTITY_EQ(agent.live.body.position.x, flag.live.position.x);
        EXPECT_QUANTITY_EQ(agent.live.body.position.y, flag.live.position.y);
        EXPECT_QUANTITY_EQ(agent.live.body.position.z, flag.live.position.z);
        EXPECT_QUANTITY_EQ(agent.live.body.position.x, flag.spawn.stand.x);
        EXPECT_QUANTITY_EQ(agent.live.body.position.y, flag.spawn.stand.y);
        EXPECT_QUANTITY_EQ(agent.live.body.position.z, flag.spawn.stand.z);
    }
}

TEST(BuildModelShotWorldTest, FlagZeroCarriesNothingAndKeepsTheLoadoutsArmItem) {
    WorldState const with_flag = [] {
        ModelShotSpec spec;
        spec.flag_team = 1;
        return buildModelShotWorld(spec);
    }();
    WorldState const plain = buildModelShotWorld(ModelShotSpec{});
    ASSERT_EQ(plain.agents.size(), 1U);
    EXPECT_TRUE(plain.flags.empty());
    EXPECT_NE(plain.agents[0].live.arm.item, ArmItem::k_flag);
    ASSERT_EQ(with_flag.agents.size(), 1U);
    EXPECT_EQ(plain.agents[0].spawn.arm_weapon, with_flag.agents[0].spawn.arm_weapon);
}

TEST(BuildModelShotWorldTest, IsPure) {
    ModelShotSpec spec;
    spec.flag_team = 2;
    spec.look_yaw_deg = 33.0;
    WorldState const a = buildModelShotWorld(spec);
    WorldState const b = buildModelShotWorld(spec);
    ASSERT_EQ(a.agents.size(), b.agents.size());
    EXPECT_EQ(a.agents[0].live.look.view_yaw, b.agents[0].live.look.view_yaw);
    EXPECT_EQ(a.agents[0].live.arm.item, b.agents[0].live.arm.item);
    EXPECT_EQ(a.flags.size(), b.flags.size());
}

// The aim target lies far along the view: yaw 0 along +x, a quarter turn along +y, positive pitch
// up. Relations only: the eye's own offset from the feet is far smaller than the aim distance.
TEST(ModelShotAimTargetTest, LiesAlongTheView) {
    PlayerState const agent = buildModelShotWorld(ModelShotSpec{}).agents.at(0);
    ExactLength const far = exactLengthFromMm(
        static_cast<std::int64_t>(toMillimetersF64(k_view_aim_distance_mm) / 2.0));
    ExactLength const near = exactLengthFromMm(10'000);

    Vec3Point<ExactLength> const ahead = modelShotAimTarget(agent, 0, 0);
    EXPECT_GT(ahead.x, far);
    EXPECT_LT(ahead.y, near);
    EXPECT_GT(ahead.y, -near);

    Vec3Point<ExactLength> const left =
        modelShotAimTarget(agent, yawToQuantum(std::numbers::pi / 2.0), 0);
    EXPECT_GT(left.y, far);
    EXPECT_LT(left.x, near);
    EXPECT_GT(left.x, -near);

    Vec3Point<ExactLength> const up = modelShotAimTarget(agent, 0, pitchToQuantum(degToRad(80.0)));
    EXPECT_GT(up.z, far);
}

TEST(ModelShotHoldInputTest, HoldsTheAgentsLook) {
    ModelShotSpec spec;
    spec.look_yaw_deg = -45.0;
    spec.look_pitch_deg = 20.0;
    PlayerState const agent = buildModelShotWorld(spec).agents.at(0);
    PlayerInputState const input = modelShotHoldInput(agent);
    EXPECT_EQ(input.controls.view_yaw, agent.live.look.view_yaw);
    EXPECT_EQ(input.controls.view_pitch, agent.live.look.view_pitch);
    ASSERT_TRUE(input.controls.aim_target.has_value());
    Vec3Point<ExactLength> const aim =
        modelShotAimTarget(agent, agent.live.look.view_yaw, agent.live.look.view_pitch);
    EXPECT_QUANTITY_EQ(aim.x, input.controls.aim_target->x);
    EXPECT_QUANTITY_EQ(aim.y, input.controls.aim_target->y);
    EXPECT_QUANTITY_EQ(aim.z, input.controls.aim_target->z);
}

void expectPoseEq(CameraPose const& expected, CameraPose const& actual) {
    EXPECT_DOUBLE_EQ(expected.position_mm.x, actual.position_mm.x);
    EXPECT_DOUBLE_EQ(expected.position_mm.y, actual.position_mm.y);
    EXPECT_DOUBLE_EQ(expected.position_mm.z, actual.position_mm.z);
    EXPECT_DOUBLE_EQ(expected.yaw_rad, actual.yaw_rad);
    EXPECT_DOUBLE_EQ(expected.pitch_rad, actual.pitch_rad);
}

TEST(ModelShotCameraTest, EqualsLookAtOfTheBodyFramePoints) {
    ModelShotSpec spec;
    spec.look_yaw_deg = 70.0;
    spec.camera_at = {500.0, 2500.0, 1600.0};
    spec.look_at = {-100.0, 0.0, 900.0};
    PlayerState const agent = buildModelShotWorld(spec).agents.at(0);
    double const yaw = yawFromQuantum(agent.live.look.view_yaw);
    Vec3d const feet = feetMm(agent);
    std::optional<CameraPose> const expected = render::lookAtCameraPose(
        render::bodyFramePoint(feet, yaw,
                               {spec.camera_at[0], spec.camera_at[1], spec.camera_at[2]}),
        render::bodyFramePoint(feet, yaw, {spec.look_at[0], spec.look_at[1], spec.look_at[2]}));
    ASSERT_TRUE(expected.has_value());
    expectPoseEq(*expected, modelShotCamera(spec, agent));
}

// Two agents that differ only in view yaw: the poses are the same pose turned by that yaw about
// the feet (here the origin).
TEST(ModelShotCameraTest, TurningTheViewYawRotatesThePose) {
    ModelShotSpec spec;
    PlayerState const a = buildModelShotWorld(spec).agents.at(0);
    spec.look_yaw_deg = 90.0;
    PlayerState const b = buildModelShotWorld(spec).agents.at(0);
    double const turn = yawFromQuantum(b.live.look.view_yaw) - yawFromQuantum(a.live.look.view_yaw);
    ASSERT_GT(std::abs(turn), 1.0);

    CameraPose const pa = modelShotCamera(spec, a);
    CameraPose const pb = modelShotCamera(spec, b);
    double const c = std::cos(turn);
    double const s = std::sin(turn);
    EXPECT_NEAR(pb.position_mm.x, c * pa.position_mm.x - s * pa.position_mm.y, 1e-6);
    EXPECT_NEAR(pb.position_mm.y, s * pa.position_mm.x + c * pa.position_mm.y, 1e-6);
    EXPECT_NEAR(pb.position_mm.z, pa.position_mm.z, 1e-9);
    EXPECT_NEAR(std::remainder(pb.yaw_rad - pa.yaw_rad - turn, 2.0 * std::numbers::pi), 0.0, 1e-9);
    EXPECT_NEAR(pb.pitch_rad, pa.pitch_rad, 1e-12);
}

TEST(BuildModelShotWorldTest, TheHeadingIsFree) {
    WorldState const world = buildModelShotWorld(ModelShotSpec{});
    EXPECT_FALSE(world.rules.constraint.clamped());
}

TEST(ModelShotAimTargetTest, IsTheEffectiveAimTargetOfThatLook) {
    PlayerState agent = buildModelShotWorld(ModelShotSpec{}).agents.at(0);
    std::uint16_t const yaw = yawToQuantum(degToRad(200.0));
    std::int16_t const pitch = pitchToQuantum(degToRad(-30.0));
    Vec3Point<ExactLength> const got = modelShotAimTarget(agent, yaw, pitch);
    agent.live.look.view_yaw = yaw;
    agent.live.look.view_pitch = pitch;
    Vec3Point<ExactLength> const expected = effectiveAimTarget(agent, std::nullopt);
    EXPECT_QUANTITY_EQ(expected.x, got.x);
    EXPECT_QUANTITY_EQ(expected.y, got.y);
    EXPECT_QUANTITY_EQ(expected.z, got.z);
}

// ISSUE 26-10-21-15 model_shot_test aborts in the Claude sandbox: googletest captures stderr
// through /tmp
TEST(RunModelShotTest, ABadSpecExitsTwoWithTheParserMessage) {
    std::vector<std::string> const args = {"--suit", "huge", "--out", "unused.png"};
    auto const parsed = parseModelShotArgs(args);
    ASSERT_TRUE(std::holds_alternative<std::string>(parsed));
    ::testing::internal::CaptureStderr();
    int const code = runModelShot(args);
    std::string const err = ::testing::internal::GetCapturedStderr();
    EXPECT_EQ(code, 2);
    EXPECT_NE(err.find("model-shot: " + std::get<std::string>(parsed)), std::string::npos) << err;
}

TEST(RunModelShotTest, AMissingOutExitsTwo) {
    ::testing::internal::CaptureStderr();
    int const code = runModelShot({"--suit", "heavy"});
    std::string const err = ::testing::internal::GetCapturedStderr();
    EXPECT_EQ(code, 2);
    EXPECT_NE(err.find("model-shot: --out is required"), std::string::npos) << err;
}

// Points exactly 1 mm apart pass the parser; at some quantised yaw the mapped pair rounds to less
// than 1 mm, which the mode rejects before opening a window.
TEST(RunModelShotTest, CameraPointsThatCoincideOnceMappedExitTwo) {
    Vec3d const camera{1.0, 0.0, 1000.0};
    Vec3d const target{0.0, 0.0, 1000.0};
    std::optional<double> degenerate_deg;
    for (int q = 0; q < 65536 && !degenerate_deg; ++q) {
        double const deg = q * 360.0 / 65536.0;
        std::uint16_t const yaw_q = yawToQuantum(degToRad(deg));
        double const yaw = yawFromQuantum(yaw_q);
        Vec3d const d =
            render::bodyFramePoint({}, yaw, camera) - render::bodyFramePoint({}, yaw, target);
        if (std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z) < 1.0) degenerate_deg = deg;
    }
    if (!degenerate_deg) GTEST_SKIP() << "no quantised yaw rounds a 1 mm pair below 1 mm";
    char yaw_text[64];
    std::snprintf(yaw_text, sizeof(yaw_text), "%.17g", *degenerate_deg);
    ::testing::internal::CaptureStderr();
    int const code = runModelShot({"--look_yaw", yaw_text, "--camera_at", "1,0,1000", "--look_at",
                                   "0,0,1000", "--settle_ms", "0", "--out", "unused.png"});
    std::string const err = ::testing::internal::GetCapturedStderr();
    EXPECT_EQ(code, 2);
    EXPECT_NE(err.find("model-shot: camera_at and look_at coincide"), std::string::npos) << err;
}

// --- the loadout tokens, in_hand, team ---

std::size_t slotIndex(InventorySlot s) { return static_cast<std::size_t>(s); }

ModelShotSpec heavyWithChaingunLInWeapon4() {
    ModelShotSpec spec;
    spec.suit = suit::SuitType::k_heavy;
    spec.loadout_tokens[4] = "chaingun_l";
    return spec;
}

// A named token replaces that field of the suit default; the rest stay the suit default.
TEST(BuildModelShotWorldTest, ANamedTokenOverridesThatFieldOfTheSuitDefault) {
    ModelShotSpec const spec = heavyWithChaingunLInWeapon4();
    LoadoutTokens tokens = loadoutTokens(defaultLoadout(suit::SuitType::k_heavy));
    tokens.weapon_4 = "chaingun_l";
    Loadout const expected = loadoutFromTokens(tokens);
    ASSERT_EQ(expected.weapons[slotIndex(InventorySlot::k_weapon_4)],
              weapon::WeaponType::k_chaingun_l);
    WorldState const world = buildModelShotWorld(spec);
    ASSERT_EQ(world.agents.size(), 1U);
    EXPECT_EQ(world.agents[0].spawn.suit_type, suit::SuitType::k_heavy);
    EXPECT_EQ(world.agents[0].spawn.loadout.weapons, expected.weapons);
}

// "default" means the default of the spec's own suit, for every suit.
TEST(BuildModelShotWorldTest, DefaultTokensFollowTheSpecsSuit) {
    for (suit::SuitType const s :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        ModelShotSpec spec;
        spec.suit = s;
        WorldState const world = buildModelShotWorld(spec);
        ASSERT_EQ(world.agents.size(), 1U);
        EXPECT_EQ(world.agents[0].spawn.loadout.weapons, defaultLoadout(s).weapons)
            << suit::name(s);
    }
}

TEST(BuildModelShotWorldTest, AnUnknownTokenIsRepairedAsLoadoutFromTokensDoes) {
    ModelShotSpec spec;
    spec.suit = suit::SuitType::k_medium;
    loadoutToken(spec, "weapon_1") = "frobnicator";
    LoadoutTokens tokens = loadoutTokens(defaultLoadout(suit::SuitType::k_medium));
    tokens.weapon_1 = "frobnicator";
    WorldState const world = buildModelShotWorld(spec);
    ASSERT_EQ(world.agents.size(), 1U);
    EXPECT_EQ(world.agents[0].spawn.loadout.weapons, loadoutFromTokens(tokens).weapons);
    EXPECT_EQ(world.agents[0].spawn.loadout.weapons[slotIndex(InventorySlot::k_weapon_1)],
              weapon::WeaponType::k_none);
}

TEST(BuildModelShotWorldTest, InHandDefaultIsTheDefaultSpawnSlot) {
    for (suit::SuitType const s :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        ModelShotSpec spec;
        spec.suit = s;
        WorldState const world = buildModelShotWorld(spec);
        ASSERT_EQ(world.agents.size(), 1U);
        EXPECT_EQ(world.agents[0].live.slots.current,
                  defaultSpawnSlot(world.agents[0].spawn.loadout.weapons))
            << suit::name(s);
    }
}

TEST(BuildModelShotWorldTest, InHandNamesTheCurrentSlot) {
    struct Case {
        ModelInHand in_hand;
        InventorySlot slot;
    };
    for (Case const c : {Case{ModelInHand::k_melee, InventorySlot::k_melee},
                         Case{ModelInHand::k_weapon_1, InventorySlot::k_weapon_1},
                         Case{ModelInHand::k_weapon_2, InventorySlot::k_weapon_2},
                         Case{ModelInHand::k_weapon_3, InventorySlot::k_weapon_3},
                         Case{ModelInHand::k_weapon_4, InventorySlot::k_weapon_4}}) {
        ModelShotSpec spec;
        spec.suit = suit::SuitType::k_heavy;
        spec.in_hand = c.in_hand;
        ASSERT_EQ(modelShotSpecError(spec), "");
        WorldState const world = buildModelShotWorld(spec);
        ASSERT_EQ(world.agents.size(), 1U);
        EXPECT_EQ(world.agents[0].live.slots.current, static_cast<std::uint8_t>(c.slot));
    }
}

TEST(BuildModelShotWorldTest, InHandArmHoldsTheArmWeapon) {
    ModelShotSpec spec;
    spec.suit = suit::SuitType::k_light;
    loadoutToken(spec, "arm_item") = "weapon";
    loadoutToken(spec, "arm_weapon") = "railgun";
    spec.in_hand = ModelInHand::k_arm;
    ASSERT_EQ(modelShotSpecError(spec), "");
    WorldState const world = buildModelShotWorld(spec);
    ASSERT_EQ(world.agents.size(), 1U);
    PlayerState const& agent = world.agents[0];
    EXPECT_EQ(agent.live.slots.current, static_cast<std::uint8_t>(InventorySlot::k_arm));
    EXPECT_EQ(agent.live.arm.item, ArmItem::k_weapon);
    EXPECT_EQ(agent.spawn.loadout.weapons[slotIndex(InventorySlot::k_arm)],
              weapon::WeaponType::k_railgun);
}

TEST(BuildModelShotWorldTest, TeamIsTheSpecTeam) {
    for (U8 const team : {U8{0}, U8{1}, U8{2}}) {
        ModelShotSpec spec;
        spec.team = team;
        WorldState const world = buildModelShotWorld(spec);
        ASSERT_EQ(world.agents.size(), 1U);
        EXPECT_EQ(world.agents[0].spawn.team_id, team);
    }
}

// The flag's team is the spec's flag team, independent of the agent's own team.
TEST(BuildModelShotWorldTest, TheFlagsTeamIsIndependentOfTheAgentsTeam) {
    ModelShotSpec spec;
    spec.team = 2;
    spec.flag_team = 1;
    WorldState const world = buildModelShotWorld(spec);
    ASSERT_EQ(world.agents.size(), 1U);
    ASSERT_EQ(world.flags.size(), 1U);
    EXPECT_EQ(world.agents[0].spawn.team_id, 2);
    EXPECT_EQ(world.flags[0].spawn.team_id, 1);
}

// --- modelShotSpecError ---

TEST(ModelShotSpecErrorTest, TheDefaultSpecIsClean) { EXPECT_EQ(modelShotSpecError({}), ""); }

TEST(ModelShotSpecErrorTest, InHandArmWithoutAnArmWeapon) {
    ModelShotSpec spec;
    spec.in_hand = ModelInHand::k_arm;
    EXPECT_EQ(modelShotSpecError(spec), "in_hand arm needs an arm weapon and no flag");
}

TEST(ModelShotSpecErrorTest, InHandArmWithAFlag) {
    ModelShotSpec spec;
    spec.suit = suit::SuitType::k_light;
    spec.loadout_tokens[5] = "weapon";
    spec.loadout_tokens[8] = "railgun";
    spec.in_hand = ModelInHand::k_arm;
    spec.flag_team = 2;
    EXPECT_EQ(modelShotSpecError(spec), "in_hand arm needs an arm weapon and no flag");
}

TEST(ModelShotSpecErrorTest, InHandNamesAnEmptySlot) {
    ModelShotSpec spec;
    spec.suit = suit::SuitType::k_light;
    spec.in_hand = ModelInHand::k_weapon_3;
    ASSERT_EQ(defaultLoadout(suit::SuitType::k_light).weapons[slotIndex(InventorySlot::k_weapon_3)],
              weapon::WeaponType::k_none);
    EXPECT_EQ(modelShotSpecError(spec), "in_hand names an empty slot");
}

// A slot emptied by a "none" token counts as empty too.
TEST(ModelShotSpecErrorTest, InHandNamesASlotEmptiedByANoneToken) {
    ModelShotSpec spec;
    spec.suit = suit::SuitType::k_heavy;
    spec.loadout_tokens[1] = "none";
    spec.in_hand = ModelInHand::k_weapon_1;
    EXPECT_EQ(modelShotSpecError(spec), "in_hand names an empty slot");
}

TEST(ModelShotSpecErrorTest, InHandDefaultIsNeverAConflict) {
    ModelShotSpec spec;
    spec.suit = suit::SuitType::k_light;
    spec.flag_team = 1;
    EXPECT_EQ(modelShotSpecError(spec), "");
}

TEST(RunModelShotTest, ASpecConflictExitsTwoWithItsMessage) {
    ::testing::internal::CaptureStderr();
    int const code = runModelShot(
        {"--suit", "light", "--in_hand", "weapon_3", "--settle_ms", "0", "--out", "unused.png"});
    std::string const err = ::testing::internal::GetCapturedStderr();
    EXPECT_EQ(code, 2);
    EXPECT_NE(err.find("model-shot: in_hand names an empty slot"), std::string::npos) << err;
}

// --- Smoke: the plan's end-to-end scenario ---

// A heavy with a chaingun L in weapon_4 in hand, team deep, carrying the core flag, written as a
// PNG through the same argv the server hands the client. Skipped where no renderer can start.
TEST(ModelShotSmokeTest, AHeavyWithAChaingunLInHandWritesAPng) {
    char const* dir = std::getenv("TEST_TMPDIR");
    std::string const out = std::string(dir != nullptr ? dir : ".") + "/shot/model.png";
    std::remove(out.c_str());
    ModelShotSpec spec = heavyWithChaingunLInWeapon4();
    spec.in_hand = ModelInHand::k_weapon_4;
    spec.team = 2;
    spec.flag_team = 1;
    spec.settle_ms = 100;
    ASSERT_EQ(modelShotSpecError(spec), "");
    std::vector<std::string> args = modelShotArgs(spec);
    args.push_back("--out");
    args.push_back(out);
    int const code = runModelShot(args);
    if (code == 3) GTEST_SKIP() << "no renderer here";
    ASSERT_EQ(code, 0);
    std::FILE* f = std::fopen(out.c_str(), "rb");
    ASSERT_NE(f, nullptr) << out;
    unsigned char magic[8] = {};
    std::size_t const n = std::fread(magic, 1, sizeof(magic), f);
    std::fclose(f);
    ASSERT_EQ(n, sizeof(magic));
    EXPECT_EQ(magic[1], 'P');
    EXPECT_EQ(magic[2], 'N');
    EXPECT_EQ(magic[3], 'G');
}

}  // namespace
}  // namespace unbound::app
