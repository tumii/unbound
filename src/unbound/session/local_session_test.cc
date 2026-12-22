/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/local_session.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/tutorial/course.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/poll_state.hpp"
#include "unbound/profile/profile_data.hpp"
#include "unbound/profile/thread_profile.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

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

TEST(JoinFunnelBypassRegressionTest, LocalPlayIsBodilessUntilAConfirmedSpawn) {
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
        // A nonzero simulated_ping_ms exercises the client-predicted simulated-ping path.
        std::jthread physics(runPhysicsThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                             &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer,
                             &chat_buffer, &sound_queue, &scene_queue, &map, std::string("test"),
                             initial_state, slice, identity, duel, /*ctf_overtime_min=*/0,
                             /*respawn_delay_s=*/1.0, /*bots=*/0, /*bot_team=*/0,
                             /*simulated_ping_ms=*/60, tutorial::TutorialChannels{}, nullptr,
                             /*spawn_release_buffer=*/nullptr, nullptr, nullptr, nullptr, nullptr,
                             std::nullopt);
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
    }  // jthread's destructor requests stop and joins

    LocalPlayerView const view = session_view_buffer.read().local;
    EXPECT_FALSE(view.has_body)
        << "no TeamRequest/RespawnRequest was ever sent -- the funnel was never walked";
}

