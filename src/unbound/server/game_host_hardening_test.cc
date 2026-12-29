/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <optional>
#include <stdexcept>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/peer.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// GameHost's hardening against a misbehaving or unlucky joiner: the spawn and team request limits,
// repeated and live-body spawn requests, Hello-only liveness, the per-joiner send guard and kick
// delivery through the reliable stream, over a LoopbackLink.
namespace unbound {
namespace {

constexpr int k_spawn_interval_ticks =
    static_cast<int>(k_spawn_request_min_interval_ns / k_physics_tick_ns);
constexpr int k_team_refill_ticks = static_cast<int>(k_team_request_refill_ns / k_physics_tick_ns);
constexpr int k_snapshot_period_ticks = 5;
constexpr std::int64_t k_second_ns = 1'000'000'000;
// A spawn hold far longer than any wait below, so a held body stays held.
constexpr std::int64_t k_long_hold_ns = 20'000'000'000;

// The server end of the link, with faults a test arms: sends to `throw_peer` throw while
// `throws_left` is non-zero (negative: always), and the first k_welcome naming a real id is
// dropped while `drop_first_real_welcome` is set.
class FaultyChannel : public Channel {
   public:
    explicit FaultyChannel(Channel& inner) : m_inner(inner) {}

    void sendTo(PeerId peer, std::vector<std::byte> payload) override {
        if (peer == throw_peer && throws_left != 0 &&
            (!throw_type || (!payload.empty() && messageType(payload) == *throw_type))) {
            if (throws_left > 0) --throws_left;
            ++thrown;
            throw std::runtime_error("test send failure");
        }
        if (drop_first_real_welcome && !payload.empty() &&
            messageType(payload) == MessageType::k_welcome &&
            decodeWelcomeAgentId(payload) != k_unspawned_agent_id) {
            drop_first_real_welcome = false;
            ++dropped_welcomes;
            return;
        }
        m_inner.sendTo(peer, std::move(payload));
    }
    void broadcast(std::vector<std::byte> payload) override {
        m_inner.broadcast(std::move(payload));
    }
    std::vector<Datagram> receive() override { return m_inner.receive(); }
    void disconnect(PeerId peer) override { m_inner.disconnect(peer); }

    PeerId throw_peer = PeerId::k_none;
    int throws_left = 0;
    // When set, only sends of this message type throw.
    std::optional<MessageType> throw_type;
    int thrown = 0;
    bool drop_first_real_welcome = false;
    int dropped_welcomes = 0;

   private:
    Channel& m_inner;
};

// A game event's identity: kind, tick (ns), owner, projectile id.
using EventKey = std::tuple<int, std::int64_t, std::uint64_t, std::uint64_t>;

EventKey keyOf(NetGameEvent const& e) {
    return {static_cast<int>(e.kind), toNanos(e.tick), e.owner, e.projectile_id};
}

// One test-side joiner: its endpoint, its reliable stream and what it has seen.
struct TestJoiner {
    Channel* channel = nullptr;
    PeerId peer = PeerId::k_none;
    ReliableStream stream;
    std::int64_t now = 0;
    // Sends nothing at all (no stream drain, no acks, no spawn request).
    bool silent = false;
    // Answers a Welcome without an id with first_request.
    bool asks_to_spawn = true;
    SpawnRequestData first_request{defaultLoadout(suit::SuitType::k_light), 0, 0};
    std::uint64_t id = k_unspawned_agent_id;
    // Welcomes naming a real agent id, in any form.
    int real_welcomes = 0;
    std::vector<JoinRefusalReason> plain_refusals;
    std::vector<JoinRefusalReason> reliable_refusals;
    int snapshot_parts = 0;
    // k_team_assigned messages received.
    int team_answers = 0;
    // Game events received through k_game_events, in arrival order.
    std::vector<EventKey> events;
    // Subjects of the k_player_left match events received.
    std::vector<std::uint64_t> players_left;

    void sendReliable(std::vector<std::byte> payload) {
        stream.send(std::move(payload));
        for (std::vector<std::byte>& dg : stream.drainOutgoing(++now)) channel->send(std::move(dg));
    }
    // Sends `requests` in order; the host takes them all in its next poll().
    void request(std::vector<TeamRequestData> const& requests) {
        for (TeamRequestData const& r : requests) sendReliable(encodeTeamRequest(r));
    }
};

struct HardeningRig {
    LoopbackLink link;
    FaultyChannel faulty;
    GameHost host;
    std::vector<std::unique_ptr<TestJoiner>> joiners;
    // While set, the ego fires every tick. Every tick's game events are appended to `produced`.
    bool ego_fires = false;
    int ego_tick = 0;
    std::vector<EventKey> produced;

    explicit HardeningRig(std::int64_t hold_ns = 0)
        : faulty(link.server()),
          host(
              makeFlatMap(),
              [] {
                  WorldState initial;
                  initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
                  return initial;
              }(),
              &faulty,
              [hold_ns](Loadout const&, double x, double y) {
                  PlayerState p = makeAgent(x, y, 0);
                  p.live.vitals.spawn_hold_remaining_ns = hold_ns * ns;
                  return p;
              },
              256, k_snapshot_period_ticks) {
        host.setSpawnReservationDistance(0.0);
    }

