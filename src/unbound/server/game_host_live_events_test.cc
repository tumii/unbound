/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <map>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/launch_offset.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/server/round_launches.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// GameHost's live game events: each tick's events go to every joiner in that tick, as the
// encodeGameEventBatches of the tick, before that tick's snapshot parts; a joiner with a low
// reliable outbox sheds them. Driven by raw datagrams over a LoopbackLink.
namespace unbound {
namespace {

constexpr std::uint64_t k_first_bot_id = 100;

// The host's ego idle at the origin and `bots` bots in a row along x, k_first_bot_id upwards.
WorldState worldWithBots(int bots) {
    WorldState w;
    w.agents.push_back(makeAgent(0.0, 0.0, k_ego_agent_id));
    for (int i = 0; i < bots; ++i) {
        w.agents.push_back(
            makeAgent(400.0 * (i + 1), 0.0, k_first_bot_id + static_cast<std::uint64_t>(i)));
    }
    return w;
}

// The small slot's chaingun held down, aimed at (`aim_x_mm`, 0, `aim_z_mm`).
PlayerInputState fireAt(double aim_x_mm, double aim_z_mm = 1000.0) {
    PlayerInputState in;
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;
    in.controls.aim_target =
        Vec3Point<ExactLength>{exactLengthFromMm(static_cast<std::int64_t>(aim_x_mm)), 0 * mm,
                               exactLengthFromMm(static_cast<std::int64_t>(aim_z_mm))};
    return in;
}

// One test-side joiner: its endpoint, its reliable stream and every inner datagram it received.
struct Client {
    Channel* channel = nullptr;
    ReliableStream stream;
    std::int64_t now = 1000;
    // Whether it acks: drains its reliable stream back and acks every snapshot tick it receives.
    bool acks = true;
    // Whether it asks for a body when a Welcome names none.
    bool wants_body = false;
    std::vector<std::vector<std::byte>> log;
};

struct EventRig {
    LoopbackLink link;
    int bots;
    GameHost host;
    std::deque<Client> clients;
    // Host ticks run so far by step().
    std::int64_t steps = 0;
    // The fires of the rounds in flight, as the host remembers them, and the last tick's events as
    // it sends them.
    RoundLaunches launches;
    std::vector<NetGameEvent> sent_events;

