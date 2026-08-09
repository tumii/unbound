#include "src/unbound/client/snapshot_interpolator.hpp"

#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/explosion.hpp"
#include "src/unbound/physics/projectile.hpp"

// The remote-entity interpolation buffer: plays snapshots back on a delayed
// remote clock, lerps projectiles between bracketing frames, and re-stamps
// timestamps onto the caller's clock so rendered ages read true remote ages.
namespace unbound {
namespace {

constexpr std::int64_t k_tick = 10'000'000;    // 10ms
constexpr std::int64_t k_period = 50'000'000;  // 50ms snapshot period
constexpr std::int64_t k_delay = 75'000'000;   // 1.5 periods

ProjectileState makeProjectile(std::uint64_t id, std::int64_t x_mm, std::int64_t spawn_ns = 0) {
    ProjectileState p;
    p.id = id;
    p.position = Vec3Point<ExactLength>{exactLengthFromMm(x_mm), 0 * mm, 1000 * mm};
    p.prev_position = p.position;
    p.spawn_timestamp = tickFromNanos(spawn_ns);
    return p;
}

Explosion makeExplosion(std::int64_t spawn_ns) {
    Explosion e;
    e.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    e.spawn_timestamp = tickFromNanos(spawn_ns);
    return e;
}

TEST(SnapshotInterpolatorTest, LerpsProjectilePositionBetweenFrames) {
    SnapshotInterpolator interp(k_delay);
    // id 7 moves 0mm -> 1000mm across one snapshot period.
    interp.onSnapshot(2 * k_period, {makeProjectile(7, 0)}, {});
    interp.onSnapshot(3 * k_period, {makeProjectile(7, 1000)}, {});

    std::vector<ProjectileState> proj;
    std::vector<Explosion> expl;
    // First sample: the target (newest - delay = 75ms) predates the oldest
    // buffered frame, so the playback clock clamps onto the frame at 100ms.
    interp.sample(/*local_now_ns=*/1'000'000'000, k_tick, &proj, &expl);
    ASSERT_EQ(interp.remoteNowNs(), 2 * k_period);
    ASSERT_EQ(proj.size(), 1u);
    EXPECT_EQ(toMillimeters(proj[0].position.x), 0);

    // Each further sample advances the playback clock one tick = 20% of the
    // 50ms frame gap = 200mm of the 1000mm move.
    interp.sample(1'000'000'000 + k_tick, k_tick, &proj, &expl);
    ASSERT_EQ(proj.size(), 1u);
    EXPECT_EQ(toMillimeters(proj[0].position.x), 200);
    interp.sample(1'000'000'000 + 2 * k_tick, k_tick, &proj, &expl);
    ASSERT_EQ(proj.size(), 1u);
    EXPECT_EQ(toMillimeters(proj[0].position.x), 400);
}

TEST(SnapshotInterpolatorTest, PlaybackNeverPassesTheNewestFrame) {
    SnapshotInterpolator interp(k_delay);
    interp.onSnapshot(k_period, {makeProjectile(1, 400)}, {});

    std::vector<ProjectileState> proj;
    std::vector<Explosion> expl;
    // Many samples with no new snapshots: the clock parks on the single frame
    // and the entity freezes at its authoritative position (no extrapolation).
    for (int i = 0; i < 50; ++i) interp.sample(i * k_tick, k_tick, &proj, &expl);
    EXPECT_EQ(interp.remoteNowNs(), k_period);
    ASSERT_EQ(proj.size(), 1u);
    EXPECT_EQ(toMillimeters(proj[0].position.x), 400);
}

TEST(SnapshotInterpolatorTest, RebasesExplosionAgeOntoTheLocalClock) {
    SnapshotInterpolator interp(k_delay);
    std::int64_t const spawn_ns = 2 * k_period - 20'000'000;  // 20ms before frame A
    interp.onSnapshot(2 * k_period, {}, {makeExplosion(spawn_ns)});
    interp.onSnapshot(3 * k_period, {}, {makeExplosion(spawn_ns)});

    std::vector<ProjectileState> proj;
    std::vector<Explosion> expl;
    std::int64_t const local_now = 9'999'000'000;  // arbitrary, far from remote time
    interp.sample(local_now, k_tick, &proj, &expl);
    ASSERT_EQ(expl.size(), 1u);
    // The age the renderer computes (local_now - stamped) must equal the true
    // remote age (remote_now - original spawn).
    std::int64_t const rendered_age = local_now - toNanos(expl[0].spawn_timestamp);
    std::int64_t const true_age = interp.remoteNowNs() - spawn_ns;
    EXPECT_EQ(rendered_age, true_age);
}

TEST(SnapshotInterpolatorTest, HandlesJoinersAndLeaversInsideTheWindow) {
    SnapshotInterpolator interp(k_delay);
    // Frame A: ids 1 (will despawn cleanly rendered: should_despawn) and
    // 2 (silently gone in B: kept frozen). Frame B: id 3 (newly fired).
    ProjectileState dying = makeProjectile(1, 100);
    dying.should_despawn = true;
    interp.onSnapshot(2 * k_period, {dying, makeProjectile(2, 200)}, {});
    interp.onSnapshot(3 * k_period, {makeProjectile(3, 300)}, {});

    std::vector<ProjectileState> proj;
    std::vector<Explosion> expl;
    interp.sample(0, k_tick, &proj, &expl);  // playback inside the A->B window
    // id 3 shows (at its first known position), id 2 stays frozen, id 1 is
    // dropped (its impact frame already rendered).
    ASSERT_EQ(proj.size(), 2u);
    EXPECT_EQ(proj[0].id, 3u);
    EXPECT_EQ(toMillimeters(proj[0].position.x), 300);
    EXPECT_EQ(proj[1].id, 2u);
    EXPECT_EQ(toMillimeters(proj[1].position.x), 200);
}

TEST(SnapshotInterpolatorTest, ResetDropsEverythingAndEmptySampleClearsOutputs) {
    SnapshotInterpolator interp(k_delay);
    interp.onSnapshot(k_period, {makeProjectile(1, 100)}, {makeExplosion(0)});

    std::vector<ProjectileState> proj{makeProjectile(9, 900)};
    std::vector<Explosion> expl{makeExplosion(1)};
    interp.reset();
    interp.sample(0, k_tick, &proj, &expl);
    EXPECT_TRUE(proj.empty());
    EXPECT_TRUE(expl.empty());
    EXPECT_EQ(interp.remoteNowNs(), -1);
}

TEST(SnapshotInterpolatorTest, StaleSnapshotIsIgnored) {
    SnapshotInterpolator interp(k_delay);
    interp.onSnapshot(2 * k_period, {makeProjectile(1, 100)}, {});
    interp.onSnapshot(k_period, {makeProjectile(1, 999)}, {});  // older: ignored

    std::vector<ProjectileState> proj;
    std::vector<Explosion> expl;
    interp.sample(0, k_tick, &proj, &expl);
    ASSERT_EQ(proj.size(), 1u);
    EXPECT_EQ(toMillimeters(proj[0].position.x), 100);
}

}  // namespace
}  // namespace unbound
