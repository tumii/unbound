/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/record_feed.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/launch_offset.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/kinematics/flag.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/match_counts.hpp"
#include "unbound/state/match_stats.hpp"
#include "unbound/state/stats.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// The shared record-feed builders: scoreboard rows and one tick's game-event datagrams.
namespace unbound {
namespace {

GameServer serverWith(std::vector<PlayerState> agents) {
    WorldState initial;
    initial.agents = std::move(agents);
    return GameServer(makeFlatMap(), std::move(initial), k_server_history_capacity);
}

// --- scoreEntries -------------------------------------------------------------------------

TEST(ScoreEntriesTest, AServerWithoutStatsRowsGivesNoRows) {
    GameServer const server = serverWith({});
    ASSERT_TRUE(server.stats().empty());
    EXPECT_TRUE(scoreEntries(server).empty());
}

TEST(ScoreEntriesTest, OneRowPerStatsEntryInItsOrderWithTheServersColumns) {
    GameServer server =
        serverWith({makeAgent(0.0, 0.0, k_ego_agent_id), makeAgent(3000.0, 0.0, 7)});
    server.setAgentName(7, "seven");
    for (int i = 0; i < 5; ++i) server.tick();
    ASSERT_FALSE(server.stats().empty()) << "test setup: the ticks made no stats rows";

    std::vector<ScoreEntryData> const rows = scoreEntries(server);

    ASSERT_EQ(rows.size(), server.stats().size());
    std::size_t i = 0;
    for (auto const& [id, stats] : server.stats()) {
        ScoreEntryData const& row = rows[i++];
        EXPECT_EQ(row.agent_id, id);
        EXPECT_EQ(row.score, server.scoreboardScore(id));
        EXPECT_EQ(row.team_id, server.teamOf(id));
        EXPECT_EQ(row.role, server.agentRole(id).value_or(PlayerRole::k_flex));
        EXPECT_EQ(row.name, server.nameOf(id));
        EXPECT_EQ(row.present, server.isPresent(id));
    }
}

TEST(ScoreEntriesTest, ADepartedPlayersRowIsNotPresent) {
    GameServer server =
        serverWith({makeAgent(0.0, 0.0, k_ego_agent_id), makeAgent(3000.0, 0.0, 7)});
    for (int i = 0; i < 3; ++i) server.tick();
    server.removeAgent(7);
    ASSERT_FALSE(server.isPresent(7)) << "test setup: the removed row must wait as departed";

    bool found = false;
    for (ScoreEntryData const& row : scoreEntries(server)) {
        if (row.agent_id != 7) continue;
        found = true;
        EXPECT_FALSE(row.present);
    }
    EXPECT_TRUE(found) << "the departed row must stay on the scoreboard";
}

TEST(ScoreEntriesTest, AnOverlongNameIsCutToTheWireMaximum) {
    GameServer server =
        serverWith({makeAgent(0.0, 0.0, k_ego_agent_id), makeAgent(3000.0, 0.0, 7)});
    std::string const long_name(k_max_player_name_bytes + 9, 'n');
    server.setAgentName(7, long_name);
    for (int i = 0; i < 3; ++i) server.tick();

    bool found = false;
    for (ScoreEntryData const& row : scoreEntries(server)) {
        if (row.agent_id != 7) continue;
        found = true;
        EXPECT_EQ(row.name, long_name.substr(0, k_max_player_name_bytes));
    }
    ASSERT_TRUE(found) << "test setup: agent 7 has no stats row";
}

TEST(ScoreEntriesTest, ANameAtTheWireMaximumIsKeptWhole) {
    GameServer server =
        serverWith({makeAgent(0.0, 0.0, k_ego_agent_id), makeAgent(3000.0, 0.0, 7)});
    std::string const name(k_max_player_name_bytes, 'm');
    server.setAgentName(7, name);
    for (int i = 0; i < 3; ++i) server.tick();

    for (ScoreEntryData const& row : scoreEntries(server)) {
        if (row.agent_id == 7) EXPECT_EQ(row.name, name);
    }
}

// --- scoreEntries: the match counts ------------------------------------------------------

constexpr double k_own_stand_mm = 0.0;
constexpr double k_enemy_stand_mm = 20'000.0;
constexpr double k_between_mm = 10'000.0;

GameMap twoStandMap() {
    GameMap map = makeFlatMap();
    map.objectives.push_back(
        MapObjective{ObjectiveKind::k_flag_stand, 1, k_own_stand_mm, 0.0, 0.0});
    map.objectives.push_back(
        MapObjective{ObjectiveKind::k_flag_stand, 2, k_enemy_stand_mm, 0.0, 0.0});
    return map;
}

// A CTF server without a warmup wait: runner and mate on team 1, killer and helper on team 2, all
// but the runner standing far to the side. Positions are setup only.
struct CtfCounts {
    GameServer server{twoStandMap(), Slice{}, 64};
    std::uint64_t runner = 0;
    std::uint64_t mate = 0;
    std::uint64_t killer = 0;
    std::uint64_t helper = 0;

