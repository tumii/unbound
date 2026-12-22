/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/net/delay_stream.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/stream_memory.hpp"
#include "src/unbound/server/delay_ring.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/server/server_command.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

// Smoke test: a GameHost with two fighting bots over a LoopbackLink, its record feed, state and
// presentation fed to a DelayRing each tick the way a server feeds it; the due batches rebuild the
// host's worlds and the feed's messages.
namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;

constexpr auto k_disc_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_3);
constexpr std::int64_t k_ticks = 1200;
constexpr std::int64_t k_delay_ticks = 300;

GameMap flagMap() {
    GameMap map = makeFlatMap();
    for (std::uint8_t team = 1; team <= 2; ++team) {
        MapObjective stand;
        stand.kind = ObjectiveKind::k_flag_stand;
        stand.team_id = team;
        stand.x_mm = team == 1 ? -9000.0 : 9000.0;
        map.objectives.push_back(stand);
    }
    return map;
}

PlayerState fighter(double x_mm, suit::SuitType suit) {
    PlayerState p = makeAgent(x_mm, 0.0, 0, suit);
    p.spawn.loadout.weapons[k_disc_slot] = weapon::WeaponType::k_disc_launcher_s;
    p.live.slots.magazine_rounds[k_disc_slot] =
        magazineRounds(weapon::WeaponType::k_disc_launcher_s);
    return p;
}

// Half a second of chaingun, then half a second of discs into the ground ahead, jetting between.
PlayerInputState fightInput(std::int64_t t, double aim_x_mm) {
    PlayerInputState in = egoInput(static_cast<int>(t));
    bool const discs = (t / 50) % 2 == 1;
    if (discs) in.intents.select_slot = k_disc_slot;
    in.intents.fire_pressed = t % 50 == 30;
    in.controls.aim_target = Vec3Point<ExactLength>{
        exactLengthFromMm(static_cast<std::int64_t>(aim_x_mm)), 0 * mm, 0 * mm};
    return in;
}

