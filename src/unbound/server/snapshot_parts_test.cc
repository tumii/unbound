/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Cadence snapshots as k_snapshot_part datagrams (GameHost, "Snapshots"), seen from
// one joiner over a LoopbackLink holding the parts in a SnapshotIntake.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/client/game_client.hpp"
#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/fragment.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/snapshot_baselines.hpp"
#include "src/unbound/net/snapshot_intake.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_groups.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

constexpr int k_period = 5;
constexpr int k_crowd = 64;

/// \brief 64 agents in an 8 x 8 grid, 5 m up and above.
WorldState crowdWorld() {
    WorldState initial;
    for (int i = 0; i < k_crowd; ++i) {
        double const x = -6000.0 + 1500.0 * static_cast<double>(i % 8);
        double const y = 5000.0 + 1500.0 * static_cast<double>(i / 8);
        initial.agents.push_back(makeAgent(x, y, 100 + static_cast<std::uint64_t>(i)));
    }
    return initial;
}

std::unique_ptr<GameHost> makeHost(GameMap const& map, WorldState const& initial,
                                   LoopbackLink& link) {
    return std::make_unique<GameHost>(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, k_period);
}

/// \brief Hello, then a spawn request after the unspawned Welcome, until a spawned Welcome; the
///   pending one is resent every 10 ticks. Snapshot parts received meanwhile are dropped. Returns
///   the agent id, or k_unspawned_agent_id on timeout.
std::uint64_t join(GameHost& host, LoopbackLink& link, Channel& client) {
    std::uint64_t id = k_unspawned_agent_id;
    bool welcomed = false;
    for (int t = 0; t < 400 && id == k_unspawned_agent_id; ++t) {
        if (t % 10 == 0) {
            client.send(welcomed ? encodeSpawnRequest(SpawnRequestData{
                                       defaultLoadout(suit::SuitType::k_light), 0, 0})
                                 : encodeHello());
        }
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : client.receive()) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const got = decodeWelcomeAgentId(dg);
            if (got != k_unspawned_agent_id) {
                id = got;
            } else {
                welcomed = true;
            }
        }
    }
    return id;
}

/// \brief The part datagrams of one snapshot tick, in arrival order.
struct TickParts {
    std::int64_t tick_ns = 0;
    std::vector<std::vector<std::byte>> parts;
    [[nodiscard]] SnapshotPartHeader header(std::size_t i = 0) const {
        return decodeSnapshotPartHeader(parts[i]);
    }
};

/// \brief Ticks the host once; the k_snapshot_part datagrams `client` received, by tick.
std::vector<TickParts> stepParts(GameHost& host, LoopbackLink& link, Channel& client) {
    link.advance();
    host.poll();
    host.tick();
    std::map<std::int64_t, TickParts> by_tick;
    for (auto const& [from, dg] : client.receive()) {
        if (messageType(dg) != MessageType::k_snapshot_part) continue;
        std::int64_t const tick = decodeSnapshotPartHeader(dg).tick_ns;
        by_tick[tick].tick_ns = tick;
        by_tick[tick].parts.push_back(dg);
    }
    std::vector<TickParts> out;
    for (auto& [tick, parts] : by_tick) out.push_back(std::move(parts));
    return out;
}

/// \brief Ticks until a snapshot tick arrives, at most `max` ticks; the newest one then.
std::optional<TickParts> nextTick(GameHost& host, LoopbackLink& link, Channel& client,
                                  int max = 4 * k_period) {
    for (int t = 0; t < max; ++t) {
        std::vector<TickParts> got = stepParts(host, link, client);
        if (!got.empty()) return std::move(got.back());
    }
    return std::nullopt;
}

bool everyPartHasBase(TickParts const& tick, std::optional<std::int64_t> base) {
    for (std::size_t i = 0; i < tick.parts.size(); ++i) {
        if (tick.header(i).base_tick_ns != base) return false;
    }
    return true;
}

