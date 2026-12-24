/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/joiner_link.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_bundle.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/net/unordered_delivery.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

constexpr std::uint64_t k_id = 7;
constexpr std::uint64_t k_other_id = 9;
constexpr std::uint32_t k_gen = 3;
constexpr std::int64_t k_tick = 5'000'000'000;

/// A link that has adopted {k_id, k_gen, k_tick}.
JoinerLink adoptedLink() {
    JoinerLink link;
    EXPECT_TRUE(adoptWelcome(link, {k_id, k_gen, k_tick}).has_value());
    return link;
}

void expectLinkEq(JoinerLink const& a, JoinerLink const& b) {
    EXPECT_EQ(a.map_generation, b.map_generation);
    EXPECT_EQ(a.last_welcome_ns, b.last_welcome_ns);
    EXPECT_EQ(a.local_id, b.local_id);
    EXPECT_EQ(a.connection_lost, b.connection_lost);
    EXPECT_EQ(a.awaiting_map_welcome, b.awaiting_map_welcome);
    EXPECT_EQ(a.map_wait_hello_sent, b.map_wait_hello_sent);
    EXPECT_EQ(a.hello_nonce, b.hello_nonce);
    EXPECT_EQ(a.stream_epoch, b.stream_epoch);
}

TEST(JoinerLinkTest, FreshLinkAdoptsAFirstWelcomeAsFirstRealId) {
    JoinerLink link;
    auto const r = adoptWelcome(link, {k_id, 0, 0});
    ASSERT_TRUE(r.has_value());
    EXPECT_FALSE(r->was_reconnect);
    EXPECT_FALSE(r->was_map_change);
    EXPECT_TRUE(r->first_real_id);
    expectLinkEq(link, JoinerLink{0, 0, k_id, false, false, false});
}

TEST(JoinerLinkTest, FreshLinkGenerationZeroIsStaleAtMostMinusOneAndAdoptedAtZero) {
    JoinerLink at_minus_one;
    EXPECT_FALSE(adoptWelcome(at_minus_one, {k_id, 0, -1}).has_value());
    expectLinkEq(at_minus_one, JoinerLink{});
    JoinerLink below;
    EXPECT_FALSE(adoptWelcome(below, {k_id, 0, -2}).has_value());
    expectLinkEq(below, JoinerLink{});
    JoinerLink at_zero;
    EXPECT_TRUE(adoptWelcome(at_zero, {k_id, 0, 0}).has_value());
}

TEST(JoinerLinkTest, DuplicateWelcomeIsStaleAndLeavesLinkUnchanged) {
    JoinerLink link = adoptedLink();
    JoinerLink const before = link;
    EXPECT_FALSE(adoptWelcome(link, {k_id, k_gen, k_tick}).has_value());
    expectLinkEq(link, before);
}

TEST(JoinerLinkTest, ReorderedOlderWelcomeIsStale) {
    JoinerLink link = adoptedLink();
    JoinerLink const before = link;
    EXPECT_FALSE(adoptWelcome(link, {k_id, k_gen, k_tick - 1}).has_value());
    expectLinkEq(link, before);
}

TEST(JoinerLinkTest, NewerWelcomeOfSameGenerationKeepsWorld) {
    JoinerLink link = adoptedLink();
    auto const r = adoptWelcome(link, {k_id, k_gen, k_tick + 1});
    ASSERT_TRUE(r.has_value());
    EXPECT_TRUE(r->keepsWorld());
    EXPECT_FALSE(r->first_real_id);
    EXPECT_EQ(link.last_welcome_ns, k_tick + 1);
}

TEST(JoinerLinkTest, NewGenerationAcceptsAnOlderTickAsMapChange) {
    JoinerLink link = adoptedLink();
    auto const r = adoptWelcome(link, {k_id, k_gen + 1, k_tick - 1000});
    ASSERT_TRUE(r.has_value());
    EXPECT_TRUE(r->was_map_change);
    EXPECT_FALSE(r->was_reconnect);
    EXPECT_FALSE(r->keepsWorld());
    EXPECT_EQ(link.map_generation, k_gen + 1);
    EXPECT_EQ(link.last_welcome_ns, k_tick - 1000);
}

TEST(JoinerLinkTest, DeclaredOutageAcceptsAnOlderTickAsReconnect) {
    JoinerLink link = adoptedLink();
    link.connection_lost = true;
    auto const r = adoptWelcome(link, {k_id, k_gen, 0});
    ASSERT_TRUE(r.has_value());
    EXPECT_TRUE(r->was_reconnect);
    EXPECT_FALSE(r->was_map_change);
    EXPECT_FALSE(r->keepsWorld());
    EXPECT_FALSE(link.connection_lost);
    EXPECT_EQ(link.last_welcome_ns, 0);
}