    void receive(TestJoiner& j) {
        for (auto& [from, dg] : j.channel->receive()) {
            MessageType type{};
            try {
                type = messageType(dg);
                if (type == MessageType::k_join_refused) {
                    j.plain_refusals.push_back(decodeJoinRefused(dg));
                }
                if (type == MessageType::k_snapshot_part) ++j.snapshot_parts;
                std::vector<std::vector<std::byte>> inner;
                j.stream.unwrap(std::move(dg), &inner);
                for (std::vector<std::byte> const& m : inner) {
                    MessageType const inner_type = messageType(m);
                    if (type == MessageType::k_reliable &&
                        inner_type == MessageType::k_join_refused) {
                        j.reliable_refusals.push_back(decodeJoinRefused(m));
                    }
                    if (inner_type == MessageType::k_game_events) {
                        for (NetGameEvent const& e : decodeGameEvents(m)) {
                            j.events.push_back(keyOf(e));
                        }
                    }
                    if (inner_type == MessageType::k_match_event) {
                        MatchEventData const ev = decodeMatchEvent(m);
                        if (ev.kind == MatchEventKind::k_player_left) {
                            j.players_left.push_back(ev.subject_agent);
                        }
                    }
                    if (inner_type == MessageType::k_team_assigned) ++j.team_answers;
                    if (inner_type != MessageType::k_welcome) continue;
                    std::uint64_t const id = decodeWelcomeAgentId(m);
                    if (id == k_unspawned_agent_id) {
                        if (!j.silent && j.asks_to_spawn && j.id == k_unspawned_agent_id) {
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
        if (!j.silent) {
            for (std::vector<std::byte>& out : j.stream.drainOutgoing(++j.now)) {
                j.channel->send(std::move(out));
            }
        }
    }

    // One host tick, then every joiner receives and answers.
    void step() {
        link.advance();
        host.poll();
        if (ego_fires) host.setLocalInput(egoInput(ego_tick++));
        host.tick();
        for (NetGameEvent const& e : toNetEvents(host.events())) produced.push_back(keyOf(e));
        link.advance();
        for (std::unique_ptr<TestJoiner>& j : joiners) receive(*j);
    }

    void run(int ticks) {
        for (int t = 0; t < ticks; ++t) step();
    }

    // A joiner that Hellos, optionally picks `team` first, and spawns with `request`.
    TestJoiner& join(SpawnRequestData const& request = {defaultLoadout(suit::SuitType::k_light), 0,
                                                        0},
                     std::optional<std::uint8_t> team = std::nullopt) {
        auto j = std::make_unique<TestJoiner>();
        std::size_t const index = joiners.size();
        j->channel = index == 0 ? &link.client(0) : &link.addClient();
        j->peer = link.peerOf(index);
        j->first_request = request;
        TestJoiner& ref = *j;
        joiners.push_back(std::move(j));
        ref.channel->send(encodeHello());
        if (team) {
            ref.sendReliable(
                encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, *team}));
        }
        for (int t = 0; t < 200 && ref.id == k_unspawned_agent_id; ++t) step();
        return ref;
    }

    // The first joiner, which has said Hello and sends no spawn request by itself.
    TestJoiner& joinWithoutId() {
        TestJoiner& j = *joiners.emplace_back(std::make_unique<TestJoiner>());
        j.channel = &link.client(0);
        j.peer = link.peerOf(0);
        j.asks_to_spawn = false;
        j.channel->send(encodeHello());
        run(5);
        EXPECT_EQ(host.joinerCount(), 1u) << "test setup: not admitted";
        return j;
    }

    // Whether `j` has an agent id within `ticks` steps.
    [[nodiscard]] bool getsAnId(TestJoiner const& j, int ticks) {
        for (int t = 0; t < ticks && j.id == k_unspawned_agent_id; ++t) step();
        return j.id != k_unspawned_agent_id;
    }

    [[nodiscard]] PlayerState const* body(std::uint64_t id) const {
        for (PlayerState const& a : host.state().agents) {
            if (a.spawn.agent_id == id) return &a;
        }
        return nullptr;
    }

    [[nodiscard]] std::optional<SpawnMarkerData> marker(std::uint64_t id) const {
        for (SpawnMarkerEntryData const& e : host.spawnMarkers()) {
            if (e.agent_id == id) return e.marker;
        }
        return std::nullopt;
    }

    [[nodiscard]] std::optional<std::uint8_t> team(std::uint64_t id) const {
        for (ScoreEntryData const& e : host.scores()) {
            if (e.agent_id == id) return e.team_id;
        }
        return std::nullopt;
    }

    [[nodiscard]] std::optional<PlayerRole> role(std::uint64_t id) const {
        for (ScoreEntryData const& e : host.scores()) {
            if (e.agent_id == id) return e.role;
        }
        return std::nullopt;
    }

    // The scoreboard rows of `id` that are marked present.
    [[nodiscard]] int presentRows(std::uint64_t id) const {
        int rows = 0;
        for (ScoreEntryData const& e : host.scores()) rows += e.agent_id == id && e.present ? 1 : 0;
        return rows;
    }

    [[nodiscard]] bool hasClient(std::uint64_t id) const {
        for (std::uint64_t c : host.clientIds()) {
            if (c == id) return true;
        }
        return false;
    }
};

SpawnRequestData requestAt(std::int64_t x_mm) {
    return SpawnRequestData{defaultLoadout(suit::SuitType::k_light), x_mm, 0};
}

void expectSamePlace(PlayerState const& a, PlayerState const& b) {
    EXPECT_QUANTITY_EQ(a.live.body.position.x, b.live.body.position.x);
    EXPECT_QUANTITY_EQ(a.live.body.position.z, b.live.body.position.z);
}

// --- Spawn request forms -------------------------------------------------------------------------

TEST(GameHostHardeningTest, ARawAndAReliableWrappedSpawnRequestHaveTheSameOutcome) {
    HardeningRig rig(k_long_hold_ns);
    TestJoiner& raw = rig.join(requestAt(-2000));
    TestJoiner& wrapped = rig.join(requestAt(2000));
    ASSERT_NE(raw.id, k_unspawned_agent_id);
    ASSERT_NE(wrapped.id, k_unspawned_agent_id);
    raw.sendReliable(encodeSuicideRequest());
    wrapped.sendReliable(encodeSuicideRequest());
    rig.run(k_spawn_interval_ticks + 1);
    ASSERT_NE(rig.body(raw.id), nullptr);
    ASSERT_NE(rig.body(wrapped.id), nullptr);
    ASSERT_TRUE(rig.body(raw.id)->spawn.hold_until_release)
        << "test setup: the suicide must leave a held death-respawn body";
    ASSERT_TRUE(rig.body(wrapped.id)->spawn.hold_until_release)
        << "test setup: the suicide must leave a held death-respawn body";
    int const raw_welcomes = raw.real_welcomes;
    int const wrapped_welcomes = wrapped.real_welcomes;

    raw.channel->send(encodeSpawnRequest(requestAt(-1000)));
    wrapped.sendReliable(encodeSpawnRequest(requestAt(1000)));
    rig.run(3);
    ASSERT_NE(rig.body(raw.id), nullptr);
    ASSERT_NE(rig.body(wrapped.id), nullptr);
    EXPECT_QUANTITY_EQ(rig.body(raw.id)->live.body.position.x, -1000 * mm)
        << "the raw request's spot";
    EXPECT_QUANTITY_EQ(rig.body(wrapped.id)->live.body.position.x, 1000 * mm)
        << "the wrapped request's spot";
    EXPECT_EQ(raw.real_welcomes, raw_welcomes + 1);
    EXPECT_EQ(wrapped.real_welcomes, wrapped_welcomes + 1);
}

// --- Repeated and live-body spawn requests -------------------------------------------------------

TEST(GameHostHardeningTest, AnIdenticalRequestForAHeldBodyOnlyResendsTheWelcome) {
    HardeningRig rig(k_long_hold_ns);
    TestJoiner& j = rig.join(requestAt(1000));
    ASSERT_NE(j.id, k_unspawned_agent_id);
    rig.run(k_spawn_interval_ticks + 1);
    ASSERT_NE(rig.body(j.id), nullptr);
    PlayerState const before = *rig.body(j.id);
    ASSERT_GT(before.live.vitals.spawn_hold_remaining_ns, 0 * ns) << "test setup: body in hold";
    std::optional<SpawnMarkerData> const marker_before = rig.marker(j.id);
    int const welcomes = j.real_welcomes;

    j.channel->send(encodeSpawnRequest(requestAt(1000)));
    rig.run(3);
    ASSERT_NE(rig.body(j.id), nullptr);
    PlayerState const after = *rig.body(j.id);
    EXPECT_EQ(j.real_welcomes, welcomes + 1);
    EXPECT_LT(after.live.vitals.spawn_hold_remaining_ns, before.live.vitals.spawn_hold_remaining_ns)
        << "the hold keeps counting down";
    expectSamePlace(before, after);
    ASSERT_TRUE(rig.marker(j.id).has_value());
    EXPECT_EQ(rig.marker(j.id)->x_mm, marker_before->x_mm);
}

TEST(GameHostHardeningTest, AnIdenticalRequestForALiveDamagedBodyLeavesItAsItIs) {
    HardeningRig rig;
    rig.host.setRespawnDelay(0.0);
    TestJoiner& j = rig.join(requestAt(1000));
    ASSERT_NE(j.id, k_unspawned_agent_id);
    rig.run(k_spawn_interval_ticks + 1);
    ASSERT_NE(rig.body(j.id), nullptr);
    PlayerState damaged = *rig.body(j.id);
    damaged.live.vitals.armor /= 2;
    ASSERT_GT(damaged.live.vitals.armor, 0);
    ASSERT_TRUE(rig.host.placeAgent(j.id, damaged));
    rig.run(1);
    ASSERT_NE(rig.body(j.id), nullptr);
    PlayerState const before = *rig.body(j.id);
    ASSERT_EQ(before.live.vitals.armor, damaged.live.vitals.armor) << "test setup: damage held";
    int const welcomes = j.real_welcomes;

    j.channel->send(encodeSpawnRequest(requestAt(1000)));
    rig.run(3);
    ASSERT_NE(rig.body(j.id), nullptr);
    PlayerState const after = *rig.body(j.id);
    EXPECT_EQ(after.live.vitals.armor, before.live.vitals.armor) << "armor stays reduced";
    expectSamePlace(before, after);
    EXPECT_EQ(j.real_welcomes, welcomes + 1);
}

TEST(GameHostHardeningTest, ADeathSpawnsAtTheLastRequestWithOneWelcome) {
    HardeningRig rig;
    rig.host.setRespawnDelay(0.0);
    TestJoiner& j = rig.join(requestAt(1000));
    ASSERT_NE(j.id, k_unspawned_agent_id);
    ASSERT_NE(rig.body(j.id), nullptr);
    PlayerState const before = *rig.body(j.id);
    int const welcomes = j.real_welcomes;
    j.sendReliable(encodeSuicideRequest());
    rig.run(k_spawn_interval_ticks + 1);
    ASSERT_NE(rig.body(j.id), nullptr);
    EXPECT_TRUE(rig.body(j.id)->spawn.hold_until_release);
    expectSamePlace(before, *rig.body(j.id));
    EXPECT_EQ(j.real_welcomes, welcomes + 1);
}

TEST(GameHostHardeningTest, ADifferentRequestForAHeldBodyReplacesItAndRestartsTheHold) {
    HardeningRig rig(k_long_hold_ns);
    TestJoiner& j = rig.join(requestAt(-3000));
    ASSERT_NE(j.id, k_unspawned_agent_id);
    rig.run(k_spawn_interval_ticks + 1);
    ASSERT_NE(rig.body(j.id), nullptr);
    PlayerState const before = *rig.body(j.id);
    std::optional<SpawnMarkerData> const marker_before = rig.marker(j.id);
    ASSERT_TRUE(marker_before.has_value());

    j.channel->send(encodeSpawnRequest(requestAt(3000)));
    rig.run(1);
    ASSERT_NE(rig.body(j.id), nullptr);
    PlayerState const after = *rig.body(j.id);
    EXPECT_GT(after.live.vitals.spawn_hold_remaining_ns, before.live.vitals.spawn_hold_remaining_ns)
        << "the hold restarts";
    EXPECT_NE(after.live.body.position.x, before.live.body.position.x) << "the body is re-placed";
    ASSERT_TRUE(rig.marker(j.id).has_value());
    EXPECT_NE(rig.marker(j.id)->x_mm, marker_before->x_mm);
}

TEST(GameHostHardeningTest, ADifferentRequestForALiveUnheldBodyMovesOnlyTheMarker) {
    HardeningRig rig;
    TestJoiner& j = rig.join(requestAt(-3000));
    ASSERT_NE(j.id, k_unspawned_agent_id);
    rig.run(k_spawn_interval_ticks + 1);
    ASSERT_NE(rig.body(j.id), nullptr);
    ASSERT_EQ(rig.body(j.id)->live.vitals.spawn_hold_remaining_ns, 0 * ns);
    PlayerState const before = *rig.body(j.id);
    std::optional<SpawnMarkerData> const marker_before = rig.marker(j.id);
    ASSERT_TRUE(marker_before.has_value());
    int const welcomes = j.real_welcomes;

    j.channel->send(encodeSpawnRequest(requestAt(3000)));
    rig.run(3);
    ASSERT_NE(rig.body(j.id), nullptr);
    expectSamePlace(before, *rig.body(j.id));
    EXPECT_EQ(rig.body(j.id)->live.vitals.armor, before.live.vitals.armor);
    EXPECT_EQ(j.real_welcomes, welcomes) << "no Welcome";
    ASSERT_TRUE(rig.marker(j.id).has_value());
    EXPECT_NE(rig.marker(j.id)->x_mm, marker_before->x_mm) << "the marker moved";
}

// --- Spawn request limit -------------------------------------------------------------------------

// A burst of non-reserve requests to a held body: the first applies at once, the newest of the
// rest once the interval has passed, and nothing in between.
TEST(GameHostHardeningTest, ABurstOfSpawnRequestsAppliesTheFirstAndThenOnlyTheNewest) {
    HardeningRig rig(k_long_hold_ns);
    TestJoiner& j = rig.join(requestAt(0));
    ASSERT_NE(j.id, k_unspawned_agent_id);
    rig.run(k_spawn_interval_ticks + 1);
    std::optional<SpawnMarkerData> const start = rig.marker(j.id);
    ASSERT_TRUE(start.has_value());

    constexpr int k_burst = 10;
    auto const x_of = [](int i) { return static_cast<std::int64_t>(-4500 + 900 * i); };
    for (int i = 0; i < k_burst; ++i) j.channel->send(encodeSpawnRequest(requestAt(x_of(i))));
    rig.run(1);
    std::optional<SpawnMarkerData> const first = rig.marker(j.id);
    ASSERT_TRUE(first.has_value());
    EXPECT_EQ(first->x_mm, x_of(0)) << "the first request applies at once";

    std::vector<std::int64_t> distinct{first->x_mm};
    int changed_at = -1;
    for (int t = 1; t <= k_spawn_interval_ticks + 2; ++t) {
        rig.run(1);
        std::optional<SpawnMarkerData> const m = rig.marker(j.id);
        ASSERT_TRUE(m.has_value());
        if (m->x_mm != distinct.back()) {
            distinct.push_back(m->x_mm);
            if (changed_at < 0) changed_at = t;
        }
    }
    ASSERT_EQ(distinct.size(), 2u) << "exactly one held request applies";
    EXPECT_EQ(distinct.back(), x_of(k_burst - 1)) << "the newest held request wins";
    EXPECT_GE(changed_at, k_spawn_interval_ticks - 1) << "not before the interval has passed";
    EXPECT_LE(changed_at, k_spawn_interval_ticks + 1) << "at the first tick past the interval";
}

// --- Team request limit --------------------------------------------------------------------------

TEST(GameHostHardeningTest, ATeamRequestBurstAppliesTheBucketAtOnceAndTheNewestOnRefill) {
    HardeningRig rig;
    rig.host.setModeRules(rulesFor(ModeKind::k_tdm));  // two teams
    TestJoiner& j = rig.join(requestAt(0), 1);
    ASSERT_NE(j.id, k_unspawned_agent_id);
    rig.run(k_team_refill_ticks * k_team_request_burst + 1);  // a full bucket
    ASSERT_EQ(rig.team(j.id), 1);

    // Alternating picks, an odd number over the burst: its last applied one and the newest differ.
    constexpr int k_requests = k_team_request_burst + 7;
    auto const team_of = [](int i) { return static_cast<std::uint8_t>(i % 2 == 0 ? 2 : 1); };
    for (int i = 0; i < k_requests; ++i) {
        j.sendReliable(
            encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, team_of(i)}));
    }
    rig.run(2);
    EXPECT_EQ(rig.team(j.id), team_of(k_team_request_burst - 1))
        << "the bucket's worth applies at once";
    rig.run(k_team_refill_ticks - 4);
    EXPECT_EQ(rig.team(j.id), team_of(k_team_request_burst - 1)) << "nothing before a refill";
    rig.run(4);
    EXPECT_EQ(rig.team(j.id), team_of(k_requests - 1)) << "the newest once a token is earned";
    rig.run(k_team_refill_ticks * 2);
    EXPECT_EQ(rig.team(j.id), team_of(k_requests - 1)) << "and nothing after it";
}

TeamRequestData pick(std::uint8_t team, PlayerRole role = PlayerRole::k_flex) {
    return {TeamRequestKind::k_join_team, team, role};
}
constexpr TeamRequestData k_spectate_request{TeamRequestKind::k_spectate, 0};
constexpr TeamRequestData k_auto_request{TeamRequestKind::k_auto_team, 0};

// The longest a spawn request behind a held team request may take, in ticks.
constexpr int k_held_spawn_ticks = k_team_refill_ticks + k_spawn_interval_ticks + 2;

TEST(GameHostHardeningTest, AnIdLessJoinersNewestTeamRequestWaitsForARefillAndPlacesItsFirstBody) {
    HardeningRig rig;
    rig.host.setModeRules(rulesFor(ModeKind::k_tdm));
    TestJoiner& j = rig.joinWithoutId();
    // An odd number over the burst: the burst's last pick and the newest name different teams.
    constexpr int k_requests = k_team_request_burst + 7;
    auto const team_of = [](int i) { return static_cast<std::uint8_t>(i % 2 == 0 ? 2 : 1); };
    std::vector<TeamRequestData> picks;
    for (int i = 0; i < k_requests; ++i) picks.push_back(pick(team_of(i)));
    j.request(picks);
    j.channel->send(encodeSpawnRequest(requestAt(0)));
    rig.run(k_team_refill_ticks - 1);
    EXPECT_EQ(j.id, k_unspawned_agent_id) << "the spawn waits behind the held team request";
    ASSERT_TRUE(rig.getsAnId(j, k_held_spawn_ticks - (k_team_refill_ticks - 1)));
    ASSERT_NE(rig.body(j.id), nullptr);
    EXPECT_EQ(rig.body(j.id)->spawn.team_id, team_of(k_requests - 1));
}

TEST(GameHostHardeningTest, UpToABurstOfTeamRequestsDoesNotDelayTheFirstBody) {
    static_assert(k_spawn_interval_ticks + 2 < k_team_refill_ticks);
    for (int count = 1; count <= k_team_request_burst; ++count) {
        SCOPED_TRACE(count);
        HardeningRig rig;
        rig.host.setModeRules(rulesFor(ModeKind::k_tdm));
        TestJoiner& j = rig.joinWithoutId();
        std::vector<TeamRequestData> picks;
        for (int left = count; left > 0; --left) picks.push_back(pick(left % 2 == 1 ? 2 : 1));
        j.request(picks);
        j.channel->send(encodeSpawnRequest(requestAt(0)));
        ASSERT_TRUE(rig.getsAnId(j, k_spawn_interval_ticks + 2));
        ASSERT_NE(rig.body(j.id), nullptr);
        EXPECT_EQ(rig.body(j.id)->spawn.team_id, 2) << "the last pick's team";
    }
}

TEST(GameHostHardeningTest, TeamRequestsSpentBeforeTheFirstSpawnCountAfterIt) {
    HardeningRig rig;
    rig.host.setModeRules(rulesFor(ModeKind::k_tdm));
    TestJoiner& j = rig.joinWithoutId();
    j.request(std::vector<TeamRequestData>(k_team_request_burst, pick(1)));
    j.channel->send(encodeSpawnRequest(requestAt(0)));
    constexpr int k_spawned_by = 10;
    rig.run(k_spawned_by);
    ASSERT_NE(j.id, k_unspawned_agent_id) << "test setup";
    ASSERT_EQ(rig.team(j.id), 1) << "test setup";

    j.request({pick(2)});
    rig.run(k_team_refill_ticks - k_spawned_by - 1);
    EXPECT_EQ(rig.team(j.id), 1) << "the spawn refilled the bucket";
    rig.run(4);
    EXPECT_EQ(rig.team(j.id), 2) << "the held request applies on the refill";
}

// Every pick that is applied is answered, so the answers count them.
TEST(GameHostHardeningTest, WithoutAFreePlaceTheAnswersToPicksKeepToTheTeamRequestLimit) {
    HardeningRig rig;
    rig.host.setModeRules(rulesFor(ModeKind::k_tdm));
    // The listen host's ego holds the only player place.
    rig.host.configureServerInfo("test", "flat", 1, /*local_player_is_playing=*/true, 1);
    TestJoiner& j = rig.joinWithoutId();
    j.request(std::vector<TeamRequestData>(10, pick(1)));
    rig.step();
    EXPECT_LE(j.team_answers, k_team_request_burst);
    for (int t = 1; t <= 3 * k_team_refill_ticks + 3; ++t) {
        j.request({pick(1)});
        rig.step();
        // tick() ends one tick of host time after the poll() before it.
        ASSERT_LE(j.team_answers, k_team_request_burst + (t + 1) / k_team_refill_ticks)
            << "tick " << t;
    }
    EXPECT_EQ(j.team_answers, k_team_request_burst + 3) << "one more per refill";
    EXPECT_EQ(j.id, k_unspawned_agent_id);
}

TEST(GameHostHardeningTest, ASpawnRequestBehindAHeldTeamRequestLandsOnTheNewTeamOnly) {
    HardeningRig rig;
    rig.host.setModeRules(rulesFor(ModeKind::k_tdm));
    rig.host.setRespawnDelay(0.0);
    TestJoiner& j = rig.join(requestAt(0), 1);
    ASSERT_NE(j.id, k_unspawned_agent_id);
    rig.run(k_team_refill_ticks * k_team_request_burst + 1);
    // Spend the bucket, ending as a spectator without a body.
    for (int i = 0; i < k_team_request_burst - 1; ++i) {
        j.sendReliable(encodeTeamRequest(TeamRequestData{
            i % 2 == 0 ? TeamRequestKind::k_spectate : TeamRequestKind::k_join_team, 1}));
    }
    j.sendReliable(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_spectate, 0}));
    rig.run(2);
    ASSERT_EQ(rig.body(j.id), nullptr) << "test setup: spectating takes the body";

