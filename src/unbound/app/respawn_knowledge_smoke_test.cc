/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke: a real runClientThread joiner on a GameHost over loopback UDP finds an enemy turret in
// its own detection sphere, dies and is answered with a held body out of the turret's reach. Its
// knowledge, stepped from every published view as the app does, with no side between the death and
// the held body as under a kill-cam, still shows the turret.

#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "src/unbound/app/knowledge_worker.hpp"
#include "src/unbound/app/local_knowledge.hpp"
#include "src/unbound/app/local_round_knowledge.hpp"
#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/replay/settings.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/session/client_session.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/sync/latched_input_buffer.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/knowledge.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/round_knowledge.hpp"
#include "unbound/profile/thread_profile.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/round_knowledge.hpp"
#include "unbound/state/world.hpp"

namespace unbound::app {
namespace {

constexpr std::uint64_t k_turret = 5;
constexpr std::uint64_t k_absent_owner = 77;

// The turret of an owner who is not in the match, so only a sphere can find it.
DeployableState turretAt(double x_mm) {
    DeployableState turret;
    turret.spawn.id = k_turret;
    turret.spawn.owner = k_absent_owner;
    turret.spawn.kind = DeployableKind::k_marker_turret;
    turret.spawn.half_extents = {300 * mm, 300 * mm, 300 * mm};
    turret.spawn.hitpoints_max = 1000;
    turret.live.hitpoints = 1000;
    turret.live.center =
        Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)), 0 * mm, 300 * mm};
    return turret;
}

struct JoinerBuffers {
    LatchedInputBuffer input;
    SnapshotBuffer<SessionView> view;
    SnapshotBuffer<RespawnRequest> respawn;
    SnapshotBuffer<IdentityRequest> identity;
    SnapshotBuffer<TeamRequest> team;
    SnapshotBuffer<SuicideRequest> suicide;
    SnapshotBuffer<ChatRequest> chat;
    SoundQueue sounds;
    SoundSceneQueue scenes;
};

// The app's two knowledge steps over a published view.
struct Knowledge {
    std::shared_ptr<GameMap const> map;
    KnowledgeWorker worker{profile::ThreadProfileSettings{.thread_name = "knowledge"}};
    LocalRoundKnowledge rounds;

    TeamKnowledge const* agentsOf(SessionView const& view) {
        TeamKnowledge const* agents = updateLocalKnowledge(
            worker, view, map, view.local.agent_id.value_or(k_ego_agent_id), std::nullopt);
        worker.waitIdle();
        return agents;
    }
    // Whether the side knows the turret after this view; false while there is no knowledge.
    bool step(SessionView const& view, bool masked) {
        TeamKnowledge const* agents = agentsOf(view);
        RoundKnowledge const* known =
            updateLocalRoundKnowledge(&rounds, view, masked ? nullptr : agents);
        return known != nullptr && shows(*known, view);
    }
    static bool shows(RoundKnowledge const& known, SessionView const& view) {
        for (DeployableState const& d : *view.deployables) {
            if (d.spawn.id == k_turret) return deployableShown(known, d);
        }
        return false;
    }
};

TEST(RespawnKnowledgeSmokeTest, ATurretFoundBeforeTheDeathIsStillShownToTheHeldBody) {
    std::optional<UdpChannel> udp;
    try {
        udp.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }
    double const r = k_agent_detection.sparse_range.numerical_value_in(mm);
    auto const map = std::make_shared<GameMap const>(makeFlatMap());
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    auto const spawn_at = [&](double x_mm) {
        return makeSpawnState(*map, x_mm, 0.0, loadout, 0 * ns);
    };
    auto const pick_at = [&](std::uint64_t request_id, double x_mm) {
        return RespawnRequest{request_id, spawn_at(x_mm),       loadout,
                              Slice{},    Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false};
    };
    WorldState world;
    world.deployables = {turretAt(0.5 * r)};
    world.next_deployable_id = k_turret + 1;
    GameHost host(
        *map, world, &*udp,
        [&map](Loadout const& l, double x, double y) {
            return makeSpawnState(*map, x, y, l, 0 * ns);
        },
        /*history_capacity=*/256, /*snapshot_period_ticks=*/5);
    host.configureServerInfo("test", "test", 8, false);

    JoinerBuffers b;
    b.respawn.publish(pick_at(1, 0.0));
    std::jthread client(runClientThread, &b.input, &b.view, &b.respawn, &b.identity, &b.team,
                        &b.suicide, &b.chat, &b.sounds, &b.scenes, map.get(), std::string("test"),
                        std::string("127.0.0.1"), udp->localPort(), PlayerIdentity{},
                        /*replay_buffer=*/nullptr, replay::Settings{},
                        /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
                        /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr,
                        nullptr);
    // Pumps the host and hands every view to `frame` until it returns true.
    auto const pump_until = [&](auto&& frame) {
        auto const deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (std::chrono::steady_clock::now() < deadline) {
            host.poll();
            host.tick();
            if (frame(b.view.read())) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    };

    Knowledge knowledge{.map = map};
    ASSERT_TRUE(pump_until([&](SessionView const& view) {
        return knowledge.step(view, false) && view.local.has_body;
    })) << "the joiner never found the turret beside it";
    SessionView const found = b.view.read();

    // A live body's new pick moves only its reservation: the death below is answered there.
    b.respawn.publish(pick_at(2, -8.0 * r));
    int alive_frames = 0;
    ASSERT_TRUE(pump_until([&](SessionView const& view) {
        EXPECT_TRUE(knowledge.step(view, false));
        return ++alive_frames == 300;
    }));

    std::uint32_t const deaths = b.view.read().local_death.count;
    b.suicide.publish(SuicideRequest{/*request_id=*/1});
    ASSERT_TRUE(pump_until([&](SessionView const& view) {
        bool const dead = view.local_death.count > deaths;
        (void)knowledge.step(view, /*masked=*/dead);
        return dead && view.local.has_body && view.local.state.spawn.hold_until_release;
    })) << "the joiner never got the held body its death is answered with";

    SessionView const held = b.view.read();
    ASSERT_LT(held.local.state.live.body.position.x, exactLengthFromMm(std::llround(-4.0 * r)))
        << "test setup: the held body stands away from the turret";
    EXPECT_EQ(held.world_epoch, found.world_epoch);
    EXPECT_NE(held.round_epoch, found.round_epoch) << "test setup: the respawn must show";
    int frames = 0;
    EXPECT_TRUE(pump_until([&](SessionView const& view) {
        EXPECT_TRUE(knowledge.step(view, false)) << "frame " << frames;
        return ++frames == 50;
    }));

    // The same view without the memory: the held body does not sense the turret.
    SessionView const last = b.view.read();
    LocalRoundKnowledge fresh;
    RoundKnowledge const* anew = updateLocalRoundKnowledge(&fresh, last, knowledge.agentsOf(last));
    ASSERT_NE(anew, nullptr);
    EXPECT_FALSE(Knowledge::shows(*anew, last)) << "test setup: the turret is out of reach";
}

}  // namespace
}  // namespace unbound::app
