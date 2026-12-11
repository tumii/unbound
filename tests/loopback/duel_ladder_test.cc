/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The duel ladder through the app's own thread mains (P-MOD-32): forfeit in warmup and in live,
// a won set rotating the ladder, the map ending after match_limit sets.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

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

constexpr char k_refused[] = "forfeit is possible during warmup";

bool hasChat(SessionView const& view, std::string const& needle) {
    return std::ranges::any_of(*view.chat, [&needle](ChatLineTag const& line) {
        return line.text.find(needle) != std::string::npos;
    });
}

bool hasEvent(SessionView const& view, MatchEventKind kind, std::uint64_t subject,
              std::uint8_t team) {
    return std::ranges::any_of(view.match.events, [&](MatchEventTag const& e) {
        return e.event.kind == kind && e.event.subject_agent == subject &&
               e.event.winner_team == team;
    });
}

bool isLive(SessionView const& view) { return view.match.phase == MatchPhase::k_live; }
bool isWarmup(SessionView const& view) { return view.match.phase == MatchPhase::k_warmup; }
bool bodiless(SessionView const& view) { return !view.local.has_body; }

/// \brief Whether `view` shows team `team` as the player's own.
auto onTeam(std::uint8_t team) {
    return [team](SessionView const& v) { return v.local.server_team == team; };
}