// The configured simulated ping reaches the published SessionView: 0 renders the server
// directly (ping unavailable, the HUD's "local"), a positive value is the round-trip shown.
NetworkPing publishedPingFor(int simulated_ping_ms) {
    GameMap const map = makeFlatMap();
    PlayerState const initial_state =
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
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
    {
        std::jthread physics(runPhysicsThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                             &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer,
                             &chat_buffer, &sound_queue, &scene_queue, &map, std::string("test"),
                             initial_state, Slice{}, PlayerIdentity{}, rulesFor(ModeKind::k_ffa),
                             /*ctf_overtime_min=*/0, /*respawn_delay_s=*/1.0, /*bots=*/0,
                             /*bot_team=*/0, simulated_ping_ms, tutorial::TutorialChannels{},
                             nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, std::nullopt);
        auto const deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        std::int64_t const first = toNanos(session_view_buffer.read().world_tick);
        while (toNanos(session_view_buffer.read().world_tick) == first &&
               std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    return session_view_buffer.read().ping;
}

TEST(RunPhysicsThreadPingTest, ZeroPingPublishesNoPing) {
    EXPECT_FALSE(publishedPingFor(0).available);
}

TEST(RunPhysicsThreadPingTest, PositivePingPublishesTheConfiguredRoundTrip) {
    NetworkPing const ping = publishedPingFor(80);
    EXPECT_TRUE(ping.available);
    EXPECT_EQ(ping.rtt_ms, 80.0);
}

// The time-scale smoke scenario through runPhysicsThread itself: a paused time scale stops
// the published world tick, resuming lets it advance again. Only equality and ordering are
// asserted, never a tick count per wall time.
TEST(RunPhysicsThreadTimeScaleTest, PauseFreezesTheWorldTickAndResumeAdvancesIt) {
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
    SnapshotBuffer<app::TimeScale> time_scale_buffer;
    time_scale_buffer.publish(app::TimeScale{});
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;

    TickPoint paused_a;
    TickPoint paused_b;
    TickPoint resumed;
    SoundScene live_scene;
    SoundScene paused_scene;
    SoundScene resumed_scene;
    {
        std::jthread physics(runPhysicsThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                             &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer,
                             &chat_buffer, &sound_queue, &scene_queue, &map, std::string("test"),
                             initial_state, slice, identity, duel,
                             /*ctf_overtime_min=*/0, /*respawn_delay_s=*/1.0, /*bots=*/0,
                             /*bot_team=*/0, /*simulated_ping_ms=*/60, tutorial::TutorialChannels{},
                             &time_scale_buffer,
                             /*spawn_release_buffer=*/nullptr, nullptr, nullptr, nullptr, nullptr,
                             std::nullopt);
        // Deadline polling (5 s cap) instead of fixed waits, so a loaded machine cannot flake it.
        auto const deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        auto const tick_now = [&] { return toNanos(session_view_buffer.read().world_tick); };
        auto const poll = [&](auto const& done) {
            while (!done() && std::chrono::steady_clock::now() < deadline) {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            return done();
        };
        // The session runs: its tick advances and a live scene is out.
        std::int64_t const first = tick_now();
        ASSERT_TRUE(poll([&] { return tick_now() > first && scene_queue.read().tape.rate == 1.0; }))
            << "the session never started ticking";
        live_scene = scene_queue.read();

        time_scale_buffer.publish(app::TimeScale{100, true});
        // The pause has taken hold once the tick is stable across two reads 20 ms apart.
        ASSERT_TRUE(poll([&] {
            std::int64_t const before = tick_now();
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            return tick_now() == before && scene_queue.read().tape.rate == 0.0;
        })) << "the pause never took hold";
        paused_a = session_view_buffer.read().world_tick;
        paused_scene = scene_queue.read();
        // A freeze check can only miss, never flake, so it stays a plain sleep.
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        paused_b = session_view_buffer.read().world_tick;

        time_scale_buffer.publish(app::TimeScale{100, false});
        std::int64_t const paused_tick = toNanos(paused_b);
        EXPECT_TRUE(poll([&] {
            return tick_now() > paused_tick && scene_queue.read().tape.rate == 1.0;
        })) << "the session never resumed";
        resumed = session_view_buffer.read().world_tick;
        resumed_scene = scene_queue.read();
    }  // jthread's destructor requests stop and joins

    EXPECT_EQ(toNanos(paused_b), toNanos(paused_a)) << "no tick may run while paused";
    EXPECT_GT(toNanos(resumed), toNanos(paused_b)) << "ticks must resume after unpausing";
    EXPECT_EQ(live_scene.tape.rate, 1.0);
    EXPECT_EQ(paused_scene.tape.rate, 0.0);
    EXPECT_TRUE(paused_scene.loops.empty());
    EXPECT_EQ(paused_scene.tape.epoch_ns, live_scene.tape.epoch_ns);
    EXPECT_EQ(resumed_scene.tape.rate, 1.0);
    EXPECT_EQ(resumed_scene.tape.epoch_ns, live_scene.tape.epoch_ns);
}

// A paused local session still records frames (holding only session.requests) and keeps
// republishing its live profile, while the world tick stays frozen.
TEST(RunPhysicsThreadProfileTest, PausedIterationsKeepPublishingTheLiveProfile) {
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
    SnapshotBuffer<app::TimeScale> time_scale_buffer;
    time_scale_buffer.publish(app::TimeScale{});
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;
    profile::ThreadProfile session_profile(profile::ThreadProfileSettings{"session", {}, 0, {}});

    TickPoint paused_a;
    TickPoint paused_b;
    std::shared_ptr<profile::LiveProfile const> profile_a;
    std::shared_ptr<profile::LiveProfile const> profile_b;
    {
        std::jthread physics(runPhysicsThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                             &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer,
                             &chat_buffer, &sound_queue, &scene_queue, &map, std::string("test"),
                             initial_state, slice, identity, duel,
                             /*ctf_overtime_min=*/0, /*respawn_delay_s=*/1.0, /*bots=*/0,
                             /*bot_team=*/0, /*simulated_ping_ms=*/60, tutorial::TutorialChannels{},
                             &time_scale_buffer,
                             /*spawn_release_buffer=*/nullptr, &session_profile, nullptr, nullptr,
                             nullptr, std::nullopt);
        auto const deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        auto const poll = [&](auto const& done) {
            while (!done() && std::chrono::steady_clock::now() < deadline) {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            return done();
        };
        ASSERT_TRUE(poll([&] { return session_view_buffer.read().session_profile != nullptr; }))
            << "the running session never published a live profile";
        time_scale_buffer.publish(app::TimeScale{100, true});
        auto const tick_now = [&] { return toNanos(session_view_buffer.read().world_tick); };
        ASSERT_TRUE(poll([&] {
            std::int64_t const before = tick_now();
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            return tick_now() == before;
        })) << "the pause never took hold";
        SessionView const a = session_view_buffer.read();
        paused_a = a.world_tick;
        profile_a = a.session_profile;
        poll([&] { return session_view_buffer.read().session_profile != profile_a; });
        SessionView const b = session_view_buffer.read();
        paused_b = b.world_tick;
        profile_b = b.session_profile;
    }

    EXPECT_EQ(toNanos(paused_b), toNanos(paused_a)) << "no tick may run while paused";
    ASSERT_NE(profile_a, nullptr);
    ASSERT_NE(profile_b, nullptr);
    EXPECT_NE(profile_b, profile_a) << "the live profile must be republished while paused";

    profile::ThreadCapture const capture = session_profile.capture();
    ASSERT_FALSE(capture.frames.empty());
    profile::FrameRecord const& last = capture.frames.back();
    ASSERT_EQ(last.scopes.size(), 1u);
    EXPECT_EQ(last.scopes[0].name, "session.requests");
}

// The concrete trigger behind the join-funnel bypass: "picking a TEAM
// spawns you immediately -- the loadout and spawn-point steps are skipped
// entirely." A team pick alone (no RespawnRequest -- loadout/spawn-point
// never confirmed) must leave the session bodiless.
TEST(JoinFunnelBypassRegressionTest, LocalPlayIsBodilessAfterATeamPickAloneInDuelMode) {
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
        std::jthread physics(runPhysicsThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                             &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer,
                             &chat_buffer, &sound_queue, &scene_queue, &map, std::string("test"),
                             initial_state, slice, identity, duel, /*ctf_overtime_min=*/0,
                             /*respawn_delay_s=*/1.0, /*bots=*/0, /*bot_team=*/0,
                             /*simulated_ping_ms=*/60, tutorial::TutorialChannels{}, nullptr,
                             /*spawn_release_buffer=*/nullptr, nullptr, nullptr, nullptr, nullptr,
                             std::nullopt);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));  // let the session settle
        // The funnel's team step alone -- the exact click reported in (b),
        // with no loadout/spawn-point confirm following it.
        team_buffer.publish(TeamRequest{/*request_id=*/1, /*team_id=*/1, /*spectate=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
    }  // jthread's destructor requests stop and joins

    LocalPlayerView const view = session_view_buffer.read().local;
    EXPECT_FALSE(view.has_body) << "a team pick alone must not skip loadout and spawn-point";
}

// The offline session's join starts the ego on the spectator team: in a team mode, with no team
// request ever sent, the published view reports k_spectator_team and no body.
TEST(JoinFunnelBypassRegressionTest, LocalPlayStartsTheEgoOnTheSpectatorTeamInATeamMode) {
    GameMap const map = makeFlatMap();
    PlayerState const initial_state =
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
    Slice const slice;
    ModeRules const tdm = rulesFor(ModeKind::k_tdm);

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
        std::jthread physics(runPhysicsThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                             &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer,
                             &chat_buffer, &sound_queue, &scene_queue, &map, std::string("test"),
                             initial_state, slice, identity, tdm, /*ctf_overtime_min=*/0,
                             /*respawn_delay_s=*/1.0, /*bots=*/0, /*bot_team=*/0,
                             /*simulated_ping_ms=*/60, tutorial::TutorialChannels{}, nullptr,
                             /*spawn_release_buffer=*/nullptr, nullptr, nullptr, nullptr, nullptr,
                             std::nullopt);
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
    }  // jthread's destructor requests stop and joins

    LocalPlayerView const view = session_view_buffer.read().local;
    EXPECT_EQ(view.server_team, k_spectator_team);
    EXPECT_FALSE(view.has_body);
}

// Regression for "we still spawn with melee equipped, always": nothing is ever published to
// input_buffer, mirroring a render
// thread that has not run a single frame since the spawn -- so the input runPhysicsThread
// consumes on the spawn's own tick is LatchedInputBuffer's untouched default. Its select_slot is
// an empty edge, so it can never read as a switch to melee.
TEST(JoinFunnelBypassRegressionTest, LocalPlaySpawnsOnTheLoadoutsDefaultSlotNotMelee) {
    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    PlayerState const initial_state = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);
    ASSERT_NE(initial_state.live.slots.current, static_cast<std::uint8_t>(InventorySlot::k_melee))
        << "test setup: the default loadout must not itself default to melee";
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
        std::jthread physics(runPhysicsThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                             &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer,
                             &chat_buffer, &sound_queue, &scene_queue, &map, std::string("test"),
                             initial_state, slice, identity, duel, /*ctf_overtime_min=*/0,
                             /*respawn_delay_s=*/1.0, /*bots=*/0, /*bot_team=*/0,
                             /*simulated_ping_ms=*/60, tutorial::TutorialChannels{}, nullptr,
                             /*spawn_release_buffer=*/nullptr, nullptr, nullptr, nullptr, nullptr,
                             std::nullopt);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));  // let the session settle
        team_buffer.publish(TeamRequest{/*request_id=*/1, /*team_id=*/1, /*spectate=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        // The funnel's own confirm: no input_buffer publish ever happens, so runPhysicsThread's
        // very own render-side mirror stays at its all-default (bodiless) value throughout.
        respawn_buffer.publish(RespawnRequest{
            /*request_id=*/1, initial_state,
            Loadout{initial_state.spawn.suit_type, initial_state.spawn.loadout.weapons}, slice,
            Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
    }  // jthread's destructor requests stop and joins

    LocalPlayerView const view = session_view_buffer.read().local;
    ASSERT_TRUE(view.has_body);
    EXPECT_EQ(view.state.live.slots.current, defaultSpawnSlot(loadout.weapons))
        << "a stale bodiless-ego input mirror must not re-equip melee on spawn";
}

