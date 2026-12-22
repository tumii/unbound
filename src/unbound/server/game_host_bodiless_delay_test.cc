/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/peer.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/game_version.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/world.hpp"

// GameHost::joinerDelayed for a joiner on a team without a body: how long it stays live, what keeps
// or restarts that time, and who is never counted; over the loopback link.
namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;

constexpr std::int64_t k_limit = k_team_bodiless_live_ticks;
constexpr int k_delay_s = 1;
std::string const k_password = "pw";

struct Peer {
    PeerId peer = PeerId::k_none;
    Channel* link = nullptr;
    ReliableStream stream;
    std::int64_t now_ticks = 0;
    std::uint64_t id = k_unspawned_agent_id;
    std::vector<RespawnRefusalReason> refusals;
};

// A dedicated host. A request a test makes reaches it with the next step(), before its tick, so
// that tick is the first one the request counts for.
struct Rig {
    LoopbackLink link;
    GameHost host;
    std::vector<std::unique_ptr<Peer>> peers;

    explicit Rig(ModeRules const& rules, int delay_s = k_delay_s)
        : host(
              makeFlatMap(), WorldState{}, &link.server(),
              [](Loadout const& loadout, double x, double y) {
                  return makeAgent(x, y, 0, loadout.suit);
              },
              256, 5) {
        host.configureServerInfo("s", "flat", 8, /*local_player_is_playing=*/false);
        host.setModeRules(rules);
        host.setAdminPassword(k_password);
        host.setSpectatorDelay(delay_s);
    }

    // One host tick. Every joiner pings, so none is released as silent.
    void step() {
        for (std::unique_ptr<Peer>& p : peers) {
            for (Bytes& out : p->stream.drainOutgoing(++p->now_ticks))
                p->link->send(std::move(out));
            p->link->send(encodePing(p->now_ticks));
        }
        link.advance();
        host.poll();
        host.tick();
        link.advance();
        for (std::unique_ptr<Peer>& p : peers) receive(*p);
    }
    void run(std::int64_t ticks) {
        for (std::int64_t t = 0; t < ticks; ++t) step();
    }
    static void receive(Peer& p) {
        for (auto& [from, dg] : p.link->receive()) {
            std::vector<Bytes> inner;
            p.stream.unwrap(std::move(dg), &inner);
            for (Bytes const& m : inner) {
                if (messageType(m) == MessageType::k_welcome) p.id = decodeWelcomeAgentId(m);
                if (messageType(m) == MessageType::k_respawn_refused) {
                    p.refusals.push_back(decodeRespawnRefused(m));
                }
            }
        }
    }

    // A joiner that has said Hello.
    Peer& hello() {
        int const index = static_cast<int>(peers.size());
        Peer& p = *peers.emplace_back(std::make_unique<Peer>());
        p.link = index == 0 ? &link.client() : &link.addClient();
        p.peer = link.peerOf(static_cast<std::size_t>(index));
        p.link->send(encodeHello());
        run(3);
        return p;
    }
    // A joiner with a body on `team`.
    Peer& player(std::uint8_t team, std::int64_t x_mm,
                 suit::SuitType suit = suit::SuitType::k_light) {
        Peer& p = hello();
        pick(p, team);
        run(3);
        requestBody(p, x_mm, suit);
        run(3);
        EXPECT_TRUE(hasBody(p)) << "setup: it never spawned";
        return p;
    }
    // A joiner on team 1 without a body whose time without one starts with the next step(). With an
    // agent id it had a body and went to the spectators before it picked the team.
    Peer& bodilessOnTeamOne(bool with_id) {
        Peer& p = with_id ? player(1, 0) : hello();
        if (with_id) {
            spectate(p);
            step();
            EXPECT_FALSE(hasBody(p)) << "setup";
        }
        pick(p, 1);
        return p;
    }