    j.sendReliable(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 2}));
    j.channel->send(encodeSpawnRequest(requestAt(1000)));
    bool landed = false;
    for (int t = 0; t < k_team_refill_ticks + k_spawn_interval_ticks + 5; ++t) {
        rig.step();
        if (PlayerState const* b = rig.body(j.id)) {
            EXPECT_EQ(b->spawn.team_id, 2) << "tick " << t << ": the body is on the old team";
            landed = true;
        }
    }
    EXPECT_TRUE(landed) << "the held spawn request never applied";
}

TEST(GameHostHardeningTest, AMapChangeDropsHeldTeamAndSpawnRequests) {
    HardeningRig rig;
    rig.host.setModeRules(rulesFor(ModeKind::k_tdm));
    TestJoiner& j = rig.join(requestAt(0), 1);
    ASSERT_NE(j.id, k_unspawned_agent_id);
    rig.run(k_team_refill_ticks * k_team_request_burst + 1);
    for (int i = 0; i < k_team_request_burst; ++i) {
        j.sendReliable(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 1}));
    }
    rig.run(2);
    constexpr std::int64_t k_held_x = 4321;
    j.sendReliable(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 2}));
    j.channel->send(encodeSpawnRequest(requestAt(k_held_x)));
    rig.run(2);
    ASSERT_EQ(rig.team(j.id), 1) << "test setup: the team request is held";

    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    rig.host.changeMap("flat", makeFlatMap(), initial);
    std::optional<std::uint8_t> const team_after_change = rig.team(j.id);
    for (int t = 0; t < k_team_refill_ticks + k_spawn_interval_ticks + 5; ++t) {
        rig.step();
        std::optional<SpawnMarkerData> const m = rig.marker(j.id);
        if (m) EXPECT_NE(m->x_mm, k_held_x) << "tick " << t << ": the held spawn applied";
    }
    EXPECT_EQ(rig.team(j.id), team_after_change) << "the held team request applied";
    EXPECT_NE(rig.team(j.id), std::optional<std::uint8_t>{2});
}

