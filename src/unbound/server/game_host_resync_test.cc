/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// GameHost's answer to a joiner's full reliable outbox: the refused state is restated once the
// outbox has room again, followed by the hiccup line, and a joiner that stops acking for good is
// released.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_bundle.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/kinematics/weapon.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/match_stats.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

// More chat lines than any joiner outbox holds, so the outbox is full and some lines are refused.
constexpr int k_fill_lines = 1100;
// Ticks a test withholds acks for: well below k_client_timeout_ticks.
constexpr int k_withhold_ticks = 200;

// The test-side client: its endpoint, its own reliable stream, and every inner message it has
// received in arrival order. While `acking` is false its stream's acks are dropped (bare acks
// are not sent, and the bundles carrying its own reliable requests still go out with ack 0 and an
// empty mask).
struct Client {
    Channel* link = nullptr;
    ReliableStream stream;
    std::int64_t now_ticks = 0;
    bool acking = true;
    bool joined = false;
    std::uint64_t agent_id = k_unspawned_agent_id;
    std::vector<std::vector<std::byte>> got;
};

void pump(Client& c) {
    for (auto& [from, dg] : c.link->receive()) {
        try {
            c.stream.unwrap(std::move(dg), &c.got);
        } catch (std::exception const&) {
        }
    }
    for (std::vector<std::byte>& out : c.stream.drainOutgoing(++c.now_ticks)) {
        if (!c.acking) {
            ReliableBundle bundle = decodeReliableBundle(out);
            if (bundle.entries.empty()) continue;
            bundle.ack = 0;
            bundle.received_mask = 0;
            out = encodeReliableBundle(bundle);
        }
        c.link->send(std::move(out));
    }
}

void sendTeamRequest(Client& c, TeamRequestKind kind, std::uint8_t team) {
    c.stream.send(encodeTeamRequest(TeamRequestData{kind, team}));
}

// The chat lines `c` received from index `from` on.
std::vector<std::string> chatTexts(Client const& c, std::size_t from = 0) {
    std::vector<std::string> texts;
    for (std::size_t i = from; i < c.got.size(); ++i) {
        if (messageType(c.got[i]) == MessageType::k_chat_line) {
            texts.push_back(decodeChatLine(c.got[i]).text);
        }
    }
    return texts;
}

// Arrival indices (into c.got) of every message of `type` from index `from` on.
std::vector<std::size_t> indicesOf(Client const& c, MessageType type, std::size_t from) {
    std::vector<std::size_t> at;
    for (std::size_t i = from; i < c.got.size(); ++i) {
        if (messageType(c.got[i]) == type) at.push_back(i);
    }
    return at;
}

// Arrival indices of the hiccup line from index `from` on.
std::vector<std::size_t> hiccupsFrom(Client const& c, std::size_t from) {
    std::vector<std::size_t> at;
    for (std::size_t const i : indicesOf(c, MessageType::k_chat_line, from)) {
        if (decodeChatLine(c.got[i]).text == k_network_hiccup_line) at.push_back(i);
    }
    return at;
}

// Arrival index of the last chat line whose text starts with "fill ", from index `from` on.
std::optional<std::size_t> lastFillLine(Client const& c, std::size_t from) {
    std::optional<std::size_t> last;
    for (std::size_t const i : indicesOf(c, MessageType::k_chat_line, from)) {
        if (decodeChatLine(c.got[i]).text.starts_with("fill ")) last = i;
    }
    return last;
}

// One host on the flat map with the host's ego in the world and one test client.
struct Rig {
    LoopbackLink link;
    GameHost host;
    Client c{&link.client()};

    explicit Rig(ModeRules const& rules, WorldState world = egoOnly())
        : host(
              makeFlatMap(), std::move(world), &link.server(),
              [](Loadout const& loadout, double x, double y) {
                  return makeAgent(x, y, 0, loadout.suit);
              },
              256, 5) {
        host.setModeRules(rules);
    }