    static void pick(Peer& p, std::uint8_t team) {
        p.stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, team}));
    }
    static void spectate(Peer& p) {
        p.stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_spectate, 0}));
    }
    static void requestBody(Peer& p, std::int64_t x_mm,
                            suit::SuitType suit = suit::SuitType::k_light) {
        p.link->send(encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit), x_mm, 0}));
    }
    static void helloAgain(Peer& p, std::uint32_t nonce) {
        p.stream.reset(nonce);
        p.link->send(encodeHello(k_game_version, nonce));
    }
    void changeMap(WorldState world = {}) {
        host.changeMap("flat", makeFlatMap(), std::move(world));
    }
    void goLive() {
        for (int t = 0; t < 1000 && host.match().phase != MatchPhase::k_live; ++t) {
            if (!host.match().ready_forced) host.forceReady(peers.front()->id);
            step();
        }
        ASSERT_EQ(host.match().phase, MatchPhase::k_live) << "setup: it never went live";
    }
    void kill(Peer& p) {
        p.stream.send(encodeSuicideRequest());
        for (int t = 0; t < 10 && hasBody(p); ++t) step();
        ASSERT_FALSE(hasBody(p)) << "setup: it never died";
    }

    bool hasBody(Peer const& p) const { return hasAgent(host.state(), p.id); }
    bool delayed(Peer const& p) const { return host.joinerDelayed(p.peer); }

    // `p` turns delayed with the `ticks`-th tick from now on: false one tick before, true one
    // after.
    void expectDelayedAfter(Peer const& p, std::int64_t ticks) {
        ASSERT_NO_FATAL_FAILURE(expectLiveFor(p, ticks - 1));
        run(2);
        EXPECT_TRUE(delayed(p)) << "its time is used up";
    }
    void expectLiveFor(Peer const& p, std::int64_t ticks) {
        for (std::int64_t t = 1; t <= ticks; ++t) {
            step();
            ASSERT_FALSE(delayed(p)) << "after " << t << " of " << ticks << " ticks";
        }
    }
};

// Nothing in the match ends a warmup or a round by itself.
ModeRules endless(ModeKind kind, std::uint32_t warmup_s = 600) {
    ModeRules rules = rulesFor(kind);
    rules.warmup_s = warmup_s;
    rules.time_limit_s = 0;
    return rules;
}

// --- the limit ----------------------------------------------------------------------------------

TEST(GameHostBodilessDelayTest, APickWithoutASpawnIsLiveForTheLimitAndThenDelayed) {
    for (ModeKind const kind : {ModeKind::k_ctf, ModeKind::k_tdm}) {
        for (bool const with_id : {false, true}) {
            SCOPED_TRACE(std::string(modeName(kind)) + (with_id ? " with" : " without") +
                         " an agent id");
            Rig rig(endless(kind));
            Peer& p = rig.bodilessOnTeamOne(with_id);
            ASSERT_NO_FATAL_FAILURE(rig.expectDelayedAfter(p, k_limit));
            EXPECT_EQ(rig.host.spectatorDelayed(p.id), with_id);
        }
    }
}

TEST(GameHostBodilessDelayTest, ADeathAfterAMapChangeWithoutANewRequestStartsTheLimit) {
    Rig rig(endless(ModeKind::k_tdm));
    Peer& p = rig.player(1, 0);
    WorldState world;
    world.agents = {makeAgent(0.0, 0.0, p.id)};
    world.agents[0].spawn.team_id = 1;
    rig.changeMap(world);
    rig.run(300);
    ASSERT_TRUE(rig.hasBody(p)) << "setup: it stands on the new map";
    ASSERT_NO_FATAL_FAILURE(rig.kill(p));
    // The tick of the death was the first one without a body.
    ASSERT_NO_FATAL_FAILURE(rig.expectDelayedAfter(p, k_limit - 1));
}

TEST(GameHostBodilessDelayTest, ABodyEndsTheDelayAndGivesTheFullTimeAgain) {
    for (bool const with_id : {false, true}) {
        SCOPED_TRACE(with_id);
        Rig rig(endless(ModeKind::k_tdm));
        Peer& p = rig.bodilessOnTeamOne(with_id);
        rig.run(k_limit + 1);
        ASSERT_TRUE(rig.delayed(p)) << "setup";
        rig.requestBody(p, 3000);
        rig.run(3);
        ASSERT_TRUE(rig.hasBody(p)) << "a delayed joiner on a team gets its body";
        EXPECT_FALSE(rig.delayed(p));
        rig.changeMap();  // takes every body
        ASSERT_NO_FATAL_FAILURE(rig.expectDelayedAfter(p, k_limit));
    }
}

TEST(GameHostBodilessDelayTest, ABodyBeforeTheLimitStartsTheTimeOver) {
    Rig rig(endless(ModeKind::k_tdm));
    Peer& p = rig.bodilessOnTeamOne(/*with_id=*/false);
    rig.run(k_limit / 2);
    rig.requestBody(p, 3000);
    rig.run(3);
    ASSERT_TRUE(rig.hasBody(p)) << "setup";
    rig.changeMap();
    ASSERT_NO_FATAL_FAILURE(rig.expectDelayedAfter(p, k_limit));
}

// --- what does not lengthen the time ------------------------------------------------------------