// A two-team host and a joiner without an id that spends its burst on alternating picks ending with
// `last_applied`; `held` waits for a token.
struct HeldTeamRequest {
    HardeningRig rig;
    TestJoiner& j;

    HeldTeamRequest(TeamRequestData const& last_applied, TeamRequestData const& held,
                    ModeKind mode = ModeKind::k_tdm)
        : j(start(mode)) {
        std::vector<TeamRequestData> requests;
        for (int left = k_team_request_burst - 1; left > 0; --left) {
            requests.push_back(pick(left % 2 == 1 ? 2 : 1));
        }
        requests.push_back(last_applied);
        requests.push_back(held);
        j.request(requests);
        rig.step();
    }

    TestJoiner& start(ModeKind mode) {
        rig.host.setModeRules(rulesFor(mode));
        return rig.joinWithoutId();
    }
    void changeModeTo(ModeKind mode) {
        rig.host.setModeRules(rulesFor(mode));
        rig.host.resetTeamsForNewMode();
    }
    // Sends a spawn request and waits as long as a held team request may keep it.
    [[nodiscard]] bool spawns() {
        j.channel->send(encodeSpawnRequest(requestAt(0)));
        return rig.getsAnId(j, k_held_spawn_ticks);
    }
    [[nodiscard]] std::optional<std::uint8_t> bodyTeam() const {
        PlayerState const* b = rig.body(j.id);
        return b ? std::optional<std::uint8_t>{b->spawn.team_id} : std::nullopt;
    }
    void expectABodyOnlyAfterANewPick() {
        EXPECT_FALSE(spawns()) << "an older pick placed the body";
        j.request({pick(2)});
        ASSERT_TRUE(spawns()) << "the new pick gives no body";
        EXPECT_EQ(bodyTeam(), 2);
    }
};

