/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/session_sounds.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <unordered_set>
#include <variant>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/audio/sound_knowledge.hpp"
#include "src/unbound/audio/sound_mixer.hpp"
#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/session/mine_sound_edges.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/session/sound_feed.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/shockwave.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"

// The session threads' per-tick sound and hit feedback: the look-ahead lead's pure part, the
// predicted path's SoundDiffer, mine cues, hit confirmation and the authoritative producers.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

// Flat ground at z=0, up-normal everywhere -- no on-disk asset needed.
GameMap makeFlatMapLocal() {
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
    world.rules.slice = Slice{};
    ProjectileState disc;
    disc.spawn.id = disc_id;
    disc.spawn.owner = 7;
    disc.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    disc.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 200 * mm};
    disc.live.prev_position = disc.live.position;
    disc.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -50'000 * mm / s};
    world.projectiles.push_back(disc);
    return world;
}

// ---- lookAheadExplosions -----------------------------------------------------------------

TEST(LookAheadExplosionsTest, EmptyWhenNothingIsAloft) {
    GameMap const map = makeFlatMapLocal();
    WorldState world;
    world.tick = tickFromNanos(0);
    std::unordered_set<std::uint64_t> scheduled;
    EXPECT_TRUE(lookAheadExplosions(world, WorldInput{}, map, 3, &scheduled).empty());
    EXPECT_TRUE(scheduled.empty());
}

TEST(LookAheadExplosionsTest, PredictsAnImminentDetonationTaggedWithItsIdAndOffset) {
    GameMap const map = makeFlatMapLocal();
    WorldState const world = worldWithImminentDisc(12345);
    std::unordered_set<std::uint64_t> scheduled;

    std::vector<PredictedExplosion> const predicted =
        lookAheadExplosions(world, WorldInput{}, map, 3, &scheduled);

    ASSERT_EQ(predicted.size(), 1u);
    EXPECT_EQ(predicted[0].projectile_id, 12345u);
    EXPECT_EQ(predicted[0].ticks_ahead, 1);    // ground impact on the first look-ahead step
    EXPECT_TRUE(scheduled.count(12345u) > 0);  // recorded in the dedup set
    ASSERT_NE(world.projectiles[0].spawn.owner, 0u) << "test setup: not the default owner";
    EXPECT_EQ(predicted[0].owner, world.projectiles[0].spawn.owner);
}

TEST(LookAheadExplosionsTest, AlreadyScheduledIdIsNotReported) {
    GameMap const map = makeFlatMapLocal();
    WorldState const world = worldWithImminentDisc(12345);
    std::unordered_set<std::uint64_t> scheduled = {12345u};  // as if a prior tick scheduled it

    EXPECT_TRUE(lookAheadExplosions(world, WorldInput{}, map, 3, &scheduled).empty());
}

TEST(LookAheadExplosionsTest, DoesNotMutateTheCallersWorld) {
    GameMap const map = makeFlatMapLocal();
    WorldState world = worldWithImminentDisc(12345);
    std::unordered_set<std::uint64_t> scheduled;

    lookAheadExplosions(world, WorldInput{}, map, 3, &scheduled);

    // The look-ahead runs on a copy; the caller's world is untouched.
    ASSERT_EQ(world.projectiles.size(), 1u);
    EXPECT_EQ(world.projectiles[0].live.position.z, 200 * mm);
    EXPECT_FALSE(world.projectiles[0].live.should_despawn);
}

// A bullet of `weapon` (a chaingun or a pistol round) at `position`, flying level at `velocity`.
ProjectileState bulletAt(std::uint64_t id, weapon::WeaponType weapon,
                         Vec3Point<ExactLength> position, Vec3<ExactSpeed> velocity) {
    ProjectileState bullet;
    bullet.spawn.id = id;
    bullet.spawn.owner = 9;
    bullet.spawn.weapon = weapon;
    bullet.live.position = position;
    bullet.live.prev_position = position;
    bullet.live.velocity = velocity;
    return bullet;
}

void expectSamePredictions(std::vector<PredictedExplosion> const& actual,
                           std::vector<PredictedExplosion> const& expected) {
    ASSERT_EQ(actual.size(), expected.size());
    for (std::size_t i = 0; i < actual.size(); ++i) {
        EXPECT_EQ(actual[i].projectile_id, expected[i].projectile_id);
        EXPECT_EQ(actual[i].ticks_ahead, expected[i].ticks_ahead);
        EXPECT_EQ(actual[i].weapon, expected[i].weapon);
        EXPECT_EQ(actual[i].owner, expected[i].owner);
        EXPECT_EQ(actual[i].position.x, expected[i].position.x);
        EXPECT_EQ(actual[i].position.y, expected[i].position.y);
        EXPECT_EQ(actual[i].position.z, expected[i].position.z);
    }
}

std::vector<PredictedExplosion> discAlonePrediction() {
    GameMap const map = makeFlatMapLocal();
    std::unordered_set<std::uint64_t> scheduled;
    return lookAheadExplosions(worldWithImminentDisc(12345), WorldInput{}, map, 3, &scheduled);
}

