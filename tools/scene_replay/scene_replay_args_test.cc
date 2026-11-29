#include "tools/scene_replay/scene_replay_args.hpp"

#include <gtest/gtest.h>

#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "unbound/game/game_mode.hpp"

// parseSceneReplayArgs: the bridge's options, the scene grammar beneath them and the refusals.
namespace unbound::tools {
namespace {

using Args = std::vector<std::string_view>;

// A valid two-agent ctf scene: the ego on team 1, one agent on team 2.
Args base() {
    return {"--out",   "out/scene.ubreplay",           "--map", "t2_katabatic", "--ego-team", "1",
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
    EXPECT_EQ(args.script.out_dir, "out/scene.ubreplay");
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
    EXPECT_EQ(errorOf({"--out", "a.ubreplay"}), want);
    EXPECT_EQ(errorOf({"--out", "a.ubreplay", "--map", "flat"}), want);
    EXPECT_EQ(errorOf({"--out", "a.ubreplay", "--map", "maps/t2_katabatic.ubdmap"}), want);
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

TEST(ParseSceneReplayArgs, AgentCarryingAFlagIsRefused) {
    EXPECT_EQ(errorOf({"--out", "a.ubreplay", "--map", "t2_katabatic", "--ego-team", "1", "--agent",
                       "suit=medium,team=2,x=6000,y=0,flag=1"}),
              "scene_replay does not take --agent flag=");
}

TEST(ParseSceneReplayArgs, FirstStagedThingInDocumentedOrderWins) {
    EXPECT_EQ(errorOf(with(base(), {"--verify-determinism", "--box", "3000"})),
              "scene_replay does not take --box");
}

// Error 6.
TEST(ParseSceneReplayArgs, OutMustEndInUbreplay) {
    EXPECT_EQ(errorOf({"--out", "out/scene.replay", "--map", "t2_katabatic"}),
              "--out must end in .ubreplay");
}

// Error 7 and its boundary.
TEST(ParseSceneReplayArgs, TeamBoundaryFollowsTheModesTeamCount) {
    Args const ctf2 = {"--out", "a.ubreplay", "--map", "t2_katabatic", "--agent", "team=2,x=6000"};
    EXPECT_EQ(errorOf(ctf2), "<parsed>");
    Args const ctf3 = {"--out", "a.ubreplay", "--map", "t2_katabatic", "--agent", "team=3,x=6000"};
    EXPECT_EQ(errorOf(ctf3), "agent 1: team 3 is beyond ctf's 2 teams");
    EXPECT_EQ(errorOf(with(ctf2, {"--mode", "ffa"})), "agent 0: team 1 is beyond ffa's 0 teams");
}

TEST(ParseSceneReplayArgs, TeamOneIsRefusedInTeamlessModes) {
    // The ego defaults to team 1; it is put on team 0 so agent 1 is the one tested.
    Args const team1 = {"--out",      "a.ubreplay", "--map",   "t2_katabatic",
                        "--ego-team", "0",          "--agent", "team=1,x=6000"};
    EXPECT_EQ(errorOf(with(team1, {"--mode", "ffa"})), "agent 1: team 1 is beyond ffa's 0 teams");
    EXPECT_EQ(errorOf(with(team1, {"--mode", "roam"})), "agent 1: team 1 is beyond roam's 0 teams");
}

TEST(ParseSceneReplayArgs, LowestOffendingAgentIndexIsNamed) {
    EXPECT_EQ(errorOf({"--out", "a.ubreplay", "--map", "t2_katabatic", "--ego-team", "4", "--agent",
                       "team=3,x=6000"}),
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
    Args const args = {"--viewer",   "1",   "--out",   "out/scene.ubreplay",
                       "--mode",     "tdm", "--map",   "t2_katabatic",
                       "--ego-team", "1",   "--agent", "suit=medium,team=2,x=6000,y=0"};
    SceneReplayArgs const got = parsed(args);
    EXPECT_EQ(got.options.mode, ModeKind::k_tdm);
    EXPECT_EQ(got.options.viewer, 1);
    EXPECT_EQ(got.script.map_name, "t2_katabatic");
    EXPECT_EQ(got.script.agents.size(), 2U);
}

TEST(ParseSceneReplayArgs, ModeBetweenAFlagAndItsSceneNeighbours) {
    Args const args = {"--out",      "out/scene.ubreplay",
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
    Args const teamless = {"--out",      "a.ubreplay", "--map",   "t2_katabatic",
                           "--ego-team", "0",          "--agent", "x=6000"};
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

}  // namespace
}  // namespace unbound::tools