// The contract is "EVERY spawn", not just the first one a session ever
// sees: a second RespawnRequest (still with input_buffer never touched) must land on ITS OWN
// loadout's default slot too, not stick at the first spawn's slot nor fall back to melee. The two
// loadouts are picked to have provably different default slots, so a fix that merely reused
// whatever slot the first spawn armed the override with would be caught.
TEST(JoinFunnelBypassRegressionTest, LocalPlaySpawnsOnTheLoadoutsDefaultSlotOnASecondSpawnToo) {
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
        std::jthread physics(runPhysicsThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                             &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer,
                             &chat_buffer, &sound_queue, &scene_queue, &map, std::string("test"),
                             spawn_a, slice, identity, duel, /*ctf_overtime_min=*/0,
                             /*respawn_delay_s=*/1.0, /*bots=*/0, /*bot_team=*/0,
                             /*simulated_ping_ms=*/60, tutorial::TutorialChannels{}, nullptr,
                             /*spawn_release_buffer=*/nullptr, nullptr, nullptr, nullptr, nullptr,
                             std::nullopt);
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

        // A second respawn (e.g. died and re-picked) -- a distinct request_id, still no
        // input_buffer publish at all.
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
        << "the SECOND spawn must also draw its own loadout's default slot, not the first "
           "spawn's slot nor melee";
}

