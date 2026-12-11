/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// formatPresentedView: the line grammar of its \brief, checked on hand-built SessionViews.
#include "tests/loopback/presented_view.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/poll_state.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"

namespace unbound::loopback {
namespace {

// The dump split at '\n'; the text after the last '\n' (empty when every line is ended) is dropped
// and reported through `tail`.
std::vector<std::string> splitLines(std::string const& text, std::string* tail = nullptr) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    for (std::size_t at = text.find('\n'); at != std::string::npos; at = text.find('\n', start)) {
        lines.push_back(text.substr(start, at - start));
        start = at + 1;
    }
    if (tail != nullptr) *tail = text.substr(start);
    return lines;
}

bool startsWith(std::string const& line, std::string const& prefix) {
    return line.rfind(prefix, 0) == 0;
}

// The lines starting with `prefix`, in dump order.
std::vector<std::string> linesWith(std::string const& text, std::string const& prefix) {
    std::vector<std::string> out;
    for (auto const& line : splitLines(text)) {
        if (startsWith(line, prefix)) out.push_back(line);
    }
    return out;
}

// The one line starting with `prefix`; empty when there is none or more than one.
std::string lineWith(std::string const& text, std::string const& prefix) {
    auto const found = linesWith(text, prefix);
    return found.size() == 1 ? found.front() : std::string{};
}

bool hasToken(std::string const& line, std::string const& token) {
    std::string const padded = " " + line + " ";
    return padded.find(" " + token + " ") != std::string::npos;
}

TEST(PresentedViewTest, DefaultViewGivesSessionMatchLocalCountsAndPollLinesInOrder) {
    std::string tail;
    std::string const text = formatPresentedView(SessionView{});
    auto const lines = splitLines(text, &tail);
    EXPECT_TRUE(tail.empty()) << "every line ends in a newline";
    ASSERT_EQ(lines.size(), 5U) << text;
    EXPECT_TRUE(startsWith(lines[0], "session ")) << lines[0];
    EXPECT_TRUE(startsWith(lines[1], "match ")) << lines[1];
    EXPECT_TRUE(startsWith(lines[2], "local ")) << lines[2];
    EXPECT_TRUE(startsWith(lines[3], "counts ")) << lines[3];
    EXPECT_TRUE(startsWith(lines[4], "poll ")) << lines[4];
    EXPECT_TRUE(hasToken(lines[0], "connected=0")) << lines[0];
    EXPECT_TRUE(hasToken(lines[1], "scores=-")) << lines[1];
    EXPECT_TRUE(hasToken(lines[1], "teams=0")) << lines[1];
    EXPECT_TRUE(hasToken(lines[2], "agent=-")) << lines[2];
    EXPECT_TRUE(hasToken(lines[2], "body=0")) << lines[2];
    EXPECT_EQ(lines[3], "counts projectiles=0 explosions=0 deployables=0 flags=0");
    EXPECT_EQ(lines[4], "poll vote=0");
}

TEST(PresentedViewTest, SessionLineShowsMapAndConnection) {
    SessionView view;
    view.session.map_name = "ubd_cave";
    view.connect.connected = true;
    std::string const line = lineWith(formatPresentedView(view), "session ");
    EXPECT_TRUE(startsWith(line, "session map=ubd_cave connected=1 refusal=")) << line;
}

TEST(PresentedViewTest, LocalLineShowsAgentIdTeamAndCounters) {
    SessionView view;
    view.local.agent_id = 7;
    view.local.server_team = 2;
    view.local.forced_team_moves = 3;
    view.local.mode_changes = 4;
    view.local_death.count = 5;
    view.killcam.active = true;
    std::string const line = lineWith(formatPresentedView(view), "local ");
    EXPECT_EQ(line,
              "local agent=7 body=0 team=2 forced=3 modes=4 deaths=5 killcam=1 spawn_ready=0");
}

TEST(PresentedViewTest, SelfLineFollowsLocalOnlyWithABody) {
    SessionView view;
    view.local.agent_id = 1;
    view.local.state.spawn.agent_id = 1;  // a state is set, but there is no body
    EXPECT_TRUE(linesWith(formatPresentedView(view), "self ").empty());

    view.local.has_body = true;
    auto const lines = splitLines(formatPresentedView(view));
    ASSERT_GE(lines.size(), 4U);
    EXPECT_TRUE(startsWith(lines[2], "local ")) << lines[2];
    EXPECT_TRUE(hasToken(lines[2], "body=1")) << lines[2];
    EXPECT_TRUE(startsWith(lines[3], "self pos_mm=")) << lines[3];
    EXPECT_EQ(linesWith(formatPresentedView(view), "self ").size(), 1U);
}

TEST(PresentedViewTest, TwoTeamsPrintScoresOfTeamsOneAndTwoNotZero) {
    SessionView view;
    view.match.team_count = 2;
    view.match.team_scores[0] = 99;
    view.match.team_scores[1] = 11;
    view.match.team_scores[2] = 22;
    std::string const line = lineWith(formatPresentedView(view), "match ");
    EXPECT_TRUE(hasToken(line, "teams=2")) << line;
    EXPECT_TRUE(hasToken(line, "scores=11,22")) << line;
}

TEST(PresentedViewTest, EachMatchPhasePrintsItsName) {
    struct Case {
        MatchPhase phase;
        char const* name;
    };
    for (Case const c : {Case{MatchPhase::k_warmup, "warmup"}, Case{MatchPhase::k_live, "live"},
                         Case{MatchPhase::k_intermission, "intermission"}}) {
        SessionView view;
        view.match.phase = c.phase;
        view.match.round_index = 3;
        std::string const line = lineWith(formatPresentedView(view), "match ");
        EXPECT_TRUE(hasToken(line, std::string("phase=") + c.name)) << line;
        EXPECT_TRUE(hasToken(line, "round=3")) << line;
    }
}

TEST(PresentedViewTest, ModePrintsItsModeName) {
    for (ModeKind const mode : k_all_mode_kinds) {
        SessionView view;
        view.match.mode = mode;
        std::string const line = lineWith(formatPresentedView(view), "match ");
        EXPECT_TRUE(startsWith(line, "match mode=" + std::string(modeName(mode)) + " ")) << line;
    }
}

TEST(PresentedViewTest, RosterLinesAreSortedByAgentIdWithNameLast) {
    SessionView view;
    view.roster = std::make_shared<std::vector<AgentIdentity> const>(std::vector<AgentIdentity>{
        AgentIdentity{.agent_id = 9, .name = "zed"},
        AgentIdentity{.agent_id = 4, .name = "mid one"},
        AgentIdentity{.agent_id = 1, .name = "ann"},
    });
    auto const lines = linesWith(formatPresentedView(view), "roster ");
    ASSERT_EQ(lines.size(), 3U);
    EXPECT_EQ(lines[0], "roster 1 ann");
    EXPECT_EQ(lines[1], "roster 4 mid one");
    EXPECT_EQ(lines[2], "roster 9 zed");
}

TEST(PresentedViewTest, AgentLinesAreSortedByAgentIdAndShowTeam) {
    std::vector<PlayerState> others(3);
    others[0].spawn.agent_id = 8;
    others[0].spawn.team_id = 2;
    others[1].spawn.agent_id = 5;
    others[1].spawn.team_id = 1;
    others[2].spawn.agent_id = 2;
    others[2].spawn.team_id = 2;
    SessionView view;
    view.others = std::make_shared<std::vector<PlayerState> const>(others);
    auto const lines = linesWith(formatPresentedView(view), "agent ");
    ASSERT_EQ(lines.size(), 3U);
    EXPECT_TRUE(startsWith(lines[0], "agent 2 team=2 suit=")) << lines[0];
    EXPECT_TRUE(startsWith(lines[1], "agent 5 team=1 suit=")) << lines[1];
    EXPECT_TRUE(startsWith(lines[2], "agent 8 team=2 suit=")) << lines[2];
    for (auto const& line : lines) EXPECT_NE(line.find(" pos_mm="), std::string::npos) << line;
}

TEST(PresentedViewTest, ChatLinesKeepViewOrderScopeAndTextWithSpaces) {
    SessionView view;
    view.chat = std::make_shared<std::vector<ChatLineTag> const>(std::vector<ChatLineTag>{
        ChatLineTag{.from_agent = 3, .scope = ChatScope::k_team, .text = "push  left now"},
        ChatLineTag{.from_agent = 1, .scope = ChatScope::k_all, .text = "hello there"},
    });
    auto const lines = linesWith(formatPresentedView(view), "chat ");
    ASSERT_EQ(lines.size(), 2U);
    EXPECT_EQ(lines[0], "chat 3 team push  left now");
    EXPECT_EQ(lines[1], "chat 1 all hello there");
}

TEST(PresentedViewTest, EventLinesFollowViewOrder) {
    SessionView view;
    MatchEventTag first;
    first.event.subject_agent = 4;
    first.event.other_agent = 6;
    first.event.winner_team = 1;
    first.event.value = 12;
    MatchEventTag second;
    second.event.subject_agent = 2;
    view.match.events = {first, second};
    auto const lines = linesWith(formatPresentedView(view), "event ");
    ASSERT_EQ(lines.size(), 2U);
    std::string const kind = std::to_string(static_cast<int>(first.event.kind));
    EXPECT_EQ(lines[0], "event kind=" + kind + " subject=4 other=6 team=1 value=12");
    EXPECT_TRUE(startsWith(lines[1], "event kind=" + kind + " subject=2 ")) << lines[1];
}

TEST(PresentedViewTest, EngagedVotePrintsYesNoAndOwnBallot) {
    SessionView view;
    view.poll.state.vote =
        VotePoll{.question = "spec x", .yes = 3, .no = 1, .own = PollBallot::k_no};
    std::string const line = lineWith(formatPresentedView(view), "poll ");
    EXPECT_EQ(line,
              "poll vote=1 yes=3 no=1 own=" + std::to_string(static_cast<int>(PollBallot::k_no)));
}

TEST(PresentedViewTest, ListSizesShowInCounts) {
    SessionView view;
    view.projectiles = std::make_shared<std::vector<ProjectileState> const>(2);
    view.flags = std::make_shared<std::vector<FlagState> const>(1);
    EXPECT_EQ(lineWith(formatPresentedView(view), "counts "),
              "counts projectiles=2 explosions=0 deployables=0 flags=1");
}

}  // namespace
}  // namespace unbound::loopback
