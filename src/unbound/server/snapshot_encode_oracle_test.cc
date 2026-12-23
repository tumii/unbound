/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The k_snapshot_part datagrams a GameHost sends five joiners of different ack habits over a lossy
// link, compared byte for byte with the parts record_delta_oracle encodes for each joiner alone.
// Both sides of every delta come from what that joiner decoded, so this says nothing about the
// decoded world being the host's (snapshot_delta_test does).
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
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;

constexpr int k_period = 5;
constexpr int k_ticks = 800;
constexpr std::uint64_t k_first_bot = 100;
constexpr std::uint64_t k_bots = 40;

bool isFull(ReceivedSnapshot const& s) {
    return (s.sections & SnapshotSections::k_full) == SnapshotSections::k_full;
}

/// The records the host built `s` from (SnapshotBaselines::remember).
SnapshotRecords recordsOf(ReceivedSnapshot const& s) {
    return snapshotRecords(s.world, s.sections, nullptr, s.owner);
}

/// What the compared snapshots of one joiner covered.
struct Coverage {
    int compared = 0;
    int without_base = 0;
    int with_base = 0;
    int rounds_base = 0;
    int full_on_lean_without_rounds_base = 0;
    int several_parts = 0;
    int viewer_changed = 0;
    int with_projectiles = 0;
    int with_uplink_slack = 0;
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
    /// Whether it sends controls, so its parts carry an uplink slack.
    bool sends_inputs = false;

    ReliableStream stream{};
    SnapshotIntake intake{};
    std::optional<std::uint64_t> agent_id{};
    bool welcomed = false;
    int decoded_count = 0;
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
        if (isFull(got) && !isFull(from) && !header.rounds_base_tick_ns) {
            ++j.seen.full_on_lean_without_rounds_base;
        }
    } else {
        ++j.seen.without_base;
    }
    if (header.rounds_base_tick_ns) {
        base = withRoundSections(std::move(base),
                                 recordsOf(j.decoded.at(*header.rounds_base_tick_ns)));
        ++j.seen.rounds_base;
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
    if (!got.world.projectiles.empty()) ++j.seen.with_projectiles;
    if (header.uplink_slack_ticks) ++j.seen.with_uplink_slack;
}

void takePart(Joiner& j, Bytes const& datagram) {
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
    }
    for (std::int64_t const tick : j.intake.rememberComplete()) {
        if (j.should_ack(j.decoded.at(tick), j.decoded_count++)) {
            j.link->send(encodeSnapshotAck(tick));
        }
    }
}

/// One host tick of joiner `j` (the `index`th) at tick `t`: receive, compare, ack, join, move.
void stepJoiner(Joiner& j, int index, int t, std::int64_t host_tick_ns) {
    std::vector<Bytes> inner;
    for (auto& [from, dg] : j.link->receive()) j.stream.unwrap(std::move(dg), &inner);
    for (Bytes const& dg : inner) {
        if (messageType(dg) == MessageType::k_welcome) {
            j.welcomed = true;
            if (std::uint64_t const id = decodeWelcomeAgentId(dg); id != k_unspawned_agent_id) {
                j.agent_id = id;
            }
        } else if (messageType(dg) == MessageType::k_snapshot_part) {
            takePart(j, dg);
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
        PlayerControls controls = botInput(t).controls;
        controls.tick = tickFromNanos(host_tick_ns + 10 * k_test_tick_ns);
        j.link->send(encodeInputs({controls}));
    }
}

WorldState crowdWorld() {
    WorldState w;
    w.agents = {makeAgent(-20'000.0, 0.0, k_ego_agent_id)};
    for (std::uint64_t i = 0; i < k_bots; ++i) {
        w.agents.push_back(makeAgent(20'000.0 + static_cast<double>(i % 8) * 2000.0,
                                     5000.0 + static_cast<double>(i / 8) * 2000.0,
                                     k_first_bot + i));
    }
    DeployableState box;
    box.spawn.id = 1;
    box.spawn.half_extents = Vec3<ExactLength>{500 * mm, 500 * mm, 500 * mm};
    box.live.center = Vec3Point<ExactLength>{-60'000 * mm, 0 * mm, 500 * mm};
    w.deployables = {box};
    w.next_deployable_id = 2;
    return w;
}

TEST(SnapshotEncodeOracleSmokeTest, EveryJoinersPartsAreTheOnesEncodedForItAlone) {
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
    auto const lean_only = [](ReceivedSnapshot const& s, int) { return !isFull(s); };
    auto const now_and_then = [](ReceivedSnapshot const&, int n) { return n % 12 == 0; };
    std::array<Joiner, 5> joiners{
        Joiner{.link = &link.client(), .should_ack = always, .sends_inputs = true},
        Joiner{.link = &link.addClient(), .should_ack = never},
        Joiner{.link = &link.addClient(), .should_ack = lean_only},
        Joiner{.link = &link.addClient(), .spawn_from = k_ticks / 2, .should_ack = always},
        Joiner{.link = &link.addClient(), .should_ack = now_and_then, .sends_inputs = true},
    };
    auto const& [acks_all, acks_none, acks_lean, spawns_late, acks_rarely] = joiners;

    for (int t = 0; t < k_ticks; ++t) {
        host->setLocalInput(egoInput(t));
        for (std::uint64_t i = 0; i < k_bots; ++i) {
            host->setBotInput(k_first_bot + i, botInput(t + static_cast<int>(i)));
        }
        link.advance();
        host->poll();
        host->tick();
        for (std::size_t i = 0; i < joiners.size(); ++i) {
            SCOPED_TRACE(::testing::Message() << "joiner " << i << " host tick " << t);
            stepJoiner(joiners[i], static_cast<int>(i), t, toNanos(host->state().tick));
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
        EXPECT_GE(joiners[i].seen.with_projectiles, 1) << "setup: the host's agent never fired";
    }
    EXPECT_GE(acks_all.seen.rounds_base, 1);
    EXPECT_GE(acks_all.seen.with_uplink_slack, 1) << "setup: every header had the same size";
    EXPECT_EQ(acks_none.seen.with_base, 0);
    EXPECT_GE(acks_lean.seen.full_on_lean_without_rounds_base, 1);
    EXPECT_GE(spawns_late.seen.viewer_changed, 1);
    EXPECT_GE(acks_rarely.seen.with_base, 1);
    EXPECT_GT(acks_rarely.seen.oldest_base_ticks, acks_all.seen.oldest_base_ticks);
}

}  // namespace
}  // namespace unbound