    EventRig(int bot_count, int period, LinkConditions conditions = {})
        : link(conditions),
          bots(bot_count),
          host(
              makeFlatMap(), worldWithBots(bot_count), &link.server(),
              [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, period) {}

    // A new joiner that has sent its Hello (it reaches the host at the next poll()).
    Client& connect() {
        Channel* channel = clients.empty() ? &link.client() : &link.addClient();
        clients.emplace_back();
        clients.back().channel = channel;
        channel->send(encodeHello());
        return clients.back();
    }

    // Every bot holds its trigger down, aiming along the row past the last bot, or lets go.
    void setFiring(bool fire) {
        for (int i = 0; i < bots; ++i) {
            host.setBotInput(k_first_bot_id + static_cast<std::uint64_t>(i),
                             fire ? fireAt(400.0 * (bots + 10)) : PlayerInputState{});
        }
    }

    // Every bot fires into the ground at its feet, so nobody is hit.
    void setFiringDown() {
        for (int i = 0; i < bots; ++i) {
            double const x = 400.0 * (i + 1);
            host.setBotInput(k_first_bot_id + static_cast<std::uint64_t>(i), fireAt(x, -1000.0));
        }
    }

    void receive(Client& c) {
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : c.channel->receive()) {
            try {
                c.stream.unwrap(std::move(dg), &inner);
            } catch (std::exception const&) {
            }
        }
        std::optional<std::int64_t> last_acked;
        for (std::vector<std::byte>& dg : inner) {
            if (c.acks && messageType(dg) == MessageType::k_snapshot_part) {
                std::int64_t const tick_ns = decodeSnapshotPartHeader(dg).tick_ns;
                if (last_acked != tick_ns)
                    c.channel->send(
                        encodeInputs({}, {}, host.mapGeneration(), {.snapshot_tick_ns = tick_ns}));
                last_acked = tick_ns;
            }
            if (c.wants_body && messageType(dg) == MessageType::k_welcome &&
                decodeWelcomeAgentId(dg) == k_unspawned_agent_id) {
                c.channel->send(encodeSpawnRequest(
                    SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
            }
            c.log.push_back(std::move(dg));
        }
        ++c.now;
        if (c.acks) {
            for (std::vector<std::byte>& out : c.stream.drainOutgoing(c.now)) {
                c.channel->send(std::move(out));
            }
        }
        c.channel->send(encodePing(0));  // keeps a Hello-only joiner alive
    }

    // What the joiners sent lands, the host polls and ticks, what it sent lands and every joiner
    // reads and answers.
    void step() {
        link.advance();
        host.poll();
        host.tick();
        sent_events =
            launches.withLaunchOffsets(toNetEvents(host.events()), host.state().projectiles);
        ++steps;
        link.advance();
        for (Client& c : clients) receive(c);
    }

    // The k_game_events batches the header promises for the tick just run.
    [[nodiscard]] std::vector<std::vector<std::byte>> expectedBatches() const {
        return encodeGameEventBatches(sent_events, host.mapGeneration(),
                                      k_live_game_events_max_bytes);
    }
};

// The k_game_events datagrams of `log` from index `from` on.
std::vector<std::vector<std::byte>> batchesIn(std::vector<std::vector<std::byte>> const& log,
                                              std::size_t from = 0) {
    std::vector<std::vector<std::byte>> out;
    for (std::size_t i = from; i < log.size(); ++i) {
        if (messageType(log[i]) == MessageType::k_game_events) out.push_back(log[i]);
    }
    return out;
}

std::size_t countOf(std::vector<std::vector<std::byte>> const& log, MessageType type,
                    std::size_t from = 0) {
    std::size_t n = 0;
    for (std::size_t i = from; i < log.size(); ++i) n += messageType(log[i]) == type ? 1 : 0;
    return n;
}

// Off the cadence the batches go out on their own; on a cadence tick they go out in the same tick
// as that tick's snapshot parts. (The header promises the events are queued before the snapshot,
// not their order on the link: the reliable drain follows the snapshot send.)
TEST(GameHostLiveEventsTest, EachTicksEventsArriveInThatTickOnAndOffTheCadence) {
    EventRig rig(2, 10);
    Client& c = rig.connect();
    for (int t = 0; t < 20; ++t) rig.step();
    rig.setFiring(true);
    int ticks_with_events_off_cadence = 0;
    int ticks_with_events_on_cadence = 0;
    for (int t = 0; t < 200; ++t) {
        std::size_t const mark = c.log.size();
        rig.step();
        std::vector<std::vector<std::byte>> const expected = rig.expectedBatches();
        EXPECT_TRUE(batchesIn(c.log, mark) == expected)
            << "tick " << t << ": got " << countOf(c.log, MessageType::k_game_events, mark)
            << " of " << expected.size() << " batches";
        if (expected.empty()) continue;
        bool const cadence = countOf(c.log, MessageType::k_snapshot_part, mark) > 0;
        ++(cadence ? ticks_with_events_on_cadence : ticks_with_events_off_cadence);
    }
    ASSERT_GT(ticks_with_events_off_cadence, 0) << "test setup: no events between cadence ticks";
    ASSERT_GT(ticks_with_events_on_cadence, 0) << "test setup: no events on a cadence tick";
}

TEST(GameHostLiveEventsTest, ATickPastOneBatchIsSplitIntoSeveralWithinTheLiveLimit) {
    EventRig rig(150, 10);
    Client& c = rig.connect();
    for (int t = 0; t < 20; ++t) rig.step();
    rig.setFiring(true);
    bool split_seen = false;
    for (int t = 0; t < 300 && !split_seen; ++t) {
        std::size_t const mark = c.log.size();
        rig.step();
        std::vector<std::vector<std::byte>> const expected = rig.expectedBatches();
        std::vector<std::vector<std::byte>> const got = batchesIn(c.log, mark);
        EXPECT_TRUE(got == expected) << "tick " << t;
        if (got.size() < 2) continue;
        split_seen = true;
        std::vector<NetGameEvent> joined;
        for (std::vector<std::byte> const& batch : got) {
            EXPECT_LE(batch.size(), k_live_game_events_max_bytes);
            std::vector<NetGameEvent> const events = decodeGameEvents(batch);
            joined.insert(joined.end(), events.begin(), events.end());
        }
        std::vector<NetGameEvent> const produced = toNetEvents(rig.host.events());
        ASSERT_EQ(joined.size(), produced.size());
        for (std::size_t i = 0; i < produced.size(); ++i) {
            EXPECT_EQ(joined[i].kind, produced[i].kind) << i;
            EXPECT_EQ(joined[i].owner, produced[i].owner) << i;
            EXPECT_EQ(joined[i].projectile_id, produced[i].projectile_id) << i;
        }
    }
    ASSERT_TRUE(split_seen) << "test setup: no tick's events outgrew one batch";
}

TEST(GameHostLiveEventsTest, AJoinerHelloingBetweenTicksGetsTheEventsOfTheFollowingTicksOnly) {
    EventRig rig(2, 10);
    Client& early = rig.connect();
    for (int t = 0; t < 20; ++t) rig.step();
    rig.setFiring(true);
    for (int t = 0; t < 40; ++t) rig.step();
    ASSERT_FALSE(batchesIn(early.log).empty()) << "test setup: no events before the Hello";

    Client& late = rig.connect();  // between two ticks
    std::vector<std::vector<std::byte>> expected;
    for (int t = 0; t < 60; ++t) {
        rig.step();
        std::vector<std::vector<std::byte>> const tick_batches = rig.expectedBatches();
        expected.insert(expected.end(), tick_batches.begin(), tick_batches.end());
    }
    ASSERT_FALSE(expected.empty()) << "test setup: no events after the Hello";
    EXPECT_TRUE(batchesIn(late.log) == expected)
        << "got " << countOf(late.log, MessageType::k_game_events) << " of " << expected.size();
}

TEST(GameHostLiveEventsTest, EventsAfterAMapChangeCarryTheNewGeneration) {
    EventRig rig(2, 10);
    Client& c = rig.connect();
    for (int t = 0; t < 20; ++t) rig.step();
    rig.host.changeMap("flat", makeFlatMap(), worldWithBots(2));
    ASSERT_GE(rig.host.mapGeneration(), 1U);
    std::size_t const mark = c.log.size();
    rig.setFiring(true);
    for (int t = 0; t < 100; ++t) rig.step();
    std::vector<std::vector<std::byte>> const batches = batchesIn(c.log, mark);
    ASSERT_FALSE(batches.empty()) << "test setup: nobody fired on the new map";
    for (std::vector<std::byte> const& batch : batches) {
        EXPECT_EQ(decodeGameEventsMapGeneration(batch), rig.host.mapGeneration());
    }
}

void expectSamePoint(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    EXPECT_QUANTITY_EQ(a.x, b.x);
    EXPECT_QUANTITY_EQ(a.y, b.y);
    EXPECT_QUANTITY_EQ(a.z, b.z);
}

std::vector<NetGameEvent> decodedAll(std::vector<std::vector<std::byte>> const& batches) {
    std::vector<NetGameEvent> out;
    for (std::vector<std::byte> const& batch : batches) {
        std::vector<NetGameEvent> const events = decodeGameEvents(batch);
        out.insert(out.end(), events.begin(), events.end());
    }
    return out;
}

// Every despawn a joiner gets, worked out with the k_fire it got, is where the host ended the
// round, while the record feed of the same tick carries that place itself.
TEST(GameHostLiveEventsTest, ALiveDespawnEndsWhereTheHostEndedTheRoundAndTheFeedIsAbsolute) {
    EventRig rig(3, 10);
    rig.host.setRecordFeed(true);
    Client& c = rig.connect();
    for (int t = 0; t < 20; ++t) rig.step();
    (void)rig.host.takeRecordFeed();
    for (int i = 0; i < rig.bots; ++i) {  // at the ground tens of metres away, past each other
        rig.host.setBotInput(k_first_bot_id + static_cast<std::uint64_t>(i),
                             fireAt(50'000.0 + 10'000.0 * i, 0.0));
    }
    std::map<std::uint64_t, NetGameEvent> fires;
    int relative = 0;
    for (int t = 0; t < 300; ++t) {
        std::size_t const mark = c.log.size();
        rig.step();
        std::vector<NetGameEvent> const live = decodedAll(batchesIn(c.log, mark));
        std::vector<NetGameEvent> const fed = decodedAll(batchesIn(rig.host.takeRecordFeed()));
        std::vector<NetGameEvent> const produced = toNetEvents(rig.host.events());
        ASSERT_EQ(live.size(), produced.size()) << "tick " << t;
        ASSERT_GE(fed.size(), produced.size()) << "tick " << t;  // the bounces follow
        for (std::size_t i = 0; i < produced.size(); ++i) {
            if (live[i].kind == NetEventKind::k_fire) fires[live[i].projectile_id] = live[i];
            EXPECT_FALSE(fed[i].from_launch.has_value());
            expectSamePoint(fed[i].position, produced[i].position);
            if (!live[i].from_launch) {
                expectSamePoint(live[i].position, produced[i].position);
                continue;
            }
            ++relative;
            ASSERT_TRUE(fires.contains(live[i].projectile_id));
            std::optional<Vec3Point<ExactLength>> const place =
                endPosition(live[i], fires[live[i].projectile_id]);
            ASSERT_TRUE(place.has_value());
            expectSamePoint(*place, produced[i].position);
        }
    }
    EXPECT_GT(relative, 0) << "test setup: no end was sent relative to its launch";
}

// A joiner that came after a round was fired cannot place its end, but learns that it ended.
TEST(GameHostLiveEventsTest, AJoinerWithoutARoundsFireStillGetsItsEnd) {
    EventRig rig(3, 10);
    for (int t = 0; t < 20; ++t) rig.step();
    for (int i = 0; i < rig.bots; ++i) {
        rig.host.setBotInput(k_first_bot_id + static_cast<std::uint64_t>(i),
                             fireAt(50'000.0 + 10'000.0 * i, 0.0));
    }
    for (int t = 0; t < 200; ++t) rig.step();
    Client& late = rig.connect();
    std::set<std::uint64_t> fired_since;
    int ends_without_fire = 0;
    for (int t = 0; t < 60; ++t) {
        std::size_t const mark = late.log.size();
        rig.step();
        std::vector<NetGameEvent> const live = decodedAll(batchesIn(late.log, mark));
        std::vector<NetGameEvent> const produced = toNetEvents(rig.host.events());
        ASSERT_EQ(live.size(), produced.size()) << "tick " << t;
        for (std::size_t i = 0; i < produced.size(); ++i) {
            if (live[i].kind == NetEventKind::k_fire) fired_since.insert(live[i].projectile_id);
            if (live[i].kind != NetEventKind::k_despawn || !live[i].from_launch) continue;
            if (fired_since.contains(live[i].projectile_id)) continue;
            ++ends_without_fire;
            EXPECT_EQ(produced[i].kind, NetEventKind::k_despawn);
            EXPECT_EQ(live[i].projectile_id, produced[i].projectile_id);
            EXPECT_EQ(live[i].tick, produced[i].tick);
            EXPECT_EQ(live[i].owner, produced[i].owner);
            EXPECT_EQ(live[i].weapon, produced[i].weapon);
        }
    }
    EXPECT_GT(ends_without_fire, 0) << "test setup: no round was in flight at the Hello";
}

// The map changes with rounds in flight: every end sent on the new map is placed by a fire sent on
// the new map, where the host ended the round, and never needs a fire of the old one.
TEST(GameHostLiveEventsTest, EndsAfterAMapChangeArePlacedByFiresOfTheNewMapOnly) {
    EventRig rig(3, 10);
    Client& c = rig.connect();
    auto const fire_far = [&rig] {
        for (int i = 0; i < rig.bots; ++i) {
            rig.host.setBotInput(k_first_bot_id + static_cast<std::uint64_t>(i),
                                 fireAt(50'000.0 + 10'000.0 * i, 0.0));
        }
    };
    for (int t = 0; t < 20; ++t) rig.step();
    fire_far();
    for (int t = 0; t < 200 && rig.host.state().projectiles.empty(); ++t) rig.step();
    ASSERT_FALSE(rig.host.state().projectiles.empty()) << "test setup: no round in flight";

    rig.host.changeMap("flat", makeFlatMap(), worldWithBots(rig.bots));
    fire_far();
    std::map<std::uint64_t, NetGameEvent> fires;
    int relative = 0;
    for (int t = 0; t < 300; ++t) {
        std::size_t const mark = c.log.size();
        rig.step();
        std::vector<NetGameEvent> const live = decodedAll(batchesIn(c.log, mark));
        std::vector<NetGameEvent> const produced = toNetEvents(rig.host.events());
        ASSERT_EQ(live.size(), produced.size()) << "tick " << t;
        for (std::size_t i = 0; i < produced.size(); ++i) {
            if (live[i].kind == NetEventKind::k_fire) fires[live[i].projectile_id] = live[i];
            if (!live[i].from_launch) {
                expectSamePoint(live[i].position, produced[i].position);
                continue;
            }
            ++relative;
            ASSERT_TRUE(fires.contains(live[i].projectile_id)) << "a fire of the old map";
            std::optional<Vec3Point<ExactLength>> const place =
                endPosition(live[i], fires[live[i].projectile_id]);
            ASSERT_TRUE(place.has_value());
            expectSamePoint(*place, produced[i].position);
        }
    }
    EXPECT_GT(relative, 0) << "test setup: no end was sent relative to its launch";
}

// A joiner that never acks fills its reliable outbox; once it is down to the reserve, its event
// batches are shed (counted, not refused) while other messages still queue, and an acking joiner
// beside it misses nothing.
TEST(GameHostLiveEventsTest, AJoinerAtTheOutboxReserveShedsEventsButKeepsOtherMessages) {
    EventRig rig(1000, 10);
    Client& stuck = rig.connect();
    Client& acking = rig.connect();
    stuck.acks = false;
    // Both hold an agent id, so both are sent the host's chat line.
    acking.wants_body = true;
    stuck.wants_body = true;
    for (int t = 0; t < 10; ++t) rig.step();
    ASSERT_EQ(rig.host.clientIds().size(), 2U) << "test setup: a joiner did not spawn";
    rig.setFiringDown();

    // A tick sheds for the stuck joiner either nothing or every batch of the tick; the acking
    // joiner gets every batch of every tick.
    auto const step_and_check = [&](int t) {
        std::size_t const acking_mark = acking.log.size();
        std::size_t const stuck_mark = stuck.log.size();
        std::uint64_t const shed_before = rig.host.gameEventBatchesShed();
        rig.step();
        std::vector<std::vector<std::byte>> const expected = rig.expectedBatches();
        EXPECT_TRUE(batchesIn(acking.log, acking_mark) == expected)
            << "step " << t << ": the acking joiner got "
            << countOf(acking.log, MessageType::k_game_events, acking_mark) << " of "
            << expected.size() << " batches";
        std::uint64_t const shed = rig.host.gameEventBatchesShed() - shed_before;
        std::size_t const queued = countOf(stuck.log, MessageType::k_game_events, stuck_mark);
        if (shed > 0) {
            EXPECT_EQ(shed, expected.size()) << "step " << t;
            EXPECT_EQ(queued, 0U) << "step " << t << ": a batch of a shedding tick was queued";
        } else {
            EXPECT_EQ(queued, expected.size()) << "step " << t;
        }
        return std::pair{shed, expected.size()};
    };

    // Until the first shed: the stuck joiner is released k_client_timeout_ticks after its oldest
    // unacked message, so the reserve must be reached well before that.
    bool shedding = false;
    for (int t = 0; t < k_client_timeout_ticks - 50 && !shedding; ++t) {
        shedding = step_and_check(t).first > 0;
    }
    ASSERT_TRUE(shedding) << "test setup: the outbox never reached the reserve";
    std::size_t const stuck_batches = countOf(stuck.log, MessageType::k_game_events);
    ASSERT_GT(stuck_batches, 0U) << "test setup: the stuck joiner never got events";

    // A chat line queued after that still goes out, and nothing was refused.
    std::size_t const chat_mark = stuck.log.size();
    rig.host.postLocalChat(ChatScope::k_all, "still queued");
    step_and_check(-1);
    EXPECT_EQ(countOf(stuck.log, MessageType::k_chat_line, chat_mark), 1U)
        << "the chat line was not queued for the shedding joiner";
    EXPECT_EQ(rig.host.reliableSendsRefused(), 0U);

    // The outbox never recovers (no acks): every later tick with events sheds them all.
    int ticks_shed = 0;
    // A handful of fire cycles; later the match goes live and every body is replaced, a burst of
    // other reliable messages this test does not want in its window.
    for (int t = 0; t < 20; ++t) {
        auto const [shed, batches] = step_and_check(t);
        EXPECT_EQ(shed, batches) << "after the first shed, step " << t;
        ticks_shed += shed > 0 ? 1 : 0;
    }
    EXPECT_GT(ticks_shed, 0) << "test setup: no events after the first shed";
    EXPECT_EQ(countOf(stuck.log, MessageType::k_game_events), stuck_batches);
}

// Smoke: two bots fight while a joiner sits on a lossy link; the reliable stream brings it every
// fire event the host produced exactly once and in order, each soon after the tick it happened in.
TEST(GameHostLiveEventsSmokeTest, EveryFireReachesALossyJoinerOnceInOrderAndPromptly) {
    constexpr int k_period = 10;
    constexpr int k_latency = 1;
    EventRig rig(2, k_period,
                 LinkConditions{.latency_ticks = k_latency, .drop_probability = 0.1, .seed = 7});
    Client& c = rig.connect();
    for (int t = 0; t < 30; ++t) rig.step();
    // Each bot aims at the other.
    rig.host.setBotInput(k_first_bot_id, fireAt(800.0));
    rig.host.setBotInput(k_first_bot_id + 1, fireAt(400.0));

    struct Fire {
        NetGameEvent event;
        std::int64_t step = 0;
    };
    std::vector<Fire> produced;
    std::vector<Fire> received;
    auto const run = [&](int ticks) {
        for (int t = 0; t < ticks; ++t) {
            std::size_t const mark = c.log.size();
            rig.step();
            for (NetGameEvent const& e : toNetEvents(rig.host.events())) {
                if (e.kind == NetEventKind::k_fire) produced.push_back({e, rig.steps});
            }
            for (std::vector<std::byte> const& batch : batchesIn(c.log, mark)) {
                for (NetGameEvent const& e : decodeGameEvents(batch)) {
                    if (e.kind == NetEventKind::k_fire) received.push_back({e, rig.steps});
                }
            }
        }
    };
    run(300);
    rig.setFiring(false);
    run(200);  // every resend lands

    ASSERT_GE(produced.size(), 10U) << "test setup: the bots hardly fired";
    ASSERT_EQ(received.size(), produced.size());
    std::int64_t total_delay = 0;
    for (std::size_t i = 0; i < produced.size(); ++i) {
        EXPECT_EQ(received[i].event.tick, produced[i].event.tick) << i;
        EXPECT_EQ(received[i].event.owner, produced[i].event.owner) << i;
        EXPECT_EQ(received[i].event.projectile_id, produced[i].event.projectile_id) << i;
        total_delay += received[i].step - produced[i].step;
    }
    double const mean_delay =
        static_cast<double>(total_delay) / static_cast<double>(produced.size());
    EXPECT_LT(mean_delay, k_period / 2.0 + k_latency);
}

}  // namespace
}  // namespace unbound
