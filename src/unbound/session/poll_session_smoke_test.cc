/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The poll end to end through the app's own thread mains: a listen host (runHostThread) and one
// joiner (runClientThread) over loopback UDP. The host calls a vote through its chat, the joiner
// votes yes through its poll request, and both published views end with no vote.
#include <chrono>
#include <cstdint>
#include <exception>
#include <optional>
#include <string>
#include <thread>

#include "gtest/gtest.h"
#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/session/client_session.hpp"
#include "src/unbound/session/host_session.hpp"
#include "src/unbound/session/hosting.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/sync/latched_input_buffer.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/poll_state.hpp"
#include "unbound/kinematics/constraint.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/rules.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

// Flat ground at z=0, up-normal everywhere -- no on-disk asset needed.
GameMap makeFlatMap() {
    GameMap map;
    map.width_m = 2000.0;
    map.depth_m = 2000.0;
    map.cell_size_m = 2000.0;
    MapLayer layer;
    layer.grid_width = 2;
    layer.grid_height = 2;
    layer.heights_m = {0.0F, 0.0F, 0.0F, 0.0F};
    layer.normals_xyz_m = {0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F};
    map.layers.push_back(layer);
    return map;
}

// Waits up to `budget` for `done()`.
template <typename Done>
bool waitFor(Done done, std::chrono::milliseconds budget) {
    auto const deadline = std::chrono::steady_clock::now() + budget;
    while (std::chrono::steady_clock::now() < deadline) {
        if (done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return done();
}

// One session thread's request and view buffers.
struct Buffers {
    LatchedInputBuffer input;
    SnapshotBuffer<SessionView> view;
    SnapshotBuffer<RespawnRequest> respawn;
    SnapshotBuffer<IdentityRequest> identity;
    SnapshotBuffer<ConstraintRequest> constraint;
    SnapshotBuffer<TeamRequest> team;
    SnapshotBuffer<SuicideRequest> suicide;
    SnapshotBuffer<ChatRequest> chat;
    SnapshotBuffer<PollActionRequest> poll;
    SoundQueue sounds;
    SoundSceneQueue scenes;
};

TEST(PollSessionSmokeTest, HostCallsAVoteJoinerVotesYesAndBothViewsEndWithNoVote) {
    // A free port for the host: bind an ephemeral one, read it, release it.
    std::uint16_t port = 0;
    try {
        UdpChannel probe(0);
        port = probe.localPort();
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }

    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    PlayerState const host_spawn = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);
    PlayerState const joiner_spawn = makeSpawnState(map, 20.0, 0.0, loadout, 0 * ns);
    auto const respawn_at = [&loadout](PlayerState const& at) {
        return RespawnRequest{/*request_id=*/1,      at, loadout, Slice{},
                              Vec3d{1.0, 0.0, 0.0},
                              /*reserve_only=*/false};
    };
    ModeRules const tdm = rulesFor(ModeKind::k_tdm);

    Buffers h;
    Buffers j;
    PlayerIdentity host_identity;
    host_identity.name = "hosty";
    PlayerIdentity joiner_identity;
    joiner_identity.name = "tester";

    std::jthread host(
        runHostThread, &h.input, &h.view, &h.respawn, &h.identity, &h.constraint, &h.team,
        &h.suicide, &h.chat, &h.sounds, &h.scenes, &map, host_spawn, Slice{}, host_identity,
        ServeSettings{"test", "test", 8}, port, MovementConstraint{}, tdm, /*ctf_overtime_min=*/0,
        /*respawn_delay_s=*/1.0, /*spawn_reservation_distance_m=*/5.0, /*bots=*/0, /*bot_team=*/0,
        /*upnp_enabled=*/false, /*replay_buffer=*/nullptr, /*playback_commands=*/nullptr,
        /*spawn_release_buffer=*/nullptr, /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr,
        nullptr, &h.poll);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    h.team.publish(TeamRequest{/*request_id=*/1, /*team_id=*/1, /*spectate=*/false});
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    h.respawn.publish(respawn_at(host_spawn));
    ASSERT_TRUE(waitFor([&] { return h.view.read().local.has_body; }, std::chrono::seconds(2)))
        << "the host never spawned";

    j.team.publish(TeamRequest{/*request_id=*/1, /*team_id=*/2, /*spectate=*/false});
    j.respawn.publish(respawn_at(joiner_spawn));
    std::jthread joiner(runClientThread, &j.input, &j.view, &j.respawn, &j.identity, &j.team,
                        &j.suicide, &j.chat, &j.sounds, &j.scenes, &map, std::string("test"),
                        std::string("127.0.0.1"), port, joiner_identity,
                        /*replay_buffer=*/nullptr, replay::Settings{},
                        /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
                        /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr,
                        &j.poll);
    ASSERT_TRUE(waitFor([&] { return j.view.read().connect.connected; }, std::chrono::seconds(3)))
        << "the joiner never connected";
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    RespawnRequest again = respawn_at(joiner_spawn);
    again.request_id = 2;
    j.respawn.publish(again);
    ASSERT_TRUE(waitFor([&] { return j.view.read().local.has_body; }, std::chrono::seconds(3)))
        << "the joiner never spawned";
    // The host's roster must name the joiner before the vote can name it.
    ASSERT_TRUE(
        waitFor([&] { return h.view.readShared()->roster->size() >= 2; }, std::chrono::seconds(2)));

    h.chat.publish(ChatRequest{/*request_id=*/1, ChatScope::k_all, "/vote spec tester"});
    ASSERT_TRUE(
        waitFor([&] { return h.view.read().poll.state.vote.has_value(); }, std::chrono::seconds(2)))
        << "the host's own vote never showed in its view";
    EXPECT_EQ(h.view.read().poll.state.vote->own, PollBallot::k_yes)
        << "the caller's call counts as its yes";
    ASSERT_TRUE(
        waitFor([&] { return j.view.read().poll.state.vote.has_value(); }, std::chrono::seconds(2)))
        << "the vote never reached the joiner's view";
    EXPECT_EQ(j.view.read().poll.state.vote->own, PollBallot::k_none);

    // While the standing does not change, the host keeps the published poll and its time.
    PollView const host_first = h.view.read().poll;
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    if (h.view.read().poll.state.vote.has_value()) {
        EXPECT_EQ(h.view.read().poll.received_at_ns, host_first.received_at_ns);
    }

    j.poll.publish(PollActionRequest{.request_id = 1, .action = PollAction::k_vote_yes});
    EXPECT_TRUE(waitFor([&] { return !h.view.read().poll.state.vote.has_value(); },
                        std::chrono::seconds(3)))
        << "the host's view still shows a vote after the joiner's yes";
    EXPECT_TRUE(waitFor([&] { return !j.view.read().poll.state.vote.has_value(); },
                        std::chrono::seconds(3)))
        << "the joiner's view still shows a vote after its yes";
}  // the jthreads' destructors request stop and join, joiner first

}  // namespace
}  // namespace unbound