// In local play the ego throws a grenade, suicides and
// respawns; the respawned ego's pouch is still short (dying does not refill it).
TEST(RunPhysicsThreadPouchTest, RespawnAfterASuicideKeepsTheSpentPouch) {
    GameMap const map = makeFlatMap();
    PlayerState const spawn =
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_heavy), 0 * ns);
    std::uint8_t const capacity = armCapacity(spawn.spawn.suit_type, spawn.live.arm.item);
    Slice const slice;
    ModeRules const roam = rulesFor(ModeKind::k_roam);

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
    auto const request_spawn = [&](std::uint64_t request_id) {
        respawn_buffer.publish(RespawnRequest{
            request_id, spawn, Loadout{spawn.spawn.suit_type, spawn.spawn.loadout.weapons}, slice,
            Vec3d{1.0, 0.0, 0.0},
            /*reserve_only=*/false});
    };

    std::uint8_t after_throw = capacity;
    bool died = false;
    {
        std::jthread physics(runPhysicsThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                             &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer,
                             &chat_buffer, &sound_queue, &scene_queue, &map, std::string("test"),
                             spawn, slice, identity, roam, /*ctf_overtime_min=*/0,
                             /*respawn_delay_s=*/0.0, /*bots=*/0, /*bot_team=*/0,
                             /*simulated_ping_ms=*/60, tutorial::TutorialChannels{}, nullptr,
                             /*spawn_release_buffer=*/nullptr, nullptr, nullptr, nullptr, nullptr,
                             std::nullopt);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        team_buffer.publish(TeamRequest{/*request_id=*/1, /*team_id=*/0, /*spectate=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        request_spawn(1);
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
        ASSERT_TRUE(session_view_buffer.read().local.has_body);

        // Hold the throw key past the arm's spin-up, then release it.
        PlayerInputState in;
        in.intents.throw_held = true;
        in.controls.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 3000 * mm};
        for (int i = 0; i < 100; ++i) {
            input_buffer.publish(in);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        in.intents.throw_held = false;
        input_buffer.publish(in);
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        after_throw = session_view_buffer.read().local.state.live.arm.items_ready;

        suicide_buffer.publish(SuicideRequest{/*request_id=*/1});
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
        died = session_view_buffer.read().local_death.count > 0;
        request_spawn(2);
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
    }  // jthread's destructor requests stop and joins

    ASSERT_LT(after_throw, capacity) << "test setup: the throw must spend a grenade";
    EXPECT_TRUE(died) << "test setup: the suicide must kill the ego";
    LocalPlayerView const respawned = session_view_buffer.read().local;
    ASSERT_TRUE(respawned.has_body);
    EXPECT_LT(respawned.state.live.arm.items_ready, capacity) << "dying must not refill the pouch";
}

