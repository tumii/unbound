/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The listen host's thread main end to end: the join-funnel-bypass regressions on the host's own
// ego.
#include "src/unbound/session/host_session.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <thread>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/rules/spawn_state.hpp"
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
#include "unbound/game/player_limit.hpp"
#include "unbound/game/poll_state.hpp"
#include "unbound/kinematics/constraint.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/spectator_list.hpp"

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

// THE join-funnel-bypass regression net: drives the REAL session
// threads (not just the pure funnel logic) in DUEL mode -- round-based, the one life kind where a
// promotion can auto-spawn a client -- and asserts has_body stays false for a session
// that never sends a single TeamRequest/RespawnRequest. Any path that lets
// the ladder's own queue bookkeeping (or a stale placeholder spawn) hand the
// ego a body before the funnel confirms one fails this test.
constexpr int k_regression_net_wait_ms = 300;  // ~30 ticks at 100Hz: warmup never elapses (10s)

TEST(JoinFunnelBypassRegressionTest, ListenHostIsBodilessUntilAConfirmedSpawn) {
    GameMap const map = makeFlatMap();
    PlayerState const initial_state =
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
    Slice const slice;
    ModeRules const duel = rulesFor(ModeKind::k_duel);

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<ConstraintRequest> constraint_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;

    {
        // Port 0: the OS picks a free ephemeral port, so this never collides
        // with a parallel test run or an actual server on the machine.
        std::jthread host(
            runHostThread, &input_buffer, &session_view_buffer, &respawn_buffer, &identity_buffer,
            &constraint_buffer, &team_buffer, &suicide_buffer, &chat_buffer, &sound_queue,
            &scene_queue, &map, initial_state, slice, identity, ServeSettings{"test", "test", 8},
            /*port=*/0, MovementConstraint{}, duel, /*ctf_overtime_min=*/0,
            /*respawn_delay_s=*/1.0, /*spawn_reservation_distance_m=*/5.0, /*bots=*/0,
            /*bot_team=*/0, /*upnp_enabled=*/false,
            /*replay_buffer=*/nullptr, /*playback_commands=*/nullptr,
            /*spawn_release_buffer=*/nullptr,
            /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr, nullptr);
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
    }  // jthread's destructor requests stop and joins

    LocalPlayerView const view = session_view_buffer.read().local;
    EXPECT_FALSE(view.has_body)
        << "--host must land on the map/spawn picker, not straight into play";
}

// Same scenario, on the listen-host's own ego (runHostThread's setLocalInput path).
TEST(JoinFunnelBypassRegressionTest, ListenHostSpawnsOnTheLoadoutsDefaultSlotNotMelee) {
    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    PlayerState const initial_state = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);
    Slice const slice;
    ModeRules const duel = rulesFor(ModeKind::k_duel);

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<ConstraintRequest> constraint_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;

    {
        std::jthread host(
            runHostThread, &input_buffer, &session_view_buffer, &respawn_buffer, &identity_buffer,
            &constraint_buffer, &team_buffer, &suicide_buffer, &chat_buffer, &sound_queue,
            &scene_queue, &map, initial_state, slice, identity, ServeSettings{"test", "test", 8},
            /*port=*/0, MovementConstraint{}, duel, /*ctf_overtime_min=*/0,
            /*respawn_delay_s=*/1.0, /*spawn_reservation_distance_m=*/5.0, /*bots=*/0,
            /*bot_team=*/0, /*upnp_enabled=*/false,
            /*replay_buffer=*/nullptr, /*playback_commands=*/nullptr,
            /*spawn_release_buffer=*/nullptr,
            /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr, nullptr);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));  // let the session settle
        team_buffer.publish(TeamRequest{/*request_id=*/1, /*team_id=*/1, /*spectate=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        respawn_buffer.publish(RespawnRequest{
            /*request_id=*/1, initial_state,
            Loadout{initial_state.spawn.suit_type, initial_state.spawn.loadout.weapons}, slice,
            Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
    }  // jthread's destructor requests stop and joins

    LocalPlayerView const view = session_view_buffer.read().local;
    ASSERT_TRUE(view.has_body);
    EXPECT_EQ(view.state.live.slots.current, defaultSpawnSlot(loadout.weapons))
        << "a stale bodiless-ego input mirror must not re-equip melee on the host's own spawn";
}