TEST(JoinerLinkTest, PendingMapWelcomeAcceptsAnOlderTickAsMapChangeAndFirstRealId) {
    JoinerLink link = adoptedLink();
    link.awaiting_map_welcome = true;
    link.local_id = k_unspawned_agent_id;
    auto const r = adoptWelcome(link, {k_id, k_gen, 0});
    ASSERT_TRUE(r.has_value());
    EXPECT_TRUE(r->was_map_change);
    EXPECT_FALSE(r->was_reconnect);
    EXPECT_TRUE(r->first_real_id);
    EXPECT_FALSE(link.awaiting_map_welcome);
    EXPECT_EQ(link.local_id, k_id);
}

TEST(JoinerLinkTest, OutageAndPendingMapWelcomeSetBothFlags) {
    JoinerLink link = adoptedLink();
    link.connection_lost = true;
    link.awaiting_map_welcome = true;
    auto const r = adoptWelcome(link, {k_id, k_gen, 0});
    ASSERT_TRUE(r.has_value());
    EXPECT_TRUE(r->was_reconnect);
    EXPECT_TRUE(r->was_map_change);
    EXPECT_FALSE(link.connection_lost);
    EXPECT_FALSE(link.awaiting_map_welcome);
}

TEST(JoinerLinkTest, MapWaitHelloSentIsClearedByAdoptionAndKeptByStaleWelcome) {
    JoinerLink link = adoptedLink();
    link.map_wait_hello_sent = true;
    EXPECT_FALSE(adoptWelcome(link, {k_id, k_gen, k_tick}).has_value());
    EXPECT_TRUE(link.map_wait_hello_sent);
    EXPECT_TRUE(adoptWelcome(link, {k_id, k_gen, k_tick + 1}).has_value());
    EXPECT_FALSE(link.map_wait_hello_sent);
}

struct FirstRealIdRow {
    std::uint64_t held;
    std::uint64_t welcomed;
    bool expected;
};

TEST(JoinerLinkTest, FirstRealIdOnlyFromUnspawnedToReal) {
    FirstRealIdRow const rows[] = {
        {k_unspawned_agent_id, k_id, true},
        {k_id, k_id, false},
        {k_id, k_other_id, false},
        {k_id, k_unspawned_agent_id, false},
        {k_unspawned_agent_id, k_unspawned_agent_id, false},
    };
    for (auto const& row : rows) {
        JoinerLink link = adoptedLink();
        link.local_id = row.held;
        auto const r = adoptWelcome(link, {row.welcomed, k_gen, k_tick + 1});
        ASSERT_TRUE(r.has_value());
        EXPECT_EQ(r->first_real_id, row.expected) << row.held << " -> " << row.welcomed;
        EXPECT_EQ(link.local_id, row.welcomed);
    }
}

TEST(JoinerLinkTest, UnspawnedIdWelcomeFollowsTheStalenessRule) {
    JoinerLink link;
    ASSERT_TRUE(adoptWelcome(link, {k_unspawned_agent_id, k_gen, k_tick}).has_value());
    JoinerLink const before = link;
    EXPECT_FALSE(adoptWelcome(link, {k_unspawned_agent_id, k_gen, k_tick}).has_value());
    expectLinkEq(link, before);
    EXPECT_TRUE(adoptWelcome(link, {k_unspawned_agent_id, k_gen, k_tick + 1}).has_value());
}

TEST(JoinerLinkTest, KeepsWorldOnlyWithoutReconnectOrMapChange) {
    for (bool reconnect : {false, true}) {
        for (bool map_change : {false, true}) {
            WelcomeAdoption a;
            a.was_reconnect = reconnect;
            a.was_map_change = map_change;
            EXPECT_EQ(a.keepsWorld(), !reconnect && !map_change);
        }
    }
}

TEST(JoinerLinkTest, AcceptsGameEventsOnlyOfTheHeldGeneration) {
    JoinerLink link = adoptedLink();
    EXPECT_TRUE(acceptsGameEvents(link, k_gen));
    EXPECT_FALSE(acceptsGameEvents(link, k_gen + 1));
    EXPECT_FALSE(acceptsGameEvents(link, k_gen - 1));
    ASSERT_TRUE(adoptWelcome(link, {k_id, k_gen + 1, 0}).has_value());
    EXPECT_TRUE(acceptsGameEvents(link, k_gen + 1));
    EXPECT_FALSE(acceptsGameEvents(link, k_gen));
}

// --- The joined client's reliable stream ---

std::vector<std::byte> payloadOf(std::uint64_t ordinal) {
    return encodeHitConfirm(HitConfirmData{ordinal, false});
}

// The seqs of the entries in the bundles of `wire`, in wire order.
std::vector<std::uint64_t> entrySeqs(std::vector<std::vector<std::byte>> const& wire) {
    std::vector<std::uint64_t> seqs;
    for (std::vector<std::byte> const& dg : wire) {
        for (ReliableEntry const& entry : decodeReliableBundle(dg).entries)
            seqs.push_back(entry.seq);
    }
    return seqs;
}

