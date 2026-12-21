/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/peer.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/match.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// GameHost's death respawn: a dead ego or joiner gets a held spawn-factory body at its last spawn
// request in the death's tick, or a typed k_respawn_refused; over a LoopbackLink.
namespace unbound {
namespace {

constexpr std::int64_t k_long_hold_ns = 20'000'000'000;

// One test-side joiner: its endpoint, its reliable stream and what it has seen.
struct Joiner {
    Channel* channel = nullptr;
    ReliableStream stream;
    std::int64_t now = 0;
    SpawnRequestData first_request{defaultLoadout(suit::SuitType::k_light), 0, 0};
    std::uint64_t id = k_unspawned_agent_id;
    // The first request goes out once, on the first id-less Welcome.
    bool requested = false;
    int real_welcomes = 0;
    int idless_welcomes = 0;
    // idless_welcomes when the first request went out.
    int idless_at_request = 0;
    std::vector<RespawnRefusalReason> refusals;

    void sendReliable(std::vector<std::byte> payload) {
        stream.send(std::move(payload));
        for (std::vector<std::byte>& dg : stream.drainOutgoing(++now)) channel->send(std::move(dg));
    }
};

struct Rig {
    LoopbackLink link;
    GameHost host;
    std::vector<std::unique_ptr<Joiner>> joiners;
    bool ego_fires = false;
    int ego_tick = 0;

    explicit Rig(std::int64_t hold_ns = k_long_hold_ns, bool ego_body = true)
        : host(
              makeFlatMap(),
              [ego_body] {
                  WorldState initial;
                  if (ego_body) initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
                  return initial;
              }(),
              &link.server(),
              [hold_ns](Loadout const& loadout, double x, double y) {
                  PlayerState p = makeAgent(x, y, 0, loadout.suit);
                  p.live.vitals.spawn_hold_remaining_ns = hold_ns * ns;
                  return p;
              },
              256, 5) {
        host.setSpawnReservationDistance(0.0);
    }

    void receive(Joiner& j) {
        for (auto& [from, dg] : j.channel->receive()) {
            try {
                std::vector<std::vector<std::byte>> inner;
                j.stream.unwrap(std::move(dg), &inner);
                for (std::vector<std::byte> const& m : inner) {
                    MessageType const type = messageType(m);
                    if (type == MessageType::k_respawn_refused) {
                        j.refusals.push_back(decodeRespawnRefused(m));
                    }
                    if (type != MessageType::k_welcome) continue;
                    std::uint64_t const id = decodeWelcomeAgentId(m);
                    if (id == k_unspawned_agent_id) {
                        ++j.idless_welcomes;
                        if (j.id == k_unspawned_agent_id && !j.requested) {
                            j.requested = true;
                            j.idless_at_request = j.idless_welcomes;
                            j.channel->send(encodeSpawnRequest(j.first_request));
                        }
                    } else {
                        j.id = id;
                        ++j.real_welcomes;
                    }
                }
            } catch (std::exception const&) {
            }
        }
        for (std::vector<std::byte>& out : j.stream.drainOutgoing(++j.now)) {
            j.channel->send(std::move(out));
        }
    }

    void step() {
        link.advance();
        host.poll();
        if (ego_fires) host.setLocalInput(egoInput(ego_tick++));
        host.tick();
        link.advance();
        for (std::unique_ptr<Joiner>& j : joiners) receive(*j);
    }

    void run(int ticks) {
        for (int t = 0; t < ticks; ++t) step();
    }

    Joiner& join(SpawnRequestData const& request, std::optional<std::uint8_t> team = std::nullopt) {
        auto j = std::make_unique<Joiner>();
        std::size_t const index = joiners.size();
        j->channel = index == 0 ? &link.client(0) : &link.addClient();
        j->first_request = request;
        Joiner& ref = *j;
        joiners.push_back(std::move(j));
        ref.channel->send(encodeHello());
        if (team) {
            ref.sendReliable(
                encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, *team}));
        }
        for (int t = 0; t < 200 && ref.id == k_unspawned_agent_id; ++t) step();
        return ref;
    }

    [[nodiscard]] PlayerState const* body(std::uint64_t id) const {
        for (PlayerState const& a : host.state().agents) {
            if (a.spawn.agent_id == id) return &a;
        }
        return nullptr;
    }