    static WorldState egoOnly() {
        WorldState w;
        w.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
        return w;
    }

    // One host tick: the joined client sends its inputs (it is alive), the host polls, `between`
    // runs (between poll and tick), the host ticks, the client pumps.
    void step(std::function<void()> const& between = {}) {
        if (c.joined) c.link->send(encodeInputs({PlayerControls{}}));
        link.advance();
        host.poll();
        if (between) between();
        host.tick();
        pump(c);
    }
    void run(int ticks) {
        for (int t = 0; t < ticks; ++t) step();
    }

    // Hello, identity, the team pick and a spawn request, as a real client's funnel sends them;
    // true once the client holds an agent id.
    bool join(std::uint8_t team, suit::SuitType suit = suit::SuitType::k_light) {
        c.link->send(encodeHello());
        c.link->send(encodePlayerInfo(AgentIdentity{0, "joiner", {}, {}, 77}));
        sendTeamRequest(c, TeamRequestKind::k_join_team, team);
        std::size_t scanned = 0;
        for (int t = 0; t < 200 && c.agent_id == k_unspawned_agent_id; ++t) {
            step();
            for (; scanned < c.got.size(); ++scanned) {
                if (messageType(c.got[scanned]) != MessageType::k_welcome) continue;
                std::uint64_t const id = decodeWelcomeAgentId(c.got[scanned]);
                if (id == k_unspawned_agent_id) {
                    c.link->send(encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit), 0, 0}));
                } else {
                    c.agent_id = id;
                }
            }
        }
        c.joined = c.agent_id != k_unspawned_agent_id;
        run(5);  // settle: everything of the join delivered and acked
        return c.joined;
    }

    // Stops acking and overflows the joiner's outbox with host chat; returns the arrival index
    // from which on the test looks at what the client gets.
    std::size_t overflow() {
        c.acking = false;
        std::size_t const mark = c.got.size();
        for (int i = 0; i < k_fill_lines; ++i) {
            host.postLocalChat(ChatScope::k_all, "fill " + std::to_string(i));
        }
        return mark;
    }

    // Runs out the rest of the withholding window, then acks again for long enough to restate.
    void resume(int withheld_so_far) {
        run(k_withhold_ticks - withheld_so_far);
        c.acking = true;
        run(100);
    }

    [[nodiscard]] std::optional<std::uint8_t> teamOfJoiner() const {
        for (ScoreEntryData const& row : host.scores()) {
            if (row.agent_id == c.agent_id) return row.team_id;
        }
        return std::nullopt;
    }
};

ModeRules tdmRules() {
    ModeRules rules = rulesFor(ModeKind::k_tdm);
    rules.warmup_s = 600;
    rules.time_limit_s = 0;
    return rules;
}

std::vector<TeamAssignedData> teamsAssigned(Client const& c, std::size_t from) {
    std::vector<TeamAssignedData> out;
    for (std::size_t const i : indicesOf(c, MessageType::k_team_assigned, from)) {
        out.push_back(decodeTeamAssigned(c.got[i]));
    }
    return out;
}

// --- Team ---------------------------------------------------------------------------------------

TEST(GameHostResyncTest, ARefusedForcedMoveIsRestatedOnceAfterTheChatThenTheHiccupLine) {
    Rig r(tdmRules());
    ASSERT_TRUE(r.join(1));
    std::size_t const mark = r.overflow();
    std::uint64_t const refused_before = r.host.reliableSendsRefused();
    ASSERT_TRUE(r.host.forceTeam(r.c.agent_id, 2));
    EXPECT_GT(r.host.reliableSendsRefused(), refused_before) << "the k_team_assigned was refused";
    r.resume(0);

    std::vector<std::size_t> const team_at = indicesOf(r.c, MessageType::k_team_assigned, mark);
    ASSERT_EQ(team_at.size(), 1u);
    TeamAssignedData const team = decodeTeamAssigned(r.c.got[team_at[0]]);
    EXPECT_EQ(team.team_id, 2);
    EXPECT_TRUE(team.forced);
    std::optional<std::size_t> const last_fill = lastFillLine(r.c, mark);
    ASSERT_TRUE(last_fill.has_value());
    EXPECT_GT(team_at[0], *last_fill) << "the restate follows the chat queued before it";
    std::vector<std::size_t> const hiccups = hiccupsFrom(r.c, mark);
    ASSERT_EQ(hiccups.size(), 1u);
    EXPECT_GT(hiccups[0], team_at[0]);
    EXPECT_EQ(r.host.reliableRestates(), 1u);
}