// A bundle of epoch 0 carrying only the cumulative ack `ack`.
std::vector<std::byte> ackBundle(std::uint64_t ack) {
    return encodeReliableBundle(ReliableBundle{.epoch = 0, .ack = ack});
}

std::vector<std::int64_t> offsets() {
    return {k_joined_client_early_resend_offsets.begin(),
            k_joined_client_early_resend_offsets.end()};
}

TEST(JoinedClientReliableConfigTest, CarriesTheJoinedClientConstantsAndDefaultsElsewhere) {
    ReliableStreamConfig const c = joinedClientReliableConfig();
    ReliableStreamConfig const d{};
    EXPECT_EQ(c.early_resend_offsets, offsets());
    EXPECT_TRUE(c.ride_along_expired);
    EXPECT_EQ(c.initial_rto_ticks, k_joined_client_initial_rto_ticks);
    EXPECT_EQ(c.min_rto_ticks, k_joined_client_min_rto_ticks);
    EXPECT_EQ(c.max_rto_ticks, k_joined_client_max_rto_ticks);
    EXPECT_EQ(c.max_resends_per_drain, k_joined_client_max_resends_per_drain);
    EXPECT_EQ(c.max_outbox, d.max_outbox);
    EXPECT_EQ(c.receive_window, d.receive_window);
    EXPECT_EQ(c.max_reorder_bytes, d.max_reorder_bytes);
}

TEST(JoinedClientReliableConfigTest, UnorderedAnswersAsDeliversOnArrivalForEveryMessageType) {
    ReliableStreamConfig const c = joinedClientReliableConfig();
    ASSERT_NE(c.unordered, nullptr);
    for (int value = 0; value < 256; ++value) {
        std::vector<std::byte> const payload{static_cast<std::byte>(value), std::byte{1}};
        EXPECT_EQ(c.unordered(payload), deliversOnArrival(payload)) << "type " << value;
    }
}

TEST(JoinedClientReliableConfigTest, EventsConfirmsAndDamagePassAGapAndAChatLineWaits) {
    using Payloads = std::vector<std::vector<std::byte>>;
    ChatLine first;
    first.text = "first";
    ChatLine second;
    second.text = "second";
    Payloads const sent{encodeChatLine(first), encodeGameEvents({NetGameEvent{}}),
                        encodeChatLine(second), payloadOf(7), encodeDamageTaken(DamageTakenData{})};
    Payloads wire;
    for (std::size_t i = 0; i < sent.size(); ++i) {
        wire.push_back(encodeReliableBundle(
            ReliableBundle{.epoch = 0, .ack = 0, .entries = {{i + 1, false, sent[i]}}}));
    }
    ReliableStream receiver(joinedClientReliableConfig());
    EXPECT_EQ(receiver.onBundle(wire[1]), Payloads{sent[1]});
    EXPECT_TRUE(receiver.onBundle(wire[2]).empty());
    EXPECT_EQ(receiver.onBundle(wire[3]), Payloads{sent[3]});
    EXPECT_EQ(receiver.onBundle(wire[4]), Payloads{sent[4]});
    EXPECT_EQ(receiver.onBundle(wire[0]), (Payloads{sent[0], sent[2]}));
}

// The ages (ticks since tick 0) at which one never-acked payload goes out, drains every tick.
std::vector<std::int64_t> singlePayloadAges(std::int64_t until,
                                            std::optional<std::int64_t> ack_at = {}) {
    ReliableStream sender(joinedClientReliableConfig());
    sender.send(payloadOf(1));
    std::vector<std::int64_t> ages;
    for (std::int64_t t = 0; t <= until; ++t) {
        if (ack_at == t) (void)sender.onBundle(ackBundle(1));
        if (!entrySeqs(sender.drainOutgoing(t)).empty()) ages.push_back(t);
    }
    return ages;
}

TEST(JoinedClientScheduleTest, APayloadGoesOutAtZeroAndEachOffsetThenOnItsTimeouts) {
    std::vector<std::int64_t> const ages = singlePayloadAges(120);
    std::vector<std::int64_t> expected{0};
    for (std::int64_t o : offsets()) expected.push_back(o);
    ASSERT_GE(ages.size(), expected.size());
    EXPECT_EQ(std::vector<std::int64_t>(ages.begin(), ages.begin() + expected.size()), expected);
    std::int64_t last = expected.back();
    for (std::size_t i = expected.size(); i < ages.size(); ++i) {
        EXPECT_GE(ages[i] - last, k_joined_client_min_rto_ticks) << "a timeout copy";
        last = ages[i];
    }
}

