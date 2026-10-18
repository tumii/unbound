#include "src/unbound/serve/model_shot_spec.hpp"

#include <gtest/gtest.h>

#include <string>
#include <utility>
#include <variant>
#include <vector>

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
    spec.loadout = 7;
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
    EXPECT_EQ(spec.loadout, 0);
    EXPECT_EQ(spec.flag_team, 0);
    EXPECT_EQ(spec.body_color, (std::array<int, 3>{255, 255, 255}));
    EXPECT_EQ(spec.effect_color, (std::array<int, 3>{0, 255, 255}));
    EXPECT_EQ(spec.look_yaw_deg, 0.0);
    EXPECT_EQ(spec.look_pitch_deg, 0.0);
    EXPECT_EQ(spec.camera_at, (std::array<double, 3>{0.0, 5000.0, 2200.0}));
    EXPECT_EQ(spec.look_at, (std::array<double, 3>{0.0, 0.0, 2100.0}));
    EXPECT_EQ(spec.settle_ms, 1000);
}

TEST(ParseModelShotTextTest, EveryKeySetsItsField) {
    ModelShotSpec const spec = parsedOk(
        "suit = heavy\n"
        "suit_model = body\n"
        "mesh_armor = off\n"
        "loadout = 3\n"
        "flag = 1\n"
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
    EXPECT_EQ(spec.loadout, 3);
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
    EXPECT_TRUE(parsedOk("mesh_armor = on").mesh_armor);
    EXPECT_FALSE(parsedOk("mesh_armor = off").mesh_armor);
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

TEST(ParseModelShotTextTest, LoadoutBounds) {
    EXPECT_EQ(parsedOk("loadout = 0").loadout, 0);
    EXPECT_EQ(parsedOk("loadout = 9").loadout, 9);
    EXPECT_EQ(parseError("loadout = 10"), "line 1: invalid loadout '10'");
    EXPECT_EQ(parseError("loadout = -1"), "line 1: invalid loadout '-1'");
}

TEST(ParseModelShotTextTest, FlagTeamBounds) {
    EXPECT_EQ(parsedOk("flag = 0").flag_team, 0);
    EXPECT_EQ(parsedOk("flag = 1").flag_team, 1);
    EXPECT_EQ(parsedOk("flag = 2").flag_team, 2);
    EXPECT_EQ(parseError("flag = 3"), "line 1: invalid flag '3'");
    EXPECT_EQ(parseError("flag = -1"), "line 1: invalid flag '-1'");
}

TEST(ParseModelShotTextTest, BadValuesNameTheKeyAndTheTrimmedValue) {
    EXPECT_EQ(parseError("suit = Heavy"), "line 1: invalid suit 'Heavy'");
    EXPECT_EQ(parseError("suit_model = wire"), "line 1: invalid suit_model 'wire'");
    EXPECT_EQ(parseError("mesh_armor = yes"), "line 1: invalid mesh_armor 'yes'");
    EXPECT_EQ(parseError("loadout = 1.0"), "line 1: invalid loadout '1.0'");
    EXPECT_EQ(parseError("loadout = +1"), "line 1: invalid loadout '+1'");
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
    EXPECT_EQ(parseError("# a comment\n\nsuit = medium\nloadout = 11\n"),
              "line 4: invalid loadout '11'");
}

TEST(ParseModelShotTextTest, TheFirstBadLineDecides) {
    EXPECT_EQ(parseError("bogus\nloadout = 11\n"), "line 1: expected key = value");
    EXPECT_EQ(parseError("loadout = 11\nbogus\n"), "line 1: invalid loadout '11'");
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
    // Euclidean: 0.8 mm on two axes is more than 1 mm apart.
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
    EXPECT_EQ(args.size(), 24U);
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
    ASSERT_EQ(args.size(), 24U);
    std::vector<std::string> const keys = {"suit",       "suit_model", "mesh_armor",   "loadout",
                                           "flag",       "body_color", "effect_color", "look_yaw",
                                           "look_pitch", "camera_at",  "look_at",      "settle_ms"};
    for (std::size_t i = 0; i < keys.size(); ++i) EXPECT_EQ(args[2 * i], "--" + keys[i]);
    for (std::string const& a : args) EXPECT_NE(a, "--out");
}

TEST(ModelShotArgsTest, ValuesUseTheDocumentedSpelling) {
    std::vector<std::string> const args = modelShotArgs(everyFieldChanged());
    ASSERT_EQ(args.size(), 24U);
    EXPECT_EQ(args[1], "heavy");
    EXPECT_EQ(args[3], "capsule");
    EXPECT_EQ(args[5], "off");
    EXPECT_EQ(args[7], "7");
    EXPECT_EQ(args[9], "2");
    EXPECT_EQ(args[11], "12AB0F");
    EXPECT_EQ(args[13], "FE0180");
    EXPECT_EQ(args[23], "4990");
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
    // "--suit" as the value of --out is a path, not a flag.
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

}  // namespace
}  // namespace unbound
