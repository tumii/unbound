/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// GameHost's count of the joiners' beam shots (the class's "Beam count"): a joiner with a railgun,
// driven by a GameClient over a LoopbackLink, shoots at the host's ego or into the open.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/client/game_client.hpp"
#include "src/unbound/net/beam_hit.hpp"
#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/server/beam_shots.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/testing/snapshot_receiver.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/game_version.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;
using Point = Vec3Point<ExactLength>;

constexpr std::uint64_t k_bot = 100;
constexpr int k_settle = static_cast<int>(k_beam_settle_ticks);

/// \brief An agent on the ground with a full railgun pouch, the railgun in hand.
PlayerState railgunner(double x_mm, std::uint64_t id) {
    PlayerState p = makeAgent(x_mm, 0.0, id);
    p.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_railgun;
    p.spawn.arm_weapon = weapon::WeaponType::k_railgun;
    p.live.arm.item = ArmItem::k_weapon;
    p.live.arm.items_ready = armCapacity(p.spawn.suit_type, ArmItem::k_weapon);
    p.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    p.live.body.grounded = true;
    return p;
}

/// \brief The ego in the joiner's line of fire and a bot behind it, both with a railgun.
WorldState targets() {
    WorldState w;
    w.agents = {railgunner(20'000.0, k_ego_agent_id), railgunner(40'000.0, k_bot)};
    return w;
}

PlayerInputState aimAt(Point const& target, bool fire) {
    PlayerInputState in;
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_arm);
    in.intents.fire_pressed = fire;
    in.controls.fire_held = fire;
    in.controls.aim_target = target;
    return in;
}

