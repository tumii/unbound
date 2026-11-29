#include "tools/scene_replay/scene_replay_run.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/summary.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tools/scene_replay/scene_replay_args.hpp"
#include "tools/scene_viewer/scene_map.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/bot_name.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// sceneReplayRules, sceneAgentIdentity and runSceneReplay on t2_katabatic.
namespace unbound::tools {
namespace {

using Args = std::vector<std::string_view>;

// Light Alpha (team 1) at the origin fires the chaingun at medium Bravo (team 2) 6 m away while
// Bravo strafes; nobody reaches a flag.
Args probeArgs() {
    return {"--out",      "probe.ubreplay",
            "--map",      "t2_katabatic",
            "--spawn-xy", "0,0",
            "--suit",     "light",
            "--ego-team", "1",
            "--weapons",  "sword,pistol,chaingun_s",
            "--name",     "Alpha",
            "--agent",    "suit=medium,team=2,x=6000,y=0,name=Bravo",
            "--do",       "0:aim_at:1@0,0:switch:2@0,0:fire_hold:800@50,1:move:l:1500@0",
            "--until",    "1500"};
}

// tools/scene_replay/scenes/demo_a_crossfire.sh's own arguments.
Args demoArgs() {
    return {"--out",      "demo.ubreplay",
            "--mode",     "ctf",
            "--viewer",   "0",
            "--map",      "t2_katabatic",
            "--spawn-xy", "0,0",
            "--suit",     "light",
            "--ego-team", "1",
            "--weapons",  "sword,pistol,chaingun_s",
            "--name",     "Alpha",
            "--agent",    "suit=medium,team=2,x=6000,y=0,name=Bravo",
            "--do",       "0:aim_at:1@0,0:switch:2@0,0:fire_hold:6000@50,1:move:l:3000@0",
            "--until",    "7000"};
}

Args with(Args args, Args const& extra) {
    args.insert(args.end(), extra.begin(), extra.end());
    return args;
}

SceneReplayArgs parsed(Args const& args) {
    auto const result = parseSceneReplayArgs(args);
    if (auto const* error = std::get_if<std::string>(&result)) {
        ADD_FAILURE() << "parse error: " << *error;
        return {};
    }
    return std::get<SceneReplayArgs>(result);
}

std::filesystem::path freshDir(std::string const& name) {
    std::filesystem::path const dir = std::filesystem::path(::testing::TempDir()) / name;
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

std::vector<std::byte> readBytes(std::filesystem::path const& path) {
    std::ifstream in(path, std::ios::binary);
    std::string const text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::vector<std::byte> bytes(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) bytes[i] = static_cast<std::byte>(text[i]);
    return bytes;
}

// One run, with the documented map and config preconditions.
SceneReplayResult run(SceneReplayArgs const& args, std::string const& dir_name) {
    app::installLoadoutChoices();
    GameMap const map = resolveSceneMap(args.script.map_name);
    GameConfig const config = loadSceneConfig(args.script);
    return runSceneReplay(args, map, config, freshDir(dir_name));
}

std::vector<std::string> linesOf(std::string const& text) {
    std::vector<std::string> lines;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) lines.push_back(line);
    return lines;
}

bool startsWith(std::string const& s, std::string_view prefix) {
    return s.compare(0, prefix.size(), prefix) == 0;
}

// The agent, projectile and event lines of a trace, in order.
std::vector<std::string> kernelLines(std::string const& trace) {
    std::vector<std::string> out;
    for (std::string const& line : linesOf(trace)) {
        if (startsWith(line, "agent ") || startsWith(line, "projectile ") ||
            startsWith(line, "event ")) {
            out.push_back(line);
        }
    }
    return out;
}

constexpr std::array<ModeKind, 4> k_modes = {ModeKind::k_roam, ModeKind::k_ffa, ModeKind::k_tdm,
                                             ModeKind::k_ctf};

TEST(SceneReplayRules, NoWarmupNoCapOtherwiseThePreset) {
    for (ModeKind const mode : k_modes) {
        ModeRules const got = sceneReplayRules(mode);
        ModeRules const preset = rulesFor(mode);
        EXPECT_EQ(got.warmup_s, 0U) << modeName(mode);
        for (std::uint8_t const cap : got.suit_cap_thirds) EXPECT_EQ(cap, 3) << modeName(mode);
        EXPECT_EQ(got.kind, preset.kind) << modeName(mode);
        EXPECT_EQ(got.team_count, preset.team_count) << modeName(mode);
        EXPECT_EQ(got.scoring, preset.scoring) << modeName(mode);
        EXPECT_EQ(got.score_limit, preset.score_limit) << modeName(mode);
        // Every other field is the preset's.
        ModeRules expected = preset;
        expected.warmup_s = got.warmup_s;
        expected.suit_cap_thirds = got.suit_cap_thirds;
        EXPECT_EQ(got, expected) << modeName(mode);
    }
}

TEST(SceneAgentIdentity, SetFieldsAreTaken) {
    SceneAgentSpec spec;
    spec.suit = suit::SuitType::k_medium;
    spec.name = "Bravo";
    spec.body_color = SceneColor{10, 20, 30};
    spec.effect_color = SceneColor{40, 50, 60};
    AgentIdentity const id = sceneAgentIdentity(spec);
    EXPECT_EQ(id.name, "Bravo");
    EXPECT_EQ(id.body_color, (Color{10, 20, 30, 255}));
    EXPECT_EQ(id.effect_color, (Color{40, 50, 60, 255}));
    EXPECT_EQ(id.agent_id, 0U);
    EXPECT_EQ(id.uid, 0U);
}

TEST(SceneAgentIdentity, UnsetFieldsFallBack) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        SceneAgentSpec spec;
        spec.suit = suit;
        AgentIdentity const id = sceneAgentIdentity(spec);
        EXPECT_EQ(id.name, botDisplayName(suit));
        EXPECT_EQ(id.body_color, (Color{0xFF, 0xFF, 0xFF, 255}));
        EXPECT_EQ(id.effect_color, (Color{0x00, 0xFF, 0xFF, 255}));
        EXPECT_EQ(id.agent_id, 0U);
        EXPECT_EQ(id.uid, 0U);
    }
}

