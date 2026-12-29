/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// End to end: a GameHost and one hand-driven joined client stream over a LoopbackLink with 60 ms
// one way, with and without loss.

#include <cstddef>
#include <cstdint>
#include <exception>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_bundle.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/session/joiner_link.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/match_stats.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

constexpr std::int64_t k_ticks_per_second = 1'000'000'000 / k_physics_tick_ns;
constexpr int k_one_way_ticks = static_cast<int>((60 * k_ticks_per_second + 999) / 1000);
constexpr int k_bots = 7;
constexpr std::int64_t k_chat_every_ticks = 10;
constexpr int k_chat_burst = 3;

ModeRules shortFfa() {
    ModeRules rules = rulesFor(ModeKind::k_ffa);
    rules.warmup_s = 1;
    rules.time_limit_s = 3;
    rules.intermission_s = 1;
    rules.map_time_limit_s = 0;
    return rules;
}

WorldState egoOnly() {
    WorldState w;
    w.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    return w;
}

// What the client saw on the wire and what its stream delivered.
struct SceneRun {
    std::vector<std::string> chat_sent;
    std::vector<std::string> chat_received;
    std::vector<MatchSummary> summaries_sent;
    std::vector<MatchSummary> summaries_received;
    std::map<std::uint64_t, int> copies_per_seq;
    std::map<std::uint64_t, std::int64_t> first_seen;
    std::optional<std::int64_t> estimate_tick;
    std::size_t host_bundles = 0;
    bool joined = false;
};