// Same as above, on the listen-host's own ego (runHostThread's setLocalInput path).
TEST(JoinFunnelBypassRegressionTest, ListenHostSpawnsOnTheLoadoutsDefaultSlotOnASecondSpawnToo) {
    GameMap const map = makeFlatMap();
    Loadout const loadout_a = defaultLoadout(suit::SuitType::k_light);
    Loadout const loadout_b = defaultLoadout(suit::SuitType::k_heavy);
    ASSERT_NE(defaultSpawnSlot(loadout_a.weapons), defaultSpawnSlot(loadout_b.weapons))
        << "test setup: the two loadouts must default to different slots";
    PlayerState const spawn_a = makeSpawnState(map, 0.0, 0.0, loadout_a, 0 * ns);
    PlayerState const spawn_b = makeSpawnState(map, 10.0, 0.0, loadout_b, 0 * ns);
    Slice const slice;
    // Both loadouts must be spawnable here: the duel preset caps light and heavy to none.
    ModeRules duel = rulesFor(ModeKind::k_duel);
    duel.suit_cap_thirds = {3, 3, 3};

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<ConstraintRequest> constraint_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;

    {
        std::jthread host(
            runHostThread, &input_buffer, &session_view_buffer, &respawn_buffer, &identity_buffer,
            &constraint_buffer, &team_buffer, &suicide_buffer, &chat_buffer, &sound_queue,
            &scene_queue, &map, spawn_a, slice, identity, ServeSettings{"test", "test", 8},
            /*port=*/0, MovementConstraint{}, duel, /*ctf_overtime_min=*/0,
            /*respawn_delay_s=*/1.0, /*spawn_reservation_distance_m=*/5.0, /*bots=*/0,
            /*bot_team=*/0, /*upnp_enabled=*/false,
            /*replay_buffer=*/nullptr, /*playback_commands=*/nullptr,
            /*spawn_release_buffer=*/nullptr,
            /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr, nullptr);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));  // let the session settle
        team_buffer.publish(TeamRequest{/*request_id=*/1, /*team_id=*/1, /*spectate=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        respawn_buffer.publish(
            RespawnRequest{/*request_id=*/1, spawn_a,
                           Loadout{spawn_a.spawn.suit_type, spawn_a.spawn.loadout.weapons}, slice,
                           Vec3d{1.0, 0.0, 0.0},
                           /*reserve_only=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));

        LocalPlayerView const first = session_view_buffer.read().local;
        ASSERT_TRUE(first.has_body);
        EXPECT_EQ(first.state.live.slots.current, defaultSpawnSlot(loadout_a.weapons));

        respawn_buffer.publish(
            RespawnRequest{/*request_id=*/2, spawn_b,
                           Loadout{spawn_b.spawn.suit_type, spawn_b.spawn.loadout.weapons}, slice,
                           Vec3d{1.0, 0.0, 0.0},
                           /*reserve_only=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
    }  // jthread's destructor requests stop and joins

    LocalPlayerView const second = session_view_buffer.read().local;
    ASSERT_TRUE(second.has_body);
    EXPECT_EQ(second.state.live.slots.current, defaultSpawnSlot(loadout_b.weapons))
        << "the SECOND spawn must also draw its own loadout's default slot on the host's own "
           "ego, not the first spawn's slot nor melee";
}

// Waits up to `budget` for `done(view)` on the latest published view.
template <typename Done>
bool waitForView(SnapshotBuffer<SessionView> const& buffer, Done done,
                 std::chrono::milliseconds budget) {
    auto const deadline = std::chrono::steady_clock::now() + budget;
    while (std::chrono::steady_clock::now() < deadline) {
        if (done(buffer.read())) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return done(buffer.read());
}

// The host's own poll in warmup: its ready standing shows in its view, unchanged (with the same
// receive time) while nothing changes, and a k_toggle_ready request flips own_ready.
TEST(RunHostThreadPollTest, AToggleReadyRequestInWarmupFlipsOwnReady) {
    GameMap const map = makeFlatMap();
    PlayerState const initial_state =
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_medium), 0 * ns);
    Slice const slice;
    ModeRules tdm = rulesFor(ModeKind::k_tdm);
    tdm.warmup_s = 600;  // the warmup outlasts the test

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<ConstraintRequest> constraint_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SnapshotBuffer<PollActionRequest> poll_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;

    std::jthread host(
        runHostThread, &input_buffer, &session_view_buffer, &respawn_buffer, &identity_buffer,
        &constraint_buffer, &team_buffer, &suicide_buffer, &chat_buffer, &sound_queue, &scene_queue,
        &map, initial_state, slice, identity, ServeSettings{"test", "test", 8}, /*port=*/0,
        MovementConstraint{}, tdm, /*ctf_overtime_min=*/0, /*respawn_delay_s=*/1.0,
        /*spawn_reservation_distance_m=*/5.0, /*bots=*/0, /*bot_team=*/0, /*upnp_enabled=*/false,
        /*replay_buffer=*/nullptr, /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
        /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr, &poll_buffer);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    team_buffer.publish(TeamRequest{/*request_id=*/1, /*team_id=*/1, /*spectate=*/false});
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    respawn_buffer.publish(
        RespawnRequest{/*request_id=*/1, initial_state,
                       Loadout{initial_state.spawn.suit_type, initial_state.spawn.loadout.weapons},
                       slice, Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});

    ASSERT_TRUE(waitForView(
        session_view_buffer,
        [](SessionView const& v) { return v.poll.state.ready && v.poll.state.ready->own_counts; },
        std::chrono::milliseconds(2000)))
        << "the counting host never saw its warmup ready standing";
    PollView const before = session_view_buffer.read().poll;
    EXPECT_FALSE(before.state.vote.has_value());
    EXPECT_FALSE(before.state.ready->own_ready);

    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    PollView const still = session_view_buffer.read().poll;
    EXPECT_EQ(still.state, before.state);
    EXPECT_EQ(still.received_at_ns, before.received_at_ns)
        << "an unchanged standing must keep its receive time";

    poll_buffer.publish(PollActionRequest{.request_id = 1, .action = PollAction::k_toggle_ready});
    EXPECT_TRUE(waitForView(
        session_view_buffer,
        [](SessionView const& v) { return v.poll.state.ready && v.poll.state.ready->own_ready; },
        std::chrono::milliseconds(2000)))
        << "k_toggle_ready never made the host ready";
    PollView const after = session_view_buffer.read().poll;
    EXPECT_GE(after.received_at_ns, before.received_at_ns);
}

