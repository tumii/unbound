#include "src/unbound/app/sound_feed.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <unordered_set>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/audio/sound_cues.hpp"
#include "src/unbound/audio/sound_mixer.hpp"
#include "src/unbound/audio/spatial.hpp"
#include "src/unbound/audio/voice_budget.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"

// The pure event/world -> sound mapping of every session path.
namespace unbound {
namespace {

using weapon::WeaponType;

constexpr std::int64_t k_now = 5'000'000'000;
constexpr std::int64_t k_epoch = 4'000'000'000;
constexpr std::int64_t k_ms_ns = 1'000'000;

Vec3Point<ExactLength> pointMm(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3Point<ExactLength>{x * mm, y * mm, z * mm};
}

Vec3<ExactSpeed> speedMm(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3<ExactSpeed>{x * mm / s, y * mm / s, z * mm / s};
}

void expectVecEq(SoundVec3 const& a, SoundVec3 const& b) {
    EXPECT_DOUBLE_EQ(a.x, b.x);
    EXPECT_DOUBLE_EQ(a.y, b.y);
    EXPECT_DOUBLE_EQ(a.z, b.z);
}

SoundVec3 const k_zero{};

PlayerState agentWith(std::uint64_t id, WeaponType current_weapon,
                      suit::SuitType suit = suit::SuitType::k_light) {
    PlayerState p = makeAgent(1000.0 * static_cast<double>(id), 2000.0, id, suit);
    p.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] = current_weapon;
    p.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    p.live.body.velocity = speedMm(100 + static_cast<std::int64_t>(id), -200, 300);
    return p;
}

// ---- collectSoundScene ------------------------------------------------------------

TEST(CollectSoundSceneTest, CarriesTheTapeAndStamp) {
    std::map<std::uint64_t, Vec3d> prev;
    SoundScene const scene =
        collectSoundScene(WorldState{}, TapeState{.rate = -0.5, .epoch_ns = 77}, 1234, &prev);
    EXPECT_DOUBLE_EQ(scene.tape.rate, -0.5);
    EXPECT_EQ(scene.tape.epoch_ns, 77);
    EXPECT_EQ(scene.stamp_ns, 1234);
    EXPECT_TRUE(scene.loops.empty());
}

TEST(CollectSoundSceneTest, AnAgentsLoopsComeInKindOrderWithItsKinematics) {
    WorldState world;
    PlayerState a = agentWith(4, WeaponType::k_chaingun_m);
    a.live.body.jetting = true;
    a.live.body.ski_locked = true;
    a.live.body.skiing = true;
    a.live.vitals.overcharge_remaining_ns = 1'000'000 * ns;
    world.agents.push_back(a);
    std::map<std::uint64_t, Vec3d> prev;
    SoundScene const scene = collectSoundScene(world, TapeState{}, 0, &prev);
    ASSERT_EQ(scene.loops.size(), 5U);
    LoopKind const expected[] = {LoopKind::k_jet, LoopKind::k_attach, LoopKind::k_ski,
                                 LoopKind::k_overcharge, LoopKind::k_spin};
    for (std::size_t i = 0; i < 5; ++i) {
        LoopSource const& l = scene.loops[i];
        EXPECT_EQ(l.kind, expected[i]) << i;
        EXPECT_EQ(l.source_id, 4U);
        EXPECT_EQ(l.owner, 4U);
        expectVecEq(l.position, toSoundVec3(a.live.body.position));
        expectVecEq(l.velocity, toSoundVelocity(a.live.body.velocity));
    }
    EXPECT_EQ(scene.loops[4].weapon, WeaponType::k_chaingun_m);
    std::array<double, 2> const levels = chaingunSpinLevels(a, InventorySlot::k_weapon_2);
    EXPECT_EQ(scene.loops[4].spin_levels, levels);
}

TEST(CollectSoundSceneTest, AnIdleAgentWithoutAChaingunHasNoLoops) {
    WorldState world;
    world.agents.push_back(agentWith(1, WeaponType::k_disc_launcher_m));
    std::map<std::uint64_t, Vec3d> prev;
    EXPECT_TRUE(collectSoundScene(world, TapeState{}, 0, &prev).loops.empty());
}

TEST(CollectSoundSceneTest, AnIdleChaingunStillHasASpinSource) {
    WorldState world;
    world.agents.push_back(agentWith(1, WeaponType::k_chaingun_s));
    std::map<std::uint64_t, Vec3d> prev;
    SoundScene const scene = collectSoundScene(world, TapeState{}, 0, &prev);
    ASSERT_EQ(scene.loops.size(), 1U);
    EXPECT_EQ(scene.loops[0].kind, LoopKind::k_spin);
    EXPECT_EQ(scene.loops[0].spin_levels, (std::array<double, 2>{0.0, 0.0}));
}

TEST(CollectSoundSceneTest, AttachCarveWorkUsesAndReplacesThePreviousVelocities) {
    WorldState world;
    PlayerState a = agentWith(2, WeaponType::k_disc_launcher_m);
    a.live.body.ski_locked = true;
    world.agents.push_back(a);
    std::map<std::uint64_t, Vec3d> prev{{99, Vec3d{1.0, 2.0, 3.0}}};

    SoundScene const first = collectSoundScene(world, TapeState{}, 0, &prev);
    ASSERT_EQ(first.loops.size(), 1U);
    EXPECT_DOUBLE_EQ(first.loops[0].carve_work, 0.0);
    ASSERT_EQ(prev.size(), 1U);
    ASSERT_EQ(prev.count(2), 1U);
    Vec3d const current = prev.at(2);
    EXPECT_DOUBLE_EQ(current.x, toSoundVelocity(a.live.body.velocity).x);
    EXPECT_DOUBLE_EQ(current.z, toSoundVelocity(a.live.body.velocity).z);

    Vec3d const earlier{30'000.0, 0.0, 0.0};
    prev[2] = earlier;
    SoundScene const second = collectSoundScene(world, TapeState{}, 0, &prev);
    EXPECT_DOUBLE_EQ(second.loops[0].carve_work, carveWork(earlier, current));
}

ProjectileState round(std::uint64_t id, std::uint64_t owner, WeaponType w,
                      ProjectileMotion motion = ProjectileMotion::k_free) {
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.owner = owner;
    p.spawn.weapon = w;
    p.live.motion = motion;
    p.live.position = pointMm(static_cast<std::int64_t>(id) * 10, 20, 30);
    p.live.prev_position = p.live.position;
    p.live.velocity = speedMm(1000, 2000, -3000 - static_cast<std::int64_t>(id));
    return p;
}

TEST(CollectSoundSceneTest, FlybysAreFreeRoundsOfFlybyWeaponsAfterTheAgents) {
    WorldState world;
    PlayerState a = agentWith(1, WeaponType::k_disc_launcher_m);
    a.live.body.jetting = true;
    world.agents.push_back(a);
    ASSERT_TRUE(hasFlyby(WeaponType::k_disc_launcher_m));
    ASSERT_FALSE(hasFlyby(WeaponType::k_railgun));
    world.projectiles.push_back(round(10, 1, WeaponType::k_disc_launcher_m));
    world.projectiles.push_back(round(11, 1, WeaponType::k_railgun));
    world.projectiles.push_back(
        round(12, 1, WeaponType::k_grenade_sticky_explosive, ProjectileMotion::k_stuck));
    world.projectiles.push_back(round(13, 5, WeaponType::k_chaingun_l));
    std::map<std::uint64_t, Vec3d> prev;
    SoundScene const scene = collectSoundScene(world, TapeState{}, 0, &prev);
    ASSERT_EQ(scene.loops.size(), 3U);
    EXPECT_EQ(scene.loops[0].kind, LoopKind::k_jet);
    for (std::size_t i = 1; i < 3; ++i) {
        ProjectileState const& p = world.projectiles[i == 1 ? 0 : 3];
        LoopSource const& l = scene.loops[i];
        EXPECT_EQ(l.kind, LoopKind::k_flyby);
        EXPECT_EQ(l.source_id, p.spawn.id);
        EXPECT_EQ(l.owner, p.spawn.owner);
        EXPECT_EQ(l.weapon, p.spawn.weapon);
        expectVecEq(l.position, toSoundVec3(p.live.position));
        expectVecEq(l.velocity, toSoundVelocity(p.live.velocity));
    }
}

// ---- small helpers ----------------------------------------------------------------

TEST(OwnerVelocityTest, PresentIsTheBodyVelocityAbsentIsZero) {
    std::vector<PlayerState> const agents{agentWith(1, WeaponType::k_none),
                                          agentWith(2, WeaponType::k_none)};
    expectVecEq(ownerVelocity(agents, 2), toSoundVelocity(agents[1].live.body.velocity));
    expectVecEq(ownerVelocity(agents, 9), k_zero);
}

TEST(BounceIntensityTest, IsTheSpeedOverTheLaunchSpeedClamped) {
    WeaponType const w = WeaponType::k_grenade_launcher_m;
    double const launch =
        static_cast<double>(weapon::describe(w).launch_speed.numerical_value_in(mm / s));
    ASSERT_GT(launch, 0.0);
    EXPECT_NEAR(bounceIntensity(w, SoundVec3{0.0, launch * 0.3, launch * 0.4}), 0.5, 1e-9);
    EXPECT_DOUBLE_EQ(bounceIntensity(w, SoundVec3{launch * 3.0, 0.0, 0.0}), 1.0);
    EXPECT_DOUBLE_EQ(bounceIntensity(w, k_zero), 0.0);
}

TEST(BounceIntensityTest, ZeroLaunchSpeedIsFull) {
    ASSERT_LE(weapon::describe(WeaponType::k_none).launch_speed.numerical_value_in(mm / s), 0);
    EXPECT_DOUBLE_EQ(bounceIntensity(WeaponType::k_none, SoundVec3{1.0, 0.0, 0.0}), 1.0);
}

// ---- authoritativeEventSounds -----------------------------------------------------------

BounceEvent bounceEvent(std::uint64_t owner, std::uint64_t id) {
    return BounceEvent{.tick = tickFromNanos(0),
                       .owner = owner,
                       .projectile_id = id,
                       .weapon = WeaponType::k_grenade_bouncy_explosive,
                       .position = pointMm(5, 6, 7),
                       .velocity = speedMm(3000, 0, 4000)};
}

void expectCommon(SoundEvent const& e, SoundOrigin origin, std::int64_t play_at) {
    EXPECT_EQ(e.origin, origin);
    EXPECT_EQ(e.play_at_ns, play_at);
    EXPECT_EQ(e.tape_epoch_ns, k_epoch);
}

TEST(AuthoritativeEventSoundsTest, EveryKindInOrderWithItsSourceRules) {
    std::vector<PlayerState> const agents{agentWith(1, WeaponType::k_none),
                                          agentWith(2, WeaponType::k_none)};
    WorldStepEvents events;
    events.bounces.push_back(bounceEvent(2, 70));
    events.explosions.push_back(ExplosionEvent{.owner = 2,
                                               .projectile_id = 60,
                                               .weapon = WeaponType::k_grenade_impact_shock,
                                               .position = pointMm(1, 2, 3)});
    events.melee_swings.push_back(MeleeSwingEvent{.owner = 1, .position = pointMm(4, 4, 4)});
    events.fires.push_back(FireEvent{.owner = 1,
                                     .projectile_id = 50,
                                     .weapon = WeaponType::k_pistol,
                                     .position = pointMm(9, 8, 7),
                                     .velocity = speedMm(99'000, 0, 0)});
    events.fires.push_back(
        FireEvent{.owner = 7, .projectile_id = 51, .weapon = WeaponType::k_shotgun});
    std::unordered_set<std::uint64_t> scheduled{12345};

    std::vector<SoundEvent> const out =
        authoritativeEventSounds(events, agents, k_now, k_epoch, &scheduled);
    ASSERT_EQ(out.size(), 5U);
    for (SoundEvent const& e : out) expectCommon(e, SoundOrigin::k_local, k_now);

    EXPECT_EQ(out[0].kind, SoundKind::k_fire);
    EXPECT_EQ(out[0].weapon, WeaponType::k_pistol);
    EXPECT_EQ(out[0].source_id, std::optional<std::uint64_t>{1});
    expectVecEq(out[0].source_position, toSoundVec3(pointMm(9, 8, 7)));
    expectVecEq(out[0].source_velocity, ownerVelocity(agents, 1));
    EXPECT_EQ(out[1].kind, SoundKind::k_fire);
    EXPECT_EQ(out[1].source_id, std::optional<std::uint64_t>{7});
    expectVecEq(out[1].source_velocity, k_zero);

    EXPECT_EQ(out[2].kind, SoundKind::k_melee_swing);
    EXPECT_EQ(out[2].weapon, WeaponType::k_none);
    EXPECT_EQ(out[2].source_id, std::optional<std::uint64_t>{1});
    expectVecEq(out[2].source_position, toSoundVec3(pointMm(4, 4, 4)));
    expectVecEq(out[2].source_velocity, ownerVelocity(agents, 1));

    EXPECT_EQ(out[3].kind, SoundKind::k_explosion);
    EXPECT_EQ(out[3].weapon, WeaponType::k_grenade_impact_shock);
    EXPECT_EQ(out[3].source_id, std::optional<std::uint64_t>{2});
    expectVecEq(out[3].source_position, toSoundVec3(pointMm(1, 2, 3)));
    expectVecEq(out[3].source_velocity, k_zero);

    EXPECT_EQ(out[4].kind, SoundKind::k_bounce);
    EXPECT_EQ(out[4].weapon, WeaponType::k_grenade_bouncy_explosive);
    EXPECT_EQ(out[4].source_id, std::optional<std::uint64_t>{2});
    expectVecEq(out[4].source_position, toSoundVec3(pointMm(5, 6, 7)));
    expectVecEq(out[4].source_velocity, toSoundVelocity(speedMm(3000, 0, 4000)));
    EXPECT_DOUBLE_EQ(out[4].intensity, bounceIntensity(WeaponType::k_grenade_bouncy_explosive,
                                                       toSoundVelocity(speedMm(3000, 0, 4000))));

    EXPECT_EQ(scheduled, (std::unordered_set<std::uint64_t>{12345}));
}

TEST(AuthoritativeEventSoundsTest, ALookAheadExplosionIsSkippedAndForgotten) {
    WorldStepEvents events;
    events.explosions.push_back(ExplosionEvent{.owner = 2, .projectile_id = 60});
    events.explosions.push_back(ExplosionEvent{.owner = 2, .projectile_id = 61});
    std::unordered_set<std::uint64_t> scheduled{60, 99};
    std::vector<SoundEvent> const out =
        authoritativeEventSounds(events, {}, k_now, k_epoch, &scheduled);
    ASSERT_EQ(out.size(), 1U);
    EXPECT_EQ(out[0].kind, SoundKind::k_explosion);
    EXPECT_EQ(scheduled, (std::unordered_set<std::uint64_t>{99}));
}

TEST(AuthoritativeEventSoundsTest, ABoomBlasterShotIsOneFireCue) {
    WorldStepEvents events;
    for (std::uint64_t k = 0; k < 7; ++k) {
        events.fires.push_back(
            FireEvent{.owner = 3, .projectile_id = 100 + k, .weapon = WeaponType::k_boom_blaster});
    }
    events.fires.push_back(
        FireEvent{.owner = 4, .projectile_id = 200, .weapon = WeaponType::k_pistol});
    events.fires.push_back(
        FireEvent{.owner = 4, .projectile_id = 201, .weapon = WeaponType::k_pistol});
    std::unordered_set<std::uint64_t> scheduled;
    std::vector<SoundEvent> const out =
        authoritativeEventSounds(events, {}, k_now, k_epoch, &scheduled);
    int boom = 0;
    int pistol = 0;
    for (SoundEvent const& e : out) {
        ASSERT_EQ(e.kind, SoundKind::k_fire);
        if (e.weapon == WeaponType::k_boom_blaster) ++boom;
        if (e.weapon == WeaponType::k_pistol) ++pistol;
    }
    EXPECT_EQ(boom, 1);
    EXPECT_EQ(pistol, 2);
}

// ---- ShotCueFilter ----------------------------------------------------------------------

TEST(ShotCueFilterTest, AdmitsOneCuePerOwnerAndTickForShockwaveWeaponsOnly) {
    ShotCueFilter filter;
    TickPoint const t0 = tickFromNanos(10'000'000);
    TickPoint const t1 = tickFromNanos(20'000'000);
    EXPECT_TRUE(filter.admits(WeaponType::k_boom_blaster, 1, t0));
    EXPECT_FALSE(filter.admits(WeaponType::k_boom_blaster, 1, t0));
    EXPECT_TRUE(filter.admits(WeaponType::k_boom_blaster, 2, t0));
    EXPECT_TRUE(filter.admits(WeaponType::k_boom_blaster, 1, t1));
    EXPECT_TRUE(filter.admits(WeaponType::k_shotgun, 1, t0));
    EXPECT_TRUE(filter.admits(WeaponType::k_shotgun, 1, t0));
    EXPECT_FALSE(hasFlyby(WeaponType::k_boom_blaster));
}

// ---- liveNetEventSounds ----------------------------------------------------------------

NetGameEvent netEvent(NetEventKind kind, std::int64_t tick, std::uint64_t owner,
                      WeaponType w = WeaponType::k_disc_launcher_m) {
    NetGameEvent e;
    e.kind = kind;
    e.tick = tickFromNanos(tick * k_test_tick_ns);
    e.owner = owner;
    e.projectile_id = 1000 + static_cast<std::uint64_t>(tick);
    e.weapon = w;
    e.position = pointMm(tick, 2 * tick, 3);
    e.velocity = speedMm(50'000, 0, 0);
    return e;
}

TEST(LiveNetEventSoundsTest, RemoteFiresAndExplosionsSpreadByTickAndCapped) {
    constexpr std::uint64_t k_local = 1;
    std::vector<PlayerState> const agents{agentWith(1, WeaponType::k_none),
                                          agentWith(2, WeaponType::k_none)};
    std::vector<NetGameEvent> const events{
        netEvent(NetEventKind::k_fire, 99, k_local),
        netEvent(NetEventKind::k_fire, 100, 2),
        netEvent(NetEventKind::k_explosion, 103, 3),
        netEvent(NetEventKind::k_explosion, 104, k_local),
        netEvent(NetEventKind::k_bounce, 104, 2),
        netEvent(NetEventKind::k_attach, 104, 2),
        netEvent(NetEventKind::k_despawn, 104, 2),
        netEvent(NetEventKind::k_fire, 160, 2, WeaponType::k_chaingun_l),
    };
    std::vector<SoundEvent> const out = liveNetEventSounds(events, k_local, agents, k_now, k_epoch);
    ASSERT_EQ(out.size(), 3U);
    for (SoundEvent const& e : out) {
        EXPECT_EQ(e.origin, SoundOrigin::k_remote);
        EXPECT_EQ(e.tape_epoch_ns, k_epoch);
    }
    EXPECT_EQ(out[0].kind, SoundKind::k_fire);
    EXPECT_EQ(out[0].play_at_ns, k_now + 1 * k_test_tick_ns);
    EXPECT_EQ(out[0].source_id, std::optional<std::uint64_t>{2});
    EXPECT_EQ(out[0].weapon, WeaponType::k_disc_launcher_m);
    expectVecEq(out[0].source_position, toSoundVec3(events[1].position));
    expectVecEq(out[0].source_velocity, ownerVelocity(agents, 2));

    EXPECT_EQ(out[1].kind, SoundKind::k_explosion);
    EXPECT_EQ(out[1].play_at_ns, k_now + 4 * k_test_tick_ns);
    EXPECT_EQ(out[1].source_id, std::optional<std::uint64_t>{3});
    expectVecEq(out[1].source_velocity, k_zero);

    EXPECT_EQ(out[2].kind, SoundKind::k_fire);
    EXPECT_EQ(out[2].weapon, WeaponType::k_chaingun_l);
    EXPECT_EQ(out[2].play_at_ns, k_now + k_max_remote_spread_ns);
}

TEST(LiveNetEventSoundsTest, EmptyInEmptyOut) {
    EXPECT_TRUE(liveNetEventSounds({}, 1, {}, k_now, k_epoch).empty());
}

// ---- bounceSoundEvents -----------------------------------------------------------------

TEST(BounceSoundEventsTest, OnePerBounceWithTheGivenOrigin) {
    std::vector<BounceEvent> const bounces{bounceEvent(3, 1), bounceEvent(4, 2)};
    for (SoundOrigin const origin : {SoundOrigin::k_local, SoundOrigin::k_remote}) {
        std::vector<SoundEvent> const out = bounceSoundEvents(bounces, origin, k_now, k_epoch);
        ASSERT_EQ(out.size(), 2U);
        for (std::size_t i = 0; i < 2; ++i) {
            expectCommon(out[i], origin, k_now);
            EXPECT_EQ(out[i].kind, SoundKind::k_bounce);
            EXPECT_EQ(out[i].weapon, bounces[i].weapon);
            EXPECT_EQ(out[i].source_id, std::optional<std::uint64_t>{bounces[i].owner});
            expectVecEq(out[i].source_position, toSoundVec3(bounces[i].position));
            expectVecEq(out[i].source_velocity, toSoundVelocity(bounces[i].velocity));
            EXPECT_DOUBLE_EQ(
                out[i].intensity,
                bounceIntensity(bounces[i].weapon, toSoundVelocity(bounces[i].velocity)));
        }
    }
    EXPECT_TRUE(bounceSoundEvents({}, SoundOrigin::k_local, k_now, k_epoch).empty());
}

// ---- flagCueFor -------------------------------------------------------------------------

TEST(FlagCueForTest, FlagKindsMapToTheirCues) {
    EXPECT_EQ(flagCueFor({.kind = MatchEventKind::k_flag_taken}), SoundKind::k_flag_grab);
    EXPECT_EQ(flagCueFor({.kind = MatchEventKind::k_flag_dropped, .detail = 0}),
              SoundKind::k_flag_drop);
    EXPECT_EQ(flagCueFor({.kind = MatchEventKind::k_flag_dropped, .detail = 1}),
              SoundKind::k_flag_drop);
    EXPECT_EQ(flagCueFor({.kind = MatchEventKind::k_flag_captured}), SoundKind::k_flag_capture);
    for (MatchEventKind const other :
         {MatchEventKind::k_round_start, MatchEventKind::k_flag_returned, MatchEventKind::k_kill,
          MatchEventKind::k_overtime}) {
        EXPECT_EQ(flagCueFor({.kind = other}), std::nullopt) << static_cast<int>(other);
    }
}

// ---- playbackSoundEvents ----------------------------------------------------------------

constexpr std::int64_t k_s = 1'000'000'000;

replay::TimedMessage gameEventsAt(std::int64_t t_ns, std::vector<NetGameEvent> const& events) {
    return replay::TimedMessage{.time = t_ns * ns, .datagram = encodeGameEvents(events)};
}

replay::TimedMessage matchEventAt(std::int64_t t_ns, MatchEventKind kind) {
    return replay::TimedMessage{.time = t_ns * ns,
                                .datagram = encodeMatchEvent(MatchEventData{.kind = kind})};
}

TEST(PlaybackSoundEventsTest, ForwardPlaysEventsInTheHalfOpenWindowAtTheirTapeTime) {
    std::vector<PlayerState> const agents{agentWith(7, WeaponType::k_none)};
    std::vector<replay::TimedMessage> const messages{
        gameEventsAt(1 * k_s, {netEvent(NetEventKind::k_fire, 1, 7)}),
        gameEventsAt(
            1'500 * k_ms_ns,
            {netEvent(NetEventKind::k_fire, 2, 7), netEvent(NetEventKind::k_explosion, 3, 8),
             netEvent(NetEventKind::k_despawn, 4, 8),
             netEvent(NetEventKind::k_bounce, 5, 8, WeaponType::k_grenade_bouncy_shock)}),
        replay::TimedMessage{.time = 1'600 * k_ms_ns * ns,
                             .datagram = encodeHitConfirm(HitConfirmData{3, false})},
        matchEventAt(1'700 * k_ms_ns, MatchEventKind::k_flag_captured),
        matchEventAt(1'750 * k_ms_ns, MatchEventKind::k_kill),
        gameEventsAt(2 * k_s, {netEvent(NetEventKind::k_fire, 6, 8)}),
        gameEventsAt(2'500 * k_ms_ns, {netEvent(NetEventKind::k_fire, 7, 8)}),
    };
    TapeState const tape{.rate = 0.5, .epoch_ns = 31};
    std::vector<SoundEvent> const out =
        playbackSoundEvents(messages, 1 * k_s * ns, 2 * k_s * ns, 7, agents, tape, k_now);
    ASSERT_EQ(out.size(), 5U);
    for (SoundEvent const& e : out) EXPECT_EQ(e.tape_epoch_ns, 31);

    EXPECT_EQ(out[0].kind, SoundKind::k_fire);
    EXPECT_EQ(out[0].origin, SoundOrigin::k_local);
    EXPECT_EQ(out[0].play_at_ns, k_now + 1 * k_s);
    expectVecEq(out[0].source_velocity, ownerVelocity(agents, 7));

    EXPECT_EQ(out[1].kind, SoundKind::k_explosion);
    EXPECT_EQ(out[1].origin, SoundOrigin::k_remote);
    EXPECT_EQ(out[1].source_id, std::optional<std::uint64_t>{8});
    EXPECT_EQ(out[1].play_at_ns, k_now + 1 * k_s);

    EXPECT_EQ(out[2].kind, SoundKind::k_bounce);
    EXPECT_EQ(out[2].origin, SoundOrigin::k_remote);
    EXPECT_EQ(out[2].weapon, WeaponType::k_grenade_bouncy_shock);
    EXPECT_DOUBLE_EQ(out[2].intensity, bounceIntensity(WeaponType::k_grenade_bouncy_shock,
                                                       toSoundVelocity(speedMm(50'000, 0, 0))));

    EXPECT_EQ(out[3].kind, SoundKind::k_flag_capture);
    EXPECT_EQ(out[3].origin, SoundOrigin::k_local);
    EXPECT_EQ(out[3].source_id, std::nullopt);
    EXPECT_EQ(out[3].play_at_ns, k_now + 1'400 * k_ms_ns);

    EXPECT_EQ(out[4].kind, SoundKind::k_fire);
    EXPECT_EQ(out[4].play_at_ns, k_now + 2 * k_s);
}

TEST(PlaybackSoundEventsTest, AnUndecodableDatagramIsSkipped) {
    std::vector<std::byte> broken = encodeGameEvents({netEvent(NetEventKind::k_fire, 1, 8)});
    broken.resize(broken.size() - 3);
    std::vector<replay::TimedMessage> const messages{
        replay::TimedMessage{.time = 1'200 * k_ms_ns * ns, .datagram = broken},
        gameEventsAt(1'300 * k_ms_ns, {netEvent(NetEventKind::k_fire, 2, 8)}),
    };
    std::vector<SoundEvent> const out =
        playbackSoundEvents(messages, 1 * k_s * ns, 2 * k_s * ns, std::nullopt, {}, {}, k_now);
    ASSERT_EQ(out.size(), 1U);
    EXPECT_EQ(out[0].origin, SoundOrigin::k_remote);
}

TEST(PlaybackSoundEventsTest, PausedOrStillTapeIsEmpty) {
    std::vector<replay::TimedMessage> const messages{
        gameEventsAt(1'500 * k_ms_ns, {netEvent(NetEventKind::k_fire, 2, 8)})};
    EXPECT_TRUE(playbackSoundEvents(messages, 1 * k_s * ns, 2 * k_s * ns, std::nullopt, {},
                                    TapeState{.rate = 0.0}, k_now)
                    .empty());
    EXPECT_TRUE(playbackSoundEvents(messages, 1 * k_s * ns, 1 * k_s * ns, std::nullopt, {},
                                    TapeState{.rate = 1.0}, k_now)
                    .empty());
}

TEST(PlaybackSoundEventsTest, ReverseLeadsEachCueByItsReversedLength) {
    NetGameEvent const blast =
        netEvent(NetEventKind::k_explosion, 1, 8, WeaponType::k_grenade_impact_explosive);
    std::vector<SoundEvent> const probe =
        playbackSoundEvents({gameEventsAt(1 * k_s, {blast})}, 0 * ns, 1 * k_s * ns, std::nullopt,
                            {}, TapeState{.rate = 1.0}, k_now);
    ASSERT_EQ(probe.size(), 1U);
    double const rate = -1.0;
    std::int64_t const lead = reverseLeadNs(cueDurationNs(probe[0]), rate);
    ASSERT_GT(lead, 0);

    std::int64_t const from = 10 * k_s;
    std::int64_t const to = from - k_s;
    TapeState const tape{.rate = rate, .epoch_ns = 9};
    auto at = [&](std::int64_t t_ns) {
        return playbackSoundEvents({gameEventsAt(t_ns, {blast})}, from * ns, to * ns, std::nullopt,
                                   {}, tape, k_now);
    };
    std::vector<SoundEvent> const at_to = at(to - lead);
    ASSERT_EQ(at_to.size(), 1U);
    EXPECT_EQ(at_to[0].play_at_ns, k_now + (from - to));
    EXPECT_EQ(at_to[0].tape_epoch_ns, 9);
    std::vector<SoundEvent> const inside = at(to - lead + 300 * k_ms_ns);
    ASSERT_EQ(inside.size(), 1U);
    EXPECT_EQ(inside[0].play_at_ns, k_now + (from - (to + 300 * k_ms_ns)));
    EXPECT_TRUE(at(from - lead).empty());
    EXPECT_TRUE(at(to - lead - 1).empty());
}

// ---- hurt and hit -------------------------------------------------------------------------

TEST(HurtSeverityTest, Classes) {
    EXPECT_DOUBLE_EQ(hurtSeverity(0, 50), 0.0);
    EXPECT_DOUBLE_EQ(hurtSeverity(-5, 50), 0.0);
    EXPECT_DOUBLE_EQ(hurtSeverity(10, 0), 1.0);
    EXPECT_DOUBLE_EQ(hurtSeverity(10, -3), 1.0);
    EXPECT_DOUBLE_EQ(hurtSeverity(25, 75), 0.25);
}

TEST(HurtSeverityTest, GrowsWithTheAmountForAFixedPool) {
    double previous = 0.0;
    for (std::int32_t amount = 1; amount < 1000; amount += 7) {
        double const s = hurtSeverity(amount, 200);
        EXPECT_GE(s, previous) << amount;
        EXPECT_GE(s, 0.0);
        EXPECT_LE(s, 1.0);
        previous = s;
    }
}

TEST(HurtSoundEventTest, KindBySourceAndSeverityIntensity) {
    for (DamageSource const source :
         {DamageSource::k_projectile, DamageSource::k_explosion, DamageSource::k_melee,
          DamageSource::k_environment, DamageSource::k_collision}) {
        DamageTakenData const taken{.amount = 30, .pool_after = 90, .source = source};
        SoundEvent const e = hurtSoundEvent(taken, k_now, k_epoch);
        bool const crash =
            source == DamageSource::k_environment || source == DamageSource::k_collision;
        EXPECT_EQ(e.kind, crash ? SoundKind::k_crash : SoundKind::k_hurt);
        EXPECT_DOUBLE_EQ(e.intensity, hurtSeverity(30, 90));
        expectCommon(e, SoundOrigin::k_local, k_now);
        EXPECT_EQ(e.source_id, std::nullopt);
        expectVecEq(e.source_position, k_zero);
        expectVecEq(e.source_velocity, k_zero);
    }
}

TEST(HitSoundEventTest, CarriesItsFields) {
    for (SoundKind const kind :
         {SoundKind::k_hit_local, SoundKind::k_hit_confirmed, SoundKind::k_hit_midair}) {
        SoundEvent const e = hitSoundEvent(kind, k_now + 5, k_epoch);
        EXPECT_EQ(e.kind, kind);
        expectCommon(e, SoundOrigin::k_local, k_now + 5);
        EXPECT_EQ(e.source_id, std::nullopt);
        expectVecEq(e.source_position, k_zero);
        expectVecEq(e.source_velocity, k_zero);
    }
}

DamageEvent damage(std::uint64_t from, std::uint64_t to, std::int32_t amount) {
    return DamageEvent{.source_owner = from, .target_agent = to, .amount = amount};
}

TEST(AuthoritativeHitSoundsTest, OneDuoAtNowForAnyNumberOfHits) {
    WorldStepEvents events;
    events.damage.push_back(damage(1, 2, 10));
    events.damage.push_back(damage(1, 3, 15));
    std::vector<SoundEvent> const out = authoritativeHitSounds(events, 1, k_now, k_epoch);
    ASSERT_EQ(out.size(), 2U);
    EXPECT_EQ(out[0].kind, SoundKind::k_hit_local);
    EXPECT_EQ(out[1].kind, SoundKind::k_hit_confirmed);
    for (SoundEvent const& e : out) expectCommon(e, SoundOrigin::k_local, k_now);
}

TEST(AuthoritativeHitSoundsTest, SelfZeroAndOthersHitsAreIgnored) {
    WorldStepEvents events;
    events.damage.push_back(damage(1, 1, 50));
    events.damage.push_back(damage(1, 2, 0));
    events.damage.push_back(damage(2, 1, 40));
    EXPECT_TRUE(authoritativeHitSounds(events, 1, k_now, k_epoch).empty());
}

// The confirmation cue follows HitConfirmData::midair.
TEST(HitConfirmSoundEventTest, MidairPlaysTheKaTchingElseTheConfirmation) {
    SoundEvent const plain = hitConfirmSoundEvent(HitConfirmData{2, false}, k_now + 7, k_epoch);
    SoundEvent const midair = hitConfirmSoundEvent(HitConfirmData{2, true}, k_now + 7, k_epoch);
    EXPECT_EQ(plain.kind, SoundKind::k_hit_confirmed);
    EXPECT_EQ(midair.kind, SoundKind::k_hit_midair);
    for (SoundEvent const& e : {plain, midair}) {
        expectCommon(e, SoundOrigin::k_local, k_now + 7);
        EXPECT_EQ(e.source_id, std::nullopt);
    }
}

TEST(AuthoritativeHitSoundsTest, AMidairHitAmongPlainOnesPlaysTheKaTching) {
    WorldStepEvents events;
    events.damage.push_back(damage(1, 2, 10));
    DamageEvent mid = damage(1, 3, 15);
    mid.midair = true;
    events.damage.push_back(mid);
    std::vector<SoundEvent> const out = authoritativeHitSounds(events, 1, k_now, k_epoch);
    ASSERT_EQ(out.size(), 2U);
    EXPECT_EQ(out[0].kind, SoundKind::k_hit_local);
    EXPECT_EQ(out[1].kind, SoundKind::k_hit_midair);
    for (SoundEvent const& e : out) expectCommon(e, SoundOrigin::k_local, k_now);
}

// ---- chaingunSpinLevels ------------------------------------------------------------------

AgentInput holdFire() {
    AgentInput in;
    in.controls.fire_held = true;
    in.controls.aim_target = pointMm(50'000, 0, 2000);
    return in;
}

// Steps a world of `agent` alone with fire held for `ticks` ticks, recording every tick's levels.
std::vector<std::array<double, 2>> spinUp(PlayerState agent, int ticks) {
    WorldState world;
    world.agents.push_back(agent);
    GameMap const map = makeFlatMap();
    std::vector<std::array<double, 2>> out;
    for (int i = 0; i < ticks; ++i) {
        WorldInput input;
        input.agent_inputs.push_back(holdFire());
        world = stepWorld(world, input, map);
        out.push_back(chaingunSpinLevels(world.agents.at(0), InventorySlot::k_weapon_2));
    }
    return out;
}

int ticksOf(WeaponType w) {
    return static_cast<int>(weaponSpinup(w).numerical_value_in(ns) / k_test_tick_ns);
}

TEST(ChaingunSpinLevelsTest, NotAChaingunOrNotTheCurrentSlotIsZero) {
    PlayerState disc = agentWith(1, WeaponType::k_disc_launcher_m);
    EXPECT_EQ(chaingunSpinLevels(disc, InventorySlot::k_weapon_2), (std::array<double, 2>{0, 0}));

    PlayerState spun = agentWith(1, WeaponType::k_chaingun_l, suit::SuitType::k_heavy);
    std::vector<std::array<double, 2>> const levels =
        spinUp(spun, ticksOf(WeaponType::k_chaingun_l) + 5);
    ASSERT_EQ(levels.back(), (std::array<double, 2>{1.0, 1.0}));
    PlayerState other = spun;
    other.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        WeaponType::k_chaingun_l;
    EXPECT_EQ(chaingunSpinLevels(other, InventorySlot::k_weapon_1), (std::array<double, 2>{0, 0}));
}

TEST(ChaingunSpinLevelsTest, AFreshChaingunIsStill) {
    for (WeaponType const w :
         {WeaponType::k_chaingun_s, WeaponType::k_chaingun_m, WeaponType::k_chaingun_l}) {
        EXPECT_EQ(
            chaingunSpinLevels(agentWith(1, w, suit::SuitType::k_heavy), InventorySlot::k_weapon_2),
            (std::array<double, 2>{0, 0}));
    }
}

TEST(ChaingunSpinLevelsTest, ContinuousFireSpinsUpEveryClusterTheSizeHas) {
    for (WeaponType const w :
         {WeaponType::k_chaingun_s, WeaponType::k_chaingun_m, WeaponType::k_chaingun_l}) {
        std::vector<std::array<double, 2>> const levels =
            spinUp(agentWith(1, w, suit::SuitType::k_heavy), ticksOf(w) + 5);
        double previous = 0.0;
        for (std::array<double, 2> const& l : levels) {
            EXPECT_GE(l[0], 0.0);
            EXPECT_LE(l[0], 1.0);
            EXPECT_GE(l[1], 0.0);
            EXPECT_LE(l[1], 1.0);
            EXPECT_GE(l[0], previous);
            previous = l[0];
        }
        EXPECT_DOUBLE_EQ(levels.back()[0], 1.0) << static_cast<int>(w);
        EXPECT_DOUBLE_EQ(levels.back()[1], w == WeaponType::k_chaingun_l ? 1.0 : 0.0)
            << static_cast<int>(w);
        EXPECT_LT(levels.at(static_cast<std::size_t>(ticksOf(w) / 2))[0], 1.0);
    }
}

// ---- smoke: a busy world through the mixer ------------------------------------------------

TEST(SoundFeedSmokeTest, ABusyWorldRendersBoundedAudioWithinEveryCap) {
    GameMap const map = makeFlatMap();
    WorldState world;
    world.agents.push_back(agentWith(1, WeaponType::k_chaingun_l, suit::SuitType::k_heavy));
    for (std::uint64_t i = 0; i < 10; ++i) {
        ProjectileState p = round(100 + i, 9, WeaponType::k_disc_launcher_m);
        p.live.position = pointMm(static_cast<std::int64_t>(i) * 2000 - 10'000, 3000, 20'000);
        p.live.prev_position = p.live.position;
        p.live.velocity = speedMm(20'000, 0, 0);
        world.projectiles.push_back(p);
    }
    ProjectileState grenade = round(200, 9, WeaponType::k_grenade_bouncy_explosive);
    grenade.live.position = pointMm(3000, 1000, 1500);
    grenade.live.prev_position = grenade.live.position;
    grenade.live.velocity = speedMm(1000, 0, -6000);
    world.projectiles.push_back(grenade);

    constexpr int k_rate = 48'000;
    constexpr int k_chunk = k_rate / 100;
    SoundMixer mixer(k_rate);
    std::map<std::uint64_t, Vec3d> prev;
    std::unordered_set<std::uint64_t> scheduled;
    std::vector<float> audio;
    std::size_t max_one_shots = 0;
    int bounces = 0;
    int fires = 0;
    bool saw_spin = false;
    bool saw_flyby = false;
    for (int t = 0; t < 100; ++t) {
        std::int64_t const now = k_now + t * k_test_tick_ns;
        WorldInput input;
        input.agent_inputs.push_back(holdFire());
        WorldStepEvents events;
        world = stepWorld(world, input, map, nullptr, &events);
        mixer.setListener(ListenerPose{
            .position = toSoundVec3(world.agents.at(0).live.body.position), .agent_id = 1});
        mixer.setScene(collectSoundScene(world, TapeState{}, now, &prev));
        for (SoundEvent const& e :
             authoritativeEventSounds(events, world.agents, now, 0, &scheduled)) {
            bounces += e.kind == SoundKind::k_bounce ? 1 : 0;
            fires += e.kind == SoundKind::k_fire ? 1 : 0;
            mixer.push(e);
        }
        std::vector<float> const chunk = mixer.renderChunk(now, k_chunk);
        audio.insert(audio.end(), chunk.begin(), chunk.end());
        max_one_shots = std::max(max_one_shots, mixer.oneShotVoices().size());
        for (LoopVoiceInfo const& v : mixer.loopVoices()) {
            saw_spin = saw_spin || v.kind == LoopKind::k_spin;
            saw_flyby = saw_flyby || v.kind == LoopKind::k_flyby;
        }
    }
    EXPECT_GT(fires, 0) << "the large chaingun never fired";
    EXPECT_GT(bounces, 0) << "the grenade never bounced";
    EXPECT_TRUE(saw_spin);
    EXPECT_TRUE(saw_flyby);
    EXPECT_LE(max_one_shots, k_max_one_shot_voices);
    ASSERT_EQ(audio.size(), 2U * 100U * static_cast<std::size_t>(k_chunk));
    bool any = false;
    for (float const sample : audio) {
        ASSERT_TRUE(std::isfinite(sample));
        ASSERT_GE(sample, -1.0F);
        ASSERT_LE(sample, 1.0F);
        any = any || sample != 0.0F;
    }
    EXPECT_TRUE(any);
}

}  // namespace
}  // namespace unbound
