#include "src/unbound/app/session.hpp"

#include <cstdint>
#include <random>
#include <string>
#include <unordered_set>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/core/types.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/events.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/world/game_mode.hpp"
#include "src/unbound/world/map_data.hpp"

// The look-ahead sound lead's one pure part: step a copy of the authoritative
// world forward, collect the explosions it predicts, dedup by projectile id.
// The session-thread wiring around it (scheduling at play_at_ns, pruning) is
// glue.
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

// Friendly-fire test bots (GameConfig::bot_teams, a local-play debug toggle):
// makeWorld's tagged_teams option.
TEST(MakeWorldTest, TaggedTeamsGivesTheEgoAndFriendTrioTheSameRealTeamAndNamesTheSix) {
    GameMap const map = makeFlatMap();
    Slice const slice;
    PlayerState const ego = makeSpawnState(map, 0.0, 0.0, SuitType::k_light);
    std::mt19937 rng(0xB0715EEDu);

    WorldState const world = makeWorld(ego, slice, map, rng, /*tagged_teams=*/true);

    ASSERT_EQ(world.agents.size(), 7u);  // ego + 3 friend + 3 enemy
    PlayerState const& tagged_ego = world.agents[0];
    EXPECT_EQ(tagged_ego.team_id, k_friend_bot_team);

    int friend_count = 0;
    int enemy_count = 0;
    std::vector<std::string> names;
    for (std::size_t i = 1; i < world.agents.size(); ++i) {
        PlayerState const& bot = world.agents[i];
        names.push_back(botName(bot.suit_type, bot.team_id));
        if (bot.team_id == tagged_ego.team_id) {
            ++friend_count;
        } else {
            ++enemy_count;
            EXPECT_EQ(bot.team_id, k_enemy_bot_team);
        }
    }
    EXPECT_EQ(friend_count, 3);
    EXPECT_EQ(enemy_count, 3);

    std::vector<std::string> const expected = {"friend light", "friend medium", "friend heavy",
                                               "enemy light",  "enemy medium",  "enemy heavy"};
    EXPECT_EQ(names, expected);
}

TEST(MakeWorldTest, UntaggedReproducesTodaysThreeAgentUntaggedField) {
    GameMap const map = makeFlatMap();
    Slice const slice;
    PlayerState const ego = makeSpawnState(map, 0.0, 0.0, SuitType::k_light);
    std::mt19937 rng(0xB0715EEDu);

    WorldState const world = makeWorld(ego, slice, map, rng, /*tagged_teams=*/false);

    ASSERT_EQ(world.agents.size(), 4u);  // ego + 3 untagged bots, unchanged
    EXPECT_EQ(world.agents[0].team_id, 0);
    for (std::size_t i = 1; i < world.agents.size(); ++i) {
        EXPECT_EQ(world.agents[i].team_id, 0);
        EXPECT_EQ(
            std::string(botName(world.agents[i].suit_type, world.agents[i].team_id)).substr(0, 4),
            "bot_");
    }
}

// publishWorld is the one seam that turns "no body in the world" into what the
// render loop sees. A spectator has no body at all, so it must arrive as
// has_body=false AND is_spectator=true -- the app keys its death check (which
// would otherwise shove a spectator into the respawn picker forever) and its
// camera fallback on exactly that pair.
TEST(PublishWorldTest, ASpectatorArrivesBodilessAndFlaggedAsOne) {
    GameMap const map = makeFlatMap();
    WorldState world;
    world.tick = tickFromNanos(0);
    world.slice = Slice{};
    PlayerState other = makeSpawnState(map, 100.0, 0.0, SuitType::k_light);
    other.agent_id = 7;
    world.agents.push_back(other);

    SnapshotBuffer<LocalPlayerView> state_buffer;
    SnapshotBuffer<std::vector<PlayerState>> bots_buffer;
    SnapshotBuffer<std::vector<ProjectileState>> projectile_buffer;
    SnapshotBuffer<std::vector<Explosion>> explosion_buffer;

    publishWorld(world, k_ego_agent_id, &state_buffer, &bots_buffer, &projectile_buffer,
                 &explosion_buffer, Vec3i{}, /*spectating=*/true);
    LocalPlayerView const spectator = state_buffer.read();
    EXPECT_FALSE(spectator.has_body);
    EXPECT_TRUE(spectator.is_spectator);
    EXPECT_EQ(spectator.state.armor, 0);
    EXPECT_EQ(bots_buffer.read().size(), 1u) << "everyone else is still published";

    // The same bodiless view WITHOUT the flag is a death, not a spectate.
    publishWorld(world, k_ego_agent_id, &state_buffer, &bots_buffer, &projectile_buffer,
                 &explosion_buffer);
    LocalPlayerView const dead = state_buffer.read();
    EXPECT_FALSE(dead.has_body);
    EXPECT_FALSE(dead.is_spectator);

    // And a live ego is neither.
    world.agents.push_back(makeSpawnState(map, 0.0, 0.0, SuitType::k_light));
    publishWorld(world, k_ego_agent_id, &state_buffer, &bots_buffer, &projectile_buffer,
                 &explosion_buffer);
    LocalPlayerView const alive = state_buffer.read();
    EXPECT_TRUE(alive.has_body);
    EXPECT_FALSE(alive.is_spectator);
}

}  // namespace
}  // namespace unbound