    [[nodiscard]] bool diedThisTick(std::uint64_t id) const {
        return std::ranges::any_of(host.events().deaths,
                                   [&](DeathEvent const& d) { return d.victim == id; });
    }

    // Steps until `id` dies (at most `limit` ticks); true when it died. The last tick stepped is
    // the death's tick.
    bool stepUntilDeath(std::uint64_t id, int limit = 60) {
        for (int t = 0; t < limit; ++t) {
            step();
            if (diedThisTick(id)) return true;
        }
        return false;
    }
};

SpawnRequestData requestAt(std::int64_t x_mm, suit::SuitType suit = suit::SuitType::k_light) {
    return SpawnRequestData{defaultLoadout(suit), x_mm, 0};
}

void expectSamePlace(PlayerState const& a, PlayerState const& b) {
    EXPECT_QUANTITY_EQ(a.live.body.position.x, b.live.body.position.x);
    EXPECT_QUANTITY_EQ(a.live.body.position.z, b.live.body.position.z);
}

ModeRules ffaRules() {
    ModeRules rules = rulesFor(ModeKind::k_ffa);
    rules.time_limit_s = 0;
    return rules;
}

// --- Held body at the last request -----------------------------------------------------------

TEST(DeathRespawnTest, AKilledJoinerHasAHeldBodyAtItsLastRequestInTheDeathsTick) {
    Rig rig;
    rig.host.setModeRules(ffaRules());
    Joiner& j = rig.join(requestAt(2000, suit::SuitType::k_medium));
    ASSERT_NE(j.id, k_unspawned_agent_id);
    rig.run(2);
    ASSERT_NE(rig.body(j.id), nullptr);
    PlayerState const before = *rig.body(j.id);
    int const welcomes = j.real_welcomes;

    j.sendReliable(encodeSuicideRequest());
    ASSERT_TRUE(rig.stepUntilDeath(j.id));

    PlayerState const* held = rig.body(j.id);
    ASSERT_NE(held, nullptr) << "the body is given in the death's own tick";
    EXPECT_TRUE(held->spawn.hold_until_release);
    EXPECT_EQ(held->spawn.suit_type, suit::SuitType::k_medium);
    expectSamePlace(before, *held);
    rig.run(2);
    EXPECT_EQ(j.real_welcomes, welcomes + 1);
    EXPECT_TRUE(j.refusals.empty());
}

TEST(DeathRespawnTest, AReserveOnlyRepickWhileAliveIsWhereAndWhatTheDeathRespawns) {
    Rig rig;
    rig.host.setModeRules(ffaRules());
    Joiner& j = rig.join(requestAt(-2000, suit::SuitType::k_light));
    ASSERT_NE(j.id, k_unspawned_agent_id);
    Joiner& probe = rig.join(requestAt(3000, suit::SuitType::k_medium));
    ASSERT_NE(probe.id, k_unspawned_agent_id);
    rig.run(2);
    ASSERT_NE(rig.body(probe.id), nullptr);
    PlayerState const there = *rig.body(probe.id);

    SpawnRequestData repick = requestAt(3000, suit::SuitType::k_medium);
    repick.reserve_only = true;
    j.channel->send(encodeSpawnRequest(repick));
    rig.run(2);
    ASSERT_NE(rig.body(j.id), nullptr);
    ASSERT_EQ(rig.body(j.id)->spawn.suit_type, suit::SuitType::k_light)
        << "test setup: a reserve-only pick keeps the live body";

    j.sendReliable(encodeSuicideRequest());
    ASSERT_TRUE(rig.stepUntilDeath(j.id));
    PlayerState const* held = rig.body(j.id);
    ASSERT_NE(held, nullptr);
    EXPECT_TRUE(held->spawn.hold_until_release);
    EXPECT_EQ(held->spawn.suit_type, suit::SuitType::k_medium);
    expectSamePlace(there, *held);
    rig.run(2);
    EXPECT_TRUE(j.refusals.empty()) << "a reserve-only request never sends a refusal";
}