TEST(JoinedClientScheduleTest, EveryBurstTheLateWindowCoversHasACopyInsideIt) {
    std::vector<std::int64_t> const ages = singlePayloadAges(120);
    for (std::int64_t m = 1; m <= 4; ++m) {
        std::int64_t const limit = k_action_late_window_ticks - 1 + m;
        for (std::int64_t b = 1; b <= limit; ++b) {
            auto const it = std::lower_bound(ages.begin(), ages.end(), b);
            ASSERT_NE(it, ages.end());
            EXPECT_LE(*it, limit) << "m " << m << " burst " << b;
        }
    }
}

TEST(JoinedClientScheduleTest, AnAckStopsEveryLaterCopy) {
    std::vector<std::int64_t> const ages = singlePayloadAges(120, 6);
    EXPECT_TRUE(std::all_of(ages.begin(), ages.end(), [](std::int64_t a) { return a < 6; }));
}

ReliableStreamConfig everyTickConfig() {
    return ReliableStreamConfig{.initial_rto_ticks = 1,
                                .min_rto_ticks = 1,
                                .max_rto_ticks = 1,
                                .max_resends_per_drain = 64};
}

struct DelayLine {
    std::int64_t delay = 0;
    std::deque<std::pair<std::int64_t, std::vector<std::byte>>> queue;
    void push(std::int64_t now, std::vector<std::vector<std::byte>> datagrams) {
        for (auto& dg : datagrams) queue.emplace_back(now + delay, std::move(dg));
    }
    std::vector<std::vector<std::byte>> pop(std::int64_t now) {
        std::vector<std::vector<std::byte>> out;
        while (!queue.empty() && queue.front().first <= now) {
            out.push_back(std::move(queue.front().second));
            queue.pop_front();
        }
        return out;
    }
};

// One payload per tick from 0 to 200 (ordinal t + 1 first sent at t) over a 5-tick delay each
// way; the sender's datagrams of ticks 100..129 are lost, and with `drop_acks` also every ack
// reaching the sender at 100..129. Returns each ordinal's delivery tick minus its first send.
std::map<std::uint64_t, std::int64_t> blackoutLatencies(ReliableStreamConfig const& config,
                                                        bool drop_acks) {
    ReliableStream sender(config);
    ReliableStream receiver;
    sender.addRttSample(10);
    DelayLine forward{5, {}};
    DelayLine back{5, {}};
    std::map<std::uint64_t, std::int64_t> latency;
    for (std::int64_t t = 0; t < 600; ++t) {
        bool const blackout = t >= 100 && t <= 129;
        for (auto& dg : back.pop(t)) {
            if (!(drop_acks && blackout)) (void)sender.onBundle(dg);
        }
        if (t <= 200) sender.send(payloadOf(static_cast<std::uint64_t>(t) + 1));
        auto out = sender.drainOutgoing(t);
        if (!blackout) forward.push(t, std::move(out));
        for (auto& dg : forward.pop(t)) {
            for (auto const& inner : receiver.onBundle(dg)) {
                std::uint64_t const ordinal = decodeHitConfirm(inner).target_agent;
                latency[ordinal] = t - static_cast<std::int64_t>(ordinal - 1);
            }
        }
        back.push(t, receiver.drainOutgoing(t));
    }
    return latency;
}

std::set<std::uint64_t> within(std::map<std::uint64_t, std::int64_t> const& latency,
                               std::int64_t bound) {
    std::set<std::uint64_t> out;
    for (auto const& [ordinal, l] : latency) {
        if (l <= bound) out.insert(ordinal);
    }
    return out;
}

void expectBlackoutMatchesEveryTickResend(bool drop_acks) {
    auto const joined = blackoutLatencies(joinedClientReliableConfig(), drop_acks);
    auto const every_tick = blackoutLatencies(everyTickConfig(), drop_acks);
    ASSERT_EQ(joined.size(), 201U);
    for (std::int64_t w = 20; w <= 23; ++w) {
        EXPECT_EQ(within(joined, w + 5), within(every_tick, w + 5)) << "W " << w;
    }
    std::set<std::uint64_t> const in_time = within(joined, 21 + 5);
    for (std::uint64_t ordinal = 110; ordinal <= 130; ++ordinal) {
        EXPECT_TRUE(in_time.contains(ordinal)) << "first sent at " << ordinal - 1;
    }
}

TEST(JoinedClientBlackoutTest, AOneWayBlackoutDeliversInTimeWhatTheEveryTickResendDid) {
    expectBlackoutMatchesEveryTickResend(false);
}

TEST(JoinedClientBlackoutTest, ATwoWayBlackoutDeliversInTimeWhatTheEveryTickResendDid) {
    expectBlackoutMatchesEveryTickResend(true);
}

