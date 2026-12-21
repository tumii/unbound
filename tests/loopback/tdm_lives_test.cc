/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// TDM team lives through the app's own thread mains (P-MOD-31, P-MOD-50): a listen host on team 1
// and two joiners on team 2, score_limit 2 (two lives per team).
#include <algorithm>
#include <chrono>
#include <optional>
#include <stdexcept>
#include <string>

#include "gtest/gtest.h"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/world/chat.hpp"
#include "tests/loopback/loopback_harness.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/game/match_phase.hpp"

namespace unbound::loopback {
namespace {

using namespace std::chrono_literals;

/// \brief Whether any chat line of `view` contains `needle`.
bool hasChat(SessionView const& view, std::string const& needle) {
    return std::ranges::any_of(*view.chat, [&needle](ChatLineTag const& line) {
        return line.text.find(needle) != std::string::npos;
    });
}

/// \brief Whether `view`'s match is in its live phase.
bool isLive(SessionView const& view) { return view.match.phase == MatchPhase::k_live; }

/// \brief Whether `view` shows no own body.
bool bodiless(SessionView const& view) { return !view.local.has_body; }

/// \brief Whether `view` shows an own body held until release (a death respawn's body).
bool heldBody(SessionView const& view) {
    return view.local.has_body && view.local.state.spawn.hold_until_release;
}

TEST(TdmLivesTest, WarmupIsFreeLivesFallInLiveAndZeroLivesRefusesTheTeam) {
    std::optional<LoopbackHarness> h;
    try {
        h.emplace(
            HostSpec{.mode = ModeKind::k_tdm,
                     .rule_overlay = {{"score_limit", 2}, {"warmup_s", 5}, {"time_limit_s", 300}}});
    } catch (std::runtime_error const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }
    Loadout const medium = defaultLoadout(suit::SuitType::k_medium);
    ASSERT_TRUE(h->pickTeam(0, 1));
    ASSERT_TRUE(h->spawn(0, 0.0, 0.0, medium));
    std::optional<std::size_t> const a = h->addClient("alpha");
    std::optional<std::size_t> const b = h->addClient("bravo");
    ASSERT_TRUE(a && b);
    h->pickTeam(*a, 2);
    h->pickTeam(*b, 2);
    ASSERT_TRUE(h->spawn(*a, 30.0, 0.0, medium));
    ASSERT_TRUE(h->spawn(*b, 30.0, 20.0, medium));

    // A death in warmup costs nothing: alpha dies into a held body and spawns again.
    h->suicide(*a);
    ASSERT_TRUE(h->waitFor(*a, heldBody));
    ASSERT_TRUE(h->spawn(*a, 30.0, 0.0, medium));
    EXPECT_EQ(h->view(0).match.team_scores[2], h->view(0).match.team_scores[1]);

    // Everyone ready: the match goes live with both teams at score_limit lives.
    h->say(0, "/ready");
    h->say(*a, "/ready");
    h->say(*b, "/ready");
    ASSERT_TRUE(h->waitFor(0, isLive, 20s)) << h->dump(0);
    ASSERT_TRUE(h->waitFor(*a, isLive, 3s)) << h->dump(*a);
    EXPECT_EQ(h->view(0).match.team_scores[1], 2);
    EXPECT_EQ(h->view(0).match.team_scores[2], 2);
    std::uint32_t const round = h->view(0).match.round_index;

    // A death in live costs team 2 one life; alpha respawns, the match stays live, no new round.
    ASSERT_TRUE(h->waitFor(*a, [](SessionView const& v) { return v.local.has_body; }));
    h->suicide(*a);
    ASSERT_TRUE(h->waitFor(0, [](SessionView const& v) { return v.match.team_scores[2] == 1; }))
        << h->dump(0);
    ASSERT_TRUE(h->waitFor(*a, heldBody)) << h->dump(*a);
    ASSERT_TRUE(h->spawn(*a, 30.0, 0.0, medium)) << h->dump(*a);
    EXPECT_TRUE(isLive(h->view(0)));
    EXPECT_EQ(h->view(0).match.round_index, round);
    EXPECT_EQ(h->view(0).match.team_scores[1], 2);

    // The second death leaves team 2 at 0 lives: alpha gets no body and the refusal line.
    h->suicide(*a);
    ASSERT_TRUE(h->waitFor(0, [](SessionView const& v) { return v.match.team_scores[2] == 0; }))
        << h->dump(0);
    ASSERT_TRUE(h->waitFor(*a, bodiless)) << h->dump(*a);
    EXPECT_TRUE(h->waitFor(
        *a, [](SessionView const& v) { return v.match.team_scores[2] == 0; }, 1s))
        << "the joiner's score row trails the host's by the link delay only\n"
        << h->dump(*a);
    EXPECT_FALSE(h->spawn(*a, 30.0, 0.0, medium, 2s)) << h->dump(*a);
    EXPECT_TRUE(h->waitFor(*a, [](SessionView const& v) {
        return hasChat(v, "no lives left for");
    })) << h->dump(*a);
    EXPECT_TRUE(isLive(h->view(0))) << "bravo is still alive on team 2";
    EXPECT_GE(h->view(0).match.team_scores[2], 0);

    // A newly joined player cannot take a body on team 2 either, but can on team 1.
    std::optional<std::size_t> const c = h->addClient("charlie");
    ASSERT_TRUE(c);
    h->pickTeam(*c, 2);
    EXPECT_FALSE(h->spawn(*c, 30.0, 40.0, medium, 2s)) << h->dump(*c);
    EXPECT_TRUE(h->waitFor(*c, [](SessionView const& v) {
        return hasChat(v, "no lives left for");
    })) << h->dump(*c);
    h->pickTeam(*c, 1);
    EXPECT_TRUE(h->spawn(*c, 0.0, 40.0, medium)) << h->dump(*c);

    // Bravo, team 2's last body, dies: the match ends with team 1 the winner.
    h->suicide(*b);
    EXPECT_TRUE(h->waitFor(0, [](SessionView const& v) {
        return v.match.phase == MatchPhase::k_intermission;
    })) << h->dump(0);
    bool const won = std::ranges::any_of(h->view(0).match.events, [](MatchEventTag const& e) {
        return e.event.kind == MatchEventKind::k_match_end && e.event.winner_team == 1;
    });
    EXPECT_TRUE(won) << h->dump(0);
}

}  // namespace
}  // namespace unbound::loopback