TEST(DeathRespawnTest, TheHeldBodyCarriesTheFactorysHold) {
    Rig rig;
    rig.host.setModeRules(ffaRules());
    Joiner& j = rig.join(requestAt(1000));
    ASSERT_NE(j.id, k_unspawned_agent_id);
    rig.run(2);
    j.sendReliable(encodeSuicideRequest());
    ASSERT_TRUE(rig.stepUntilDeath(j.id));
    ASSERT_NE(rig.body(j.id), nullptr);
    // The factory's hold, unstepped: the death respawn ran after the death tick's step.
    EXPECT_QUANTITY_EQ(rig.body(j.id)->live.vitals.spawn_hold_remaining_ns, k_long_hold_ns * ns);
}

TEST(DeathRespawnTest, TheEgoAfterARespawnLocalGetsAHeldBodyAndNoRefusalCount) {
    Rig rig;
    rig.host.setModeRules(ffaRules());
    rig.host.respawnLocal(makeAgent(1500.0, 5000.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0}, false);
    rig.run(2);
    ASSERT_NE(rig.body(k_ego_agent_id), nullptr);
    std::uint32_t const refusals = rig.host.localRespawnRefusals();

    ASSERT_TRUE(rig.host.killLocal());
    rig.step();
    ASSERT_TRUE(rig.diedThisTick(k_ego_agent_id));
    ASSERT_NE(rig.body(k_ego_agent_id), nullptr);
    EXPECT_TRUE(rig.body(k_ego_agent_id)->spawn.hold_until_release);
    EXPECT_EQ(rig.host.localRespawnRefusals(), refusals);
}

TEST(DeathRespawnTest, TheEgoThatNeverPickedStaysDeadAndCountsNothing) {
    Rig rig;
    rig.host.setModeRules(ffaRules());
    rig.run(2);
    ASSERT_NE(rig.body(k_ego_agent_id), nullptr) << "test setup: the pre-composed ego body";

    ASSERT_TRUE(rig.host.killLocal());
    rig.step();
    ASSERT_TRUE(rig.diedThisTick(k_ego_agent_id));
    EXPECT_EQ(rig.body(k_ego_agent_id), nullptr);
    EXPECT_EQ(rig.host.localRespawnRefusals(), 0U);
}

TEST(DeathRespawnTest, ADeadBotGetsNoBodyAndNobodyIsSentAnything) {
    Rig rig;
    rig.host.setModeRules(ffaRules());
    Joiner& j = rig.join(requestAt(-4000));
    ASSERT_NE(j.id, k_unspawned_agent_id);
    PlayerState bot = makeAgent(6000.0, 1500.0, 0);
    bot.live.vitals.armor = 1;
    bot.live.vitals.shield = 0;
    std::uint64_t const bot_id = rig.host.addBot(bot);
    rig.run(2);
    ASSERT_NE(rig.body(bot_id), nullptr);
    int const welcomes = j.real_welcomes;

    rig.ego_fires = true;
    ASSERT_TRUE(rig.stepUntilDeath(bot_id, 400)) << "test setup: the ego never killed the bot";
    EXPECT_EQ(rig.body(bot_id), nullptr);
    rig.ego_fires = false;
    rig.run(3);
    EXPECT_EQ(rig.body(bot_id), nullptr);
    EXPECT_EQ(j.real_welcomes, welcomes);
    EXPECT_TRUE(j.refusals.empty());
}

TEST(DeathRespawnTest, AShootoutRunsNoDeathRespawn) {
    Rig rig;
    ModeRules rules = rulesFor(ModeKind::k_shootout);
    rules.time_limit_s = 0;
    rig.host.setModeRules(rules);
    ASSERT_TRUE(rig.host.requestLocalTeam(1));
    rig.host.respawnLocal(makeAgent(0.0, 5000.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0}, false);
    Joiner& j = rig.join(requestAt(2000), 2);
    ASSERT_NE(j.id, k_unspawned_agent_id);
    rig.run(2);
    ASSERT_NE(rig.body(j.id), nullptr) << "test setup: the joiner has a body";
    ASSERT_NE(rig.body(k_ego_agent_id), nullptr) << "test setup: the ego has a body";
    int const welcomes = j.real_welcomes;

    j.sendReliable(encodeSuicideRequest());
    ASSERT_TRUE(rig.stepUntilDeath(j.id));
    EXPECT_EQ(rig.body(j.id), nullptr);
    ASSERT_TRUE(rig.host.killLocal());
    rig.step();
    ASSERT_TRUE(rig.diedThisTick(k_ego_agent_id));
    EXPECT_EQ(rig.body(k_ego_agent_id), nullptr);
    rig.run(2);
    EXPECT_EQ(rig.body(j.id), nullptr);
    EXPECT_EQ(j.real_welcomes, welcomes);
    EXPECT_TRUE(j.refusals.empty());
}