TEST(GameHostResyncTest, ARefusedAutoTeamAnswerIsRestatedUnforced) {
    Rig r(tdmRules());
    ASSERT_TRUE(r.join(1));
    std::size_t const mark = r.overflow();
    sendTeamRequest(r.c, TeamRequestKind::k_auto_team, 0);
    r.resume(0);

    std::vector<TeamAssignedData> const teams = teamsAssigned(r.c, mark);
    ASSERT_EQ(teams.size(), 1u);
    EXPECT_FALSE(teams[0].forced);
    EXPECT_EQ(std::optional<std::uint8_t>{teams[0].team_id}, r.teamOfJoiner());
    EXPECT_EQ(hiccupsFrom(r.c, mark).size(), 1u);
    EXPECT_EQ(r.host.reliableRestates(), 1u);
}

TEST(GameHostResyncTest, ARefusedForcedMoveThenAnAutoTeamFoldIntoOneForcedAssignment) {
    Rig r(tdmRules());
    ASSERT_TRUE(r.join(1));
    std::size_t const mark = r.overflow();
    ASSERT_TRUE(r.host.forceTeam(r.c.agent_id, 2));
    sendTeamRequest(r.c, TeamRequestKind::k_auto_team, 0);
    r.run(20);  // the auto request is handled while the outbox is still full
    r.resume(20);

    std::vector<TeamAssignedData> const teams = teamsAssigned(r.c, mark);
    ASSERT_EQ(teams.size(), 1u);
    EXPECT_TRUE(teams[0].forced);
    EXPECT_EQ(std::optional<std::uint8_t>{teams[0].team_id}, r.teamOfJoiner());
}

TEST(GameHostResyncTest, TheRestateCarriesTheTeamAtRestateTimeNotTheRefusedOne) {
    Rig r(tdmRules());
    ASSERT_TRUE(r.join(1));
    std::size_t const mark = r.overflow();
    ASSERT_TRUE(r.host.forceTeam(r.c.agent_id, 2));
    ASSERT_EQ(r.teamOfJoiner(), std::optional<std::uint8_t>{2});
    sendTeamRequest(r.c, TeamRequestKind::k_join_team, 1);
    r.run(20);
    ASSERT_EQ(r.teamOfJoiner(), std::optional<std::uint8_t>{1}) << "setup: the pick was accepted";
    r.resume(20);

    std::vector<TeamAssignedData> const teams = teamsAssigned(r.c, mark);
    ASSERT_EQ(teams.size(), 1u);
    EXPECT_EQ(teams[0].team_id, 1);
    EXPECT_TRUE(teams[0].forced);
}

TEST(GameHostResyncTest, ADeliveredTeamIsNotRestatedAfterAChatOnlyOverflow) {
    Rig r(tdmRules());
    ASSERT_TRUE(r.join(1));
    std::size_t const mark = r.c.got.size();
    ASSERT_TRUE(r.host.forceTeam(r.c.agent_id, 2));
    r.run(10);
    ASSERT_EQ(teamsAssigned(r.c, mark).size(), 1u) << "setup: the move was delivered";
    (void)r.overflow();
    r.resume(0);

    EXPECT_EQ(teamsAssigned(r.c, mark).size(), 1u);
    EXPECT_EQ(hiccupsFrom(r.c, mark).size(), 1u);
}

