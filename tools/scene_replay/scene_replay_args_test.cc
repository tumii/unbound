/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/scene_replay/scene_replay_args.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/ui/voice_menu.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/file_kinds.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/rule_settings.hpp"
#include "unbound/game/voice_line.hpp"

// parseSceneReplayArgs: the bridge's options, the scene grammar beneath them and the refusals.
namespace unbound::tools {
namespace {

using Args = std::vector<std::string_view>;

// A valid two-agent ctf scene: the ego on team 1, one agent on team 2.
Args base() {
    return {"--out",   "out/scene.replay.ubd",         "--map", "t2_katabatic", "--ego-team", "1",
            "--agent", "suit=medium,team=2,x=6000,y=0"};
}

Args with(Args args, Args const& extra) {
    args.insert(args.end(), extra.begin(), extra.end());
    return args;
}

std::string errorOf(Args const& args) {
    auto const result = parseSceneReplayArgs(args);
    if (std::holds_alternative<std::string>(result)) return std::get<std::string>(result);
    return "<parsed>";
}

SceneReplayArgs parsed(Args const& args) {
    auto const result = parseSceneReplayArgs(args);
    if (auto const* error = std::get_if<std::string>(&result)) {
        ADD_FAILURE() << "unexpected error: " << *error;
        return {};
    }
    return std::get<SceneReplayArgs>(result);
}

TEST(ParseSceneReplayArgs, ValidSceneParses) {
    SceneReplayArgs const args = parsed(base());
    EXPECT_EQ(args.script.out_dir, "out/scene.replay.ubd");
    EXPECT_EQ(args.script.map_name, "t2_katabatic");
    EXPECT_EQ(args.script.agents.size(), 2U);
}

TEST(ParseSceneReplayArgs, DefaultModeIsCtfAndNoViewer) {
    SceneReplayArgs const args = parsed(base());
    EXPECT_EQ(args.options.mode, ModeKind::k_ctf);
    EXPECT_FALSE(args.options.viewer.has_value());
}

// Error 1.
TEST(ParseSceneReplayArgs, ModeOrViewerAsLastArgumentNeedsAValue) {
    EXPECT_EQ(errorOf(with(base(), {"--mode"})), "--mode needs a value");
    EXPECT_EQ(errorOf(with(base(), {"--viewer"})), "--viewer needs a value");
}

// Error 2.
TEST(ParseSceneReplayArgs, SceneGrammarErrorsPassUnchanged) {
    EXPECT_EQ(errorOf({"--map", "t2_katabatic"}), "--out is required");
}

// Error 3.
TEST(ParseSceneReplayArgs, UnsupportedModeIsRefused) {
    EXPECT_EQ(errorOf(with(base(), {"--mode", "nope"})), "unsupported --mode 'nope'");
    EXPECT_EQ(errorOf(with(base(), {"--mode", "CTF"})), "unsupported --mode 'CTF'");
}

// Error 4.
TEST(ParseSceneReplayArgs, MapMustBeACatalogueStem) {
    std::string const want = "--map must be a catalogue map stem";
    EXPECT_EQ(errorOf({"--out", "a.replay.ubd"}), want);
    EXPECT_EQ(errorOf({"--out", "a.replay.ubd", "--map", "flat"}), want);
    EXPECT_EQ(errorOf({"--out", "a.replay.ubd", "--map", "maps/t2_katabatic.map.ubd"}), want);
}

// Error 5, one case per staged thing, in the documented order of names.
TEST(ParseSceneReplayArgs, StagedThingsAreRefusedByName) {
    struct Case {
        Args extra;
        std::string name;
    };
    std::vector<Case> const cases = {
        {{"--flags"}, "--flags"},
        {{"--flags", "--flag-dropped"}, "--flags"},
        {{"--flag-dropped"}, "--flag-dropped"},
        {{"--flag-ahead", "3000"}, "--flag-ahead"},
        {{"--zone-owner", "1"}, "--zone-owner"},
        {{"--zone-owner", "0"}, "--zone-owner"},
        {{"--zone-owner", "1", "--flag-ahead", "3000"}, "--flag-ahead"},
        {{"--box", "3000", "--zone-owner", "1"}, "--zone-owner"},
        {{"--box", "3000"}, "--box"},
        {{"--pole", "5000"}, "--pole"},
        {{"--structure", "box:0,3000,0,500,500,500"}, "--structure"},
        {{"--rubber-patch", "0,3000,0"}, "--rubber-patch"},
        {{"--deployables"}, "--deployables"},
        {{"--match"}, "--match"},
        {{"--verify-determinism"}, "--verify-determinism"},
    };
    for (Case const& c : cases) {
        EXPECT_EQ(errorOf(with(base(), c.extra)), "scene_replay does not take " + c.name)
            << c.extra.front();
    }
}

TEST(ParseSceneReplayArgs, AgentCarryingAnEnemyFlagIsAccepted) {
    EXPECT_EQ(errorOf({"--out", "a.replay.ubd", "--map", "t2_katabatic", "--ego-team", "1",
                       "--agent", "suit=medium,team=2,x=6000,y=0,flag=1"}),
              "<parsed>");
}

TEST(ParseSceneReplayArgs, FirstStagedThingInDocumentedOrderWins) {
    EXPECT_EQ(errorOf(with(base(), {"--verify-determinism", "--box", "3000"})),
              "scene_replay does not take --box");
}

// Error 6.
TEST(ParseSceneReplayArgs, OutMustEndInUbreplay) {
    EXPECT_EQ(errorOf({"--out", "out/scene.replay", "--map", "t2_katabatic"}),
              "--out must end in .replay.ubd");
}

TEST(ParseSceneReplayArgs, AnOutEndingInTheReplaySuffixParses) {
    std::string const out = "out/scene" + std::string(k_replay_file_suffix);
    Args args = base();
    args[1] = out;
    EXPECT_EQ(parsed(args).script.out_dir, out);
}

TEST(ParseSceneReplayArgs, AnOldUbreplayOutIsRefusedNamingTheReplaySuffix) {
    Args args = base();
    args[1] = "out/scene.ubreplay";
    EXPECT_EQ(errorOf(args), "--out must end in " + std::string(k_replay_file_suffix));
}

// Error 7 and its boundary.
TEST(ParseSceneReplayArgs, TeamBoundaryFollowsTheModesTeamCount) {
    Args const ctf2 = {"--out",        "a.replay.ubd", "--map",
                       "t2_katabatic", "--agent",      "team=2,x=6000"};
    EXPECT_EQ(errorOf(ctf2), "<parsed>");
    Args const ctf3 = {"--out",        "a.replay.ubd", "--map",
                       "t2_katabatic", "--agent",      "team=3,x=6000"};
    EXPECT_EQ(errorOf(ctf3), "agent 1: team 3 is beyond ctf's 2 teams");
    EXPECT_EQ(errorOf(with(ctf2, {"--mode", "ffa"})), "agent 0: team 1 is beyond ffa's 0 teams");
}

TEST(ParseSceneReplayArgs, TeamOneIsRefusedInTeamlessModes) {
    // The ego defaults to team 1; it is put on team 0 so agent 1 is the one tested.
    Args const team1 = {"--out", "a.replay.ubd", "--map",        "t2_katabatic", "--ego-team",
                        "0",     "--agent",      "team=1,x=6000"};
    EXPECT_EQ(errorOf(with(team1, {"--mode", "ffa"})), "agent 1: team 1 is beyond ffa's 0 teams");
    EXPECT_EQ(errorOf(with(team1, {"--mode", "roam"})), "agent 1: team 1 is beyond roam's 0 teams");
}

TEST(ParseSceneReplayArgs, LowestOffendingAgentIndexIsNamed) {
    EXPECT_EQ(errorOf({"--out", "a.replay.ubd", "--map", "t2_katabatic", "--ego-team", "4",
                       "--agent", "team=3,x=6000"}),
              "agent 0: team 4 is beyond ctf's 2 teams");
}

// Error 8 and its boundaries (two agents: indices 0 and 1).
TEST(ParseSceneReplayArgs, ViewerBoundaries) {
    EXPECT_EQ(parsed(with(base(), {"--viewer", "0"})).options.viewer, 0);
    EXPECT_EQ(parsed(with(base(), {"--viewer", "1"})).options.viewer, 1);
    EXPECT_EQ(errorOf(with(base(), {"--viewer", "2"})), "invalid --viewer '2'");
    EXPECT_EQ(errorOf(with(base(), {"--viewer", "-1"})), "invalid --viewer '-1'");
    EXPECT_EQ(errorOf(with(base(), {"--viewer", "x"})), "invalid --viewer 'x'");
}

TEST(ParseSceneReplayArgs, ModeAndViewerAreTakenOutAnywhere) {
    Args const args = {"--viewer",   "1",   "--out",   "out/scene.replay.ubd",
                       "--mode",     "tdm", "--map",   "t2_katabatic",
                       "--ego-team", "1",   "--agent", "suit=medium,team=2,x=6000,y=0"};
    SceneReplayArgs const got = parsed(args);
    EXPECT_EQ(got.options.mode, ModeKind::k_tdm);
    EXPECT_EQ(got.options.viewer, 1);
    EXPECT_EQ(got.script.map_name, "t2_katabatic");
    EXPECT_EQ(got.script.agents.size(), 2U);
}

TEST(ParseSceneReplayArgs, ModeBetweenAFlagAndItsSceneNeighbours) {
    Args const args = {"--out",      "out/scene.replay.ubd",
                       "--map",      "t2_katabatic",
                       "--ego-team", "1",
                       "--mode",     "ffa",
                       "--mode",     "tdm",
                       "--agent",    "team=2,x=6000"};
    EXPECT_EQ(parsed(args).options.mode, ModeKind::k_tdm);
}

TEST(ParseSceneReplayArgs, RepeatedModeLastWins) {
    EXPECT_EQ(parsed(with(base(), {"--mode", "roam", "--mode", "tdm"})).options.mode,
              ModeKind::k_tdm);
    EXPECT_EQ(parsed(with(base(), {"--viewer", "0", "--viewer", "1"})).options.viewer, 1);
}

TEST(ParseSceneReplayArgs, EveryModeNameIsAccepted) {
    Args const teamless = {"--out", "a.replay.ubd", "--map", "t2_katabatic", "--ego-team",
                           "0",     "--agent",      "x=6000"};
    EXPECT_EQ(parsed(with(teamless, {"--mode", "roam"})).options.mode, ModeKind::k_roam);
    EXPECT_EQ(parsed(with(teamless, {"--mode", "ffa"})).options.mode, ModeKind::k_ffa);
    EXPECT_EQ(parsed(with(teamless, {"--mode", "tdm"})).options.mode, ModeKind::k_tdm);
    EXPECT_EQ(parsed(with(teamless, {"--mode", "ctf"})).options.mode, ModeKind::k_ctf);
}

TEST(ParseSceneReplayArgs, RenderOnlyFlagChangesNoOption) {
    SceneReplayArgs const plain = parsed(with(base(), {"--viewer", "1"}));
    SceneReplayArgs const camera = parsed(with(base(), {"--viewer", "1", "--camera", "side"}));
    EXPECT_EQ(camera.options.mode, plain.options.mode);
    EXPECT_EQ(camera.options.viewer, plain.options.viewer);
}

// -- --team-score, --clock-left and carried flags (steps 1, 9, 10, 11) ----------------------

// base() in `mode`: two teams in ctf and tdm.
Args inMode(ModeKind mode, Args const& extra = {}) {
    return with(with(base(), {"--mode", modeName(mode)}), extra);
}

// A scene with every agent on team 0, for the teamless modes.
Args teamless(ModeKind mode, Args const& extra = {}) {
    return with({"--out", "a.replay.ubd", "--map", "t2_katabatic", "--ego-team", "0", "--agent",
                 "x=6000", "--mode", modeName(mode)},
                extra);
}

// The documented score range of `mode`: 1..limit for k_lives, else 0..limit - 1.
std::int64_t scoreLo(ModeKind mode) {
    return rulesFor(mode).scoring == ScoringKind::k_lives ? 1 : 0;
}
std::int64_t scoreHi(ModeKind mode) {
    ModeRules const rules = rulesFor(mode);
    return rules.scoring == ScoringKind::k_lives ? std::int64_t{rules.score_limit}
                                                 : std::int64_t{rules.score_limit} - 1;
}

std::string outsideError(ModeKind mode, std::int64_t team, std::int64_t value) {
    return "--team-score " + std::to_string(team) + "=" + std::to_string(value) + " is outside " +
           std::to_string(scoreLo(mode)) + ".." + std::to_string(scoreHi(mode)) + " for " +
           std::string(modeName(mode));
}

TEST(ParseSceneReplayArgs, NoStagingLeavesScoresAndClockUnset) {
    SceneReplayArgs const args = parsed(base());
    for (auto const& score : args.options.team_scores) EXPECT_FALSE(score.has_value());
    EXPECT_EQ(args.options.clock_left_s, 0);
}

// Error 1 for the two new options.
TEST(ParseSceneReplayArgs, TeamScoreOrClockLeftAsLastArgumentNeedsAValue) {
    EXPECT_EQ(errorOf(with(base(), {"--team-score"})), "--team-score needs a value");
    EXPECT_EQ(errorOf(with(base(), {"--clock-left"})), "--clock-left needs a value");
}

TEST(ParseSceneReplayArgs, TeamScoreSetsThatTeamOnly) {
    SceneReplayArgs const args = parsed(with(base(), {"--team-score", "1=4"}));
    EXPECT_EQ(args.options.team_scores[1], std::optional<std::int64_t>(4));
    for (std::size_t t = 0; t < args.options.team_scores.size(); ++t) {
        if (t != 1) EXPECT_FALSE(args.options.team_scores[t].has_value()) << t;
    }
}

TEST(ParseSceneReplayArgs, TeamScoreAndClockLeftAreTakenOutAnywhere) {
    Args const args = {"--team-score", "2=1", "--out",   "out/scene.replay.ubd",
                       "--clock-left", "20",  "--map",   "t2_katabatic",
                       "--ego-team",   "1",   "--agent", "suit=medium,team=2,x=6000",
                       "--team-score", "1=3"};
    SceneReplayArgs const got = parsed(args);
    EXPECT_EQ(got.options.team_scores[1], std::optional<std::int64_t>(3));
    EXPECT_EQ(got.options.team_scores[2], std::optional<std::int64_t>(1));
    EXPECT_EQ(got.options.clock_left_s, 20);
    EXPECT_EQ(got.script.agents.size(), 2U);
}

TEST(ParseSceneReplayArgs, MalformedTeamScoreIsRefused) {
    for (std::string_view const v : {"1=", "=4", "x=4", "1=x", "14", "1=4=4", ""}) {
        EXPECT_EQ(errorOf(with(base(), {"--team-score", v})),
                  "invalid --team-score '" + std::string(v) + "'")
            << v;
    }
}

TEST(ParseSceneReplayArgs, TeamScoreTeamMustBeOneToTheModesTeamCount) {
    for (ModeKind const mode : {ModeKind::k_ctf, ModeKind::k_tdm}) {
        int const n = rulesFor(mode).team_count;
        std::string const name(modeName(mode));
        std::string const lo = std::to_string(scoreLo(mode));
        std::string const zero = "0=" + lo;
        EXPECT_EQ(errorOf(inMode(mode, {"--team-score", zero})),
                  "--team-score: team 0 is beyond " + name + "'s " + std::to_string(n) + " teams");
        std::string const one = "1=" + lo;
        EXPECT_EQ(errorOf(inMode(mode, {"--team-score", one})), "<parsed>") << name;
        std::string const last = std::to_string(n) + "=" + lo;
        EXPECT_EQ(errorOf(inMode(mode, {"--team-score", last})), "<parsed>") << name;
        std::string const beyond = std::to_string(n + 1) + "=" + lo;
        EXPECT_EQ(errorOf(inMode(mode, {"--team-score", beyond})),
                  "--team-score: team " + std::to_string(n + 1) + " is beyond " + name + "'s " +
                      std::to_string(n) + " teams");
    }
}

TEST(ParseSceneReplayArgs, CtfScoreRangeIsZeroToBelowTheLimit) {
    ModeKind const mode = ModeKind::k_ctf;
    std::int64_t const limit = rulesFor(mode).score_limit;
    ASSERT_NE(rulesFor(mode).scoring, ScoringKind::k_lives);
    for (std::int64_t const v : {std::int64_t{0}, limit - 1}) {
        std::string const arg = "1=" + std::to_string(v);
        EXPECT_EQ(parsed(inMode(mode, {"--team-score", arg})).options.team_scores[1],
                  std::optional<std::int64_t>(v));
    }
    std::string const at_limit = "1=" + std::to_string(limit);
    EXPECT_EQ(errorOf(inMode(mode, {"--team-score", at_limit})), outsideError(mode, 1, limit));
}

TEST(ParseSceneReplayArgs, TdmLivesRangeIsOneToTheLimit) {
    ModeKind const mode = ModeKind::k_tdm;
    std::int64_t const limit = rulesFor(mode).score_limit;
    ASSERT_EQ(rulesFor(mode).scoring, ScoringKind::k_lives);
    EXPECT_EQ(errorOf(inMode(mode, {"--team-score", "2=0"})), outsideError(mode, 2, 0));
    for (std::int64_t const v : {std::int64_t{1}, limit}) {
        std::string const arg = "2=" + std::to_string(v);
        EXPECT_EQ(parsed(inMode(mode, {"--team-score", arg})).options.team_scores[2],
                  std::optional<std::int64_t>(v));
    }
    std::string const above = "2=" + std::to_string(limit + 1);
    EXPECT_EQ(errorOf(inMode(mode, {"--team-score", above})), outsideError(mode, 2, limit + 1));
}

TEST(ParseSceneReplayArgs, RepeatedTeamScoreLastPerTeamWins) {
    SceneReplayArgs const args =
        parsed(with(base(), {"--team-score", "1=1", "--team-score", "2=2", "--team-score", "1=3"}));
    EXPECT_EQ(args.options.team_scores[1], std::optional<std::int64_t>(3));
    EXPECT_EQ(args.options.team_scores[2], std::optional<std::int64_t>(2));
}

TEST(ParseSceneReplayArgs, FfaRefusesEveryTeamScore) {
    ModeKind const mode = ModeKind::k_ffa;
    ASSERT_EQ(rulesFor(mode).team_count, 0);
    EXPECT_EQ(errorOf(teamless(mode, {"--team-score", "1=1"})),
              "--team-score: team 1 is beyond ffa's 0 teams");
}

TEST(ParseSceneReplayArgs, ClockLeftAcceptsOneToTheTimeLimit) {
    for (ModeKind const mode : {ModeKind::k_ctf, ModeKind::k_tdm}) {
        std::int64_t const limit = rulesFor(mode).time_limit_s;
        ASSERT_GT(limit, 1) << modeName(mode);
        for (std::int64_t const v : {std::int64_t{1}, limit}) {
            std::string const arg = std::to_string(v);
            EXPECT_EQ(parsed(inMode(mode, {"--clock-left", arg})).options.clock_left_s, v)
                << modeName(mode);
        }
    }
}

TEST(ParseSceneReplayArgs, ClockLeftOutsideOneToTheTimeLimitIsRefused) {
    for (ModeKind const mode : {ModeKind::k_ctf, ModeKind::k_tdm}) {
        std::int64_t const limit = rulesFor(mode).time_limit_s;
        std::string const tail =
            " is outside 1.." + std::to_string(limit) + " for " + std::string(modeName(mode));
        EXPECT_EQ(errorOf(inMode(mode, {"--clock-left", "0"})), "--clock-left 0" + tail);
        std::string const above = std::to_string(limit + 1);
        EXPECT_EQ(errorOf(inMode(mode, {"--clock-left", above})), "--clock-left " + above + tail);
    }
}

TEST(ParseSceneReplayArgs, NonIntegerClockLeftIsRefused) {
    for (std::string_view const v : {"x", "1.5", ""}) {
        EXPECT_EQ(errorOf(with(base(), {"--clock-left", v})),
                  "invalid --clock-left '" + std::string(v) + "'")
            << v;
    }
}

TEST(ParseSceneReplayArgs, RepeatedClockLeftLastWins) {
    EXPECT_EQ(
        parsed(with(base(), {"--clock-left", "5", "--clock-left", "20"})).options.clock_left_s, 20);
}

TEST(ParseSceneReplayArgs, RoamRefusesTheClock) {
    ASSERT_EQ(rulesFor(ModeKind::k_roam).time_limit_s, 0U);
    EXPECT_EQ(errorOf(teamless(ModeKind::k_roam, {"--clock-left", "1"})),
              "--clock-left: roam has no live clock");
}

TEST(ParseSceneReplayArgs, AgentCarryingItsOwnTeamsFlagIsRefused) {
    EXPECT_EQ(errorOf({"--out", "a.replay.ubd", "--map", "t2_katabatic", "--ego-team", "1",
                       "--agent", "team=2,x=6000,flag=2"}),
              "agent 1: cannot carry its own team's flag");
    EXPECT_EQ(errorOf(with(base(), {"--ego-flag", "1"})),
              "agent 0: cannot carry its own team's flag");
}

TEST(ParseSceneReplayArgs, EgoFlagOfTheEnemyTeamIsAcceptedIntoFlagTeam) {
    EXPECT_EQ(parsed(with(base(), {"--ego-flag", "2"})).script.agents[0].flag_team, 2);
}

TEST(ParseSceneReplayArgs, SecondCarrierOfTheSameFlagIsRefused) {
    Args const args = {"--out",   "a.replay.ubd", "--map", "t2_katabatic", "--ego-team",
                       "1",       "--ego-flag",   "2",     "--agent",      "team=1,x=3000,flag=2",
                       "--agent", "team=2,x=6000"};
    EXPECT_EQ(errorOf(args), "agent 1: team 2's flag is already carried by agent 0");
}

TEST(ParseSceneReplayArgs, FlagTeamBeyondTheModesTeamCountIsRefused) {
    int const teams = rulesFor(ModeKind::k_ctf).team_count;
    std::string const beyond = std::to_string(teams + 1);
    EXPECT_EQ(
        errorOf(with(base(), {"--ego-flag", beyond})),
        "agent 0: flag team " + beyond + " is beyond ctf's " + std::to_string(teams) + " teams");
}

TEST(ParseSceneReplayArgs, TeamlessModesRefuseEveryCarry) {
    EXPECT_EQ(errorOf(teamless(ModeKind::k_ffa, {"--ego-flag", "1"})),
              "agent 0: flag team 1 is beyond ffa's 0 teams");
    EXPECT_EQ(errorOf(teamless(ModeKind::k_roam, {"--ego-flag", "1"})),
              "agent 0: flag team 1 is beyond roam's 0 teams");
}

TEST(ParseSceneReplayArgs, ArmorAndEnergyPassThroughTheSceneGrammar) {
    SceneReplayArgs const args = parsed(with(base(), {"--armor", "40", "--energy", "0"}));
    EXPECT_EQ(args.script.agents[0].armor_pct, 40);
    EXPECT_EQ(args.script.agents[0].energy_pct, 0);
    EXPECT_EQ(errorOf(with(base(), {"--armor", "0"})), "invalid --armor '0'");
}

// -- --route-agent: error 1, check 12, check 13 ----------------------------------------------

TEST(ParseSceneReplayArgs, RouteAgentAsLastArgumentNeedsAValue) {
    EXPECT_EQ(errorOf(with(base(), {"--route-agent"})), "--route-agent needs a value");
}

TEST(ParseSceneReplayArgs, RouteAgentIndexAndFileAreKept) {
    SceneReplayArgs const args = parsed(with(base(), {"--route-agent", "1=routes/x.json"}));
    ASSERT_EQ(args.options.route_agents.size(), 1U);
    EXPECT_EQ(args.options.route_agents[0], (SceneRouteAgentArg{1, "routes/x.json"}));

    SceneReplayArgs const ego = parsed(with(base(), {"--route-agent", "0=a"}));
    EXPECT_EQ(ego.options.route_agents, (std::vector<SceneRouteAgentArg>{{0, "a"}}));
}

TEST(ParseSceneReplayArgs, NoRouteAgentByDefault) {
    EXPECT_TRUE(parsed(base()).options.route_agents.empty());
}

TEST(ParseSceneReplayArgs, RouteAgentsAreKeptInArgvOrder) {
    SceneReplayArgs const args =
        parsed(with(base(), {"--route-agent", "1=b.json", "--route-agent", "0=a.json"}));
    EXPECT_EQ(args.options.route_agents,
              (std::vector<SceneRouteAgentArg>{{1, "b.json"}, {0, "a.json"}}));
}

TEST(ParseSceneReplayArgs, MalformedRouteAgentIsInvalid) {
    for (std::string_view const v : {"=a", "1=", "x=a", "1", "1a=a"}) {
        EXPECT_EQ(errorOf(with(base(), {"--route-agent", v})),
                  "invalid --route-agent '" + std::string(v) + "'")
            << v;
    }
}

// "-1" is a decimal integer outside [0, agents.size()).
TEST(ParseSceneReplayArgs, NegativeRouteAgentIndexIsRefused) {
    EXPECT_EQ(errorOf(with(base(), {"--route-agent", "-1=a"})), "--route-agent: no agent -1");
}

TEST(ParseSceneReplayArgs, RouteAgentIndexMustBeBelowTheAgentCount) {
    // base() has two agents: index 1 is the last one, 2 is one past it.
    EXPECT_EQ(errorOf(with(base(), {"--route-agent", "1=a"})), "<parsed>");
    EXPECT_EQ(errorOf(with(base(), {"--route-agent", "2=a"})), "--route-agent: no agent 2");
}

TEST(ParseSceneReplayArgs, RepeatedRouteAgentIndexIsRefused) {
    EXPECT_EQ(errorOf(with(base(), {"--route-agent", "1=a", "--route-agent", "1=b"})),
              "--route-agent: agent 1 already follows a route");
}

TEST(ParseSceneReplayArgs, RouteAgentChecksRunInArgvOrder) {
    EXPECT_EQ(errorOf(with(base(), {"--route-agent", "5=a", "--route-agent", "x"})),
              "--route-agent: no agent 5");
    EXPECT_EQ(errorOf(with(base(), {"--route-agent", "x", "--route-agent", "5=a"})),
              "invalid --route-agent 'x'");
}

TEST(ParseSceneReplayArgs, RouteAgentTakesNoDoActions) {
    EXPECT_EQ(errorOf(with(base(), {"--route-agent", "1=a", "--do", "1:move:l:500@0"})),
              "agent 1 follows a route and takes no --do actions");
    // An action of another agent is fine.
    EXPECT_EQ(errorOf(with(base(), {"--route-agent", "1=a", "--do", "0:move:l:500@0"})),
              "<parsed>");
}

TEST(ParseSceneReplayArgs, FirstDoActionOfARouteAgentNamesIt) {
    EXPECT_EQ(errorOf(with(base(), {"--route-agent", "0=a", "--route-agent", "1=b", "--do",
                                    "1:move:l:500@0,0:move:r:500@0"})),
              "agent 1 follows a route and takes no --do actions");
}

TEST(ParseSceneReplayArgs, RouteAgentCannotStartWithAFlag) {
    EXPECT_EQ(errorOf({"--out", "a.replay.ubd", "--map", "t2_katabatic", "--ego-team", "1",
                       "--agent", "suit=medium,team=2,x=6000,y=0,flag=1", "--route-agent", "1=a"}),
              "agent 1 follows a route and cannot start with a flag");
}

TEST(ParseSceneReplayArgs, DoActionIsReportedBeforeAFlag) {
    EXPECT_EQ(errorOf({"--out", "a.replay.ubd", "--map", "t2_katabatic", "--ego-team", "1",
                       "--agent", "suit=medium,team=2,x=6000,y=0,flag=1", "--route-agent", "1=a",
                       "--do", "1:move:l:500@0"}),
              "agent 1 follows a route and takes no --do actions");
}

TEST(ParseSceneReplayArgs, EarlierCheckWinsOverRouteAgentChecks) {
    EXPECT_EQ(errorOf(with(base(), {"--mode", "nope", "--route-agent", "9=a"})),
              "unsupported --mode 'nope'");
    EXPECT_EQ(errorOf(with(base(), {"--route-agent", "x", "--mode", "nope"})),
              "unsupported --mode 'nope'");
}

TEST(ParseSceneReplayArgs, RouteAgentIsTakenOutWhereverItStands) {
    SceneReplayArgs const args =
        parsed({"--route-agent", "1=a.json", "--out", "out/s.replay.ubd", "--map", "t2_katabatic",
                "--ego-team", "1", "--agent", "suit=medium,team=2,x=6000,y=0"});
    EXPECT_EQ(args.options.route_agents, (std::vector<SceneRouteAgentArg>{{1, "a.json"}}));
    EXPECT_EQ(args.script.agents.size(), 2U);
}
// -- Presets, --role, --speed, --stats, --merc-flag: errors 1, 3, 14 to 17 -----------------------

// A valid two-agent teamless scene (ego and agent 1 on team 0) in `mode`.
Args teamless(std::string_view mode) {
    return {"--out",      "out/scene.replay.ubd",
            "--map",      "t2_katabatic",
            "--ego-team", "0",
            "--mode",     mode,
            "--agent",    "suit=medium,team=0,x=6000,y=0"};
}

TEST(ParseSceneReplayArgs, NewFlagsAsLastArgumentNeedAValue) {
    for (std::string_view const flag : {"--role", "--speed", "--stats", "--merc-flag"}) {
        EXPECT_EQ(errorOf(with(base(), {flag})), std::string(flag) + " needs a value");
    }
}

TEST(ParseSceneReplayArgs, PresetModeSetsItsKindAndName) {
    SceneReplayArgs const rabbit = parsed(teamless("rabbit"));
    EXPECT_EQ(rabbit.options.mode, ModeKind::k_ffa);
    EXPECT_EQ(rabbit.options.preset, std::optional<std::string>("rabbit"));
    SceneReplayArgs const ftdm = parsed(with(base(), {"--mode", "ftdm"}));
    EXPECT_EQ(ftdm.options.mode, ModeKind::k_tdm);
    EXPECT_EQ(ftdm.options.preset, std::optional<std::string>("ftdm"));
}

TEST(ParseSceneReplayArgs, PlainModeSetsNoPresetAndNoStaging) {
    SceneReplayArgs const args = parsed(with(base(), {"--mode", "tdm"}));
    EXPECT_FALSE(args.options.preset.has_value());
    EXPECT_TRUE(args.options.roles.empty());
    EXPECT_TRUE(args.options.speeds_kmh.empty());
    EXPECT_TRUE(args.options.stats.empty());
    EXPECT_FALSE(args.options.merc_flag_agent.has_value());
}

TEST(ParseSceneReplayArgs, PresetNameIsMatchedExactly) {
    EXPECT_EQ(errorOf(with(base(), {"--mode", "Rabbit"})), "unsupported --mode 'Rabbit'");
}

TEST(ParseSceneReplayArgs, MessagesInAPresetNameThePreset) {
    EXPECT_EQ(errorOf(with(base(), {"--mode", "ftdm", "--agent", "suit=light,team=3,x=0,y=3000"})),
              "agent 2: team 3 is beyond ftdm's 2 teams");
    EXPECT_EQ(errorOf(with(base(), {"--mode", "ftdm", "--role", "1=capper"})),
              "--role: ftdm has no roles");
    EXPECT_EQ(errorOf(with(teamless("rabbit"), {"--stats", "1=3:1:900"})),
              "--stats: rabbit needs a banked score");
}

// Step 14.
TEST(ParseSceneReplayArgs, RoleIsKeptByAgent) {
    SceneReplayArgs const args =
        parsed(with(base(), {"--role", "1=capper", "--role", "0=on_flag"}));
    EXPECT_EQ(args.options.roles.at(1), PlayerRole::k_capper);
    EXPECT_EQ(args.options.roles.at(0), PlayerRole::k_on_flag);
}

TEST(ParseSceneReplayArgs, LastRoleForOneAgentWins) {
    SceneReplayArgs const args =
        parsed(with(base(), {"--role", "1=capper", "--role", "1=defense"}));
    ASSERT_EQ(args.options.roles.size(), 1U);
    EXPECT_EQ(args.options.roles.at(1), PlayerRole::k_defense);
}

TEST(ParseSceneReplayArgs, EveryRoleWordParses) {
    for (std::string_view const word : {"flex", "capper", "offense", "defense", "on_flag"}) {
        std::string const v = "1=" + std::string(word);
        EXPECT_EQ(errorOf(with(base(), {"--role", v})), "<parsed>") << word;
    }
}

TEST(ParseSceneReplayArgs, MalformedRoleIsInvalid) {
    for (std::string_view const v : {"1", "1=", "x=capper", "1=Capper", "1=medic", "=capper"}) {
        EXPECT_EQ(errorOf(with(base(), {"--role", v})), "invalid --role '" + std::string(v) + "'")
            << v;
    }
}

TEST(ParseSceneReplayArgs, RoleForAMissingAgentIsRefused) {
    EXPECT_EQ(errorOf(with(base(), {"--role", "2=capper"})), "--role: no agent 2");
    EXPECT_EQ(errorOf(with(base(), {"--role", "-1=capper"})), "--role: no agent -1");
}

TEST(ParseSceneReplayArgs, RoleInAModeWithoutRolesIsRefused) {
    EXPECT_EQ(errorOf(with(base(), {"--mode", "tdm", "--role", "1=capper"})),
              "--role: tdm has no roles");
}

TEST(ParseSceneReplayArgs, RoleNeedsANumberedTeam) {
    EXPECT_EQ(
        errorOf(with(base(), {"--agent", "suit=light,team=0,x=0,y=3000", "--role", "2=capper"})),
        "agent 2: a role needs a numbered team");
}

// Step 15.
TEST(ParseSceneReplayArgs, SpeedBoundariesZeroAndFourHundredAreAccepted) {
    SceneReplayArgs const args = parsed(with(base(), {"--speed", "0=0", "--speed", "1=400"}));
    EXPECT_EQ(args.options.speeds_kmh.at(0), 0);
    EXPECT_EQ(args.options.speeds_kmh.at(1), 400);
}

TEST(ParseSceneReplayArgs, SpeedOutsideItsRangeOrMalformedIsInvalid) {
    for (std::string_view const v : {"1=-1", "1=401", "1", "1=", "x=5", "1=5.5"}) {
        EXPECT_EQ(errorOf(with(base(), {"--speed", v})), "invalid --speed '" + std::string(v) + "'")
            << v;
    }
}

TEST(ParseSceneReplayArgs, LastSpeedForOneAgentWins) {
    SceneReplayArgs const args = parsed(with(base(), {"--speed", "1=100", "--speed", "1=250"}));
    ASSERT_EQ(args.options.speeds_kmh.size(), 1U);
    EXPECT_EQ(args.options.speeds_kmh.at(1), 250);
}

TEST(ParseSceneReplayArgs, SpeedForAMissingAgentIsRefused) {
    EXPECT_EQ(errorOf(with(base(), {"--speed", "2=100"})), "--speed: no agent 2");
}

TEST(ParseSceneReplayArgs, RouteAgentTakesNoSpeed) {
    EXPECT_EQ(errorOf(with(base(), {"--route-agent", "1=a", "--speed", "1=100"})),
              "agent 1 follows a route and takes no --speed");
}

// Step 16.
TEST(ParseSceneReplayArgs, StatsWithThreeFieldsInATeamMode) {
    SceneReplayArgs const args = parsed(with(base(), {"--stats", "1=9:4:2150"}));
    EXPECT_EQ(args.options.stats.at(1), (SceneStatsArg{9, 4, 2150, 0, 0, std::nullopt}));
}

TEST(ParseSceneReplayArgs, StatsWithABankedScoreInRabbit) {
    SceneReplayArgs const args = parsed(with(teamless("rabbit"), {"--stats", "1=3:1:900:120"}));
    EXPECT_EQ(args.options.stats.at(1), (SceneStatsArg{3, 1, 900, 0, 0, 120}));
}

TEST(ParseSceneReplayArgs, StatsWithTwoOrSevenFieldsIsInvalid) {
    for (std::string_view const v : {"1=9:4", "1=9:4:2150:1:2:3:4"}) {
        EXPECT_EQ(errorOf(with(base(), {"--stats", v})), "invalid --stats '" + std::string(v) + "'")
            << v;
    }
}

TEST(ParseSceneReplayArgs, StatsWithANegativeOrMalformedFieldIsInvalid) {
    for (std::string_view const v :
         {"1=-1:0:0", "1=0:-1:0", "1=0:0:-5", "1=a:0:0", "1", "x=1:2:3"}) {
        EXPECT_EQ(errorOf(with(base(), {"--stats", v})), "invalid --stats '" + std::string(v) + "'")
            << v;
    }
}

TEST(ParseSceneReplayArgs, LastStatsForOneAgentWins) {
    SceneReplayArgs const args = parsed(with(base(), {"--stats", "1=1:1:1", "--stats", "1=2:3:4"}));
    ASSERT_EQ(args.options.stats.size(), 1U);
    EXPECT_EQ(args.options.stats.at(1), (SceneStatsArg{2, 3, 4, 0, 0, std::nullopt}));
}

TEST(ParseSceneReplayArgs, FourFieldsInFfaLeaveTakenAndTopSpeedZero) {
    SceneReplayArgs const args = parsed(with(teamless("ffa"), {"--stats", "1=3:1:900:7"}));
    EXPECT_EQ(args.options.stats.at(1), (SceneStatsArg{3, 1, 900, 0, 0, 7}));
}

TEST(ParseSceneReplayArgs, FiveFieldsInATeamModeSetAllFiveWithoutBanked) {
    SceneReplayArgs const args = parsed(with(base(), {"--stats", "1=9:4:2150:1800:61000"}));
    EXPECT_EQ(args.options.stats.at(1), (SceneStatsArg{9, 4, 2150, 1800, 61000, std::nullopt}));
    SceneReplayArgs const ftdm = parsed(with(base(), {"--mode", "ftdm", "--stats", "1=1:2:3:4:5"}));
    EXPECT_EQ(ftdm.options.stats.at(1), (SceneStatsArg{1, 2, 3, 4, 5, std::nullopt}));
}

TEST(ParseSceneReplayArgs, SixFieldsInTeamlessKillsModesSetAllFiveAndBanked) {
    for (std::string_view const mode : {"ffa", "rabbit"}) {
        SceneReplayArgs const args =
            parsed(with(teamless(mode), {"--stats", "1=3:1:900:400:52000:12"}));
        EXPECT_EQ(args.options.stats.at(1), (SceneStatsArg{3, 1, 900, 400, 52000, 12})) << mode;
    }
}

TEST(ParseSceneReplayArgs, FiveFieldsInTeamlessKillsModesNeedABankedScore) {
    EXPECT_EQ(errorOf(with(teamless("ffa"), {"--stats", "1=3:1:900:4:5"})),
              "--stats: ffa needs a banked score");
    EXPECT_EQ(errorOf(with(teamless("rabbit"), {"--stats", "1=3:1:900:4:5"})),
              "--stats: rabbit needs a banked score");
}

TEST(ParseSceneReplayArgs, SixFieldsInATeamModeHaveNoBankedScore) {
    EXPECT_EQ(errorOf(with(base(), {"--mode", "tdm", "--stats", "1=3:1:900:4:5:6"})),
              "--stats: tdm has no banked score");
}

TEST(ParseSceneReplayArgs, EmptyOrNegativeFieldInTheLongFormsIsInvalid) {
    for (std::string_view const v : {"1=1:2:3::5", "1=1:2:3:4:", "1=1:2:3:-4:5", "1=1:2:3:4:-5"}) {
        EXPECT_EQ(errorOf(with(base(), {"--stats", v})), "invalid --stats '" + std::string(v) + "'")
            << v;
    }
    for (std::string_view const v : {"1=1:2:3:4:5:", "1=1:2:3:4:5:-1"}) {
        EXPECT_EQ(errorOf(with(teamless("ffa"), {"--stats", v})),
                  "invalid --stats '" + std::string(v) + "'")
            << v;
    }
}

TEST(ParseSceneReplayArgs, TopSpeedIsBoundedByInt32ButDamageTakenIsNot) {
    SceneReplayArgs const top = parsed(with(base(), {"--stats", "1=0:0:0:0:2147483647"}));
    EXPECT_EQ(top.options.stats.at(1).top_speed_mm_s, 2147483647);
    EXPECT_EQ(errorOf(with(base(), {"--stats", "1=0:0:0:0:2147483648"})),
              "invalid --stats '1=0:0:0:0:2147483648'");
    SceneReplayArgs const taken = parsed(with(base(), {"--stats", "1=0:0:0:2147483648:0"}));
    EXPECT_EQ(taken.options.stats.at(1).damage_taken, 2147483648LL);
}

TEST(ParseSceneReplayArgs, BankedScoreBoundariesHoldForTheSixFieldForm) {
    std::int64_t const limit = optionRules(parsed(teamless("rabbit")).options).score_limit;
    ASSERT_GT(limit, 0);
    std::string const top = "1=0:0:0:0:0:" + std::to_string(limit - 1);
    std::string const at = "1=0:0:0:0:0:" + std::to_string(limit);
    EXPECT_EQ(errorOf(with(teamless("rabbit"), {"--stats", top})), "<parsed>");
    EXPECT_EQ(errorOf(with(teamless("rabbit"), {"--stats", at})),
              "--stats " + at + " is outside 0.." + std::to_string(limit - 1) + " for rabbit");
}

TEST(ParseSceneReplayArgs, StatsForAMissingAgentIsRefused) {
    EXPECT_EQ(errorOf(with(base(), {"--stats", "2=1:1:1"})), "--stats: no agent 2");
}

TEST(ParseSceneReplayArgs, TeamlessKillsModesNeedABankedScore) {
    EXPECT_EQ(errorOf(with(teamless("ffa"), {"--stats", "1=3:1:900"})),
              "--stats: ffa needs a banked score");
    EXPECT_EQ(errorOf(with(teamless("rabbit"), {"--stats", "1=3:1:900"})),
              "--stats: rabbit needs a banked score");
}

TEST(ParseSceneReplayArgs, OtherModesHaveNoBankedScore) {
    EXPECT_EQ(errorOf(with(base(), {"--stats", "1=3:1:900:5"})),
              "--stats: ctf has no banked score");
    EXPECT_EQ(errorOf(with(base(), {"--mode", "ftdm", "--stats", "1=3:1:900:5"})),
              "--stats: ftdm has no banked score");
}

TEST(ParseSceneReplayArgs, BankedScoreBoundariesInRabbit) {
    std::int64_t const limit = optionRules(parsed(teamless("rabbit")).options).score_limit;
    ASSERT_GT(limit, 0);
    std::string const top = "1=0:0:0:" + std::to_string(limit - 1);
    std::string const at = "1=0:0:0:" + std::to_string(limit);
    EXPECT_EQ(errorOf(with(teamless("rabbit"), {"--stats", "1=0:0:0:0"})), "<parsed>");
    EXPECT_EQ(errorOf(with(teamless("rabbit"), {"--stats", top})), "<parsed>");
    EXPECT_EQ(errorOf(with(teamless("rabbit"), {"--stats", at})),
              "--stats " + at + " is outside 0.." + std::to_string(limit - 1) + " for rabbit");
    EXPECT_EQ(errorOf(with(teamless("rabbit"), {"--stats", "1=0:0:0:-1"})),
              "invalid --stats '1=0:0:0:-1'");
}

// Step 17.
TEST(ParseSceneReplayArgs, MercFlagIsKept) {
    SceneReplayArgs const args = parsed(with(teamless("rabbit"), {"--merc-flag", "1"}));
    EXPECT_EQ(args.options.merc_flag_agent, std::optional<int>(1));
}

TEST(ParseSceneReplayArgs, MalformedOrMissingMercFlagAgentIsInvalid) {
    for (std::string_view const v : {"x", "2", "-1", "1.0"}) {
        EXPECT_EQ(errorOf(with(teamless("rabbit"), {"--merc-flag", v})),
                  "invalid --merc-flag '" + std::string(v) + "'")
            << v;
    }
}

TEST(ParseSceneReplayArgs, MercFlagNeedsFlagScoring) {
    EXPECT_EQ(errorOf(with(teamless("ffa"), {"--merc-flag", "1"})),
              "--merc-flag: ffa has no MERC flag");
}

TEST(ParseSceneReplayArgs, MercFlagOnATeamFlagCarrierIsRefused) {
    // ftdm scores flag kills, so it has a MERC flag, and its teams can name a team flag.
    EXPECT_EQ(errorOf({"--out", "out/scene.replay.ubd", "--map", "t2_katabatic", "--ego-team", "1",
                       "--mode", "ftdm", "--agent", "suit=medium,team=2,x=6000,y=0,flag=1",
                       "--merc-flag", "1"}),
              "agent 1: carries a team flag already");
}

TEST(ParseSceneReplayArgs, RouteAgentCannotStartWithTheMercFlag) {
    EXPECT_EQ(errorOf(with(teamless("rabbit"), {"--route-agent", "1=a", "--merc-flag", "1"})),
              "agent 1 follows a route and cannot start with a flag");
}

TEST(ParseSceneReplayArgs, NewChecksRunInTheDocumentedOrder) {
    // 14 before 15 before 16 before 17, whatever the argv order.
    EXPECT_EQ(
        errorOf(with(base(), {"--merc-flag", "x", "--stats", "x", "--speed", "x", "--role", "x"})),
        "invalid --role 'x'");
    EXPECT_EQ(errorOf(with(base(), {"--merc-flag", "x", "--stats", "x", "--speed", "x"})),
              "invalid --speed 'x'");
    EXPECT_EQ(errorOf(with(base(), {"--merc-flag", "x", "--stats", "x"})), "invalid --stats 'x'");
}

// sceneVoiceCall and step 18 (--voice).
SceneReplayOptions capperOptions() { return parsed(with(base(), {"--role", "1=capper"})).options; }

// The call `path` resolves to says exactly that path back.
void expectSaysPath(SceneReplayOptions const& options, std::string_view path) {
    std::optional<VoiceCall> const call = sceneVoiceCall(options, 1, path);
    ASSERT_TRUE(call.has_value()) << path;
    EXPECT_EQ(ui::voiceMenuPath(*call), std::optional<std::string>(std::string(path))) << path;
}

TEST(SceneVoiceCall, BasicsAndGlobalLeavesResolveForAnyAgent) {
    SceneReplayOptions const options = parsed(base()).options;
    expectSaysPath(options, "VBS");
    expectSaysPath(options, "VGS");
}

TEST(SceneVoiceCall, CapperRoleLeafWithADigitResolvesUnderCapper) {
    SceneReplayOptions const options = capperOptions();
    expectSaysPath(options, "VR4");
    std::optional<VoiceCall> const call = sceneVoiceCall(options, 1, "VR4");
    ASSERT_TRUE(call.has_value());
    EXPECT_EQ(call->line, VoiceLineId::k_grab_time);
    EXPECT_EQ(call->time_step, 4);
}

TEST(SceneVoiceCall, CapperGrabRouteResolvesUnderCapper) {
    expectSaysPath(capperOptions(), "VRWS4");
}

TEST(SceneVoiceCall, MalformedOrUnavailablePathsAreNullopt) {
    SceneReplayOptions const capper = capperOptions();
    for (std::string_view const path : {"", "V", "X", "VW", "VBSX", "vbs", "Vbs"}) {
        EXPECT_EQ(sceneVoiceCall(capper, 1, path), std::nullopt) << "'" << path << "'";
    }
}

TEST(SceneVoiceCall, RoleLeafNeedsThatRole) {
    EXPECT_EQ(sceneVoiceCall(parsed(base()).options, 1, "VR4"), std::nullopt) << "flex";
    EXPECT_EQ(sceneVoiceCall(parsed(with(base(), {"--role", "1=offense"})).options, 1, "VR4"),
              std::nullopt)
        << "offense";
}

TEST(SceneVoiceCall, RoleLeafIsNulloptInAModeWithoutRoles) {
    SceneReplayOptions const options = parsed(with(base(), {"--mode", "tdm"})).options;
    ASSERT_FALSE(modeHasRoles(options.mode));
    EXPECT_EQ(sceneVoiceCall(options, 1, "VR4"), std::nullopt);
}

Args voiced(Args const& extra) { return with(base(), with({"--until", "500"}, extra)); }

TEST(ParseSceneReplayArgs, VoiceAsLastArgumentNeedsAValue) {
    EXPECT_EQ(errorOf(with(base(), {"--voice"})), "--voice needs a value");
}

TEST(ParseSceneReplayArgs, VoiceIsKeptWithItsResolvedCall) {
    SceneReplayArgs const args = parsed(voiced({"--voice", "1=VGS@500"}));
    ASSERT_EQ(args.options.voices.size(), 1U);
    SceneVoiceArg const& voice = args.options.voices[0];
    EXPECT_EQ(voice.agent, 1);
    EXPECT_EQ(voice.path, "VGS");
    EXPECT_EQ(voice.at_ms, 500);
    EXPECT_EQ(sceneVoiceCall(args.options, 1, "VGS"), std::optional<VoiceCall>(voice.call));
}

TEST(ParseSceneReplayArgs, NoVoiceByDefault) { EXPECT_TRUE(parsed(base()).options.voices.empty()); }

TEST(ParseSceneReplayArgs, SeveralVoicesAreKeptInArgvOrder) {
    SceneReplayArgs const args =
        parsed(voiced({"--voice", "1=VGS@100", "--voice", "0=VBS@0", "--voice", "1=VBS@100"}));
    ASSERT_EQ(args.options.voices.size(), 3U);
    EXPECT_EQ(args.options.voices[0].path, "VGS");
    EXPECT_EQ(args.options.voices[1].agent, 0);
    EXPECT_EQ(args.options.voices[2].path, "VBS");
    EXPECT_EQ(args.options.voices[2].agent, 1);
}

TEST(ParseSceneReplayArgs, MalformedVoiceIsInvalid) {
    for (std::string_view const v : {"x", "1=VGS", "1=@500", "a=VGS@500", "1=VGS@x", "=VGS@0"}) {
        EXPECT_EQ(errorOf(voiced({"--voice", v})), "invalid --voice '" + std::string(v) + "'") << v;
    }
}

TEST(ParseSceneReplayArgs, VoiceForAMissingAgentIsRefused) {
    EXPECT_EQ(errorOf(voiced({"--voice", "2=VGS@0"})), "--voice: no agent 2");
    EXPECT_EQ(errorOf(voiced({"--voice", "-1=VGS@0"})), "--voice: no agent -1");
}

TEST(ParseSceneReplayArgs, VoiceTimeBoundaries) {
    SceneScript const script = parsed(voiced({})).script;
    std::int64_t const last_ms = lastSceneTick(script) * k_scene_tick_ms;
    std::string const at_last = "1=VGS@" + std::to_string(last_ms);
    std::string const beyond = "1=VGS@" + std::to_string(last_ms + k_scene_tick_ms);
    std::string const off_tick = "1=VGS@" + std::to_string(k_scene_tick_ms + 5);
    EXPECT_EQ(errorOf(voiced({"--voice", "1=VGS@0"})), "<parsed>");
    EXPECT_EQ(errorOf(voiced({"--voice", at_last})), "<parsed>");
    EXPECT_EQ(
        errorOf(voiced({"--voice", beyond})),
        "--voice: time " + std::to_string(last_ms + k_scene_tick_ms) + " is not a scene tick");
    EXPECT_EQ(errorOf(voiced({"--voice", off_tick})),
              "--voice: time " + std::to_string(k_scene_tick_ms + 5) + " is not a scene tick");
    EXPECT_EQ(errorOf(voiced({"--voice", "1=VGS@-10"})), "--voice: time -10 is not a scene tick");
}

TEST(ParseSceneReplayArgs, VoiceLineTheAgentCannotSayIsRefused) {
    EXPECT_EQ(errorOf(voiced({"--voice", "1=VR4@500"})),
              "--voice: 'VR4' is not a line agent 1 can say in ctf");
    EXPECT_EQ(errorOf(voiced({"--role", "1=capper", "--voice", "1=VR4@500"})), "<parsed>");
}

TEST(ParseSceneReplayArgs, VoicesAreCheckedInArgvOrder) {
    EXPECT_EQ(errorOf(voiced({"--voice", "1=VW@0", "--voice", "x"})),
              "--voice: 'VW' is not a line agent 1 can say in ctf");
    EXPECT_EQ(errorOf(voiced({"--voice", "x", "--voice", "1=VW@0"})), "invalid --voice 'x'");
}

TEST(ParseSceneReplayArgs, VoicePathEndsAtTheLastAt) {
    EXPECT_EQ(errorOf(voiced({"--voice", "1=V@G@0"})),
              "--voice: 'V@G' is not a line agent 1 can say in ctf");
}

TEST(ParseSceneReplayArgs, VoiceIsCheckedAfterMercFlag) {
    EXPECT_EQ(errorOf(voiced({"--voice", "x", "--merc-flag", "x"})), "invalid --merc-flag 'x'");
}

// Step 19 (--place).
Args placed(Args const& extra) { return with(base(), with({"--until", "500"}, extra)); }

std::string invalidPlace(std::string_view v) { return "invalid --place '" + std::string(v) + "'"; }

TEST(ParseSceneReplayArgs, PlaceAsLastArgumentNeedsAValue) {
    EXPECT_EQ(errorOf(with(base(), {"--place"})), "--place needs a value");
}

TEST(ParseSceneReplayArgs, NoPlaceByDefault) { EXPECT_TRUE(parsed(base()).options.places.empty()); }

TEST(ParseSceneReplayArgs, PlaceFieldsAreKept) {
    SceneReplayArgs const args = parsed(placed({"--place", "1=-100,2500,30000,-37.5,-89,400@10"}));
    ASSERT_EQ(args.options.places.size(), 1U);
    EXPECT_EQ(args.options.places[0], (ScenePlaceArg{1, -100, 2500, 30000, -37.5, -89.0, 400, 10}));
}

TEST(ParseSceneReplayArgs, PlaceAcceptsIntegerAndFractionalYawAndEachPitchBoundary) {
    for (std::string_view const v :
         {"0=0,0,0,90,0,0@10", "0=0,0,0,-37.5,0,0@10", "0=0,0,0,0,-89,0@10", "0=0,0,0,0,89,0@10",
          "0=0,0,0,0,0,400@10"}) {
        EXPECT_EQ(errorOf(placed({"--place", v})), "<parsed>") << v;
    }
}

TEST(ParseSceneReplayArgs, PlacesAreKeptInArgvOrder) {
    SceneReplayArgs const args =
        parsed(placed({"--place", "1=5,0,0,0,0,0@200", "--place", "1=6,0,0,0,0,0@100", "--place",
                       "0=7,0,0,0,0,0@100"}));
    ASSERT_EQ(args.options.places.size(), 3U);
    EXPECT_EQ(args.options.places[0].x_mm, 5);
    EXPECT_EQ(args.options.places[0].at_ms, 200);
    EXPECT_EQ(args.options.places[1].x_mm, 6);
    EXPECT_EQ(args.options.places[1].at_ms, 100);
    EXPECT_EQ(args.options.places[2].agent, 0);
    EXPECT_EQ(args.options.places[2].at_ms, 100);
}

TEST(ParseSceneReplayArgs, MalformedPlaceIsInvalid) {
    for (std::string_view const v :
         {"1=0,0,0,0,0@10", "1=0,0,0,0,0,0,0@10", "1=0,0,0,0,0,0", "1=0.5,0,0,0,0,0@10",
          "1=0,0,0,nan,0,0@10", "1=0,0,0,0,nan,0@10", "1=0,0,0,0,-89.5,0@10", "1=0,0,0,0,89.5,0@10",
          "1=0,0,0,0,0,-1@10", "1=0,0,0,0,0,401@10"}) {
        EXPECT_EQ(errorOf(placed({"--place", v})), invalidPlace(v)) << v;
    }
}

TEST(ParseSceneReplayArgs, PlaceForAMissingAgentIsRefused) {
    EXPECT_EQ(errorOf(placed({"--place", "2=0,0,0,0,0,0@10"})), "--place: no agent 2");
}

TEST(ParseSceneReplayArgs, RouteAgentTakesNoPlace) {
    EXPECT_EQ(errorOf(placed({"--route-agent", "1=r.json", "--place", "1=0,0,0,0,0,0@10"})),
              "agent 1 follows a route and takes no --place");
}

TEST(ParseSceneReplayArgs, PlaceTimeBoundaries) {
    SceneScript const script = parsed(placed({})).script;
    std::int64_t const last_ms = lastSceneTick(script) * k_scene_tick_ms;
    std::string const at_last = "1=0,0,0,0,0,0@" + std::to_string(last_ms);
    std::string const beyond = "1=0,0,0,0,0,0@" + std::to_string(last_ms + k_scene_tick_ms);
    std::string const first = "1=0,0,0,0,0,0@" + std::to_string(k_scene_tick_ms);
    std::string const off_tick = "1=0,0,0,0,0,0@" + std::to_string(k_scene_tick_ms + 5);
    auto const refused = [](std::int64_t ms) {
        return "--place: time " + std::to_string(ms) + " is not a scene tick";
    };
    EXPECT_EQ(errorOf(placed({"--place", first})), "<parsed>");
    EXPECT_EQ(errorOf(placed({"--place", at_last})), "<parsed>");
    EXPECT_EQ(errorOf(placed({"--place", "1=0,0,0,0,0,0@0"})), refused(0));
    EXPECT_EQ(errorOf(placed({"--place", "1=0,0,0,0,0,0@5"})), refused(5));
    EXPECT_EQ(errorOf(placed({"--place", off_tick})), refused(k_scene_tick_ms + 5));
    EXPECT_EQ(errorOf(placed({"--place", "1=0,0,0,0,0,0@-10"})), refused(-10));
    EXPECT_EQ(errorOf(placed({"--place", beyond})), refused(last_ms + k_scene_tick_ms));
}

TEST(ParseSceneReplayArgs, SameAgentPlacedTwiceAtOneTimeIsRefused) {
    EXPECT_EQ(errorOf(placed({"--place", "1=0,0,0,0,0,0@100", "--place", "1=5,0,0,0,0,0@100"})),
              "--place: agent 1 is placed twice at 100 ms");
}

TEST(ParseSceneReplayArgs, PlaceIsTakenOutWhereverItStands) {
    SceneReplayArgs const args =
        parsed(with({"--place", "1=0,0,0,0,0,0@100", "--until", "500"}, base()));
    EXPECT_EQ(args.options.places.size(), 1U);
}

TEST(ParseSceneReplayArgs, PlacesAreCheckedInArgvOrder) {
    EXPECT_EQ(errorOf(placed({"--place", "2=0,0,0,0,0,0@10", "--place", "x"})),
              "--place: no agent 2");
    EXPECT_EQ(errorOf(placed({"--place", "x", "--place", "2=0,0,0,0,0,0@10"})), invalidPlace("x"));
}

TEST(ParseSceneReplayArgs, PlaceIsCheckedAfterVoice) {
    EXPECT_EQ(errorOf(placed({"--place", "x", "--voice", "x"})), "invalid --voice 'x'");
}

// optionRules and modeLabel.
TEST(OptionRules, PlainModeEqualsRulesFor) {
    for (ModeKind const mode :
         {ModeKind::k_roam, ModeKind::k_ffa, ModeKind::k_tdm, ModeKind::k_ctf}) {
        SceneReplayOptions options;
        options.mode = mode;
        EXPECT_EQ(optionRules(options), rulesFor(mode)) << modeName(mode);
        EXPECT_EQ(modeLabel(options), std::string(modeName(mode)));
    }
}

TEST(OptionRules, PresetIsAppliedOverItsKind) {
    for (ModePreset const& preset : k_mode_presets) {
        SceneReplayOptions options;
        options.mode = preset.kind;
        options.preset = std::string(preset.name);
        EXPECT_EQ(optionRules(options), withModePreset(rulesFor(preset.kind), preset))
            << preset.name;
        EXPECT_EQ(modeLabel(options), std::string(preset.name));
    }
}

}  // namespace
}  // namespace unbound::tools