// --- Refusals -----------------------------------------------------------------------------------

ModeRules oneLifeTdm() {
    ModeRules rules = rulesFor(ModeKind::k_tdm);
    rules.score_limit = 1;
    rules.warmup_s = 0;
    rules.time_limit_s = 0;
    return rules;
}

// The ego and joiner `ally` on team 1, `enemy` on team 2, the match live with one life a team.
struct LivesRig {
    Rig rig;
    Joiner* ally = nullptr;
    Joiner* enemy = nullptr;

    LivesRig() {
        rig.host.setModeRules(oneLifeTdm());
        EXPECT_TRUE(rig.host.requestLocalTeam(1));
        rig.host.respawnLocal(makeAgent(0.0, 5000.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0}, false);
        ally = &rig.join(requestAt(-3000), 1);
        enemy = &rig.join(requestAt(3000), 2);
        rig.host.forceReady(k_ego_agent_id);
        for (int t = 0; t < 400 && rig.host.match().phase != MatchPhase::k_live; ++t) rig.step();
    }
};

TEST(DeathRespawnTest, AJoinerOfATeamOutOfLivesGetsNoBodyAndOneNoLivesRefusal) {
    LivesRig l;
    ASSERT_EQ(l.rig.host.match().phase, MatchPhase::k_live);
    ASSERT_NE(l.rig.body(l.ally->id), nullptr);
    std::uint32_t const ego_refusals = l.rig.host.localRespawnRefusals();

    l.ally->sendReliable(encodeSuicideRequest());
    ASSERT_TRUE(l.rig.stepUntilDeath(l.ally->id));
    ASSERT_EQ(l.rig.host.match().phase, MatchPhase::k_live) << "the ego still stands for team 1";
    ASSERT_EQ(l.rig.host.match().team_scores[1], 0);
    EXPECT_EQ(l.rig.body(l.ally->id), nullptr);
    l.rig.run(3);
    EXPECT_EQ(l.rig.body(l.ally->id), nullptr);
    EXPECT_EQ(l.ally->refusals,
              std::vector<RespawnRefusalReason>{RespawnRefusalReason::k_no_lives});
    EXPECT_TRUE(l.enemy->refusals.empty());
    EXPECT_EQ(l.rig.host.localRespawnRefusals(), ego_refusals);
}

TEST(DeathRespawnTest, TheEgoOfATeamOutOfLivesGetsNoBodyAndCountsOneRefusal) {
    LivesRig l;
    ASSERT_EQ(l.rig.host.match().phase, MatchPhase::k_live);
    ASSERT_NE(l.rig.body(k_ego_agent_id), nullptr);
    std::uint32_t const ego_refusals = l.rig.host.localRespawnRefusals();

    ASSERT_TRUE(l.rig.host.killLocal());
    l.rig.step();
    ASSERT_TRUE(l.rig.diedThisTick(k_ego_agent_id));
    ASSERT_EQ(l.rig.host.match().phase, MatchPhase::k_live) << "the ally still stands for team 1";
    EXPECT_EQ(l.rig.body(k_ego_agent_id), nullptr);
    EXPECT_EQ(l.rig.host.localRespawnRefusals(), ego_refusals + 1);
    l.rig.run(2);
    EXPECT_TRUE(l.ally->refusals.empty());
}

// Two joiners on team 1 (the ego on team 2), heavy capped at one third: one heavy fits.
ModeRules heavyCapTdm() {
    ModeRules rules = rulesFor(ModeKind::k_tdm);
    rules.suit_cap_thirds = {3, 3, 1};
    rules.warmup_s = 600;
    rules.time_limit_s = 0;
    return rules;
}