SceneRun runScene(double drop_probability) {
    LoopbackLink link(
        LinkConditions{.latency_ticks = k_one_way_ticks, .drop_probability = drop_probability});
    GameHost host(
        makeFlatMap(), egoOnly(), &link.server(),
        [](Loadout const& loadout, double x, double y) { return makeAgent(x, y, 0, loadout.suit); },
        256, 5);
    host.setModeRules(shortFfa());
    for (int i = 0; i < k_bots; ++i) {
        (void)host.addBot(makeAgent(1000.0 * (i + 1), 5000.0, 0));
    }

    Channel& client = link.client();
    ReliableStream stream(joinedClientReliableConfig());
    SceneRun run;
    std::uint64_t agent_id = k_unspawned_agent_id;
    bool welcomed = false;
    std::int64_t now = 0;
    std::map<std::int64_t, std::set<std::uint32_t>> parts;
    std::set<std::int64_t> acked_ticks;
    std::vector<std::int64_t> owed_snapshot_acks;
    stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 0}));

    std::int64_t const queue_ticks = 10 * k_ticks_per_second;
    std::int64_t const total_ticks = queue_ticks + 3 * k_ticks_per_second;
    for (; now < total_ticks; ++now) {
        if (!welcomed) {
            client.send(encodeHello());
            client.send(encodePlayerInfo(AgentIdentity{0, "joiner", {}, {}, 77}));
        } else if (agent_id == k_unspawned_agent_id) {
            client.send(encodeSpawnRequest(
                SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
        } else {
            client.send(encodeInputs({PlayerControls{}}));
        }
        link.advance();
        host.poll();
        if (agent_id != k_unspawned_agent_id && now < queue_ticks &&
            now % k_chat_every_ticks == 0) {
            for (int i = 0; i < k_chat_burst; ++i) {
                run.chat_sent.push_back("line " + std::to_string(now) + "." + std::to_string(i));
                host.postLocalChat(ChatScope::k_all, run.chat_sent.back());
            }
        }
        if (now == k_ticks_per_second) host.forceReady(k_ego_agent_id);
        host.tick();
        for (MatchSummary const& s : host.matchSummaries()) run.summaries_sent.push_back(s);

        if (!run.estimate_tick) {
            for (JoinerRtt const& rtt : host.joinerRtts()) {
                if (rtt.peer == link.peerOf(0)) run.estimate_tick = now;
            }
        }

        std::vector<std::vector<std::byte>> got;
        for (auto& [from, dg] : client.receive()) {
            if (!dg.empty() && messageType(dg) == MessageType::k_snapshot_part) {
                SnapshotPartHeader const h = decodeSnapshotPartHeader(dg);
                parts[h.tick_ns].insert(h.index);
                if (parts[h.tick_ns].size() == h.count && acked_ticks.insert(h.tick_ns).second) {
                    owed_snapshot_acks.push_back(h.tick_ns);
                }
            }
            if (!dg.empty() && messageType(dg) == MessageType::k_reliable) {
                ++run.host_bundles;
                for (ReliableEntry const& e : decodeReliableBundle(dg).entries) {
                    ++run.copies_per_seq[e.seq];
                    run.first_seen.emplace(e.seq, now);
                }
            }
            stream.unwrap(std::move(dg), &got);
        }
        for (std::vector<std::byte> const& m : got) {
            switch (messageType(m)) {
                case MessageType::k_welcome:
                    welcomed = true;
                    if (decodeWelcomeAgentId(m) != k_unspawned_agent_id) {
                        agent_id = decodeWelcomeAgentId(m);
                    }
                    break;
                case MessageType::k_chat_line: {
                    std::string const text = decodeChatLine(m).text;
                    if (text.starts_with("line ")) run.chat_received.push_back(text);
                    break;
                }
                case MessageType::k_match_summary:
                    run.summaries_received.push_back(decodeMatchSummary(m));
                    break;
                default:
                    break;
            }
        }
        for (std::int64_t const t : owed_snapshot_acks)
            client.send(encodeInputs({}, {}, host.mapGeneration(), {.snapshot_tick_ns = t}));
        owed_snapshot_acks.clear();
        for (std::vector<std::byte>& out : stream.drainOutgoing(now)) client.send(std::move(out));
    }
    run.joined = agent_id != k_unspawned_agent_id;
    return run;
}

TEST(ReliableTransportSmokeTest, FivePercentLossDeliversEveryPayloadOnceInOrder) {
    SceneRun const run = runScene(0.05);
    ASSERT_TRUE(run.joined) << "setup: the client never got an agent";
    ASSERT_FALSE(run.summaries_sent.empty()) << "setup: no match ended within the run";
    bool large = false;
    for (MatchSummary const& s : run.summaries_sent) {
        large |= ReliableStream{}.chunkCount(encodeMatchSummary(s).size()) > 3;
    }
    ASSERT_TRUE(large) << "setup: no summary larger than three chunks";
    EXPECT_EQ(run.chat_received, run.chat_sent);
    EXPECT_EQ(run.summaries_received, run.summaries_sent);
}

// Seqs first sent before the host's first round-trip sample may go out twice, because the joiner
// stream's initial timeout is below this link's round trip; exactly once holds only for a peer
// whose ack arrives before the timeout (drainOutgoing \detail).
TEST(ReliableTransportSmokeTest, WithoutLossTheHostSendsFewerBundlesThanSeqs) {
    SceneRun const run = runScene(0.0);
    ASSERT_TRUE(run.joined) << "setup: the client never got an agent";
    ASSERT_FALSE(run.copies_per_seq.empty());
    EXPECT_LT(run.host_bundles, run.copies_per_seq.size());
    ASSERT_TRUE(run.estimate_tick.has_value()) << "setup: the host never sampled the round trip";
    std::size_t scoped = 0;
    for (auto const& [seq, first] : run.first_seen) {
        if (first <= *run.estimate_tick + k_one_way_ticks) continue;
        ++scoped;
        EXPECT_EQ(run.copies_per_seq.at(seq), 1) << "seq " << seq;
    }
    ASSERT_GE(scoped, 30U);
    EXPECT_EQ(run.chat_received, run.chat_sent);
}

// The host resends what was lost and little else. Scoped as above to the seqs sent once the host
// knows the round trip.
TEST(ReliableTransportSmokeTest, UnderLossTheClientGetsFewSecondCopies) {
    SceneRun const run = runScene(0.03);
    ASSERT_TRUE(run.joined) << "setup: the client never got an agent";
    ASSERT_FALSE(run.summaries_sent.empty()) << "setup: no match ended within the run";
    EXPECT_EQ(run.chat_received, run.chat_sent);
    EXPECT_EQ(run.summaries_received, run.summaries_sent);
    ASSERT_TRUE(run.estimate_tick.has_value()) << "setup: the host never sampled the round trip";
    int seqs = 0;
    int copies = 0;
    for (auto const& [seq, first] : run.first_seen) {
        if (first <= *run.estimate_tick + k_one_way_ticks) continue;
        ++seqs;
        copies += run.copies_per_seq.at(seq);
    }
    ASSERT_GE(seqs, 30);
    EXPECT_LT(static_cast<double>(copies) / seqs, 1.10) << copies << " copies of " << seqs;
}

}  // namespace
}  // namespace unbound