TEST(JoinedClientQuietLinkTest, EveryDatagramLeavesAtAgeZeroOrAnOffset) {
    ReliableStream sender(joinedClientReliableConfig());
    ReliableStream receiver;
    DelayLine forward{9, {}};
    DelayLine back{9, {}};
    std::vector<std::int64_t> allowed{0};
    for (std::int64_t o : offsets()) allowed.push_back(o);
    for (std::int64_t t = 0; t < 400; ++t) {
        for (auto& dg : back.pop(t)) (void)sender.onBundle(dg);
        if (t < 300) sender.send(payloadOf(static_cast<std::uint64_t>(t) + 1));
        auto out = sender.drainOutgoing(t);
        for (std::uint64_t seq : entrySeqs(out)) {
            std::int64_t const age = t - static_cast<std::int64_t>(seq - 1);
            EXPECT_NE(std::find(allowed.begin(), allowed.end(), age), allowed.end())
                << "seq " << seq << " at age " << age;
        }
        forward.push(t, std::move(out));
        for (auto& dg : forward.pop(t)) (void)receiver.onBundle(dg);
        back.push(t, receiver.drainOutgoing(t));
    }
    EXPECT_EQ(sender.unackedCount(), 0U);
}

TEST(JoinedClientFloodTest, ADrainNeverExceedsOneFirstSendEveryOffsetAndTheCap) {
    ReliableStream sender(joinedClientReliableConfig());
    std::size_t const bound =
        1 + k_joined_client_early_resend_offsets.size() + k_joined_client_max_resends_per_drain;
    for (std::int64_t t = 0; t < 300; ++t) {
        sender.send(payloadOf(static_cast<std::uint64_t>(t) + 1));
        EXPECT_LE(entrySeqs(sender.drainOutgoing(t)).size(), bound) << "tick " << t;
    }
}

TEST(JoinedClientFloodTest, ANeverAckedPayloadBacksOffToTheCeiling) {
    std::vector<std::int64_t> const ages = singlePayloadAges(400);
    std::vector<std::int64_t> expected;
    std::int64_t at = k_joined_client_early_resend_offsets.back();
    for (int k = 0;; ++k) {
        at +=
            std::min(k_joined_client_initial_rto_ticks << std::min(k, k_reliable_max_backoff_shift),
                     k_joined_client_max_rto_ticks);
        if (at > 400) break;
        expected.push_back(at);
    }
    std::vector<std::int64_t> after;
    for (std::int64_t a : ages) {
        if (a > k_joined_client_early_resend_offsets.back()) after.push_back(a);
    }
    EXPECT_EQ(after, expected);
}

TEST(JoinedClientFloodTest, AnAckResetsTheBackoffForTheNextPayload) {
    ReliableStream sender(joinedClientReliableConfig());
    sender.send(payloadOf(1));
    for (std::int64_t t = 0; t <= 300; ++t) (void)sender.drainOutgoing(t);
    (void)sender.onBundle(ackBundle(1));
    sender.send(payloadOf(2));
    std::int64_t const first = 301;
    std::int64_t const last_offset = first + k_joined_client_early_resend_offsets.back();
    std::optional<std::int64_t> timeout_copy;
    for (std::int64_t t = first; t <= last_offset + k_joined_client_max_rto_ticks; ++t) {
        if (!entrySeqs(sender.drainOutgoing(t)).empty() && t > last_offset && !timeout_copy) {
            timeout_copy = t;
        }
    }
    ASSERT_FALSE(sender.rttEstimate().has_value());
    ASSERT_TRUE(timeout_copy.has_value());
    EXPECT_EQ(*timeout_copy, last_offset + k_joined_client_initial_rto_ticks);
}

TEST(PingRttTicksTest, RoundsUpToWholeTicks) {
    EXPECT_EQ(pingRttTicks(0), 0);
    EXPECT_EQ(pingRttTicks(1), 1);
    EXPECT_EQ(pingRttTicks(k_physics_tick_ns), 1);
    EXPECT_EQ(pingRttTicks(k_physics_tick_ns + 1), 2);
    std::int64_t const ms37 = 37'000'000;
    EXPECT_EQ(pingRttTicks(ms37), (ms37 + k_physics_tick_ns - 1) / k_physics_tick_ns);
}

TEST(AwaitsReliableRestartTest, TrueExactlyWhenTheConnectionIsLostOrAMapWaitHelloWentOut) {
    for (int bits = 0; bits < 8; ++bits) {
        JoinerLink link;
        link.connection_lost = (bits & 1) != 0;
        link.awaiting_map_welcome = (bits & 2) != 0;
        link.map_wait_hello_sent = (bits & 4) != 0;
        EXPECT_EQ(awaitsReliableRestart(link), link.connection_lost || link.map_wait_hello_sent)
            << "bits " << bits;
    }
}