TEST(DeathRespawnTest, ADeathWhoseRequestedSuitIsAtTheCapIsRefusedSuitFull) {
    Rig rig;
    rig.host.setModeRules(heavyCapTdm());
    ASSERT_TRUE(rig.host.requestLocalTeam(2));
    Joiner& heavy = rig.join(requestAt(-3000, suit::SuitType::k_heavy), 1);
    Joiner& j = rig.join(requestAt(3000, suit::SuitType::k_medium), 1);
    ASSERT_NE(heavy.id, k_unspawned_agent_id);
    ASSERT_NE(j.id, k_unspawned_agent_id);
    rig.run(2);
    ASSERT_NE(rig.body(heavy.id), nullptr);
    ASSERT_EQ(rig.body(heavy.id)->spawn.suit_type, suit::SuitType::k_heavy);
    SpawnRequestData repick = requestAt(3000, suit::SuitType::k_heavy);
    repick.reserve_only = true;
    j.channel->send(encodeSpawnRequest(repick));
    rig.run(2);
    ASSERT_NE(rig.body(j.id), nullptr);
    ASSERT_TRUE(j.refusals.empty()) << "a reserve-only request never sends a refusal";

    j.sendReliable(encodeSuicideRequest());
    ASSERT_TRUE(rig.stepUntilDeath(j.id));
    EXPECT_EQ(rig.body(j.id), nullptr);
    rig.run(2);
    EXPECT_EQ(j.refusals, std::vector<RespawnRefusalReason>{RespawnRefusalReason::k_suit_full});
    EXPECT_TRUE(heavy.refusals.empty());
}

TEST(DeathRespawnTest, ANonReserveRequestOverTheSuitCapSendsSuitFullAndStillAWelcome) {
    Rig rig;
    rig.host.setModeRules(heavyCapTdm());
    ASSERT_TRUE(rig.host.requestLocalTeam(2));
    Joiner& heavy = rig.join(requestAt(-3000, suit::SuitType::k_heavy), 1);
    ASSERT_NE(heavy.id, k_unspawned_agent_id);
    rig.run(2);
    ASSERT_NE(rig.body(heavy.id), nullptr);

    Joiner& second = rig.join(requestAt(3000, suit::SuitType::k_heavy), 1);
    rig.run(3);
    EXPECT_GT(second.idless_welcomes, second.idless_at_request)
        << "the refused request is still answered with an id-less Welcome";
    EXPECT_EQ(second.id, k_unspawned_agent_id) << "the refused joiner has no body";
    EXPECT_EQ(second.refusals,
              std::vector<RespawnRefusalReason>{RespawnRefusalReason::k_suit_full});
}

// --- Warmup go-live and release -----------------------------------------------------------------

ModeRules shortWarmupFfa() {
    ModeRules rules = ffaRules();
    rules.warmup_s = 1;
    return rules;
}

// Builds the rig with one joiner, readies the ego; returns the rig ready to step toward live.
std::unique_ptr<Rig> warmupRig(Joiner*& out) {
    auto rig = std::make_unique<Rig>();
    rig->host.setModeRules(shortWarmupFfa());
    rig->host.respawnLocal(makeAgent(0.0, 5000.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0}, false);
    out = &rig->join(requestAt(2000));
    rig->run(2);
    rig->host.forceReady(k_ego_agent_id);
    return rig;
}

TEST(DeathRespawnTest, ADeathInTheGoLiveTickEndsWithTheHeldBody) {
    // A dry run finds how many ticks after readying the go-live tick is; the same deterministic
    // setup then has the joiner die in that tick.
    int go_live_after = -1;
    {
        Joiner* j = nullptr;
        std::unique_ptr<Rig> dry = warmupRig(j);
        ASSERT_EQ(dry->host.match().phase, MatchPhase::k_warmup);
        for (int t = 1; t <= 2000; ++t) {
            dry->step();
            if (dry->host.match().phase == MatchPhase::k_live) {
                go_live_after = t;
                break;
            }
        }
    }
    ASSERT_GT(go_live_after, 2) << "test setup: the warmup never went live";

    Joiner* j = nullptr;
    std::unique_ptr<Rig> rig = warmupRig(j);
    bool died_at_go_live = false;
    for (int t = 1; t <= go_live_after + 4 && !died_at_go_live; ++t) {
        // A reliable suicide sent now arrives with the next tick's poll.
        if (t == go_live_after) j->sendReliable(encodeSuicideRequest());
        rig->step();
        if (rig->diedThisTick(j->id)) {
            ASSERT_EQ(t, go_live_after) << "test setup: the death missed the go-live tick";
            ASSERT_EQ(rig->host.match().phase, MatchPhase::k_live);
            died_at_go_live = true;
        }
    }
    ASSERT_TRUE(died_at_go_live);
    PlayerState const* held = rig->body(j->id);
    ASSERT_NE(held, nullptr) << "go-live first, then the death respawn";
    EXPECT_TRUE(held->spawn.hold_until_release);
}

