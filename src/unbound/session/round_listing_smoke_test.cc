/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// A joined client, built from the session's own parts, against a GameHost: the rounds in flight
// before it came, through its first spawn, and after its uplink stalled until the host dropped
// events for it.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "src/unbound/client/game_client.hpp"
#include "src/unbound/client/remote_projectile_reconstructor.hpp"
#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/net/round_listing.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/session/joiner_link.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/testing/snapshot_receiver.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/remote_round.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

constexpr std::uint64_t k_shooter = 100;
constexpr std::uint64_t k_absent_owner = 99;

using Positions = std::map<std::uint64_t, Vec3Point<ExactLength>>;

/// \brief The chaingun held down, aimed at (`x_mm`, 0, `z_mm`).
PlayerInputState firingAt(std::int64_t x_mm, std::int64_t z_mm) {
    PlayerInputState in;
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;
    in.controls.aim_target =
        Vec3Point<ExactLength>{exactLengthFromMm(x_mm), 0 * mm, exactLengthFromMm(z_mm)};
    return in;
}

/// \brief Two discs of an absent agent high up, on their way to meet `ticks` ticks from now: their
///   end no client foresees, since it flies each round by itself.
// ISSUE 26-12-24-07 Two test helpers exist twice
void addMeetingDiscs(WorldState& w, std::int64_t ticks) {
    constexpr std::int64_t k_speed_mm_s = 10'000;
    std::int64_t const reach_mm = k_speed_mm_s * ticks * k_physics_tick_ns / 1'000'000'000;
    for (std::int64_t const side : {-1, 1}) {
        ProjectileState p;
        p.spawn.id = (k_absent_owner << 32) | w.projectiles.size();
        p.spawn.owner = k_absent_owner;
        p.spawn.weapon = weapon::WeaponType::k_disc_launcher_m;
        p.spawn.origin = Vec3Point<ExactLength>{(side * reach_mm - 300'000) * mm, 0 * mm,
                                                (400'000 + 1'000 * ticks) * mm};
        p.live.position = p.spawn.origin;
        p.live.prev_position = p.spawn.origin;
        p.live.velocity = Vec3<ExactSpeed>{-side * k_speed_mm_s * mm / s, 0 * mm / s, 0 * mm / s};
        w.projectiles.push_back(p);
    }
}

/// \brief The host and one client over a loopback link; the client's world runs at the host's tick.
struct Session {
    GameMap map = makeFlatMap();
    LoopbackLink link;
    std::unique_ptr<GameHost> host;
    MovementConstraint constraint;

    ReliableStream stream{joinedClientReliableConfig()};
    TestSnapshotReceiver receiver;
    RemoteProjectileReconstructor rounds{k_unspawned_agent_id};
    std::unique_ptr<GameClient> game;
    std::uint64_t id = k_unspawned_agent_id;
    bool wants_body = false;
    /// Whether anything it sends leaves it.
    bool uplink = true;
    int listings = 0;
    int listing_ended = 0;
    std::int64_t now_ticks = 0;

    Session() {
        WorldState world;
        world.agents = {makeAgent(-60'000.0, 0.0, k_ego_agent_id), makeAgent(0.0, 0.0, k_shooter)};
        for (std::int64_t ticks = 200; ticks < 500; ticks += 10) addMeetingDiscs(world, ticks);
        host = std::make_unique<GameHost>(
            map, world, &link.server(),
            [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    }

    void send(std::vector<std::byte> dg) {
        if (uplink) link.client().send(std::move(dg));
    }

    void endInPrediction(std::uint64_t round, TickPoint tick) {
        if (game) game->endRound(round, tick);
    }

    void takeWelcome(std::vector<std::byte> const& dg) {
        std::uint64_t const agent = decodeWelcomeAgentId(dg);
        if (agent == k_unspawned_agent_id) return;
        if (id == k_unspawned_agent_id) rounds.setLocalAgent(agent);
        id = agent;
        game = std::make_unique<GameClient>(map, id, decodeWelcomeWorld(dg), 128);
        game->setRemoteRoundSource(RemoteRoundSource::k_feed);
        rounds.relist();
        // The Welcome's world is the one before the host's newest tick.
        while (game->state().tick < host->state().tick) (void)game->predict(PlayerInputState{});
    }

    void take(std::vector<std::byte> const& dg) {
        switch (messageType(dg)) {
            case MessageType::k_welcome:
                takeWelcome(dg);
                break;
            case MessageType::k_game_events: {
                std::vector<NetGameEvent> const events = decodeGameEvents(dg);
                rounds.ingest(events, constraint);
                for (NetGameEvent const& e : events) {
                    bool const end =
                        e.kind == NetEventKind::k_explosion || e.kind == NetEventKind::k_despawn;
                    if (end && isAgentMintedProjectileId(e.projectile_id)) {
                        endInPrediction(e.projectile_id, e.tick);
                    }
                }
                break;
            }
            case MessageType::k_round_listing: {
                RoundListing const listing = decodeRoundListing(dg);
                ++listings;
                for (std::uint64_t const ended :
                     rounds.adoptListing(listing.rounds, listing.tick)) {
                    ++listing_ended;
                    endInPrediction(ended, listing.tick);
                }
                break;
            }
            default:
                break;
        }
        std::optional<ReceivedSnapshot> const got = receiver.receive(dg);
        if (got && game) {
            game->applySnapshot(got->world,
                                hasSection(got->sections, SnapshotSections::k_projectiles),
                                got->actions_received);
        }
    }

    void sendAll() {
        if (game) {
            PredictedTick const predicted = game->predict(PlayerInputState{});
            for (FedRoundContact const& c : predicted.fed_round_contacts) {
                rounds.notePredictedContact(c.projectile_id, c.tick, c.position,
                                            c.kind == FedRoundContactKind::k_near);
            }
            send(encodeInputs({predicted.controls}, predicted.actions));
        } else if (wants_body && now_ticks % 30 == 0) {
            send(encodeSpawnRequest(
                SpawnRequestData{defaultLoadout(suit::SuitType::k_light), -40'000, 0}));
        } else {
            send(encodePing(0));
        }
    }

    void receiveAll() {
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : link.client().receive()) stream.unwrap(std::move(dg), &inner);
        for (std::vector<std::byte> const& dg : inner) take(dg);
        for (std::int64_t const tick : receiver.takeAcks())
            send(encodeInputs({}, {}, host->mapGeneration(), {.snapshot_tick_ns = tick}));
        for (auto& out : stream.drainOutgoing(++now_ticks)) send(std::move(out));
    }

    void step() {
        sendAll();
        link.advance();
        host->poll();
        host->tick();
        link.advance();
        receiveAll();
        WorldState const& world = game ? game->state() : host->state();
        rounds.step(world.tick, map, constraint, world.deployables, world.agents);
        if (game) game->addRemoteRounds(rounds.newRounds());
    }
    void run(int ticks) {
        for (int t = 0; t < ticks; ++t) step();
    }

    /// \brief The host's rounds that this client rebuilds from events.
    [[nodiscard]] Positions onHost() const {
        Positions out;
        for (ProjectileState const& p : host->state().projectiles) {
            if (isReconstructedRound(p, id)) out.emplace(p.spawn.id, p.live.position);
        }
        return out;
    }
    [[nodiscard]] Positions onClient() const {
        Positions out;
        for (ProjectileState const& p : rounds.projectiles()) {
            if (!p.live.should_despawn) out.emplace(p.spawn.id, p.live.position);
        }
        return out;
    }
};

std::set<std::uint64_t> idsMissingIn(Positions const& in, Positions const& from) {
    std::set<std::uint64_t> out;
    for (auto const& [id, at] : from) {
        if (!in.contains(id)) out.insert(id);
    }
    return out;
}

void expectTheHostsRounds(Session const& s) {
    Positions const host = s.onHost();
    Positions const client = s.onClient();
    EXPECT_TRUE(idsMissingIn(client, host).empty()) << "the client lacks rounds";
    EXPECT_TRUE(idsMissingIn(host, client).empty()) << "the client holds ended rounds";
    for (auto const& [id, at] : host) {
        auto const found = client.find(id);
        if (found == client.end()) continue;
        SCOPED_TRACE(::testing::Message() << "round " << id);
        EXPECT_QUANTITY_EQ(found->second.x, at.x);
        EXPECT_QUANTITY_EQ(found->second.y, at.y);
        EXPECT_QUANTITY_EQ(found->second.z, at.z);
    }
}

TEST(RoundListingSmokeTest, AClientHoldsTheHostsRoundsAfterJoiningSpawningAndLosingEvents) {
    Session s;
    s.host->setBotInput(k_shooter, firingAt(120'000, 70'000));
    s.run(100);

    // It joins without a body.
    ASSERT_GE(s.onHost().size(), 5U) << "test setup: hardly a round in flight";
    s.link.client().send(encodeHello());
    s.step();
    ASSERT_EQ(s.listings, 1);
    ASSERT_GE(s.onHost().size(), 5U);
    expectTheHostsRounds(s);
    s.run(20);
    expectTheHostsRounds(s);

    // It spawns: what it saw flies on.
    Positions const before = s.onClient();
    s.wants_body = true;
    for (int t = 0; t < 60 && !s.game; ++t) s.step();
    ASSERT_TRUE(s.game != nullptr) << "test setup: never spawned";
    s.run(2);
    EXPECT_EQ(s.listings, 1);
    Positions const after = s.onClient();
    EXPECT_TRUE(
        std::ranges::any_of(before, [&](auto const& r) { return after.contains(r.first); }));
    expectTheHostsRounds(s);

    // Its uplink stalls, and the filled outbox costs it events.
    s.uplink = false;
    std::uint64_t const shed = s.host->gameEventBatchesShed();
    for (int t = 0; t < k_client_timeout_ticks / 2 && s.host->gameEventBatchesShed() == shed; ++t) {
        for (int line = 0; line < 6; ++line) s.host->postLocalChat(ChatScope::k_all, "filler");
        s.step();
    }
    ASSERT_GT(s.host->gameEventBatchesShed(), shed) << "test setup: no event was lost";
    s.run(50);
    ASSERT_FALSE(idsMissingIn(s.onClient(), s.onHost()).empty()) << "test setup: no fire was lost";
    ASSERT_FALSE(idsMissingIn(s.onHost(), s.onClient()).empty()) << "test setup: no end was lost";
    ASSERT_EQ(s.listings, 1);

    s.uplink = true;
    s.run(k_action_late_window_ticks + 5);
    ASSERT_EQ(s.host->joinerCount(), 1U) << "test setup: released";
    EXPECT_EQ(s.listings, 2);
    EXPECT_GT(s.listing_ended, 0);
    expectTheHostsRounds(s);
    s.host->setBotInput(k_shooter, PlayerInputState{});
    s.run(60);
    expectTheHostsRounds(s);
    std::set<std::uint64_t> live;
    for (ProjectileState const& p : s.host->state().projectiles) live.insert(p.spawn.id);
    for (ProjectileState const& p : s.game->state().projectiles) {
        EXPECT_TRUE(live.contains(p.spawn.id)) << "round " << p.spawn.id << " has ended";
    }
    EXPECT_EQ(s.listings, 2);
}

}  // namespace
}  // namespace unbound