class GameHostBodilessTimeRunsOnTest : public ::testing::TestWithParam<bool> {
   protected:
    static constexpr std::int64_t k_used = k_limit / 4;

    GameHostBodilessTimeRunsOnTest() : m_p(m_rig.bodilessOnTeamOne(GetParam())) {
        m_rig.run(k_used);
        EXPECT_FALSE(m_rig.delayed(m_p)) << "setup";
    }

    Rig m_rig{endless(ModeKind::k_tdm)};
    Peer& m_p;
};

TEST_P(GameHostBodilessTimeRunsOnTest, ThroughSpectatingAndPickingAgain) {
    Rig::spectate(m_p);
    m_rig.run(200);
    EXPECT_TRUE(m_rig.delayed(m_p)) << "a spectator is delayed at once";
    Rig::pick(m_p, 1);
    ASSERT_NO_FATAL_FAILURE(m_rig.expectDelayedAfter(m_p, k_limit - k_used));
    // Used up, another round of it brings nothing.
    Rig::spectate(m_p);
    m_rig.run(200);
    Rig::pick(m_p, 1);
    m_rig.run(3);
    EXPECT_TRUE(m_rig.delayed(m_p));
}

TEST_P(GameHostBodilessTimeRunsOnTest, ThroughAPickOfTheOtherTeam) {
    Rig::pick(m_p, 2);
    ASSERT_NO_FATAL_FAILURE(m_rig.expectDelayedAfter(m_p, k_limit - k_used));
}

TEST_P(GameHostBodilessTimeRunsOnTest, ThroughAHelloWithANewNonce) {
    Rig::helloAgain(m_p, 77);
    ASSERT_NO_FATAL_FAILURE(m_rig.expectDelayedAfter(m_p, k_limit - k_used));
    EXPECT_EQ(m_rig.host.joinerCount(), 1u) << "setup: it is the same joiner";
}

TEST_P(GameHostBodilessTimeRunsOnTest, ThroughAMapChange) {
    m_rig.changeMap();
    ASSERT_NO_FATAL_FAILURE(m_rig.expectDelayedAfter(m_p, k_limit - k_used));
}

TEST_P(GameHostBodilessTimeRunsOnTest, ThroughAModeChangeThatKeepsItsTeam) {
    m_rig.host.setModeRules(endless(ModeKind::k_ctf));
    m_rig.changeMap();
    m_rig.host.resetTeamsForNewMode();
    ASSERT_FALSE(m_rig.delayed(m_p)) << "setup: it kept its team";
    ASSERT_NO_FATAL_FAILURE(m_rig.expectDelayedAfter(m_p, k_limit - k_used));
}

INSTANTIATE_TEST_SUITE_P(WithAndWithoutAnId, GameHostBodilessTimeRunsOnTest, ::testing::Bool(),
                         [](auto const& info) { return info.param ? "WithId" : "WithoutId"; });

// --- not owed a body ----------------------------------------------------------------------------

// A shootout with a round running: `rival` fights alone for team 2, one of team 1's two players
// fights and the other, whose spawn request is on record, waits for its turn.
struct ShootoutRig {
    Rig rig{rules()};
    Peer* fighter = nullptr;
    Peer* waiter = nullptr;
    Peer* rival = nullptr;

    static ModeRules rules() {
        ModeRules rules = endless(ModeKind::k_shootout, 0);
        rules.intermission_s = 600;
        return rules;
    }

    ShootoutRig() {
        Peer& a = rig.player(1, -3000);
        Peer& b = rig.player(1, -9000);
        rival = &rig.player(2, 3000);
        rig.goLive();
        rig.run(3);
        fighter = rig.hasBody(a) ? &a : &b;
        waiter = rig.hasBody(a) ? &b : &a;
        EXPECT_TRUE(rig.hasBody(*fighter)) << "setup";
        EXPECT_FALSE(rig.hasBody(*waiter)) << "setup";
    }
    void expectTheRoundStillRuns() const {
        EXPECT_EQ(rig.host.match().phase, MatchPhase::k_live) << "setup: the round ended";
    }
};

TEST(GameHostNotOwedABodyTest, AShootoutPlayerThatAskedAndWaitsForItsTurnIsNeverDelayed) {
    ShootoutRig s;
    ASSERT_NO_FATAL_FAILURE(s.rig.expectLiveFor(*s.waiter, k_limit + 100));
    s.expectTheRoundStillRuns();
    EXPECT_FALSE(s.rig.hasBody(*s.waiter)) << "setup: it still waits";
}