TEST(SceneAgentIdentity, EachFieldFallsBackOnItsOwn) {
    SceneAgentSpec named;
    named.name = "Alpha";
    AgentIdentity const a = sceneAgentIdentity(named);
    EXPECT_EQ(a.name, "Alpha");
    EXPECT_EQ(a.body_color, (Color{0xFF, 0xFF, 0xFF, 255}));
    EXPECT_EQ(a.effect_color, (Color{0x00, 0xFF, 0xFF, 255}));

    SceneAgentSpec body_only;
    body_only.suit = suit::SuitType::k_heavy;
    body_only.body_color = SceneColor{1, 2, 3};
    AgentIdentity const b = sceneAgentIdentity(body_only);
    EXPECT_EQ(b.name, botDisplayName(suit::SuitType::k_heavy));
    EXPECT_EQ(b.body_color, (Color{1, 2, 3, 255}));
    EXPECT_EQ(b.effect_color, (Color{0x00, 0xFF, 0xFF, 255}));

    SceneAgentSpec effect_only;
    effect_only.effect_color = SceneColor{4, 5, 6};
    AgentIdentity const c = sceneAgentIdentity(effect_only);
    EXPECT_EQ(c.body_color, (Color{0xFF, 0xFF, 0xFF, 255}));
    EXPECT_EQ(c.effect_color, (Color{4, 5, 6, 255}));
}

TEST(RunSceneReplay, HeaderNamesServerHighTheMapAndTheFixedStamp) {
    SceneReplayArgs const args = parsed(probeArgs());
    SceneReplayResult const result = run(args, "header");
    ASSERT_TRUE(std::filesystem::exists(result.file));
    replay::Summary const summary = replay::summarize(readBytes(result.file));
    EXPECT_EQ(summary.header.role, replay::Role::k_server);
    EXPECT_EQ(summary.header.fidelity, replay::Fidelity::k_high);
    EXPECT_EQ(summary.header.map_stem, args.script.map_name);
    EXPECT_EQ(summary.header.started_unix_s, k_scene_replay_unix_s);
    EXPECT_FALSE(summary.truncated);
}

TEST(RunSceneReplay, RecordsRunFromZeroToTheLastSceneTick) {
    SceneReplayArgs const args = parsed(probeArgs());
    SceneReplayResult const result = run(args, "times");
    replay::Summary const summary = replay::summarize(readBytes(result.file));
    EXPECT_QUANTITY_EQ(summary.first_time, fromNanos(0));
    EXPECT_QUANTITY_EQ(summary.last_time,
                       fromNanos(lastSceneTick(args.script) * k_physics_tick_ns));
}

TEST(RunSceneReplay, FirstRosterNamesEverySceneAgent) {
    SceneReplayArgs const args = parsed(probeArgs());
    SceneReplayResult const result = run(args, "roster");
    replay::ReplayReader reader(replay::decodeReplay(readBytes(result.file)));
    std::optional<std::vector<AgentIdentity>> roster;
    for (std::vector<std::byte> const& dg : reader.convergentAt(fromNanos(0))) {
        if (messageType(dg) == MessageType::k_roster) roster = decodeRoster(dg);
    }
    ASSERT_TRUE(roster.has_value());
    ASSERT_EQ(roster->size(), args.script.agents.size());
    for (std::size_t i = 0; i < roster->size(); ++i) {
        EXPECT_EQ((*roster)[i].agent_id, i);
        EXPECT_EQ((*roster)[i].name, sceneAgentIdentity(args.script.agents[i]).name);
    }
}