// The host sees the list it sends: itself until it picks a team.
TEST(RunHostThreadSpectatorsTest, TheHostIsOnItsOwnViewsListUntilItPicksATeam) {
    GameMap const map = makeFlatMap();
    PlayerState const initial_state =
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_medium), 0 * ns);
    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<ConstraintRequest> constraint_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity identity;
    identity.name = "hosty";

    std::jthread host(
        runHostThread, &input_buffer, &session_view_buffer, &respawn_buffer, &identity_buffer,
        &constraint_buffer, &team_buffer, &suicide_buffer, &chat_buffer, &sound_queue, &scene_queue,
        &map, initial_state, Slice{}, identity, ServeSettings{"test", "test", 8},
        /*port=*/0, MovementConstraint{}, rulesFor(ModeKind::k_ctf), /*ctf_overtime_min=*/0,
        /*respawn_delay_s=*/1.0, /*spawn_reservation_distance_m=*/5.0, /*bots=*/0, /*bot_team=*/0,
        /*upnp_enabled=*/false, /*replay_buffer=*/nullptr, /*playback_commands=*/nullptr,
        /*spawn_release_buffer=*/nullptr, /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr,
        nullptr, nullptr);
    auto const shows = [&](SpectatorList const& list) {
        return waitForView(
            session_view_buffer, [&](SessionView const& v) { return *v.spectators == list; },
            std::chrono::seconds(3));
    };
    EXPECT_TRUE(shows({.total = 1, .names = {"hosty"}}));
    team_buffer.publish(TeamRequest{/*request_id=*/1, /*team_id=*/1, /*spectate=*/false});
    EXPECT_TRUE(shows({}));
    team_buffer.publish(TeamRequest{/*request_id=*/2, /*team_id=*/0, /*spectate=*/true});
    EXPECT_TRUE(shows({.total = 1, .names = {"hosty"}}));
}

std::optional<std::uint16_t> freeUdpPort() {
    try {
        UdpChannel probe(0);
        return probe.localPort();
    } catch (std::exception const&) {
        return std::nullopt;
    }
}

