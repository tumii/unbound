/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// When GameHost sends a joiner the rounds in flight, and which ones (the class's "Round listing").
// Driven by raw datagrams over a LoopbackLink.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <iterator>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/fragment.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/net/round_listing.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/game_version.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/remote_round.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;

/// The owner of the rounds that belong to no agent of the world.
constexpr std::uint64_t k_absent_owner = 99;
constexpr std::uint64_t k_bot = 100;
constexpr std::int64_t k_window = k_action_late_window_ticks;

/// \brief A disc on its way along x in the plane of the clamped map.
ProjectileState disc(std::uint64_t id, std::uint64_t owner, std::int64_t x_mm, std::int64_t z_mm) {
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.owner = owner;
    p.spawn.weapon = weapon::WeaponType::k_disc_launcher_m;
    p.spawn.origin = Vec3Point<ExactLength>{x_mm * mm, 0 * mm, z_mm * mm};
    p.live.position = p.spawn.origin;
    p.live.prev_position = p.spawn.origin;
    p.live.velocity = Vec3<ExactSpeed>{10'000 * mm / s, 0 * mm / s, 0 * mm / s};
    return p;
}

/// \brief The host's agent, a bot, and high discs: two of an absent agent, a turret's, a flag round
///   and, with `joiner`, one of that agent.
WorldState skyOfDiscs(std::optional<std::uint64_t> joiner = std::nullopt) {
    constexpr std::int64_t k_high_mm = 400'000;
    WorldState w;
    w.agents = {makeAgent(0.0, 0.0, k_ego_agent_id), makeAgent(20'000.0, 0.0, k_bot)};
    w.projectiles = {disc((k_absent_owner << 32) | 1, k_absent_owner, 10'000, k_high_mm),
                     disc(game::deployableProjectileId(5, 0), k_bot, 20'000, k_high_mm),
                     disc(flagProjectileId(0, 1), k_absent_owner, 30'000, k_high_mm),
                     disc((k_absent_owner << 32) | 2, k_absent_owner, 40'000, k_high_mm)};
    if (joiner) w.projectiles.push_back(disc((*joiner << 32) | 1, *joiner, 50'000, k_high_mm));
    return w;
}

/// \brief The bot's chaingun held down, aimed over the ground so its rounds fly on.
PlayerInputState firingUp() {
    PlayerInputState in;
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;
    in.controls.aim_target = Vec3Point<ExactLength>{120'000 * mm, 0 * mm, 60'000 * mm};
    return in;
}

/// \brief A message as it came off a joiner's stream, `step` being the host tick it came in.
struct Arrival {
    std::int64_t step = 0;
    Bytes bytes;
};

struct Client {
    Channel* channel = nullptr;
    ReliableStream stream{};
    /// Whether it asks for a body.
    bool wants_body = false;
    /// Whether it answers: acks and everything else on its stream.
    bool answers = true;
    std::uint64_t id = k_unspawned_agent_id;
    std::vector<Arrival> got{};

    [[nodiscard]] std::vector<Arrival> ofType(MessageType type, std::int64_t from_step = 0) const {
        std::vector<Arrival> out;
        for (Arrival const& a : got) {
            if (a.step >= from_step && messageType(a.bytes) == type) out.push_back(a);
        }
        return out;
    }
    [[nodiscard]] std::vector<Arrival> listings(std::int64_t from_step = 0) const {
        return ofType(MessageType::k_round_listing, from_step);
    }
};

struct Rig {
    LoopbackLink link;
    GameHost host;
    std::deque<Client> clients;
    /// Host ticks run so far; the number of the running one while a message arrives.
    std::int64_t steps = 0;
    /// The last tick that shed events for a joiner.
    std::int64_t last_shed = -1;

    explicit Rig(WorldState initial)
        : host(
              makeFlatMap(), std::move(initial), &link.server(),
              [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5) {}

    Client& connect(bool wants_body = false) {
        Channel* channel = clients.empty() ? &link.client() : &link.addClient();
        clients.push_back(Client{.channel = channel, .wants_body = wants_body});
        channel->send(encodeHello());
        return clients.back();
    }

    /// \brief Hellos again with `nonce`, a restart of the stream when it is a new one.
    void helloAgain(Client& c, std::uint32_t nonce) {
        run(static_cast<int>(k_hello_repeat_min_ticks) + 1);
        if (nonce != c.stream.epoch()) c.stream.reset(nonce);
        c.channel->send(encodeHello(k_game_version, nonce));
    }

    void receive(Client& c) {
        std::vector<Bytes> inner;
        for (auto& [from, dg] : c.channel->receive()) c.stream.unwrap(std::move(dg), &inner);
        for (Bytes& dg : inner) {
            if (messageType(dg) == MessageType::k_welcome) {
                c.id = decodeWelcomeAgentId(dg);
                if (c.wants_body && c.id == k_unspawned_agent_id) {
                    c.channel->send(encodeSpawnRequest(
                        SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 40'000, 0}));
                }
            }
            c.got.push_back({steps, std::move(dg)});
        }
        for (Bytes& out : c.stream.drainOutgoing(steps)) {
            if (c.answers) c.channel->send(std::move(out));
        }
        c.channel->send(encodePing(0));
    }

    void step() {
        link.advance();
        host.poll();
        std::uint64_t const shed = host.gameEventBatchesShed();
        ++steps;
        host.tick();
        if (host.gameEventBatchesShed() > shed) last_shed = steps;
        link.advance();
        for (Client& c : clients) receive(c);
    }
    void run(int n) {
        for (int i = 0; i < n; ++i) step();
    }

    /// \brief Stops `c`'s answers and chats until the host sheds events for it.
    /// \pre `c` has a body and the bot fires.
    void stallUntilShed(Client& c) {
        c.answers = false;
        for (int t = 0; t < k_client_timeout_ticks / 2 && last_shed < 0; ++t) {
            for (int line = 0; line < 6; ++line) host.postLocalChat(ChatScope::k_all, "filler");
            step();
        }
        ASSERT_GE(last_shed, 0) << "test setup: the outbox never filled";
    }
};

/// \brief `dg` lists exactly the rounds a client seen as `viewer` rebuilds, of the host's world
/// now.
void expectListsTheHostsRounds(GameHost const& host, Bytes const& dg, std::uint64_t viewer) {
    RoundListing want{.map_generation = host.mapGeneration(), .tick = host.state().tick};
    std::ranges::copy_if(host.state().projectiles, std::back_inserter(want.rounds),
                         [&](ProjectileState const& p) { return isReconstructedRound(p, viewer); });
    RoundListing const got = decodeRoundListing(dg);
    EXPECT_EQ(got.map_generation, want.map_generation);
    EXPECT_EQ(got.tick, want.tick);
    EXPECT_EQ(got.rounds.size(), want.rounds.size());
    EXPECT_TRUE(dg == encodeRoundListing(want));
}

std::size_t hiccupLines(Client const& c) {
    std::vector<Arrival> const lines = c.ofType(MessageType::k_chat_line);
    return static_cast<std::size_t>(std::ranges::count_if(lines, [](Arrival const& a) {
        return decodeChatLine(a.bytes).text == k_network_hiccup_line;
    }));
}

// --- (a) a Hello that restarts the stream ------------------------------------------------------

TEST(RoundListingHostTest, AJoinerGetsOneListOfTheRoundsInFlightInTheTickAfterItsHello) {
    Rig rig(skyOfDiscs());
    rig.run(20);
    Client& c = rig.connect();
    rig.step();
    ASSERT_EQ(c.listings().size(), 1U);
    ASSERT_EQ(decodeRoundListing(c.listings()[0].bytes).rounds.size(), 3U)
        << "the absent agent's two and the turret's";
    expectListsTheHostsRounds(rig.host, c.listings()[0].bytes, k_unspawned_agent_id);
    rig.run(150);
    EXPECT_EQ(c.listings().size(), 1U);
}

TEST(RoundListingHostTest, WithNoRoundInFlightTheListIsEmptyAndSentAllTheSame) {
    WorldState quiet;
    quiet.agents = {makeAgent(0.0, 0.0, k_ego_agent_id)};
    Rig rig(quiet);
    Client& c = rig.connect();
    rig.run(3);
    ASSERT_EQ(c.listings().size(), 1U);
    EXPECT_TRUE(decodeRoundListing(c.listings()[0].bytes).rounds.empty());
}

// The joiner reads every event of the list's tick before the list.
TEST(RoundListingHostTest, TheListFollowsTheEventsOfItsTick) {
    Rig rig(skyOfDiscs());
    rig.host.setBotInput(k_bot, firingUp());
    int checked = 0;
    for (int joiner = 0; joiner < 30 && checked == 0; ++joiner) {
        rig.run(7);
        Client& c = rig.connect();
        rig.step();
        ASSERT_EQ(c.listings().size(), 1U);
        if (toNetEvents(rig.host.events()).empty()) continue;
        ++checked;
        bool listed = false;
        std::size_t batches = 0;
        for (Arrival const& a : c.got) {
            listed = listed || messageType(a.bytes) == MessageType::k_round_listing;
            if (messageType(a.bytes) != MessageType::k_game_events) continue;
            ++batches;
            EXPECT_FALSE(listed) << "events after the list of their tick";
        }
        EXPECT_GT(batches, 0U);
    }
    EXPECT_GT(checked, 0) << "test setup: no joiner came in a tick with events";
}

TEST(RoundListingHostTest, AReconnectGetsAListWithoutItsOwnRoundsAndARepeatedHelloNone) {
    Rig rig(skyOfDiscs());
    Client& c = rig.connect(/*wants_body=*/true);
    rig.run(10);
    ASSERT_NE(c.id, k_unspawned_agent_id) << "test setup: never spawned";
    rig.host.changeMap("flat", makeFlatMap(), skyOfDiscs(c.id));
    rig.run(3);
    ASSERT_NE(c.id, k_unspawned_agent_id);
    ASSERT_TRUE(std::ranges::any_of(rig.host.state().projectiles, [&](ProjectileState const& p) {
        return p.spawn.owner == c.id;
    })) << "test setup: no own round in flight";

    rig.helloAgain(c, 7);
    std::int64_t const from = rig.steps + 1;
    rig.step();
    ASSERT_EQ(c.listings(from).size(), 1U);
    ASSERT_FALSE(decodeRoundListing(c.listings(from)[0].bytes).rounds.empty());
    expectListsTheHostsRounds(rig.host, c.listings(from)[0].bytes, c.id);

    rig.helloAgain(c, 7);
    std::int64_t const repeated = rig.steps + 1;
    rig.run(60);
    ASSERT_FALSE(c.ofType(MessageType::k_welcome, repeated).empty())
        << "test setup: the repeated Hello was not answered";
    EXPECT_TRUE(c.listings(repeated).empty());
}

// --- (b) a delayed joiner turning live ---------------------------------------------------------

/// \brief A live team match shown to its spectators a minute late.
void delayTheMatch(GameHost& host) {
    ModeRules rules = rulesFor(ModeKind::k_tdm);
    rules.warmup_s = 0;
    host.setModeRules(rules);
    host.setSpectatorDelay(60);
}

TEST(RoundListingHostTest, ADelayedJoinerGetsNoListUntilItTurnsLive) {
    Rig rig(skyOfDiscs());
    delayTheMatch(rig.host);
    Client& c = rig.connect();
    rig.run(10);
    rig.helloAgain(c, 7);
    rig.run(40);
    ASSERT_FALSE(c.ofType(MessageType::k_delay_state).empty()) << "test setup: not delayed";
    ASSERT_TRUE(c.listings().empty());

    std::int64_t const from = rig.steps + 1;
    c.stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 1}));
    for (int t = 0; t < 200 && c.ofType(MessageType::k_welcome, from).empty(); ++t) rig.step();
    ASSERT_EQ(c.ofType(MessageType::k_welcome, from).size(), 1U) << "test setup: never live";
    ASSERT_EQ(c.listings().size(), 1U) << "in the tick that turns it live";
    ASSERT_FALSE(decodeRoundListing(c.listings()[0].bytes).rounds.empty());
    expectListsTheHostsRounds(rig.host, c.listings()[0].bytes, k_unspawned_agent_id);
    // The world the list is about comes first.
    for (Arrival const& a : c.got) {
        if (messageType(a.bytes) == MessageType::k_welcome && a.step >= from) break;
        EXPECT_NE(messageType(a.bytes), MessageType::k_round_listing);
    }
    rig.run(60);
    EXPECT_EQ(c.listings().size(), 1U);
}

// --- (c) lost events ---------------------------------------------------------------------------

/// \brief A host whose bot fires on and a joiner with a body whose first list has come.
struct LossRig : Rig {
    Client& c;
    std::int64_t from = 0;

    LossRig() : Rig(skyOfDiscs()), c(connect(/*wants_body=*/true)) {
        run(20);
        EXPECT_NE(c.id, k_unspawned_agent_id) << "test setup: never spawned";
        EXPECT_EQ(c.listings().size(), 1U);
        host.setBotInput(k_bot, firingUp());
        run(30);
        EXPECT_FALSE(host.state().projectiles.empty());
        from = steps + 1;
    }
};

TEST(RoundListingHostTest, LostEventsOweOneListTheLateWindowAfterTheLastLoss) {
    LossRig rig;
    ASSERT_NO_FATAL_FAILURE(rig.stallUntilShed(rig.c));
    std::int64_t const first_shed = rig.last_shed;
    rig.run(60);
    ASSERT_GT(rig.last_shed, first_shed + k_window) << "test setup: too few ticks with events";
    EXPECT_TRUE(rig.c.listings(rig.from).empty()) << "a list while events are still lost";

    rig.c.answers = true;
    std::int64_t const recovering = rig.steps;
    while (rig.steps < rig.last_shed + k_window - 1) rig.step();
    ASSERT_LT(rig.last_shed, recovering + 3) << "test setup: the outbox did not recover";
    EXPECT_TRUE(rig.c.listings(rig.from).empty()) << "a list inside the late window";
    rig.step();
    ASSERT_EQ(rig.steps, rig.last_shed + k_window);
    ASSERT_EQ(rig.c.listings(rig.from).size(), 1U);
    expectListsTheHostsRounds(rig.host, rig.c.listings(rig.from)[0].bytes, rig.c.id);
    rig.run(100);
    EXPECT_EQ(rig.c.listings(rig.from).size(), 1U);

    EXPECT_EQ(rig.host.reliableSendsRefused(), 0U);
    EXPECT_EQ(rig.host.reliableRestates(), 0U);
    EXPECT_EQ(hiccupLines(rig.c), 0U);
}

TEST(RoundListingHostTest, AnOwedListWaitsForRoomInTheOutbox) {
    LossRig rig;
    ASSERT_NO_FATAL_FAILURE(rig.stallUntilShed(rig.c));
    rig.host.setBotInput(k_bot, PlayerInputState{});
    rig.run(100);
    ASSERT_GT(rig.steps, rig.last_shed + 2 * k_window) << "test setup: still events";
    EXPECT_TRUE(rig.c.listings(rig.from).empty()) << "a list into a full outbox";
    rig.c.answers = true;
    rig.run(3);
    EXPECT_EQ(rig.c.listings(rig.from).size(), 1U);
}

TEST(RoundListingHostTest, AHelloWhileAListIsOwedMakesOneListOfBoth) {
    LossRig rig;
    ASSERT_NO_FATAL_FAILURE(rig.stallUntilShed(rig.c));
    rig.c.answers = true;
    rig.c.stream.reset(7);
    rig.c.channel->send(encodeHello(k_game_version, 7));
    rig.run(100);
    EXPECT_EQ(rig.c.listings(rig.from).size(), 1U);
}

TEST(RoundListingHostTest, AMapChangeDropsAnOwedList) {
    LossRig rig;
    ASSERT_NO_FATAL_FAILURE(rig.stallUntilShed(rig.c));
    rig.host.setBotInput(k_bot, PlayerInputState{});
    rig.host.changeMap("flat", makeFlatMap(), skyOfDiscs());
    std::int64_t const last_loss = rig.last_shed;
    rig.c.answers = true;
    rig.run(100);
    ASSERT_FALSE(rig.c.ofType(MessageType::k_welcome, rig.from).empty()) << "test setup";
    ASSERT_EQ(rig.last_shed, last_loss) << "test setup: events lost on the new map too";
    EXPECT_TRUE(rig.c.listings(rig.from).empty());
}

TEST(RoundListingHostTest, ASwitchToDelayedDropsAnOwedList) {
    Rig rig(skyOfDiscs());
    delayTheMatch(rig.host);
    Client& c = rig.connect(/*wants_body=*/true);
    c.stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 1}));
    for (int t = 0; t < 200 && c.id == k_unspawned_agent_id; ++t) rig.step();
    ASSERT_NE(c.id, k_unspawned_agent_id) << "test setup: never spawned";
    rig.host.setBotInput(k_bot, firingUp());
    rig.run(30);
    std::int64_t const from = rig.steps + 1;
    ASSERT_NO_FATAL_FAILURE(rig.stallUntilShed(c));
    ASSERT_TRUE(rig.host.forceSpectate(c.id));
    ASSERT_TRUE(rig.host.spectatorDelayed(c.id)) << "test setup";
    c.answers = true;
    rig.run(100);
    EXPECT_TRUE(c.listings(from).empty());
}

// --- what else a list never does ---------------------------------------------------------------

TEST(RoundListingHostTest, AListNeverReachesTheRecordFeed) {
    Rig rig(skyOfDiscs());
    rig.host.setRecordFeed(true);
    Client& c = rig.connect();
    rig.run(10);
    ASSERT_EQ(c.listings().size(), 1U);
    std::vector<Bytes> const feed = rig.host.takeRecordFeed();
    ASSERT_FALSE(feed.empty());
    EXPECT_TRUE(std::ranges::none_of(
        feed, [](Bytes const& dg) { return messageType(dg) == MessageType::k_round_listing; }));
}

TEST(RoundListingHostTest, AListTooLongForAMessageIsLeftOutWithoutARefusal) {
    WorldState crowded;
    crowded.agents = {makeAgent(0.0, 0.0, k_ego_agent_id)};
    for (std::int64_t i = 0; i < 2'000; ++i) {
        crowded.projectiles.push_back(disc((k_absent_owner << 32) | static_cast<std::uint64_t>(i),
                                           k_absent_owner, 2'000 * (i % 400) - 500'000,
                                           400'000 + 5'000 * (i / 400)));
    }
    Rig rig(crowded);
    Client& c = rig.connect();
    rig.run(20);
    RoundListing const all{.tick = rig.host.state().tick, .rounds = rig.host.state().projectiles};
    ASSERT_GT(encodeRoundListing(all).size(), k_max_message_bytes) << "test setup: it would fit";
    EXPECT_TRUE(c.listings().empty());
    EXPECT_FALSE(c.ofType(MessageType::k_snapshot_part).empty()) << "it is served as usual";
    EXPECT_EQ(rig.host.reliableSendsRefused(), 0U);
    EXPECT_EQ(rig.host.sendPathExceptions(), 0U);
    EXPECT_EQ(hiccupLines(c), 0U);
}

TEST(RoundListingHostTest, AListThatWasTooLongIsNotSentOnceItWouldFit) {
    WorldState crowded = skyOfDiscs();
    for (std::int64_t i = 0; i < 2'000; ++i) {
        // Falling, so the ground ends them soon after the joiner's Hello.
        ProjectileState p =
            disc((k_absent_owner << 32) | static_cast<std::uint64_t>(100 + i), k_absent_owner,
                 40'000 + 2'000 * (i % 400), 20'000 + 5'000 * (i / 400));
        p.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -20'000 * mm / s};
        crowded.projectiles.push_back(p);
    }
    Rig rig(crowded);
    Client& c = rig.connect();
    auto const fits = [&] {
        RoundListing const all{.tick = rig.host.state().tick,
                               .rounds = rig.host.state().projectiles};
        return encodeRoundListing(all).size() <= k_max_message_bytes;
    };
    rig.run(5);
    ASSERT_FALSE(fits()) << "test setup: it fits at the Hello";
    for (int t = 0; t < 1'000 && !fits(); ++t) rig.step();
    ASSERT_TRUE(fits()) << "test setup: the rounds never ended";
    rig.run(60);
    ASSERT_FALSE(rig.host.state().projectiles.empty()) << "test setup: nothing left to list";
    ASSERT_LT(rig.last_shed, 0) << "test setup: lost events owe a list of their own";
    EXPECT_TRUE(c.listings().empty());
}

}  // namespace
}  // namespace unbound