std::set<std::uint64_t> agentIds(WorldState const& world) {
    std::set<std::uint64_t> ids;
    for (PlayerState const& a : world.agents) ids.insert(a.spawn.agent_id);
    return ids;
}

TEST(SnapshotPartsTest, FirstSnapshotIsPartsWithoutABaseThatDecodeToTheViewedWorld) {
    GameMap const map = makeFlatMap();
    LoopbackLink link;
    std::unique_ptr<GameHost> const owned = makeHost(map, crowdWorld(), link);
    GameHost& host = *owned;
    Channel& client = link.client();
    std::uint64_t const me = join(host, link, client);
    ASSERT_NE(me, k_unspawned_agent_id);

    std::optional<TickParts> const first = nextTick(host, link, client);
    ASSERT_TRUE(first.has_value()) << "no snapshot parts arrived";
    EXPECT_TRUE(everyPartHasBase(*first, std::nullopt)) << "a first snapshot names a base tick";
    SnapshotIntake intake;
    for (std::vector<std::byte> const& p : first->parts) intake.add(p);
    std::optional<ReceivedSnapshot> const got = intake.takeNewest(first->tick_ns - 1);
    ASSERT_TRUE(got.has_value());
    EXPECT_TRUE(got->complete);
    EXPECT_EQ(toNanos(got->world.tick), first->tick_ns);
    SnapshotSections const s = got->sections;
    EXPECT_EQ(got->owner, std::optional<std::uint64_t>{me});
    EXPECT_EQ(serializeWorldState(got->world, s, nullptr, got->owner),
              serializeWorldState(viewedBy(host.state(), me), s, nullptr, me));
}

TEST(SnapshotPartsTest, AfterAnAckTheNextSnapshotsPartsNameThatBase) {
    GameMap const map = makeFlatMap();
    LoopbackLink link;
    std::unique_ptr<GameHost> const owned = makeHost(map, crowdWorld(), link);
    GameHost& host = *owned;
    Channel& client = link.client();
    std::uint64_t const me = join(host, link, client);
    ASSERT_NE(me, k_unspawned_agent_id);

    SnapshotIntake intake;
    std::optional<TickParts> const base = nextTick(host, link, client);
    ASSERT_TRUE(base.has_value());
    for (std::vector<std::byte> const& p : base->parts) intake.add(p);
    ASSERT_EQ(intake.rememberComplete(), std::vector<std::int64_t>{base->tick_ns});
    client.send(encodeInputs({}, {}, host.mapGeneration(), {.snapshot_tick_ns = base->tick_ns}));

    std::optional<TickParts> const next = nextTick(host, link, client);
    ASSERT_TRUE(next.has_value());
    EXPECT_TRUE(everyPartHasBase(*next, base->tick_ns));
    for (std::vector<std::byte> const& p : next->parts) intake.add(p);
    std::optional<ReceivedSnapshot> const got = intake.takeNewest(base->tick_ns);
    ASSERT_TRUE(got.has_value()) << "parts against the acked base do not decode";
    EXPECT_TRUE(got->complete);
    SnapshotSections const s = got->sections;
    EXPECT_EQ(serializeWorldState(got->world, s, nullptr, got->owner),
              serializeWorldState(viewedBy(host.state(), me), s, nullptr, me));
}