TEST(GameHostHardeningTest, AMapChangeKeepsTheHeldTeamRequestOfAJoinerWithoutAnId) {
    HeldTeamRequest c(pick(1), pick(2));
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    c.rig.host.changeMap("flat", makeFlatMap(), initial);
    ASSERT_TRUE(c.spawns());
    EXPECT_EQ(c.bodyTeam(), 2);
}

TEST(GameHostHardeningTest, AModeChangeKeepsAHeldPickOfAKeptTeamButNotItsRole) {
    for (bool const mode_changes : {false, true}) {
        SCOPED_TRACE(mode_changes ? "tdm to ctf" : "ctf throughout");
        HeldTeamRequest c(pick(1), pick(2, PlayerRole::k_offense),
                          mode_changes ? ModeKind::k_tdm : ModeKind::k_ctf);
        if (mode_changes) c.changeModeTo(ModeKind::k_ctf);
        ASSERT_TRUE(c.spawns());
        EXPECT_EQ(c.bodyTeam(), 2);
        c.rig.step();  // the player's first scoreboard row
        EXPECT_EQ(c.rig.role(c.j.id), mode_changes ? PlayerRole::k_flex : PlayerRole::k_offense);
    }
}

TEST(GameHostHardeningTest, AModeChangeKeepsAHeldSpectateRequestOfAJoinerWithoutAnId) {
    HeldTeamRequest c(pick(1), k_spectate_request);
    c.changeModeTo(ModeKind::k_ctf);
    c.expectABodyOnlyAfterANewPick();
}