// --- Loadouts -----------------------------------------------------------------------------------

PlayerState agentWithWeapon(std::uint64_t id, weapon::WeaponType weapon) {
    PlayerState agent = makeAgent(static_cast<double>(id) * 3.0, 5000.0, id);
    agent.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] = weapon;
    return agent;
}

WorldState egoAndTwoBots(weapon::WeaponType second_bot) {
    WorldState world;
    world.agents = {agentWithWeapon(k_ego_agent_id, weapon::WeaponType::k_chaingun_s),
                    agentWithWeapon(11, weapon::WeaponType::k_disc_launcher_s),
                    agentWithWeapon(12, second_bot)};
    return world;
}

// Every k_agent_loadouts row `c` received from index `from` on, a later row for an id overwriting.
std::map<std::uint64_t, AgentLoadout> loadoutRows(Client const& c, std::size_t from) {
    std::map<std::uint64_t, AgentLoadout> rows;
    for (std::size_t const i : indicesOf(c, MessageType::k_agent_loadouts, from)) {
        for (AgentLoadoutEntryData const& row : decodeAgentLoadouts(c.got[i])) {
            rows[row.agent_id] = row.loadout;
        }
    }
    return rows;
}

void expectRowsMatchWorld(std::map<std::uint64_t, AgentLoadout> const& rows,
                          WorldState const& world) {
    EXPECT_EQ(rows.size(), world.agents.size());
    for (PlayerState const& agent : world.agents) {
        auto const it = rows.find(agent.spawn.agent_id);
        ASSERT_NE(it, rows.end()) << "no loadout row for agent " << agent.spawn.agent_id;
        EXPECT_EQ(it->second.weapons, agent.spawn.loadout.weapons)
            << "agent " << agent.spawn.agent_id;
    }
}

TEST(GameHostResyncTest, LoadoutsRefusedByAMapChangeAreRestatedAsTheFullSet) {
    Rig r(rulesFor(ModeKind::k_ffa), egoAndTwoBots(weapon::WeaponType::k_pistol));
    ASSERT_TRUE(r.join(0));
    std::size_t const mark = r.overflow();
    r.step([&] {
        r.host.changeMap("ubdev_testbed", makeFlatMap(),
                         egoAndTwoBots(weapon::WeaponType::k_shotgun));
    });
    r.resume(1);

    ASSERT_FALSE(indicesOf(r.c, MessageType::k_agent_loadouts, mark).empty());
    expectRowsMatchWorld(loadoutRows(r.c, mark), r.host.state());
    EXPECT_EQ(r.host.reliableRestates(), 1u);
}

// A per-tick loadout change: the ego respawns in a body whose small slot holds `weapon`.
void changeEgoWeapon(Rig& r, weapon::WeaponType weapon) {
    r.host.respawnLocal(agentWithWeapon(k_ego_agent_id, weapon), Vec3d{1.0, 0.0, 0.0}, false);
}

// The ego's small-slot weapon in the host's state.
std::optional<weapon::WeaponType> egoWeapon(Rig const& r) {
    for (PlayerState const& agent : r.host.state().agents) {
        if (agent.spawn.agent_id == k_ego_agent_id) {
            return agent.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)];
        }
    }
    return std::nullopt;
}

TEST(GameHostResyncTest, APerTickLoadoutChangeRefusedByAFullOutboxIsRestatedAsTheFullSet) {
    Rig r(rulesFor(ModeKind::k_ffa), egoAndTwoBots(weapon::WeaponType::k_pistol));
    ASSERT_TRUE(r.join(0));
    // A map change first, as in the owed-loadouts test: the ego then respawns at once.
    r.step([&] {
        r.host.changeMap("ubdev_testbed", makeFlatMap(),
                         egoAndTwoBots(weapon::WeaponType::k_pistol));
    });
    r.run(10);
    std::size_t const mark = r.overflow();
    r.step([&] { changeEgoWeapon(r, weapon::WeaponType::k_shotgun); });
    ASSERT_EQ(egoWeapon(r), std::optional{weapon::WeaponType::k_shotgun}) << "setup: changed";
    r.resume(1);

    std::vector<std::size_t> const hiccups = hiccupsFrom(r.c, mark);
    ASSERT_EQ(hiccups.size(), 1u);
    ASSERT_FALSE(indicesOf(r.c, MessageType::k_agent_loadouts, mark).empty());
    // The full set, not just the changed row.
    expectRowsMatchWorld(loadoutRows(r.c, mark), r.host.state());
    EXPECT_EQ(r.host.reliableRestates(), 1u);
}

