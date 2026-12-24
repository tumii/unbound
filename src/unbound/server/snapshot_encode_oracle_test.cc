/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The k_snapshot_part datagrams a GameHost sends four joiners of different ack habits over a lossy
// link, compared byte for byte with the parts record_delta_oracle encodes for each joiner alone,
// both sides of every delta coming from what that joiner decoded; and every decoded world compared
// with what GameHost's "Snapshots" says that joiner is sent of the host's world of that tick.
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/client/game_client.hpp"
#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/fragment.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/net/snapshot_baselines.hpp"
#include "src/unbound/net/snapshot_intake.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/sync/record_delta.hpp"
#include "src/unbound/sync/record_delta_oracle.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/testing/sent_world.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/remote_round.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;

constexpr int k_period = 5;
constexpr int k_ticks = 800;
constexpr std::uint64_t k_first_bot = 100;
constexpr std::uint64_t k_bots = 40;
/// How far a firing joiner predicts ahead of the host: more than the link's round trip.
constexpr int k_lead_ticks = 12;

/// The records the host built `s` from (SnapshotBaselines::remember).
SnapshotRecords recordsOf(ReceivedSnapshot const& s) {
    return snapshotRecords(s.world, s.sections, nullptr, s.owner);
}

/// The host's world after each tick, by tick.
using HostHistory = std::map<std::int64_t, WorldState>;

/// What the compared snapshots of one joiner covered.
struct Coverage {
    int compared = 0;
    int without_base = 0;
    int with_base = 0;
    int several_parts = 0;
    int viewer_changed = 0;
    int with_own_rounds = 0;
    int with_uplink_slack = 0;
    int with_bot_skiing = 0;
    int with_bot_roped = 0;
    int with_bot_cooling = 0;
    /// Host ticks between the snapshot and its base, at most.
    std::int64_t oldest_base_ticks = 0;
};

/// A joiner that decodes every snapshot tick it receives whole, compares its datagrams with the
/// oracle's and acks the ones `should_ack` picks.
struct Joiner {
    Channel* link = nullptr;
    /// The host tick from which on it asks for a body.
    int spawn_from = 0;
    /// Whether to ack a decoded snapshot; the second argument counts them from 0.
    std::function<bool(ReceivedSnapshot const&, int)> should_ack;
    /// Whether it predicts, fires and sends its inputs, so it has rounds and its parts carry an
    /// uplink slack.
    bool sends_inputs = false;

    ReliableStream stream{};
    SnapshotIntake intake{};
    std::optional<std::uint64_t> agent_id{};
    std::unique_ptr<GameClient> game{};
    bool welcomed = false;
    int decoded_count = 0;
    TickPoint applied = tickFromNanos(0);
    std::map<std::int64_t, std::map<std::uint8_t, Bytes>> parts{};
    std::map<std::int64_t, ReceivedSnapshot> decoded{};
    Coverage seen{};
};

/// The parts of `tick` against the oracle's, both sides rebuilt from what `j` decoded.
void compareWithOracle(Joiner& j, std::int64_t tick) {
    std::map<std::uint8_t, Bytes> const& parts = j.parts.at(tick);
    ReceivedSnapshot const& got = j.decoded.at(tick);
    SnapshotPartHeader const header = decodeSnapshotPartHeader(parts.begin()->second);
    SnapshotRecords base;
    if (header.base_tick_ns) {
        ReceivedSnapshot const& from = j.decoded.at(*header.base_tick_ns);
        base = recordsOf(from);
        ++j.seen.with_base;
        if (from.owner != got.owner) ++j.seen.viewer_changed;
        j.seen.oldest_base_ticks =
            std::max(j.seen.oldest_base_ticks, (tick - *header.base_tick_ns) / k_test_tick_ns);
    } else {
        ++j.seen.without_base;
    }
    std::vector<Bytes> const want =
        encodeRecordDeltaParts(base, recordsOf(got), AgentEntryCoding::k_fields,
                               k_max_whole_payload_bytes - snapshotPartHeaderBytes(header));
    ASSERT_EQ(std::size_t{header.count}, want.size());
    ASSERT_EQ(parts.size(), want.size());
    for (auto const& [index, datagram] : parts) {
        EXPECT_TRUE(decodeSnapshotPartDelta(datagram) == want[index])
            << "part " << int{index} << " of " << want.size();
    }
    ++j.seen.compared;
    if (want.size() > 1) ++j.seen.several_parts;
    for (ProjectileState const& p : got.world.projectiles) {
        EXPECT_FALSE(isRemoteAgentRound(p, j.agent_id.value_or(k_unspawned_agent_id)));
    }
    if (!got.world.projectiles.empty()) ++j.seen.with_own_rounds;
    if (header.uplink_slack_ticks) ++j.seen.with_uplink_slack;
}