TEST(GameHostHardeningTest, AModeChangeKeepsAHeldAutoRequestOfAJoinerWithoutAnId) {
    HeldTeamRequest c(k_spectate_request, k_auto_request);
    c.changeModeTo(ModeKind::k_ctf);
    ASSERT_TRUE(c.spawns()) << "the held auto request was lost";
    ASSERT_TRUE(c.bodyTeam().has_value());
    EXPECT_TRUE(*c.bodyTeam() == 1 || *c.bodyTeam() == 2) << int{*c.bodyTeam()};
}

TEST(GameHostHardeningTest, AModeChangeDropsAHeldPickOfATeamItDoesNotKeep) {
    HeldTeamRequest c(pick(1), pick(2));
    c.changeModeTo(ModeKind::k_ffa);
    c.changeModeTo(ModeKind::k_tdm);
    c.expectABodyOnlyAfterANewPick();
}

// --- The scoreboard row of a first body ----------------------------------------------------------

TEST(GameHostHardeningTest, AFirstBodyPlacedBetweenTicksHasItsRowFromTheNextTickOn) {
    HardeningRig rig;
    TestJoiner& j = rig.joinWithoutId();
    j.channel->send(encodeSpawnRequest(requestAt(0)));
    rig.link.advance();
    rig.host.poll();
    ASSERT_EQ(rig.host.clientIds().size(), 1u) << "test setup: poll() gives the body";
    std::uint64_t const id = rig.host.clientIds().front();
    ASSERT_NE(rig.body(id), nullptr);
    EXPECT_FALSE(rig.team(id).has_value()) << "a row before the tick";
    rig.host.tick();
    EXPECT_EQ(rig.presentRows(id), 1);
    rig.run(3);
    EXPECT_EQ(rig.presentRows(id), 1);
}

TEST(GameHostHardeningTest, AFirstBodyFromAHeldRequestHasItsRowFromTheNextTickOn) {
    HeldTeamRequest c(pick(1), pick(2));
    ASSERT_TRUE(c.spawns());
    ASSERT_EQ(c.bodyTeam(), 2);
    EXPECT_FALSE(c.rig.team(c.j.id).has_value()) << "a row in the tick that placed the body";
    c.rig.step();
    EXPECT_EQ(c.rig.presentRows(c.j.id), 1);
    EXPECT_EQ(c.rig.team(c.j.id), 2);
}

// --- Hello-only liveness -------------------------------------------------------------------------

TEST(GameHostHardeningTest, AJoinerThatOnlyHellosIsReleased) {
    HardeningRig rig;
    TestJoiner& j = rig.join();
    ASSERT_NE(j.id, k_unspawned_agent_id);
    j.silent = true;
    int const second_ticks = static_cast<int>(k_second_ns / k_physics_tick_ns);
    for (int t = 0; t < k_client_timeout_ticks + 100; ++t) {
        if (t % second_ticks == 0) j.channel->send(encodeHello());
        rig.step();
    }
    EXPECT_EQ(rig.host.joinerCount(), 0u);
    EXPECT_FALSE(rig.hasClient(j.id));
}

TEST(GameHostHardeningTest, AJoinerWhoseHelloIsFollowedByInputsStays) {
    HardeningRig rig;
    TestJoiner& j = rig.join();
    ASSERT_NE(j.id, k_unspawned_agent_id);
    j.silent = true;
    int const second_ticks = static_cast<int>(k_second_ns / k_physics_tick_ns);
    for (int t = 0; t < k_client_timeout_ticks + 100; ++t) {
        if (t % second_ticks == 0) j.channel->send(encodeHello());
        if (t % second_ticks == 1) j.channel->send(encodeInputs({egoInput(t).controls}));
        rig.step();
    }
    EXPECT_EQ(rig.host.joinerCount(), 1u);
    EXPECT_TRUE(rig.hasClient(j.id));
}

// --- Send failures -------------------------------------------------------------------------------

TEST(GameHostHardeningTest, AJoinerWhoseSendsAlwaysThrowIsReleasedAndOthersAreServed) {
    HardeningRig rig;
    TestJoiner& failing = rig.join(requestAt(-2000));
    TestJoiner& other = rig.join(requestAt(2000));
    ASSERT_NE(failing.id, k_unspawned_agent_id);
    ASSERT_NE(other.id, k_unspawned_agent_id);
    rig.run(10);
    std::uint64_t const exceptions_before = rig.host.sendPathExceptions();

    rig.faulty.throw_peer = failing.peer;
    rig.faulty.throws_left = -1;
    int released_at = -1;
    int const window = (k_send_failure_release_count + 1) * k_snapshot_period_ticks + 2;
    for (int t = 0; t < window; ++t) {
        // Owed acks: the failing joiner keeps sending reliable payloads.
        failing.sendReliable(encodeChat(ChatMessage{ChatScope::k_all, "x"}));
        rig.link.advance();
        EXPECT_NO_THROW(rig.host.poll()) << "tick " << t;
        EXPECT_NO_THROW(rig.host.tick()) << "tick " << t;
        rig.link.advance();
        for (std::unique_ptr<TestJoiner>& j : rig.joiners) rig.receive(*j);
        if (released_at < 0 && !rig.hasClient(failing.id)) released_at = t;
    }
    EXPECT_GT(rig.faulty.thrown, 0) << "test setup: the decorator never threw";
    EXPECT_GT(rig.host.sendPathExceptions(), exceptions_before);
    EXPECT_GE(released_at, 0) << "the failing joiner was never released";
    EXPECT_EQ(rig.host.joinerCount(), 1u);
    EXPECT_FALSE(rig.hasClient(failing.id));
    EXPECT_TRUE(rig.hasClient(other.id));

    int const parts = other.snapshot_parts;
    rig.run(3 * k_snapshot_period_ticks);
    EXPECT_GT(other.snapshot_parts, parts) << "the other joiner's cadence snapshots keep arriving";
    EXPECT_EQ(std::count(other.players_left.begin(), other.players_left.end(), failing.id), 1)
        << "the other joiner hears the released joiner's k_player_left once";
}