TEST(DeathRespawnTest, AReleasedHeldBodyBecomesLiveOnceTheHoldRunsOut) {
    constexpr std::int64_t k_short_hold_ns = 100'000'000;
    Rig rig(k_short_hold_ns);
    rig.host.setModeRules(ffaRules());
    Joiner& j = rig.join(requestAt(1000));
    ASSERT_NE(j.id, k_unspawned_agent_id);
    rig.run(2);
    j.sendReliable(encodeSuicideRequest());
    ASSERT_TRUE(rig.stepUntilDeath(j.id));
    ASSERT_NE(rig.body(j.id), nullptr);
    ASSERT_TRUE(rig.body(j.id)->spawn.hold_until_release);

    int const hold_ticks = static_cast<int>(k_short_hold_ns / k_physics_tick_ns);
    rig.run(hold_ticks + 2);
    ASSERT_NE(rig.body(j.id), nullptr);
    EXPECT_TRUE(rig.body(j.id)->spawn.hold_until_release) << "unreleased, it stays held";

    j.sendReliable(encodeSpawnRelease());
    bool live = false;
    for (int t = 0; t < 2 && !live; ++t) {
        rig.step();
        live = rig.body(j.id) != nullptr && !rig.body(j.id)->spawn.hold_until_release;
    }
    EXPECT_TRUE(live) << "the release must make the held body live within two ticks";
}

// --- Spectators, the round and no request on record ----------------------------------------------

TEST(DeathRespawnTest, ASpectatorsSpawnRequestNeverSendsARefusal) {
    Rig rig;
    rig.host.setModeRules(heavyCapTdm());
    ASSERT_TRUE(rig.host.requestLocalTeam(2));
    Joiner& heavy = rig.join(requestAt(-3000, suit::SuitType::k_heavy), 1);
    Joiner& j = rig.join(requestAt(3000, suit::SuitType::k_medium), 1);
    ASSERT_NE(heavy.id, k_unspawned_agent_id);
    ASSERT_NE(j.id, k_unspawned_agent_id);
    rig.run(2);
    j.sendReliable(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_spectate, 0}));
    rig.run(3);
    ASSERT_EQ(rig.body(j.id), nullptr) << "test setup: the spectator is bodiless";

    j.channel->send(encodeSpawnRequest(requestAt(3000, suit::SuitType::k_heavy)));
    j.channel->send(encodeSpawnRequest(requestAt(3000, suit::SuitType::k_medium)));
    rig.run(4);
    EXPECT_EQ(rig.body(j.id), nullptr);
    EXPECT_TRUE(j.refusals.empty());
}

// The ego (pre-composed, the ladder's first entrant) and joiner `waiter` on team 1, `rival` alone
// on team 2, the shootout live.
struct ShootoutRig {
    Rig rig;
    Joiner* waiter = nullptr;
    Joiner* rival = nullptr;

    ShootoutRig() {
        ModeRules rules = rulesFor(ModeKind::k_shootout);
        rules.warmup_s = 0;
        rules.time_limit_s = 0;
        rules.intermission_s = 1;
        rig.host.setModeRules(rules);
        EXPECT_TRUE(rig.host.requestLocalTeam(1));
        waiter = &rig.join(requestAt(-3000), 1);
        rival = &rig.join(requestAt(3000), 2);
        rig.host.respawnLocal(makeAgent(0.0, 5000.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0}, false);
        rig.host.forceReady(k_ego_agent_id);
        for (int t = 0; t < 1000 && rig.host.match().phase != MatchPhase::k_live; ++t) rig.step();
        rig.run(2);
    }
};