TEST(LookAheadExplosionsTest, BulletsOnlyPredictNothing) {
    GameMap const map = makeFlatMapLocal();
    WorldState world;
    world.tick = tickFromNanos(0);
    world.rules.slice = Slice{};
    world.projectiles.push_back(bulletAt(
        1, weapon::WeaponType::k_chaingun_m, Vec3Point<ExactLength>{0 * mm, 0 * mm, 1000 * mm},
        Vec3<ExactSpeed>{100'000 * mm / s, 0 * mm / s, 0 * mm / s}));
    world.projectiles.push_back(bulletAt(
        2, weapon::WeaponType::k_pistol, Vec3Point<ExactLength>{0 * mm, 5000 * mm, 1000 * mm},
        Vec3<ExactSpeed>{0 * mm / s, 100'000 * mm / s, 0 * mm / s}));
    std::unordered_set<std::uint64_t> scheduled;

    EXPECT_TRUE(lookAheadExplosions(world, WorldInput{}, map, 3, &scheduled).empty());
    EXPECT_TRUE(scheduled.empty());
}

TEST(LookAheadExplosionsTest, ExplosiveRoundIsPredictedAsIfAFarBulletWereAbsent) {
    GameMap const map = makeFlatMapLocal();
    WorldState world = worldWithImminentDisc(12345);
    world.projectiles.push_back(bulletAt(
        2, weapon::WeaponType::k_chaingun_m, Vec3Point<ExactLength>{50'000 * mm, 0 * mm, 1000 * mm},
        Vec3<ExactSpeed>{100'000 * mm / s, 0 * mm / s, 0 * mm / s}));
    std::unordered_set<std::uint64_t> scheduled;

    std::vector<PredictedExplosion> const predicted =
        lookAheadExplosions(world, WorldInput{}, map, 3, &scheduled);

    ASSERT_FALSE(discAlonePrediction().empty());
    expectSamePredictions(predicted, discAlonePrediction());
    EXPECT_TRUE(scheduled.count(12345u) > 0);
}

// A disc sinking slowly enough to reach the ground only after the first tick (so the lone disc
// detonates within the look-ahead, but later), plus, when `with_bullet`, a bullet crossing the
// disc's path inside the first tick.
WorldState worldWithSlowDisc(bool with_bullet) {
    WorldState world = worldWithImminentDisc(12345);
    world.projectiles[0].live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 300 * mm};
    world.projectiles[0].live.prev_position = world.projectiles[0].live.position;
    world.projectiles[0].live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -12'000 * mm / s};
    if (with_bullet) {
        world.projectiles.push_back(
            bulletAt(2, weapon::WeaponType::k_chaingun_m,
                     Vec3Point<ExactLength>{-200 * mm, 0 * mm, 290 * mm},
                     Vec3<ExactSpeed>{200'000 * mm / s, 0 * mm / s, 0 * mm / s}));
    }
    return world;
}

TEST(LookAheadExplosionsTest, StrikingBulletIsOmittedFromThePrediction) {
    GameMap const map = makeFlatMapLocal();
    WorldState const world = worldWithSlowDisc(true);
    std::unordered_set<std::uint64_t> alone_scheduled;
    std::vector<PredictedExplosion> const alone =
        lookAheadExplosions(worldWithSlowDisc(false), WorldInput{}, map, 3, &alone_scheduled);
    ASSERT_EQ(alone.size(), 1u) << "the lone disc must land within the look-ahead";

    // The case is meaningful: the real step has the bullet strike the disc, which then blows
    // where the two meet (or the bullet despawns with it), not where the lone disc would.
    WorldStepEvents events;
    WorldState const stepped = stepWorld(world, WorldInput{}, map, nullptr, &events);
    bool struck = false;
    for (ExplosionEvent const& e : events.explosions) {
        if (e.projectile_id == 12345u &&
            (e.position.x != alone[0].position.x || e.position.y != alone[0].position.y ||
             e.position.z != alone[0].position.z))
            struck = true;
    }
    bool bullet_gone = true;
    for (ProjectileState const& p : stepped.projectiles) {
        if (p.spawn.id == 2u && !p.live.should_despawn) bullet_gone = false;
    }
    ASSERT_TRUE(struck || bullet_gone) << "the bullet does not reach the disc; fix the geometry";

    std::unordered_set<std::uint64_t> scheduled;
    expectSamePredictions(lookAheadExplosions(world, WorldInput{}, map, 3, &scheduled), alone);
}

TEST(LookAheadExplosionsTest, CallersBulletIsUntouched) {
    GameMap const map = makeFlatMapLocal();
    WorldState world = worldWithSlowDisc(true);
    std::unordered_set<std::uint64_t> scheduled;

    lookAheadExplosions(world, WorldInput{}, map, 3, &scheduled);

    ASSERT_EQ(world.projectiles.size(), 2u);
    EXPECT_EQ(world.projectiles[1].spawn.id, 2u);
    EXPECT_EQ(world.projectiles[1].live.position.x, -200 * mm);
    EXPECT_EQ(world.projectiles[1].live.position.z, 290 * mm);
    EXPECT_FALSE(world.projectiles[1].live.should_despawn);
}

// ---- heldInputForEgo ---------------------------------------------------------------------

// heldInputForEgo's own doc contract: the entry whose AgentSpawn::agent_id matches ego_agent_id
// carries ego_input, matched BY ID -- here the ego sits at index 1, not the vector's front, so a
// by-position implementation would misapply the input.
TEST(HeldInputForEgoTest, EgoInputLandsOnTheMatchingAgentIdRegardlessOfPosition) {
    std::vector<PlayerState> agents(3);
    agents[0].spawn.agent_id = 5;
    agents[0].live.slots.current = 2;
    agents[1].spawn.agent_id = 0;  // the ego, deliberately not at index 0
    agents[2].spawn.agent_id = 9;
    agents[2].live.slots.current = 4;

    PlayerInputState ego_input;
    ego_input.controls.fire_held = true;
    ego_input.intents.select_slot = 3;
    ego_input.controls.view_yaw = 1234;

    WorldInput const result = heldInputForEgo(agents, /*ego_agent_id=*/0, ego_input);

    ASSERT_EQ(result.agent_inputs.size(), 3u);
    EXPECT_TRUE(result.agent_inputs[1].controls.fire_held);
    EXPECT_EQ(std::get<PlayerIntents>(result.agent_inputs[1].decisions).select_slot, 3);
    EXPECT_EQ(result.agent_inputs[1].controls.view_yaw, 1234);

    // Every other agent gets a no-op input: no command and no slot selection, so it never
    // switches.
    EXPECT_FALSE(result.agent_inputs[0].controls.fire_held);
    EXPECT_FALSE(std::get<PlayerIntents>(result.agent_inputs[0].decisions).select_slot.has_value());
    EXPECT_EQ(result.agent_inputs[0].controls.view_yaw, 0);
    EXPECT_FALSE(result.agent_inputs[2].controls.fire_held);
    EXPECT_FALSE(std::get<PlayerIntents>(result.agent_inputs[2].decisions).select_slot.has_value());
    EXPECT_EQ(result.agent_inputs[2].controls.view_yaw, 0);
}

TEST(HeldInputForEgoTest, ResultSizeAlwaysEqualsTheAgentSpanSize) {
    PlayerInputState const ego_input;

    EXPECT_EQ(heldInputForEgo({}, /*ego_agent_id=*/0, ego_input).agent_inputs.size(), 0u);

    std::vector<PlayerState> agents(5);
    for (std::size_t i = 0; i < agents.size(); ++i) agents[i].spawn.agent_id = i + 100;
    EXPECT_EQ(heldInputForEgo(agents, /*ego_agent_id=*/0, ego_input).agent_inputs.size(), 5u);
}

TEST(HeldInputForEgoTest, NoMatchingAgentIdYieldsAllDefaultInputs) {
    std::vector<PlayerState> agents(3);
    agents[0].spawn.agent_id = 1;
    agents[1].spawn.agent_id = 2;
    agents[2].spawn.agent_id = 3;

    PlayerInputState ego_input;
    ego_input.controls.fire_held = true;
    ego_input.intents.select_slot = 7;

    WorldInput const result = heldInputForEgo(agents, /*ego_agent_id=*/99, ego_input);

    ASSERT_EQ(result.agent_inputs.size(), 3u);
    for (std::size_t i = 0; i < result.agent_inputs.size(); ++i) {
        EXPECT_FALSE(result.agent_inputs[i].controls.fire_held) << "index " << i;
        EXPECT_FALSE(
            std::get<PlayerIntents>(result.agent_inputs[i].decisions).select_slot.has_value())
            << "index " << i;
    }
}

// ---- isLocalConfirmedHit -----------------------------------------------------------------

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

// A landing shock hit that forces a flag drop on an
// empty-energy target emits a real (non-self, non-sentinel) DamageEvent with amount == 0 --
// isLocalConfirmedHit's own doc requires amount > 0, so this must still confirm no hit even though
// source_owner != target_agent (the local agent's own shot did land on someone else, just for 0
// hitpoints).
TEST(IsLocalConfirmedHitTest, FalseForAZeroAmountHitOnSomeoneElse) {
    DamageEvent event;
    event.source_owner = 0;
    event.target_agent = 3;
    event.amount = 0;
    EXPECT_FALSE(isLocalConfirmedHit(event, /*local_agent_id=*/0))
        << "a zero-amount event (e.g. a shock hit forcing a drop on an empty-energy target) "
           "confirms no hit";
}

// ---- shared helpers ----------------------------------------------------------------------

constexpr std::int64_t k_now = 5'000'000'000;
constexpr std::int64_t k_epoch = 42;

void expectSameVec(SoundVec3 const& a, SoundVec3 const& b) {
    EXPECT_DOUBLE_EQ(a.x, b.x);
    EXPECT_DOUBLE_EQ(a.y, b.y);
    EXPECT_DOUBLE_EQ(a.z, b.z);
}

Vec3Point<ExactLength> pointMm(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3Point<ExactLength>{exactLengthFromMm(x), exactLengthFromMm(y), exactLengthFromMm(z)};
}

ProjectileState projectile(std::uint64_t id, std::uint64_t owner, weapon::WeaponType w,
                           std::int64_t spawn_ns = 0) {
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.owner = owner;
    p.spawn.weapon = w;
    p.spawn.spawn_timestamp = tickFromNanos(spawn_ns);
    p.live.position = pointMm(100, 200, 300);
    p.live.prev_position = p.live.position;
    return p;
}

Explosion explosion(std::int64_t spawn_ns, std::int64_t x_mm, std::int64_t y_mm = 0,
                    std::int64_t z_mm = 0) {
    Explosion e;
    e.position = pointMm(x_mm, y_mm, z_mm);
    e.source_weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    e.spawn_timestamp = tickFromNanos(spawn_ns);
    return e;
}

std::optional<weapon::WeaponType> firstWeaponWhere(bool (*pred)(weapon::WeaponType)) {
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (pred(d.type)) return d.type;
    }
    return std::nullopt;
}

std::size_t countKind(std::vector<SoundEvent> const& events, SoundKind kind) {
    std::size_t n = 0;
    for (SoundEvent const& e : events) n += e.kind == kind ? 1 : 0;
    return n;
}

weapon::WeaponType const k_disc_weapon = referenceWeapon(weapon::ProjectileType::k_disc);

// ---- SoundDiffer::emit -------------------------------------------------------------------

TEST(SoundDifferTest, ANewProjectileSoundsOneFireCarryingItsShotAndTheCallsStamps) {
    PlayerState owner;
    owner.spawn.agent_id = 4;
    owner.live.body.velocity = Vec3<ExactSpeed>{1000 * mm / s, -200 * mm / s, 50 * mm / s};
    std::vector<PlayerState> const agents{owner};
    ProjectileState const p = projectile(11, 4, k_disc_weapon);

    SoundDiffer differ;
    SoundQueue queue;
    differ.emit({p}, {}, agents, SoundOrigin::k_remote, k_now, k_epoch, &queue);
    std::vector<SoundEvent> const out = queue.drain();

    ASSERT_EQ(out.size(), 1u);
    EXPECT_EQ(out[0].kind, SoundKind::k_fire);
    EXPECT_EQ(out[0].origin, SoundOrigin::k_remote);
    EXPECT_EQ(out[0].play_at_ns, k_now);
    EXPECT_EQ(out[0].tape_epoch_ns, k_epoch);
    EXPECT_EQ(out[0].weapon, k_disc_weapon);
    EXPECT_EQ(out[0].source_id, std::optional<std::uint64_t>{4});
    expectSameVec(out[0].source_position, toSoundVec3(p.live.position));
    expectSameVec(out[0].source_velocity, ownerVelocity(agents, 4));
}

TEST(SoundDifferTest, TheSameProjectileOfferedAgainSoundsNothing) {
    ProjectileState const p = projectile(11, 4, k_disc_weapon);
    SoundDiffer differ;
    SoundQueue queue;
    differ.emit({p}, {}, {}, SoundOrigin::k_local, k_now, k_epoch, &queue);
    ASSERT_EQ(queue.drain().size(), 1u);

    ProjectileState moved = p;
    moved.live.position = pointMm(900, 900, 900);  // same id, later in flight
    differ.emit({moved}, {}, {}, SoundOrigin::k_local, k_now + 10, k_epoch, &queue);
    EXPECT_TRUE(queue.drain().empty());
}

TEST(SoundDifferTest, AFlagProjectileNeverSounds) {
    std::optional<weapon::WeaponType> const flag = firstWeaponWhere([](weapon::WeaponType w) {
        return weapon::projectile(w) == weapon::ProjectileType::k_flag;
    });
    ASSERT_TRUE(flag.has_value()) << "test setup: some weapon throws a flag body";
    ProjectileState const p = projectile(21, 4, *flag);

    SoundDiffer differ;
    SoundQueue queue;
    for (int offer = 0; offer < 3; ++offer) {
        differ.emit({p}, {}, {}, SoundOrigin::k_local, k_now + offer, k_epoch, &queue);
        EXPECT_TRUE(queue.drain().empty()) << "offer " << offer;
    }
}

TEST(SoundDifferTest, ANewExplosionSoundsOnceAndNotWhenOfferedAgain) {
    Explosion e = explosion(30'000'000, 1500, 250);
    e.owner = 6;
    SoundDiffer differ;
    SoundQueue queue;
    differ.emit({}, {e}, {}, SoundOrigin::k_local, k_now, k_epoch, &queue);
    std::vector<SoundEvent> const out = queue.drain();
    ASSERT_EQ(out.size(), 1u);
    EXPECT_EQ(out[0].kind, SoundKind::k_explosion);
    EXPECT_EQ(out[0].weapon, e.source_weapon);
    EXPECT_EQ(out[0].source_id, std::optional<std::uint64_t>{6});
    EXPECT_EQ(out[0].play_at_ns, k_now);
    EXPECT_EQ(out[0].tape_epoch_ns, k_epoch);
    expectSameVec(out[0].source_position, toSoundVec3(e.position));

    differ.emit({}, {e}, {}, SoundOrigin::k_local, k_now + 10, k_epoch, &queue);
    EXPECT_TRUE(queue.drain().empty());
}

TEST(SoundDifferTest, SameTickSameXBlastsAtADifferentYOrZEachSoundOnce) {
    std::vector<Explosion> const blasts = {explosion(30'000'000, 1500, 0, 0),
                                           explosion(30'000'000, 1500, 4000, 0),
                                           explosion(30'000'000, 1500, 0, 4000)};
    SoundDiffer differ;
    SoundQueue queue;
    differ.emit({}, blasts, {}, SoundOrigin::k_local, k_now, k_epoch, &queue);
    EXPECT_EQ(countKind(queue.drain(), SoundKind::k_explosion), 3u);

    differ.emit({}, blasts, {}, SoundOrigin::k_local, k_now + 10, k_epoch, &queue);
    EXPECT_TRUE(queue.drain().empty()) << "each blast is seen once";
}

TEST(SoundDifferTest, ShockwavePartsOfOneShotGiveOneFireAndStaySeen) {
    std::optional<weapon::WeaponType> const wave =
        firstWeaponWhere([](weapon::WeaponType w) { return hasExtension<weapon::Shockwave>(w); });
    ASSERT_TRUE(wave.has_value()) << "test setup: some weapon has a Shockwave row";
    ProjectileState const first = projectile(31, 4, *wave, 20'000'000);
    ProjectileState const second = projectile(32, 4, *wave, 20'000'000);

    SoundDiffer differ;
    SoundQueue queue;
    differ.emit({first, second}, {}, {}, SoundOrigin::k_local, k_now, k_epoch, &queue);
    EXPECT_EQ(countKind(queue.drain(), SoundKind::k_fire), 1u);

    differ.emit({second}, {}, {}, SoundOrigin::k_local, k_now + 10, k_epoch, &queue);
    EXPECT_TRUE(queue.drain().empty()) << "a part the filter held back is still seen";
}

TEST(SoundDifferTest, EveryFireComesBeforeEveryExplosion) {
    SoundDiffer differ;
    SoundQueue queue;
    differ.emit({projectile(41, 1, k_disc_weapon), projectile(42, 2, k_disc_weapon)},
                {explosion(10'000'000, 100), explosion(20'000'000, 200)}, {}, SoundOrigin::k_local,
                k_now, k_epoch, &queue);
    std::vector<SoundEvent> const out = queue.drain();
    ASSERT_EQ(out.size(), 4u);
    EXPECT_EQ(out[0].kind, SoundKind::k_fire);
    EXPECT_EQ(out[1].kind, SoundKind::k_fire);
    EXPECT_EQ(out[2].kind, SoundKind::k_explosion);
    EXPECT_EQ(out[3].kind, SoundKind::k_explosion);
}

TEST(SoundDifferTest, ResetMakesASeenProjectileAndExplosionSoundAgain) {
    ProjectileState const p = projectile(51, 1, k_disc_weapon);
    Explosion const e = explosion(10'000'000, 100);
    SoundDiffer differ;
    SoundQueue queue;
    differ.emit({p}, {e}, {}, SoundOrigin::k_local, k_now, k_epoch, &queue);
    ASSERT_EQ(queue.drain().size(), 2u);

    differ.reset();
    differ.emit({p}, {e}, {}, SoundOrigin::k_local, k_now + 10, k_epoch, &queue);
    std::vector<SoundEvent> const out = queue.drain();
    EXPECT_EQ(countKind(out, SoundKind::k_fire), 1u);
    EXPECT_EQ(countKind(out, SoundKind::k_explosion), 1u);
}

TEST(SoundDifferTest, PassingThePruneThresholdNeverResoundsWhatIsStillOffered) {
    std::size_t const threshold = SoundDiffer::k_seen_set_prune_threshold;
    std::vector<ProjectileState> history;
    std::vector<Explosion> blasts;
    for (std::size_t i = 1; i <= threshold; ++i) {
        history.push_back(projectile(i, 1, k_disc_weapon));
        blasts.push_back(explosion(10'000'000, static_cast<std::int64_t>(i)));
    }
    SoundDiffer differ;
    SoundQueue queue;
    differ.emit(history, blasts, {}, SoundOrigin::k_local, k_now, k_epoch, &queue);
    ASSERT_EQ(countKind(queue.drain(), SoundKind::k_fire), threshold);

    std::uint64_t const fresh_id = threshold + 1;
    std::int64_t const fresh_x = static_cast<std::int64_t>(threshold) + 1;
    std::vector<ProjectileState> const in_flight{projectile(1, 1, k_disc_weapon),
                                                 projectile(2, 1, k_disc_weapon),
                                                 projectile(fresh_id, 1, k_disc_weapon)};
    std::vector<Explosion> const live_blasts{explosion(10'000'000, 1),
                                             explosion(10'000'000, fresh_x)};
    differ.emit(in_flight, live_blasts, {}, SoundOrigin::k_local, k_now + 10, k_epoch, &queue);
    std::vector<SoundEvent> const passing = queue.drain();
    EXPECT_EQ(countKind(passing, SoundKind::k_fire), 1u);
    EXPECT_EQ(countKind(passing, SoundKind::k_explosion), 1u);

    differ.emit(in_flight, live_blasts, {}, SoundOrigin::k_local, k_now + 20, k_epoch, &queue);
    EXPECT_TRUE(queue.drain().empty());
}

// ---- pushMineSoundCues -------------------------------------------------------------------

MineSoundCueOut cue(std::uint64_t id, MineSoundCue kind, std::int64_t x_mm) {
    return MineSoundCueOut{id, pointMm(x_mm, -300, 40), kind};
}

TEST(PushMineSoundCuesTest, AnArmedCueIsOneArmedBeepAtPlayAt) {
    SoundQueue queue;
    MineSoundCueOut const c = cue(1, MineSoundCue::k_armed, 700);
    pushMineSoundCues({c}, SoundOrigin::k_remote, k_now, k_epoch, &queue);
    std::vector<SoundEvent> const out = queue.drain();
    ASSERT_EQ(out.size(), 1u);
    EXPECT_EQ(out[0].kind, SoundKind::k_mine_armed);
    EXPECT_EQ(out[0].play_at_ns, k_now);
    EXPECT_EQ(out[0].origin, SoundOrigin::k_remote);
    EXPECT_EQ(out[0].tape_epoch_ns, k_epoch);
    EXPECT_EQ(out[0].weapon, weapon::WeaponType::k_none);
    expectSameVec(out[0].source_position, toSoundVec3(c.position));
}

TEST(PushMineSoundCuesTest, AnAlertCueIsTwoBeepsOneGapApart) {
    SoundQueue queue;
    MineSoundCueOut const c = cue(1, MineSoundCue::k_alert, 700);
    pushMineSoundCues({c}, SoundOrigin::k_local, k_now, k_epoch, &queue);
    std::vector<SoundEvent> const out = queue.drain();
    ASSERT_EQ(out.size(), 2u);
    for (SoundEvent const& e : out) {
        EXPECT_EQ(e.kind, SoundKind::k_mine_alert);
        EXPECT_EQ(e.origin, SoundOrigin::k_local);
        EXPECT_EQ(e.tape_epoch_ns, k_epoch);
        expectSameVec(e.source_position, toSoundVec3(c.position));
    }
    EXPECT_EQ(out[0].play_at_ns, k_now);
    EXPECT_EQ(out[1].play_at_ns - out[0].play_at_ns, k_mine_alert_double_beep_gap_ns);
}

TEST(PushMineSoundCuesTest, SeveralCuesSoundInCueOrder) {
    SoundQueue queue;
    MineSoundCueOut const alert = cue(1, MineSoundCue::k_alert, 100);
    MineSoundCueOut const armed = cue(2, MineSoundCue::k_armed, 900);
    pushMineSoundCues({alert, armed}, SoundOrigin::k_local, k_now, k_epoch, &queue);
    std::vector<SoundEvent> const out = queue.drain();
    ASSERT_EQ(out.size(), 3u);
    EXPECT_EQ(out[0].kind, SoundKind::k_mine_alert);
    EXPECT_EQ(out[1].kind, SoundKind::k_mine_alert);
    EXPECT_EQ(out[2].kind, SoundKind::k_mine_armed);
    expectSameVec(out[2].source_position, toSoundVec3(armed.position));
}

TEST(PushMineSoundCuesTest, NoCuesPushNothing) {
    SoundQueue queue;
    pushMineSoundCues({}, SoundOrigin::k_local, k_now, k_epoch, &queue);
    EXPECT_TRUE(queue.drain().empty());
}

// ---- publishHitConfirmation --------------------------------------------------------------

// Publishes `builder` and reads the hit back the way the render thread does.
HitConfirmation publishedHit(SessionViewBuilder& builder) {
    SnapshotBuffer<SessionView> buffer;
    builder.publish(&buffer);
    return buffer.read().hit;
}

DamageEvent damage(std::uint64_t source, std::uint64_t target, std::int32_t amount) {
    DamageEvent d;
    d.source_owner = source;
    d.target_agent = target;
    d.amount = amount;
    return d;
}

TEST(PublishHitConfirmationTest, NoDamageEventsLeaveTheLastHitAsItWas) {
    SessionViewBuilder builder;
    builder.setHit(HitConfirmation{true, 123});
    publishHitConfirmation(WorldStepEvents{}, /*local_agent_id=*/0, k_now, &builder);
    HitConfirmation const hit = publishedHit(builder);
    EXPECT_TRUE(hit.available);
    EXPECT_EQ(hit.hit_at_ns, 123);
}

TEST(PublishHitConfirmationTest, SelfDamageOrAnotherSourcesDamageLeaveItUnchanged) {
    SessionViewBuilder builder;
    builder.setHit(HitConfirmation{true, 123});
    WorldStepEvents events;
    events.damage.push_back(damage(0, 0, 10));  // self-damage
    events.damage.push_back(damage(3, 5, 10));  // someone else's hit
    events.damage.push_back(damage(3, 0, 10));  // someone else hitting the local player
    publishHitConfirmation(events, /*local_agent_id=*/0, k_now, &builder);
    HitConfirmation const hit = publishedHit(builder);
    EXPECT_TRUE(hit.available);
    EXPECT_EQ(hit.hit_at_ns, 123);
}

TEST(PublishHitConfirmationTest, AConfirmingEventPublishesAHitAtNow) {
    SessionViewBuilder builder;
    WorldStepEvents events;
    events.damage.push_back(damage(3, 5, 10));
    events.damage.push_back(damage(0, 5, 10));
    publishHitConfirmation(events, /*local_agent_id=*/0, k_now, &builder);
    HitConfirmation const hit = publishedHit(builder);
    EXPECT_TRUE(hit.available);
    EXPECT_EQ(hit.hit_at_ns, k_now);
}

TEST(PublishHitConfirmationTest, AConfirmedHitPublishesAnUnblockedHitAtNow) {
    SessionViewBuilder builder;
    builder.setHit(HitConfirmation{true, 123, true});
    WorldStepEvents events;
    events.damage.push_back(damage(0, 5, 10));
    publishHitConfirmation(events, /*local_agent_id=*/0, k_now, &builder);
    HitConfirmation const hit = publishedHit(builder);
    EXPECT_TRUE(hit.available);
    EXPECT_EQ(hit.hit_at_ns, k_now);
    EXPECT_FALSE(hit.blocked);
}

BucklerBlockEvent blockOf(std::uint64_t source, std::uint64_t target) {
    BucklerBlockEvent b;
    b.source_owner = source;
    b.target_agent = target;
    b.absorbed = 10;
    return b;
}

TEST(PublishHitConfirmationTest, ABlockedOnlyTickPublishesABlockedHitAtNow) {
    SessionViewBuilder builder;
    WorldStepEvents events;
    events.buckler_blocks.push_back(blockOf(0, 5));
    publishHitConfirmation(events, /*local_agent_id=*/0, k_now, &builder);
    HitConfirmation const hit = publishedHit(builder);
    EXPECT_TRUE(hit.available);
    EXPECT_EQ(hit.hit_at_ns, k_now);
    EXPECT_TRUE(hit.blocked);
}

TEST(PublishHitConfirmationTest, AHitAndABlockInOneTickPublishAnUnblockedHit) {
    SessionViewBuilder builder;
    WorldStepEvents events;
    events.buckler_blocks.push_back(blockOf(0, 5));
    events.damage.push_back(damage(0, 6, 10));
    publishHitConfirmation(events, /*local_agent_id=*/0, k_now, &builder);
    HitConfirmation const hit = publishedHit(builder);
    EXPECT_TRUE(hit.available);
    EXPECT_EQ(hit.hit_at_ns, k_now);
    EXPECT_FALSE(hit.blocked);
}

TEST(PublishHitConfirmationTest, NeitherLeavesABlockedLastHitUnchanged) {
    SessionViewBuilder builder;
    builder.setHit(HitConfirmation{true, 123, true});
    WorldStepEvents events;
    events.buckler_blocks.push_back(blockOf(3, 5));  // someone else's block
    events.buckler_blocks.push_back(blockOf(0, 0));  // own splash
    publishHitConfirmation(events, /*local_agent_id=*/0, k_now, &builder);
    HitConfirmation const hit = publishedHit(builder);
    EXPECT_TRUE(hit.available);
    EXPECT_EQ(hit.hit_at_ns, 123);
    EXPECT_TRUE(hit.blocked);
}

// The authoritative paths publish only the confirmed stage: one marker, never a predicted one.
TEST(PublishHitConfirmationTest, AConfirmingEventPublishesNoPredictedStage) {
    SessionViewBuilder builder;
    WorldStepEvents events;
    events.damage.push_back(damage(0, 5, 10));
    publishHitConfirmation(events, /*local_agent_id=*/0, k_now, &builder);
    EXPECT_FALSE(publishedHit(builder).predicted_available);
}

TEST(PublishHitConfirmationTest, ABlockedOnlyTickPublishesNoPredictedStage) {
    SessionViewBuilder builder;
    WorldStepEvents events;
    events.buckler_blocks.push_back(blockOf(0, 5));
    publishHitConfirmation(events, /*local_agent_id=*/0, k_now, &builder);
    EXPECT_FALSE(publishedHit(builder).predicted_available);
}

// ---- produceAuthoritativeSounds ----------------------------------------------------------

TEST(ProduceAuthoritativeSoundsTest, NothingAloftAndNoEventsPushNothing) {
    GameMap const map = makeFlatMapLocal();
    WorldState world;
    std::unordered_set<std::uint64_t> scheduled;
    SoundQueue queue;
    produceAuthoritativeSounds(world, WorldStepEvents{}, PlayerInputState{}, map, k_now, k_epoch,
                               &scheduled, &queue);
    EXPECT_TRUE(queue.drain().empty());
    EXPECT_TRUE(scheduled.empty());
}

TEST(ProduceAuthoritativeSoundsTest, AnImminentDiscIsLedOnceAWholeTickOrFewAheadAndScheduled) {
    GameMap const map = makeFlatMapLocal();
    WorldState const world = worldWithImminentDisc(777);
    std::unordered_set<std::uint64_t> scheduled;
    SoundQueue queue;
    produceAuthoritativeSounds(world, WorldStepEvents{}, PlayerInputState{}, map, k_now, k_epoch,
                               &scheduled, &queue);
    std::vector<SoundEvent> const out = queue.drain();

    ASSERT_EQ(out.size(), 1u);
    EXPECT_EQ(out[0].kind, SoundKind::k_explosion);
    EXPECT_EQ(out[0].origin, SoundOrigin::k_local);
    EXPECT_EQ(out[0].tape_epoch_ns, k_epoch);
    std::int64_t const lead_ns = out[0].play_at_ns - k_now;
    EXPECT_GT(lead_ns, 0);
    EXPECT_EQ(lead_ns % k_physics_tick_ns, 0);
    EXPECT_LE(lead_ns, std::int64_t{k_explosion_sound_lookahead_ticks} * k_physics_tick_ns);
    EXPECT_TRUE(scheduled.contains(777u));

    // The same call on the same world: the id is scheduled, so no second lead.
    produceAuthoritativeSounds(world, WorldStepEvents{}, PlayerInputState{}, map, k_now, k_epoch,
                               &scheduled, &queue);
    EXPECT_EQ(countKind(queue.drain(), SoundKind::k_explosion), 0u);
    EXPECT_TRUE(scheduled.contains(777u)) << "still aloft, so still scheduled";
}

TEST(ProduceAuthoritativeSoundsTest, AScheduledIdWithNoProjectileIsErased) {
    GameMap const map = makeFlatMapLocal();
    WorldState world;
    std::unordered_set<std::uint64_t> scheduled = {999u};
    SoundQueue queue;
    produceAuthoritativeSounds(world, WorldStepEvents{}, PlayerInputState{}, map, k_now, k_epoch,
                               &scheduled, &queue);
    EXPECT_FALSE(scheduled.contains(999u));
}

TEST(ProduceAuthoritativeSoundsTest, AFireEventSoundsAsAuthoritativeEventSoundsSaysAfterTheLead) {
    GameMap const map = makeFlatMapLocal();
    WorldState const world = worldWithImminentDisc(777);
    WorldStepEvents events;
    FireEvent fire;
    fire.owner = 7;
    fire.projectile_id = 778;
    fire.weapon = k_disc_weapon;
    events.fires.push_back(fire);

    std::unordered_set<std::uint64_t> expected_scheduled;
    std::vector<SoundEvent> const expected =
        authoritativeEventSounds(events, world.agents, k_now, k_epoch, &expected_scheduled);
    ASSERT_EQ(expected.size(), 1u) << "test setup: one fire, one cue";

    std::unordered_set<std::uint64_t> scheduled;
    SoundQueue queue;
    produceAuthoritativeSounds(world, events, PlayerInputState{}, map, k_now, k_epoch, &scheduled,
                               &queue);
    std::vector<SoundEvent> const out = queue.drain();

    ASSERT_EQ(out.size(), 2u);
    EXPECT_EQ(out[0].kind, SoundKind::k_explosion) << "the lead comes first";
    SoundEvent const& f = out[1];
    EXPECT_EQ(f.kind, SoundKind::k_fire);
    EXPECT_EQ(f.kind, expected[0].kind);
    EXPECT_EQ(f.origin, expected[0].origin);
    EXPECT_EQ(f.weapon, expected[0].weapon);
    EXPECT_EQ(f.source_id, expected[0].source_id);
    EXPECT_EQ(f.play_at_ns, expected[0].play_at_ns);
    EXPECT_EQ(f.tape_epoch_ns, expected[0].tape_epoch_ns);
    expectSameVec(f.source_position, expected[0].source_position);
}

// ---- the round or mine a sound names (SoundEvent::object_id) -----------------------------

TEST(SoundObjectIdTest, TheDiffersFiresAndBlastsNameTheirRounds) {
    Explosion blast = explosion(10'000'000, 100);
    blast.projectile_id = 61;
    SoundDiffer differ;
    SoundQueue queue;
    differ.emit({projectile(41, 1, k_disc_weapon), projectile(42, 2, k_disc_weapon)}, {blast}, {},
                SoundOrigin::k_local, k_now, k_epoch, &queue);
    std::vector<SoundEvent> const out = queue.drain();
    ASSERT_EQ(out.size(), 3u);
    EXPECT_EQ(out[0].object_id, std::optional<std::uint64_t>{41});
    EXPECT_EQ(out[1].object_id, std::optional<std::uint64_t>{42});
    EXPECT_EQ(out[2].object_id, std::optional<std::uint64_t>{61});
}

TEST(SoundObjectIdTest, EveryBeepOfAMineNamesTheMinesOwnBlastId) {
    SoundQueue queue;
    pushMineSoundCues({cue(5, MineSoundCue::k_armed, 100), cue(6, MineSoundCue::k_alert, 900)},
                      SoundOrigin::k_local, k_now, k_epoch, &queue);
    std::vector<SoundEvent> const out = queue.drain();
    ASSERT_EQ(out.size(), 3u);
    EXPECT_EQ(out[0].object_id, std::optional{deployableProjectileId(5, 0)});
    EXPECT_EQ(out[1].object_id, std::optional{deployableProjectileId(6, 0)});
    EXPECT_EQ(out[2].object_id, std::optional{deployableProjectileId(6, 0)});
    for (SoundEvent const& e : out) EXPECT_EQ(e.source_id, std::nullopt);
}

TEST(SoundObjectIdTest, ALedBlastNamesItsRoundAndItsOwner) {
    std::unordered_set<std::uint64_t> scheduled;
    SoundQueue queue;
    WorldState const world = worldWithImminentDisc(777);
    produceAuthoritativeSounds(world, WorldStepEvents{}, PlayerInputState{}, makeFlatMapLocal(),
                               k_now, k_epoch, &scheduled, &queue);
    std::vector<SoundEvent> const out = queue.drain();
    ASSERT_EQ(out.size(), 1u);
    ASSERT_EQ(out[0].kind, SoundKind::k_explosion);
    EXPECT_EQ(out[0].object_id, std::optional<std::uint64_t>{777});
    EXPECT_EQ(out[0].source_id, std::optional{world.projectiles.front().spawn.owner});
}

// A point-blank blast is led before a watcher's lists name its round: only its owner tells that it
// is known.
TEST(SoundObjectIdTest, ALedBlastIsAudibleToAWatcherWhoKnowsOnlyItsOwner) {
    WorldState const world = worldWithImminentDisc(777);
    std::unordered_set<std::uint64_t> scheduled;
    SoundQueue queue;
    produceAuthoritativeSounds(world, WorldStepEvents{}, PlayerInputState{}, makeFlatMapLocal(),
                               k_now, k_epoch, &scheduled, &queue);
    std::vector<SoundEvent> const out = queue.drain();
    ASSERT_EQ(out.size(), 1u);
    ASSERT_EQ(out[0].kind, SoundKind::k_explosion);

    std::uint64_t const owner = world.projectiles.front().spawn.owner;
    SoundKnowledge knowledge;
    knowledge.active = true;
    EXPECT_FALSE(soundAudible(knowledge, out[0]));
    knowledge.agents = {owner + 1};
    EXPECT_FALSE(soundAudible(knowledge, out[0]));
    knowledge.agents = {owner};
    EXPECT_TRUE(soundAudible(knowledge, out[0]));
}

// ---- pushAuthoritativeFeedback -----------------------------------------------------------

TEST(PushAuthoritativeFeedbackTest, AFlagEventsCueSoundsAtNowAndEveryAgentIsObserved) {
    WorldState world;
    PlayerState a;
    a.spawn.agent_id = 3;
    a.live.body.position = pointMm(1000, 2000, 300);
    PlayerState b;
    b.spawn.agent_id = 8;
    b.live.body.position = pointMm(-500, 40, 0);
    world.agents = {a, b};

    MatchEventData taken;
    taken.kind = MatchEventKind::k_flag_taken;
    taken.subject_agent = 3;
    std::optional<SoundKind> const want = flagCueFor(taken, 0);
    ASSERT_TRUE(want.has_value()) << "test setup: a flag grab has a cue";

    std::map<std::uint64_t, SoundVec3> last_positions;
    SoundQueue queue;
    pushAuthoritativeFeedback(WorldStepEvents{}, world, {taken}, {}, k_now, k_epoch,
                              &last_positions, &queue);
    std::vector<SoundEvent> const out = queue.drain();

    bool found = false;
    for (SoundEvent const& e : out) {
        if (e.kind == *want) {
            found = true;
            EXPECT_EQ(e.play_at_ns, k_now);
            EXPECT_EQ(e.tape_epoch_ns, k_epoch);
        }
    }
    EXPECT_TRUE(found) << "the flag cue was pushed";

    ASSERT_EQ(last_positions.size(), 2u);
    for (PlayerState const& agent : world.agents) {
        ASSERT_TRUE(last_positions.contains(agent.spawn.agent_id));
        expectSameVec(last_positions.at(agent.spawn.agent_id),
                      toSoundVec3(agent.live.body.position));
    }
}

// A fatal hit on the ego reads as one (pool_after 0) even while the world still holds an ego body
// (the host's death-respawn body of the same tick); without the death the pool is the body's.
double egoHurtIntensity(bool ego_died) {
    WorldState world;
    world.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    WorldStepEvents events;
    DamageEvent hit;
    hit.source_owner = 5;
    hit.target_agent = k_ego_agent_id;
    hit.amount = 10;
    events.damage.push_back(hit);
    if (ego_died) events.deaths.push_back(DeathEvent{.killer = 5, .victim = k_ego_agent_id});
    std::map<std::uint64_t, SoundVec3> last_positions;
    SoundQueue queue;
    pushAuthoritativeFeedback(events, world, {}, {}, k_now, k_epoch, &last_positions, &queue);
    for (SoundEvent const& e : queue.drain()) {
        if (e.kind == SoundKind::k_hurt) return e.intensity;
    }
    ADD_FAILURE() << "no hurt cue for the ego";
    return -1.0;
}

TEST(PushAuthoritativeFeedbackTest, AFatalHitOnTheEgoReadsAsOneEvenWithABodyInTheWorld) {
    EXPECT_DOUBLE_EQ(egoHurtIntensity(true), hurtSeverity(10, 0));
    EXPECT_LT(egoHurtIntensity(false), hurtSeverity(10, 0))
        << "test setup: without the death the body's pool softens the hit";
}

// The ego (k_ego_agent_id) counted on team 1 by its score row alone (no body in the world) hears
// a k_flag_taken from the stand of `flag_team`: the events pushAuthoritativeFeedback queues.
std::vector<SoundEvent> feedbackForEgoOnTeam1(std::uint8_t flag_team) {
    MatchEventData taken;
    taken.kind = MatchEventKind::k_flag_taken;
    taken.subject_agent = 9;
    taken.winner_team = flag_team;
    taken.detail = 0;
    PlayerScore ego;
    ego.agent_id = k_ego_agent_id;
    ego.team_id = 1;
    std::map<std::uint64_t, SoundVec3> last_positions;
    SoundQueue queue;
    pushAuthoritativeFeedback(WorldStepEvents{}, WorldState{}, {taken}, {ego}, k_now, k_epoch,
                              &last_positions, &queue);
    return queue.drain();
}

TEST(PushAuthoritativeFeedbackTest, TheEgosOwnFlagTakenFromItsStandQueuesTheAlarmNotTheGrab) {
    std::vector<SoundEvent> const kinds = feedbackForEgoOnTeam1(1);
    EXPECT_EQ(countKind(kinds, SoundKind::k_flag_alarm), 1u);
    EXPECT_EQ(countKind(kinds, SoundKind::k_flag_grab), 0u);
}

TEST(PushAuthoritativeFeedbackTest, AnotherTeamsFlagTakenQueuesTheGrab) {
    std::vector<SoundEvent> const kinds = feedbackForEgoOnTeam1(2);
    EXPECT_EQ(countKind(kinds, SoundKind::k_flag_grab), 1u);
    EXPECT_EQ(countKind(kinds, SoundKind::k_flag_alarm), 0u);
}

// ---- smoke: the flag alarm from the authoritative feed through the mixer ------------------

TEST(SessionSoundsSmokeTest, TheEgosFlagAlarmIsQueuedAndRendersAudibly) {
    std::vector<SoundEvent> const events = feedbackForEgoOnTeam1(1);
    auto const alarm = std::find_if(events.begin(), events.end(), [](SoundEvent const& e) {
        return e.kind == SoundKind::k_flag_alarm;
    });
    ASSERT_NE(alarm, events.end());

    constexpr int k_rate = 48'000;
    SoundMixer mixer(k_rate);
    mixer.push(*alarm);
    std::vector<float> const pcm = mixer.renderChunk(alarm->play_at_ns, k_rate);
    EXPECT_TRUE(std::any_of(pcm.begin(), pcm.end(), [](float s) { return s != 0.0F; }));
}

// ---- smoke: one authoritative disc shot through a GameServer -----------------------------

// The host loop's calls on a real server: the ego fires one disc at the ground (fire pressed for
// one tick), and each tick's world and events go through produceAuthoritativeSounds and
// pushAuthoritativeFeedback. The disc sounds one fire and exactly one explosion: the look-ahead
// lead and the authoritative detonation never both sound it.
TEST(SessionSoundsSmokeTest, OneDiscShotSoundsOneFireAndOneExplosion) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    PlayerState ego = makeAgent(0.0, 0.0);
    ego.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] = k_disc_weapon;
    std::uint64_t const ego_id = server.addAgent(ego);

    std::unordered_set<std::uint64_t> scheduled;
    std::map<std::uint64_t, SoundVec3> last_positions;
    SoundQueue queue;
    std::vector<SoundEvent> heard;
    bool detonated = false;
    int ticks_after_detonation = 0;
    std::int64_t now = k_now;

    auto run_tick = [&](PlayerInputState in) {
        in.controls.tick = server.state().tick;
        server.setInput(ego_id, in);
        server.tick();
        produceAuthoritativeSounds(server.state(), server.events(), in, server.map(), now, k_epoch,
                                   &scheduled, &queue);
        pushAuthoritativeFeedback(server.events(), server.state(), {}, {}, now, k_epoch,
                                  &last_positions, &queue);
        for (SoundEvent const& e : queue.drain()) heard.push_back(e);
        if (!server.events().explosions.empty()) detonated = true;
        now += k_physics_tick_ns;
    };

    // Switch to the disc launcher and let the switch finish before the trigger is pressed.
    PlayerInputState idle;
    idle.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    idle.controls.aim_target = pointMm(3000, 0, 0);
    for (int t = 0; t < 100; ++t) run_tick(idle);
    ASSERT_EQ(countKind(heard, SoundKind::k_fire) + countKind(heard, SoundKind::k_explosion), 0u)
        << "test setup: an idle ego neither fires nor explodes";

    PlayerInputState fire = idle;
    fire.controls.fire_held = true;
    fire.intents.fire_pressed = true;
    run_tick(fire);  // fire pressed for this one tick only
    ASSERT_FALSE(server.state().projectiles.empty()) << "test setup: the disc left the muzzle";
    for (int t = 0; t < 300 && ticks_after_detonation < 10; ++t) {
        run_tick(idle);
        if (detonated) ++ticks_after_detonation;
    }
    ASSERT_TRUE(detonated) << "the disc reached the ground";

    EXPECT_EQ(countKind(heard, SoundKind::k_fire), 1u);
    EXPECT_EQ(countKind(heard, SoundKind::k_explosion), 1u);
}

}  // namespace
}  // namespace unbound