TEST(GameHostHardeningTest, TheOtherJoinerKeepsReceivingSnapshotsWhileOneSendThrows) {
    HardeningRig rig;
    TestJoiner& failing = rig.join(requestAt(-2000));
    TestJoiner& other = rig.join(requestAt(2000));
    ASSERT_NE(failing.id, k_unspawned_agent_id);
    rig.run(10);
    rig.faulty.throw_peer = failing.peer;
    rig.faulty.throws_left = -1;
    for (int period = 0; period < k_send_failure_release_count; ++period) {
        int const parts = other.snapshot_parts;
        rig.run(k_snapshot_period_ticks);
        EXPECT_GT(other.snapshot_parts, parts) << "period " << period;
    }
}

TEST(GameHostHardeningTest, AJoinerWhoseSendThrowsOnceStaysAndResumes) {
    HardeningRig rig;
    TestJoiner& j = rig.join();
    ASSERT_NE(j.id, k_unspawned_agent_id);
    rig.run(10);
    std::uint64_t const exceptions_before = rig.host.sendPathExceptions();
    rig.faulty.throw_peer = j.peer;
    rig.faulty.throws_left = 1;
    rig.run(k_snapshot_period_ticks * (k_send_failure_release_count + 2));
    ASSERT_EQ(rig.faulty.thrown, 1) << "test setup: the decorator threw once";
    EXPECT_EQ(rig.host.sendPathExceptions(), exceptions_before + 1);
    EXPECT_TRUE(rig.hasClient(j.id));
    int const parts = j.snapshot_parts;
    rig.run(2 * k_snapshot_period_ticks);
    EXPECT_GT(j.snapshot_parts, parts) << "its snapshots resume";
}

// --- Send failures and game events ---------------------------------------------------------------

// Firing ticks after which the ego's chaingun (net_test_util's egoInput) is firing rounds.
constexpr int k_chaingun_spin_ticks = 100;

// Every event produced from tick `from_ns` on, as received: present once each, in order.
void expectEventsFrom(std::vector<EventKey> const& produced, std::vector<EventKey> const& received,
                      std::int64_t from_ns) {
    std::vector<EventKey> want;
    for (EventKey const& k : produced) {
        if (std::get<1>(k) >= from_ns) want.push_back(k);
    }
    std::vector<EventKey> got;
    for (EventKey const& k : received) {
        if (std::get<1>(k) >= from_ns) got.push_back(k);
    }
    ASSERT_FALSE(want.empty()) << "test setup: no game events were produced";
    EXPECT_EQ(got.size(), want.size());
    EXPECT_EQ(got, want);
}

TEST(GameHostHardeningTest, AOnceThrowingSnapshotSendLosesNoGameEvents) {
    HardeningRig rig;
    TestJoiner& j = rig.join();
    ASSERT_NE(j.id, k_unspawned_agent_id);
    rig.run(10);
    rig.ego_fires = true;
    rig.run(k_chaingun_spin_ticks);
    std::int64_t const from_ns = toNanos(rig.host.state().tick);
    rig.faulty.throw_peer = j.peer;
    rig.faulty.throw_type = MessageType::k_snapshot_part;
    rig.faulty.throws_left = 1;
    rig.run(4 * k_snapshot_period_ticks);
    ASSERT_EQ(rig.faulty.thrown, 1) << "test setup: one snapshot send threw";
    rig.ego_fires = false;
    rig.run(4 * k_snapshot_period_ticks);  // everything in flight lands
    expectEventsFrom(rig.produced, j.events, from_ns);
}

TEST(GameHostHardeningTest, AfterAMidCadenceHelloAFailedSnapshotSendLosesNoGameEvents) {
    HardeningRig rig;
    TestJoiner& j = rig.join();
    ASSERT_NE(j.id, k_unspawned_agent_id);
    rig.run(static_cast<int>(k_hello_repeat_min_ticks) + 3);
    rig.ego_fires = true;
    rig.run(k_chaingun_spin_ticks + k_snapshot_period_ticks / 2 + 1);
    // A reconnecting client: fresh stream, Hello mid-cadence.
    j.stream.reset(1);
    j.events.clear();
    j.channel->send(encodeHello(k_game_version, 1));
    rig.run(1);
    std::int64_t const from_ns = toNanos(rig.host.state().tick);
    rig.faulty.throw_peer = j.peer;
    rig.faulty.throw_type = MessageType::k_snapshot_part;
    rig.faulty.throws_left = 1;
    rig.run(4 * k_snapshot_period_ticks);
    ASSERT_EQ(rig.faulty.thrown, 1) << "test setup: one snapshot send threw";
    rig.ego_fires = false;
    rig.run(4 * k_snapshot_period_ticks);
    expectEventsFrom(rig.produced, j.events, from_ns);
}

TEST(GameHostHardeningTest, AThrowingWelcomeInTheHeldRequestFlushSparesTheOtherJoiner) {
    HardeningRig rig(k_long_hold_ns);
    rig.host.setRespawnDelay(0.0);
    TestJoiner& a = rig.join(requestAt(-2000));
    TestJoiner& b = rig.join(requestAt(2000));
    ASSERT_NE(a.id, k_unspawned_agent_id);
    ASSERT_NE(b.id, k_unspawned_agent_id);
    a.sendReliable(encodeSuicideRequest());
    b.sendReliable(encodeSuicideRequest());
    rig.run(k_spawn_interval_ticks + 1);
    // Both admitted in the same tick, so both held requests come due in the same tick.
    a.channel->send(encodeSpawnRequest(requestAt(-1000)));
    b.channel->send(encodeSpawnRequest(requestAt(1000)));
    rig.run(1);
    ASSERT_NE(rig.body(a.id), nullptr);
    ASSERT_NE(rig.body(b.id), nullptr);
    PlayerState const a_before = *rig.body(a.id);
    PlayerState const b_before = *rig.body(b.id);
    a.sendReliable(encodeSuicideRequest());
    b.sendReliable(encodeSuicideRequest());
    a.channel->send(encodeSpawnRequest(requestAt(-3000)));
    b.channel->send(encodeSpawnRequest(requestAt(3000)));
    rig.run(1);
    ASSERT_NE(rig.body(a.id), nullptr);
    ASSERT_NE(rig.body(b.id), nullptr);
    ASSERT_TRUE(rig.body(a.id)->spawn.hold_until_release) << "test setup: a died and is held";
    ASSERT_TRUE(rig.body(b.id)->spawn.hold_until_release) << "test setup: b died and is held";
    expectSamePlace(a_before, *rig.body(a.id));
    expectSamePlace(b_before, *rig.body(b.id));

    rig.faulty.throw_peer = a.peer;
    rig.faulty.throw_type = MessageType::k_welcome;
    rig.faulty.throws_left = -1;
    std::uint64_t const exceptions_before = rig.host.sendPathExceptions();
    int const b_welcomes = b.real_welcomes;
    for (int t = 0; t < k_spawn_interval_ticks + 2; ++t) {
        rig.link.advance();
        EXPECT_NO_THROW(rig.host.poll()) << "tick " << t;
        EXPECT_NO_THROW(rig.host.tick()) << "tick " << t;
        rig.link.advance();
        for (std::unique_ptr<TestJoiner>& j : rig.joiners) rig.receive(*j);
    }
    EXPECT_GT(rig.faulty.thrown, 0) << "test setup: a's Welcome send never threw";
    EXPECT_GT(rig.host.sendPathExceptions(), exceptions_before);
    ASSERT_NE(rig.body(b.id), nullptr) << "b's held request applied";
    EXPECT_QUANTITY_EQ(rig.body(b.id)->live.body.position.x, 3000 * mm)
        << "b stands at its held request's spot";
    EXPECT_EQ(b.real_welcomes, b_welcomes + 1);
}