TEST(GameHostResyncTest, LoadoutChangesWhileOwedArriveOnlyInsideTheRestate) {
    Rig r(rulesFor(ModeKind::k_ffa), egoAndTwoBots(weapon::WeaponType::k_pistol));
    ASSERT_TRUE(r.join(0));
    std::size_t const mark = r.overflow();
    r.step([&] {
        r.host.changeMap("ubdev_testbed", makeFlatMap(),
                         egoAndTwoBots(weapon::WeaponType::k_shotgun));
    });
    r.run(5);
    // Ack all but a few of the host's payloads: the outbox (the default max_outbox, see the class
    // doc) has room again, but less than the restate needs.
    std::size_t const keep_unacked =
        ReliableStreamConfig{}.max_outbox - k_reliable_restate_room / 2;
    ASSERT_GT(r.c.stream.deliveredSeq(), keep_unacked);
    r.c.link->send(
        encodeReliableBundle(ReliableBundle{.ack = r.c.stream.deliveredSeq() - keep_unacked}));
    r.step([&] { changeEgoWeapon(r, weapon::WeaponType::k_pistol); });
    ASSERT_EQ(egoWeapon(r), std::optional{weapon::WeaponType::k_pistol}) << "setup: changed";
    r.run(5);
    ASSERT_EQ(r.host.reliableRestates(), 0u) << "setup: the outbox still lacks restate room";
    r.resume(12);

    std::vector<std::size_t> const hiccups = hiccupsFrom(r.c, mark);
    ASSERT_EQ(hiccups.size(), 1u);
    std::vector<std::size_t> const loadouts = indicesOf(r.c, MessageType::k_agent_loadouts, mark);
    ASSERT_EQ(loadouts.size(), 1u) << "only the restated set, nothing between";
    EXPECT_LT(loadouts[0], hiccups[0]);
    expectRowsMatchWorld(loadoutRows(r.c, mark), r.host.state());

    // Once restated, a per-tick loadout change goes out on its own again.
    r.step([&] { changeEgoWeapon(r, weapon::WeaponType::k_shotgun); });
    r.run(10);
    std::map<std::uint64_t, AgentLoadout> const later = loadoutRows(r.c, hiccups[0]);
    auto const ego = later.find(k_ego_agent_id);
    ASSERT_NE(ego, later.end()) << "the change after the restate was not sent";
    EXPECT_EQ(ego->second.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)],
              weapon::WeaponType::k_shotgun);
    EXPECT_EQ(r.host.reliableRestates(), 1u);
}

// --- Summaries ----------------------------------------------------------------------------------

ModeRules duelRules(std::int32_t match_limit) {
    ModeRules rules = rulesFor(ModeKind::k_duel);
    rules.score_limit = 1;
    rules.match_limit = match_limit;
    rules.warmup_s = 1;
    rules.intermission_s = 1;
    rules.time_limit_s = 0;
    rules.map_time_limit_s = 0;
    return rules;
}

// The ego and the joiner duel; once live the joiner's outbox is overflowed and the ego dies, which
// ends the set. Returns the summary kinds the host sent during the overflow and those the client
// received from the overflow on.
struct SummaryRun {
    std::vector<MatchSummaryKind> sent;
    std::vector<MatchSummaryKind> received;
    std::uint64_t restates = 0;
};