// Local play on the simulated-ping path carries the ego's authored actions to the server: a
// weapon-slot switch still holds 2 s later, long after the client stops re-applying an action
// the server has not taken.
TEST(RunPhysicsThreadActionsTest, AnEgoSlotSwitchUnderSimulatedPingIsKeptByTheServer) {
    GameMap const map = makeFlatMap();
    PlayerState const spawn =
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_medium), 0 * ns);
    auto const melee = static_cast<std::uint8_t>(InventorySlot::k_melee);
    ASSERT_NE(spawn.live.slots.current, melee) << "test setup: the spawn slot must not be melee";
    Slice const slice;
    ModeRules const roam = rulesFor(ModeKind::k_roam);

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

    bool spawned = false;
    {
        std::jthread physics(runPhysicsThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                             &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer,
                             &chat_buffer, &sound_queue, &scene_queue, &map, std::string("test"),
                             spawn, slice, identity, roam, /*ctf_overtime_min=*/0,
                             /*respawn_delay_s=*/0.0, /*bots=*/0, /*bot_team=*/0,
                             /*simulated_ping_ms=*/60, tutorial::TutorialChannels{}, nullptr,
                             /*spawn_release_buffer=*/nullptr, nullptr, nullptr, nullptr, nullptr,
                             std::nullopt);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        team_buffer.publish(TeamRequest{/*request_id=*/1, /*team_id=*/0, /*spectate=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        respawn_buffer.publish(RespawnRequest{
            /*request_id=*/1, spawn, Loadout{spawn.spawn.suit_type, spawn.spawn.loadout.weapons},
            slice, Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
        spawned = session_view_buffer.read().local.has_body;

        PlayerInputState in;
        in.intents.select_slot = melee;
        input_buffer.publish(in);
        std::this_thread::sleep_for(std::chrono::milliseconds(2000));
    }  // jthread's destructor requests stop and joins

    ASSERT_TRUE(spawned) << "test setup: the ego must spawn";
    LocalPlayerView const view = session_view_buffer.read().local;
    ASSERT_TRUE(view.has_body);
    EXPECT_EQ(view.state.live.slots.current, melee) << "the server never took the switch";
}

// Local play on the simulated-ping path with no spawn hold: an ego standing still with no input
// is never corrected, so its published body carries no render offset and no sub-tick saw-tooth
// (position == prev_position exactly).
TEST(RunPhysicsThreadSmoothingTest, AnUncorrectedStandingEgoPublishesPositionEqualToPrev) {
    GameMap const map = makeFlatMap();
    PlayerState const spawn =
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
    Slice const slice;
    ModeRules const roam = rulesFor(ModeKind::k_roam);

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

    LocalPlayerView last;
    {
        std::jthread physics(runPhysicsThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                             &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer,
                             &chat_buffer, &sound_queue, &scene_queue, &map, std::string("test"),
                             spawn, slice, identity, roam, /*ctf_overtime_min=*/0,
                             /*respawn_delay_s=*/0.0, /*bots=*/0, /*bot_team=*/0,
                             /*simulated_ping_ms=*/60, tutorial::TutorialChannels{}, nullptr,
                             /*spawn_release_buffer=*/nullptr, nullptr, nullptr, nullptr, nullptr,
                             std::nullopt);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        team_buffer.publish(TeamRequest{/*request_id=*/1, /*team_id=*/0, /*spectate=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        respawn_buffer.publish(
            RespawnRequest{1, spawn, Loadout{spawn.spawn.suit_type, spawn.spawn.loadout.weapons},
                           slice, Vec3d{1.0, 0.0, 0.0},
                           /*reserve_only=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
        ASSERT_TRUE(session_view_buffer.read().local.has_body) << "test setup: the ego spawned";

        // The spawn drops the ego onto the ground: wait until its published position is
        // unchanged over several consecutive frames (landed and at rest).
        auto const same_point = [](Vec3Point<ExactLength> const& a,
                                   Vec3Point<ExactLength> const& b) {
            return a.x == b.x && a.y == b.y && a.z == b.z;
        };
        auto const deadline = std::chrono::steady_clock::now() + std::chrono::seconds(8);
        Vec3Point<ExactLength> previous = session_view_buffer.read().local.state.live.body.position;
        int still_frames = 0;
        while (still_frames < 20 && std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            Vec3Point<ExactLength> const now =
                session_view_buffer.read().local.state.live.body.position;
            still_frames = same_point(now, previous) ? still_frames + 1 : 0;
            previous = now;
        }
        ASSERT_GE(still_frames, 20) << "test setup: the ego never came to rest within 8 s";

        // Standing still: every published frame over the next second has position ==
        // prev_position exactly.
        for (int i = 0; i < 100; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            last = session_view_buffer.read().local;
            ASSERT_TRUE(last.has_body);
            EXPECT_QUANTITY_EQ(last.state.live.body.position.x,
                               last.state.live.body.prev_position.x)
                << "frame " << i;
            EXPECT_QUANTITY_EQ(last.state.live.body.position.y,
                               last.state.live.body.prev_position.y)
                << "frame " << i;
            EXPECT_QUANTITY_EQ(last.state.live.body.position.z,
                               last.state.live.body.prev_position.z)
                << "frame " << i;
            if (::testing::Test::HasFailure()) break;
        }
    }  // jthread's destructor requests stop and joins
}

// A frame that issues a constraint and then a respawn: the respawn supersedes the constraint, so
// a clamped ego ends up clamped to the respawn's slice, not the constraint's stale plane.
TEST(RunPhysicsThreadConstraintTest, ARespawnSupersedesAConstraintOfTheSameFrame) {
    GameMap const map = makeFlatMap();
    PlayerState const spawn =
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
    Slice const respawn_slice{Vec3d{0.0, 0.0, 0.0}, Vec3d{1.0, 0.0, 0.0}};
    Slice const stale_plane{Vec3d{0.0, 0.0, 0.0}, Vec3d{0.0, 1.0, 0.0}};
    ModeRules const roam = rulesFor(ModeKind::k_roam);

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
    auto const request_spawn = [&](std::uint64_t request_id) {
        respawn_buffer.publish(RespawnRequest{
            request_id, spawn, Loadout{spawn.spawn.suit_type, spawn.spawn.loadout.weapons},
            respawn_slice, Vec3d{1.0, 0.0, 0.0},
            /*reserve_only=*/false});
    };

    {
        std::jthread physics(runPhysicsThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                             &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer,
                             &chat_buffer, &sound_queue, &scene_queue, &map, std::string("test"),
                             spawn, respawn_slice, identity, roam, /*ctf_overtime_min=*/0,
                             /*respawn_delay_s=*/0.0, /*bots=*/0, /*bot_team=*/0,
                             /*simulated_ping_ms=*/0, tutorial::TutorialChannels{}, nullptr,
                             /*spawn_release_buffer=*/nullptr, nullptr, nullptr, nullptr, nullptr,
                             std::nullopt);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        team_buffer.publish(TeamRequest{/*request_id=*/1, /*team_id=*/0, /*spectate=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        request_spawn(1);
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
        ASSERT_TRUE(session_view_buffer.read().local.has_body);

        constraint_buffer.publish(ConstraintRequest{/*request_id=*/1, clampedTo(stale_plane)});
        request_spawn(2);
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
    }  // jthread's destructor requests stop and joins

    MovementConstraint const constraint = session_view_buffer.read().constraint;
    ASSERT_TRUE(constraint.clamped());
    EXPECT_DOUBLE_EQ(constraint.slice().direction.x, respawn_slice.direction.x);
    EXPECT_DOUBLE_EQ(constraint.slice().direction.y, respawn_slice.direction.y);
}

// tutorScoreRow's doc: the tutor's row is a zero-count spectator row.
TEST(TutorScoreRowTest, IsTheTutorOnTheSpectatorTeamWithEveryCountZero) {
    PlayerScore const row = tutorScoreRow();
    EXPECT_EQ(row.agent_id, tutorial::k_tutor_agent_id);
    EXPECT_EQ(row.team_id, k_spectator_team);
    EXPECT_EQ(row.kills, 0);
    EXPECT_EQ(row.deaths, 0);
    EXPECT_EQ(row.damage_dealt, 0);
    EXPECT_EQ(row.damage_taken, 0);
    EXPECT_EQ(row.top_speed_mm_s, 0);
    EXPECT_EQ(row.captures, 0);
    EXPECT_EQ(row.returns, 0);
    EXPECT_EQ(row.score, 0);
}

// Local play has no poll: a poll action is taken and dropped, and the view's poll stays empty.
TEST(RunPhysicsThreadPollTest, APollActionLeavesThePublishedPollEmpty) {
    GameMap const map = makeFlatMap();
    PlayerState const initial_state =
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
    Slice const slice;
    ModeRules const tdm = rulesFor(ModeKind::k_tdm);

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

    {
        std::jthread physics(runPhysicsThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                             &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer,
                             &chat_buffer, &sound_queue, &scene_queue, &map, std::string("test"),
                             initial_state, slice, identity, tdm, /*ctf_overtime_min=*/0,
                             /*respawn_delay_s=*/1.0, /*bots=*/0, /*bot_team=*/0,
                             /*simulated_ping_ms=*/60, tutorial::TutorialChannels{}, nullptr,
                             /*spawn_release_buffer=*/nullptr, nullptr, nullptr, &poll_buffer,
                             nullptr, std::nullopt);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        poll_buffer.publish(
            PollActionRequest{.request_id = 1, .action = PollAction::k_toggle_ready});
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        poll_buffer.publish(PollActionRequest{.request_id = 2, .action = PollAction::k_vote_yes});
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
        EXPECT_EQ(session_view_buffer.read().poll.state, PollState{});
    }  // jthread's destructor requests stop and joins

    EXPECT_EQ(session_view_buffer.read().poll.state, PollState{});
}

// A typed /record reaches runPhysicsThread through the chat buffer and comes back on the
// session view's chat as a server line: a bare /record reports "not recording", a /record start
// is answered "local play does not record".
TEST(RunPhysicsThreadChatTest, RecordLinesAreAnsweredInTheSessionChat) {
    GameMap const map = makeFlatMap();
    PlayerState const initial_state =
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
    Slice const slice;
    ModeRules const roam = rulesFor(ModeKind::k_roam);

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

    auto const has_server_line = [&](std::string const& text) {
        std::shared_ptr<std::vector<ChatLineTag> const> const chat =
            session_view_buffer.read().chat;
        return chat != nullptr && std::ranges::any_of(*chat, [&](ChatLineTag const& line) {
                   return line.from_agent == k_server_chat_agent_id && line.text == text;
               });
    };
    bool status_answered = false;
    bool start_answered = false;
    {
        std::jthread physics(runPhysicsThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                             &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer,
                             &chat_buffer, &sound_queue, &scene_queue, &map, std::string("test"),
                             initial_state, slice, identity, roam, /*ctf_overtime_min=*/0,
                             /*respawn_delay_s=*/1.0, /*bots=*/0, /*bot_team=*/0,
                             /*simulated_ping_ms=*/60, tutorial::TutorialChannels{}, nullptr,
                             /*spawn_release_buffer=*/nullptr, nullptr, nullptr, nullptr, nullptr,
                             std::nullopt);
        auto const deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        auto const poll = [&](auto const& done) {
            while (!done() && std::chrono::steady_clock::now() < deadline) {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            return done();
        };
        chat_buffer.publish(ChatRequest{1, ChatScope::k_all, "/record"});
        status_answered = poll([&] { return has_server_line("not recording"); });
        chat_buffer.publish(ChatRequest{2, ChatScope::k_all, "/record start"});
        start_answered = poll([&] { return has_server_line("local play does not record"); });
    }  // jthread's destructor requests stop and joins

    EXPECT_TRUE(status_answered) << "a bare /record must report the recording status";
    EXPECT_TRUE(start_answered) << "/record start must be answered, not executed";
}

// The world a /restart rebuilds is another one: the published view changes both epochs.
TEST(RunPhysicsThreadEpochTest, ARestartChangesBothEpochs) {
    GameMap const map = makeFlatMap();
    PlayerState const initial_state =
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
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

    std::jthread physics(runPhysicsThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                         &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer,
                         &chat_buffer, &sound_queue, &scene_queue, &map, std::string("test"),
                         initial_state, Slice{}, PlayerIdentity{}, rulesFor(ModeKind::k_ffa),
                         /*ctf_overtime_min=*/0, /*respawn_delay_s=*/1.0, /*bots=*/0,
                         /*bot_team=*/0, /*simulated_ping_ms=*/0, tutorial::TutorialChannels{},
                         nullptr, /*spawn_release_buffer=*/nullptr, nullptr, nullptr, nullptr,
                         nullptr, std::nullopt);
    auto const poll = [&](auto const& done) {
        auto const deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (!done() && std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return done();
    };
    ASSERT_TRUE(poll([&] { return toNanos(session_view_buffer.read().world_tick) > 0; }))
        << "the session never started ticking";
    SessionView const before = session_view_buffer.read();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    ASSERT_EQ(session_view_buffer.read().world_epoch, before.world_epoch) << "nothing happened yet";

    chat_buffer.publish(ChatRequest{1, ChatScope::k_all, "/restart"});
    EXPECT_TRUE(poll([&] { return session_view_buffer.read().world_epoch != before.world_epoch; }));
    EXPECT_NE(session_view_buffer.read().round_epoch, before.round_epoch);
}

}  // namespace
}  // namespace unbound