struct Match {
    LoopbackLink link;
    GameHost host{flagMap(),
                  WorldState{},
                  &link.server(),
                  [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); },
                  256,
                  5};
    DelayRing ring{k_ticks};
    std::uint64_t left = 0;
    std::uint64_t right = 0;
    std::vector<Bytes> worlds;                 // per ring tick, as a replay serializes them
    std::vector<std::vector<Bytes>> recorded;  // per ring tick, the feed's recorded datagrams
    std::vector<std::uint32_t> generations;    // per ring tick
    bool saw_projectiles = false;
    bool saw_explosions = false;
    bool saw_flags = false;

    Match() {
        addBots();
        host.setRecordFeed(true);
    }

    void addBots() {
        left = host.addBot(fighter(-4000.0, suit::SuitType::k_heavy));
        right = host.addBot(fighter(4000.0, suit::SuitType::k_light));
    }

    void run(std::int64_t ticks) {
        for (std::int64_t i = 0; i < ticks; ++i) {
            auto const t = static_cast<std::int64_t>(worlds.size());
            host.setBotInput(left, fightInput(t, 2000.0));
            host.setBotInput(right, fightInput(t + 25, -2000.0));
            link.advance();
            host.poll();
            host.tick();
            std::vector<Bytes>& kept = recorded.emplace_back();
            for (Bytes const& dg : host.takeRecordFeed()) {
                ring.observe(dg);
                if (replay::isRecordedMessage(replay::Role::k_server, messageType(dg))) {
                    kept.push_back(dg);
                }
            }
            ring.tick(host.state(), host.presentation(), host.mapGeneration());
            worlds.push_back(
                serializeWorldState(host.state(), k_delay_world_sections, &host.presentation()));
            generations.push_back(host.mapGeneration());
            saw_projectiles |= !host.state().projectiles.empty();
            saw_explosions |= !host.state().explosions.empty();
            saw_flags |= !host.state().flags.empty();
        }
    }

    // How many convergent types the feed has carried up to and including ring tick `t`.
    std::size_t convergentTypesUpTo(std::uint64_t t) const {
        std::set<MessageType> types;
        for (std::uint64_t i = 0; i <= t; ++i) {
            for (Bytes const& dg : recorded[i]) {
                if (replay::isConvergentMessage(messageType(dg))) types.insert(messageType(dg));
            }
        }
        return types.size();
    }

    // Decodes every batch due at `delay` from the key `start` on and compares it with the host.
    void checkDueBatches(std::optional<std::uint64_t> start, std::int64_t delay) const {
        ASSERT_TRUE(start.has_value());
        DelayWorldDecoder decoder;
        std::uint64_t next_tick = 0;
        for (std::uint64_t n = *start; ring.dueBatch(n, delay) != nullptr; ++n) {
            DelayBatch const batch = decodeDelayBatch(*ring.dueBatch(n, delay));
            if (n != *start) EXPECT_EQ(batch.first_tick, next_tick);
            next_tick = batch.first_tick + batch.tick_count;
            EXPECT_LE(static_cast<std::int64_t>(next_tick) - 1 + delay,
                      static_cast<std::int64_t>(worlds.size()) - 1)
                << "batch " << n << " holds a tick younger than the delay";
            EXPECT_EQ(batch.map_generation, generations[batch.first_tick]);

            std::optional<Bytes> const world = decoder.feed(batch);
            EXPECT_TRUE(world.has_value()) << "batch " << n;
            EXPECT_TRUE(world == worlds[batch.first_tick]) << "world of tick " << batch.first_tick;

            // Behind a key's convergent group, each tick's messages are the feed's.
            std::size_t const group = batch.key ? convergentTypesUpTo(batch.first_tick) : 0;
            EXPECT_GE(batch.messages.size(), group);
            std::vector<std::vector<Bytes>> per_tick(batch.tick_count);
            for (std::size_t i = group; i < batch.messages.size(); ++i) {
                per_tick[batch.messages[i].tick_offset].push_back(batch.messages[i].datagram);
            }
            for (std::size_t offset = 0; offset < per_tick.size(); ++offset) {
                EXPECT_TRUE(per_tick[offset] == recorded[batch.first_tick + offset])
                    << "messages of tick " << batch.first_tick + offset;
            }
        }
        // They reach the newest tick old enough, up to one batch still partly too young.
        EXPECT_GT(static_cast<std::int64_t>(next_tick) + k_delay_batch_max_ticks,
                  static_cast<std::int64_t>(worlds.size()) - delay);
    }
};

TEST(DelayRingSmokeTest, TheBatchesDueToADelayedSpectatorRebuildTheHostsMatch) {
    Match match;
    match.run(k_ticks);
    ASSERT_TRUE(match.saw_projectiles);
    ASSERT_TRUE(match.saw_explosions);
    ASSERT_TRUE(match.saw_flags);
    match.checkDueBatches(match.ring.startFor(k_delay_ticks), k_delay_ticks);
    // The whole match as one chain, its periodic keys included.
    ASSERT_EQ(match.ring.oldest(), 0u);
    match.checkDueBatches(match.ring.oldest(), 0);
}

TEST(DelayRingSmokeTest, ASpectatorWhoStartedBeforeAMapChangeFollowsItAcross) {
    Match match;
    match.run(403);  // off the batch grid: the change cuts a batch short
    std::optional<std::uint64_t> const start = match.ring.startFor(k_delay_ticks);
    ASSERT_TRUE(start.has_value());
    match.host.changeMap("flat2", flagMap(), WorldState{});
    match.addBots();
    match.run(500);

    match.checkDueBatches(start, k_delay_ticks);

    std::set<std::uint32_t> generations;
    for (std::uint64_t n = *start; match.ring.dueBatch(n, k_delay_ticks) != nullptr; ++n) {
        DelayBatch const batch = decodeDelayBatch(*match.ring.dueBatch(n, k_delay_ticks));
        if (generations.insert(batch.map_generation).second) EXPECT_TRUE(batch.key);
    }
    EXPECT_EQ(generations.size(), 2u) << "the due batches never crossed the map change";
}