/// The world `j` decoded for `tick` against what it is sent of the host's world of that tick.
void compareWithHost(Joiner& j, std::int64_t tick, HostHistory const& history) {
    ReceivedSnapshot const& got = j.decoded.at(tick);
    if (got.owner) EXPECT_EQ(got.owner, j.agent_id.value_or(*got.owner));
    WorldState const want = viewedBy(sentWorld(history.at(tick), got.owner), got.owner);
    EXPECT_TRUE(serializeWorldState(got.world, SnapshotSections::k_full) ==
                serializeWorldState(want, SnapshotSections::k_full))
        << "the decoded world is not the host's";
    auto const some_bot = [&](auto&& holds) {
        return std::ranges::any_of(got.world.agents, [&](PlayerState const& a) {
            return a.spawn.agent_id >= k_first_bot && a.spawn.agent_id < k_first_bot + k_bots &&
                   holds(a.live);
        });
    };
    if (some_bot([](AgentLive const& a) { return a.body.skiing; })) ++j.seen.with_bot_skiing;
    if (some_bot([](AgentLive const& a) { return a.grapple.phase == GrapplePhase::k_attached; }))
        ++j.seen.with_bot_roped;
    if (some_bot([](AgentLive const& a) {
            return a.slots.cooldown_remaining[a.slots.current] > 0 * ns;
        }))
        ++j.seen.with_bot_cooling;
}

void takePart(Joiner& j, Bytes const& datagram, HostHistory const& history) {
    SnapshotPartHeader const header = decodeSnapshotPartHeader(datagram);
    std::map<std::uint8_t, Bytes>& held = j.parts[header.tick_ns];
    held[header.index] = datagram;
    j.intake.add(datagram);
    if (held.size() < header.count || j.decoded.contains(header.tick_ns)) return;

    std::vector<Bytes> all;
    for (auto const& [index, part] : held) all.push_back(part);
    std::optional<ReceivedSnapshot> got = j.intake.baselines().decodeParts(all);
    if (got) {
        j.decoded.emplace(header.tick_ns, std::move(*got));
        compareWithOracle(j, header.tick_ns);
        compareWithHost(j, header.tick_ns, history);
    }
    for (std::int64_t const tick : j.intake.rememberComplete()) {
        if (j.game && tickFromNanos(tick) > j.applied) {
            j.applied = tickFromNanos(tick);
            j.game->applySnapshot(j.decoded.at(tick).world, true,
                                  j.decoded.at(tick).actions_received);
        }
        if (j.should_ack(j.decoded.at(tick), j.decoded_count++)) {
            j.link->send(encodeInputs({}, {}, 0, {.snapshot_tick_ns = tick}));
        }
    }
}