    // score_limit 0: no capture ends the match.
    explicit CtfCounts(std::uint32_t score_limit) {
        ModeRules rules = rulesFor(ModeKind::k_ctf);
        rules.score_limit = score_limit;
        rules.warmup_s = 0;
        rules.time_limit_s = 0;
        rules.intermission_s = 0;
        server.setModeRules(rules);
        runner = join(1, 0.0);
        mate = join(1, 60'000.0);
        killer = join(2, 80'000.0);
        helper = join(2, 100'000.0);
    }

    std::uint64_t join(std::uint8_t team, double y_mm) {
        std::uint64_t const id = server.addAgent(at(k_between_mm, y_mm));
        EXPECT_TRUE(server.assignTeam(id, team));
        return id;
    }

    static PlayerState at(double x_mm, double y_mm, std::uint64_t id = 0) {
        PlayerState p = makeAgent(x_mm, 0.0, id);
        p.live.body.position.y = exactLengthFromMm(std::llround(y_mm));
        p.live.body.prev_position = p.live.body.position;
        return p;
    }

    bool goLive() {
        for (int t = 0; t < 50 && server.match().phase != MatchPhase::k_live; ++t) server.tick();
        if (server.match().phase != MatchPhase::k_live) return false;
        server.tick();  // one step that began live
        return true;
    }

    PlayerState const* body(std::uint64_t id) const {
        for (PlayerState const& p : server.state().agents) {
            if (p.spawn.agent_id == id) return &p;
        }
        return nullptr;
    }

    // Moves the living body in place, with `armor` when given.
    void moveTo(std::uint64_t id, double x_mm, std::optional<std::int32_t> armor = std::nullopt) {
        ASSERT_NE(body(id), nullptr) << "test setup: the agent must be alive";
        PlayerState p = *body(id);
        p.live.body.position =
            Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)), 0 * mm, 0 * mm};
        p.live.body.prev_position = p.live.body.position;
        if (armor) {
            p.live.vitals.armor = *armor;
            p.live.vitals.shield = 0;
        }
        ASSERT_TRUE(server.resetAgent(id, p));
    }

    bool holdsFlag(std::uint64_t id) const {
        return flagIndexHeldBy(server.state().flags, id).has_value();
    }

    // Walks `id` onto `x_mm` and ticks until it holds a flag.
    void grabAt(std::uint64_t id, double x_mm) {
        ASSERT_NO_FATAL_FAILURE(moveTo(id, x_mm));
        for (int t = 0; t < 50 && !holdsFlag(id); ++t) server.tick();
        ASSERT_TRUE(holdsFlag(id)) << "test setup: the grab";
    }