// A host that ran several cadences with nobody joined serves its first joiner as any other:
// snapshots without a base that decode to the viewed world, then deltas on its ack.
TEST(SnapshotPartsTest, AfterIdleCadencesTheFirstJoinerGetsSnapshotsThenDeltasOnItsAck) {
    GameMap const map = makeFlatMap();
    LoopbackLink link;
    std::unique_ptr<GameHost> const owned = makeHost(map, crowdWorld(), link);
    GameHost& host = *owned;
    for (int t = 0; t < 7 * k_period + 2; ++t) {
        link.advance();
        host.poll();
        host.tick();
    }
    Channel& client = link.client();
    std::uint64_t const me = join(host, link, client);
    ASSERT_NE(me, k_unspawned_agent_id);

    SnapshotIntake intake;
    std::optional<TickParts> const first = nextTick(host, link, client);
    ASSERT_TRUE(first.has_value());
    EXPECT_TRUE(everyPartHasBase(*first, std::nullopt));
    for (std::vector<std::byte> const& p : first->parts) intake.add(p);
    std::optional<ReceivedSnapshot> const got_first = intake.takeNewest(first->tick_ns - 1);
    ASSERT_TRUE(got_first.has_value());
    EXPECT_EQ(serializeWorldState(got_first->world, got_first->sections, nullptr, me),
              serializeWorldState(viewedBy(host.state(), me), got_first->sections, nullptr, me));
    ASSERT_EQ(intake.rememberComplete(), std::vector<std::int64_t>{first->tick_ns});
    client.send(encodeInputs({}, {}, host.mapGeneration(), {.snapshot_tick_ns = first->tick_ns}));

    std::optional<TickParts> const next = nextTick(host, link, client);
    ASSERT_TRUE(next.has_value());
    EXPECT_TRUE(everyPartHasBase(*next, first->tick_ns));
    for (std::vector<std::byte> const& p : next->parts) intake.add(p);
    std::optional<ReceivedSnapshot> const got = intake.takeNewest(first->tick_ns);
    ASSERT_TRUE(got.has_value());
    EXPECT_EQ(serializeWorldState(got->world, got->sections, nullptr, got->owner),
              serializeWorldState(viewedBy(host.state(), me), got->sections, nullptr, me));
}

TEST(SnapshotPartsTest, EveryPartDatagramFitsAWholePayloadAt64Agents) {
    GameMap const map = makeFlatMap();
    LoopbackLink link;
    std::unique_ptr<GameHost> const owned = makeHost(map, crowdWorld(), link);
    GameHost& host = *owned;
    Channel& client = link.client();
    ASSERT_NE(join(host, link, client), k_unspawned_agent_id);

    SnapshotIntake intake;
    int ticks = 0;
    bool based = false;
    bool unbased = false;
    for (int t = 0; t < 12 * k_period; ++t) {
        for (TickParts const& tick : stepParts(host, link, client)) {
            ++ticks;
            (tick.header().base_tick_ns ? based : unbased) = true;
            for (std::vector<std::byte> const& p : tick.parts) {
                EXPECT_LE(p.size(), k_max_whole_payload_bytes) << "tick " << tick.tick_ns;
                intake.add(p);
            }
            // Ack every other tick so parts both against a base and against none are measured.
            for (std::int64_t const done : intake.rememberComplete()) {
                if (ticks % 2 == 0)
                    client.send(
                        encodeInputs({}, {}, host.mapGeneration(), {.snapshot_tick_ns = done}));
            }
        }
    }
    EXPECT_GT(ticks, 0);
    EXPECT_TRUE(based);
    EXPECT_TRUE(unbased);
}

TEST(SnapshotPartsTest, AnAckThatLeftTheRingGivesPartsWithoutABase) {
    GameMap const map = makeFlatMap();
    LoopbackLink link;
    std::unique_ptr<GameHost> const owned = makeHost(map, crowdWorld(), link);
    GameHost& host = *owned;
    Channel& client = link.client();
    ASSERT_NE(join(host, link, client), k_unspawned_agent_id);

    std::optional<TickParts> const base = nextTick(host, link, client);
    ASSERT_TRUE(base.has_value());
    client.send(encodeInputs({}, {}, host.mapGeneration(), {.snapshot_tick_ns = base->tick_ns}));
    std::optional<TickParts> const next = nextTick(host, link, client);
    ASSERT_TRUE(next.has_value());
    ASSERT_TRUE(everyPartHasBase(*next, base->tick_ns)) << "precondition: the ack was counted";

    int cadence = 1;
    for (int t = 0; t < 200 * k_period && cadence < 70; ++t) {
        cadence += static_cast<int>(stepParts(host, link, client).size());
    }
    ASSERT_GE(cadence, 70);
    for (int n = 0; n < 2; ++n) {
        std::optional<TickParts> const later = nextTick(host, link, client);
        ASSERT_TRUE(later.has_value());
        EXPECT_TRUE(everyPartHasBase(*later, std::nullopt))
            << "parts name a base the host's ring no longer holds";
    }
}

