/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstdint>
#include <utility>
#include <vector>

#include "src/unbound/net/game_events.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/recorder.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/round_backfill.hpp"
#include "src/unbound/replay/stream_memory.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// round_backfill.hpp end to end: a client-low recording of a remote shooter whose round first
// shows up 12 ticks after its k_fire, back-filled and played back through ReplayReader.
namespace unbound::replay {
namespace {

constexpr std::int64_t k_tick_ns = 10'000'000;
// The world tick runs ahead of the recording time, as in a joined client.
constexpr std::int64_t k_world_offset_ns = 7'000'000'000;
constexpr std::int64_t k_fire_n = 23;
constexpr std::int64_t k_seen_n = 35;
constexpr std::int64_t k_last_n = 60;
constexpr std::uint64_t k_shooter = 2;
constexpr std::uint64_t k_round = (k_shooter << 32) | 5;
// Travel per tick: (200, 0, 50) mm, i.e. (20, 0, 5) m/s.
constexpr std::int64_t k_dx = 200;
constexpr std::int64_t k_dz = 50;

Vec3Point<ExactLength> pointMm(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3Point<ExactLength>{exactLengthFromMm(x), exactLengthFromMm(y), exactLengthFromMm(z)};
}

Vec3Point<ExactLength> pathAt(double ticks_after_fire) {
    return Vec3Point<ExactLength>{
        exactLengthFromMm(static_cast<std::int64_t>(1500 + k_dx * ticks_after_fire)),
        exactLengthFromMm(2000),
        exactLengthFromMm(static_cast<std::int64_t>(-800 + k_dz * ticks_after_fire))};
}

TickPoint worldTick(std::int64_t n) { return tickFromNanos(k_world_offset_ns + n * k_tick_ns); }

DecodedReplay recordClientLow() {
    Recorder recorder(Role::k_client, Fidelity::k_low);
    StreamMemory memory;
    PlayerState shooter = makeAgent(1000.0, -1000.0, k_shooter);
    shooter.spawn.team_id = 1;
    for (std::int64_t n = 0; n <= k_last_n; ++n) {
        recorder.beginClientTick();
        if (n == k_fire_n) {
            NetGameEvent fire;
            fire.kind = NetEventKind::k_fire;
            fire.tick = worldTick(k_fire_n);
            fire.owner = k_shooter;
            fire.projectile_id = k_round;
            fire.weapon = weapon::WeaponType::k_chaingun_m;
            fire.position = pathAt(0);
            fire.velocity =
                Vec3<ExactSpeed>{ExactSpeed{100 * k_dx * (mm / s)}, ExactSpeed{0 * (mm / s)},
                                 ExactSpeed{100 * k_dz * (mm / s)}};
            recorder.recordReceivedMessage(encodeGameEvents({fire}));
        }
        WorldState w;
        w.tick = worldTick(n);
        w.agents = {shooter};
        if (n >= k_seen_n) {
            ProjectileState p;
            p.spawn.id = k_round;
            p.spawn.owner = k_shooter;
            p.spawn.owner_team = 1;
            p.spawn.spawn_timestamp = worldTick(k_fire_n);
            p.spawn.weapon = weapon::WeaponType::k_chaingun_m;
            p.live.position = pathAt(static_cast<double>(n - k_fire_n));
            p.live.prev_position = pathAt(static_cast<double>(n - k_fire_n - 1));
            p.live.velocity =
                Vec3<ExactSpeed>{ExactSpeed{100 * k_dx * (mm / s)}, ExactSpeed{0 * (mm / s)},
                                 ExactSpeed{100 * k_dz * (mm / s)}};
            w.projectiles = {p};
        }
        recorder.recordPresentedWorld(w, memory);
    }
    return DecodedReplay{Header{Role::k_client, Fidelity::k_low, "flat", 0}, recorder.takeRecords(),
                         false};
}

NanosecondI64 recordingTime(std::int64_t n) { return NanosecondI64{n * k_tick_ns * ns}; }

ProjectileState const* roundOf(WorldState const& w) {
    for (ProjectileState const& p : w.projectiles) {
        if (p.spawn.id == k_round) return &p;
    }
    return nullptr;
}

TEST(RoundBackfillSmokeTest, AClientLowRemoteRoundLeavesTheMuzzleAfterBackfill) {
    DecodedReplay const recorded = recordClientLow();
    BackfillResult filled = backfillRounds(recorded);
    EXPECT_EQ(filled.stats.seen_rounds, 1u);
    ReplayReader original(recorded);
    ReplayReader reader(std::move(filled.replay));

    // Not before the shot.
    EXPECT_EQ(roundOf(reader.worldAt(recordingTime(k_fire_n - 1))), nullptr);

    // At the fire tick: within one tick's travel of the k_fire position.
    {
        WorldState const w = reader.worldAt(recordingTime(k_fire_n));
        ProjectileState const* p = roundOf(w);
        ASSERT_NE(p, nullptr);
        EXPECT_QUANTITY_NEAR(pathAt(0).x, p->live.position.x, exactLengthFromMm(k_dx));
        EXPECT_QUANTITY_NEAR(pathAt(0).y, p->live.position.y, exactLengthFromMm(k_dx));
        EXPECT_QUANTITY_NEAR(pathAt(0).z, p->live.position.z, exactLengthFromMm(k_dx));
    }

    // Every 10 ms up to the first sighting: on the muzzle-to-sighting line.
    for (std::int64_t n = k_fire_n; n < k_seen_n; ++n) {
        SCOPED_TRACE(n);
        WorldState const w = reader.worldAt(recordingTime(n));
        ProjectileState const* p = roundOf(w);
        ASSERT_NE(p, nullptr);
        Vec3Point<ExactLength> const expected = pathAt(static_cast<double>(n - k_fire_n));
        EXPECT_QUANTITY_NEAR(expected.x, p->live.position.x, exactLengthFromMm(2));
        EXPECT_QUANTITY_NEAR(expected.y, p->live.position.y, exactLengthFromMm(2));
        EXPECT_QUANTITY_NEAR(expected.z, p->live.position.z, exactLengthFromMm(2));
    }

    // From the first sighting on: as the un-back-filled reader shows it.
    for (std::int64_t n = k_seen_n; n <= k_last_n; ++n) {
        SCOPED_TRACE(n);
        WorldState const after = reader.worldAt(recordingTime(n));
        WorldState const before = original.worldAt(recordingTime(n));
        ProjectileState const* a = roundOf(after);
        ProjectileState const* b = roundOf(before);
        ASSERT_NE(a, nullptr);
        ASSERT_NE(b, nullptr);
        EXPECT_QUANTITY_EQ(b->live.position.x, a->live.position.x);
        EXPECT_QUANTITY_EQ(b->live.position.y, a->live.position.y);
        EXPECT_QUANTITY_EQ(b->live.position.z, a->live.position.z);
    }
}

}  // namespace
}  // namespace unbound::replay