TEST(AcceptsUnauthenticatedControlTest, TrueExactlyWhenTheConnectionIsLostOrAMapWaitHelloWentOut) {
    for (int bits = 0; bits < 8; ++bits) {
        JoinerLink link;
        link.connection_lost = (bits & 1) != 0;
        link.awaiting_map_welcome = (bits & 2) != 0;
        link.map_wait_hello_sent = (bits & 4) != 0;
        bool const expected = link.connection_lost || link.map_wait_hello_sent;
        EXPECT_EQ(acceptsUnauthenticatedControl(link), expected) << "bits " << bits;
        EXPECT_EQ(acceptsUnauthenticatedControl(link), awaitsReliableRestart(link))
            << "bits " << bits;
    }
}

TEST(AcceptsUnauthenticatedControlTest, AFreshLinkDoesNot) {
    EXPECT_FALSE(acceptsUnauthenticatedControl(JoinerLink{}));
}

TEST(AcceptsUnauthenticatedControlTest, AwaitingAMapWelcomeAloneDoesNot) {
    JoinerLink link;
    link.awaiting_map_welcome = true;
    EXPECT_FALSE(acceptsUnauthenticatedControl(link));
}

// --- Hello episodes and stream epochs ---

constexpr std::uint32_t k_u32_max = std::numeric_limits<std::uint32_t>::max();

JoinerLink linkWith(std::uint32_t hello_nonce, std::uint32_t stream_epoch) {
    JoinerLink link;
    link.hello_nonce = hello_nonce;
    link.stream_epoch = stream_epoch;
    return link;
}

struct EpisodeRow {
    std::uint32_t hello_nonce;
    std::uint32_t stream_epoch;
    std::uint32_t expected;
};

TEST(BeginHelloEpisodeTest, StepsByOneSkippingTheHeldEpochAndWrapping) {
    EpisodeRow const rows[] = {
        {0, 0, 1},          // fresh link
        {4, 4, 5},          // plain step
        {4, 2, 5},          // plain step while awaiting
        {4, 5, 6},          // the step lands on the held epoch: once more
        {k_u32_max, 7, 0},  // wraps to 0
        {k_u32_max, 0, 1},  // wraps onto the held epoch 0: once more
        {k_u32_max - 1, k_u32_max, 0},
    };
    for (EpisodeRow const& row : rows) {
        JoinerLink link = linkWith(row.hello_nonce, row.stream_epoch);
        link.map_generation = 3;
        link.last_welcome_ns = 11;
        link.local_id = k_id;
        EXPECT_EQ(beginHelloEpisode(link), row.expected)
            << row.hello_nonce << "/" << row.stream_epoch;
        EXPECT_EQ(link.hello_nonce, row.expected);
        EXPECT_EQ(link.stream_epoch, row.stream_epoch);
        EXPECT_TRUE(awaitsHelloAnswer(link));
        expectLinkEq(link,
                     JoinerLink{3, 11, k_id, false, false, false, row.expected, row.stream_epoch});
    }
}

TEST(AwaitsHelloAnswerTest, TrueExactlyWhenTheNonceDiffersFromTheEpoch) {
    EXPECT_FALSE(awaitsHelloAnswer(JoinerLink{}));
    EXPECT_FALSE(awaitsHelloAnswer(linkWith(5, 5)));
    EXPECT_TRUE(awaitsHelloAnswer(linkWith(6, 5)));
    EXPECT_TRUE(awaitsHelloAnswer(linkWith(0, k_u32_max)));
}

TEST(WelcomeRestartsStreamTest, OnlyTheNewestNonceWhileAwaiting) {
    JoinerLink const awaiting = linkWith(6, 5);
    EXPECT_TRUE(welcomeRestartsStream(awaiting, 6));
    EXPECT_FALSE(welcomeRestartsStream(awaiting, 5));
    EXPECT_FALSE(welcomeRestartsStream(awaiting, 7));
    JoinerLink const settled = linkWith(5, 5);
    for (std::uint32_t const epoch : {0U, 4U, 5U, 6U, k_u32_max}) {
        EXPECT_FALSE(welcomeRestartsStream(settled, epoch)) << epoch;
    }
}

TEST(DeclareConnectionLostTest, TheFirstCallBeginsAnEpisodeASecondChangesNothing) {
    JoinerLink link = adoptedLink();
    std::uint32_t const nonce = declareConnectionLost(link);
    EXPECT_TRUE(link.connection_lost);
    EXPECT_EQ(nonce, link.hello_nonce);
    EXPECT_TRUE(awaitsHelloAnswer(link));
    JoinerLink const before = link;
    EXPECT_EQ(declareConnectionLost(link), nonce);
    expectLinkEq(link, before);
    EXPECT_EQ(link.hello_nonce, before.hello_nonce);
    EXPECT_EQ(link.stream_epoch, before.stream_epoch);
}

