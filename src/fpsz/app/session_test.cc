#include "src/fpsz/app/session.hpp"

#include <cstdint>
#include <unordered_set>
#include <vector>

#include "gtest/gtest.h"
#include "src/fpsz/core/types.hpp"
#include "src/fpsz/core/units.hpp"
#include "src/fpsz/physics/events.hpp"
#include "src/fpsz/physics/projectile.hpp"
#include "src/fpsz/physics/world_state.hpp"
#include "src/fpsz/world/map_data.hpp"

// The look-ahead sound lead's one pure part: step a copy of the authoritative
// world forward, collect the explosions it predicts, dedup by projectile id.
// The session-thread wiring around it (scheduling at play_at_ns, pruning) is
// glue.
namespace fpsz {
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

// A disc a hair above the ground, driven straight down: stepProjectile clamps
// it to the surface next tick and despawns it (non-bouncing), spawning its
// explosion -- so the look-ahead sees a detonation one tick out.
WorldState worldWithImminentDisc(std::uint64_t disc_id) {
    WorldState world;
    world.tick = tickFromNanos(0);
    world.slice = Slice{};
    ProjectileState disc;
    disc.id = disc_id;
    disc.owner = 7;
    disc.kind = ProjectileKind::k_disc;
    disc.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 200 * mm};
    disc.prev_position = disc.position;
    disc.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -50'000 * mm / s};
    world.projectiles.push_back(disc);
    return world;
}

TEST(LookAheadExplosionsTest, EmptyWhenNothingIsAloft) {
    GameMap const map = makeFlatMap();
    WorldState world;
    world.tick = tickFromNanos(0);
    std::unordered_set<std::uint64_t> scheduled;
    EXPECT_TRUE(lookAheadExplosions(world, WorldInput{}, map, 3, &scheduled).empty());
    EXPECT_TRUE(scheduled.empty());
}

TEST(LookAheadExplosionsTest, PredictsAnImminentDetonationTaggedWithItsIdAndOffset) {
    GameMap const map = makeFlatMap();
    WorldState const world = worldWithImminentDisc(12345);
    std::unordered_set<std::uint64_t> scheduled;

    std::vector<PredictedExplosion> const predicted =
        lookAheadExplosions(world, WorldInput{}, map, 3, &scheduled);

    ASSERT_EQ(predicted.size(), 1u);
    EXPECT_EQ(predicted[0].projectile_id, 12345u);
    EXPECT_EQ(predicted[0].ticks_ahead, 1);    // ground impact on the first look-ahead step
    EXPECT_TRUE(scheduled.count(12345u) > 0);  // recorded in the dedup set
}

TEST(LookAheadExplosionsTest, AlreadyScheduledIdIsNotReported) {
    GameMap const map = makeFlatMap();
    WorldState const world = worldWithImminentDisc(12345);
    std::unordered_set<std::uint64_t> scheduled = {12345u};  // as if a prior tick scheduled it

    EXPECT_TRUE(lookAheadExplosions(world, WorldInput{}, map, 3, &scheduled).empty());
}

TEST(LookAheadExplosionsTest, DoesNotMutateTheCallersWorld) {
    GameMap const map = makeFlatMap();
    WorldState world = worldWithImminentDisc(12345);
    std::unordered_set<std::uint64_t> scheduled;

    lookAheadExplosions(world, WorldInput{}, map, 3, &scheduled);

    // The look-ahead runs on a copy; the caller's world is untouched.
    ASSERT_EQ(world.projectiles.size(), 1u);
    EXPECT_EQ(world.projectiles[0].position.z, 200 * mm);
    EXPECT_FALSE(world.projectiles[0].should_despawn);
}

TEST(IsLocalConfirmedHitTest, TrueWhenTheLocalAgentDamagedSomeoneElse) {
    EXPECT_TRUE(isLocalConfirmedHit(DamageEvent{/*source_owner=*/0, /*target_agent=*/3, 10}, 0));
}

TEST(IsLocalConfirmedHitTest, FalseWhenTheDamageSourceIsSomeoneElse) {
    EXPECT_FALSE(isLocalConfirmedHit(DamageEvent{/*source_owner=*/3, /*target_agent=*/0, 10}, 0));
}

TEST(IsLocalConfirmedHitTest, FalseForSelfDamage) {
    // A disc jump catching its own blast: source_owner == target_agent.
    EXPECT_FALSE(isLocalConfirmedHit(DamageEvent{/*source_owner=*/0, /*target_agent=*/0, 5}, 0));
}

}  // namespace
}  // namespace fpsz