SummaryRun runDuelSummaryOverflow(std::int32_t match_limit) {
    Rig r(duelRules(match_limit));
    SummaryRun out;
    if (!r.join(2, suit::SuitType::k_medium)) {
        ADD_FAILURE() << "setup: the joiner never got an id";
        return out;
    }
    r.host.forceReady(k_ego_agent_id);
    for (int t = 0; t < 2000 && r.host.match().phase != MatchPhase::k_live; ++t) {
        if (!hasAgent(r.host.state(), k_ego_agent_id)) {
            r.host.respawnLocal(makeAgent(0.0, 5000.0, k_ego_agent_id, suit::SuitType::k_medium),
                                Vec3d{1.0, 0.0, 0.0}, false);
        }
        r.step();
    }
    if (r.host.match().phase != MatchPhase::k_live) {
        ADD_FAILURE() << "setup: the duel never went live";
        return out;
    }
    r.run(5);
    std::size_t const mark = r.overflow();
    if (!r.host.killLocal()) ADD_FAILURE() << "setup: the ego had no body to kill";
    for (int t = 0; t < 150; ++t) {
        r.step();
        for (MatchSummary const& s : r.host.matchSummaries()) out.sent.push_back(s.kind);
    }
    r.resume(150);
    for (std::size_t const i : indicesOf(r.c, MessageType::k_match_summary, mark)) {
        out.received.push_back(decodeMatchSummary(r.c.got[i]).kind);
    }
    out.restates = r.host.reliableRestates();
    return out;
}

TEST(GameHostResyncTest, ASummaryRefusedByAFullOutboxIsRestatedOnce) {
    SummaryRun const run = runDuelSummaryOverflow(2);
    ASSERT_EQ(run.sent, (std::vector<MatchSummaryKind>{MatchSummaryKind::k_match}))
        << "setup: one set ends during the overflow";
    EXPECT_EQ(run.received, run.sent);
    EXPECT_EQ(run.restates, 1u);
}

TEST(GameHostResyncTest, TheMapDecidingSummariesAreRestatedInOrderEachOnce) {
    SummaryRun const run = runDuelSummaryOverflow(1);
    ASSERT_EQ(run.sent,
              (std::vector<MatchSummaryKind>{MatchSummaryKind::k_match, MatchSummaryKind::k_map}))
        << "setup: the set ends the map during the overflow";
    EXPECT_EQ(run.received, run.sent);
}

// --- No refusal ---------------------------------------------------------------------------------