// A tdm warmup on a listen host (team 1, not ready) that one joiner (team 2) floods with /ready:
// each one is a server line to everyone, so a batch's lines alone pass the transport's limit.
TEST(DelayRingSmokeTest, AReadyFloodInWarmupLeavesEveryBatchSendableAndTheWorldsUnbroken) {
    LoopbackLink link;
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    GameHost host(
        makeFlatMap(), initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    ModeRules rules = rulesFor(ModeKind::k_tdm);
    rules.warmup_s = 600;
    host.setModeRules(rules);
    ASSERT_TRUE(host.requestLocalTeam(1));
    host.setRecordFeed(true);

    DelayRing ring(k_ticks);
    std::vector<Bytes> worlds;
    std::vector<std::size_t> observed_bytes;  // per ring tick, of the recorded datagrams
    ReliableStream stream;
    std::int64_t now_ticks = 0;
    auto const run = [&](int ticks, int ready_lines_per_tick) {
        for (int t = 0; t < ticks; ++t) {
            for (int i = 0; i < ready_lines_per_tick; ++i) {
                link.client().send(encodeChat(ChatMessage{ChatScope::k_all, "/ready"}));
            }
            for (Bytes& out : stream.drainOutgoing(++now_ticks)) link.client().send(std::move(out));
            link.advance();
            host.poll();
            for (PendingCommand const& p : host.takePendingCommands()) {
                if (auto const* ready = std::get_if<ReadyCommand>(&p.command)) {
                    host.toggleReady(ready->agent_id);
                }
            }
            host.tick();
            std::size_t bytes = 0;
            for (Bytes const& dg : host.takeRecordFeed()) {
                ring.observe(dg);
                if (replay::isRecordedMessage(replay::Role::k_server, messageType(dg))) {
                    bytes += dg.size();
                }
            }
            observed_bytes.push_back(bytes);
            ring.tick(host.state(), host.presentation(), host.mapGeneration());
            worlds.push_back(
                serializeWorldState(host.state(), k_delay_world_sections, &host.presentation()));
            link.advance();
            std::vector<Bytes> inner;
            for (auto& [from, dg] : link.client().receive()) stream.unwrap(std::move(dg), &inner);
        }
    };
    link.client().send(encodeHello());
    stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 2}));
    run(10, 0);
    link.client().send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
    run(10, 0);
    ASSERT_EQ(host.clientIds().size(), 1u) << "test setup: the joiner plays";
    run(4 * k_delay_batch_max_ticks, 500);
    run(2 * k_delay_batch_max_ticks, 0);
    ASSERT_EQ(host.match().phase, MatchPhase::k_warmup);

    DelayWorldDecoder decoder;
    int over = 0;
    ASSERT_EQ(ring.oldest(), 0u);
    std::uint64_t next_tick = 0;
    for (std::uint64_t n = 0; ring.dueBatch(n, 0) != nullptr; ++n) {
        Bytes const& datagram = *ring.dueBatch(n, 0);
        EXPECT_LE(datagram.size(), k_max_delay_batch_bytes) << "batch " << n;
        DelayBatch const batch = decodeDelayBatch(datagram);
        EXPECT_EQ(batch.first_tick, next_tick);
        next_tick = batch.first_tick + batch.tick_count;
        EXPECT_TRUE(decoder.feed(batch) == worlds[batch.first_tick]) << "batch " << n;
        std::size_t bytes = 0;
        for (std::uint64_t t = batch.first_tick; t < next_tick; ++t) bytes += observed_bytes[t];
        if (bytes > k_max_delay_batch_bytes) ++over;
    }
    EXPECT_EQ(next_tick, worlds.size());
    EXPECT_GE(over, 3) << "test setup: the flood never passed the limit";
}

}  // namespace
}  // namespace unbound