TEST(NoteMapWaitHelloTest, TheFirstCallBeginsAnEpisodeASecondChangesNothing) {
    JoinerLink link = adoptedLink();
    link.awaiting_map_welcome = true;
    std::uint32_t const nonce = noteMapWaitHello(link);
    EXPECT_TRUE(link.map_wait_hello_sent);
    EXPECT_EQ(nonce, link.hello_nonce);
    EXPECT_TRUE(awaitsHelloAnswer(link));
    JoinerLink const before = link;
    EXPECT_EQ(noteMapWaitHello(link), nonce);
    expectLinkEq(link, before);
    EXPECT_EQ(link.hello_nonce, before.hello_nonce);
    EXPECT_EQ(link.stream_epoch, before.stream_epoch);
}

TEST(LeaveEpochsTest, TheHeldEpochWhenNotAwaiting) {
    JoinerLink link = adoptedLink();
    link.hello_nonce = 4;
    link.stream_epoch = 4;
    EXPECT_EQ(leaveEpochs(link), (std::vector<std::uint32_t>{4}));
}

TEST(LeaveEpochsTest, BothEpochsWhenAwaitingAfterAnAdoptedWelcome) {
    JoinerLink link = adoptedLink();
    link.hello_nonce = 5;
    link.stream_epoch = 4;
    EXPECT_EQ(leaveEpochs(link), (std::vector<std::uint32_t>{5, 4}));
}

TEST(LeaveEpochsTest, OnlyTheNonceWhenAwaitingTheFirstWelcome) {
    JoinerLink link = linkWith(5, 0);
    ASSERT_LT(link.last_welcome_ns, 0);
    EXPECT_EQ(leaveEpochs(link), (std::vector<std::uint32_t>{5}));
}

WelcomeFacts factsOf(std::uint32_t gen, std::int64_t tick, std::uint32_t epoch) {
    return WelcomeFacts{k_id, gen, tick, epoch};
}

TEST(AdoptWelcomeEpochTest, WhileAwaitingTheOldEpochIsStaleWhateverItsTickOrGeneration) {
    JoinerLink link = adoptedLink();
    ASSERT_EQ(link.stream_epoch, 0U);
    (void)declareConnectionLost(link);
    for (WelcomeFacts const& w : {factsOf(k_gen, k_tick + 1000, 0), factsOf(k_gen + 1, 0, 0),
                                  factsOf(k_gen + 1, k_tick + 1000, 0)}) {
        JoinerLink copy = link;
        EXPECT_FALSE(adoptWelcome(copy, w).has_value());
        expectLinkEq(copy, link);
        EXPECT_EQ(copy.hello_nonce, link.hello_nonce);
        EXPECT_EQ(copy.stream_epoch, link.stream_epoch);
    }
}

TEST(AdoptWelcomeEpochTest, WhileAwaitingTheNewestNonceIsAdoptedAtAnyTick) {
    for (std::int64_t const tick : {std::int64_t{0}, k_tick - 1, k_tick, k_tick + 1}) {
        JoinerLink link = adoptedLink();
        std::uint32_t const nonce = declareConnectionLost(link);
        auto const r = adoptWelcome(link, factsOf(k_gen, tick, nonce));
        ASSERT_TRUE(r.has_value()) << tick;
        EXPECT_TRUE(r->was_reconnect);
        EXPECT_EQ(link.stream_epoch, nonce);
        EXPECT_EQ(link.hello_nonce, nonce);
        EXPECT_FALSE(awaitsHelloAnswer(link));
        EXPECT_FALSE(link.connection_lost);
    }
}

TEST(AdoptWelcomeEpochTest, AMapWaitWelcomeOfTheNewestNonceIsAdoptedAndTheOldIsStale) {
    JoinerLink link = adoptedLink();
    link.awaiting_map_welcome = true;
    std::uint32_t const nonce = noteMapWaitHello(link);
    JoinerLink stale = link;
    EXPECT_FALSE(adoptWelcome(stale, factsOf(k_gen + 1, 0, 0)).has_value());
    auto const r = adoptWelcome(link, factsOf(k_gen + 1, 0, nonce));
    ASSERT_TRUE(r.has_value());
    EXPECT_TRUE(r->was_map_change);
    EXPECT_EQ(link.stream_epoch, nonce);
    EXPECT_FALSE(awaitsHelloAnswer(link));
    EXPECT_FALSE(link.map_wait_hello_sent);
}

TEST(AdoptWelcomeEpochTest, NotAwaitingAnotherEpochIsStaleEvenWithANewerTickAndGeneration) {
    JoinerLink link = adoptedLink();
    link.hello_nonce = 2;
    link.stream_epoch = 2;
    JoinerLink const before = link;
    for (std::uint32_t const epoch : {0U, 1U, 3U}) {
        EXPECT_FALSE(adoptWelcome(link, factsOf(k_gen + 1, k_tick + 1000, epoch)).has_value())
            << epoch;
        expectLinkEq(link, before);
        EXPECT_EQ(link.stream_epoch, 2U);
    }
}