Point const k_sky{0 * mm, 0 * mm, 400'000 * mm};

struct Shot {
    std::uint64_t id = 0;
    int step = 0;  ///< the host tick that fired it
    std::optional<double> ping_ms;
    bool server_hit = false;
};

/// \brief A host and one joiner that acks everything and leads the host by more than the way there.
struct Rig {
    LoopbackLink link;
    GameMap map = makeFlatMap();
    GameHost host{map,
                  targets(),
                  &link.server(),
                  [](Loadout const&, double x, double) { return railgunner(x, 0); },
                  256,
                  5};
    int lead_ticks = 0;
    ReliableStream stream;
    TestSnapshotReceiver receiver;
    std::optional<GameClient> client;
    std::uint64_t id = k_unspawned_agent_id;
    bool wants_body = true;
    bool answers = true;  ///< acks snapshots and the reliable stream
    bool silent = false;  ///< sends nothing at all
    PlayerInputState input = aimAt(k_sky, false);
    int steps = 0;
    std::vector<Shot> shots;  ///< the host's rail slugs of every owner

    explicit Rig(int latency_ticks = 0)
        : link(LinkConditions{.latency_ticks = latency_ticks}), lead_ticks(latency_ticks + 4) {
        link.client().send(encodeHello());
    }

    void predict() {
        if (!client) return;
        while (toNanos(client->tick()) <
               toNanos(host.state().tick) + lead_ticks * k_physics_tick_ns) {
            PredictedTick const p = client->predict(input);
            input.intents.fire_pressed = false;
            input.controls.fire_held = false;
            if (!silent) link.client().send(encodeInputs({p.controls}, p.actions));
        }
    }

    void receive() {
        std::vector<Bytes> inner;
        for (auto& [from, dg] : link.client().receive()) stream.unwrap(std::move(dg), &inner);
        for (Bytes const& dg : inner) {
            std::optional<ReceivedSnapshot> const s = receiver.receive(dg);
            if (s && client) {
                client->applySnapshot(s->world,
                                      hasSection(s->sections, SnapshotSections::k_projectiles),
                                      s->actions_received, s->complete);
            }
            if (messageType(dg) != MessageType::k_welcome) continue;
            id = decodeWelcomeAgentId(dg);
            WorldState const world = decodeWelcomeWorld(dg);
            bool const body = hasAgent(world, id);
            if (!body) {
                client.reset();
            } else if (!client) {
                client.emplace(map, id, world, 512, decodeWelcomeActionSeqFloor(dg));
            }
            if (id == k_unspawned_agent_id && wants_body) {
                link.client().send(encodeSpawnRequest(
                    SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
            }
        }
    }

    void speak() {
        std::vector<std::int64_t> const acks = receiver.takeAcks();
        if (silent) return;
        link.client().send(encodePing(0));
        if (!answers) return;
        for (std::int64_t const tick : acks)
            link.client().send(
                encodeInputs({}, {}, host.mapGeneration(), {.snapshot_tick_ns = tick}));
        for (Bytes& out : stream.drainOutgoing(steps)) link.client().send(std::move(out));
    }

    void step() {
        link.advance();
        predict();
        host.poll();
        host.tick();
        ++steps;
        for (FireEvent const& f : host.events().fires) {
            if (f.weapon != weapon::WeaponType::k_railgun) continue;
            Shot shot{.id = f.projectile_id, .step = steps};
            for (JoinerRtt const& r : host.joinerRtts()) {
                if (r.agent_id == f.owner) {
                    shot.ping_ms = r.estimate.srtt_ticks * static_cast<double>(k_physics_tick_ns) /
                                   1'000'000.0;
                }
            }
            shots.push_back(shot);
        }
        for (ProjectileState const& round : host.state().projectiles) {
            if (!isBeamHit(round)) continue;
            for (Shot& shot : shots) shot.server_hit = shot.server_hit || shot.id == round.spawn.id;
        }
        receive();
        speak();
    }

    void run(int n) {
        for (int i = 0; i < n; ++i) step();
    }

    void join() {
        for (int t = 0; t < 200 && !client; ++t) step();
        ASSERT_TRUE(client.has_value()) << "test setup: the joiner never spawned";
        run(60);
    }

    [[nodiscard]] Point middleOf(std::uint64_t agent) const {
        for (PlayerState const& a : host.state().agents) {
            if (a.spawn.agent_id != agent) continue;
            Point p = a.live.body.position;
            p.z += 900 * mm;
            return p;
        }
        ADD_FAILURE() << "test setup: agent " << agent << " has no body";
        return k_sky;
    }

    /// \brief The joiner fires once at `target`; the slug has ended when this returns.
    void shoot(Point const& target) {
        input = aimAt(target, true);
        std::size_t const before = shots.size();
        for (int t = 0; t < 60 && shots.size() == before; ++t) step();
        ASSERT_EQ(shots.size(), before + 1) << "test setup: the host never fired the shot";
        run(20);
    }

    void report(std::uint64_t projectile_id) { stream.send(encodeBeamHit(projectile_id)); }
};

/// \brief A tally of one shot with `verdict` in the range of `ping_ms`.
BeamTally oneShot(double ping_ms, BeamBin verdict) {
    BeamTally tally;
    auto const range = std::ranges::upper_bound(k_beam_ping_edges_ms, ping_ms);
    tally.bins[static_cast<std::size_t>(range - k_beam_ping_edges_ms.begin())] = verdict;
    return tally;
}

/// \brief One shot of the joiner at the ego or into the sky, reported or not, is `verdict`.
void expectVerdict(bool at_ego, bool reported, BeamBin verdict, int latency_ticks = 0) {
    Rig rig(latency_ticks);
    ASSERT_NO_FATAL_FAILURE(rig.join());
    ASSERT_NO_FATAL_FAILURE(rig.shoot(at_ego ? rig.middleOf(k_ego_agent_id) : k_sky));
    Shot const shot = rig.shots.back();
    ASSERT_EQ(shot.server_hit, at_ego) << "test setup";
    ASSERT_TRUE(shot.ping_ms.has_value()) << "test setup: no round trip at the shot";
    if (reported) rig.report(shot.id);
    rig.run(shot.step + k_settle - 1 - rig.steps);
    EXPECT_EQ(rig.host.beamTally(), BeamTally{}) << "judged too early";
    rig.step();
    EXPECT_EQ(rig.host.beamTally(), oneShot(*shot.ping_ms, verdict));
    rig.run(50);
    EXPECT_EQ(rig.host.beamTally(), oneShot(*shot.ping_ms, verdict)) << "counted again";
    EXPECT_EQ(rig.shots.size(), 1U) << "test setup: a second shot";
}

TEST(GameHostBeamCountTest, AHitOnTheServerIsBothWithAReportAndServerOnlyWithoutOne) {
    expectVerdict(/*at_ego=*/true, /*reported=*/true, {.both = 1});
    expectVerdict(/*at_ego=*/true, /*reported=*/false, {.server_only = 1});
}

TEST(GameHostBeamCountTest, AShotIntoTheOpenIsClientOnlyWithAReportAndNeitherWithoutOne) {
    expectVerdict(/*at_ego=*/false, /*reported=*/true, {.client_only = 1});
    expectVerdict(/*at_ego=*/false, /*reported=*/false, {.neither = 1});
}

TEST(GameHostBeamCountTest, AShotOverASlowLinkCountsInTheRangeOfTheJoinersRoundTrip) {
    ASSERT_NE(oneShot(140.0, {.both = 1}), oneShot(0.0, {.both = 1}));
    Rig rig(7);
    ASSERT_NO_FATAL_FAILURE(rig.join());
    ASSERT_FALSE(rig.host.joinerRtts().empty());
    ASSERT_GE(rig.host.joinerRtts()[0].estimate.srtt_ticks, 14.0) << "test setup";
    expectVerdict(/*at_ego=*/true, /*reported=*/true, {.both = 1}, /*latency_ticks=*/7);
}

TEST(GameHostBeamCountTest, AReportThatArrivesBeforeTheShotCountsWithIt) {
    Rig rig;
    ASSERT_NO_FATAL_FAILURE(rig.join());
    // The ids of one agent's rounds follow each other.
    ASSERT_NO_FATAL_FAILURE(rig.shoot(k_sky));
    rig.report(rig.shots.back().id + 1);
    rig.run(200);
    ASSERT_NO_FATAL_FAILURE(rig.shoot(k_sky));
    ASSERT_EQ(rig.shots[1].id, rig.shots[0].id + 1) << "test setup";
    rig.run(k_settle);
    EXPECT_EQ(rig.host.beamTally(),
              oneShot(*rig.shots[1].ping_ms, {.client_only = 1, .neither = 1}));
}

TEST(GameHostBeamCountTest, AShotFiredBeforeTheHostKnowsTheRoundTripIsNotCounted) {
    Rig rig;
    rig.answers = false;
    ASSERT_NO_FATAL_FAILURE(rig.join());
    ASSERT_NO_FATAL_FAILURE(rig.shoot(rig.middleOf(k_ego_agent_id)));
    ASSERT_FALSE(rig.shots.back().ping_ms.has_value()) << "test setup: a round trip was known";
    rig.answers = true;
    rig.report(rig.shots.back().id);
    rig.run(2 * k_settle);
    EXPECT_EQ(rig.host.joinerCount(), 1U) << "test setup: released";
    EXPECT_FALSE(rig.host.joinerRtts().empty()) << "test setup";
    EXPECT_EQ(rig.host.beamTally(), BeamTally{});
}

/// \brief A joined rig with one reported hit that is not judged yet and one report without a shot.
void openShot(Rig& rig) {
    ASSERT_NO_FATAL_FAILURE(rig.join());
    ASSERT_NO_FATAL_FAILURE(rig.shoot(rig.middleOf(k_ego_agent_id)));
    ASSERT_TRUE(rig.shots.back().server_hit) << "test setup";
    rig.report(rig.shots.back().id);
    rig.report(rig.shots.back().id + 1000);
    rig.run(10);
}

TEST(GameHostBeamCountTest, AJoinerThatLeavesTakesItsOpenShotsWithIt) {
    Rig rig;
    ASSERT_NO_FATAL_FAILURE(openShot(rig));
    rig.link.client().send(encodeLeave(rig.stream.epoch()));
    rig.silent = true;
    rig.run(5);
    ASSERT_EQ(rig.host.joinerCount(), 0U) << "test setup: never left";
    rig.run(2 * k_settle);
    EXPECT_EQ(rig.host.beamTally(), BeamTally{});
}

TEST(GameHostBeamCountTest, AHelloThatRestartsTheStreamDropsOpenShots) {
    Rig rig;
    ASSERT_NO_FATAL_FAILURE(openShot(rig));
    rig.stream.reset(7);
    rig.link.client().send(encodeHello(k_game_version, 7));
    rig.run(2 * k_settle);
    ASSERT_EQ(rig.host.joinerCount(), 1U) << "test setup: released";
    EXPECT_EQ(rig.host.beamTally(), BeamTally{});
}

TEST(GameHostBeamCountTest, AMapChangeDropsOpenShotsAndKeepsTheCounts) {
    Rig rig;
    ASSERT_NO_FATAL_FAILURE(rig.join());
    ASSERT_NO_FATAL_FAILURE(rig.shoot(k_sky));
    rig.run(k_settle);
    BeamTally const before = rig.host.beamTally();
    ASSERT_NE(before, BeamTally{}) << "test setup: the first shot was not counted";
    ASSERT_NO_FATAL_FAILURE(rig.shoot(rig.middleOf(k_ego_agent_id)));
    rig.report(rig.shots.back().id);
    rig.report(rig.shots.back().id + 1000);
    rig.run(10);
    rig.host.changeMap("flat", rig.map, targets());
    rig.run(2 * k_settle);
    ASSERT_EQ(rig.host.joinerCount(), 1U) << "test setup: released";
    EXPECT_EQ(rig.host.beamTally(), before);
}

TEST(GameHostBeamCountTest, ShotsOfTheEgoAndOfABotAreNotCounted) {
    Rig rig;
    ASSERT_NO_FATAL_FAILURE(rig.join());
    Point const ego = rig.middleOf(k_ego_agent_id);
    Point const bot = rig.middleOf(k_bot);
    rig.host.setLocalInput(aimAt(bot, true));
    rig.host.setBotInput(k_bot, aimAt(ego, true));
    rig.step();
    rig.host.setLocalInput(aimAt(bot, false));
    rig.host.setBotInput(k_bot, aimAt(ego, false));
    rig.run(20);
    ASSERT_EQ(rig.shots.size(), 2U) << "test setup: the ego and the bot fire once each";
    ASSERT_TRUE(rig.shots[0].server_hit || rig.shots[1].server_hit) << "test setup";
    rig.run(2 * k_settle);
    EXPECT_EQ(rig.host.beamTally(), BeamTally{});
}

TEST(GameHostBeamCountTest, AReportForAShotTheHostNeverFiredIsRefused) {
    Rig rig;
    ASSERT_NO_FATAL_FAILURE(rig.join());
    rig.report((rig.id << 32) | 1000);
    rig.run(k_settle + 10);
    EXPECT_EQ(rig.host.beamTally(), BeamTally{.refused = 1});
}

TEST(GameHostBeamCountTest, AReportOfAJoinerWithoutAnAgentIdIsIgnored) {
    Rig rig;
    rig.wants_body = false;
    rig.run(20);
    ASSERT_EQ(rig.host.joinerCount(), 1U) << "test setup";
    ASSERT_TRUE(rig.host.clientIds().empty()) << "test setup";
    rig.report(1000);
    rig.run(2 * k_settle);
    ASSERT_EQ(rig.host.joinerCount(), 1U) << "test setup: released";
    EXPECT_EQ(rig.stream.unackedCount(), 0U) << "test setup: the report never arrived";
    EXPECT_EQ(rig.host.beamTally(), BeamTally{});
}

TEST(GameHostBeamCountTest, CutOffReportsAddToNoCountAndTheHostGoesOn) {
    Rig rig;
    ASSERT_NO_FATAL_FAILURE(rig.join());
    Bytes const whole = encodeBeamHit((rig.id << 32) | 1000);
    for (std::size_t const size : {std::size_t{1}, std::size_t{4}, whole.size() - 1}) {
        Bytes cut = whole;
        cut.resize(size);
        rig.stream.send(cut);
    }
    rig.run(10);
    ASSERT_EQ(rig.stream.unackedCount(), 0U) << "test setup: they never arrived";
    ASSERT_NO_FATAL_FAILURE(rig.shoot(rig.middleOf(k_ego_agent_id)));
    rig.report(rig.shots.back().id);
    rig.run(k_settle);
    EXPECT_EQ(rig.host.joinerCount(), 1U);
    EXPECT_EQ(rig.host.beamTally(), oneShot(*rig.shots.back().ping_ms, {.both = 1}));
}

TEST(GameHostBeamCountTest, AReportChangesNoWorldEventOrScoreOfTheHost) {
    Rig with;
    Rig without;
    ASSERT_NO_FATAL_FAILURE(with.join());
    ASSERT_NO_FATAL_FAILURE(without.join());
    ASSERT_EQ(with.steps, without.steps) << "test setup";
    with.input = without.input = aimAt(with.middleOf(k_ego_agent_id), true);
    bool reported = false;
    for (int t = 0; t < k_settle + 60; ++t) {
        with.step();
        without.step();
        if (!reported && !with.shots.empty()) {
            with.report(with.shots.back().id);
            reported = true;
        }
        ASSERT_EQ(worldSignature(with.host.state()), worldSignature(without.host.state())) << t;
        ASSERT_TRUE(encodeGameEvents(toNetEvents(with.host.events())) ==
                    encodeGameEvents(toNetEvents(without.host.events())))
            << t;
        ASSERT_EQ(with.host.events().damage.size(), without.host.events().damage.size()) << t;
        ASSERT_EQ(with.host.events().deaths.size(), without.host.events().deaths.size()) << t;
        ASSERT_TRUE(encodeStats(with.host.scores()) == encodeStats(without.host.scores())) << t;
    }
    ASSERT_TRUE(reported) << "test setup: no shot";
    EXPECT_NE(with.host.beamTally(), without.host.beamTally()) << "test setup: the report counted";
}

}  // namespace
}  // namespace unbound