TEST(DuelLadderTest, WarmupForfeitPromotesTheThirdAndAWonSetAndTheMapRotateTheLadder) {
    std::optional<LoopbackHarness> h;
    try {
        h.emplace(HostSpec{
            .mode = ModeKind::k_duel,
            .rule_overlay = {
                {"score_limit", 2}, {"match_limit", 2}, {"warmup_s", 8}, {"intermission_s", 1}}});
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
    ASSERT_TRUE(h->spawn(*a, 30.0, 0.0, medium));
    h->pickTeam(*b, 2);
    // Bravo, third on the ladder, spectates: its spawn is refused.
    EXPECT_FALSE(h->spawn(*b, 30.0, 20.0, medium, 1s)) << h->dump(*b);
    std::uint64_t const host_id = 0;
    std::uint64_t const alpha_id = *h->view(*a).local.agent_id;
    ASSERT_TRUE(h->waitFor(0, [](SessionView const& v) { return v.match.queue.size() == 3; }))
        << h->dump(0);
    std::uint64_t const bravo_id = h->view(0).match.queue[2];
    EXPECT_EQ(h->view(0).match.queue, (std::vector<std::uint64_t>{host_id, alpha_id, bravo_id}));
    ASSERT_TRUE(isWarmup(h->view(0))) << "setup: still in warmup";

    // A duelist's spectate in warmup with someone waiting is a forfeit: alpha goes to the back,
    // bravo takes the slot and its team.
    h->spectate(*a);
    std::vector<std::uint64_t> const after_forfeit{host_id, bravo_id, alpha_id};
    ASSERT_TRUE(h->waitFor(0, [&](SessionView const& v) { return v.match.queue == after_forfeit; }))
        << h->dump(0);
    ASSERT_TRUE(h->waitFor(*a, bodiless)) << h->dump(*a);
    EXPECT_TRUE(h->waitFor(*a, [](SessionView const& v) {
        return v.local.server_team == k_spectator_team;
    })) << h->dump(*a);
    ASSERT_TRUE(h->spawn(*b, 30.0, 20.0, medium)) << h->dump(*b);
    EXPECT_TRUE(h->waitFor(*b, onTeam(2))) << h->dump(*b);

    // Live: a duelist's spectate is refused with the private line; slot, team and body stay.
    h->say(0, "/ready");
    h->say(*b, "/ready");
    ASSERT_TRUE(h->waitFor(0, isLive, 15s)) << h->dump(0);
    h->spectate(0);
    EXPECT_TRUE(h->waitFor(0, [](SessionView const& v) { return hasChat(v, k_refused); }))
        << h->dump(0);
    EXPECT_TRUE(h->view(0).local.has_body);
    EXPECT_EQ(h->view(0).local.server_team, 1);
    EXPECT_EQ(h->view(0).match.queue, after_forfeit);
    EXPECT_TRUE(isLive(h->view(0)));

    // Bravo wins two rounds (the host dies twice): the set goes to bravo, the loser (host) goes
    // to the back, the waiting alpha is promoted, and the next warmup starts at 0:0.
    h->suicide(0);
    ASSERT_TRUE(h->waitFor(0, [&](SessionView const& v) {
        return hasEvent(v, MatchEventKind::k_round_end, bravo_id, 2);
    })) << h->dump(0);
    EXPECT_TRUE(h->waitFor(
        *b, [](SessionView const& v) { return v.match.team_scores[2] == 1; }, 1s))
        << "the joiner's score row follows the host's\n"
        << h->dump(*b);
    // A round-based duel gives both duelists a body for the next round.
    ASSERT_TRUE(h->waitFor(0, [](SessionView const& v) {
        return v.match.round_index == 1 && isLive(v) && v.local.has_body;
    })) << h->dump(0);
    h->suicide(0);
    ASSERT_TRUE(h->waitFor(0, [&](SessionView const& v) {
        return hasEvent(v, MatchEventKind::k_match_end, bravo_id, 2);
    })) << h->dump(0);
    std::vector<std::uint64_t> const after_set{bravo_id, alpha_id, host_id};
    ASSERT_TRUE(h->waitFor(0, [&](SessionView const& v) {
        return v.match.queue == after_set && isWarmup(v);
    })) << h->dump(0);
    EXPECT_EQ(h->view(0).match.team_scores[1], 0);
    EXPECT_EQ(h->view(0).match.team_scores[2], 0);
    ASSERT_TRUE(h->waitFor(0,
                           [](SessionView const& v) {
                               return !v.local.has_body && v.local.server_team == k_spectator_team;
                           }))
        << "the set's loser waits third, a spectator\n"
        << h->dump(0);
    EXPECT_FALSE(h->spawn(0, 0.0, 0.0, medium, 1s)) << "the host waits third\n" << h->dump(0);

    // Second set: the front (bravo) is team 1 now, alpha team 2. Bravo wins again: the map ends
    // after match_limit sets with bravo the winner, and the ladder rotates once more.
    ASSERT_TRUE(h->spawn(*a, 30.0, 0.0, medium)) << h->dump(*a);
    ASSERT_TRUE(h->spawn(*b, 30.0, 20.0, medium)) << h->dump(*b);
    EXPECT_TRUE(h->waitFor(*b, onTeam(1))) << h->dump(*b);
    EXPECT_TRUE(h->waitFor(*a, onTeam(2))) << h->dump(*a);
    h->say(*a, "/ready");
    h->say(*b, "/ready");
    ASSERT_TRUE(h->waitFor(0, isLive, 15s)) << h->dump(0);
    h->suicide(*a);
    ASSERT_TRUE(h->waitFor(0, [&](SessionView const& v) { return v.match.team_scores[1] == 1; }))
        << h->dump(0);
    ASSERT_TRUE(h->waitFor(*a, [](SessionView const& v) {
        return v.match.round_index == 1 && isLive(v) && v.local.has_body;
    })) << h->dump(*a);
    h->suicide(*a);
    ASSERT_TRUE(h->waitFor(0, [&](SessionView const& v) {
        return hasEvent(v, MatchEventKind::k_map_end, bravo_id, 1);
    })) << h->dump(0);
    std::vector<std::uint64_t> const after_map{bravo_id, host_id, alpha_id};
    EXPECT_TRUE(h->waitFor(0, [&](SessionView const& v) {
        return v.match.queue == after_map && isWarmup(v) && v.match.team_scores[1] == 0 &&
               v.match.team_scores[2] == 0;
    })) << h->dump(0);
}

TEST(DuelLadderTest, WithTwoPlayersAWarmupForfeitIsRefused) {
    std::optional<LoopbackHarness> h;
    try {
        h.emplace(HostSpec{.mode = ModeKind::k_duel, .rule_overlay = {{"warmup_s", 30}}});
    } catch (std::runtime_error const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }
    Loadout const medium = defaultLoadout(suit::SuitType::k_medium);
    ASSERT_TRUE(h->pickTeam(0, 1));
    ASSERT_TRUE(h->spawn(0, 0.0, 0.0, medium));
    std::optional<std::size_t> const a = h->addClient("alpha");
    ASSERT_TRUE(a);
    h->pickTeam(*a, 2);
    ASSERT_TRUE(h->spawn(*a, 30.0, 0.0, medium));
    ASSERT_TRUE(h->waitFor(*a, onTeam(2))) << h->dump(*a);
    std::vector<std::uint64_t> const ladder = h->view(0).match.queue;
    ASSERT_EQ(ladder.size(), 2u) << h->dump(0);
    h->spectate(*a);
    EXPECT_TRUE(h->waitFor(*a, [](SessionView const& v) { return hasChat(v, k_refused); }))
        << h->dump(*a);
    EXPECT_TRUE(h->view(*a).local.has_body);
    EXPECT_EQ(h->view(*a).local.server_team, 2) << h->dump(*a);
    EXPECT_EQ(h->view(0).match.queue, ladder);
    EXPECT_TRUE(isWarmup(h->view(0)));
}

// Readiness never shortens warmup (live at max(warmup_s, ready + k_ready_countdown_s)), so the
// warmup here is short. The map clock runs out with both duelists at 0 set wins: the map plays
// on, and the next set's end ends it with that set's winner.
TEST(DuelLadderTest, AnExpiredMapClockOnATieEndsTheMapWithTheNextSet) {
    std::optional<LoopbackHarness> h;
    try {
        h.emplace(HostSpec{.mode = ModeKind::k_duel,
                           .rule_overlay = {{"score_limit", 1},
                                            {"match_limit", 0},
                                            {"warmup_s", 2},
                                            {"intermission_s", 1},
                                            {"map_time_limit_s", 3}}});
    } catch (std::runtime_error const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }
    Loadout const medium = defaultLoadout(suit::SuitType::k_medium);
    ASSERT_TRUE(h->pickTeam(0, 1));
    ASSERT_TRUE(h->spawn(0, 0.0, 0.0, medium));
    std::optional<std::size_t> const a = h->addClient("alpha");
    ASSERT_TRUE(a);
    h->pickTeam(*a, 2);
    ASSERT_TRUE(h->spawn(*a, 30.0, 0.0, medium));
    std::uint64_t const alpha_id = *h->view(*a).local.agent_id;
    h->say(0, "/ready");
    h->say(*a, "/ready");
    ASSERT_TRUE(h->waitFor(0, isLive, 15s)) << h->dump(0);
    auto const map_ended = [](SessionView const& v) {
        return std::ranges::any_of(v.match.events, [](MatchEventTag const& e) {
            return e.event.kind == MatchEventKind::k_map_end;
        });
    };
    // Past the map clock with no set won: the tied duelists play on.
    EXPECT_FALSE(h->waitFor(0, map_ended, 5s)) << h->dump(0);
    EXPECT_TRUE(isLive(h->view(0))) << h->dump(0);
    // The next set's end ends the map, and the set's winner wins the map.
    h->suicide(0);
    EXPECT_TRUE(h->waitFor(0, [&](SessionView const& v) {
        return hasEvent(v, MatchEventKind::k_map_end, alpha_id, 2);
    })) << h->dump(0);
}

}  // namespace
}  // namespace unbound::loopback