TEST(GameHostNotOwedABodyTest, AnEliminatedShootoutPlayerIsNeverDelayedWhileTheRoundRuns) {
    ShootoutRig s;
    ASSERT_NO_FATAL_FAILURE(s.rig.kill(*s.fighter));
    ASSERT_NO_FATAL_FAILURE(s.rig.expectLiveFor(*s.fighter, k_limit + 100));
    s.expectTheRoundStillRuns();
    EXPECT_FALSE(s.rig.hasBody(*s.fighter)) << "setup: it is out";
}

TEST(GameHostNotOwedABodyTest, AShootoutPlayerThatAskedIsNotDelayedInTheIntermissionEither) {
    ShootoutRig s;
    ASSERT_NO_FATAL_FAILURE(s.rig.kill(*s.rival));
    s.rig.run(3);
    ASSERT_EQ(s.rig.host.match().phase, MatchPhase::k_intermission) << "setup: the round is over";
    ASSERT_NO_FATAL_FAILURE(s.rig.expectLiveFor(*s.waiter, k_limit + 100));
    EXPECT_FALSE(s.rig.delayed(*s.rival)) << "the one that fell";
    EXPECT_EQ(s.rig.host.match().phase, MatchPhase::k_intermission) << "setup";
    EXPECT_FALSE(s.rig.hasBody(*s.waiter)) << "setup";
}

TEST(GameHostNotOwedABodyTest, AShootoutPlayerThatNeverAskedIsDelayedAfterTheLimit) {
    ShootoutRig s;
    Peer& idless = s.rig.hello();
    Rig::pick(idless, 1);
    ASSERT_NO_FATAL_FAILURE(s.rig.expectDelayedAfter(idless, k_limit));
    s.expectTheRoundStillRuns();
}

// With an agent id: the map change takes the request it made.
TEST(GameHostNotOwedABodyTest, AShootoutPlayerWithoutARequestSinceTheMapChangeIsDelayed) {
    Rig rig(endless(ModeKind::k_shootout, 0));
    Peer& fighter = rig.player(1, -3000);
    Peer& p = rig.player(1, -9000);
    Peer& rival = rig.player(2, 3000);
    rig.changeMap();
    std::int64_t ticks = 0;
    Rig::requestBody(fighter, -3000);
    Rig::requestBody(rival, 3000);
    for (; ticks < 1000 && rig.host.match().phase != MatchPhase::k_live; ++ticks) {
        if (!rig.host.match().ready_forced) rig.host.forceReady(fighter.id);
        rig.step();
    }
    ASSERT_EQ(rig.host.match().phase, MatchPhase::k_live) << "setup";
    ASSERT_NO_FATAL_FAILURE(rig.expectDelayedAfter(p, k_limit - ticks));
    EXPECT_FALSE(rig.hasBody(p)) << "setup";
    EXPECT_EQ(rig.host.match().phase, MatchPhase::k_live) << "setup";
}

// tdm, live, team 1 without lives: `dead` had the last one, `alive` still stands for the team.
struct NoLivesRig {
    Rig rig;
    Peer* dead = nullptr;

    // With `forget` every spawn request is off the record before the death.
    explicit NoLivesRig(bool forget = false) : rig(oneLife()) {
        dead = &rig.player(1, -3000);
        (void)rig.player(1, -9000);
        (void)rig.player(2, 3000);
        rig.goLive();
        if (forget) rig.host.resetTeamsForNewMode();
        EXPECT_TRUE(rig.hasBody(*dead)) << "setup";
        rig.kill(*dead);
        expectOutOfLives();
    }
    static ModeRules oneLife() {
        ModeRules rules = endless(ModeKind::k_tdm, 0);
        rules.score_limit = 1;
        return rules;
    }
    void expectOutOfLives() const {
        EXPECT_EQ(rig.host.match().phase, MatchPhase::k_live) << "setup: the match ended";
        EXPECT_EQ(rig.host.match().team_scores[1], 0) << "setup: team 1 has lives";
        EXPECT_FALSE(rig.hasBody(*dead)) << "setup";
    }
};

TEST(GameHostNotOwedABodyTest, AskedOnATeamOutOfLivesNobodyIsDelayed) {
    NoLivesRig n;
    Peer& idless = n.rig.hello();
    Rig::pick(idless, 1);
    n.rig.step();
    Rig::requestBody(idless, -6000);
    n.rig.run(3);
    ASSERT_EQ(idless.refusals, std::vector{RespawnRefusalReason::k_no_lives}) << "setup";
    ASSERT_EQ(idless.id, k_unspawned_agent_id) << "setup";
    ASSERT_NO_FATAL_FAILURE(n.rig.expectLiveFor(*n.dead, k_limit + 100));
    EXPECT_FALSE(n.rig.delayed(idless)) << "refused for the lives without an agent id";
    n.expectOutOfLives();
}

