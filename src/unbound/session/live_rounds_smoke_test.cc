/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/replay/playback_clock.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/settings.hpp"
#include "src/unbound/session/session_feed.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// Live rounds smoke: a server-role RecordingSession with a live buffer is fed per-tick worlds in
// which a disc round first appears three ticks after its k_fire datagram, as the host's session
// feeds it. A SpoolPublisher then plays the live buffer frame by frame from before the fire with
// the session's live sightings, as publishLiveOrSpooled does: the round leaves the muzzle on the
// chord to its first sighting and never strays from its recorded straight path. The round flies
// on to the end of the buffer (a round ending between two k_low records is out of this scope).
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::int64_t k_now = 1'700'000'000;
constexpr std::uint64_t k_shooter = 3;
constexpr std::uint64_t k_round = 901;
constexpr std::int64_t k_fire_tick = 12;
constexpr std::int64_t k_first_held_tick = 15;
constexpr std::int64_t k_last_tick = 45;
constexpr std::int64_t k_mm_per_tick = 1000;
constexpr std::int64_t k_height_mm = 1000;

/// Where the round is at tick `n` of its straight flight.
Vec3Point<ExactLength> pathAt(std::int64_t n) {
    return Vec3Point<ExactLength>{(n - k_fire_tick) * k_mm_per_tick * mm, 0 * mm, k_height_mm * mm};
}

NetGameEvent roundEvent(NetEventKind kind, std::int64_t n) {
    NetGameEvent e;
    e.kind = kind;
    e.tick = tickFromNanos(n * k_physics_tick_ns);
    e.owner = k_shooter;
    e.projectile_id = k_round;
    e.weapon = weapon::WeaponType::k_disc_launcher_m;
    e.position = pathAt(n);
    return e;
}

WorldState worldOfTick(std::int64_t n) {
    WorldState w;
    w.tick = tickFromNanos(n * k_physics_tick_ns);
    w.agents = {makeAgent(0.0, 5000.0, k_shooter)};
    if (n >= k_first_held_tick) {
        ProjectileState p;
        p.spawn.id = k_round;
        p.spawn.owner = k_shooter;
        p.spawn.weapon = weapon::WeaponType::k_disc_launcher_m;
        p.spawn.spawn_timestamp = tickFromNanos(k_fire_tick * k_physics_tick_ns);
        p.spawn.origin = pathAt(k_fire_tick);
        p.live.position = pathAt(n);
        p.live.prev_position = pathAt(n - 1);
        // No recorded velocity: a world-only rebuild would pop the round in at its first
        // record, so only the chord to the first sighting puts it at the muzzle.
        w.projectiles.push_back(p);
    }
    return w;
}

TEST(LiveRoundsSmokeTest, ALateRoundInTheLiveBufferFliesFromTheMuzzleOnItsPath) {
    replay::Settings settings;
    settings.directory = std::filesystem::path(::testing::TempDir()) / "live_rounds_smoke";
    settings.live_buffer = true;
    replay::RecordingSession session(replay::Role::k_server, settings);
    session.beginMap("cave", k_now);
    for (std::int64_t n = 0; n <= k_last_tick; ++n) {
        std::vector<std::vector<std::byte>> messages;
        if (n == k_fire_tick) {
            messages.push_back(encodeGameEvents({roundEvent(NetEventKind::k_fire, n)}));
        }
        session.serverTick(worldOfTick(n), nullptr, messages);
    }
    ASSERT_TRUE(session.liveSightings().find(k_round).has_value());
    replay::ReplayReader* reader = session.liveReader();
    ASSERT_NE(reader, nullptr);

    replay::PlaybackClock clock(reader->start(), reader->end());
    SessionViewBuilder view;
    SoundQueue sounds;
    SoundSceneQueue loops;
    SpoolPublisher publisher;
    TickPoint const t0 = tickFromNanos(k_fire_tick * k_physics_tick_ns);
    TickPoint const ta = tickFromNanos(k_first_held_tick * k_physics_tick_ns);
    int chord_frames = 0;
    bool first = true;
    while (first || clock.position() < reader->end()) {
        if (!first) clock.advance(NanosecondI64{k_physics_tick_ns * ns});
        publisher.publish(*reader, clock, first, false, false, "live", 0, &view, &sounds, &loops,
                          &session.liveSightings());
        (void)sounds.drain();
        first = false;

        TickPoint const x = view.current().world_tick;
        std::vector<ProjectileState> rounds;
        for (ProjectileState const& p : *view.current().projectiles) {
            if (p.spawn.id == k_round) rounds.push_back(p);
        }
        if (x >= t0 && x < ta) {
            ASSERT_EQ(rounds.size(), 1u) << "frame at tick " << chord_frames;
            ++chord_frames;
        }
        if (x >= ta) {
            EXPECT_EQ(rounds.size(), 1u) << "the recorded round is published from its sighting on";
        }
        if (x < t0) continue;
        std::int64_t const flown_ns = (x - t0).numerical_value_in(ns);
        Vec3Point<ExactLength> const want{(flown_ns * k_mm_per_tick / k_physics_tick_ns) * mm,
                                          0 * mm, k_height_mm * mm};
        for (ProjectileState const& p : rounds) {
            EXPECT_QUANTITY_NEAR(want.x, p.live.position.x, 100 * mm) << flown_ns;
            EXPECT_QUANTITY_NEAR(want.y, p.live.position.y, 100 * mm) << flown_ns;
            EXPECT_QUANTITY_NEAR(want.z, p.live.position.z, 100 * mm) << flown_ns;
        }
    }
    EXPECT_EQ(chord_frames, static_cast<int>(k_first_held_tick - k_fire_tick));
}

}  // namespace
}  // namespace unbound
