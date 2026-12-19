/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/scene_replay/scene_replay_run.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <numbers>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/summary.hpp"
#include "src/unbound/route/route.hpp"
#include "src/unbound/route/route_follow.hpp"
#include "src/unbound/rules/grab_timing.hpp"
#include "src/unbound/rules/role_points.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/rules/speed_class.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/score_rules.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "tools/scene_replay/scene_replay_args.hpp"
#include "tools/scene_viewer/scene_map.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/bot_name.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/rule_settings.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// sceneReplayRules, sceneAgentIdentity and runSceneReplay on t2_katabatic.
namespace unbound::tools {
namespace {

using Args = std::vector<std::string_view>;

// Light Alpha (team 1) at the origin fires the chaingun at medium Bravo (team 2) 6 m away while
// Bravo strafes; nobody reaches a flag.
Args probeArgs() {
    return {"--out",      "probe.replay.ubd",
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
    return {"--out",      "demo.replay.ubd",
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
    installLoadoutChoices();
    GameMap const map = resolveSceneMap(args.script.map_name);
    GameConfig const config = loadSceneConfig(args.script);
    return runSceneReplay(args, map, config, freshDir(dir_name), {});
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

// parseSceneReplayArgs checks scores, the clock and carries against rulesFor while the run hosts
// sceneReplayRules: the four fields those checks read must agree for every mode.
TEST(SceneReplayRules, TheFieldsTheArgumentChecksReadEqualThePresetsForEveryMode) {
    for (ModeKind const mode : k_all_mode_kinds) {
        ModeRules const run = sceneReplayRules(mode);
        ModeRules const preset = rulesFor(mode);
        EXPECT_EQ(run.team_count, preset.team_count) << modeName(mode);
        EXPECT_EQ(run.scoring, preset.scoring) << modeName(mode);
        EXPECT_EQ(run.score_limit, preset.score_limit) << modeName(mode);
        EXPECT_EQ(run.time_limit_s, preset.time_limit_s) << modeName(mode);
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
            "--out",      "mode.replay.ubd",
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

// -- Staging: scores, clock, armor, energy, carried flags; the digest ------------------------

// A short two-agent scene in `mode` with `extra` staging arguments; nobody reaches a flag.
Args stagedArgs(ModeKind mode, Args const& extra) {
    return with({"--out", "staged.replay.ubd", "--map", "t2_katabatic", "--mode", modeName(mode),
                 "--spawn-xy", "0,0", "--suit", "light", "--ego-team", "1", "--name", "Alpha",
                 "--agent", "suit=medium,team=2,x=6000,y=0,name=Bravo", "--until", "300"},
                extra);
}

// The k_match_state convergent at `t`.
std::optional<MatchStateData> matchStateAt(replay::ReplayReader const& reader, NanosecondI64 t) {
    std::optional<MatchStateData> state;
    for (std::vector<std::byte> const& dg : reader.convergentAt(t)) {
        if (messageType(dg) == MessageType::k_match_state) state = decodeMatchState(dg);
    }
    return state;
}

// The staged scores and clock read at recording time 0.
void expectStagedMatchAtStart(ModeKind mode, std::int64_t score1, std::int64_t score2,
                              std::int64_t clock_s) {
    std::string const s1 = "1=" + std::to_string(score1);
    std::string const s2 = "2=" + std::to_string(score2);
    std::string const clock = std::to_string(clock_s);
    SceneReplayArgs const args =
        parsed(stagedArgs(mode, {"--team-score", s1, "--team-score", s2, "--clock-left", clock}));
    SceneReplayResult const result = run(args, "match_" + std::string(modeName(mode)));
    replay::ReplayReader reader(replay::decodeReplay(readBytes(result.file)));
    std::optional<MatchStateData> const state = matchStateAt(reader, reader.start());
    ASSERT_TRUE(state.has_value()) << modeName(mode);
    EXPECT_EQ(state->team_scores[1], score1) << modeName(mode);
    EXPECT_EQ(state->team_scores[2], score2) << modeName(mode);
    WorldState const first = reader.worldAt(reader.start());
    NanosecondI64 const left = fromNanos(state->phase_ends_ns) - fromNanos(toNanos(first.tick));
    NanosecondI64 const want = fromNanos(clock_s * 1'000'000'000 - 10'000'000);
    EXPECT_QUANTITY_NEAR(left, want, fromNanos(k_physics_tick_ns)) << modeName(mode);
}

TEST(RunSceneReplay, CtfStagedScoresAndClockAreInTheMatchStateAtTimeZero) {
    expectStagedMatchAtStart(ModeKind::k_ctf, 4, 4, 20);
}

TEST(RunSceneReplay, TdmStagedScoresAndClockAreInTheMatchStateAtTimeZero) {
    expectStagedMatchAtStart(ModeKind::k_tdm, 3, 7, 45);
}

// tdm counts lives: an unstaged team starts at the score limit (ScoringKind::k_lives).
TEST(RunSceneReplay, PartialTdmScoreLeavesTheOtherTeamAtItsStartingLives) {
    SceneReplayArgs const args = parsed(stagedArgs(ModeKind::k_tdm, {"--team-score", "1=3"}));
    SceneReplayResult const result = run(args, "partial_tdm");
    replay::ReplayReader reader(replay::decodeReplay(readBytes(result.file)));
    std::optional<MatchStateData> const state = matchStateAt(reader, reader.start());
    ASSERT_TRUE(state.has_value());
    EXPECT_EQ(state->team_scores[1], 3);
    EXPECT_EQ(state->team_scores[2], std::int64_t{sceneReplayRules(ModeKind::k_tdm).score_limit});
}

TEST(RunSceneReplay, StagingRecordsNoChatLineOrMatchEvent) {
    SceneReplayArgs const args =
        parsed(stagedArgs(ModeKind::k_ctf, {"--team-score", "1=2", "--clock-left", "30", "--armor",
                                            "50", "--ego-flag", "2"}));
    replay::Summary const summary = replay::summarize(readBytes(run(args, "staged_quiet").file));
    EXPECT_EQ(summary.messages.count(static_cast<std::uint8_t>(MessageType::k_chat_line)), 0U);
    EXPECT_EQ(summary.messages.count(static_cast<std::uint8_t>(MessageType::k_match_event)), 0U);
}

TEST(RunSceneReplay, StagedArmorIsExactAndEnergyAtLeastStagedInTheFirstWorld) {
    SceneReplayArgs const full_args = parsed(stagedArgs(ModeKind::k_ctf, {}));
    GameMap const map = resolveSceneMap(full_args.script.map_name);
    installLoadoutChoices();
    GameConfig const config = loadSceneConfig(full_args.script);
    SceneSetup const full = buildSceneSetup(full_args.script, map, config);

    SceneReplayArgs const args =
        parsed(stagedArgs(ModeKind::k_ctf, {"--armor", "30", "--energy", "10", "--agent",
                                            "suit=heavy,team=2,x=-6000,armor=75"}));
    SceneSetup const want = buildSceneSetup(args.script, map, config);
    SceneReplayResult const result = run(args, "staged_vitals");
    replay::ReplayReader reader(replay::decodeReplay(readBytes(result.file)));
    WorldState const first = reader.worldAt(reader.start());
    ASSERT_EQ(first.agents.size(), 3U);
    EXPECT_EQ(first.agents[0].live.vitals.armor, want.world.agents[0].live.vitals.armor);
    EXPECT_LT(first.agents[0].live.vitals.armor, full.world.agents[0].live.vitals.armor);
    EXPECT_EQ(first.agents[2].live.vitals.armor, want.world.agents[2].live.vitals.armor);
    EXPECT_EQ(first.agents[1].live.vitals.armor, full.world.agents[1].live.vitals.armor);
    // Energy: the staged value plus at most one tick of regeneration (an amount not pinned).
    EXPECT_GE(first.agents[0].live.vitals.energy, want.world.agents[0].live.vitals.energy);
    EXPECT_LT(first.agents[0].live.vitals.energy, full.world.agents[0].live.vitals.energy);
}

PlayerState const* agentOf(WorldState const& world, std::uint64_t id);

// A still two-agent ctf scene `until_ms` long, nobody fires; `extra` stages the vitals.
Args stillArgs(std::string_view until_ms, Args const& extra) {
    return with(
        {"--out", "still.replay.ubd", "--map", "t2_katabatic", "--mode", "ctf", "--spawn-xy", "0,0",
         "--suit", "light", "--ego-team", "1", "--name", "Alpha", "--until", until_ms},
        extra);
}

TEST(RunSceneReplay, StagedShieldsAreExactAtStartAndHoldUntilTheRegenDelay) {
    SceneReplayArgs const args =
        parsed(stillArgs("3100", {"--shield", "0", "--agent",
                                  "suit=medium,team=2,x=6000,y=0,name=Bravo,shield=40"}));
    GameMap const map = resolveSceneMap(args.script.map_name);
    installLoadoutChoices();
    GameConfig const config = loadSceneConfig(args.script);
    SceneSetup const want = buildSceneSetup(args.script, map, config);
    ASSERT_EQ(want.world.agents.size(), 2U);
    ASSERT_GT(want.world.agents[1].live.vitals.shield, 0);

    SceneReplayResult const result = run(args, "staged_shield");
    replay::ReplayReader reader(replay::decodeReplay(readBytes(result.file)));
    // The last recorded world the header promises the staged shield for.
    NanosecondI64 const later =
        reader.start() + k_shield_regen_delay - fromNanos(k_physics_tick_ns);
    ASSERT_LE(later, reader.end());
    for (NanosecondI64 const t : {reader.start(), later}) {
        WorldState const world = reader.worldAt(t);
        for (std::uint64_t id : {0U, 1U}) {
            PlayerState const* agent = agentOf(world, id);
            ASSERT_NE(agent, nullptr) << id;
            EXPECT_EQ(agent->live.vitals.shield, want.world.agents[id].live.vitals.shield)
                << "agent " << id << " at " << toNanos(t);
        }
    }
}

// Smoke: a still medium at 20 % armor with no shield records shield 0 through the promised
// window, the recording's first k_shield_regen_delay - 10 ms.
TEST(RunSceneReplay, StillMediumWithZeroShieldRecordsZeroShieldUntilTheRegenDelay) {
    SceneReplayArgs const args = parsed(with(
        {"--out", "zero_shield.replay.ubd", "--map", "t2_katabatic", "--mode", "ctf", "--spawn-xy",
         "0,0", "--suit", "medium", "--ego-team", "1", "--name", "Alpha", "--until", "3100"},
        {"--armor", "20", "--shield", "0"}));
    SceneReplayResult const result = run(args, "zero_shield");
    replay::ReplayReader reader(replay::decodeReplay(readBytes(result.file)));
    NanosecondI64 const last = reader.start() + k_shield_regen_delay - fromNanos(k_physics_tick_ns);
    ASSERT_LE(last, reader.end());
    for (NanosecondI64 t = reader.start(); t <= last; t += fromNanos(k_physics_tick_ns)) {
        PlayerState const* ego = agentOf(reader.worldAt(t), 0);
        ASSERT_NE(ego, nullptr) << toNanos(t);
        ASSERT_EQ(ego->live.vitals.shield, 0) << "at " << toNanos(t);
    }
}

TEST(RunSceneReplay, CarrierHoldsTheEnemyFlagAtTimeZero) {
    SceneReplayArgs const args = parsed(stagedArgs(ModeKind::k_ctf, {"--ego-flag", "2"}));
    SceneReplayResult const result = run(args, "carry");
    replay::ReplayReader reader(replay::decodeReplay(readBytes(result.file)));
    WorldState const first = reader.worldAt(reader.start());
    int carried = 0;
    for (FlagState const& flag : first.flags) {
        if (flag.live.phase != FlagPhase::k_carried) continue;
        ++carried;
        EXPECT_EQ(flag.spawn.team_id, 2);
        EXPECT_EQ(flag.live.holder, 0U);
    }
    EXPECT_EQ(carried, 1);
}

TEST(RunSceneReplay, CarryWithoutThatHomeFlagThrows) {
    // tdm seeds no flags on the map.
    SceneReplayArgs const args = parsed(stagedArgs(ModeKind::k_tdm, {"--ego-flag", "2"}));
    try {
        (void)run(args, "no_flag");
        ADD_FAILURE() << "no throw";
    } catch (std::runtime_error const& e) {
        EXPECT_EQ(std::string(e.what()), "agent 0: no home flag of team 2 to carry");
    }
}

TEST(RunSceneReplay, DigestIsEmptyWithoutDigestAndFilledWithIt) {
    SceneReplayArgs const plain = parsed(probeArgs());
    EXPECT_TRUE(run(plain, "digest_none").digest.empty());
    SceneReplayArgs const with_digest = parsed(with(probeArgs(), {"--digest", "-"}));
    EXPECT_FALSE(run(with_digest, "digest_some").digest.empty());
}

TEST(RunSceneReplay, DigestOptionChangesNeitherFileNorTrace) {
    SceneReplayResult const plain = run(parsed(probeArgs()), "digest_off");
    SceneReplayResult const digest = run(parsed(with(probeArgs(), {"--digest", "-"})), "digest_on");
    EXPECT_EQ(plain.trace, digest.trace);
    EXPECT_EQ(readBytes(plain.file), readBytes(digest.file));
}

TEST(RunSceneReplay, TwoStagedRunsAreByteIdentical) {
    SceneReplayArgs const args = parsed(stagedArgs(
        ModeKind::k_ctf, {"--team-score", "1=4", "--team-score", "2=4", "--clock-left", "20",
                          "--armor", "40", "--energy", "60", "--ego-flag", "2", "--digest", "-"}));
    SceneReplayResult const a = run(args, "staged_twin_a");
    SceneReplayResult const b = run(args, "staged_twin_b");
    EXPECT_EQ(a.trace, b.trace);
    EXPECT_EQ(a.digest, b.digest);
    EXPECT_EQ(readBytes(a.file), readBytes(b.file));
}

// -- The capture smoke ---------------------------------------------------------------------

// Team 1's stand on the host's own flags, read from a recorded ctf world (not from literals).
Vec3Point<ExactLength> teamOneStand() {
    SceneReplayResult const probe = run(parsed(stagedArgs(ModeKind::k_ctf, {})), "stand_probe");
    replay::ReplayReader reader(replay::decodeReplay(readBytes(probe.file)));
    for (FlagState const& flag : reader.worldAt(reader.start()).flags) {
        if (flag.spawn.team_id == 1) return flag.spawn.stand;
    }
    ADD_FAILURE() << "no team-1 flag on the map";
    return {};
}

// The trace's `tick <ns>` header in effect at the first line starting with `prefix`, or -1.
std::int64_t traceTickNsOf(std::string const& trace, std::string_view prefix) {
    std::int64_t tick_ns = -1;
    for (std::string const& line : linesOf(trace)) {
        if (startsWith(line, "tick ")) tick_ns = std::stoll(line.substr(5));
        if (startsWith(line, prefix)) return tick_ns;
    }
    return -1;
}

TEST(RunSceneReplay, StagedClutchCaptureScoresTheLimitAndEndsTheLivePhase) {
    Vec3Point<ExactLength> const stand = teamOneStand();
    std::int64_t const limit = sceneReplayRules(ModeKind::k_ctf).score_limit;
    std::string const spawn = std::to_string(toMillimeters(stand.x) - 3000) + "," +
                              std::to_string(toMillimeters(stand.y)) + "," +
                              std::to_string(toMillimeters(stand.z));
    std::string const own = "1=" + std::to_string(limit - 1);
    std::string const other = "2=" + std::to_string(limit - 1);
    SceneReplayArgs const args = parsed({"--out",        "capture.replay.ubd",
                                         "--mode",       "ctf",
                                         "--viewer",     "0",
                                         "--map",        "t2_katabatic",
                                         "--spawn-xy",   spawn,
                                         "--suit",       "light",
                                         "--ego-team",   "1",
                                         "--ego-flag",   "2",
                                         "--name",       "Alpha",
                                         "--agent",      "suit=medium,team=2,x=6000,y=0,name=Bravo",
                                         "--team-score", own,
                                         "--team-score", other,
                                         "--clock-left", "20",
                                         "--do",         "0:move:f:3000@0",
                                         "--until",      "4000",
                                         "--digest",     "-"});
    SceneReplayResult const result = run(args, "capture");
    replay::ReplayReader reader(replay::decodeReplay(readBytes(result.file)));

    std::optional<MatchStateData> const start = matchStateAt(reader, reader.start());
    ASSERT_TRUE(start.has_value());
    EXPECT_EQ(start->team_scores[1], limit - 1);
    EXPECT_EQ(start->team_scores[2], limit - 1);

    std::int64_t const capture_ns = traceTickNsOf(result.trace, "event flag captured");
    ASSERT_GE(capture_ns, 0) << "no capture in the trace";

    std::optional<MatchStateData> const end = matchStateAt(reader, reader.end());
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->team_scores[1], limit);
    EXPECT_EQ(end->team_scores[2], limit - 1);
    EXPECT_NE(end->phase, MatchPhase::k_live);

    // The digest's capture on the scene's own tick base: trace tick - pre-roll - 10 ms.
    std::string capture_line;
    for (std::string const& line : linesOf(result.digest)) {
        if (startsWith(line, "flag ") && line.find("kind=captured") != std::string::npos) {
            capture_line = line;
        }
    }
    ASSERT_FALSE(capture_line.empty()) << result.digest;
    EXPECT_NE(capture_line.find("agent=\"Alpha\" flag_team=2 agent_team=1"), std::string::npos)
        << capture_line;
    std::size_t const at = capture_line.find("t_ms=");
    ASSERT_NE(at, std::string::npos);
    std::int64_t const t_ms = std::stoll(capture_line.substr(at + 5));
    EXPECT_EQ(t_ms, capture_ns / 1'000'000 - result.preroll_ticks * 10 - 10);
}

// -- Route agents: applySceneRouteAgents and runSceneReplay on katabatic_ta ---------------------

constexpr std::string_view k_route_map = "katabatic_ta";

// A hand-built valid route on katabatic_ta: no waypoints (leg 0 is the enemy stand), spawning on
// the plan point of its own stand. Suit medium so it differs from every scene default.
route::Route handRoute(GameMap const& map, std::uint8_t team = 1) {
    route::Route r;
    r.map_name = std::string(k_route_map);
    r.team = team;
    r.suit = suit::SuitType::k_medium;
    r.weapons = route::k_route_weapons;
    if (std::optional<route::RouteStands> const stands = route::routeStands(map, team)) {
        r.spawn_x_mm = stands->own.x_mm;
        r.spawn_y_mm = stands->own.y_mm;
    } else {
        ADD_FAILURE() << "no stands for team " << int{team};
    }
    r.policies = {route::LegPolicy{}, route::LegPolicy{}};
    return r;
}

// Three agents on katabatic_ta in ctf: the ego (Alpha, team 1), Bravo and Charlie (team 2).
SceneScript routeScript() {
    return parsed({"--out", "route.replay.ubd", "--map", k_route_map, "--mode", "ctf", "--ego-team",
                   "1", "--name", "Alpha", "--agent",
                   "suit=heavy,team=2,x=6000,y=0,name=Bravo,armor=40", "--agent",
                   "suit=heavy,team=2,x=9000,y=0,name=Charlie", "--until", "300"})
        .script;
}

std::optional<std::string> applyOne(SceneScript* script, SceneRouteAgent const& agent,
                                    GameMap const& map, ModeKind mode = ModeKind::k_ctf) {
    std::array<SceneRouteAgent, 1> const agents = {agent};
    return applySceneRouteAgents(script, agents, map, mode);
}

TEST(ApplySceneRouteAgents, InvalidRouteIsRefused) {
    GameMap const map = resolveSceneMap(std::string(k_route_map));
    route::Route bad = handRoute(map);
    bad.policies.clear();
    ASSERT_FALSE(route::routeShapeValid(bad));
    SceneScript script = routeScript();
    EXPECT_EQ(applyOne(&script, {1, bad}, map), "agent 1: route is not valid");
}

TEST(ApplySceneRouteAgents, RouteForAnotherMapIsRefused) {
    GameMap const map = resolveSceneMap(std::string(k_route_map));
    route::Route other = handRoute(map);
    other.map_name = "t2_katabatic";
    SceneScript script = routeScript();
    EXPECT_EQ(applyOne(&script, {1, other}, map), "agent 1: route is for map 't2_katabatic'");
}

TEST(ApplySceneRouteAgents, RouteTeamBeyondTheModesTeamsIsRefused) {
    GameMap const map = resolveSceneMap(std::string(k_route_map));
    SceneScript script = routeScript();
    for (ModeKind const mode : {ModeKind::k_ffa, ModeKind::k_roam}) {
        std::string const want = "agent 2: route team 1 is beyond " + std::string(modeName(mode)) +
                                 "'s " + std::to_string(rulesFor(mode).team_count) + " teams";
        EXPECT_EQ(applyOne(&script, {2, handRoute(map)}, map, mode), want) << modeName(mode);
    }
}

TEST(ApplySceneRouteAgents, MapWithoutStandsIsRefused) {
    GameMap const flat = resolveSceneMap("flat");
    GameMap const kat = resolveSceneMap(std::string(k_route_map));
    ASSERT_FALSE(route::routeStands(flat, 1).has_value());
    SceneScript script = routeScript();
    script.map_name = "flat";
    route::Route r = handRoute(kat);
    r.map_name = "flat";
    EXPECT_EQ(applyOne(&script, {1, r}, flat), "agent 1: map has no stands for route team 1");
}

TEST(ApplySceneRouteAgents, ChecksPerAgentRunInTheDocumentedOrder) {
    GameMap const map = resolveSceneMap(std::string(k_route_map));
    GameMap const flat = resolveSceneMap("flat");
    SceneScript script = routeScript();

    route::Route invalid_elsewhere = handRoute(map);
    invalid_elsewhere.policies.clear();
    invalid_elsewhere.map_name = "t2_katabatic";
    EXPECT_EQ(applyOne(&script, {1, invalid_elsewhere}, map), "agent 1: route is not valid");

    // Wrong map and a team beyond ffa's: the map wins.
    route::Route elsewhere = handRoute(map);
    elsewhere.map_name = "t2_katabatic";
    EXPECT_EQ(applyOne(&script, {1, elsewhere}, map, ModeKind::k_ffa),
              "agent 1: route is for map 't2_katabatic'");

    // A team beyond ffa's on a map without stands: the team wins.
    SceneScript flat_script = routeScript();
    flat_script.map_name = "flat";
    route::Route on_flat = handRoute(map);
    on_flat.map_name = "flat";
    EXPECT_EQ(applyOne(&flat_script, {1, on_flat}, flat, ModeKind::k_ffa),
              "agent 1: route team 1 is beyond ffa's 0 teams");
}

TEST(ApplySceneRouteAgents, AgentsAreCheckedInAscendingIndex) {
    GameMap const map = resolveSceneMap(std::string(k_route_map));
    route::Route invalid = handRoute(map);
    invalid.policies.clear();
    route::Route elsewhere = handRoute(map);
    elsewhere.map_name = "t2_katabatic";
    SceneScript script = routeScript();
    std::array<SceneRouteAgent, 2> const descending = {SceneRouteAgent{2, invalid},
                                                       SceneRouteAgent{1, elsewhere}};
    EXPECT_EQ(applySceneRouteAgents(&script, descending, map, ModeKind::k_ctf),
              "agent 1: route is for map 't2_katabatic'");
}

void expectAgentsEqual(SceneAgentSpec const& a, SceneAgentSpec const& b, std::size_t i) {
    EXPECT_EQ(a.suit, b.suit) << i;
    EXPECT_EQ(a.weapons, b.weapons) << i;
    EXPECT_EQ(a.team, b.team) << i;
    EXPECT_EQ(a.x_mm, b.x_mm) << i;
    EXPECT_EQ(a.y_mm, b.y_mm) << i;
    EXPECT_EQ(a.z_mm, b.z_mm) << i;
    EXPECT_EQ(a.yaw_deg, b.yaw_deg) << i;
    EXPECT_EQ(a.loadout_index, b.loadout_index) << i;
    EXPECT_EQ(a.arm_item, b.arm_item) << i;
    EXPECT_EQ(a.grenade, b.grenade) << i;
    EXPECT_EQ(a.name, b.name) << i;
    EXPECT_EQ(a.armor_pct, b.armor_pct) << i;
}

TEST(ApplySceneRouteAgents, ScriptIsUnchangedOnError) {
    GameMap const map = resolveSceneMap(std::string(k_route_map));
    route::Route invalid = handRoute(map);
    invalid.policies.clear();
    SceneScript const before = routeScript();
    SceneScript script = before;
    // Agent 1's route is good and checked first; agent 2's fails: agent 1 is not touched either.
    std::array<SceneRouteAgent, 2> const agents = {SceneRouteAgent{1, handRoute(map)},
                                                   SceneRouteAgent{2, invalid}};
    ASSERT_TRUE(applySceneRouteAgents(&script, agents, map, ModeKind::k_ctf).has_value());
    ASSERT_EQ(script.agents.size(), before.agents.size());
    for (std::size_t i = 0; i < before.agents.size(); ++i) {
        expectAgentsEqual(script.agents[i], before.agents[i], i);
    }
    EXPECT_EQ(script.suit, before.suit);
    EXPECT_EQ(script.weapons, before.weapons);
    EXPECT_EQ(script.ego_team, before.ego_team);
    EXPECT_EQ(script.spawn, before.spawn);
    EXPECT_EQ(script.map_name, before.map_name);
}

TEST(ApplySceneRouteAgents, RouteAgentTakesTheRoutesBodyAndAirborneStart) {
    GameMap const map = resolveSceneMap(std::string(k_route_map));
    route::Route const r = handRoute(map, 2);
    SceneScript script = routeScript();
    SceneScript const before = script;
    ASSERT_EQ(applyOne(&script, {1, r}, map), std::nullopt);
    SceneAgentSpec const& got = script.agents[1];
    EXPECT_EQ(got.suit, r.suit);
    EXPECT_EQ(got.weapons, r.weapons);
    EXPECT_EQ(got.team, r.team);
    EXPECT_EQ(got.loadout_index, 0);
    EXPECT_EQ(got.arm_item, ArmItem::k_grenade);
    EXPECT_EQ(got.grenade, std::nullopt);
    EXPECT_EQ(got.yaw_deg, 0.0);
    EXPECT_QUANTITY_EQ(MilliMeterF64(got.x_mm * mm),
                       MilliMeterF64(static_cast<double>(r.spawn_x_mm) * mm));
    EXPECT_QUANTITY_EQ(MilliMeterF64(got.y_mm * mm),
                       MilliMeterF64(static_cast<double>(r.spawn_y_mm) * mm));
    ASSERT_TRUE(got.z_mm.has_value());
    MilliMeterF64 const surface =
        spawnSurfaceHeight(map, MilliMeterF64(got.x_mm * mm), MilliMeterF64(got.y_mm * mm));
    EXPECT_QUANTITY_NEAR(MilliMeterF64(*got.z_mm * mm) - surface,
                         MilliMeterF64(k_spawn_height_above_ground_mm * mm),
                         MilliMeterF64(1.0 * mm));
    // Kept.
    EXPECT_EQ(got.name, before.agents[1].name);
    EXPECT_EQ(got.armor_pct, before.agents[1].armor_pct);
    // Agent 1 is not the ego: the ego's top-level fields and the other agents stay.
    EXPECT_EQ(script.suit, before.suit);
    EXPECT_EQ(script.ego_team, before.ego_team);
    EXPECT_EQ(script.spawn, before.spawn);
    expectAgentsEqual(script.agents[0], before.agents[0], 0);
    expectAgentsEqual(script.agents[2], before.agents[2], 2);
}

TEST(ApplySceneRouteAgents, AgentZeroAlsoSetsTheEgosTopLevelFields) {
    GameMap const map = resolveSceneMap(std::string(k_route_map));
    route::Route const r = handRoute(map, 2);
    SceneScript script = routeScript();
    ASSERT_NE(script.suit, r.suit);
    ASSERT_EQ(applyOne(&script, {0, r}, map), std::nullopt);
    EXPECT_EQ(script.agents[0].suit, r.suit);
    EXPECT_EQ(script.agents[0].team, r.team);
    EXPECT_EQ(script.agents[0].name, "Alpha");
    EXPECT_EQ(script.suit, r.suit);
    EXPECT_EQ(script.weapons, r.weapons);
    EXPECT_EQ(script.loadout_index, 0);
    EXPECT_EQ(script.arm_item, ArmItem::k_grenade);
    EXPECT_EQ(script.ego_team, r.team);
    EXPECT_EQ(script.spawn, SceneSpawn::k_air);
}

TEST(ApplySceneRouteAgents, TwoRouteAgentsBothApply) {
    GameMap const map = resolveSceneMap(std::string(k_route_map));
    SceneScript script = routeScript();
    std::array<SceneRouteAgent, 2> const agents = {SceneRouteAgent{2, handRoute(map, 2)},
                                                   SceneRouteAgent{0, handRoute(map, 1)}};
    ASSERT_EQ(applySceneRouteAgents(&script, agents, map, ModeKind::k_ctf), std::nullopt);
    EXPECT_EQ(script.agents[0].team, 1);
    EXPECT_EQ(script.agents[2].team, 2);
    EXPECT_EQ(script.agents[0].suit, suit::SuitType::k_medium);
    EXPECT_EQ(script.agents[2].suit, suit::SuitType::k_medium);
    EXPECT_EQ(script.agents[1].suit, suit::SuitType::k_heavy);
}

// A ctf scene on katabatic_ta with agent 0 following handRoute, run with the documented
// preconditions; `extra` adds scene arguments.
struct RouteRunOut {
    SceneReplayResult result;
    route::RouteStands stands;
};

RouteRunOut runRouteScene(Args const& extra, std::string const& dir_name) {
    installLoadoutChoices();
    GameMap const map = resolveSceneMap(std::string(k_route_map));
    route::Route const r = handRoute(map);
    SceneReplayArgs args = parsed(with({"--out", "route.replay.ubd", "--map", k_route_map, "--mode",
                                        "ctf", "--viewer", "0", "--route-agent", "0=hand.json"},
                                       extra));
    std::array<SceneRouteAgent, 1> const agents = {SceneRouteAgent{0, r}};
    std::optional<std::string> const error =
        applySceneRouteAgents(&args.script, agents, map, args.options.mode);
    EXPECT_EQ(error, std::nullopt);
    GameConfig const config = loadSceneConfig(args.script);
    RouteRunOut out;
    out.result = runSceneReplay(args, map, config, freshDir(dir_name), agents);
    out.stands = route::routeStands(map, r.team).value_or(route::RouteStands{});
    return out;
}

std::int64_t planDistanceSq(PlayerState const& agent, route::StandPoint const& target) {
    std::int64_t const dx = toMillimeters(agent.live.body.position.x) - target.x_mm;
    std::int64_t const dy = toMillimeters(agent.live.body.position.y) - target.y_mm;
    return dx * dx + dy * dy;
}

PlayerState const* agentOf(WorldState const& world, std::uint64_t id) {
    for (PlayerState const& a : world.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

TEST(RunSceneReplay, RouteRunnerClosesOnTheEnemyStand) {
    RouteRunOut const out = runRouteScene({"--until", "5000"}, "route_runner");
    replay::ReplayReader reader(replay::decodeReplay(readBytes(out.result.file)));
    WorldState const first = reader.worldAt(reader.start());
    WorldState const last = reader.worldAt(reader.end());
    PlayerState const* start = agentOf(first, 0);
    PlayerState const* end = agentOf(last, 0);
    ASSERT_NE(start, nullptr);
    ASSERT_NE(end, nullptr);
    EXPECT_LT(planDistanceSq(*end, out.stands.enemy), planDistanceSq(*start, out.stands.enemy));
}

TEST(RunSceneReplay, KilledRouteRunnerIdlesAfterDeath) {
    // The runner starts at 1 % armor; Bravo (team 2) next to its spawn aims at it and fires.
    GameMap const map = resolveSceneMap(std::string(k_route_map));
    route::Route const r = handRoute(map);
    std::string const bravo =
        "suit=heavy,team=2,name=Bravo,weapons=sword;pistol;chaingun_s,slot=2,x=" +
        std::to_string(r.spawn_x_mm + 4000) + ",y=" + std::to_string(r.spawn_y_mm);
    RouteRunOut const out = runRouteScene({"--armor", "1", "--agent", bravo, "--do",
                                           "1:aim_at:0@0,1:fire_hold:3000@0", "--until", "8000"},
                                          "route_killed");
    bool died = false;
    for (std::string const& line : linesOf(out.result.trace)) {
        died = died || startsWith(line, "event death ");
    }
    ASSERT_TRUE(died) << "the runner was not killed";
    // Before the death the runner jets (a follower starts with full energy, above its jet-on
    // share); once its body is gone, no later body of agent 0 ever jets.
    replay::ReplayReader reader(replay::decodeReplay(readBytes(out.result.file)));
    bool jetted_alive = false;
    bool dead_seen = false;
    int respawned_worlds = 0;
    for (NanosecondI64 t = reader.start(); t <= reader.end(); t += fromNanos(k_physics_tick_ns)) {
        WorldState const world = reader.worldAt(t);
        PlayerState const* runner = agentOf(world, 0);
        if (runner == nullptr || runner->live.vitals.armor <= 0) {
            dead_seen = true;
            continue;
        }
        if (!dead_seen) {
            jetted_alive = jetted_alive || runner->live.body.jetting;
            continue;
        }
        ++respawned_worlds;
        EXPECT_FALSE(runner->live.body.jetting) << "respawned runner jets at " << toNanos(t);
    }
    EXPECT_TRUE(jetted_alive);
    EXPECT_TRUE(dead_seen);
    // The host's ego is not respawned without its own input, so in this window the runner stays
    // gone; any body of agent 0 after the death would be checked above.
    RecordProperty("respawned_worlds", respawned_worlds);
}

TEST(RunSceneReplay, TwoRouteRunsAreByteIdentical) {
    RouteRunOut const a = runRouteScene({"--until", "3000"}, "route_a");
    RouteRunOut const b = runRouteScene({"--until", "3000"}, "route_b");
    EXPECT_EQ(readBytes(a.result.file), readBytes(b.result.file));
    EXPECT_EQ(a.result.trace, b.result.trace);
}
// -- Score staging: presets, --stats, --role, --merc-flag, --speed -----------------------------

ExactSpeed mmps(double v) { return static_cast<std::int64_t>(std::llround(v)) * mm / s; }

TEST(SceneStagedVelocity, ZeroKmhIsTheZeroVector) {
    Vec3<ExactSpeed> const v = sceneStagedVelocity(37.0, 12.0, 0);
    EXPECT_QUANTITY_EQ(v.x, mmps(0));
    EXPECT_QUANTITY_EQ(v.y, mmps(0));
    EXPECT_QUANTITY_EQ(v.z, mmps(0));
}

TEST(SceneStagedVelocity, YawZeroPitchZeroPointsAlongPlusX) {
    Vec3<ExactSpeed> const v = sceneStagedVelocity(0.0, 0.0, 100);
    EXPECT_QUANTITY_NEAR(v.x, mmps(100 * 10000.0 / 36.0), mmps(1));
    EXPECT_QUANTITY_EQ(v.y, mmps(0));
    EXPECT_QUANTITY_EQ(v.z, mmps(0));
}

TEST(SceneStagedVelocity, YawNinetyPointsAlongPlusY) {
    Vec3<ExactSpeed> const v = sceneStagedVelocity(90.0, 0.0, 250);
    EXPECT_QUANTITY_NEAR(v.x, mmps(0), mmps(1));
    EXPECT_QUANTITY_NEAR(v.y, mmps(250 * 10000.0 / 36.0), mmps(1));
    EXPECT_QUANTITY_EQ(v.z, mmps(0));
}

TEST(SceneStagedVelocity, PitchEightyNineIsAlmostStraightUp) {
    Vec3<ExactSpeed> const v = sceneStagedVelocity(0.0, 89.0, 100);
    double const len = 100 * 10000.0 / 36.0;
    EXPECT_GT(v.z, mmps(0.999 * len));
    EXPECT_GT(v.x, mmps(0));
    EXPECT_LT(v.x, mmps(0.02 * len));
    EXPECT_QUANTITY_NEAR(v.y, mmps(0), mmps(1));
}

TEST(SceneStagedVelocity, EachComponentIsTheDirectionTimesTheSpeedWithinOneMillimetrePerSecond) {
    constexpr double k_pi = 3.14159265358979323846;
    for (int const kmh : {1, 30, 101, 400}) {
        for (auto const [yaw, pitch] : {std::pair{0.0, 0.0}, std::pair{33.0, -20.0},
                                        std::pair{-120.0, 45.0}, std::pair{270.0, -89.0}}) {
            double const len = kmh * 10000.0 / 36.0;
            double const y = yaw * k_pi / 180.0;
            double const p = pitch * k_pi / 180.0;
            Vec3<ExactSpeed> const v = sceneStagedVelocity(yaw, pitch, kmh);
            EXPECT_QUANTITY_NEAR(v.x, mmps(std::cos(p) * std::cos(y) * len), mmps(1)) << kmh;
            EXPECT_QUANTITY_NEAR(v.y, mmps(std::cos(p) * std::sin(y) * len), mmps(1)) << kmh;
            EXPECT_QUANTITY_NEAR(v.z, mmps(std::sin(p) * len), mmps(1)) << kmh;
        }
    }
}

TEST(SceneReplayRulesOptions, PlainOptionsEqualTheModeOverload) {
    for (ModeKind const mode : k_modes) {
        SceneReplayOptions options;
        options.mode = mode;
        EXPECT_EQ(sceneReplayRules(options), sceneReplayRules(mode)) << modeName(mode);
    }
}

TEST(SceneReplayRulesOptions, PresetIsAppliedOverTheModeRules) {
    for (ModePreset const& preset : k_mode_presets) {
        SceneReplayOptions options;
        options.mode = preset.kind;
        options.preset = std::string(preset.name);
        EXPECT_EQ(sceneReplayRules(options), withModePreset(sceneReplayRules(preset.kind), preset))
            << preset.name;
    }
}

// Every k_stats record of a file, in file order, with its time.
std::vector<std::pair<NanosecondI64, std::vector<ScoreEntryData>>> statsRecords(
    std::filesystem::path const& file) {
    std::vector<std::pair<NanosecondI64, std::vector<ScoreEntryData>>> out;
    for (replay::Record const& r : replay::decodeReplay(readBytes(file)).records) {
        if (r.kind != replay::RecordKind::k_message) continue;
        if (messageType(r.payload) != MessageType::k_stats) continue;
        out.emplace_back(r.time, decodeStats(r.payload));
    }
    return out;
}

std::optional<ScoreEntryData> rowFor(std::vector<ScoreEntryData> const& rows, std::uint64_t id) {
    for (ScoreEntryData const& row : rows) {
        if (row.agent_id == id) return row;
    }
    return std::nullopt;
}

// The k_stats convergent at the recording's start.
std::vector<ScoreEntryData> statsAtStart(std::filesystem::path const& file) {
    replay::ReplayReader reader(replay::decodeReplay(readBytes(file)));
    for (std::vector<std::byte> const& dg : reader.convergentAt(reader.start())) {
        if (messageType(dg) == MessageType::k_stats) return decodeStats(dg);
    }
    ADD_FAILURE() << "no k_stats at the start";
    return {};
}

// ftdm on ubd_drop: two agents a team, nobody fires; agent 1 staged.
Args ftdmDropArgs(Args const& extra) {
    return with({"--out",        "ftdm.replay.ubd",
                 "--map",        "ubd_drop",
                 "--mode",       "ftdm",
                 "--spawn-xy",   "0,0",
                 "--ego-team",   "1",
                 "--agent",      "suit=medium,team=2,x=6000,y=0",
                 "--agent",      "suit=light,team=1,x=-6000,y=0",
                 "--agent",      "suit=heavy,team=2,x=0,y=6000",
                 "--team-score", "1=33",
                 "--team-score", "2=31",
                 "--stats",      "1=9:4:2150",
                 "--until",      "300"},
                extra);
}

TEST(RunSceneReplay, FtdmStagedStatsAreInTheStatsRecordAtTimeZero) {
    SceneReplayResult const result = run(parsed(ftdmDropArgs({})), "ftdm_stats");
    std::vector<std::pair<NanosecondI64, std::vector<ScoreEntryData>>> const records =
        statsRecords(result.file);
    ASSERT_FALSE(records.empty());
    replay::ReplayReader reader(replay::decodeReplay(readBytes(result.file)));
    EXPECT_EQ(records.front().first, reader.start());
    std::optional<ScoreEntryData> const row = rowFor(statsAtStart(result.file), 1);
    ASSERT_TRUE(row.has_value());
    // Nobody fires and nobody is hit at tick 0.
    EXPECT_EQ(row->kills, 9);
    EXPECT_EQ(row->deaths, 4);
    EXPECT_EQ(row->damage_dealt, 2150);
}

TEST(RunSceneReplay, StagedDamageTakenIsInTheStatsRecordAtTimeZero) {
    SceneReplayArgs const args = parsed(ftdmDropArgs({"--stats", "1=9:4:2150:1800:61000"}));
    SceneReplayResult const result = run(args, "ftdm_taken");
    std::optional<ScoreEntryData> const row = rowFor(statsAtStart(result.file), 1);
    ASSERT_TRUE(row.has_value());
    // The staged value plus whatever tick 0 added.
    EXPECT_GE(row->damage_taken, 1800);
}

TEST(RunSceneReplay, StagedTopSpeedHoldsInEveryStatsRecordOfAStillAgent) {
    SceneReplayArgs const args = parsed(ftdmDropArgs({"--stats", "1=9:4:2150:1800:61000"}));
    SceneReplayResult const result = run(args, "ftdm_top");
    std::vector<std::pair<NanosecondI64, std::vector<ScoreEntryData>>> const records =
        statsRecords(result.file);
    ASSERT_FALSE(records.empty());
    for (auto const& [time, rows] : records) {
        std::optional<ScoreEntryData> const row = rowFor(rows, 1);
        ASSERT_TRUE(row.has_value());
        EXPECT_GE(row->top_speed_mm_s, 61000);
    }
}

TEST(RunSceneReplay, RabbitMercCarrierHoldsTheFlagAndStartsAtItsBankedScore) {
    SceneReplayArgs const args =
        parsed({"--out", "rabbit.replay.ubd", "--map", "ubd_rabbit_hole", "--mode", "rabbit",
                "--spawn-xy", "0,0", "--ego-team", "0", "--agent", "suit=medium,team=0,x=6000,y=0",
                "--merc-flag", "1", "--stats", "1=3:1:900:120", "--until", "300"});
    SceneReplayResult const result = run(args, "rabbit_merc");
    replay::ReplayReader reader(replay::decodeReplay(readBytes(result.file)));
    WorldState const first = reader.worldAt(reader.start());
    int carried = 0;
    for (FlagState const& flag : first.flags) {
        if (flag.live.phase != FlagPhase::k_carried) continue;
        ++carried;
        EXPECT_EQ(flag.spawn.team_id, 0);
        EXPECT_EQ(flag.live.holder, 1U);
    }
    EXPECT_EQ(carried, 1);
    std::optional<ScoreEntryData> const row = rowFor(statsAtStart(result.file), 1);
    ASSERT_TRUE(row.has_value());
    // The banked value plus whatever tick 0 banked.
    EXPECT_GE(row->score, 120);
    EXPECT_GE(row->kills, 3);
}

TEST(RunSceneReplay, RabbitSixFieldStatsStageTakenTopSpeedAndBankedAtTimeZero) {
    SceneReplayArgs const args =
        parsed({"--out", "rabbit6.replay.ubd", "--map", "ubd_rabbit_hole", "--mode", "rabbit",
                "--spawn-xy", "0,0", "--ego-team", "0", "--agent", "suit=medium,team=0,x=6000,y=0",
                "--merc-flag", "1", "--stats", "1=3:1:900:1800:61000:120", "--until", "300"});
    SceneReplayResult const result = run(args, "rabbit_six");
    std::optional<ScoreEntryData> const row = rowFor(statsAtStart(result.file), 1);
    ASSERT_TRUE(row.has_value());
    // The staged values plus whatever tick 0 added.
    EXPECT_GE(row->kills, 3);
    EXPECT_GE(row->damage_taken, 1800);
    EXPECT_GE(row->top_speed_mm_s, 61000);
    EXPECT_GE(row->score, 120);
}

TEST(RunSceneReplay, StagedRoleIsOnEveryStatsRowOfTheAgent) {
    SceneReplayArgs const args =
        parsed({"--out", "role.replay.ubd", "--map", "katabatic_ta", "--mode", "ctf", "--spawn-xy",
                "0,0", "--ego-team", "1", "--agent", "suit=medium,team=2,x=6000,y=0", "--agent",
                "suit=light,team=2,x=-6000,y=0", "--role", "2=capper", "--until", "300"});
    SceneReplayResult const result = run(args, "role_capper");
    std::vector<std::pair<NanosecondI64, std::vector<ScoreEntryData>>> const records =
        statsRecords(result.file);
    ASSERT_FALSE(records.empty());
    int rows = 0;
    for (auto const& [time, entries] : records) {
        std::optional<ScoreEntryData> const row = rowFor(entries, 2);
        if (!row) continue;
        ++rows;
        EXPECT_EQ(row->role, PlayerRole::k_capper) << "at " << toNanos(time);
    }
    EXPECT_GT(rows, 0);
}

// The vx, vy, vz (mm/s) of `agent <id>` on the trace's first tick.
std::optional<std::array<double, 3>> firstTickVelocity(std::string const& trace, std::uint64_t id) {
    int ticks = 0;
    std::string const prefix = "agent " + std::to_string(id) + " ";
    for (std::string const& line : linesOf(trace)) {
        if (startsWith(line, "tick ") && ++ticks > 1) break;
        if (!startsWith(line, prefix)) continue;
        std::istringstream in(line);
        std::string word;
        double team = 0;
        double x = 0;
        double y = 0;
        double z = 0;
        std::array<double, 3> v{};
        in >> word >> word >> team >> x >> y >> z >> v[0] >> v[1] >> v[2];
        if (!in) return std::nullopt;
        return v;
    }
    return std::nullopt;
}

TEST(RunSceneReplay, StagedSpeedOfAnAirborneAgentShowsOnTheFirstTraceTick) {
    // Agent 1's ground height on the map, read from an unstaged run.
    Args base = {
        "--out", "speed.replay.ubd", "--map", "katabatic_ta", "--mode", "ctf",     "--spawn-xy",
        "0,0",   "--ego-team",       "1",     "--trace",      "-",      "--until", "100"};
    SceneReplayResult const probe =
        run(parsed(with(base, {"--agent", "suit=medium,team=2,x=6000,y=0"})), "speed_probe");
    replay::ReplayReader reader(replay::decodeReplay(readBytes(probe.file)));
    PlayerState const* grounded = agentOf(reader.worldAt(reader.start()), 1);
    ASSERT_NE(grounded, nullptr);
    std::string const z = std::to_string(toMillimeters(grounded->live.body.position.z) + 30000);
    std::string const agent = "suit=medium,team=2,x=6000,y=0,z=" + z + ",yaw=90,pitch=0";

    SceneReplayResult const result =
        run(parsed(with(base, {"--agent", agent, "--speed", "1=250"})), "speed_staged");
    std::optional<std::array<double, 3>> const v = firstTickVelocity(result.trace, 1);
    ASSERT_TRUE(v.has_value()) << result.trace.substr(0, 400);
    double const want = 250 * 10000.0 / 36.0;
    double const got = std::sqrt((*v)[0] * (*v)[0] + (*v)[1] * (*v)[1] + (*v)[2] * (*v)[2]);
    EXPECT_NEAR(got, want, 0.02 * want);
    EXPECT_GT((*v)[1], 0.9 * want) << "yaw 90 is north (+y)";
}

TEST(RunSceneReplay, TwoScoreStagedRunsAreByteIdentical) {
    SceneReplayArgs const args = parsed(ftdmDropArgs({"--speed", "2=120", "--digest", "-"}));
    SceneReplayResult const a = run(args, "score_twin_a");
    SceneReplayResult const b = run(args, "score_twin_b");
    EXPECT_EQ(a.trace, b.trace);
    EXPECT_EQ(a.digest, b.digest);
    EXPECT_EQ(readBytes(a.file), readBytes(b.file));
}

// -- Scripted voice calls and score lines ------------------------------------------------------

// A two-agent ctf scene on katabatic_ta; agent 1 (team 2) a capper; `extra` appended.
Args voiceArgs(Args const& extra) {
    return with({"--out", "voice.replay.ubd", "--map", "katabatic_ta", "--mode", "ctf",
                 "--spawn-xy", "0,0", "--ego-team", "1", "--agent", "suit=medium,team=2,x=6000,y=0",
                 "--role", "1=capper", "--until", "1000"},
                extra);
}

// Every k_voice_line of a file, in file order.
std::vector<VoiceDelivery> voiceLinesOf(std::filesystem::path const& file) {
    std::vector<VoiceDelivery> out;
    for (replay::Record const& r : replay::decodeReplay(readBytes(file)).records) {
        if (r.kind != replay::RecordKind::k_message) continue;
        if (messageType(r.payload) != MessageType::k_voice_line) continue;
        out.push_back(decodeVoiceLine(r.payload));
    }
    return out;
}

// The scene tick (0-based count of `tick` headers before it) of each line of `trace` that
// starts with `prefix`, with the line.
std::vector<std::pair<std::int64_t, std::string>> linesByTick(std::string const& trace,
                                                              std::string_view prefix) {
    std::vector<std::pair<std::int64_t, std::string>> out;
    std::int64_t tick = -1;
    for (std::string const& line : linesOf(trace)) {
        if (startsWith(line, "tick ")) ++tick;
        if (startsWith(line, prefix)) out.emplace_back(tick, line);
    }
    return out;
}

struct ScoreLine {
    std::int64_t tick = 0;
    std::uint64_t agent = 0;
    std::int64_t score = 0;
};

std::vector<ScoreLine> scoreLines(std::string const& trace) {
    std::vector<ScoreLine> out;
    for (auto const& [tick, line] : linesByTick(trace, "score ")) {
        std::istringstream in(line.substr(6));
        ScoreLine s;
        s.tick = tick;
        in >> s.agent >> s.score;
        EXPECT_TRUE(static_cast<bool>(in)) << line;
        out.push_back(s);
    }
    return out;
}

std::string thrownBy(SceneReplayArgs const& args, std::string const& dir) {
    try {
        (void)run(args, dir);
    } catch (std::exception const& e) {
        return e.what();
    }
    return "<no throw>";
}

TEST(RunSceneReplayVoice, ASaidCallIsInTheFileAndOnItsTickInTheTrace) {
    SceneReplayArgs const args = parsed(voiceArgs({"--voice", "1=VR4@500"}));
    ASSERT_EQ(args.options.voices.size(), 1U);
    SceneReplayResult const result = run(args, "voice_said");
    std::vector<VoiceDelivery> const lines = voiceLinesOf(result.file);
    ASSERT_EQ(lines.size(), 1U);
    EXPECT_EQ(lines[0].speaker, 1U);
    EXPECT_EQ(lines[0].call.line, VoiceLineId::k_grab_time);
    EXPECT_EQ(lines[0].call.time_step, 4);
    EXPECT_EQ(lines[0].call, args.options.voices[0].call);
    std::vector<std::pair<std::int64_t, std::string>> const traced =
        linesByTick(result.trace, "voice ");
    ASSERT_EQ(traced.size(), 1U);
    EXPECT_EQ(traced[0].first, 500 / k_scene_tick_ms);
    EXPECT_EQ(traced[0].second, "voice 1 VR4");
}

TEST(RunSceneReplayVoice, TwoCallsOnOneTickAreTracedInCallOrder) {
    SceneReplayArgs const args =
        parsed(voiceArgs({"--voice", "1=VGS@200", "--voice", "0=VBS@200"}));
    SceneReplayResult const result = run(args, "voice_two");
    std::vector<std::pair<std::int64_t, std::string>> const traced =
        linesByTick(result.trace, "voice ");
    ASSERT_EQ(traced.size(), 2U);
    EXPECT_EQ(traced[0].second, "voice 1 VGS");
    EXPECT_EQ(traced[1].second, "voice 0 VBS");
    EXPECT_EQ(traced[0].first, traced[1].first);
    EXPECT_EQ(voiceLinesOf(result.file).size(), 2U);
}

TEST(RunSceneReplayVoice, ARefusedCallThrowsNamingItsPathAndTime) {
    // A capper line from an agent without the capper role: the parser would refuse it, so it is
    // put in after parsing.
    SceneReplayArgs args = parsed(voiceArgs({}));
    args.options.roles.clear();
    VoiceCall const grab_time{VoiceLineId::k_grab_time, VoiceAudience::k_team,
                              VoicePlacement::k_radio,  VoiceDirection::k_none,
                              VoiceDirection::k_none,   4};
    args.options.voices.push_back(SceneVoiceArg{1, "VR4", grab_time, 500});
    EXPECT_EQ(thrownBy(args, "voice_refused"), "agent 1: voice 'VR4' at 500 ms was refused");
}

TEST(RunSceneReplayVoice, TheCallBeyondTheRateBudgetThrowsRateLimited) {
    Args extra;
    for (std::size_t i = 0; i <= k_voice_rate_max_lines; ++i) {
        extra.push_back("--voice");
        extra.push_back("1=VGS@300");
    }
    SceneReplayArgs const args = parsed(voiceArgs(extra));
    EXPECT_EQ(thrownBy(args, "voice_rate"), "agent 1: voice 'VGS' at 300 ms was rate limited");
}

TEST(RunSceneReplayVoice, TwoEqualVoicedRunsAreByteIdentical) {
    SceneReplayArgs const args = parsed(voiceArgs({"--voice", "1=VR4@500", "--voice", "0=VGS@0"}));
    SceneReplayResult const a = run(args, "voice_twin_a");
    SceneReplayResult const b = run(args, "voice_twin_b");
    EXPECT_EQ(a.trace, b.trace);
    EXPECT_EQ(readBytes(a.file), readBytes(b.file));
}

TEST(RunSceneReplayScore, TakenAndTopSpeedDoNotMoveTheFirstTicksScoreLines) {
    auto tick_zero = [](std::string const& trace) {
        std::vector<std::pair<std::uint64_t, std::int64_t>> out;
        for (ScoreLine const& s : scoreLines(trace)) {
            if (s.tick == 0) out.emplace_back(s.agent, s.score);
        }
        return out;
    };
    SceneReplayResult const three = run(parsed(ftdmDropArgs({})), "score_three");
    SceneReplayResult const five =
        run(parsed(ftdmDropArgs({"--stats", "1=9:4:2150:1800:61000"})), "score_five");
    EXPECT_FALSE(tick_zero(three.trace).empty());
    EXPECT_EQ(tick_zero(five.trace), tick_zero(three.trace));
}

TEST(RunSceneReplayScore, FirstTickHasOneScoreLinePerAgentInAscendingId) {
    SceneReplayResult const result = run(parsed(probeArgs()), "score_first");
    std::vector<std::uint64_t> first;
    for (ScoreLine const& s : scoreLines(result.trace)) {
        if (s.tick == 0) first.push_back(s.agent);
    }
    EXPECT_EQ(first, (std::vector<std::uint64_t>{0, 1}));
}

TEST(RunSceneReplayScore, LaterScoreLinesOnlyOnChange) {
    SceneReplayResult const result = run(parsed(demoArgs()), "score_change");
    std::vector<ScoreLine> const lines = scoreLines(result.trace);
    for (std::size_t i = 0; i < lines.size(); ++i) {
        for (std::size_t j = i + 1; j < lines.size(); ++j) {
            if (lines[j].agent != lines[i].agent) continue;
            EXPECT_GT(lines[j].tick, lines[i].tick) << "one line per agent and tick";
            EXPECT_NE(lines[j].score, lines[i].score) << "agent " << lines[i].agent << " ticks "
                                                      << lines[i].tick << ", " << lines[j].tick;
            break;
        }
    }
}

TEST(RunSceneReplayScore, AKillRaisesTheKillersScoreByTheModesKillWeight) {
    SceneReplayArgs const args = parsed(demoArgs());
    SceneReplayResult const result = run(args, "score_kill");
    std::vector<std::pair<std::int64_t, std::string>> const deaths =
        linesByTick(result.trace, "event death 0 1");
    ASSERT_FALSE(deaths.empty()) << "no kill of agent 1 by agent 0";
    std::int64_t const kill_tick = deaths[0].first;
    std::optional<std::int64_t> before;
    std::optional<std::int64_t> at;
    for (ScoreLine const& s : scoreLines(result.trace)) {
        if (s.agent != 0) continue;
        if (s.tick < kill_tick) before = s.score;
        if (s.tick == kill_tick) at = s.score;
    }
    ASSERT_TRUE(before.has_value());
    ASSERT_TRUE(at.has_value()) << "no score line for the killer on the kill's tick";
    EXPECT_EQ(*at - *before, scoreWeightsFor(optionRules(args.options).scoring).per_kill);
}

// -- --place -------------------------------------------------------------------------------------

// A two-agent ctf scene on katabatic_ta (agent 1 a team-2 capper, as voiceArgs) until `until_ms`.
Args placeArgs(std::string const& until_ms, Args const& extra) {
    return with({"--out", "place.replay.ubd", "--map", "katabatic_ta", "--mode", "ctf",
                 "--spawn-xy", "0,0", "--ego-team", "1", "--agent", "suit=medium,team=2,x=6000,y=0",
                 "--role", "1=capper", "--until", until_ms},
                extra);
}

// The recorded world after scene tick `tick`.
WorldState worldAfterTick(replay::ReplayReader& reader, std::int64_t tick) {
    return reader.worldAt(reader.start() + tick * fromNanos(k_physics_tick_ns));
}

// The place value `<agent>=<x>,<y>,<z>,<yaw>,<pitch>,<kmh>@<ms>`.
std::string placeValue(int agent, std::int64_t x, std::int64_t y, std::int64_t z,
                       std::string_view yaw, int kmh, std::int64_t ms) {
    return std::to_string(agent) + "=" + std::to_string(x) + "," + std::to_string(y) + "," +
           std::to_string(z) + "," + std::string(yaw) + ",0," + std::to_string(kmh) + "@" +
           std::to_string(ms);
}

double mmPerS(ExactSpeed v) { return static_cast<double>(v.numerical_value_in(v.unit)); }

// Agent 1's first recorded position on an unplaced run of placeArgs.
Vec3Point<ExactLength> agentOneStart() {
    SceneReplayResult const probe = run(parsed(placeArgs("100", {})), "place_probe");
    replay::ReplayReader reader(replay::decodeReplay(readBytes(probe.file)));
    PlayerState const* agent = agentOf(reader.worldAt(reader.start()), 1);
    EXPECT_NE(agent, nullptr);
    return agent != nullptr ? agent->live.body.position : Vec3Point<ExactLength>{};
}

TEST(RunScenePlace, ThePlacedPointIsReachedWithinOneTickOfMotionMovingAlongThePlacedYaw) {
    Vec3Point<ExactLength> const start = agentOneStart();
    // 30 m above agent 1's own ground, well clear of the terrain, 80 m off along x.
    std::int64_t const x = toMillimeters(start.x) + 80000;
    std::int64_t const y = toMillimeters(start.y);
    std::int64_t const z = toMillimeters(start.z) + 30000;
    int const kmh = 100;
    std::int64_t const at_ms = 200;
    std::string const value = placeValue(1, x, y, z, "-37.5", kmh, at_ms);
    SceneReplayResult const result =
        run(parsed(placeArgs("400", {"--place", value})), "place_reached");
    replay::ReplayReader reader(replay::decodeReplay(readBytes(result.file)));
    PlayerState const* agent = agentOf(worldAfterTick(reader, at_ms / k_scene_tick_ms), 1);
    ASSERT_NE(agent, nullptr);

    // One tick of travel at the placed speed, plus one tick of gravity's fall.
    double const speed = kmh * 10000.0 / 36.0;
    double const one_tick_mm = (speed + 1000.0) * 0.01;
    double const dx = static_cast<double>(toMillimeters(agent->live.body.position.x) - x);
    double const dy = static_cast<double>(toMillimeters(agent->live.body.position.y) - y);
    double const dz = static_cast<double>(toMillimeters(agent->live.body.position.z) - z);
    EXPECT_LE(std::sqrt(dx * dx + dy * dy + dz * dz), one_tick_mm);

    double const vx = mmPerS(agent->live.body.velocity.x);
    double const vy = mmPerS(agent->live.body.velocity.y);
    EXPECT_GT(std::hypot(vx, vy), 0.5 * speed);
    double const yaw_deg = std::atan2(vy, vx) * 180.0 / std::numbers::pi;
    EXPECT_NEAR(yaw_deg, -37.5, 2.0);
}

TEST(RunScenePlace, APlaceDoesNotGrabAFlagOnlySweptThrough) {
    // The enemy (team 1) home flag's stand, read from an unplaced run.
    SceneReplayResult const probe = run(parsed(placeArgs("100", {})), "place_sweep_probe");
    replay::ReplayReader probe_reader(replay::decodeReplay(readBytes(probe.file)));
    std::optional<Vec3Point<ExactLength>> stand;
    for (FlagState const& flag : probe_reader.worldAt(probe_reader.start()).flags) {
        if (flag.spawn.team_id == 1 && !stand) stand = flag.spawn.stand;
    }
    ASSERT_TRUE(stand.has_value());
    std::int64_t const sx = toMillimeters(stand->x);
    std::int64_t const sy = toMillimeters(stand->y);
    std::int64_t const sz = toMillimeters(stand->z);

    // Agent 1 hovers 20 m on one side of the stand at its height and is placed 20 m on the
    // other side, still; the segment between crosses the stand.
    std::string const agent = "suit=medium,team=2,x=" + std::to_string(sx - 20000) +
                              ",y=" + std::to_string(sy) + ",z=" + std::to_string(sz + 500);
    std::string const value = placeValue(1, sx + 20000, sy, sz + 500, "0", 0, 100);
    SceneReplayResult const result = run(
        parsed({"--out", "place.replay.ubd", "--map", "katabatic_ta", "--mode", "ctf", "--spawn-xy",
                "0,0", "--ego-team", "1", "--agent", agent, "--until", "300", "--place", value}),
        "place_sweep");
    replay::ReplayReader reader(replay::decodeReplay(readBytes(result.file)));
    for (std::int64_t tick = 0; tick <= 30; ++tick) {
        for (FlagState const& flag : worldAfterTick(reader, tick).flags) {
            EXPECT_NE(flag.live.phase, FlagPhase::k_carried) << "tick " << tick;
        }
    }
}

TEST(RunScenePlace, ACapperPlacedOnTheStandNearItsGrabCallScoresTheTimedGrab) {
    SceneReplayResult const probe = run(parsed(placeArgs("100", {})), "place_cap_probe");
    replay::ReplayReader probe_reader(replay::decodeReplay(readBytes(probe.file)));
    std::optional<Vec3Point<ExactLength>> stand;
    for (FlagState const& flag : probe_reader.worldAt(probe_reader.start()).flags) {
        if (flag.spawn.team_id == 1 && !stand) stand = flag.spawn.stand;
    }
    ASSERT_TRUE(stand.has_value());

    int const kmh = 250;
    std::string const value = placeValue(1, toMillimeters(stand->x), toMillimeters(stand->y),
                                         toMillimeters(stand->z), "0", kmh, 19000);
    SceneReplayResult const result =
        run(parsed(placeArgs("19500", {"--voice", "1=VR4@0", "--place", value})), "place_capper");

    // VR4 announces a grab 20 s after the call; the place is 1 s before that.
    std::int64_t const grab_tick = 19000 / k_scene_tick_ms;
    std::optional<std::int64_t> before;
    std::optional<std::int64_t> after;
    for (ScoreLine const& s : scoreLines(result.trace)) {
        if (s.agent != 1) continue;
        if (s.tick < grab_tick) before = s.score;
        if (s.tick >= grab_tick && s.tick <= grab_tick + 1 && !after) after = s.score;
    }
    ASSERT_TRUE(before.has_value());
    ASSERT_TRUE(after.has_value())
        << "no score change for the capper on the place tick or the next";
    std::int64_t const multiplier = grabSpeedMultiplier(speedClassOf(kmh * 10000 / 36));
    std::int64_t const percent = grabTimingPercent(fromNanos(-1'000'000'000));
    std::int64_t const want_milli =
        rolePointsMilli(RoleAction::k_stand_grab, multiplier, PlayerRole::k_capper) * percent / 100;
    EXPECT_EQ(*after - *before, want_milli / 1000);
}

TEST(RunScenePlace, PlacingADeadAgentEndsTheRun) {
    std::vector<std::pair<std::int64_t, std::string>> const deaths =
        linesByTick(run(parsed(demoArgs()), "place_dead_probe").trace, "event death 0 1");
    ASSERT_FALSE(deaths.empty()) << "no kill of agent 1 in the demo scene";
    std::int64_t const at_ms = (deaths[0].first + 10) * k_scene_tick_ms;
    std::string const value = placeValue(1, 0, 0, 0, "0", 0, at_ms);
    SceneReplayArgs const args = parsed(with(demoArgs(), {"--place", value}));
    EXPECT_EQ(thrownBy(args, "place_dead"),
              "agent 1: --place at " + std::to_string(at_ms) + " ms found no body");
}

}  // namespace
}  // namespace unbound::tools