/// Moves and fires the chaingun into the sky, away from every agent.
PlayerInputState firingInput(int t) {
    PlayerInputState in = egoInput(t);
    in.controls.aim_target = Vec3Point<ExactLength>{0 * mm, 0 * mm, 90'000 * mm};
    return in;
}

/// Predicts one tick of `j` and sends its controls and actions.
void sendInput(Joiner& j, int t) {
    PredictedTick const predicted = j.game->predict(firingInput(t));
    j.link->send(encodeInputs({predicted.controls}, predicted.actions));
}

/// One host tick of joiner `j` (the `index`th) at tick `t`: receive, compare, ack, join, play.
void stepJoiner(Joiner& j, int index, int t, GameMap const& map, HostHistory const& history) {
    WorldState const& host_state = history.rbegin()->second;
    std::vector<Bytes> inner;
    for (auto& [from, dg] : j.link->receive()) j.stream.unwrap(std::move(dg), &inner);
    for (Bytes const& dg : inner) {
        if (messageType(dg) == MessageType::k_welcome) {
            j.welcomed = true;
            if (std::uint64_t const id = decodeWelcomeAgentId(dg); id != k_unspawned_agent_id) {
                j.agent_id = id;
            }
        } else if (messageType(dg) == MessageType::k_snapshot_part) {
            takePart(j, dg, history);
        }
    }
    for (Bytes& out : j.stream.drainOutgoing(t)) j.link->send(std::move(out));
    if (t % 30 == 0) {
        if (!j.welcomed) {
            j.link->send(encodeHello());
        } else if (!j.agent_id && t >= j.spawn_from) {
            j.link->send(encodeSpawnRequest(
                SpawnRequestData{defaultLoadout(suit::SuitType::k_light), index * 4000, 0}));
        } else {
            j.link->send(encodePing(t));
        }
    }
    if (j.sends_inputs && j.agent_id) {
        if (!j.game) {
            j.game = std::make_unique<GameClient>(map, *j.agent_id, host_state, 64);
            j.game->setRemoteRoundSource(RemoteRoundSource::k_feed);
            j.applied = host_state.tick;
            for (int i = 0; i < k_lead_ticks; ++i) sendInput(j, t);
        }
        sendInput(j, t);
    }
}

bool grapples(std::uint64_t bot) { return bot % 4 == 3; }

/// Bot `bot` at tick `t`, a quarter each: moves and jets; fires into the sky while moving;
/// runs and skis; casts its grapple at the bot before it and hangs on it.
PlayerInputState activeBotInput(std::uint64_t bot, int t, WorldState const& w) {
    int const phase = t + static_cast<int>(bot);
    if (bot % 4 == 1) return firingInput(phase);
    PlayerInputState in = botInput(phase);
    if (bot % 4 == 2) {
        in.controls.move_left = false;
        in.controls.move_right = phase % 200 < 120;
        in.controls.jet_held = false;
        in.controls.ski_held = !in.controls.move_right;
    }
    if (grapples(bot)) {
        in.controls.jet_held = false;
        in.intents.throw_held = phase % 200 < 80;
        std::uint64_t const target = k_first_bot + bot - 1;
        for (PlayerState const& a : w.agents) {
            if (a.spawn.agent_id != target) continue;
            in.controls.aim_target = Vec3Point<ExactLength>{
                a.live.body.position.x, a.live.body.position.y, a.live.body.position.z + 900 * mm};
        }
    }
    return in;
}

WorldState crowdWorld() {
    WorldState w;
    w.agents = {makeAgent(-20'000.0, 0.0, k_ego_agent_id)};
    for (std::uint64_t i = 0; i < k_bots; ++i) {
        w.agents.push_back(makeAgent(20'000.0 + static_cast<double>(i % 8) * 2000.0,
                                     5000.0 + static_cast<double>(i / 8) * 2000.0,
                                     k_first_bot + i));
        if (!grapples(i)) continue;
        PlayerState& bot = w.agents.back();
        bot.spawn.arm_weapon = weapon::WeaponType::k_grapple;
        bot.live.arm.item = ArmItem::k_grapple;
        bot.live.arm.items_ready = armCapacity(bot.spawn.suit_type, ArmItem::k_grapple);
    }
    DeployableState box;
    box.spawn.id = 1;
    box.spawn.half_extents = Vec3<ExactLength>{500 * mm, 500 * mm, 500 * mm};
    box.live.center = Vec3Point<ExactLength>{-60'000 * mm, 0 * mm, 500 * mm};
    w.deployables = {box};
    w.next_deployable_id = 2;
    return w;
}

TEST(SnapshotEncodeOracleSmokeTest, EveryJoinersPartsAreEncodedForItAloneAndDecodeToTheHostsWorld) {
    GameMap const map = makeFlatMap();
    LinkConditions conditions;
    conditions.latency_ticks = 3;
    conditions.jitter_ticks = 2;
    conditions.drop_probability = 0.01;
    LoopbackLink link(conditions);
    auto const host = std::make_unique<GameHost>(
        map, crowdWorld(), &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, k_period);

    auto const always = [](ReceivedSnapshot const&, int) { return true; };
    auto const never = [](ReceivedSnapshot const&, int) { return false; };
    auto const now_and_then = [](ReceivedSnapshot const&, int n) { return n % 12 == 0; };
    std::array<Joiner, 4> joiners{
        Joiner{.link = &link.client(), .should_ack = always, .sends_inputs = true},
        Joiner{.link = &link.addClient(), .should_ack = never},
        Joiner{.link = &link.addClient(), .spawn_from = k_ticks / 2, .should_ack = always},
        Joiner{.link = &link.addClient(), .should_ack = now_and_then, .sends_inputs = true},
    };
    auto const& [acks_all, acks_none, spawns_late, acks_rarely] = joiners;

    HostHistory history;
    for (int t = 0; t < k_ticks; ++t) {
        host->setLocalInput(egoInput(t));
        for (std::uint64_t i = 0; i < k_bots; ++i) {
            host->setBotInput(k_first_bot + i, activeBotInput(i, t, host->state()));
        }
        link.advance();
        host->poll();
        host->tick();
        history[toNanos(host->state().tick)] = host->state();
        for (std::size_t i = 0; i < joiners.size(); ++i) {
            SCOPED_TRACE(::testing::Message() << "joiner " << i << " host tick " << t);
            stepJoiner(joiners[i], static_cast<int>(i), t, map, history);
            ASSERT_FALSE(HasFatalFailure());
        }
    }

    EXPECT_EQ(host->joinerCount(), joiners.size()) << "setup: a joiner was released";
    for (std::size_t i = 0; i < joiners.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_TRUE(joiners[i].agent_id.has_value()) << "setup: never spawned";
        // Most of the cadence ticks since the join arrive whole despite the loss.
        EXPECT_GE(joiners[i].seen.compared, k_ticks / k_period / 2);
        EXPECT_GE(joiners[i].seen.without_base, 1);
        EXPECT_GE(joiners[i].seen.several_parts, 1);
        EXPECT_GE(joiners[i].seen.with_bot_skiing, 1) << "setup: no bot skied";
        EXPECT_GE(joiners[i].seen.with_bot_roped, 1) << "setup: no bot hung on its grapple";
        EXPECT_GE(joiners[i].seen.with_bot_cooling, 1) << "setup: no bot fired";
        if (joiners[i].sends_inputs) {
            EXPECT_GE(joiners[i].seen.with_own_rounds, 1) << "setup: it never fired";
        }
    }
    EXPECT_GE(acks_all.seen.with_uplink_slack, 1) << "setup: every header had the same size";
    EXPECT_EQ(acks_none.seen.with_base, 0);
    EXPECT_GE(spawns_late.seen.viewer_changed, 1);
    EXPECT_GE(acks_rarely.seen.with_base, 1);
    EXPECT_GT(acks_rarely.seen.oldest_base_ticks, acks_all.seen.oldest_base_ticks);
}

}  // namespace
}  // namespace unbound
