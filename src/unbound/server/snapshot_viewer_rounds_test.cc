/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Which rounds and explosions a joined client is sent (GameHost, "Snapshots"): every snapshot of
// firing joiners, checked against the host's own history of its world.
#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/client/game_client.hpp"
#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/fragment.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/net/snapshot_baselines.hpp"
#include "src/unbound/physics/flag_step.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_groups.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/testing/sent_world.hpp"
#include "src/unbound/testing/snapshot_receiver.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/protector.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/remote_round.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

constexpr int k_period = 5;
/// The owner of the rounds that belong to no agent of the world.
constexpr std::uint64_t k_absent_owner = 99;

Vec3Point<ExactLength> pointAt(std::int64_t x_mm, std::int64_t z_mm) {
    return Vec3Point<ExactLength>{x_mm * mm, 0 * mm, z_mm * mm};
}

/// \brief Fires the chaingun at `target` in the bursts of egoInput, standing still.
PlayerInputState firingAt(Vec3Point<ExactLength> target, int t) {
    PlayerInputState in;
    in.controls.fire_held = egoInput(t).controls.fire_held;
    in.controls.aim_target = target;
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    return in;
}

Vec3Point<ExactLength> const k_sky = pointAt(0, 90'000);

/// \brief What the checked snapshots of one joiner covered.
struct Seen {
    int snapshots = 0;
    int deltas = 0;
    int without_body = 0;
    int own = 0;             ///< it carried an own round
    int own_while_dead = 0;  ///< the same, its agent not in the host's world
    int turret = 0;
    int flag = 0;
    int others = 0;      ///< the host's world held a round of another agent
    int explosions = 0;  ///< the host's world held an explosion
};

/// \brief A joined client over one client endpoint, playing like the real one: it predicts with
///   RemoteRoundSource::k_feed, applies and acks every complete snapshot.
struct Player {
    Channel* link = nullptr;
    /// Whether it asks for a body.
    bool plays = true;
    /// How far its prediction runs ahead of the host.
    int lead_ticks = 0;
    std::int64_t spawn_x_mm = 0;

    ReliableStream stream{};
    TestSnapshotReceiver receiver{};
    std::optional<std::uint64_t> id{};
    bool welcomed = false;
    std::unique_ptr<GameClient> game{};
    Seen seen{};
    std::int64_t applied_ns = -1;
};

/// \brief A host on a loopback link and its state after every tick.
struct Match {
    GameMap map = makeFlatMap();
    LoopbackLink link;
    std::unique_ptr<GameHost> host;
    std::map<std::int64_t, WorldState> history;
    int t = 0;

    explicit Match(WorldState const& initial, LinkConditions const& conditions = {})
        : link(conditions) {
        host = std::make_unique<GameHost>(
            map, initial, &link.server(),
            [](Loadout const&, double x, double z) { return makeAgent(x, z, 0); }, 256, k_period);
    }
};

void countCoverage(Seen& seen, WorldState const& sent, WorldState const& truth,
                   std::optional<std::uint64_t> id) {
    bool const present = id && hasAgent(truth, *id);
    bool own = false;
    bool turret = false;
    bool flag = false;
    for (ProjectileState const& p : sent.projectiles) {
        own = own || isAgentMintedProjectileId(p.spawn.id);
        turret = turret || (p.spawn.id & game::k_deployable_projectile_id_flag) != 0;
        flag = flag || (p.spawn.id & k_flag_projectile_id_flag) != 0;
    }
    ++seen.snapshots;
    seen.without_body += present ? 0 : 1;
    seen.own += own ? 1 : 0;
    seen.own_while_dead += own && !present ? 1 : 0;
    seen.turret += turret ? 1 : 0;
    seen.flag += flag ? 1 : 0;
    seen.explosions += truth.explosions.empty() ? 0 : 1;
    seen.others +=
        std::ranges::any_of(truth.projectiles,
                            [&](ProjectileState const& p) {
                                return isAgentMintedProjectileId(p.spawn.id) && p.spawn.owner != id;
                            })
            ? 1
            : 0;
}

/// \brief `got` is what the host's class Doxygen says `player` is sent of that tick.
void checkSnapshot(Match const& m, Player& player, ReceivedSnapshot const& got) {
    std::int64_t const tick_ns = toNanos(got.world.tick);
    SCOPED_TRACE(::testing::Message() << "snapshot of tick " << tick_ns);
    ASSERT_TRUE(m.history.contains(tick_ns));
    WorldState const& truth = m.history.at(tick_ns);
    EXPECT_EQ(got.sections, k_joined_snapshot_sections);
    WorldState const want = viewedBy(sentWorld(truth, player.id), player.id);
    EXPECT_TRUE(serializeWorldState(got.world, SnapshotSections::k_full) ==
                serializeWorldState(want, SnapshotSections::k_full))
        << got.world.projectiles.size() << " rounds, want " << want.projectiles.size();
    countCoverage(player.seen, got.world, truth, player.id);
}

void takeDatagram(Match const& m, Player& player, std::vector<std::byte> const& dg) {
    MessageType const type = messageType(dg);
    if (type == MessageType::k_welcome) {
        player.welcomed = true;
        if (std::uint64_t const id = decodeWelcomeAgentId(dg); id != k_unspawned_agent_id) {
            player.id = id;
        }
    } else if (type == MessageType::k_game_events && player.game) {
        for (NetGameEvent const& e : decodeGameEvents(dg)) {
            if (e.kind != NetEventKind::k_explosion && e.kind != NetEventKind::k_despawn) continue;
            if (isAgentMintedProjectileId(e.projectile_id)) {
                player.game->endRound(e.projectile_id, e.tick);
            }
        }
    }
    std::optional<ReceivedSnapshot> const got = player.receiver.receive(dg);
    if (!got) return;
    checkSnapshot(m, player, *got);
    if (decodeSnapshotPartHeader(dg).base_tick_ns) ++player.seen.deltas;
    if (player.game && hasAgent(player.game->state(), *player.id)) {
        player.game->applySnapshot(got->world,
                                   hasSection(got->sections, SnapshotSections::k_projectiles),
                                   got->actions_received);
        player.applied_ns = toNanos(got->world.tick);
    }
}

void receiveAll(Match const& m, Player& player) {
    std::vector<std::vector<std::byte>> inner;
    for (auto& [from, dg] : player.link->receive()) player.stream.unwrap(std::move(dg), &inner);
    for (std::vector<std::byte> const& dg : inner) takeDatagram(m, player, dg);
    for (std::int64_t const tick : player.receiver.takeAcks()) {
        player.link->send(
            encodeInputs({}, {}, m.host->mapGeneration(), {.snapshot_tick_ns = tick}));
    }
    for (std::vector<std::byte>& out : player.stream.drainOutgoing(m.t)) {
        player.link->send(std::move(out));
    }
}

void predictAndSend(Player& player, PlayerInputState const& input) {
    PredictedTick const predicted = player.game->predict(input);
    player.link->send(encodeInputs({predicted.controls}, predicted.actions));
}

/// \brief Joins, or plays one tick of `input`, or keeps the connection alive.
void sendAll(Match const& m, Player& player, PlayerInputState const& input) {
    if (player.game) {
        predictAndSend(player, input);
    } else if (player.id) {
        player.game = std::make_unique<GameClient>(m.map, *player.id, m.host->state(), 128);
        player.game->setRemoteRoundSource(RemoteRoundSource::k_feed);
        for (int i = 0; i <= player.lead_ticks; ++i) predictAndSend(player, PlayerInputState{});
    } else if (m.t % 10 == 0) {
        if (!player.welcomed) {
            player.link->send(encodeHello());
        } else if (player.plays) {
            player.link->send(encodeSpawnRequest(
                SpawnRequestData{defaultLoadout(suit::SuitType::k_light), player.spawn_x_mm, 0}));
        } else {
            player.link->send(encodePing(m.t));
        }
    }
}

/// \brief One tick of `m`: every player sends its input, the host steps, every player receives.
void step(Match& m, std::vector<std::pair<Player*, PlayerInputState>> const& players,
          PlayerInputState const& ego) {
    for (auto const& [player, input] : players) sendAll(m, *player, input);
    m.host->setLocalInput(ego);
    m.link.advance();
    m.host->poll();
    m.host->tick();
    m.history[toNanos(m.host->state().tick)] = m.host->state();
    for (auto const& [player, input] : players) receiveAll(m, *player);
    ++m.t;
}

bool holdsRoundOf(WorldState const& w, std::uint64_t owner) {
    return std::ranges::any_of(w.projectiles, [&](ProjectileState const& p) {
        return isAgentMintedProjectileId(p.spawn.id) && p.spawn.owner == owner;
    });
}

ProjectileState disc(std::uint32_t n, Vec3Point<ExactLength> at, Vec3<ExactSpeed> velocity) {
    ProjectileState p;
    p.spawn.id = (k_absent_owner << 32) | n;
    p.spawn.owner = k_absent_owner;
    p.spawn.owner_team = 2;
    p.spawn.weapon = weapon::WeaponType::k_disc_launcher_m;
    p.spawn.origin = at;
    p.live.position = at;
    p.live.prev_position = at;
    p.live.velocity = velocity;
    return p;
}

/// \brief The host's agent, the enemy's flag it has just thrown into the air, a protector turret
///   with discs drifting into its reach, and discs falling to the ground one after the other.
WorldState busyWorld() {
    WorldState w;
    PlayerState ego = makeAgent(-20'000.0, 0.0, k_ego_agent_id);
    ego.spawn.team_id = 1;
    w.agents = {ego};

    FlagState flag;
    flag.spawn.team_id = 2;
    flag.spawn.stand = pointAt(-120'000, 0);
    flag.live.position = ego.live.body.position;
    flag.live.phase = FlagPhase::k_home;
    w.flags = {flag};
    launchFlagProjectile(&w, 0, pointAt(-20'000, 5'000),
                         {-2'000 * mm / s, 0 * mm / s, 20'000 * mm / s}, k_ego_agent_id);

    DeployableState turret;
    turret.spawn.id = 1;
    turret.spawn.owner = k_ego_agent_id;
    turret.spawn.team_id = 1;
    turret.spawn.kind = DeployableKind::k_protector_turret;
    turret.spawn.half_extents = Vec3<ExactLength>{500 * mm, 500 * mm, 500 * mm};
    turret.live.center = pointAt(60'000, 500);
    turret.live.hitpoints =
        extension<weapon::Protector>(weapon::WeaponType::k_protector)->hitpoints;
    turret.spawn.hitpoints_max = turret.live.hitpoints;
    w.deployables = {turret};
    w.next_deployable_id = 2;

    for (std::uint32_t i = 0; i < 12; ++i) {
        w.projectiles.push_back(disc(i, pointAt(65'000 + 1'500 * std::int64_t{i}, 1'500),
                                     {-5'000 * mm / s, 0 * mm / s, 0 * mm / s}));
        w.projectiles.push_back(disc(
            100 + i, pointAt(-60'000 - 3'000 * std::int64_t{i}, 2'000 + 1'000 * std::int64_t{i}),
            {0 * mm / s, 0 * mm / s, -4'000 * mm / s}));
    }
    return w;
}

TEST(SnapshotViewerRoundsTest, EverySnapshotHoldsTheRoundsOfItsOwnViewerAndNoExplosions) {
    Match m(busyWorld());
    Player a{.link = &m.link.client(), .spawn_x_mm = 0};
    Player b{.link = &m.link.addClient(), .spawn_x_mm = 10'000};
    Player watcher{.link = &m.link.addClient(), .plays = false};
    while (m.t < 400) {
        step(m, {{&a, firingAt(k_sky, m.t)}, {&b, firingAt(k_sky, m.t + 20)}, {&watcher, {}}},
             firingAt(k_sky, m.t));
        ASSERT_FALSE(HasFatalFailure());
    }

    for (Player const* p : {&a, &b, &watcher}) {
        SCOPED_TRACE(p == &a ? "a" : p == &b ? "b" : "watcher");
        EXPECT_GE(p->seen.snapshots, 400 / k_period - 5);
        EXPECT_GT(p->seen.deltas, 0);
        EXPECT_GT(p->seen.without_body, 0);
        EXPECT_GT(p->seen.turret, 0) << "test setup: the turret never fired";
        EXPECT_GT(p->seen.flag, 0) << "test setup: the flag never flew";
        EXPECT_GT(p->seen.others, 0) << "test setup: nobody else fired";
        EXPECT_GT(p->seen.explosions, 0) << "test setup: nothing exploded";
        EXPECT_EQ(p->seen.own > 0, p->plays);
    }
    EXPECT_FALSE(watcher.id.has_value());
}

// The host's agent takes the enemy's flag at its feet and throws it.
TEST(SnapshotViewerRoundsTest, AFlagThrownByTheHostsAgentIsInAJoinersSnapshotsWhileItFlies) {
    WorldState initial;
    PlayerState ego = makeAgent(-20'000.0, 0.0, k_ego_agent_id);
    ego.spawn.team_id = 1;
    initial.agents = {ego};
    FlagState flag;
    flag.spawn.team_id = 2;
    flag.spawn.stand = pointAt(-120'000, 0);
    flag.live.position = ego.live.body.position;
    flag.live.phase = FlagPhase::k_home;
    initial.flags = {flag};
    Match m(initial);
    Player a{.link = &m.link.client()};

    auto const phase = [&] { return m.host->state().flags.at(0).live.phase; };
    auto const play = [&](bool throw_held) {
        PlayerInputState in;
        in.controls.aim_target = pointAt(0, 20'000);
        in.intents.throw_held = throw_held;
        step(m, {{&a, {}}}, in);
    };
    while (m.t < 100) play(false);
    ASSERT_EQ(phase(), FlagPhase::k_carried) << "test setup: never taken, or dropped again";
    ASSERT_EQ(a.seen.flag, 0) << "test setup: it flew before the throw";
    for (int i = 0; i < 100; ++i) play(true);
    for (int i = 0; i < 100 && phase() != FlagPhase::k_flying; ++i) play(false);
    ASSERT_EQ(phase(), FlagPhase::k_flying) << "test setup: never thrown";
    for (int i = 0; i < 1'000 && phase() == FlagPhase::k_flying; ++i) play(false);
    ASSERT_NE(phase(), FlagPhase::k_flying) << "test setup: it never came to rest";
    EXPECT_GT(a.seen.flag, 0);

    for (int i = 0; i < k_period; ++i) play(false);
    int const flown = a.seen.flag;
    int const snapshots = a.seen.snapshots;
    for (int i = 0; i < 2 * k_period; ++i) play(false);
    EXPECT_GT(a.seen.snapshots, snapshots);
    EXPECT_EQ(a.seen.flag, flown) << "still sent after it came to rest";
}

// The start world is what GameServer::stageFlagCarry makes of a flag at home and the host's agent.
TEST(SnapshotViewerRoundsTest, AFlagTheHostsAgentStartsWithStaysInItsHandWhileAJoinerSpawns) {
    WorldState initial;
    PlayerState ego = makeAgent(-20'000.0, 0.0, k_ego_agent_id);
    ego.spawn.team_id = 1;
    ego.live.arm.item = ArmItem::k_flag;
    ego.live.arm.items_ready = 1;
    ego.live.arm.refill_remaining_ns = 0 * ns;
    ego.live.arm.charge_ns = 0 * ns;
    ego.live.arm.cooldown_remaining = 0 * ns;
    initial.agents = {ego};
    FlagState flag;
    flag.spawn.team_id = 2;
    flag.spawn.stand = pointAt(-120'000, 0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = k_ego_agent_id;
    flag.live.position = ego.live.body.position;
    initial.flags = {flag};
    Match m(initial);
    m.host->setModeRules(rulesFor(ModeKind::k_roam));
    Player a{.link = &m.link.client()};

    while (m.t < 400) {
        step(m, {{&a, {}}}, {});
        SCOPED_TRACE(::testing::Message() << "tick " << m.t);
        ASSERT_EQ(m.host->state().flags.size(), 1U);
        ASSERT_EQ(m.host->state().flags[0].live.phase, FlagPhase::k_carried);
        ASSERT_EQ(m.host->state().flags[0].live.holder, k_ego_agent_id);
    }
    ASSERT_TRUE(a.id.has_value()) << "test setup: never spawned";
    EXPECT_TRUE(hasAgent(m.host->state(), *a.id));
}

TEST(SnapshotViewerRoundsTest, ADeadJoinersRoundsStayInItsSnapshotsUntilTheyEnd) {
    WorldState initial;
    initial.agents = {makeAgent(-20'000.0, 0.0, k_ego_agent_id)};
    Match m(initial);
    Player a{.link = &m.link.client()};
    auto const play = [&](PlayerInputState const& input) {
        step(m, {{&a, input}}, firingAt(k_sky, m.t));
    };
    while (m.t < 300 && !(a.id && holdsRoundOf(m.host->state(), *a.id))) play(firingAt(k_sky, 0));
    ASSERT_TRUE(a.id.has_value());
    ASSERT_TRUE(holdsRoundOf(m.host->state(), *a.id)) << "test setup: never fired";

    // A same-mode reset forgets the joiner's spawn request, so nothing respawns it.
    m.host->resetTeamsForNewMode();
    a.stream.send(encodeSuicideRequest());
    for (int i = 0; i < 100 && hasAgent(m.host->state(), *a.id); ++i) play(firingAt(k_sky, 0));
    ASSERT_FALSE(hasAgent(m.host->state(), *a.id)) << "test setup: still alive";
    ASSERT_TRUE(holdsRoundOf(m.host->state(), *a.id)) << "test setup: no round outlived it";

    for (int i = 0; i < 3'000 && holdsRoundOf(m.host->state(), *a.id); ++i) play({});
    ASSERT_FALSE(holdsRoundOf(m.host->state(), *a.id)) << "test setup: a round never ended";
    EXPECT_GT(a.seen.own_while_dead, 0);
    int const before = a.seen.snapshots;
    int const own = a.seen.own;
    for (int i = 0; i < 2 * k_period; ++i) play({});
    EXPECT_GT(a.seen.snapshots, before);
    EXPECT_EQ(a.seen.own, own) << "a round is still sent after its end";
}

// The rounds of an absent agent alone would pass the 255 parts a snapshot may take.
TEST(SnapshotViewerRoundsTest, AnyNumberOfOtherAgentsRoundsLeavesTheSnapshotsSmall) {
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5'000.0, k_ego_agent_id)};
    for (std::int64_t i = 0; i < 10'000; ++i) {
        ProjectileState p;
        p.spawn.owner = k_absent_owner;
        p.spawn.id = (k_absent_owner << 32) | static_cast<std::uint64_t>(i);
        p.live.position = Vec3Point<ExactLength>{((i % 100) * 400 - 20'000) * mm,
                                                 ((i / 100) * 400 - 20'000) * mm, 50'000 * mm};
        p.live.prev_position = p.live.position;
        p.spawn.origin = p.live.position;
        initial.projectiles.push_back(p);
    }
    Match m(initial);
    Player watcher{.link = &m.link.client(), .plays = false};
    for (int i = 0; i < 3 * k_period; ++i) step(m, {{&watcher, {}}}, {});
    ASSERT_GT(serializeWorldState(m.host->state()).size(), 255 * k_max_whole_payload_bytes)
        << "test setup: the rounds are gone";
    EXPECT_GE(watcher.seen.snapshots, 2);
    EXPECT_EQ(m.host->snapshotsSkippedForSize(), 0U);
}

// End to end over a link with latency, jitter and loss: a predicting client and the host's agent
// both fire at the ground, then stop. checkSnapshot compares every complete snapshot.
TEST(SnapshotViewerRoundsSmokeTest, AFiringClientSeesItsOwnRoundsAndHoldsNoneOnceAllHaveEnded) {
    WorldState initial;
    initial.agents = {makeAgent(-20'000.0, 0.0, k_ego_agent_id)};
    LinkConditions conditions;
    conditions.latency_ticks = 3;
    conditions.jitter_ticks = 2;
    conditions.drop_probability = 0.01;
    Match m(initial, conditions);
    Player a{.link = &m.link.client(), .lead_ticks = 12};
    while (m.t < 600) {
        step(m, {{&a, firingAt(pointAt(12'000, 0), m.t)}}, firingAt(pointAt(-40'000, 0), m.t));
        ASSERT_FALSE(HasFatalFailure());
    }
    ASSERT_TRUE(a.game != nullptr) << "test setup: never spawned";
    EXPECT_GT(a.seen.own, 0) << "test setup: the client never fired";
    EXPECT_GT(a.seen.others, 0) << "test setup: the host's agent never fired";
    EXPECT_GT(a.seen.deltas, 0);

    auto const idle = [&] { step(m, {{&a, {}}}, {}); };
    for (int i = 0; i < 3'000 && (i < 50 || !m.host->state().projectiles.empty()); ++i) idle();
    ASSERT_TRUE(m.host->state().projectiles.empty()) << "test setup: a round never ended";
    std::int64_t const ended_ns = toNanos(m.host->state().tick);
    for (int i = 0; i < 200 && a.applied_ns <= ended_ns; ++i) idle();
    ASSERT_GT(a.applied_ns, ended_ns) << "no later snapshot was applied";
    EXPECT_TRUE(a.game->state().projectiles.empty());
}

}  // namespace
}  // namespace unbound