TEST(DeathRespawnTest, AJoinerWaitingInALiveShootoutRoundIsRefusedForTheRound) {
    ShootoutRig s;
    ASSERT_EQ(s.rig.host.match().phase, MatchPhase::k_live);
    ASSERT_EQ(s.rig.body(s.waiter->id), nullptr) << "test setup: the joiner waits in line";

    s.waiter->channel->send(encodeSpawnRequest(requestAt(-3000)));
    s.rig.run(3);
    EXPECT_EQ(s.rig.body(s.waiter->id), nullptr);
    EXPECT_EQ(s.waiter->refusals, std::vector<RespawnRefusalReason>{RespawnRefusalReason::k_round});
    EXPECT_TRUE(s.rival->refusals.empty());
}

TEST(DeathRespawnTest, AnEgoOutOfALiveShootoutRoundCountsARefusedRespawnLocal) {
    ShootoutRig s;
    ASSERT_EQ(s.rig.host.match().phase, MatchPhase::k_live);
    ASSERT_NE(s.rig.body(k_ego_agent_id), nullptr) << "test setup: the ego fights";
    ASSERT_TRUE(s.rig.host.killLocal());
    s.rig.run(3);
    ASSERT_EQ(s.rig.host.match().phase, MatchPhase::k_live) << "test setup: the waiter steps in";
    ASSERT_EQ(s.rig.body(k_ego_agent_id), nullptr);
    std::uint32_t const before = s.rig.host.localRespawnRefusals();
    (void)s.rig.host.takeLocalChat();

    s.rig.host.respawnLocal(makeAgent(0.0, 5000.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0}, false);
    EXPECT_EQ(s.rig.host.localRespawnRefusals(), before + 1);
    EXPECT_EQ(s.rig.body(k_ego_agent_id), nullptr);
    EXPECT_FALSE(s.rig.host.takeLocalChat().empty()) << "the ego gets the refusal line privately";
}

TEST(DeathRespawnTest, AJoinerDyingWithNoRequestOnRecordIsRefusedNoSpot) {
    Rig rig;
    rig.host.setModeRules(ffaRules());
    Joiner& j = rig.join(requestAt(2000));
    ASSERT_NE(j.id, k_unspawned_agent_id);
    rig.run(2);
    rig.host.setModeRules(ffaRules());
    rig.host.resetTeamsForNewMode();
    ASSERT_NE(rig.body(j.id), nullptr) << "test setup: the reset keeps the body";

    j.sendReliable(encodeSuicideRequest());
    ASSERT_TRUE(rig.stepUntilDeath(j.id));
    EXPECT_EQ(rig.body(j.id), nullptr);
    rig.run(2);
    EXPECT_EQ(j.refusals, std::vector<RespawnRefusalReason>{RespawnRefusalReason::k_no_spot});
}

TEST(DeathRespawnTest, AnEgoDyingWithNoRequestOnRecordCountsARefusal) {
    Rig rig;
    rig.host.setModeRules(ffaRules());
    rig.host.respawnLocal(makeAgent(1500.0, 5000.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0}, false);
    rig.run(2);
    rig.host.setModeRules(ffaRules());
    rig.host.resetTeamsForNewMode();
    ASSERT_NE(rig.body(k_ego_agent_id), nullptr) << "test setup: the reset keeps the body";
    std::uint32_t const before = rig.host.localRespawnRefusals();

    ASSERT_TRUE(rig.host.killLocal());
    rig.step();
    ASSERT_TRUE(rig.diedThisTick(k_ego_agent_id));
    EXPECT_EQ(rig.body(k_ego_agent_id), nullptr);
    EXPECT_EQ(rig.host.localRespawnRefusals(), before + 1);
}

// --- Record feed --------------------------------------------------------------------------------

TEST(DeathRespawnTest, ARespawnRefusalNeverReachesTheRecordFeed) {
    LivesRig l;
    ASSERT_EQ(l.rig.host.match().phase, MatchPhase::k_live);
    l.rig.host.setRecordFeed(true);
    l.ally->sendReliable(encodeSuicideRequest());
    ASSERT_TRUE(l.rig.stepUntilDeath(l.ally->id));
    l.rig.run(2);
    ASSERT_FALSE(l.ally->refusals.empty()) << "test setup: a refusal was sent";
    for (std::vector<std::byte> const& dg : l.rig.host.takeRecordFeed()) {
        ASSERT_FALSE(dg.empty());
        EXPECT_NE(messageType(dg), MessageType::k_respawn_refused);
    }
}

}  // namespace
}  // namespace unbound