// The restate gate: a duel summary is owed under a full outbox; crafted acks then open the
// joiner's outbox to one slot short of k_reliable_restate_room plus the summary's chunks, then to
// exactly that.
TEST(GameHostResyncTest, AnOwedSummaryIsRestatedOnlyOnceTheRoomCoversTheGatePlusItsChunks) {
    Rig r(duelRules(2));
    ASSERT_TRUE(r.join(2, suit::SuitType::k_medium));
    r.host.forceReady(k_ego_agent_id);
    for (int t = 0; t < 2000 && r.host.match().phase != MatchPhase::k_live; ++t) {
        if (!hasAgent(r.host.state(), k_ego_agent_id)) {
            r.host.respawnLocal(makeAgent(0.0, 5000.0, k_ego_agent_id, suit::SuitType::k_medium),
                                Vec3d{1.0, 0.0, 0.0}, false);
        }
        r.step();
    }
    ASSERT_EQ(r.host.match().phase, MatchPhase::k_live) << "setup: the duel never went live";
    r.run(5);
    std::size_t const mark = r.overflow();
    ASSERT_TRUE(r.host.killLocal()) << "setup: the ego had no body to kill";
    std::vector<MatchSummary> owed;
    for (int t = 0; t < 150; ++t) {
        r.step();
        for (MatchSummary const& s : r.host.matchSummaries()) owed.push_back(s);
    }
    ASSERT_EQ(owed.size(), 1u) << "setup: one set ends during the overflow";
    ASSERT_EQ(r.host.reliableRestates(), 0u);
    std::size_t const n = ReliableStream{}.chunkCount(encodeMatchSummary(owed[0]).size());
    std::size_t const needed = k_reliable_restate_room + n;
    std::size_t const max_outbox = ReliableStreamConfig{}.max_outbox;
    ASSERT_GT(r.c.stream.deliveredSeq(), max_outbox) << "setup: the outbox filled";
    // An ack leaving max_outbox - room of the seqs the client has seen unacked, so the outbox has
    // `room` free slots when it arrives. Re-sent every tick, since the host may queue more.
    auto step_with_room = [&](std::size_t room) {
        r.c.link->send(encodeReliableBundle(
            ReliableBundle{.epoch = r.c.stream.epoch(),
                           .ack = r.c.stream.deliveredSeq() - (max_outbox - room),
                           .entries = {}}));
        r.step();
    };

    for (int t = 0; t < 10; ++t) step_with_room(needed - 1);
    EXPECT_EQ(r.host.reliableRestates(), 0u) << "one slot short of the gate";
    EXPECT_TRUE(hiccupsFrom(r.c, mark).empty());

    step_with_room(needed);
    EXPECT_EQ(r.host.reliableRestates(), 1u) << "the room now covers the gate";
    r.c.acking = true;
    r.run(100);
    EXPECT_EQ(r.host.reliableRestates(), 1u);
    std::vector<std::size_t> const summaries = indicesOf(r.c, MessageType::k_match_summary, mark);
    ASSERT_EQ(summaries.size(), 1u);
    EXPECT_EQ(decodeMatchSummary(r.c.got[summaries[0]]), owed[0]);
    std::vector<std::size_t> const hiccups = hiccupsFrom(r.c, mark);
    ASSERT_EQ(hiccups.size(), 1u);
    EXPECT_LT(summaries[0], hiccups[0]);
}

TEST(GameHostResyncTest, AnAckingJoinerUnderOrdinaryTrafficNeverHearsTheHiccupLine) {
    Rig r(tdmRules());
    ASSERT_TRUE(r.join(1));
    for (int t = 0; t < 300; ++t) {
        if (t % 3 == 0) r.host.postLocalChat(ChatScope::k_all, "hello " + std::to_string(t));
        if (t == 100) ASSERT_TRUE(r.host.forceTeam(r.c.agent_id, 2));
        r.step();
    }
    EXPECT_TRUE(hiccupsFrom(r.c, 0).empty());
    EXPECT_EQ(r.host.reliableRestates(), 0u);
    EXPECT_EQ(r.host.reliableSendsRefused(), 0u);
}

// --- Stuck release ------------------------------------------------------------------------------

TEST(GameHostResyncTest, AJoinerThatNeverAcksIsReleasedOnlyAfterTheTimeout) {
    Rig r(rulesFor(ModeKind::k_ffa));
    ASSERT_TRUE(r.join(0));
    std::uint64_t const id = r.c.agent_id;
    ASSERT_TRUE(hasAgent(r.host.state(), id));
    std::size_t const joiners = r.host.joinerCount();
    r.c.acking = false;
    r.host.postLocalChat(ChatScope::k_all, "never acked");  // first goes out with the next tick

    for (int t = 0; t < k_client_timeout_ticks - 1; ++t) {
        r.step();
        ASSERT_EQ(r.host.joinerCount(), joiners) << "released early, tick " << t;
    }
    bool released = false;
    bool left_announced = false;
    for (int t = 0; t < 20 && !released; ++t) {
        r.step();
        if (r.host.joinerCount() < joiners) {
            released = true;
            for (MatchEventData const& e : r.host.matchEvents()) {
                if (e.kind == MatchEventKind::k_player_left && e.subject_agent == id) {
                    left_announced = true;
                }
            }
        }
    }
    ASSERT_TRUE(released) << "never released";
    EXPECT_TRUE(left_announced) << "the release tick's events carry its k_player_left";
    EXPECT_FALSE(hasAgent(r.host.state(), id));
}