    // Carries the held flag home; the capture takes it off `id`.
    void captureWith(std::uint64_t id) {
        ASSERT_NO_FATAL_FAILURE(moveTo(id, k_own_stand_mm));
        for (int t = 0; t < 50 && holdsFlag(id); ++t) server.tick();
        ASSERT_FALSE(holdsFlag(id)) << "test setup: the capture";
    }

    // An armed mine of `owner` on the runner's body, ticked until it dealt its damage.
    void mineOnRunner(std::uint64_t owner) {
        DeployableState mine;
        mine.spawn.owner = owner;
        mine.spawn.kind = DeployableKind::k_mine;
        mine.spawn.half_extents = Vec3<ExactLength>{100 * mm, 100 * mm, 100 * mm};
        mine.live.center = body(runner)->live.body.position;
        mine.live.mine_armed = true;
        ASSERT_NE(server.addDeployable(mine), 0u);
        for (int t = 0; t < 50; ++t) {
            server.tick();
            for (DamageEvent const& d : server.events().damage) {
                if (d.source_owner == owner && d.target_agent == runner && d.amount > 0) return;
            }
        }
        FAIL() << "test setup: the mine must hurt the runner";
    }

    // `id` holds its wrist laser on the runner until the step marks it, then stands far away again.
    void laserOnRunner(std::uint64_t id) {
        ASSERT_NO_FATAL_FAILURE(moveTo(runner, k_between_mm));
        ASSERT_NO_FATAL_FAILURE(moveTo(id, k_between_mm + 6'000.0));
        bool marked = false;
        for (int t = 0; t < 200 && !marked; ++t) {
            PlayerState from = *body(id);
            PlayerState const& to = *body(runner);
            Vec3<Length> target{to.live.body.position.x, to.live.body.position.y,
                                to.live.body.position.z};
            target.z = target.z + suitCapsule(to.spawn.suit_type).heightMm() / 2.0;
            PlayerInputState in;
            // The eye turns with the view, so the angles settle over a few rounds.
            for (int i = 0; i < 4; ++i) {
                Vec3<Length> const d = target - eyePoint(from);
                double const dx = d.x.numerical_value_in(mm);
                double const dy = d.y.numerical_value_in(mm);
                double const dz = d.z.numerical_value_in(mm);
                from.live.look.view_yaw = yawToQuantum(std::atan2(dy, dx));
                from.live.look.view_pitch = pitchToQuantum(std::atan2(dz, std::hypot(dx, dy)));
            }
            in.controls.view_yaw = from.live.look.view_yaw;
            in.controls.view_pitch = from.live.look.view_pitch;
            in.controls.laser_held = true;
            server.setInput(id, in);
            server.tick();
            ASSERT_NE(body(id), nullptr);
            ASSERT_NE(body(runner), nullptr);
            marked = body(id)->live.look.laser_mark == std::optional<std::uint64_t>{runner};
        }
        ASSERT_TRUE(marked) << "test setup: the laser must mark the runner";
        server.setInput(id, PlayerInputState{});
        ASSERT_TRUE(server.resetAgent(id, at(k_between_mm, 80'000.0, id)));
    }

    // The helper hurts the runner standing between the stands, then the killer kills it there.
    void killRunnerWithHelp() {
        ASSERT_NO_FATAL_FAILURE(moveTo(runner, k_between_mm, 100'000));
        ASSERT_NO_FATAL_FAILURE(mineOnRunner(helper));
        ASSERT_NO_FATAL_FAILURE(moveTo(runner, k_between_mm, 1));
        ASSERT_NO_FATAL_FAILURE(mineOnRunner(killer));
        ASSERT_EQ(body(runner), nullptr) << "test setup: the second mine must kill";
    }
};

std::optional<MatchCounts> countsOf(std::vector<ScoreEntryData> const& rows, std::uint64_t id) {
    for (ScoreEntryData const& row : rows) {
        if (row.agent_id == id) return row.counts;
    }
    return std::nullopt;
}

PlayerStats midairStats(std::int64_t midairs) {
    PlayerStats stats;
    stats.midairs = midairs;
    return stats;
}

// Killer and helper spot the runner, which grabs and dies carrying (killer, helped by helper), its
// mate brings the flag home, and the runner dies once more the same way: every count is made by
// play. Both spot, so the killer's spots differ from its carrier assists and the helper's from its
// carrier kills.
TEST(ScoreEntriesTest, TheCountsAreTheMatchTablesRowAndTheStatsEntrysMidairs) {
    CtfCounts f(/*score_limit=*/0);
    ASSERT_TRUE(f.goLive());
    ASSERT_NO_FATAL_FAILURE(f.laserOnRunner(f.killer));
    ASSERT_NO_FATAL_FAILURE(f.laserOnRunner(f.helper));
    ASSERT_NO_FATAL_FAILURE(f.grabAt(f.runner, k_enemy_stand_mm));
    ASSERT_NO_FATAL_FAILURE(f.killRunnerWithHelp());
    ASSERT_NO_FATAL_FAILURE(f.grabAt(f.mate, k_between_mm));
    ASSERT_NO_FATAL_FAILURE(f.captureWith(f.mate));
    ASSERT_TRUE(f.server.resetAgent(f.runner, CtfCounts::at(k_between_mm, 0.0, f.runner)));
    ASSERT_NO_FATAL_FAILURE(f.killRunnerWithHelp());
    ASSERT_TRUE(f.server.stageAgentStats(f.killer, midairStats(9), std::nullopt));

    auto const& match_rows = f.server.matchStats().match.rows;
    ASSERT_TRUE(match_rows.contains(f.runner) && match_rows.contains(f.killer) &&
                match_rows.contains(f.helper));
    ASSERT_GT(match_rows.at(f.runner).grabs, 0);
    ASSERT_GT(match_rows.at(f.runner).capture_assists, 0);
    ASSERT_GT(match_rows.at(f.killer).carrier_kills, 0);
    ASSERT_GT(match_rows.at(f.helper).carrier_assists, 0);
    ASSERT_GT(match_rows.at(f.killer).spotted_carriers, 0);
    ASSERT_GT(match_rows.at(f.helper).spotted_carriers, 0);
    ASSERT_NE(match_rows.at(f.killer).spotted_carriers, match_rows.at(f.killer).carrier_assists);
    ASSERT_NE(match_rows.at(f.helper).spotted_carriers, match_rows.at(f.helper).carrier_kills);
    ASSERT_GT(match_rows.at(f.helper).assists, match_rows.at(f.helper).carrier_assists)
        << "test setup: the second death is no carrier's";

    std::vector<ScoreEntryData> const rows = scoreEntries(f.server);
    ASSERT_EQ(rows.size(), f.server.stats().size());
    for (ScoreEntryData const& row : rows) {
        SCOPED_TRACE(row.agent_id);
        auto const it = match_rows.find(row.agent_id);
        MatchStatsRow const want = it == match_rows.end() ? MatchStatsRow{} : it->second;
        EXPECT_EQ(row.counts.midairs, f.server.stats().at(row.agent_id).midairs);
        EXPECT_EQ(row.counts.assists, want.assists);
        EXPECT_EQ(row.counts.capture_assists, want.capture_assists);
        EXPECT_EQ(row.counts.grabs, want.grabs);
        EXPECT_EQ(row.counts.carrier_kills, want.carrier_kills);
        EXPECT_EQ(row.counts.carrier_assists, want.carrier_assists);
        EXPECT_EQ(row.counts.spotted_carriers, want.spotted_carriers);
    }
}

TEST(ScoreEntriesTest, AnAgentWithoutAMatchRowHasOnlyItsMidairs) {
    CtfCounts f(/*score_limit=*/0);
    ASSERT_TRUE(f.goLive());
    constexpr std::uint64_t k_no_match_row = 77;
    ASSERT_TRUE(f.server.stageAgentStats(k_no_match_row, midairStats(3), std::nullopt));
    ASSERT_FALSE(f.server.matchStats().match.rows.contains(k_no_match_row));

    std::optional<MatchCounts> const counts = countsOf(scoreEntries(f.server), k_no_match_row);

    ASSERT_TRUE(counts.has_value());
    EXPECT_TRUE(*counts == MatchCounts{.midairs = 3});
}

TEST(ScoreEntriesTest, EveryCountIsZeroWhenTheNextMatchGoesLiveFromWarmup) {
    CtfCounts f(/*score_limit=*/1);
    ASSERT_TRUE(f.goLive());
    ASSERT_NO_FATAL_FAILURE(f.grabAt(f.runner, k_enemy_stand_mm));
    ASSERT_TRUE(f.server.stageAgentStats(f.runner, midairStats(3), std::nullopt));
    std::optional<MatchCounts> const played = countsOf(scoreEntries(f.server), f.runner);
    ASSERT_TRUE(played.has_value());
    ASSERT_GT(played->grabs, 0) << "test setup";
    ASSERT_GT(played->midairs, 0) << "test setup";

    ASSERT_NO_FATAL_FAILURE(f.captureWith(f.runner));  // the score limit ends the match
    bool warmup = false;
    bool live_again = false;
    for (int t = 0; t < 400 && !live_again; ++t) {
        f.server.tick();
        warmup = warmup || f.server.match().phase == MatchPhase::k_warmup;
        live_again = warmup && f.server.match().phase == MatchPhase::k_live;
    }
    ASSERT_TRUE(live_again) << "test setup: the next match never went live";

    std::vector<ScoreEntryData> const rows = scoreEntries(f.server);
    EXPECT_TRUE(countsOf(rows, f.runner).has_value()) << "the present player keeps its row";
    for (ScoreEntryData const& row : rows) {
        EXPECT_TRUE(row.counts == MatchCounts{}) << row.agent_id;
    }
}

// --- recordedGameEventDatagrams ---------------------------------------------------------

FireEvent fire(std::uint64_t n) {
    FireEvent e;
    e.tick = tickFromNanos(100'000'000);
    e.owner = 3;
    e.projectile_id = n;
    return e;
}

BounceEvent bounce(std::uint64_t n) {
    BounceEvent e;
    e.tick = tickFromNanos(100'000'000);
    e.owner = 4;
    e.projectile_id = n;
    return e;
}

std::vector<NetGameEvent> decodedAll(std::vector<std::vector<std::byte>> const& datagrams) {
    std::vector<NetGameEvent> out;
    for (std::vector<std::byte> const& dg : datagrams) {
        std::vector<NetGameEvent> const batch = decodeGameEvents(dg);
        out.insert(out.end(), batch.begin(), batch.end());
    }
    return out;
}

TEST(RecordedGameEventDatagramsTest, NoEventsAndNoBouncesGiveNothing) {
    EXPECT_TRUE(recordedGameEventDatagrams(WorldStepEvents{}, 3).empty());
}

TEST(RecordedGameEventDatagramsTest, BouncesAloneGiveAMessage) {
    WorldStepEvents events;
    events.bounces = {bounce(1), bounce(2)};

    std::vector<std::vector<std::byte>> const datagrams = recordedGameEventDatagrams(events, 5);

    ASSERT_EQ(datagrams.size(), 1u);
    EXPECT_EQ(messageType(datagrams[0]), MessageType::k_game_events);
    std::vector<NetGameEvent> const decoded = decodeGameEvents(datagrams[0]);
    ASSERT_EQ(decoded.size(), 2u);
    EXPECT_EQ(decoded[0].kind, NetEventKind::k_bounce);
    EXPECT_EQ(decoded[0].projectile_id, 1u);
    EXPECT_EQ(decoded[1].projectile_id, 2u);
    EXPECT_EQ(decodeGameEventsMapGeneration(datagrams[0]), 5u);
}

TEST(RecordedGameEventDatagramsTest, AtTheMaximumOneMessageOneMoreGivesTwo) {
    WorldStepEvents events;
    for (std::uint64_t i = 0; i < k_max_game_events_per_message; ++i) {
        events.fires.push_back(fire(i + 1));
    }
    EXPECT_EQ(recordedGameEventDatagrams(events, 0).size(), 1u);

    events.fires.push_back(fire(k_max_game_events_per_message + 1));
    std::vector<std::vector<std::byte>> const datagrams = recordedGameEventDatagrams(events, 0);

    ASSERT_EQ(datagrams.size(), 2u);
    for (std::vector<std::byte> const& dg : datagrams) {
        std::size_t const n = decodeGameEvents(dg).size();
        EXPECT_GT(n, 0u);
        EXPECT_LE(n, k_max_game_events_per_message);
    }
    EXPECT_EQ(decodedAll(datagrams).size(), k_max_game_events_per_message + 1);
}

TEST(RecordedGameEventDatagramsTest, DecodingYieldsTheEventsThenTheBouncesAndTheGeneration) {
    WorldStepEvents events;
    events.fires = {fire(10), fire(11)};
    events.bounces = {bounce(20)};
    std::uint32_t const generation = 42;

    std::vector<std::vector<std::byte>> const datagrams =
        recordedGameEventDatagrams(events, generation);

    std::vector<NetGameEvent> expected = toNetEvents(events);
    std::vector<NetGameEvent> const bounces = bounceNetEvents(events.bounces);
    expected.insert(expected.end(), bounces.begin(), bounces.end());
    std::vector<NetGameEvent> const decoded = decodedAll(datagrams);
    ASSERT_EQ(decoded.size(), expected.size());
    for (std::size_t i = 0; i < decoded.size(); ++i) {
        EXPECT_EQ(decoded[i].kind, expected[i].kind) << i;
        EXPECT_EQ(decoded[i].owner, expected[i].owner) << i;
        EXPECT_EQ(decoded[i].projectile_id, expected[i].projectile_id) << i;
    }
    ASSERT_FALSE(datagrams.empty());
    for (std::vector<std::byte> const& dg : datagrams) {
        EXPECT_EQ(decodeGameEventsMapGeneration(dg), generation);
    }
}

// A round far out that ends on its launch line, which the live stream would send relative to it.
TEST(RecordedGameEventDatagramsTest, ARoundsEndIsAbsolute) {
    WorldStepEvents events;
    events.fires = {fire(10)};
    events.fires[0].position = Vec3Point<ExactLength>{200'000 * mm, 300'000 * mm, 400'000 * mm};
    events.fires[0].velocity.x = 500'000 * (mm / s);
    DespawnEvent end;
    end.tick = events.fires[0].tick;
    end.owner = events.fires[0].owner;
    end.projectile_id = 10;
    end.position = Vec3Point<ExactLength>{205'000 * mm, 300'000 * mm, 400'000 * mm};
    events.despawns = {end};
    std::vector<NetGameEvent> const net = toNetEvents(events);
    ASSERT_EQ(net.size(), 2u);
    ASSERT_TRUE(launchOffset(net[1], net[0]).has_value()) << "test setup";

    std::vector<NetGameEvent> const decoded = decodedAll(recordedGameEventDatagrams(events, 1));
    ASSERT_EQ(decoded.size(), 2u);
    EXPECT_FALSE(decoded[1].from_launch.has_value());
    EXPECT_QUANTITY_EQ(decoded[1].position.x, end.position.x);
    EXPECT_QUANTITY_EQ(decoded[1].position.y, end.position.y);
    EXPECT_QUANTITY_EQ(decoded[1].position.z, end.position.z);
}

}  // namespace
}  // namespace unbound