TEST(AdoptWelcomeEpochTest, NotAwaitingTheHeldEpochFollowsTheTickRule) {
    JoinerLink link = adoptedLink();
    link.hello_nonce = 2;
    link.stream_epoch = 2;
    EXPECT_FALSE(adoptWelcome(link, factsOf(k_gen, k_tick, 2)).has_value());
    EXPECT_FALSE(adoptWelcome(link, factsOf(k_gen, k_tick - 1, 2)).has_value());
    auto const newer = adoptWelcome(link, factsOf(k_gen, k_tick + 1, 2));
    ASSERT_TRUE(newer.has_value());
    EXPECT_TRUE(newer->keepsWorld());
    auto const map_change = adoptWelcome(link, factsOf(k_gen + 1, 0, 2));
    ASSERT_TRUE(map_change.has_value());
    EXPECT_TRUE(map_change->was_map_change);
    EXPECT_EQ(link.stream_epoch, 2U);
    EXPECT_EQ(link.hello_nonce, 2U);
}

// --- provesHostAlive ---

using Bytes = std::vector<std::byte>;

Bytes bundleOf(std::uint32_t epoch, bool with_entry) {
    ReliableBundle bundle{.epoch = epoch, .ack = 3};
    if (with_entry) bundle.entries = {{.seq = 1, .bytes = encodePong(1)}};
    return encodeReliableBundle(bundle);
}

TEST(ProvesHostAliveTest, ABundleDoesExactlyWhenItIsOfTheHeldStream) {
    for (bool const with_entry : {false, true}) {
        SCOPED_TRACE(with_entry);
        EXPECT_TRUE(provesHostAlive(linkWith(5, 5), bundleOf(5, with_entry)));
        EXPECT_FALSE(provesHostAlive(linkWith(5, 5), bundleOf(4, with_entry)));
        EXPECT_FALSE(provesHostAlive(linkWith(5, 5), bundleOf(5 << 8, with_entry)));
        // While an answer is awaited the nonce is not the held epoch yet.
        EXPECT_FALSE(provesHostAlive(linkWith(6, 5), bundleOf(6, with_entry)));
        EXPECT_TRUE(provesHostAlive(linkWith(6, 5), bundleOf(5, with_entry)));
    }
}

TEST(ProvesHostAliveTest, ABundleNeedsAWholeEpochAndNothingBehindIt) {
    JoinerLink const link = linkWith(5, 5);
    for (std::size_t const size : {1U, 4U}) {
        Bytes cut = bundleOf(5, true);
        cut.resize(size);
        EXPECT_FALSE(provesHostAlive(link, cut)) << size;
        // An epoch that is all zero bytes is no excuse for the missing ones.
        cut = bundleOf(0, true);
        cut.resize(size);
        EXPECT_FALSE(provesHostAlive(linkWith(0, 0), cut)) << size;
    }
    Bytes epoch_only = bundleOf(5, true);
    epoch_only.resize(5);
    EXPECT_TRUE(provesHostAlive(link, epoch_only));
}

TEST(ProvesHostAliveTest, ARefusalNeverDoes) {
    for (JoinRefusalReason const reason :
         {JoinRefusalReason::k_server_full, JoinRefusalReason::k_kicked,
          JoinRefusalReason::k_version_mismatch}) {
        JoinerLink link = linkWith(5, 5);
        EXPECT_FALSE(provesHostAlive(link, encodeJoinRefused(reason)));
        (void)declareConnectionLost(link);
        ASSERT_TRUE(acceptsUnauthenticatedControl(link));
        EXPECT_FALSE(provesHostAlive(link, encodeJoinRefused(reason)));
    }
}

TEST(ProvesHostAliveTest, EveryOtherDatagramDoesAndAnEmptyOneDoesNot) {
    JoinerLink const link = linkWith(5, 5);
    EXPECT_TRUE(provesHostAlive(link, encodeSnapshotPart(SnapshotPartHeader{}, {})));
    EXPECT_TRUE(provesHostAlive(link, encodePong(1)));
    EXPECT_TRUE(provesHostAlive(link, encodeWelcome(k_id, WorldState{})));
    for (std::uint8_t const unknown : {0x00, 0xEE, 0xFF}) {
        EXPECT_TRUE(provesHostAlive(link, {std::byte{unknown}})) << int{unknown};
    }
    EXPECT_FALSE(provesHostAlive(link, {}));
}

TEST(LeaveRepeatsTest, AQuitSendsAtLeastOneCopy) { EXPECT_GE(k_leave_repeats, 1); }

}  // namespace
}  // namespace unbound