TEST(GameHostResyncTest, AJoinerAckingEveryTickUnderSteadyChatIsNeverReleased) {
    Rig r(rulesFor(ModeKind::k_ffa));
    ASSERT_TRUE(r.join(0));
    std::size_t const joiners = r.host.joinerCount();
    for (int t = 0; t < 1100; ++t) {
        r.host.postLocalChat(ChatScope::k_all, "steady " + std::to_string(t));
        r.step();
        ASSERT_EQ(r.host.joinerCount(), joiners) << "released at tick " << t;
    }
}

TEST(GameHostResyncTest, AReHelloResetsTheUnackedAge) {
    Rig r(rulesFor(ModeKind::k_ffa));
    ASSERT_TRUE(r.join(0));
    std::size_t const joiners = r.host.joinerCount();
    r.c.acking = false;
    for (int t = 1; t <= 1000; ++t) {
        static_assert(100 > k_hello_repeat_min_ticks);
        if (t % 100 == 0) {
            auto const nonce = static_cast<std::uint32_t>(t / 100);
            r.c.stream.reset(nonce);
            r.c.link->send(encodeHello(k_game_version, nonce));
        }
        r.host.postLocalChat(ChatScope::k_all, "unacked " + std::to_string(t));
        r.step();
        ASSERT_EQ(r.host.joinerCount(), joiners) << "released at tick " << t;
    }
}

TEST(GameHostResyncTest, AHelloClearsWhatIsOwed) {
    Rig r(tdmRules());
    ASSERT_TRUE(r.join(1));
    (void)r.overflow();
    ASSERT_TRUE(r.host.forceTeam(r.c.agent_id, 2));
    r.run(50);
    std::size_t const mark = r.c.got.size();
    r.c.stream.reset(1);
    r.c.acking = true;
    r.c.link->send(encodeHello(k_game_version, 1));
    r.run(150);

    EXPECT_TRUE(hiccupsFrom(r.c, mark).empty());
    for (TeamAssignedData const& t : teamsAssigned(r.c, mark)) {
        EXPECT_FALSE(t.forced) << "a forced k_team_assigned restated after the Hello";
    }
    EXPECT_EQ(r.host.reliableRestates(), 0u);
}

// --- Smoke --------------------------------------------------------------------------------------

// The whole sequence through the app's entry points only (poll/tick over LoopbackLink): a spawned
// joiner withholds acks while the host overflows its outbox and moves it, resumes, is not
// released, gets the restate and the line, and is then served normally again.
TEST(GameHostResyncSmokeTest, AJoinerRecoversFromAnOverflowAndIsServedAgain) {
    Rig r(tdmRules());
    ASSERT_TRUE(r.join(1));
    std::size_t const joiners = r.host.joinerCount();
    r.run(20);
    std::size_t const mark = r.overflow();
    ASSERT_TRUE(r.host.forceTeam(r.c.agent_id, 2));
    for (int t = 0; t < k_withhold_ticks; ++t) {
        r.step();
        ASSERT_EQ(r.host.joinerCount(), joiners) << "released while withholding, tick " << t;
    }
    r.c.acking = true;
    r.run(100);
    EXPECT_EQ(r.host.joinerCount(), joiners);

    std::vector<TeamAssignedData> const teams = teamsAssigned(r.c, mark);
    ASSERT_EQ(teams.size(), 1u);
    EXPECT_EQ(teams[0].team_id, 2);
    EXPECT_EQ(hiccupsFrom(r.c, mark).size(), 1u);

    std::size_t const after = r.c.got.size();
    r.host.postLocalChat(ChatScope::k_all, "after the storm");
    r.run(10);
    std::vector<std::string> const fresh = chatTexts(r.c, after);
    EXPECT_EQ(std::count(fresh.begin(), fresh.end(), std::string("after the storm")), 1);
}

}  // namespace
}  // namespace unbound