TEST(GameHostNotOwedABodyTest, NeverAskedOnATeamOutOfLivesIsDelayedAfterTheLimit) {
    NoLivesRig n(/*forget=*/true);
    Peer& idless = n.rig.hello();
    Rig::pick(idless, 1);
    ASSERT_NO_FATAL_FAILURE(n.rig.expectDelayedAfter(idless, k_limit));
    EXPECT_TRUE(n.rig.delayed(*n.dead)) << "with an agent id, without a body for longer";
    n.expectOutOfLives();
}

TEST(GameHostNotOwedABodyTest, TheTimeWithoutAClaimToABodyIsLeftOutOfTheTotal) {
    NoLivesRig n;
    Peer& idless = n.rig.hello();
    constexpr std::int64_t k_used = k_limit / 4;
    Rig::pick(idless, 1);
    n.rig.run(k_used);
    Rig::requestBody(idless, -6000);
    ASSERT_NO_FATAL_FAILURE(n.rig.expectLiveFor(idless, k_limit));
    n.expectOutOfLives();
    n.rig.changeMap();  // forgets the request: it is owed a body again
    ASSERT_NO_FATAL_FAILURE(n.rig.expectDelayedAfter(idless, k_limit - k_used));
}

TEST(GameHostNotOwedABodyTest, AFullSuitDoesNotStopTheTime) {
    ModeRules rules = endless(ModeKind::k_tdm);
    rules.suit_cap_thirds = {3, 3, 1};  // one heavy among two players
    Rig rig(rules);
    (void)rig.player(1, -3000, suit::SuitType::k_heavy);
    Peer& p = rig.hello();
    Rig::pick(p, 1);
    rig.step();
    Rig::requestBody(p, 3000, suit::SuitType::k_heavy);
    ASSERT_NO_FATAL_FAILURE(rig.expectDelayedAfter(p, k_limit - 1));
    EXPECT_EQ(p.refusals, std::vector{RespawnRefusalReason::k_suit_full}) << "setup";
}

// --- never delayed on a team --------------------------------------------------------------------

TEST(GameHostNeverDelayedOnATeamTest, WithoutADelay) {
    for (bool const with_id : {false, true}) {
        SCOPED_TRACE(with_id);
        Rig rig(endless(ModeKind::k_tdm), /*delay_s=*/0);
        Peer& p = rig.bodilessOnTeamOne(with_id);
        ASSERT_NO_FATAL_FAILURE(rig.expectLiveFor(p, k_limit + 100));
    }
}

TEST(GameHostNeverDelayedOnATeamTest, AsAnAdmin) {
    for (bool const with_id : {false, true}) {
        SCOPED_TRACE(with_id);
        Rig rig(endless(ModeKind::k_tdm));
        Peer& p = rig.bodilessOnTeamOne(with_id);
        rig.step();
        p.stream.send(encodeChat(ChatMessage{ChatScope::k_all, "/admin " + k_password}));
        ASSERT_NO_FATAL_FAILURE(rig.expectLiveFor(p, k_limit + 100));
    }
}

TEST(GameHostNeverDelayedOnATeamTest, InALadderMode) {
    for (ModeKind const kind : {ModeKind::k_duel, ModeKind::k_slice_wars}) {
        SCOPED_TRACE(modeName(kind));
        Rig rig(endless(kind));
        Peer& p = rig.hello();
        Rig::pick(p, 1);
        ASSERT_NO_FATAL_FAILURE(rig.expectLiveFor(p, k_limit + 100));
    }
}

TEST(GameHostNeverDelayedOnATeamTest, ALadderModeLiftsAUsedUpTimeAndAddsNothingToIt) {
    Rig rig(endless(ModeKind::k_tdm));
    Peer& p = rig.bodilessOnTeamOne(/*with_id=*/false);
    constexpr std::int64_t k_used = k_limit / 4;
    rig.run(k_used);
    rig.host.setModeRules(endless(ModeKind::k_duel));
    ASSERT_NO_FATAL_FAILURE(rig.expectLiveFor(p, k_limit));
    rig.host.setModeRules(endless(ModeKind::k_tdm));
    ASSERT_NO_FATAL_FAILURE(rig.expectDelayedAfter(p, k_limit - k_used));
    rig.host.setModeRules(endless(ModeKind::k_duel));
    EXPECT_FALSE(rig.delayed(p));
}

}  // namespace
}  // namespace unbound