// The answer of the server on loopback `port` to the browser's info query, asked every 100 ms;
// nullopt after 5 s.
std::optional<ServerInfoData> askServerInfo(std::uint16_t port) {
    UdpChannel browser(0);
    browser.connectTo("127.0.0.1", port);
    auto const deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (std::chrono::steady_clock::now() < deadline) {
        browser.sendQuery(encodeServerInfoRequest());
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        for (auto const& [from, datagram] : browser.receive()) {
            if (!datagram.empty() && messageType(datagram) == MessageType::k_server_info) {
                return decodeServerInfo(datagram);
            }
        }
    }
    return std::nullopt;
}

// ServeSettings::max_spectators reaches the listen host, which advertises it beside max_players.
TEST(RunHostThreadServerInfoTest, TheConfiguredSpectatorPlacesAreAdvertised) {
    std::optional<std::uint16_t> const port = freeUdpPort();
    if (!port) GTEST_SKIP() << "no loopback UDP here";
    GameMap const map = makeFlatMap();
    PlayerState const initial_state =
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_medium), 0 * ns);
    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<ConstraintRequest> constraint_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    ServeSettings settings{"test", "test", 8};
    settings.max_spectators = k_default_max_spectators + 3;

    std::jthread host(
        runHostThread, &input_buffer, &session_view_buffer, &respawn_buffer, &identity_buffer,
        &constraint_buffer, &team_buffer, &suicide_buffer, &chat_buffer, &sound_queue, &scene_queue,
        &map, initial_state, Slice{}, PlayerIdentity{}, settings, *port, MovementConstraint{},
        rulesFor(ModeKind::k_ctf), /*ctf_overtime_min=*/0,
        /*respawn_delay_s=*/1.0, /*spawn_reservation_distance_m=*/5.0, /*bots=*/0, /*bot_team=*/0,
        /*upnp_enabled=*/false, /*replay_buffer=*/nullptr, /*playback_commands=*/nullptr,
        /*spawn_release_buffer=*/nullptr, /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr,
        nullptr, nullptr);
    std::optional<ServerInfoData> const info = askServerInfo(*port);
    ASSERT_TRUE(info) << "the host never answered";
    EXPECT_EQ(info->max_players, settings.max_players);
    EXPECT_EQ(info->max_spectators, settings.max_spectators);
}

// The world a /restart rebuilds is another one: the host's own view changes both epochs.
TEST(RunHostThreadEpochTest, ARestartChangesBothEpochs) {
    GameMap const map = makeFlatMap();
    PlayerState const initial_state =
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_medium), 0 * ns);
    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<ConstraintRequest> constraint_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;

    std::jthread host(
        runHostThread, &input_buffer, &session_view_buffer, &respawn_buffer, &identity_buffer,
        &constraint_buffer, &team_buffer, &suicide_buffer, &chat_buffer, &sound_queue, &scene_queue,
        &map, initial_state, Slice{}, PlayerIdentity{}, ServeSettings{"test", "test", 8},
        /*port=*/0, MovementConstraint{}, rulesFor(ModeKind::k_ffa), /*ctf_overtime_min=*/0,
        /*respawn_delay_s=*/1.0, /*spawn_reservation_distance_m=*/5.0, /*bots=*/0, /*bot_team=*/0,
        /*upnp_enabled=*/false, /*replay_buffer=*/nullptr, /*playback_commands=*/nullptr,
        /*spawn_release_buffer=*/nullptr, /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr,
        nullptr, nullptr);
    auto const ticking = [](SessionView const& v) { return toNanos(v.world_tick) > 0; };
    ASSERT_TRUE(waitForView(session_view_buffer, ticking, std::chrono::seconds(3)))
        << "the session never started ticking";
    SessionView const before = session_view_buffer.read();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    ASSERT_EQ(session_view_buffer.read().world_epoch, before.world_epoch) << "nothing happened yet";

    chat_buffer.publish(ChatRequest{1, ChatScope::k_all, "/restart"});
    EXPECT_TRUE(waitForView(
        session_view_buffer,
        [&](SessionView const& v) { return v.world_epoch != before.world_epoch; },
        std::chrono::seconds(3)));
    EXPECT_NE(session_view_buffer.read().round_epoch, before.round_epoch);
}

}  // namespace
}  // namespace unbound