// End to end: a crowded snapshot tick missing its last part decodes partial, a client applying it
// keeps every agent, and the tick is remembered (acked) only once the missing part arrives.
TEST(SnapshotPartsSmokeTest, APartialTickAppliesWithoutLosingAgentsAndIsAckedOnlyWhenComplete) {
    GameMap const map = makeFlatMap();
    LoopbackLink link;
    std::unique_ptr<GameHost> const owned = makeHost(map, crowdWorld(), link);
    GameHost& host = *owned;
    Channel& client = link.client();
    std::uint64_t const me = join(host, link, client);
    ASSERT_NE(me, k_unspawned_agent_id);

    SnapshotIntake intake;
    std::optional<GameClient> game;
    std::int64_t applied_ns = -1;
    std::optional<TickParts> target;
    for (int t = 0; t < 40 * k_period && !target; ++t) {
        for (TickParts& tick : stepParts(host, link, client)) {
            if (game && tick.header().count >= 2 && tick.tick_ns > applied_ns) {
                target = std::move(tick);
                break;
            }
            for (std::vector<std::byte> const& p : tick.parts) intake.add(p);
            std::optional<ReceivedSnapshot> const got = intake.takeNewest(applied_ns);
            if (!got || !got->complete) continue;
            EXPECT_EQ(got->sections, k_joined_snapshot_sections);
            if (!game) {
                game.emplace(map, me, got->world, 64);
                game->setRemoteRoundSource(RemoteRoundSource::k_feed);
            } else {
                game->applySnapshot(got->world,
                                    hasSection(got->sections, SnapshotSections::k_projectiles),
                                    got->actions_received);
            }
            applied_ns = toNanos(got->world.tick);
            // Remembered but not acked, so the host keeps sending against no base: the size at
            // which a 64-agent tick needs more than one part.
            (void)intake.rememberComplete();
        }
    }
    ASSERT_TRUE(game.has_value()) << "no complete snapshot to start from";
    ASSERT_TRUE(target.has_value()) << "no snapshot of at least two parts arrived";
    std::set<std::uint64_t> const before = agentIds(game->state());
    ASSERT_GE(before.size(), static_cast<std::size_t>(k_crowd));

    std::size_t const last = target->parts.size() - 1;
    ASSERT_EQ(target->header(last).index, target->header().count - 1)
        << "precondition: every part of the tick arrived, the last one last";
    for (std::size_t i = 0; i < last; ++i) intake.add(target->parts[i]);
    std::optional<ReceivedSnapshot> const partial = intake.takeNewest(applied_ns);
    ASSERT_TRUE(partial.has_value()) << "a tick holding part 0 did not decode";
    EXPECT_FALSE(partial->complete);
    EXPECT_EQ(toNanos(partial->world.tick), target->tick_ns);

    game->applySnapshot(partial->world, false, partial->actions_received, false);
    std::set<std::uint64_t> const after = agentIds(game->state());
    for (std::uint64_t const id : before) {
        EXPECT_TRUE(after.contains(id)) << "agent " << id << " vanished on a partial apply";
    }

    std::vector<std::int64_t> const early = intake.rememberComplete();
    EXPECT_EQ(std::count(early.begin(), early.end(), target->tick_ns), 0)
        << "an incomplete tick was remembered";
    intake.add(target->parts[last]);
    std::vector<std::int64_t> const done = intake.rememberComplete();
    EXPECT_EQ(std::count(done.begin(), done.end(), target->tick_ns), 1)
        << "the completed tick was not remembered";
}

}  // namespace
}  // namespace unbound