TEST(GameHostHardeningTest, AModeChangeDropsHeldTeamAndSpawnRequests) {
    HardeningRig rig;
    rig.host.setModeRules(rulesFor(ModeKind::k_tdm));
    TestJoiner& j = rig.join(requestAt(0), 1);
    ASSERT_NE(j.id, k_unspawned_agent_id);
    rig.run(k_team_refill_ticks * k_team_request_burst + 1);
    for (int i = 0; i < k_team_request_burst; ++i) {
        j.sendReliable(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 1}));
    }
    rig.run(2);
    constexpr std::int64_t k_held_x = 4321;
    j.sendReliable(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 2}));
    j.channel->send(encodeSpawnRequest(requestAt(k_held_x)));
    rig.run(2);
    ASSERT_EQ(rig.team(j.id), 1) << "test setup: the team request is held";

    // The public mode change: new rules, then the teams reset for them.
    rig.host.setModeRules(rulesFor(ModeKind::k_ctf));
    rig.host.resetTeamsForNewMode();
    std::optional<std::uint8_t> const team_after_change = rig.team(j.id);
    for (int t = 0; t < k_team_refill_ticks + k_spawn_interval_ticks + 5; ++t) {
        rig.step();
        std::optional<SpawnMarkerData> const m = rig.marker(j.id);
        if (m) EXPECT_NE(m->x_mm, k_held_x) << "tick " << t << ": the held spawn applied";
    }
    EXPECT_EQ(rig.team(j.id), team_after_change) << "the held team request applied";
    EXPECT_NE(rig.team(j.id), std::optional<std::uint8_t>{2});
}

// --- Kick delivery -------------------------------------------------------------------------------

TEST(GameHostHardeningTest, AKickArrivesThroughTheReliableStreamAndAsPlainCopies) {
    HardeningRig rig;
    TestJoiner& j = rig.join();
    ASSERT_NE(j.id, k_unspawned_agent_id);
    rig.run(10);
    ASSERT_TRUE(rig.host.kickAgent(j.id));
    rig.run(5);
    EXPECT_FALSE(rig.hasClient(j.id));
    ASSERT_FALSE(j.reliable_refusals.empty()) << "no k_join_refused came through the stream";
    EXPECT_EQ(j.reliable_refusals.front(), JoinRefusalReason::k_kicked);
    ASSERT_FALSE(j.plain_refusals.empty()) << "no plain k_join_refused copy";
    for (JoinRefusalReason r : j.plain_refusals) EXPECT_EQ(r, JoinRefusalReason::k_kicked);
}

TEST(GameHostHardeningTest, AKickBanArrivesThroughTheReliableStreamAndAsPlainCopies) {
    HardeningRig rig;
    TestJoiner& j = rig.join();
    ASSERT_NE(j.id, k_unspawned_agent_id);
    rig.run(10);
    EXPECT_NE(rig.host.kickBan(j.id), GameHost::KickBanResult::k_gone);
    rig.run(5);
    EXPECT_FALSE(rig.hasClient(j.id));
    ASSERT_FALSE(j.reliable_refusals.empty()) << "no k_join_refused came through the stream";
    EXPECT_EQ(j.reliable_refusals.front(), JoinRefusalReason::k_kicked);
    ASSERT_FALSE(j.plain_refusals.empty()) << "no plain k_join_refused copy";
    for (JoinRefusalReason r : j.plain_refusals) EXPECT_EQ(r, JoinRefusalReason::k_kicked);
}

// --- Smoke ---------------------------------------------------------------------------------------

// A joiner whose first real Welcome is lost re-sends its identical request through its reliable
// stream after 300 ms and is welcomed with the same id, its body's hold not restarted.
TEST(GameHostHardeningTest, SmokeALostWelcomeIsRecoveredByRepeatingTheRequest) {
    HardeningRig rig(k_long_hold_ns);
    rig.faulty.drop_first_real_welcome = true;
    auto owned = std::make_unique<TestJoiner>();
    TestJoiner& j = *owned;
    j.channel = &rig.link.client(0);
    j.peer = rig.link.peerOf(0);
    j.silent = true;  // the test sends the requests itself
    rig.joiners.push_back(std::move(owned));
    j.channel->send(encodeHello());
    rig.run(5);
    SpawnRequestData const request = requestAt(1000);
    j.sendReliable(encodeSpawnRequest(request));
    j.silent = false;

    int const wait_ticks = static_cast<int>(300'000'000 / k_physics_tick_ns);
    std::uint64_t body_id = k_unspawned_agent_id;
    for (int t = 0; t < wait_ticks; ++t) {
        rig.step();
        if (body_id == k_unspawned_agent_id && rig.host.state().agents.size() == 2) {
            body_id = rig.host.state().agents.back().spawn.agent_id;
        }
    }
    ASSERT_EQ(rig.faulty.dropped_welcomes, 1) << "test setup: the first real Welcome was dropped";
    ASSERT_EQ(j.id, k_unspawned_agent_id) << "test setup: no real Welcome arrived";
    ASSERT_NE(body_id, k_unspawned_agent_id) << "test setup: the body was spawned";
    ASSERT_NE(rig.body(body_id), nullptr);
    auto const hold_before = rig.body(body_id)->live.vitals.spawn_hold_remaining_ns;

    j.sendReliable(encodeSpawnRequest(request));
    for (int t = 0; t < 10 && j.id == k_unspawned_agent_id; ++t) rig.step();
    EXPECT_EQ(j.id, body_id) << "a Welcome for the same id";
    ASSERT_NE(rig.body(body_id), nullptr);
    EXPECT_LT(rig.body(body_id)->live.vitals.spawn_hold_remaining_ns, hold_before)
        << "the hold was not restarted";
}

}  // namespace
}  // namespace unbound
