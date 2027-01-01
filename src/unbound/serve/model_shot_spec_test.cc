/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/serve/model_shot_spec.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "unbound/common/gender.hpp"

// serve/model_shot_spec.hpp: the model shot's text form (the panel's body) and argv form (the
// child's flags), both checked against the header's key table and its verbatim error strings.
namespace unbound {
namespace {

using SpecAndOut = std::pair<ModelShotSpec, std::string>;

ModelShotSpec parsedOk(std::string const& text) {
    auto const result = parseModelShotText(text);
    EXPECT_TRUE(std::holds_alternative<ModelShotSpec>(result))
        << text << " -> " << std::get<std::string>(result);
    return std::holds_alternative<ModelShotSpec>(result) ? std::get<ModelShotSpec>(result)
                                                         : ModelShotSpec{};
}

std::string parseError(std::string const& text) {
    auto const result = parseModelShotText(text);
    EXPECT_TRUE(std::holds_alternative<std::string>(result)) << text << " parsed";
    return std::holds_alternative<std::string>(result) ? std::get<std::string>(result)
                                                       : std::string{};
}

ModelShotSpec everyFieldChanged() {
    ModelShotSpec spec;
    spec.suit = suit::SuitType::k_heavy;
    spec.suit_model = "capsule";
    spec.mesh_armor = false;
    spec.gender = Gender::k_female;
    spec.loadout_tokens[4] = "chaingun_l";
    spec.in_hand = ModelInHand::k_weapon_4;
    spec.team = 1;
    spec.flag_team = 2;
    spec.body_color = {0x12, 0xAB, 0x0F};
    spec.effect_color = {0xFE, 0x01, 0x80};
    spec.look_yaw_deg = -123.456789012345;
    spec.look_pitch_deg = 0.1;
    spec.camera_at = {-1.5, 2.25e3, 1.0 / 3.0};
    spec.look_at = {100.0, -0.125, 7.0e-3};
    spec.settle_ms = 4990;
    return spec;
}

TEST(ParseModelShotTextTest, EmptyBodyIsTheDefaultSpec) {
    EXPECT_EQ(parsedOk(""), ModelShotSpec{});
    EXPECT_EQ(parsedOk("\n\n   \n"), ModelShotSpec{});
}

TEST(ParseModelShotTextTest, DefaultsMatchTheKeyTable) {
    ModelShotSpec const spec;
    EXPECT_EQ(spec.suit, suit::SuitType::k_medium);
    EXPECT_EQ(spec.suit_model, "mesh");
    EXPECT_TRUE(spec.mesh_armor);
    EXPECT_EQ(spec.gender, Gender::k_male);
    for (std::string const& token : spec.loadout_tokens) EXPECT_EQ(token, "default");
    EXPECT_EQ(spec.in_hand, ModelInHand::k_default);
    EXPECT_EQ(spec.team, 0);
    EXPECT_EQ(spec.flag_team, 0);
    EXPECT_EQ(spec.body_color, (std::array<int, 3>{255, 255, 255}));
    EXPECT_EQ(spec.effect_color, (std::array<int, 3>{0, 255, 255}));
    EXPECT_EQ(spec.look_yaw_deg, 0.0);
    EXPECT_EQ(spec.look_pitch_deg, 0.0);
    EXPECT_EQ(spec.camera_at, (std::array<double, 3>{0.0, 3500.0, 1600.0}));
    EXPECT_EQ(spec.look_at, (std::array<double, 3>{0.0, 0.0, 1500.0}));
    EXPECT_EQ(spec.settle_ms, 1000);
}

TEST(ParseModelShotTextTest, EveryKeySetsItsField) {
    ModelShotSpec const spec = parsedOk(
        "suit = heavy\n"
        "suit_model = body\n"
        "mesh_armor = false\n"
        "gender = female\n"
        "melee = shock_baton\n"
        "weapon_1 = none\n"
        "weapon_2 = a\n"
        "weapon_3 = b_2\n"
        "weapon_4 = chaingun_l\n"
        "arm_item = weapon\n"
        "grenade_chassis = bouncy\n"
        "grenade_payload = explosive\n"
        "arm_weapon = railgun\n"
        "in_hand = arm\n"
        "team = deep\n"
        "flag = core\n"
        "body_color = #a0B1c2\n"
        "effect_color = 0a0b0C\n"
        "look_yaw = -720.5\n"
        "look_pitch = 12.5\n"
        "camera_at = 1,2,3\n"
        "look_at = -4.5,5e2,6\n"
        "settle_ms = 20\n");
    EXPECT_EQ(spec.suit, suit::SuitType::k_heavy);
    EXPECT_EQ(spec.suit_model, "body");
    EXPECT_FALSE(spec.mesh_armor);
    EXPECT_EQ(spec.gender, Gender::k_female);
    EXPECT_EQ(spec.loadout_tokens,
              (std::array<std::string, 9>{"shock_baton", "none", "a", "b_2", "chaingun_l", "weapon",
                                          "bouncy", "explosive", "railgun"}));
    EXPECT_EQ(spec.in_hand, ModelInHand::k_arm);
    EXPECT_EQ(spec.team, 2);
    EXPECT_EQ(spec.flag_team, 1);
    EXPECT_EQ(spec.body_color, (std::array<int, 3>{0xA0, 0xB1, 0xC2}));
    EXPECT_EQ(spec.effect_color, (std::array<int, 3>{0x0A, 0x0B, 0x0C}));
    EXPECT_EQ(spec.look_yaw_deg, -720.5);
    EXPECT_EQ(spec.look_pitch_deg, 12.5);
    EXPECT_EQ(spec.camera_at, (std::array<double, 3>{1.0, 2.0, 3.0}));
    EXPECT_EQ(spec.look_at, (std::array<double, 3>{-4.5, 500.0, 6.0}));
    EXPECT_EQ(spec.settle_ms, 20);
}

TEST(ParseModelShotTextTest, EachEnumWordIsAccepted) {
    EXPECT_EQ(parsedOk("suit = light").suit, suit::SuitType::k_light);
    EXPECT_EQ(parsedOk("suit = medium").suit, suit::SuitType::k_medium);
    EXPECT_EQ(parsedOk("suit = heavy").suit, suit::SuitType::k_heavy);
    EXPECT_EQ(parsedOk("suit_model = capsule").suit_model, "capsule");
    EXPECT_EQ(parsedOk("suit_model = body").suit_model, "body");
    EXPECT_EQ(parsedOk("suit_model = mesh").suit_model, "mesh");
    EXPECT_TRUE(parsedOk("mesh_armor = true").mesh_armor);
    EXPECT_FALSE(parsedOk("mesh_armor = false").mesh_armor);
}

TEST(ParseModelShotTextTest, PitchAcceptsPlusMinus89AndRejects90) {
    EXPECT_EQ(parsedOk("look_pitch = 89").look_pitch_deg, 89.0);
    EXPECT_EQ(parsedOk("look_pitch = -89").look_pitch_deg, -89.0);
    EXPECT_EQ(parseError("look_pitch = 90"), "line 1: invalid look_pitch '90'");
    EXPECT_EQ(parseError("look_pitch = -90"), "line 1: invalid look_pitch '-90'");
}

TEST(ParseModelShotTextTest, SettleMsBoundsAndStep) {
    EXPECT_EQ(parsedOk("settle_ms = 0").settle_ms, 0);
    EXPECT_EQ(parsedOk("settle_ms = 5000").settle_ms, 5000);
    EXPECT_EQ(parseError("settle_ms = 5001"), "line 1: invalid settle_ms '5001'");
    EXPECT_EQ(parseError("settle_ms = 15"), "line 1: invalid settle_ms '15'");
    EXPECT_EQ(parseError("settle_ms = -10"), "line 1: invalid settle_ms '-10'");
    EXPECT_EQ(parseError("settle_ms = 5010"), "line 1: invalid settle_ms '5010'");
}

TEST(ParseModelShotTextTest, LoadoutKeyIsUnknown) {
    EXPECT_EQ(parseError("loadout = 0"), "line 1: unknown key 'loadout'");
}

TEST(ParseModelShotTextTest, FlagTeamWords) {
    EXPECT_EQ(parsedOk("flag = none").flag_team, 0);
    EXPECT_EQ(parsedOk("flag = core").flag_team, 1);
    EXPECT_EQ(parsedOk("flag = deep").flag_team, 2);
    EXPECT_EQ(parseError("flag = 1"), "line 1: invalid flag '1'");
    EXPECT_EQ(parseError("flag = CORE"), "line 1: invalid flag 'CORE'");
}

TEST(ParseModelShotTextTest, TeamWords) {
    EXPECT_EQ(parsedOk("team = merc").team, 0);
    EXPECT_EQ(parsedOk("team = core").team, 1);
    EXPECT_EQ(parsedOk("team = deep").team, 2);
    EXPECT_EQ(parseError("team = 2"), "line 1: invalid team '2'");
    EXPECT_EQ(parseError("team = Deep"), "line 1: invalid team 'Deep'");
}

TEST(ParseModelShotTextTest, OnlyTheLowercaseTeamWordsAreValid) {
    EXPECT_EQ(parseError("team = none"), "line 1: invalid team 'none'");
    EXPECT_EQ(parseError("team = MERC"), "line 1: invalid team 'MERC'");
    EXPECT_EQ(parseError("team = 0"), "line 1: invalid team '0'");
    EXPECT_EQ(parseError("team = "), "line 1: invalid team ''");
}

TEST(ParseModelShotTextTest, MercIsNotAFlagWord) {
    EXPECT_EQ(parseError("flag = merc"), "line 1: invalid flag 'merc'");
}

TEST(ParseModelShotTextTest, GenderWords) {
    EXPECT_EQ(parsedOk("gender = male").gender, Gender::k_male);
    EXPECT_EQ(parsedOk("gender = female").gender, Gender::k_female);
    EXPECT_EQ(parsedOk("suit = light").gender, Gender::k_male) << "a missing key";
    EXPECT_EQ(parseError("gender = Male"), "line 1: invalid gender 'Male'");
    EXPECT_EQ(parseError("gender ="), "line 1: invalid gender ''");
    EXPECT_EQ(parseError("gender = other"), "line 1: invalid gender 'other'");
    EXPECT_EQ(parseError("gender = male\ngender = female"), "duplicate key 'gender'");
}

TEST(ParseModelShotTextTest, InHandWords) {
    EXPECT_EQ(parsedOk("in_hand = default").in_hand, ModelInHand::k_default);
    EXPECT_EQ(parsedOk("in_hand = melee").in_hand, ModelInHand::k_melee);
    EXPECT_EQ(parsedOk("in_hand = weapon_1").in_hand, ModelInHand::k_weapon_1);
    EXPECT_EQ(parsedOk("in_hand = weapon_2").in_hand, ModelInHand::k_weapon_2);
    EXPECT_EQ(parsedOk("in_hand = weapon_3").in_hand, ModelInHand::k_weapon_3);
    EXPECT_EQ(parsedOk("in_hand = weapon_4").in_hand, ModelInHand::k_weapon_4);
    EXPECT_EQ(parsedOk("in_hand = arm").in_hand, ModelInHand::k_arm);
    EXPECT_EQ(parseError("in_hand = weapon_5"), "line 1: invalid in_hand 'weapon_5'");
    EXPECT_EQ(parseError("in_hand = weapon_0"), "line 1: invalid in_hand 'weapon_0'");
    EXPECT_EQ(parseError("in_hand = Arm"), "line 1: invalid in_hand 'Arm'");
}

// Every loadout key takes any [a-z0-9_]+ token (its meaning is checked later) and "default".
TEST(ParseModelShotTextTest, EveryLoadoutKeyChecksOnlyTheTokenSyntax) {
    for (std::size_t i = 0; i < k_model_loadout_keys.size(); ++i) {
        std::string const key{k_model_loadout_keys[i]};
        EXPECT_EQ(parsedOk(key + " = default").loadout_tokens[i], "default") << key;
        EXPECT_EQ(parsedOk(key + " = no_such_thing_9").loadout_tokens[i], "no_such_thing_9") << key;
        EXPECT_EQ(parsedOk(key + " = 0").loadout_tokens[i], "0") << key;
        EXPECT_EQ(parseError(key + " = Pistol"), "line 1: invalid " + key + " 'Pistol'");
        EXPECT_EQ(parseError(key + " = a-b"), "line 1: invalid " + key + " 'a-b'");
        EXPECT_EQ(parseError(key + " = a b"), "line 1: invalid " + key + " 'a b'");
        EXPECT_EQ(parseError(key + " ="), "line 1: invalid " + key + " ''");
    }
}

TEST(ParseModelShotTextTest, OneLoadoutKeyLeavesTheOthersDefault) {
    ModelShotSpec const spec = parsedOk("weapon_4 = chaingun_l");
    for (std::size_t i = 0; i < k_model_loadout_keys.size(); ++i) {
        EXPECT_EQ(spec.loadout_tokens[i],
                  k_model_loadout_keys[i] == "weapon_4" ? "chaingun_l" : "default");
    }
}

TEST(ParseModelShotArgsTest, TheNewKeysParseFromFlags) {
    auto const parsed = parseModelShotArgs({"--in_hand", "arm", "--team", "deep", "--flag", "core",
                                            "--arm_weapon", "railgun", "--out", "x.png"});
    ASSERT_TRUE((std::holds_alternative<SpecAndOut>(parsed))) << std::get<std::string>(parsed);
    ModelShotSpec const& spec = std::get<SpecAndOut>(parsed).first;
    EXPECT_EQ(spec.in_hand, ModelInHand::k_arm);
    EXPECT_EQ(spec.team, 2);
    EXPECT_EQ(spec.flag_team, 1);
    EXPECT_EQ(spec.loadout_tokens[8], "railgun");
    auto const bad = parseModelShotArgs({"--team", "3", "--out", "x.png"});
    ASSERT_TRUE(std::holds_alternative<std::string>(bad));
    EXPECT_EQ(std::get<std::string>(bad), "invalid team '3'");
    auto const old = parseModelShotArgs({"--loadout", "3", "--out", "x.png"});
    ASSERT_TRUE(std::holds_alternative<std::string>(old));
    EXPECT_EQ(std::get<std::string>(old), "unknown flag '--loadout'");
}

// Every in_hand and team value survives modelShotArgs -> parseModelShotArgs.
TEST(ModelShotArgsTest, EveryInHandAndTeamRoundTrips) {
    for (ModelInHand const h :
         {ModelInHand::k_default, ModelInHand::k_melee, ModelInHand::k_weapon_1,
          ModelInHand::k_weapon_2, ModelInHand::k_weapon_3, ModelInHand::k_weapon_4,
          ModelInHand::k_arm}) {
        for (U8 const team : {U8{0}, U8{1}, U8{2}}) {
            ModelShotSpec spec;
            spec.in_hand = h;
            spec.team = team;
            spec.flag_team = 2 - team;
            std::vector<std::string> args = modelShotArgs(spec);
            args.push_back("--out");
            args.push_back("o.png");
            auto const parsed = parseModelShotArgs(args);
            ASSERT_TRUE((std::holds_alternative<SpecAndOut>(parsed)))
                << std::get<std::string>(parsed);
            EXPECT_EQ(std::get<SpecAndOut>(parsed).first, spec);
        }
    }
}

TEST(ParseModelShotTextTest, BadValuesNameTheKeyAndTheTrimmedValue) {
    EXPECT_EQ(parseError("suit = Heavy"), "line 1: invalid suit 'Heavy'");
    EXPECT_EQ(parseError("suit_model = wire"), "line 1: invalid suit_model 'wire'");
    EXPECT_EQ(parseError("mesh_armor = yes"), "line 1: invalid mesh_armor 'yes'");
    EXPECT_EQ(parseError("mesh_armor = on"), "line 1: invalid mesh_armor 'on'");
    EXPECT_EQ(parseError("weapon_1 = Railgun"), "line 1: invalid weapon_1 'Railgun'");
    EXPECT_EQ(parseError("melee = a-b"), "line 1: invalid melee 'a-b'");
    EXPECT_EQ(parseError("body_color = FFF"), "line 1: invalid body_color 'FFF'");
    EXPECT_EQ(parseError("body_color = GGGGGG"), "line 1: invalid body_color 'GGGGGG'");
    EXPECT_EQ(parseError("effect_color = ##00FFFF"), "line 1: invalid effect_color '##00FFFF'");
    EXPECT_EQ(parseError("look_yaw = 1x"), "line 1: invalid look_yaw '1x'");
    EXPECT_EQ(parseError("look_yaw = +5"), "line 1: invalid look_yaw '+5'");
    EXPECT_EQ(parseError("look_yaw = inf"), "line 1: invalid look_yaw 'inf'");
    EXPECT_EQ(parseError("look_yaw = nan"), "line 1: invalid look_yaw 'nan'");
    EXPECT_EQ(parseError("camera_at = 1,2"), "line 1: invalid camera_at '1,2'");
    EXPECT_EQ(parseError("look_at = 1,2,3,4"), "line 1: invalid look_at '1,2,3,4'");
    EXPECT_EQ(parseError("suit =   "), "line 1: invalid suit ''");
}

TEST(ParseModelShotTextTest, MalformedLinesAndUnknownKeys) {
    EXPECT_EQ(parseError("suit heavy"), "line 1: expected key = value");
    EXPECT_EQ(parseError(" = heavy"), "line 1: expected key = value");
    EXPECT_EQ(parseError("colour = red"), "line 1: unknown key 'colour'");
}

TEST(ParseModelShotTextTest, LineNumbersCountCommentsAndBlankLines) {
    EXPECT_EQ(parseError("# a comment\n\nsuit = medium\nflag = 11\n"), "line 4: invalid flag '11'");
}

TEST(ParseModelShotTextTest, TheFirstBadLineDecides) {
    EXPECT_EQ(parseError("bogus\nflag = 11\n"), "line 1: expected key = value");
    EXPECT_EQ(parseError("flag = 11\nbogus\n"), "line 1: invalid flag '11'");
}

TEST(ParseModelShotTextTest, CommentsWhitespaceCrLfAndKeyOrder) {
    ModelShotSpec const spec = parsedOk(
        "   # leading comment\r\n"
        "\t settle_ms\t=\t 30 \r\n"
        "\r\n"
        "suit=light\n"
        "  #suit = heavy\n");
    EXPECT_EQ(spec.suit, suit::SuitType::k_light);
    EXPECT_EQ(spec.settle_ms, 30);
    EXPECT_EQ(parsedOk("suit = light\nsettle_ms = 30"), parsedOk("settle_ms = 30\nsuit = light"));
}

TEST(ParseModelShotTextTest, ADuplicateKeyIsRejected) {
    EXPECT_EQ(parseError("suit = light\nsuit = light\n"), "duplicate key 'suit'");
}

TEST(ParseModelShotTextTest, CoincidingPointsAreRejectedBelowOneMillimetre) {
    EXPECT_EQ(parseError("camera_at = 0,0,1000\nlook_at = 0,0,1000"),
              "camera_at and look_at coincide");
    EXPECT_EQ(parseError("camera_at = 0.5,0,1000\nlook_at = 0,0,1000"),
              "camera_at and look_at coincide");
    EXPECT_EQ(parsedOk("camera_at = 1,0,1000\nlook_at = 0,0,1000").camera_at,
              (std::array<double, 3>{1.0, 0.0, 1000.0}));
    (void)parsedOk("camera_at = 0.8,0.8,1000\nlook_at = 0,0,1000");
}

TEST(ParseModelShotTextTest, LineErrorsComeBeforeTheCoincideCheck) {
    EXPECT_EQ(parseError("camera_at = 0,0,1000\nlook_at = 0,0,1000\nbogus = 1"),
              "line 3: unknown key 'bogus'");
}

// --- argv form ---

std::vector<std::string> withOut(std::vector<std::string> args, std::string const& out) {
    args.push_back("--out");
    args.push_back(out);
    return args;
}

TEST(ModelShotArgsTest, ADefaultSpecRoundTrips) {
    ModelShotSpec const spec;
    std::vector<std::string> const args = modelShotArgs(spec);
    EXPECT_EQ(args.size(), 46U);
    auto const parsed = parseModelShotArgs(withOut(args, "/tmp/x.png"));
    ASSERT_TRUE((std::holds_alternative<SpecAndOut>(parsed))) << std::get<std::string>(parsed);
    auto const& [back, out] = std::get<SpecAndOut>(parsed);
    EXPECT_EQ(back, spec);
    EXPECT_EQ(out, "/tmp/x.png");
}

TEST(ModelShotArgsTest, ASpecWithEveryFieldChangedRoundTrips) {
    ModelShotSpec const spec = everyFieldChanged();
    ASSERT_NE(spec, ModelShotSpec{});
    auto const parsed = parseModelShotArgs(withOut(modelShotArgs(spec), "out.png"));
    ASSERT_TRUE((std::holds_alternative<SpecAndOut>(parsed))) << std::get<std::string>(parsed);
    EXPECT_EQ(std::get<SpecAndOut>(parsed).first, spec);
}

TEST(ModelShotArgsTest, FlagsComeInTableOrderAndNeverIncludeOut) {
    std::vector<std::string> const args = modelShotArgs(everyFieldChanged());
    ASSERT_EQ(args.size(), 46U);
    std::vector<std::string> const keys = {
        "suit",       "suit_model", "mesh_armor", "gender",   "melee",           "weapon_1",
        "weapon_2",   "weapon_3",   "weapon_4",   "arm_item", "grenade_chassis", "grenade_payload",
        "arm_weapon", "in_hand",    "team",       "flag",     "body_color",      "effect_color",
        "look_yaw",   "look_pitch", "camera_at",  "look_at",  "settle_ms"};
    for (std::size_t i = 0; i < keys.size(); ++i) EXPECT_EQ(args[2 * i], "--" + keys[i]);
    for (std::string const& a : args) EXPECT_NE(a, "--out");
}

TEST(ModelShotArgsTest, ValuesUseTheDocumentedSpelling) {
    std::vector<std::string> const args = modelShotArgs(everyFieldChanged());
    ASSERT_EQ(args.size(), 46U);
    EXPECT_EQ(args[1], "heavy");
    EXPECT_EQ(args[3], "capsule");
    EXPECT_EQ(args[5], "false");
    EXPECT_EQ(args[7], "female");
    EXPECT_EQ(args[17], "chaingun_l");
    EXPECT_EQ(args[27], "weapon_4");
    EXPECT_EQ(args[29], "core");
    EXPECT_EQ(args[31], "deep");
    EXPECT_EQ(args[33], "12AB0F");
    EXPECT_EQ(args[35], "FE0180");
    EXPECT_EQ(args[45], "4990");
}

TEST(ParseModelShotArgsTest, FlagsInAnyOrderAndMissingKeysKeepDefaults) {
    auto const parsed =
        parseModelShotArgs({"--out", "a.png", "--settle_ms", "0", "--suit", "light"});
    ASSERT_TRUE((std::holds_alternative<SpecAndOut>(parsed))) << std::get<std::string>(parsed);
    ModelShotSpec expected;
    expected.suit = suit::SuitType::k_light;
    expected.settle_ms = 0;
    EXPECT_EQ(std::get<SpecAndOut>(parsed).first, expected);
    EXPECT_EQ(std::get<SpecAndOut>(parsed).second, "a.png");
}

std::string argsError(std::vector<std::string> const& args) {
    auto const parsed = parseModelShotArgs(args);
    EXPECT_TRUE(std::holds_alternative<std::string>(parsed)) << "parsed";
    return std::holds_alternative<std::string>(parsed) ? std::get<std::string>(parsed)
                                                       : std::string{};
}

TEST(ParseModelShotArgsTest, ErrorsAreVerbatim) {
    EXPECT_EQ(argsError({"--colour", "red", "--out", "a.png"}), "unknown flag '--colour'");
    EXPECT_EQ(argsError({"suit", "heavy", "--out", "a.png"}), "unknown flag 'suit'");
    EXPECT_EQ(argsError({"--out", "a.png", "--suit"}), "missing value for '--suit'");
    EXPECT_EQ(argsError({"--suit", "huge", "--out", "a.png"}), "invalid suit 'huge'");
    EXPECT_EQ(argsError({"--out", ""}), "invalid out ''");
    EXPECT_EQ(argsError({"--suit", "light", "--suit", "light", "--out", "a.png"}),
              "duplicate flag '--suit'");
    EXPECT_EQ(argsError({"--out", "a.png", "--out", "b.png"}), "duplicate flag '--out'");
}

TEST(ParseModelShotArgsTest, OutIsRequired) {
    EXPECT_EQ(argsError({}), "--out is required");
    EXPECT_EQ(argsError(modelShotArgs(ModelShotSpec{})), "--out is required");
}

TEST(ParseModelShotArgsTest, TheTokenAfterAFlagIsAlwaysItsValue) {
    auto const parsed = parseModelShotArgs({"--out", "--suit"});
    ASSERT_TRUE((std::holds_alternative<SpecAndOut>(parsed))) << std::get<std::string>(parsed);
    EXPECT_EQ(std::get<SpecAndOut>(parsed).second, "--suit");
}

TEST(ParseModelShotArgsTest, OrderOfChecksTheFirstOffenderThenOutThenCoincide) {
    EXPECT_EQ(argsError({"--suit", "huge", "--bogus", "x"}), "invalid suit 'huge'");
    EXPECT_EQ(argsError({"--camera_at", "0,0,1000"}), "--out is required");
    EXPECT_EQ(argsError({"--camera_at", "0,0,1000", "--look_at", "0,0,1000", "--out", "a.png"}),
              "camera_at and look_at coincide");
}

std::string argValue(std::vector<std::string> const& args, std::string const& key) {
    for (std::size_t i = 0; i + 1 < args.size(); i += 2) {
        if (args[i] == "--" + key) return args[i + 1];
    }
    return "<missing>";
}

TEST(ModelShotArgsTest, TeamZeroPrintsMercAndFlagZeroPrintsNone) {
    ModelShotSpec spec;
    spec.team = 0;
    spec.flag_team = 0;
    std::vector<std::string> const args = modelShotArgs(spec);
    EXPECT_EQ(argValue(args, "team"), "merc");
    EXPECT_EQ(argValue(args, "flag"), "none");
}

TEST(ModelShotArgsTest, EveryTeamAndFlagCombinationRoundTrips) {
    for (U8 const team : {U8{0}, U8{1}, U8{2}}) {
        for (int const flag : {0, 1, 2}) {
            ModelShotSpec spec;
            spec.team = team;
            spec.flag_team = flag;
            auto const parsed = parseModelShotArgs(withOut(modelShotArgs(spec), "x"));
            ASSERT_TRUE((std::holds_alternative<SpecAndOut>(parsed)))
                << std::get<std::string>(parsed);
            EXPECT_EQ(std::get<SpecAndOut>(parsed).first, spec) << int{team} << " " << flag;
        }
    }
}

TEST(ParseModelShotArgsTest, GenderFollowsTheSameRules) {
    auto const parsed = parseModelShotArgs({"--gender", "female", "--out", "x.png"});
    ASSERT_TRUE((std::holds_alternative<SpecAndOut>(parsed))) << std::get<std::string>(parsed);
    EXPECT_EQ(std::get<SpecAndOut>(parsed).first.gender, Gender::k_female);
    EXPECT_EQ(argsError({"--gender", "Male", "--out", "x.png"}), "invalid gender 'Male'");
    EXPECT_EQ(argsError({"--gender", "", "--out", "x.png"}), "invalid gender ''");
    EXPECT_EQ(argsError({"--gender", "other", "--out", "x.png"}), "invalid gender 'other'");
    EXPECT_EQ(argsError({"--gender", "male", "--gender", "male", "--out", "x.png"}),
              "duplicate flag '--gender'");
}

TEST(ModelShotArgsTest, EveryGenderRoundTrips) {
    for (Gender const gender : {Gender::k_male, Gender::k_female}) {
        ModelShotSpec spec;
        spec.gender = gender;
        std::vector<std::string> const args = modelShotArgs(spec);
        EXPECT_EQ(argValue(args, "gender"), genderName(gender));
        auto const parsed = parseModelShotArgs(withOut(args, "x"));
        ASSERT_TRUE((std::holds_alternative<SpecAndOut>(parsed))) << std::get<std::string>(parsed);
        EXPECT_EQ(std::get<SpecAndOut>(parsed).first, spec);
    }
}

}  // namespace
}  // namespace unbound
