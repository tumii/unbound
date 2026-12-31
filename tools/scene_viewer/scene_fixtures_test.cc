/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/scene_viewer/scene_fixtures.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/shell/hud_weapon_keys.hpp"
#include "src/unbound/shell/killcam.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/ui/shootout_line.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/bot_name.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/profile/profile_data.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/match_counts.hpp"
#include "unbound/state/spectator_list.hpp"
#include "unbound/state/world.hpp"

namespace unbound::tools {
namespace {

TEST(SceneScoreRowsTest, AnEmptyWorldHasNoRows) {
    EXPECT_TRUE(sceneScoreRows(WorldState{}).empty());
}

TEST(SceneScoreRowsTest, OnePresentRowPerAgentThenOneAbsentRowPerTeam) {
    SceneScript script;
    script.agents.resize(3);
    script.agents[0].suit = suit::SuitType::k_light;
    script.agents[0].team = 2;
    script.agents[1].suit = suit::SuitType::k_heavy;
    script.agents[1].team = 1;
    script.agents[1].x_mm = 2000.0;
    script.agents[2].suit = suit::SuitType::k_medium;
    script.agents[2].team = 2;
    script.agents[2].x_mm = -2000.0;
    WorldState const world = buildSceneSetup(script, flatFloor(), GameConfig{}).world;

    std::vector<ScoreRow> const rows = sceneScoreRows(world);
    ASSERT_EQ(rows.size(), world.agents.size() + 2);
    for (std::size_t i = 0; i < world.agents.size(); ++i) {
        SCOPED_TRACE(i);
        PlayerState const& agent = world.agents[i];
        EXPECT_TRUE(rows[i].present);
        EXPECT_EQ(rows[i].team_id, agent.spawn.team_id);
        EXPECT_EQ(rows[i].name, std::string(botDisplayName(agent.spawn.suit_type)));
        EXPECT_EQ(rows[i].score, static_cast<std::int64_t>(agent.spawn.agent_id));
    }
    EXPECT_FALSE(rows[3].present);
    EXPECT_EQ(rows[3].team_id, 1);
    EXPECT_FALSE(rows[4].present);
    EXPECT_EQ(rows[4].team_id, 2);
}

// -- the watchers under the board ------------------------------------------------------------

TEST(SceneSpectatorListTest, EveryoneIsCountedAndNamedUpToTheNameLimit) {
    int const limit = k_scene_spectator_names_max;
    for (int const count : {0, 1, limit, limit + 1, static_cast<int>(k_scene_spectators_max)}) {
        SCOPED_TRACE(count);
        SpectatorList const list = sceneSpectatorList({.count = count, .open = false});
        EXPECT_EQ(list.total, count);
        EXPECT_EQ(list.names.size(), static_cast<std::size_t>(std::min(count, limit)));
    }
}

TEST(SceneSpectatorListTest, TheNamesCountUpFromOne) {
    SpectatorList const list = sceneSpectatorList({.count = 12, .open = true});
    ASSERT_EQ(list.names.size(), 12U);
    EXPECT_EQ(list.names[0], "Spectator_With_A_Long_Name_001");
    EXPECT_EQ(list.names[1], "Spectator_With_A_Long_Name_002");
    EXPECT_EQ(list.names[11], "Spectator_With_A_Long_Name_012");
}

// -- staged match ---------------------------------------------------------------------------

// The parsed script of `args` (after `--out`) and its world on the flat floor.
struct ParsedScene {
    SceneScript script;
    WorldState world;
};

ParsedScene parsedScene(std::vector<std::string_view> args) {
    args.insert(args.begin(), {"--out", "/tmp/s"});
    auto const result = parseSceneArgs(args);
    if (auto const* error = std::get_if<std::string>(&result)) {
        ADD_FAILURE() << *error;
        return {};
    }
    SceneScript const script = std::get<SceneScript>(result);
    return {script, buildSceneSetup(script, flatFloor(), GameConfig{}).world};
}

// Ego on team 1, then agents on teams 2, 1, 0, 3, 2, 1 (ids 1..6), each its own column.
std::vector<std::string_view> mixedTeams() {
    return {"--ego-team", "1",
            "--agent",    "team=2,x=2000,y=0",
            "--agent",    "team=1,x=4000,y=0",
            "--agent",    "team=0,x=6000,y=0",
            "--agent",    "team=3,x=0,y=2000",
            "--agent",    "team=2,x=2000,y=2000",
            "--agent",    "team=1,x=4000,y=2000"};
}

ParsedScene mixedScene(std::vector<std::string_view> match_args) {
    std::vector<std::string_view> args = mixedTeams();
    args.insert(args.end(), match_args.begin(), match_args.end());
    return parsedScene(args);
}

std::vector<std::uint64_t> idsOnTeam(WorldState const& world, std::uint8_t team) {
    std::vector<std::uint64_t> ids;
    for (PlayerState const& agent : world.agents) {
        if (agent.spawn.team_id == team) ids.push_back(agent.spawn.agent_id);
    }
    std::sort(ids.begin(), ids.end());
    return ids;
}

TEST(SceneAgentNameTest, ANamedAgentReadsItsScriptName) {
    ParsedScene const scene =
        parsedScene({"--name", "Ego Name", "--agent", "team=2,x=2000,y=0,name=Rival_Name"});
    ASSERT_EQ(scene.world.agents.size(), 2u);
    for (PlayerState const& agent : scene.world.agents) {
        std::string const expected = agent.spawn.agent_id == 0 ? "Ego Name" : "Rival_Name";
        EXPECT_EQ(sceneAgentName(scene.script, agent), expected);
    }
}

TEST(SceneAgentNameTest, AnUnnamedAgentReadsItsSuitsBotName) {
    ParsedScene const scene = parsedScene({"--agent", "team=2,x=2000,y=0,suit=heavy"});
    ASSERT_EQ(scene.world.agents.size(), 2u);
    for (PlayerState const& agent : scene.world.agents) {
        EXPECT_EQ(sceneAgentName(scene.script, agent),
                  std::string(botDisplayName(agent.spawn.suit_type)));
    }
}

TEST(SceneAgentNameTest, AnIdBeyondTheScriptReadsItsSuitsBotName) {
    ParsedScene const scene = parsedScene({"--name", "Ego"});
    PlayerState stranger;
    stranger.spawn.agent_id = scene.script.agents.size() + 3;
    stranger.spawn.suit_type = suit::SuitType::k_medium;
    EXPECT_EQ(sceneAgentName(scene.script, stranger),
              std::string(botDisplayName(suit::SuitType::k_medium)));
}

struct EventTuple {
    MatchEventKind kind;
    std::uint64_t subject;
    std::uint64_t other_agent;
    std::uint8_t winner;
};

std::vector<std::pair<SceneMatchBanner, EventTuple>> documentedEvents(std::uint8_t own) {
    std::uint8_t const other = own == 1 ? 2 : 1;
    return {
        {SceneMatchBanner::k_round_start, {MatchEventKind::k_round_start, 0, 1, 0}},
        {SceneMatchBanner::k_round_won, {MatchEventKind::k_round_end, 0, 0, own}},
        {SceneMatchBanner::k_round_lost, {MatchEventKind::k_round_end, 1, 0, other}},
        {SceneMatchBanner::k_round_draw, {MatchEventKind::k_round_end, 0, 0, 0}},
        {SceneMatchBanner::k_match_won, {MatchEventKind::k_match_end, 0, 0, own}},
        {SceneMatchBanner::k_match_lost, {MatchEventKind::k_match_end, 1, 0, other}},
        {SceneMatchBanner::k_up_next, {MatchEventKind::k_up_next, 0, 0, own}},
        {SceneMatchBanner::k_eliminated, {MatchEventKind::k_elimination, 0, 1, 0}},
        {SceneMatchBanner::k_opponent_down, {MatchEventKind::k_elimination, 1, 0, 0}},
        {SceneMatchBanner::k_overtime, {MatchEventKind::k_overtime, 0, 0, 0}},
        {SceneMatchBanner::k_go, {MatchEventKind::k_countdown, 0, 0, 0}},
    };
}

TEST(SceneMatchEventTest, EachTokenGivesItsDocumentedEventForEgoTeamsOneAndTwo) {
    for (std::uint8_t const own : {std::uint8_t{1}, std::uint8_t{2}}) {
        std::vector<std::pair<SceneMatchBanner, EventTuple>> const table = documentedEvents(own);
        ASSERT_EQ(table.size(), 11u);
        for (auto const& [banner, tuple] : table) {
            SCOPED_TRACE(testing::Message()
                         << "team " << int{own} << " token " << static_cast<int>(banner));
            MatchEventData const event = sceneMatchEvent(banner, own);
            EXPECT_EQ(event.kind, tuple.kind);
            EXPECT_EQ(event.subject_agent, tuple.subject);
            EXPECT_EQ(event.other_agent, tuple.other_agent);
            EXPECT_EQ(event.winner_team, tuple.winner);
            EXPECT_EQ(event.round_index, k_scene_match_round_index);
            EXPECT_EQ(event.detail, 0);
            EXPECT_EQ(event.value, 0);
        }
    }
}

TEST(SceneMatchEventTest, TheLostTokensFlipToTheOtherTeam) {
    EXPECT_EQ(sceneMatchEvent(SceneMatchBanner::k_round_lost, 1).winner_team, 2);
    EXPECT_EQ(sceneMatchEvent(SceneMatchBanner::k_round_lost, 2).winner_team, 1);
    EXPECT_EQ(sceneMatchEvent(SceneMatchBanner::k_match_lost, 1).winner_team, 2);
    EXPECT_EQ(sceneMatchEvent(SceneMatchBanner::k_match_lost, 2).winner_team, 1);
}

TEST(SceneMatchEventTest, EveryTokenShowsTheEgoOnANumberedTeamABanner) {
    for (std::uint8_t team = 1; team <= k_max_teams; ++team) {
        for (auto const& [banner, tuple] : documentedEvents(team)) {
            SCOPED_TRACE(testing::Message()
                         << "team " << int{team} << " token " << static_cast<int>(banner));
            EXPECT_NE(matchBannerFor(sceneMatchEvent(banner, team), {0, team}).kind,
                      MatchBannerKind::k_none);
        }
    }
}

TEST(SceneMatchViewTest, RoundBasedAndTeamCountFollowTheModesRules) {
    for (ModeKind const mode : k_all_mode_kinds) {
        std::string const name(modeName(mode));
        SCOPED_TRACE(name);
        ParsedScene const scene = mixedScene({"--match", "--match-mode", name});
        MatchViewState const match = sceneMatchView(scene.script, scene.world);
        EXPECT_EQ(match.mode, mode);
        EXPECT_EQ(match.round_based, rulesFor(mode).life == LifeKind::k_round_based);
        EXPECT_EQ(match.team_count, rulesFor(mode).team_count);
    }
}

TEST(SceneMatchViewTest, TheStagedClockScoresAndViewerAreTheDocumentedOnes) {
    for (ModeKind const mode : {ModeKind::k_tdm, ModeKind::k_ffa}) {
        SCOPED_TRACE(std::string(modeName(mode)));
        ParsedScene const scene =
            mixedScene({"--match", "--match-mode", modeName(mode), "--match-phase", "warmup"});
        MatchViewState const match = sceneMatchView(scene.script, scene.world);
        EXPECT_EQ(match.phase, MatchPhase::k_warmup);
        EXPECT_EQ(match.phase_remaining_ns, k_scene_match_remaining_ns);
        EXPECT_EQ(match.round_index, k_scene_match_round_index);
        for (std::size_t team = 0; team < match.team_scores.size(); ++team) {
            std::int64_t const expected = team == 1 && match.team_count >= 1 ? 1 : 0;
            EXPECT_EQ(match.team_scores[team], expected) << team;
        }
        EXPECT_EQ(match.local_agent_id, 0u);
        EXPECT_EQ(match.local_team, scene.script.agents[0].team);
    }
}

TEST(SceneMatchViewTest, ShootoutOutsideWarmupLinesUpTeamsOneAndTwoByAscendingId) {
    for (std::string_view const phase : {"live", "intermission"}) {
        SCOPED_TRACE(phase);
        ParsedScene const scene =
            mixedScene({"--match", "--match-mode", "shootout", "--match-phase", phase});
        MatchViewState const match = sceneMatchView(scene.script, scene.world);
        std::vector<std::uint64_t> const team1 = idsOnTeam(scene.world, 1);
        ASSERT_FALSE(team1.empty());
        EXPECT_EQ(team1.front(), 0u);  // the ego is in its line
        EXPECT_EQ(match.shootout_lines[1], team1);
        EXPECT_EQ(match.shootout_lines[2], idsOnTeam(scene.world, 2));
        EXPECT_FALSE(match.shootout_lines[2].empty());
    }
}

TEST(SceneMatchViewTest, AgentsOnTeamZeroOrThreeAreInNoLine) {
    ParsedScene const scene =
        mixedScene({"--match", "--match-mode", "shootout", "--match-phase", "live"});
    MatchViewState const match = sceneMatchView(scene.script, scene.world);
    EXPECT_TRUE(match.shootout_lines[0].empty());
    EXPECT_TRUE(match.shootout_lines[3].empty());
    EXPECT_TRUE(match.shootout_lines[4].empty());
    for (std::uint8_t const team : {std::uint8_t{0}, std::uint8_t{3}}) {
        for (std::uint64_t const id : idsOnTeam(scene.world, team)) {
            for (auto const& line : match.shootout_lines) {
                EXPECT_EQ(std::count(line.begin(), line.end(), id), 0) << id;
            }
        }
    }
}

TEST(SceneMatchViewTest, ShootoutWarmupAndOtherModesHaveEmptyLines) {
    std::vector<ParsedScene> scenes = {
        mixedScene({"--match", "--match-mode", "shootout", "--match-phase", "warmup"})};
    for (ModeKind const mode : k_all_mode_kinds) {
        if (mode == ModeKind::k_shootout) continue;
        for (std::string_view const phase : {"live", "intermission"}) {
            scenes.push_back(
                mixedScene({"--match", "--match-mode", modeName(mode), "--match-phase", phase}));
        }
    }
    for (ParsedScene const& scene : scenes) {
        MatchViewState const match = sceneMatchView(scene.script, scene.world);
        for (auto const& line : match.shootout_lines) {
            EXPECT_TRUE(line.empty()) << modeName(match.mode);
        }
    }
}

TEST(SceneMatchViewTest, EventsEmptyWithoutABanner) {
    ParsedScene const scene = mixedScene({"--match"});
    EXPECT_TRUE(sceneMatchView(scene.script, scene.world).events.empty());
}

TEST(SceneMatchViewTest, ABannerStagesExactlyItsEventAtZero) {
    ParsedScene const scene = mixedScene({"--match", "--match-banner", "round_won"});
    MatchViewState const match = sceneMatchView(scene.script, scene.world);
    ASSERT_EQ(match.events.size(), 1u);
    EXPECT_EQ(match.events[0].event,
              sceneMatchEvent(SceneMatchBanner::k_round_won, match.local_team));
    EXPECT_EQ(match.events[0].received_at_ns, 0);
}

// -- score rows with names and lines --------------------------------------------------------

TEST(SceneScoreRowsTest, NamesComeFromTheScript) {
    ParsedScene const scene =
        parsedScene({"--name", "Ego One", "--agent", "team=2,x=2000,y=0,name=Two", "--agent",
                     "team=2,x=4000,y=0"});
    std::vector<ScoreRow> const rows = sceneScoreRows(scene.script, scene.world, {});
    ASSERT_GE(rows.size(), scene.world.agents.size());
    for (std::size_t i = 0; i < scene.world.agents.size(); ++i) {
        EXPECT_TRUE(rows[i].present);
        EXPECT_EQ(rows[i].name, sceneAgentName(scene.script, scene.world.agents[i]));
    }
}

TEST(SceneScoreRowsTest, LinePositionsAreTheShootoutLinePlacesAndZeroForAbsentRows) {
    ParsedScene const scene =
        mixedScene({"--match", "--match-mode", "shootout", "--match-phase", "live"});
    MatchViewState const match = sceneMatchView(scene.script, scene.world);
    std::vector<ScoreRow> const rows =
        sceneScoreRows(scene.script, scene.world, match.shootout_lines);
    ASSERT_GT(rows.size(), scene.world.agents.size());
    for (std::size_t i = 0; i < scene.world.agents.size(); ++i) {
        PlayerState const& agent = scene.world.agents[i];
        SCOPED_TRACE(agent.spawn.agent_id);
        EXPECT_EQ(rows[i].line_position,
                  ui::shootoutLinePosition(match.shootout_lines, agent.spawn.team_id,
                                           agent.spawn.agent_id));
        // The acceptance relation: 1-based place by ascending id on teams 1 and 2, else 0.
        std::uint8_t const team = agent.spawn.team_id;
        if (team == 1 || team == 2) {
            std::vector<std::uint64_t> const ids = idsOnTeam(scene.world, team);
            auto const place =
                std::find(ids.begin(), ids.end(), agent.spawn.agent_id) - ids.begin();
            EXPECT_EQ(rows[i].line_position, place + 1);
        } else {
            EXPECT_EQ(rows[i].line_position, 0);
        }
    }
    for (std::size_t i = scene.world.agents.size(); i < rows.size(); ++i) {
        EXPECT_FALSE(rows[i].present);
        EXPECT_EQ(rows[i].line_position, 0);
    }
}

std::size_t digitsOf(std::int64_t value) { return std::to_string(value).size(); }

TEST(SceneScoreRowsTest, TheLargeBoardsRowsCarryWideNumbersAndLongAbsentNames) {
    ParsedScene const scene =
        mixedScene({"--match", "--match-mode", "ctf", "--scoreboard", "--scoreboard-large"});
    std::vector<ScoreRow> const rows = sceneScoreRows(scene.script, scene.world, {});
    ASSERT_GT(rows.size(), scene.world.agents.size());
    std::set<std::int64_t> agent_scores;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        SCOPED_TRACE(i);
        ScoreRow const& row = rows[i];
        EXPECT_EQ(digitsOf(row.kills), 3U);
        EXPECT_EQ(digitsOf(row.deaths), 3U);
        EXPECT_EQ(digitsOf(row.damage_dealt), 6U);
        EXPECT_EQ(digitsOf(row.damage_taken), 6U);
        EXPECT_EQ(digitsOf(row.score), 7U);
        for (std::int64_t const count :
             {row.captures, row.returns, row.counts.midairs, row.counts.assists,
              row.counts.capture_assists, row.counts.grabs, row.counts.carrier_kills,
              row.counts.carrier_assists, row.counts.spotted_carriers}) {
            EXPECT_GE(digitsOf(count), 2U);
            EXPECT_LE(digitsOf(count), 3U);
        }
        EXPECT_EQ(row.role, PlayerRole::k_on_flag);
        if (row.present) agent_scores.insert(row.score);
        if (!row.present) EXPECT_EQ(row.name.size(), k_scene_name_max_bytes);
    }
    EXPECT_EQ(agent_scores.size(), scene.world.agents.size());
}

TEST(SceneScoreRowsTest, TheLargeBoardsRowsHaveNoRoleInAModeWithoutRoles) {
    ParsedScene const scene =
        mixedScene({"--match", "--match-mode", "tdm", "--scoreboard", "--scoreboard-large"});
    std::vector<ScoreRow> const rows = sceneScoreRows(scene.script, scene.world, {});
    ASSERT_FALSE(rows.empty());
    for (ScoreRow const& row : rows) EXPECT_FALSE(row.role.has_value());
}

TEST(SceneScoreRowsTest, TheTabBoardsRowsCarryNoNumberButTheScoreAndNoRole) {
    ParsedScene const scene = mixedScene({"--match", "--match-mode", "ctf", "--scoreboard"});
    std::vector<ScoreRow> const rows = sceneScoreRows(scene.script, scene.world, {});
    ASSERT_FALSE(rows.empty());
    for (ScoreRow const& row : rows) {
        EXPECT_EQ(row.kills + row.deaths + row.damage_dealt + row.damage_taken, 0);
        EXPECT_EQ(row.captures + row.returns, 0);
        EXPECT_TRUE(row.counts == MatchCounts{});
        EXPECT_FALSE(row.role.has_value());
    }
}

TEST(SceneScoreRowsTest, TheOneArgumentFormIsTheDefaultScriptWithEmptyLines) {
    ParsedScene const scene =
        parsedScene({"--name", "Ego One", "--agent", "team=2,x=2000,y=0,name=Two,suit=heavy",
                     "--agent", "team=1,x=4000,y=0"});
    std::vector<ScoreRow> const one = sceneScoreRows(scene.world);
    std::vector<ScoreRow> const three = sceneScoreRows(SceneScript{}, scene.world, {});
    ASSERT_EQ(one.size(), three.size());
    for (std::size_t i = 0; i < one.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(one[i].name, three[i].name);
        EXPECT_EQ(one[i].team_id, three[i].team_id);
        EXPECT_EQ(one[i].score, three[i].score);
        EXPECT_EQ(one[i].present, three[i].present);
        EXPECT_EQ(one[i].line_position, 0);
        EXPECT_EQ(three[i].line_position, 0);
    }
}

TEST(SceneDeathPromptTest, ReadyAndTimedReadTheTimerTextOfTheirInputs) {
    GameConfig const config;
    DeathPromptView const ready =
        sceneDeathPrompt(SceneDeathPrompt{.ready = true}, false, config, 1280, 720, 0);
    EXPECT_EQ(ready.timer_text, app::deathPromptTimerText(0 * ns, true));

    DeathPromptView const timed =
        sceneDeathPrompt(SceneDeathPrompt{.hold_left_ms = 2400}, false, config, 1280, 720, 0);
    EXPECT_EQ(timed.timer_text, app::deathPromptTimerText(2'400'000'000 * ns, false));
    EXPECT_NE(timed.timer_text, ready.timer_text);
}

TEST(SceneDeathPromptTest, TheKeysAreTheBindingsLabels) {
    GameConfig config;
    config.bind_respawn = GameConfig::Binding{"F5", ""};
    DeathPromptView const view = sceneDeathPrompt(SceneDeathPrompt{}, false, config, 1280, 720, 0);
    EXPECT_EQ(view.respawn_key, app::bindingKeyLabel(config.bind_respawn));
    EXPECT_EQ(view.map_key, app::bindingKeyLabel(config.bind_map));
}

TEST(SceneDeathPromptTest, WithoutBlinkItIsVisibleAtEveryTime) {
    GameConfig const config;
    for (int half_period = 0; half_period < 4; ++half_period) {
        std::int64_t const now = half_period * app::k_death_prompt_blink_half_period_ns;
        EXPECT_TRUE(sceneDeathPrompt(SceneDeathPrompt{}, false, config, 1280, 720, now).visible);
    }
}

TEST(SceneDeathPromptTest, BlinkDiffersAcrossConsecutiveHalfPeriods) {
    GameConfig const config;
    std::int64_t const half = app::k_death_prompt_blink_half_period_ns;
    for (int period = 0; period < 3; ++period) {
        bool const first =
            sceneDeathPrompt(SceneDeathPrompt{}, true, config, 1280, 720, period * half).visible;
        bool const next =
            sceneDeathPrompt(SceneDeathPrompt{}, true, config, 1280, 720, (period + 1) * half)
                .visible;
        EXPECT_NE(first, next) << period;
        EXPECT_EQ(first, app::deathPromptVisible(true, period * half));
    }
}

TEST(SceneDeathPromptTest, TheRectIsTheSpawnButtonRect) {
    for (auto const [width, height] : {std::pair{1280, 720}, std::pair{1920, 1080}}) {
        app::ScreenRect const rect = app::spawnButtonRect(width, height);
        DeathPromptView const view =
            sceneDeathPrompt(SceneDeathPrompt{}, false, GameConfig{}, width, height, 0);
        EXPECT_FLOAT_EQ(view.x, rect.x);
        EXPECT_FLOAT_EQ(view.y, rect.y);
        EXPECT_FLOAT_EQ(view.width, rect.width);
        EXPECT_FLOAT_EQ(view.height, rect.height);
    }
}

TEST(SceneLiveProfileTest, CarriesTheName) {
    std::shared_ptr<profile::LiveProfile const> const a = sceneLiveProfile("main");
    ASSERT_NE(a, nullptr);
    EXPECT_EQ(a->summary.thread_name, "main");
    EXPECT_EQ(sceneLiveProfile("session")->summary.thread_name, "session");
}

}  // namespace
}  // namespace unbound::tools