TEST(RunSceneReplay, ViewerRecordsExactlyWithViewer) {
    SceneReplayArgs const without = parsed(probeArgs());
    replay::Summary const plain = replay::summarize(readBytes(run(without, "no_viewer").file));
    EXPECT_EQ(plain.kinds[static_cast<std::size_t>(replay::RecordKind::k_viewer)].count, 0U);

    SceneReplayArgs const with_viewer = parsed(with(probeArgs(), {"--viewer", "1"}));
    SceneReplayResult const result = run(with_viewer, "viewer");
    std::vector<std::byte> const bytes = readBytes(result.file);
    replay::Summary const summary = replay::summarize(bytes);
    EXPECT_GT(summary.kinds[static_cast<std::size_t>(replay::RecordKind::k_viewer)].count, 0U);
    replay::ReplayReader reader(replay::decodeReplay(bytes));
    EXPECT_EQ(reader.viewerAt(reader.start()), std::optional<std::uint64_t>(1));
    EXPECT_EQ(reader.viewerAt(reader.end()), std::optional<std::uint64_t>(1));
}

TEST(RunSceneReplay, NoChatLineOrMatchEventInTheFile) {
    for (ModeKind const mode : {ModeKind::k_tdm, ModeKind::k_ctf}) {
        SceneReplayArgs const args = parsed(with(probeArgs(), {"--mode", modeName(mode)}));
        replay::Summary const summary =
            replay::summarize(readBytes(run(args, "quiet_" + std::string(modeName(mode))).file));
        EXPECT_EQ(summary.messages.count(static_cast<std::uint8_t>(MessageType::k_chat_line)), 0U)
            << modeName(mode);
        EXPECT_EQ(summary.messages.count(static_cast<std::uint8_t>(MessageType::k_match_event)), 0U)
            << modeName(mode);
    }
}

TEST(RunSceneReplay, TwoRunsAreByteIdentical) {
    SceneReplayArgs const args = parsed(probeArgs());
    SceneReplayResult const a = run(args, "twin_a");
    SceneReplayResult const b = run(args, "twin_b");
    EXPECT_EQ(a.trace, b.trace);
    EXPECT_EQ(readBytes(a.file), readBytes(b.file));
}

TEST(RunSceneReplay, KernelTraceLinesEqualStepScene) {
    SceneReplayArgs const args = parsed(probeArgs());
    SceneReplayResult const result = run(args, "kernel");

    GameMap const map = resolveSceneMap(args.script.map_name);
    GameConfig const config = loadSceneConfig(args.script);
    SceneSetup setup = buildSceneSetup(args.script, map, config);
    std::string bare;
    WorldState world = setup.world;
    for (std::int64_t tick = 0; tick <= lastSceneTick(args.script); ++tick) {
        SceneTick stepped = stepScene(args.script, world, setup.map, tick);
        appendTrace(&bare, stepped.world, stepped.events);
        world = std::move(stepped.world);
    }
    std::vector<std::string> const want = kernelLines(bare);
    ASSERT_FALSE(want.empty());
    EXPECT_EQ(kernelLines(result.trace), want);
}

TEST(RunSceneReplay, CtfTraceHasFlagLines) {
    SceneReplayArgs const args = parsed(probeArgs());
    SceneReplayResult const result = run(args, "flags");
    bool any_flag = false;
    for (std::string const& line : linesOf(result.trace)) any_flag |= startsWith(line, "flag ");
    EXPECT_TRUE(any_flag);
}

TEST(RunSceneReplay, EveryModeCompletesAndGoesLive) {
    for (ModeKind const mode : k_modes) {
        // Teamless modes take no team above 0.
        bool const teams = rulesFor(mode).team_count > 0;
        Args args = {
            "--out",      "mode.ubreplay",
            "--map",      "t2_katabatic",
            "--mode",     modeName(mode),
            "--ego-team", teams ? "1" : "0",
            "--agent",    teams ? "suit=medium,team=2,x=6000,y=0" : "suit=medium,team=0,x=6000,y=0",
            "--until",    "300"};
        SceneReplayArgs const parsed_args = parsed(args);
        SceneReplayResult result;
        ASSERT_NO_THROW(result = run(parsed_args, "mode_" + std::string(modeName(mode))))
            << modeName(mode);
        EXPECT_TRUE(std::filesystem::exists(result.file)) << modeName(mode);
        EXPECT_FALSE(result.trace.empty()) << modeName(mode);
        replay::Summary const summary = replay::summarize(readBytes(result.file));
        EXPECT_QUANTITY_EQ(summary.last_time,
                           fromNanos(lastSceneTick(parsed_args.script) * k_physics_tick_ns));
    }
}

TEST(RunSceneReplay, DemoSceneHasADeathAndTheVictimStaysDead) {
    SceneReplayArgs const args = parsed(demoArgs());
    SceneReplayResult const result = run(args, "demo");
    std::vector<std::string> const lines = linesOf(result.trace);
    std::size_t death = lines.size();
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (startsWith(lines[i], "event death ")) {
            death = i;
            break;
        }
    }
    ASSERT_LT(death, lines.size()) << "no death in the demo scene";
    // Bravo (agent 1) is the one the demo kills; no agent line for it after the death.
    for (std::size_t i = death; i < lines.size(); ++i) {
        EXPECT_FALSE(startsWith(lines[i], "agent 1 ")) << "line " << i << ": " << lines[i];
    }
}

}  // namespace
}  // namespace unbound::tools
