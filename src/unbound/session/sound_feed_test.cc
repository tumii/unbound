/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/sound_feed.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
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
#include "src/unbound/render/beam_timing.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/state/ended_round.hpp"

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
    SoundScene const scene =
        collectSoundScene(WorldState{}, TapeState{.rate = -0.5, .epoch_ns = 77}, 1234);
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
    SoundScene const scene = collectSoundScene(world, TapeState{}, 0);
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
    EXPECT_TRUE(collectSoundScene(world, TapeState{}, 0).loops.empty());
}

TEST(CollectSoundSceneTest, AgentsHoldEveryBodyPoseInWorldOrder) {
    WorldState world;
    world.agents.push_back(agentWith(7, WeaponType::k_disc_launcher_m));
    world.agents.push_back(agentWith(3, WeaponType::k_chaingun_m));
    world.agents.push_back(agentWith(5, WeaponType::k_disc_launcher_m));
    SoundScene const scene = collectSoundScene(world, TapeState{}, 0);
    ASSERT_EQ(scene.agents.size(), world.agents.size());
    for (std::size_t i = 0; i < world.agents.size(); ++i) {
        PlayerState const& agent = world.agents[i];
        EXPECT_EQ(scene.agents[i].source_id, agent.spawn.agent_id) << i;
        expectVecEq(scene.agents[i].position, toSoundVec3(agent.live.body.position));
        expectVecEq(scene.agents[i].velocity, toSoundVelocity(agent.live.body.velocity));
    }
    // The loops are those of the agents alone (the chaingun holder's spin), unchanged by poses.
    WorldState only_gunner;
    only_gunner.agents.push_back(world.agents[1]);
    EXPECT_EQ(scene.loops.size(), collectSoundScene(only_gunner, TapeState{}, 0).loops.size());
}

TEST(CollectSoundSceneTest, AnIdleChaingunStillHasASpinSource) {
    WorldState world;
    world.agents.push_back(agentWith(1, WeaponType::k_chaingun_s));
    SoundScene const scene = collectSoundScene(world, TapeState{}, 0);
    ASSERT_EQ(scene.loops.size(), 1U);
    EXPECT_EQ(scene.loops[0].kind, LoopKind::k_spin);
    EXPECT_EQ(scene.loops[0].spin_levels, (std::array<double, 2>{0.0, 0.0}));
}

TEST(CollectSoundSceneTest, AttachCarveWorkIsTheAttachCarveLevelOfTheBodysWork) {
    WorldState world;
    PlayerState a = agentWith(2, WeaponType::k_disc_launcher_m);
    a.live.body.ski_locked = true;
    a.live.body.attach_work_mm_s = 700;
    world.agents.push_back(a);
    SoundScene const scene = collectSoundScene(world, TapeState{}, 0);
    ASSERT_EQ(scene.loops.size(), 1U);
    EXPECT_DOUBLE_EQ(scene.loops[0].carve_work, attachCarveLevel(700));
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
    SoundScene const scene = collectSoundScene(world, TapeState{}, 0);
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

TEST(AuthoritativeEventSoundsTest, ABlockComesAfterTheFire) {
    std::vector<PlayerState> const agents{agentWith(1, WeaponType::k_none),
                                          agentWith(2, WeaponType::k_none)};
    WorldStepEvents events;
    events.buckler_blocks.push_back(BucklerBlockEvent{
        .source_owner = 2, .target_agent = 1, .absorbed = 10, .position = pointMm(3, 2, 1)});
    events.fires.push_back(
        FireEvent{.owner = 2, .projectile_id = 50, .weapon = WeaponType::k_pistol});
    std::unordered_set<std::uint64_t> scheduled;
    std::vector<SoundEvent> const out =
        authoritativeEventSounds(events, agents, k_now, k_epoch, &scheduled);
    ASSERT_EQ(out.size(), 2U);
    EXPECT_EQ(out[0].kind, SoundKind::k_fire);
    EXPECT_EQ(out[1].kind, SoundKind::k_buckler_block);
    expectCommon(out[1], SoundOrigin::k_local, k_now);
    EXPECT_EQ(out[1].source_id, std::optional<std::uint64_t>{1});
}

// ---- bucklerBlockSounds ------------------------------------------------------------

BucklerBlockEvent blockOn(std::uint64_t wielder, std::uint64_t shooter, Vec3Point<ExactLength> at) {
    return BucklerBlockEvent{.source_owner = shooter,
                             .target_agent = wielder,
                             .absorbed = 12,
                             .position = at,
                             .weapon = WeaponType::k_pistol};
}

TEST(BucklerBlockSoundsTest, EmptyInEmptyOut) {
    EXPECT_TRUE(bucklerBlockSounds({}, {agentWith(1, WeaponType::k_none)}, SoundOrigin::k_local,
                                   k_now, k_epoch)
                    .empty());
}

TEST(BucklerBlockSoundsTest, OneEventIsOneSoundAtTheBucklerOfItsWielder) {
    std::vector<PlayerState> const agents{agentWith(1, WeaponType::k_none),
                                          agentWith(2, WeaponType::k_none)};
    for (SoundOrigin const origin : {SoundOrigin::k_local, SoundOrigin::k_remote}) {
        std::vector<SoundEvent> const out = bucklerBlockSounds({blockOn(1, 2, pointMm(11, 22, 33))},
                                                               agents, origin, k_now, k_epoch);
        ASSERT_EQ(out.size(), 1U);
        SoundEvent const& e = out[0];
        EXPECT_EQ(e.kind, SoundKind::k_buckler_block);
        expectCommon(e, origin, k_now);
        EXPECT_EQ(e.weapon, WeaponType::k_none);
        EXPECT_EQ(e.source_id, std::optional<std::uint64_t>{1});
        expectVecEq(e.source_position, toSoundVec3(pointMm(11, 22, 33)));
        expectVecEq(e.source_velocity, ownerVelocity(agents, 1));
    }
}

TEST(BucklerBlockSoundsTest, TwoBlocksOnOneWielderAreOneSoundAtTheFirst) {
    std::vector<PlayerState> const agents{agentWith(1, WeaponType::k_none)};
    std::vector<SoundEvent> const out =
        bucklerBlockSounds({blockOn(1, 2, pointMm(1, 1, 1)), blockOn(1, 3, pointMm(9, 9, 9))},
                           agents, SoundOrigin::k_local, k_now, k_epoch);
    ASSERT_EQ(out.size(), 1U);
    EXPECT_EQ(out[0].source_id, std::optional<std::uint64_t>{1});
    expectVecEq(out[0].source_position, toSoundVec3(pointMm(1, 1, 1)));
}

TEST(BucklerBlockSoundsTest, TwoWieldersAreTwoSoundsInFirstAppearanceOrder) {
    std::vector<PlayerState> const agents{agentWith(1, WeaponType::k_none),
                                          agentWith(2, WeaponType::k_none)};
    std::vector<SoundEvent> const out =
        bucklerBlockSounds({blockOn(2, 3, pointMm(2, 0, 0)), blockOn(1, 3, pointMm(1, 0, 0)),
                            blockOn(2, 3, pointMm(5, 0, 0))},
                           agents, SoundOrigin::k_local, k_now, k_epoch);
    ASSERT_EQ(out.size(), 2U);
    EXPECT_EQ(out[0].source_id, std::optional<std::uint64_t>{2});
    expectVecEq(out[0].source_position, toSoundVec3(pointMm(2, 0, 0)));
    expectVecEq(out[0].source_velocity, ownerVelocity(agents, 2));
    EXPECT_EQ(out[1].source_id, std::optional<std::uint64_t>{1});
    expectVecEq(out[1].source_position, toSoundVec3(pointMm(1, 0, 0)));
    expectVecEq(out[1].source_velocity, ownerVelocity(agents, 1));
}

TEST(BucklerBlockSoundsTest, AWielderMissingFromTheAgentsHasZeroVelocity) {
    std::vector<SoundEvent> const out =
        bucklerBlockSounds({blockOn(4, 2, pointMm(1, 2, 3))}, {agentWith(1, WeaponType::k_none)},
                           SoundOrigin::k_local, k_now, k_epoch);
    ASSERT_EQ(out.size(), 1U);
    EXPECT_EQ(out[0].source_id, std::optional<std::uint64_t>{4});
    expectVecEq(out[0].source_velocity, k_zero);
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
    LedExplosions led;
    std::vector<SoundEvent> const out =
        liveNetEventSounds(events, k_local, agents, k_now, k_epoch, &led);
    ASSERT_EQ(out.size(), 4U);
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

    EXPECT_EQ(out[2].kind, SoundKind::k_explosion);
    EXPECT_EQ(out[2].play_at_ns, k_now + 5 * k_test_tick_ns);
    EXPECT_EQ(out[2].source_id, std::optional<std::uint64_t>{k_local});

    EXPECT_EQ(out[3].kind, SoundKind::k_fire);
    EXPECT_EQ(out[3].weapon, WeaponType::k_chaingun_l);
    EXPECT_EQ(out[3].play_at_ns, k_now + k_max_remote_spread_ns);
}

TEST(LiveNetEventSoundsTest, EmptyInEmptyOut) {
    LedExplosions led;
    EXPECT_TRUE(liveNetEventSounds({}, 1, {}, k_now, k_epoch, &led).empty());
}

// ---- bounceSoundEvents -----------------------------------------------------------------

// ---- own blasts: liveNetEventSounds' owner rule, OwnBlastLeads, ownStepCues ------------

NetGameEvent ownExplosionAt(std::uint64_t owner, std::uint64_t id, Vec3Point<ExactLength> at) {
    NetGameEvent e;
    e.kind = NetEventKind::k_explosion;
    e.tick = tickFromNanos(100 * k_test_tick_ns);
    e.owner = owner;
    e.projectile_id = id;
    e.weapon = WeaponType::k_disc_launcher_m;
    e.position = at;
    return e;
}

TEST(LiveNetEventSoundsTest, AnUnledOwnExplosionPlaysAsRemote) {
    constexpr std::uint64_t k_local = 1;
    LedExplosions led;
    std::vector<SoundEvent> const out = liveNetEventSounds(
        {ownExplosionAt(k_local, 70, pointMm(1000, 0, 0))}, k_local, {}, k_now, k_epoch, &led);
    ASSERT_EQ(out.size(), 1U);
    EXPECT_EQ(out[0].kind, SoundKind::k_explosion);
    EXPECT_EQ(out[0].origin, SoundOrigin::k_remote);
}

TEST(LiveNetEventSoundsTest, AnOwnExplosionLedAtItsPositionIsSilent) {
    constexpr std::uint64_t k_local = 1;
    LedExplosions led;
    led.lead(70, toSoundVec3(pointMm(1000, 0, 0)), k_now);
    std::vector<SoundEvent> const out = liveNetEventSounds(
        {ownExplosionAt(k_local, 70, pointMm(1000, 0, 0))}, k_local, {}, k_now, k_epoch, &led);
    EXPECT_TRUE(out.empty());
}

TEST(LiveNetEventSoundsTest, AnOwnExplosionLedBeyondTheMatchDistancePlays) {
    constexpr std::uint64_t k_local = 1;
    LedExplosions led;
    auto const far_mm = static_cast<std::int64_t>(3.0 * k_led_explosion_match_mm);
    led.lead(70, toSoundVec3(pointMm(1000 + far_mm, 0, 0)), k_now);
    std::vector<SoundEvent> const out = liveNetEventSounds(
        {ownExplosionAt(k_local, 70, pointMm(1000, 0, 0))}, k_local, {}, k_now, k_epoch, &led);
    ASSERT_EQ(out.size(), 1U);
    EXPECT_EQ(out[0].kind, SoundKind::k_explosion);
}

TEST(LiveNetEventSoundsTest, OwnFiresAndSwingsAreSilent) {
    constexpr std::uint64_t k_local = 1;
    LedExplosions led;
    std::vector<SoundEvent> const out =
        liveNetEventSounds({netEvent(NetEventKind::k_fire, 100, k_local),
                            netEvent(NetEventKind::k_melee_swing, 101, k_local)},
                           k_local, {}, k_now, k_epoch, &led);
    EXPECT_TRUE(out.empty());
}

TEST(OwnBlastLeadsTest, AFreshIdLeadsOnceThenIsHeld) {
    OwnBlastLeads leads;
    EXPECT_EQ(leads.size(), 0U);
    EXPECT_TRUE(leads.tryLead(5, k_now));
    EXPECT_FALSE(leads.tryLead(5, k_now));
    EXPECT_EQ(leads.size(), 1U);
}

TEST(OwnBlastLeadsTest, AHeldIdDoesNotLead) {
    OwnBlastLeads leads;
    leads.hold(5, k_now);
    EXPECT_FALSE(leads.tryLead(5, k_now));
    EXPECT_TRUE(leads.tryLead(6, k_now));
    EXPECT_EQ(leads.size(), 2U);
}

TEST(OwnBlastLeadsTest, PruneKeepsAnIdHeldExactlyTheRetentionAndForgetsItOneNsLater) {
    OwnBlastLeads leads;
    leads.hold(5, k_now);
    leads.prune(k_now + k_led_explosion_retention_ns);
    EXPECT_EQ(leads.size(), 1U);
    leads.prune(k_now + k_led_explosion_retention_ns + 1);
    EXPECT_EQ(leads.size(), 0U);
    EXPECT_TRUE(leads.tryLead(5, k_now + k_led_explosion_retention_ns + 1));
}

TEST(OwnBlastLeadsTest, AHeldIdKeepsItsFirstTimeForPruning) {
    for (bool const via_try : {false, true}) {
        OwnBlastLeads leads;
        leads.hold(5, k_now);
        if (via_try) {
            (void)leads.tryLead(5, k_now + 1'000'000);
        } else {
            leads.hold(5, k_now + 1'000'000);
        }
        leads.prune(k_now + k_led_explosion_retention_ns + 1);
        EXPECT_EQ(leads.size(), 0U) << via_try;
    }
}

TEST(OwnBlastLeadsTest, ClearForgetsEveryId) {
    OwnBlastLeads leads;
    leads.hold(5, k_now);
    (void)leads.tryLead(6, k_now);
    leads.clear();
    EXPECT_EQ(leads.size(), 0U);
    EXPECT_TRUE(leads.tryLead(5, k_now));
}

constexpr std::int64_t k_play_at = k_now + 7 * k_ms_ns;

FireEvent ownFire(std::uint64_t id, WeaponType w, std::int64_t tick, std::int64_t x = 9) {
    return FireEvent{.tick = tickFromNanos(tick * k_test_tick_ns),
                     .owner = 1,
                     .projectile_id = id,
                     .weapon = w,
                     .position = pointMm(x, 8, 7)};
}

ExplosionEvent ownBlast(std::uint64_t id, std::int64_t x) {
    return ExplosionEvent{.owner = 1,
                          .projectile_id = id,
                          .weapon = WeaponType::k_disc_launcher_m,
                          .position = pointMm(x, 2, 3)};
}

TEST(OwnStepCuesTest, FiresThenExplosionsThenBlockedAllLocalAtPlayAt) {
    std::vector<PlayerState> const agents{agentWith(1, WeaponType::k_none)};
    OwnBlastLeads leads;
    OwnStepCues const out =
        ownStepCues({ownFire(50, WeaponType::k_pistol, 10)}, {ownBlast(60, 1), ownBlast(61, 4)},
                    true, agents, k_play_at, k_epoch, &leads);
    ASSERT_EQ(out.sounds.size(), 4U);
    for (SoundEvent const& e : out.sounds) expectCommon(e, SoundOrigin::k_local, k_play_at);

    EXPECT_EQ(out.sounds[0].kind, SoundKind::k_fire);
    EXPECT_EQ(out.sounds[0].weapon, WeaponType::k_pistol);
    EXPECT_EQ(out.sounds[0].source_id, std::optional<std::uint64_t>{1});
    expectVecEq(out.sounds[0].source_position, toSoundVec3(pointMm(9, 8, 7)));
    expectVecEq(out.sounds[0].source_velocity, ownerVelocity(agents, 1));

    for (std::size_t i : {1U, 2U}) {
        EXPECT_EQ(out.sounds[i].kind, SoundKind::k_explosion);
        EXPECT_EQ(out.sounds[i].weapon, WeaponType::k_disc_launcher_m);
        EXPECT_EQ(out.sounds[i].source_id, std::optional<std::uint64_t>{1});
        expectVecEq(out.sounds[i].source_velocity, k_zero);
    }
    expectVecEq(out.sounds[1].source_position, toSoundVec3(pointMm(1, 2, 3)));
    expectVecEq(out.sounds[2].source_position, toSoundVec3(pointMm(4, 2, 3)));

    SoundEvent const blocked = hitSoundEvent(SoundKind::k_hit_blocked, k_play_at, k_epoch);
    EXPECT_EQ(out.sounds[3].kind, blocked.kind);

    ASSERT_EQ(out.led.size(), 2U);
    EXPECT_EQ(out.led[0].projectile_id, 60U);
    EXPECT_EQ(out.led[1].projectile_id, 61U);
    EXPECT_EQ(leads.size(), 2U);
}

TEST(OwnStepCuesTest, AShockwaveShotsPartsAtOneTickAreOneFire) {
    std::vector<FireEvent> fires;
    for (std::uint64_t k = 0; k < 7; ++k) {
        fires.push_back(ownFire(100 + k, WeaponType::k_boom_blaster, 10));
    }
    OwnBlastLeads leads;
    OwnStepCues const out = ownStepCues(fires, {}, false, {}, k_play_at, k_epoch, &leads);
    ASSERT_EQ(out.sounds.size(), 1U);
    EXPECT_EQ(out.sounds[0].kind, SoundKind::k_fire);
    EXPECT_EQ(out.sounds[0].weapon, WeaponType::k_boom_blaster);
}

TEST(OwnStepCuesTest, TwoShotsAtDifferentTicksAreTwoFires) {
    OwnBlastLeads leads;
    OwnStepCues const out = ownStepCues({ownFire(100, WeaponType::k_boom_blaster, 10),
                                         ownFire(101, WeaponType::k_boom_blaster, 11)},
                                        {}, false, {}, k_play_at, k_epoch, &leads);
    ASSERT_EQ(out.sounds.size(), 2U);
    EXPECT_EQ(out.sounds[0].kind, SoundKind::k_fire);
    EXPECT_EQ(out.sounds[1].kind, SoundKind::k_fire);
}

TEST(OwnStepCuesTest, AnExplosionWithAHeldIdIsSilentAndNotLed) {
    OwnBlastLeads leads;
    leads.hold(60, k_now);
    OwnStepCues const out =
        ownStepCues({}, {ownBlast(60, 1), ownBlast(61, 4)}, false, {}, k_play_at, k_epoch, &leads);
    ASSERT_EQ(out.sounds.size(), 1U);
    expectVecEq(out.sounds[0].source_position, toSoundVec3(pointMm(4, 2, 3)));
    ASSERT_EQ(out.led.size(), 1U);
    EXPECT_EQ(out.led[0].projectile_id, 61U);

    OwnStepCues const again =
        ownStepCues({}, {ownBlast(61, 4)}, false, {}, k_play_at, k_epoch, &leads);
    EXPECT_TRUE(again.sounds.empty());
    EXPECT_TRUE(again.led.empty());
}

TEST(OwnStepCuesTest, EmptyInEmptyOutAndLeadsUnchanged) {
    OwnBlastLeads leads;
    leads.hold(60, k_now);
    OwnStepCues const out = ownStepCues({}, {}, false, {}, k_play_at, k_epoch, &leads);
    EXPECT_TRUE(out.sounds.empty());
    EXPECT_TRUE(out.led.empty());
    EXPECT_EQ(leads.size(), 1U);
    EXPECT_TRUE(leads.tryLead(61, k_now));
}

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

// ---- agentTeam ---------------------------------------------------------------------------

PlayerScore scoreRow(std::uint64_t id, std::uint8_t team) {
    PlayerScore score;
    score.agent_id = id;
    score.team_id = team;
    return score;
}

PlayerState bodyOnTeam(std::uint64_t id, std::uint8_t team) {
    PlayerState p = agentWith(id, WeaponType::k_none);
    p.spawn.team_id = team;
    return p;
}

TEST(AgentTeamTest, TheScoreRowsTeamWins) {
    EXPECT_EQ(agentTeam(5, {scoreRow(2, 1), scoreRow(5, 2)}, {}), 2);
    EXPECT_EQ(agentTeam(5, {scoreRow(5, 1)}, {bodyOnTeam(5, 2)}), 1);
}

TEST(AgentTeamTest, WithoutARowTheBodysTeam) {
    EXPECT_EQ(agentTeam(5, {scoreRow(2, 1)}, {bodyOnTeam(3, 1), bodyOnTeam(5, 2)}), 2);
}

TEST(AgentTeamTest, NeitherRowNorBodyIsZero) {
    EXPECT_EQ(agentTeam(5, {scoreRow(2, 1)}, {bodyOnTeam(3, 2)}), 0);
    EXPECT_EQ(agentTeam(5, {}, {}), 0);
}

TEST(AgentTeamTest, TheFirstMatchingRowOrBodyCounts) {
    EXPECT_EQ(agentTeam(5, {scoreRow(5, 1), scoreRow(5, 2)}, {}), 1);
    EXPECT_EQ(agentTeam(5, {}, {bodyOnTeam(5, 2), bodyOnTeam(5, 1)}), 2);
}

// ---- flagCueFor -------------------------------------------------------------------------

TEST(FlagCueForTest, FlagKindsMapToTheirCues) {
    EXPECT_EQ(flagCueFor({.kind = MatchEventKind::k_flag_taken}, 0), SoundKind::k_flag_grab);
    EXPECT_EQ(flagCueFor({.kind = MatchEventKind::k_flag_dropped, .detail = 0}, 0),
              SoundKind::k_flag_drop);
    EXPECT_EQ(flagCueFor({.kind = MatchEventKind::k_flag_dropped, .detail = 1}, 0),
              SoundKind::k_flag_drop);
    EXPECT_EQ(flagCueFor({.kind = MatchEventKind::k_flag_captured}, 0), SoundKind::k_flag_capture);
    for (MatchEventKind const other :
         {MatchEventKind::k_round_start, MatchEventKind::k_flag_returned, MatchEventKind::k_kill,
          MatchEventKind::k_overtime}) {
        EXPECT_EQ(flagCueFor({.kind = other}, 0), std::nullopt) << static_cast<int>(other);
    }
}

MatchEventData takenFromStand(std::uint8_t flag_team, std::uint8_t detail = 0) {
    return MatchEventData{
        .kind = MatchEventKind::k_flag_taken, .winner_team = flag_team, .detail = detail};
}

TEST(FlagCueForTest, OwnFlagTakenFromItsStandIsTheAlarmForEveryNumberedTeam) {
    for (std::uint8_t team = 1; team <= k_max_teams; ++team) {
        EXPECT_EQ(flagCueFor(takenFromStand(team), team), SoundKind::k_flag_alarm)
            << static_cast<int>(team);
    }
}

TEST(FlagCueForTest, AnotherTeamsFlagTakenIsTheGrab) {
    for (std::uint8_t team = 1; team <= k_max_teams; ++team) {
        std::uint8_t const other = team == k_max_teams ? 1 : static_cast<std::uint8_t>(team + 1);
        EXPECT_EQ(flagCueFor(takenFromStand(team), other), SoundKind::k_flag_grab)
            << static_cast<int>(team);
    }
}

TEST(FlagCueForTest, MercSpectatorAndOutOfRangeTeamsNeverHearTheAlarm) {
    EXPECT_EQ(flagCueFor(takenFromStand(0), 0), SoundKind::k_flag_grab);
    EXPECT_EQ(flagCueFor(takenFromStand(k_spectator_team), k_spectator_team),
              SoundKind::k_flag_grab);
    auto const above = static_cast<std::uint8_t>(k_max_teams + 1);
    EXPECT_EQ(flagCueFor(takenFromStand(above), above), SoundKind::k_flag_grab);
}

TEST(FlagCueForTest, OwnFlagTakenOffTheStandIsTheGrab) {
    for (std::uint8_t const detail : {1, 2}) {
        EXPECT_EQ(flagCueFor(takenFromStand(1, detail), 1), SoundKind::k_flag_grab)
            << static_cast<int>(detail);
    }
}

TEST(FlagCueForTest, DropAndCaptureIgnoreTheListenersTeam) {
    for (std::uint8_t const listener : {1, 2}) {
        EXPECT_EQ(flagCueFor({.kind = MatchEventKind::k_flag_dropped, .winner_team = 1}, listener),
                  SoundKind::k_flag_drop);
        EXPECT_EQ(flagCueFor({.kind = MatchEventKind::k_flag_captured, .winner_team = 1}, listener),
                  SoundKind::k_flag_capture);
    }
}

TEST(FlagCueForTest, NonFlagCueKindsAreSilentForTheFlagsTeam) {
    for (MatchEventKind const other :
         {MatchEventKind::k_flag_returned, MatchEventKind::k_kill, MatchEventKind::k_round_start}) {
        EXPECT_EQ(flagCueFor({.kind = other, .winner_team = 1}, 1), std::nullopt)
            << static_cast<int>(other);
    }
}

TEST(FlagCueForTest, AnOwnedZonesFlagTakenFromItsStandIsTheAlarmForItsOwnerOnly) {
    for (std::uint8_t const owner : {1, 2}) {
        SCOPED_TRACE(static_cast<int>(owner));
        MatchEventData event = takenFromStand(owner);
        event.zone_index = 0;
        auto const enemy = static_cast<std::uint8_t>(3 - owner);
        EXPECT_EQ(flagCueFor(event, owner), SoundKind::k_flag_alarm);
        EXPECT_EQ(flagCueFor(event, enemy), SoundKind::k_flag_grab);
        EXPECT_EQ(flagCueFor(event, k_spectator_team), SoundKind::k_flag_grab);
        EXPECT_EQ(flagCueFor(event, 0), SoundKind::k_flag_grab) << "a MERC listener";
    }
}

TEST(FlagCueForTest, ANeutralZonesFlagTakenFromItsStandIsTheGrabForEveryone) {
    MatchEventData event = takenFromStand(0);
    event.zone_index = 0;
    for (std::uint8_t const listener :
         {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}, k_spectator_team}) {
        EXPECT_EQ(flagCueFor(event, listener), SoundKind::k_flag_grab)
            << static_cast<int>(listener);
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
        matchEventAt(1'750 * k_ms_ns, MatchEventKind::k_round_start),
        gameEventsAt(2 * k_s, {netEvent(NetEventKind::k_fire, 6, 8)}),
        gameEventsAt(2'500 * k_ms_ns, {netEvent(NetEventKind::k_fire, 7, 8)}),
    };
    TapeState const tape{.rate = 0.5, .epoch_ns = 31};
    std::vector<SoundEvent> const out =
        playbackSoundEvents(messages, 1 * k_s * ns, 2 * k_s * ns, 7, agents, {}, {}, tape, k_now);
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

TEST(PlaybackSoundEventsTest, TheViewersOwnFlagTakenFromItsStandIsTheAlarm) {
    std::vector<replay::TimedMessage> const messages{replay::TimedMessage{
        .time = 1'500 * k_ms_ns * ns, .datagram = encodeMatchEvent(takenFromStand(2))}};
    auto cues = [&](std::optional<std::uint64_t> viewer, std::vector<PlayerScore> const& scores) {
        std::vector<SoundKind> kinds;
        for (SoundEvent const& e :
             playbackSoundEvents(messages, 1 * k_s * ns, 2 * k_s * ns, viewer, {}, scores, {},
                                 TapeState{.rate = 1.0}, k_now)) {
            kinds.push_back(e.kind);
        }
        return kinds;
    };
    EXPECT_EQ(cues(7, {scoreRow(7, 2)}), std::vector<SoundKind>{SoundKind::k_flag_alarm});
    EXPECT_EQ(cues(7, {scoreRow(7, 1)}), std::vector<SoundKind>{SoundKind::k_flag_grab});
    EXPECT_EQ(cues(std::nullopt, {scoreRow(7, 2)}), std::vector<SoundKind>{SoundKind::k_flag_grab});
}

TEST(PlaybackSoundEventsTest, AnUndecodableDatagramIsSkipped) {
    std::vector<std::byte> broken = encodeGameEvents({netEvent(NetEventKind::k_fire, 1, 8)});
    broken.resize(broken.size() - 3);
    std::vector<replay::TimedMessage> const messages{
        replay::TimedMessage{.time = 1'200 * k_ms_ns * ns, .datagram = broken},
        gameEventsAt(1'300 * k_ms_ns, {netEvent(NetEventKind::k_fire, 2, 8)}),
    };
    std::vector<SoundEvent> const out = playbackSoundEvents(messages, 1 * k_s * ns, 2 * k_s * ns,
                                                            std::nullopt, {}, {}, {}, {}, k_now);
    ASSERT_EQ(out.size(), 1U);
    EXPECT_EQ(out[0].origin, SoundOrigin::k_remote);
}

TEST(PlaybackSoundEventsTest, PausedOrStillTapeIsEmpty) {
    std::vector<replay::TimedMessage> const messages{
        gameEventsAt(1'500 * k_ms_ns, {netEvent(NetEventKind::k_fire, 2, 8)})};
    EXPECT_TRUE(playbackSoundEvents(messages, 1 * k_s * ns, 2 * k_s * ns, std::nullopt, {}, {}, {},
                                    TapeState{.rate = 0.0}, k_now)
                    .empty());
    EXPECT_TRUE(playbackSoundEvents(messages, 1 * k_s * ns, 1 * k_s * ns, std::nullopt, {}, {}, {},
                                    TapeState{.rate = 1.0}, k_now)
                    .empty());
}

TEST(PlaybackSoundEventsTest, ReverseLeadsEachCueByItsReversedLength) {
    NetGameEvent const blast =
        netEvent(NetEventKind::k_explosion, 1, 8, WeaponType::k_grenade_impact_explosive);
    std::vector<SoundEvent> const probe =
        playbackSoundEvents({gameEventsAt(1 * k_s, {blast})}, 0 * ns, 1 * k_s * ns, std::nullopt,
                            {}, {}, {}, TapeState{.rate = 1.0}, k_now);
    ASSERT_EQ(probe.size(), 1U);
    double const rate = -1.0;
    std::int64_t const lead = reverseLeadNs(cueDurationNs(probe[0]), rate);
    ASSERT_GT(lead, 0);

    std::int64_t const from = 10 * k_s;
    std::int64_t const to = from - k_s;
    TapeState const tape{.rate = rate, .epoch_ns = 9};
    auto at = [&](std::int64_t t_ns) {
        return playbackSoundEvents({gameEventsAt(t_ns, {blast})}, from * ns, to * ns, std::nullopt,
                                   {}, {}, {}, tape, k_now);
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
    for (SoundKind const kind : {SoundKind::k_hit_local, SoundKind::k_hit_confirmed,
                                 SoundKind::k_hit_midair, SoundKind::k_hit_blocked}) {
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

BucklerBlockEvent blocked(std::uint64_t from, std::uint64_t wielder) {
    return BucklerBlockEvent{.source_owner = from, .target_agent = wielder, .absorbed = 10};
}

TEST(AuthoritativeHitSoundsTest, ABlockedOnlyShotIsOneBlockedCue) {
    WorldStepEvents events;
    events.buckler_blocks.push_back(blocked(1, 2));
    events.buckler_blocks.push_back(blocked(1, 3));
    std::vector<SoundEvent> const out = authoritativeHitSounds(events, 1, k_now, k_epoch);
    ASSERT_EQ(out.size(), 1U);
    EXPECT_EQ(out[0].kind, SoundKind::k_hit_blocked);
    expectCommon(out[0], SoundOrigin::k_local, k_now);
    EXPECT_EQ(out[0].source_id, std::nullopt);
}

TEST(AuthoritativeHitSoundsTest, AConfirmedHitOutranksABlockInTheSameTick) {
    WorldStepEvents events;
    events.buckler_blocks.push_back(blocked(1, 2));
    events.damage.push_back(damage(1, 3, 10));
    std::vector<SoundEvent> const out = authoritativeHitSounds(events, 1, k_now, k_epoch);
    ASSERT_EQ(out.size(), 2U);
    EXPECT_EQ(out[0].kind, SoundKind::k_hit_local);
    EXPECT_EQ(out[1].kind, SoundKind::k_hit_confirmed);
}

TEST(AuthoritativeHitSoundsTest, OwnSplashOnOwnBucklerAndOthersBlocksAreSilent) {
    WorldStepEvents own;
    own.buckler_blocks.push_back(blocked(1, 1));
    EXPECT_TRUE(authoritativeHitSounds(own, 1, k_now, k_epoch).empty());
    WorldStepEvents others;
    others.buckler_blocks.push_back(blocked(2, 3));
    EXPECT_TRUE(authoritativeHitSounds(others, 1, k_now, k_epoch).empty());
    EXPECT_TRUE(authoritativeHitSounds(WorldStepEvents{}, 1, k_now, k_epoch).empty());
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
        std::int64_t const spinup_ns = weaponSpinup(w).numerical_value_in(ns);
        for (std::size_t i = 0; i < levels.size(); ++i) {
            std::int64_t const elapsed_ns = static_cast<std::int64_t>(i + 1) * k_test_tick_ns;
            if (elapsed_ns >= spinup_ns) break;
            EXPECT_LT(levels[i][0], 1.0) << static_cast<int>(w) << " tick " << i;
        }
    }
}

// ---- attachCarveLevel --------------------------------------------------------------------

TEST(AttachCarveLevelTest, ZeroAtRestOneAtAndAboveTheReference) {
    EXPECT_DOUBLE_EQ(attachCarveLevel(0), 0.0);
    auto const reference = static_cast<std::uint16_t>(k_attach_work_reference_mm_s);
    ASSERT_DOUBLE_EQ(static_cast<double>(reference), k_attach_work_reference_mm_s);
    EXPECT_DOUBLE_EQ(attachCarveLevel(reference), 1.0);
    EXPECT_DOUBLE_EQ(attachCarveLevel(static_cast<std::uint16_t>(reference + 1)), 1.0);
    EXPECT_DOUBLE_EQ(attachCarveLevel(65'535), 1.0);
}

TEST(AttachCarveLevelTest, NonDecreasingAcrossTheWholeRange) {
    double previous = attachCarveLevel(0);
    for (int w = 1; w <= 65'535; w += 13) {
        double const level = attachCarveLevel(static_cast<std::uint16_t>(w));
        EXPECT_GE(level, previous) << w;
        EXPECT_GE(level, 0.0) << w;
        EXPECT_LE(level, 1.0) << w;
        previous = level;
    }
}

// ---- collectSoundScene carries no state ---------------------------------------------------

// ---- withSnapshotLoopFields -------------------------------------------------------------

PlayerState withLoopFields(PlayerState p) {
    p.live.body.jetting = true;
    p.live.body.skiing = true;
    p.live.body.ski_locked = true;
    p.live.body.attach_work_mm_s = 1234;
    p.live.vitals.overcharge_remaining_ns = 5'000'000 * ns;
    p.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    p.live.slots.spin_ns = 7'000'000 * ns;
    p.live.body.position = pointMm(-9'000, -9'000, 9'000);
    p.live.body.velocity = speedMm(-1, -2, -3);
    return p;
}

void expectLoopFieldsOf(PlayerState const& got, PlayerState const& from) {
    EXPECT_EQ(got.live.body.skiing, from.live.body.skiing);
    EXPECT_EQ(got.live.body.ski_locked, from.live.body.ski_locked);
    EXPECT_EQ(got.live.body.attach_work_mm_s, from.live.body.attach_work_mm_s);
    EXPECT_EQ(got.live.vitals.overcharge_remaining_ns, from.live.vitals.overcharge_remaining_ns);
    EXPECT_EQ(got.live.slots.current, from.live.slots.current);
    EXPECT_EQ(got.live.slots.spin_ns, from.live.slots.spin_ns);
}

void expectSameKinematics(PlayerState const& got, PlayerState const& want) {
    expectVecEq(toSoundVec3(got.live.body.position), toSoundVec3(want.live.body.position));
    expectVecEq(toSoundVelocity(got.live.body.velocity), toSoundVelocity(want.live.body.velocity));
}

TEST(WithSnapshotLoopFieldsTest, ARemoteAgentTakesTheSnapshotsLoopFieldsAndKeepsItsMotion) {
    constexpr std::uint64_t k_local = 1;
    WorldState world;
    world.agents.push_back(agentWith(k_local, WeaponType::k_chaingun_m));
    world.agents.push_back(agentWith(2, WeaponType::k_chaingun_m));
    world.agents.push_back(agentWith(3, WeaponType::k_chaingun_m));
    WorldState snapshot;
    snapshot.agents.push_back(withLoopFields(world.agents[0]));
    snapshot.agents.push_back(withLoopFields(world.agents[1]));

    WorldState const out = withSnapshotLoopFields(world, &snapshot, k_local);
    ASSERT_EQ(out.agents.size(), 3U);
    expectLoopFieldsOf(out.agents[1], snapshot.agents[1]);
    expectSameKinematics(out.agents[1], world.agents[1]);
    EXPECT_EQ(out.agents[1].live.body.jetting, world.agents[1].live.body.jetting)
        << "the jet bit stays the world's";
    for (std::size_t i : {std::size_t{0}, std::size_t{2}}) {
        expectLoopFieldsOf(out.agents[i], world.agents[i]);
        expectSameKinematics(out.agents[i], world.agents[i]);
    }
}

TEST(WithSnapshotLoopFieldsTest, ANullSnapshotIsTheIdentity) {
    WorldState world;
    world.agents.push_back(withLoopFields(agentWith(2, WeaponType::k_chaingun_m)));
    world.agents.push_back(agentWith(3, WeaponType::k_none));
    WorldState const out = withSnapshotLoopFields(world, nullptr, 1);
    ASSERT_EQ(out.agents.size(), world.agents.size());
    for (std::size_t i = 0; i < out.agents.size(); ++i) {
        expectLoopFieldsOf(out.agents[i], world.agents[i]);
        expectSameKinematics(out.agents[i], world.agents[i]);
    }
}

// ---- observeAgentPositions --------------------------------------------------------------

TEST(ObserveAgentPositionsTest, InsertsOverwritesAndKeepsAbsentIds) {
    std::map<std::uint64_t, SoundVec3> positions{{1, SoundVec3{9.0, 9.0, 9.0}},
                                                 {5, SoundVec3{5.0, 5.0, 5.0}}};
    std::vector<PlayerState> const agents{agentWith(1, WeaponType::k_none),
                                          agentWith(2, WeaponType::k_none)};
    observeAgentPositions(agents, &positions);
    ASSERT_EQ(positions.size(), 3U);
    expectVecEq(positions.at(1), toSoundVec3(agents[0].live.body.position));
    expectVecEq(positions.at(2), toSoundVec3(agents[1].live.body.position));
    expectVecEq(positions.at(5), SoundVec3{5.0, 5.0, 5.0});
}

// ---- killSoundEvents --------------------------------------------------------------------

MatchEventData killOf(std::uint64_t victim, std::uint64_t killer) {
    return MatchEventData{
        .kind = MatchEventKind::k_kill, .subject_agent = victim, .other_agent = killer};
}

void expectKillCommon(SoundEvent const& e) {
    EXPECT_EQ(e.origin, SoundOrigin::k_local);
    EXPECT_EQ(e.weapon, WeaponType::k_none);
    EXPECT_EQ(e.play_at_ns, k_now);
    EXPECT_EQ(e.tape_epoch_ns, k_epoch);
    EXPECT_FALSE(e.reversed);
}

TEST(KillSoundEventsTest, ANonKillEventHasNoCues) {
    std::map<std::uint64_t, SoundVec3> const positions{{2, SoundVec3{1.0, 2.0, 3.0}}};
    for (MatchEventKind const kind :
         {MatchEventKind::k_round_start, MatchEventKind::k_elimination,
          MatchEventKind::k_flag_captured, MatchEventKind::k_player_left}) {
        MatchEventData e = killOf(2, 1);
        e.kind = kind;
        EXPECT_TRUE(killSoundEvents(e, 1, positions, k_now, k_epoch).empty())
            << static_cast<int>(kind);
    }
}

TEST(KillSoundEventsTest, TheLocalAgentsKillIsTheVictimsDeathThenTheKillNote) {
    SoundVec3 const at{100.0, 200.0, 300.0};
    std::map<std::uint64_t, SoundVec3> const positions{{2, at}};
    std::vector<SoundEvent> const out = killSoundEvents(killOf(2, 1), 1, positions, k_now, k_epoch);
    ASSERT_EQ(out.size(), 2U);
    for (SoundEvent const& e : out) expectKillCommon(e);
    EXPECT_EQ(out[0].kind, SoundKind::k_death);
    EXPECT_EQ(out[0].source_id, std::optional<std::uint64_t>{2});
    expectVecEq(out[0].source_position, at);
    EXPECT_EQ(out[1].kind, SoundKind::k_kill);
    EXPECT_EQ(out[1].source_id, std::nullopt);
    expectVecEq(out[1].source_position, k_zero);
}

TEST(KillSoundEventsTest, TheLocalAgentsDeathIsCentred) {
    std::map<std::uint64_t, SoundVec3> const positions{{1, SoundVec3{100.0, 0.0, 0.0}}};
    std::vector<SoundEvent> const out = killSoundEvents(killOf(1, 2), 1, positions, k_now, k_epoch);
    ASSERT_EQ(out.size(), 1U);
    expectKillCommon(out[0]);
    EXPECT_EQ(out[0].kind, SoundKind::k_death);
    EXPECT_EQ(out[0].source_id, std::optional<std::uint64_t>{1});
    EXPECT_FALSE(isPositional(out[0], 1));
}

TEST(KillSoundEventsTest, ASuicideIsADeathWithoutTheKillNote) {
    std::map<std::uint64_t, SoundVec3> const positions{{1, SoundVec3{100.0, 0.0, 0.0}}};
    std::vector<SoundEvent> const out = killSoundEvents(killOf(1, 1), 1, positions, k_now, k_epoch);
    ASSERT_EQ(out.size(), 1U);
    EXPECT_EQ(out[0].kind, SoundKind::k_death);
}

TEST(KillSoundEventsTest, AKillBetweenTwoOthersIsTheirDeathOnly) {
    SoundVec3 const at{100.0, 0.0, 0.0};
    std::map<std::uint64_t, SoundVec3> const positions{{3, at}};
    std::vector<SoundEvent> const out = killSoundEvents(killOf(3, 2), 1, positions, k_now, k_epoch);
    ASSERT_EQ(out.size(), 1U);
    EXPECT_EQ(out[0].kind, SoundKind::k_death);
    EXPECT_EQ(out[0].source_id, std::optional<std::uint64_t>{3});
    expectVecEq(out[0].source_position, at);
    EXPECT_TRUE(isPositional(out[0], 1));
}

TEST(KillSoundEventsTest, AnUnknownVictimPositionIsADeathWithoutSource) {
    std::vector<SoundEvent> const out = killSoundEvents(killOf(3, 1), 1, {}, k_now, k_epoch);
    ASSERT_EQ(out.size(), 2U);
    EXPECT_EQ(out[0].kind, SoundKind::k_death);
    EXPECT_EQ(out[0].source_id, std::nullopt);
    expectVecEq(out[0].source_position, k_zero);
    EXPECT_FALSE(isPositional(out[0], 1));
    EXPECT_EQ(out[1].kind, SoundKind::k_kill);
}

TEST(KillSoundEventsTest, WithoutALocalAgentThereIsNeverAKillNote) {
    std::map<std::uint64_t, SoundVec3> const positions{{2, SoundVec3{1.0, 0.0, 0.0}}};
    for (std::uint64_t const killer : {std::uint64_t{0}, std::uint64_t{1}, std::uint64_t{2}}) {
        std::vector<SoundEvent> const out =
            killSoundEvents(killOf(2, killer), std::nullopt, positions, k_now, k_epoch);
        ASSERT_EQ(out.size(), 1U) << killer;
        EXPECT_EQ(out[0].kind, SoundKind::k_death);
    }
}

// ---- meleeSwingSounds -------------------------------------------------------------------

TEST(MeleeSwingSoundsTest, OneSwingCuePerEventWithItsSourceRules) {
    std::vector<PlayerState> const agents{agentWith(1, WeaponType::k_none),
                                          agentWith(2, WeaponType::k_none)};
    std::vector<MeleeSwingEvent> const swings{
        MeleeSwingEvent{.owner = 2, .position = pointMm(1, 2, 3), .yaw = 100, .pitch = -50},
        MeleeSwingEvent{.owner = 9, .position = pointMm(4, 5, 6)},
    };
    for (SoundOrigin const origin : {SoundOrigin::k_local, SoundOrigin::k_remote}) {
        std::vector<SoundEvent> const out =
            meleeSwingSounds(swings, agents, origin, k_now, k_epoch);
        ASSERT_EQ(out.size(), 2U);
        for (std::size_t i = 0; i < 2; ++i) {
            expectCommon(out[i], origin, k_now);
            EXPECT_EQ(out[i].kind, SoundKind::k_melee_swing);
            EXPECT_EQ(out[i].weapon, WeaponType::k_none);
            EXPECT_EQ(out[i].source_id, std::optional<std::uint64_t>{swings[i].owner});
            expectVecEq(out[i].source_position, toSoundVec3(swings[i].position));
            expectVecEq(out[i].source_velocity, ownerVelocity(agents, swings[i].owner));
        }
    }
    EXPECT_TRUE(meleeSwingSounds({}, agents, SoundOrigin::k_local, k_now, k_epoch).empty());
}

// ---- LedExplosions ----------------------------------------------------------------------

TEST(LedExplosionsTest, AMatchingConsumeIsTrueOnceThenForgotten) {
    LedExplosions led;
    SoundVec3 const at{1'000.0, 2'000.0, 3'000.0};
    led.lead(7, at, k_now);
    EXPECT_EQ(led.size(), 1U);
    EXPECT_TRUE(led.consume(7, at));
    EXPECT_EQ(led.size(), 0U);
    EXPECT_FALSE(led.consume(7, at));
}

TEST(LedExplosionsTest, AMatchAtTheDistanceBoundIsTrueBeyondItFalseAndForgotten) {
    LedExplosions led;
    SoundVec3 const at{1'000.0, 0.0, 0.0};
    led.lead(7, at, k_now);
    EXPECT_TRUE(led.consume(7, SoundVec3{at.x + k_led_explosion_match_mm, 0.0, 0.0}));
    led.lead(8, at, k_now);
    EXPECT_FALSE(led.consume(8, SoundVec3{at.x, at.y + k_led_explosion_match_mm + 1.0, 0.0}));
    EXPECT_EQ(led.size(), 0U);
    EXPECT_FALSE(led.consume(8, at));
}

TEST(LedExplosionsTest, AnUnheldIdIsFalse) {
    LedExplosions led;
    led.lead(7, k_zero, k_now);
    EXPECT_FALSE(led.consume(8, k_zero));
    EXPECT_EQ(led.size(), 1U);
}

TEST(LedExplosionsTest, PruneForgetsStrictlyPastTheRetention) {
    LedExplosions led;
    led.lead(7, k_zero, k_now);
    led.lead(8, k_zero, k_now + 1);
    led.prune(k_now + k_led_explosion_retention_ns);
    EXPECT_EQ(led.size(), 2U);
    led.prune(k_now + k_led_explosion_retention_ns + 1);
    EXPECT_EQ(led.size(), 1U);
    EXPECT_FALSE(led.consume(7, k_zero));
    EXPECT_TRUE(led.consume(8, k_zero));
}

TEST(LedExplosionsTest, ASecondLeadReplacesTheFirst) {
    LedExplosions led;
    SoundVec3 const first{0.0, 0.0, 0.0};
    SoundVec3 const second{10.0 * k_led_explosion_match_mm, 0.0, 0.0};
    led.lead(7, first, k_now);
    led.lead(7, second, k_now + k_led_explosion_retention_ns);
    EXPECT_EQ(led.size(), 1U);
    led.prune(k_now + k_led_explosion_retention_ns + 1);
    EXPECT_EQ(led.size(), 1U);
    EXPECT_TRUE(led.consume(7, second));
}

TEST(LedExplosionsTest, ClearForgetsEveryLead) {
    LedExplosions led;
    EXPECT_EQ(led.size(), 0U);
    led.lead(7, k_zero, k_now);
    led.lead(8, k_zero, k_now);
    EXPECT_EQ(led.size(), 2U);
    led.clear();
    EXPECT_EQ(led.size(), 0U);
    EXPECT_FALSE(led.consume(7, k_zero));
}

// ---- liveNetEventSounds: swings and led explosions --------------------------------------

TEST(LiveNetEventSoundsTest, SwingsOfRemoteOwnersOnly) {
    constexpr std::uint64_t k_local = 1;
    std::vector<PlayerState> const agents{agentWith(1, WeaponType::k_none),
                                          agentWith(2, WeaponType::k_none)};
    std::vector<NetGameEvent> const events{
        netEvent(NetEventKind::k_melee_swing, 10, k_local, WeaponType::k_none),
        netEvent(NetEventKind::k_melee_swing, 10, 2, WeaponType::k_none),
    };
    LedExplosions led;
    std::vector<SoundEvent> const out =
        liveNetEventSounds(events, k_local, agents, k_now, k_epoch, &led);
    ASSERT_EQ(out.size(), 1U);
    expectCommon(out[0], SoundOrigin::k_remote, k_now);
    EXPECT_EQ(out[0].kind, SoundKind::k_melee_swing);
    EXPECT_EQ(out[0].weapon, WeaponType::k_none);
    EXPECT_EQ(out[0].source_id, std::optional<std::uint64_t>{2});
    expectVecEq(out[0].source_position, toSoundVec3(events[1].position));
    expectVecEq(out[0].source_velocity, ownerVelocity(agents, 2));
}

TEST(LiveNetEventSoundsTest, ALedExplosionIsSilentAnUnledOnePlays) {
    NetGameEvent const led_blast = netEvent(NetEventKind::k_explosion, 10, 2);
    NetGameEvent const unled_blast = netEvent(NetEventKind::k_explosion, 11, 2);
    LedExplosions led;
    led.lead(led_blast.projectile_id, toSoundVec3(led_blast.position), k_now);
    std::vector<SoundEvent> const out =
        liveNetEventSounds({led_blast, unled_blast}, 1, {}, k_now, k_epoch, &led);
    ASSERT_EQ(out.size(), 1U);
    EXPECT_EQ(out[0].kind, SoundKind::k_explosion);
    EXPECT_EQ(out[0].source_id, std::optional<std::uint64_t>{2});
    EXPECT_EQ(led.size(), 0U);
}

// ---- playbackSoundEvents: swings, kills, direction -------------------------------------

replay::TimedMessage killAt(std::int64_t t_ns, std::uint64_t victim, std::uint64_t killer) {
    return replay::TimedMessage{.time = t_ns * ns,
                                .datagram = encodeMatchEvent(killOf(victim, killer))};
}

TEST(PlaybackSoundEventsTest, SwingsTakeTheirOriginFromTheViewer) {
    std::vector<PlayerState> const agents{agentWith(7, WeaponType::k_none),
                                          agentWith(8, WeaponType::k_none)};
    std::vector<NetGameEvent> const swings{
        netEvent(NetEventKind::k_melee_swing, 1, 7, WeaponType::k_none),
        netEvent(NetEventKind::k_melee_swing, 2, 8, WeaponType::k_none)};
    std::vector<replay::TimedMessage> const messages{gameEventsAt(1'500 * k_ms_ns, swings)};
    std::vector<SoundEvent> const out = playbackSoundEvents(
        messages, 1 * k_s * ns, 2 * k_s * ns, 7, agents, {}, {}, TapeState{.rate = 1.0}, k_now);
    ASSERT_EQ(out.size(), 2U);
    SoundOrigin const origins[] = {SoundOrigin::k_local, SoundOrigin::k_remote};
    for (std::size_t i = 0; i < 2; ++i) {
        EXPECT_EQ(out[i].kind, SoundKind::k_melee_swing);
        EXPECT_EQ(out[i].origin, origins[i]);
        EXPECT_EQ(out[i].weapon, WeaponType::k_none);
        EXPECT_EQ(out[i].source_id, std::optional<std::uint64_t>{swings[i].owner});
        expectVecEq(out[i].source_position, toSoundVec3(swings[i].position));
        expectVecEq(out[i].source_velocity, ownerVelocity(agents, swings[i].owner));
        EXPECT_EQ(out[i].play_at_ns, k_now + 500 * k_ms_ns);
    }
}

TEST(PlaybackSoundEventsTest, AKillMatchEventPlaysItsKillCuesForTheViewer) {
    SoundVec3 const at{3'000.0, 0.0, 0.0};
    std::map<std::uint64_t, SoundVec3> const positions{{8, at}};
    std::vector<replay::TimedMessage> const messages{killAt(1'500 * k_ms_ns, 8, 7)};
    std::vector<SoundEvent> const out = playbackSoundEvents(
        messages, 1 * k_s * ns, 2 * k_s * ns, 7, {}, {}, positions, TapeState{.rate = 1.0}, k_now);
    std::vector<SoundEvent> const expected =
        killSoundEvents(killOf(8, 7), 7, positions, k_now + 500 * k_ms_ns, 0);
    ASSERT_EQ(out.size(), expected.size());
    ASSERT_EQ(out.size(), 2U);
    for (std::size_t i = 0; i < out.size(); ++i) {
        EXPECT_EQ(out[i].kind, expected[i].kind);
        EXPECT_EQ(out[i].source_id, expected[i].source_id);
        expectVecEq(out[i].source_position, expected[i].source_position);
        EXPECT_EQ(out[i].play_at_ns, expected[i].play_at_ns);
    }
}

TEST(PlaybackSoundEventsTest, EveryEventIsReversedAtANegativeRateOnly) {
    std::vector<PlayerState> const agents{agentWith(7, WeaponType::k_none)};
    std::map<std::uint64_t, SoundVec3> const positions{{8, SoundVec3{1.0, 0.0, 0.0}}};
    std::vector<replay::TimedMessage> const messages{
        gameEventsAt(
            1'500 * k_ms_ns,
            {netEvent(NetEventKind::k_fire, 1, 8), netEvent(NetEventKind::k_explosion, 2, 8),
             netEvent(NetEventKind::k_melee_swing, 3, 8, WeaponType::k_none)}),
        matchEventAt(1'600 * k_ms_ns, MatchEventKind::k_flag_captured),
        killAt(1'700 * k_ms_ns, 8, 7),
    };
    std::vector<SoundEvent> const forward =
        playbackSoundEvents(messages, 1 * k_s * ns, 10 * k_s * ns, 7, agents, {}, positions,
                            TapeState{.rate = 1.0}, k_now);
    std::vector<SoundEvent> const backward =
        playbackSoundEvents(messages, 10 * k_s * ns, 1 * k_s * ns, 7, agents, {}, positions,
                            TapeState{.rate = -1.0}, k_now);
    ASSERT_EQ(forward.size(), 6U);
    ASSERT_EQ(backward.size(), 6U);
    for (SoundEvent const& e : forward) EXPECT_FALSE(e.reversed) << static_cast<int>(e.kind);
    for (SoundEvent const& e : backward) EXPECT_TRUE(e.reversed) << static_cast<int>(e.kind);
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
        mixer.setScene(collectSoundScene(world, TapeState{}, now));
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

// ---- Jet thrust direction ------------------------------------------------------------

TEST(CollectSoundSceneTest, TheJetLoopCarriesTheBodysThrustDirectionAndOtherLoopsZero) {
    WorldState world;
    PlayerState a = agentWith(4, WeaponType::k_chaingun_m);
    a.live.body.jetting = true;
    a.live.body.ski_locked = true;
    a.live.body.skiing = true;
    a.live.vitals.overcharge_remaining_ns = 1'000'000 * ns;
    a.live.body.jet_thrust_dir = Vec3<double>{0.0, 0.6, 0.8};
    world.agents.push_back(a);
    SoundScene const scene = collectSoundScene(world, TapeState{}, 0);
    ASSERT_FALSE(scene.loops.empty());
    bool saw_jet = false;
    for (LoopSource const& l : scene.loops) {
        if (l.kind == LoopKind::k_jet) {
            saw_jet = true;
            expectVecEq(l.thrust_dir, SoundVec3{0.0, 0.6, 0.8});
        } else {
            expectVecEq(l.thrust_dir, k_zero);
        }
    }
    EXPECT_TRUE(saw_jet);
}

// Smoke: the local agent jets to its left at 10 m/s, facing +x. Its scene, collected and polled
// into a mixer as the sound thread does, places the jet right of centre in every 10 ms chunk by
// exactly stereoGainFrom({1, ownJetPan}) (thrust +y at yaw 0 gives the full own-jet pan).
TEST(OwnJetPanSmokeTest, TheLocalAgentJettingLeftIsHeardRightOfCentreThroughout) {
    std::uint64_t const me = 3;
    PlayerState a = agentWith(me, WeaponType::k_disc_launcher_m);
    a.live.body.jetting = true;
    a.live.body.velocity = speedMm(0, 10'000, 0);
    a.live.body.jet_thrust_dir = Vec3<double>{0.0, 1.0, 0.0};
    WorldState world;
    world.agents.push_back(a);

    ListenerPose const listener{.position = toSoundVec3(a.live.body.position),
                                .velocity = toSoundVelocity(a.live.body.velocity),
                                .facing_yaw = 0.0,
                                .agent_id = me};
    StereoGain const expected = stereoGainFrom({1.0, ownJetPan(listener, {0.0, 1.0, 0.0})});
    ASSERT_GT(expected.right, expected.left);

    constexpr int k_rate = 48'000;
    constexpr int k_chunk = k_rate / 100;  // 10 ms
    SoundMixer mixer(k_rate);
    for (int c = 0; c < 20; ++c) {
        std::int64_t const now = k_now + c * 10 * k_ms_ns;
        SoundScene const scene = collectSoundScene(world, TapeState{}, now);
        applySoundPoll(&mixer, {}, listener, &scene, SoundKindVolumes{});
        std::vector<float> const out = mixer.renderChunk(now, k_chunk);
        double left = 0.0;
        double right = 0.0;
        for (std::size_t i = 0; 2 * i + 1 < out.size(); ++i) {
            left += static_cast<double>(out[2 * i]) * out[2 * i];
            right += static_cast<double>(out[2 * i + 1]) * out[2 * i + 1];
        }
        ASSERT_GT(right, left) << "chunk " << c;
        double const want = (static_cast<double>(expected.left) * expected.left) /
                            (static_cast<double>(expected.right) * expected.right);
        EXPECT_NEAR(left / right, want, 1e-3) << "chunk " << c;
    }
}

// ---- beamHumLoops ------------------------------------------------------------------

constexpr std::int64_t k_fired_ns = 2'000'000'000;

EndedRound endedRound(std::uint64_t id, WeaponType weapon, std::int64_t spawn_ns) {
    EndedRound r;
    r.id = id;
    r.weapon = weapon;
    r.muzzle = pointMm(1000 + static_cast<std::int64_t>(id), -2000, 3000);
    r.end_position = pointMm(-4000, 5000 + static_cast<std::int64_t>(id), 600);
    r.spawn_tick = tickFromNanos(spawn_ns);
    r.end_tick = tickFromNanos(spawn_ns + 50 * k_ms_ns);
    r.owner = 40 + id;
    r.owner_team = 2;
    return r;
}

std::vector<LoopSource> humsAtAge(EndedRound const& r, std::int64_t age_ns) {
    return beamHumLoops(std::span<EndedRound const>(&r, 1),
                        tickFromNanos(toNanos(r.spawn_tick) + age_ns));
}

TEST(BeamHumLoopsTest, NoRoundsGiveNoSources) {
    EXPECT_TRUE(beamHumLoops(std::span<EndedRound const>{}, tickFromNanos(k_now)).empty());
}

TEST(BeamHumLoopsTest, ARailRoundMapsEveryFieldOfItsHum) {
    EndedRound const r = endedRound(7, WeaponType::k_railgun, k_fired_ns);
    std::vector<LoopSource> const loops = humsAtAge(r, 0);
    ASSERT_EQ(loops.size(), 1U);
    LoopSource const& l = loops[0];
    EXPECT_EQ(l.kind, LoopKind::k_beam_hum);
    EXPECT_EQ(l.source_id, r.id);
    EXPECT_EQ(l.owner, r.owner);
    EXPECT_EQ(l.weapon, WeaponType::k_railgun);
    expectVecEq(l.position, toSoundVec3(r.muzzle));
    expectVecEq(l.position, SoundVec3{1007.0, -2000.0, 3000.0});
    expectVecEq(l.path_end, toSoundVec3(r.end_position));
    expectVecEq(l.path_end, SoundVec3{-4000.0, 5007.0, 600.0});
    expectVecEq(l.velocity, k_zero);
    expectVecEq(l.thrust_dir, k_zero);
    EXPECT_DOUBLE_EQ(l.level, 1.0);
}

TEST(BeamHumLoopsTest, TheLevelFollowsTheBeamFadeWhileItShows) {
    EndedRound const r = endedRound(7, WeaponType::k_railgun, k_fired_ns);
    for (std::int64_t const age :
         {std::int64_t{0}, k_beam_hold_ns, k_beam_hold_ns + k_beam_fade_ns / 2}) {
        std::vector<LoopSource> const loops = humsAtAge(r, age);
        ASSERT_EQ(loops.size(), 1U) << age;
        EXPECT_DOUBLE_EQ(loops[0].level, beamFadeLevel(age)) << age;
        EXPECT_EQ(loops[0].source_id, r.id) << age;
        expectVecEq(loops[0].position, toSoundVec3(r.muzzle));
        expectVecEq(loops[0].path_end, toSoundVec3(r.end_position));
    }
    EXPECT_DOUBLE_EQ(humsAtAge(r, k_beam_hold_ns)[0].level, 1.0);
    EXPECT_NEAR(humsAtAge(r, k_beam_hold_ns + k_beam_fade_ns / 2)[0].level, 0.5, 1e-9);
}

TEST(BeamHumLoopsTest, AFadedBeamHumsNoMore) {
    EndedRound const r = endedRound(7, WeaponType::k_railgun, k_fired_ns);
    EXPECT_TRUE(humsAtAge(r, k_beam_hold_ns + k_beam_fade_ns).empty());
    EXPECT_TRUE(humsAtAge(r, k_beam_hold_ns + 3 * k_beam_fade_ns).empty());
}

TEST(BeamHumLoopsTest, ARoundSpawnedAfterNowHumsAtFullLevel) {
    EndedRound const r = endedRound(7, WeaponType::k_railgun, k_fired_ns);
    std::vector<LoopSource> const loops = humsAtAge(r, -50 * k_ms_ns);
    ASSERT_EQ(loops.size(), 1U);
    EXPECT_DOUBLE_EQ(loops[0].level, 1.0);
}

TEST(BeamHumLoopsTest, ANonBeamRoundHumsNever) {
    for (WeaponType const weapon :
         {WeaponType::k_disc_launcher_m, WeaponType::k_disc_launcher_s, WeaponType::k_chaingun_m}) {
        EndedRound const r = endedRound(7, weapon, k_fired_ns);
        EXPECT_TRUE(humsAtAge(r, 0).empty()) << static_cast<int>(weapon);
    }
}

TEST(BeamHumLoopsTest, TwoRailRoundsGiveTwoSourcesInInputOrder) {
    std::vector<EndedRound> const rounds = {endedRound(9, WeaponType::k_railgun, k_fired_ns),
                                            endedRound(3, WeaponType::k_railgun, k_fired_ns)};
    std::vector<LoopSource> const loops = beamHumLoops(rounds, tickFromNanos(k_fired_ns));
    ASSERT_EQ(loops.size(), 2U);
    EXPECT_EQ(loops[0].source_id, 9U);
    EXPECT_EQ(loops[1].source_id, 3U);
    expectVecEq(loops[0].position, toSoundVec3(rounds[0].muzzle));
    expectVecEq(loops[1].position, toSoundVec3(rounds[1].muzzle));
}

TEST(BeamHumLoopsTest, OnlyTheShowingRailRoundsOfAMixedListHum) {
    std::vector<EndedRound> const rounds = {
        endedRound(1, WeaponType::k_disc_launcher_m, k_fired_ns),
        endedRound(2, WeaponType::k_railgun, k_fired_ns - k_beam_hold_ns - k_beam_fade_ns),
        endedRound(3, WeaponType::k_railgun, k_fired_ns)};
    std::vector<LoopSource> const loops = beamHumLoops(rounds, tickFromNanos(k_fired_ns));
    ASSERT_EQ(loops.size(), 1U);
    EXPECT_EQ(loops[0].source_id, 3U);
}

// ---- the round a sound names (SoundEvent::object_id) ------------------------------------------

using ObjectId = std::optional<std::uint64_t>;

TEST(SoundObjectIdTest, AnAuthoritativeFireBlastAndBounceNameTheirRoundASwingAndABlockNone) {
    WorldStepEvents events;
    events.fires.push_back(
        FireEvent{.owner = 1, .projectile_id = 50, .weapon = WeaponType::k_pistol});
    events.melee_swings.push_back(MeleeSwingEvent{.owner = 1});
    events.explosions.push_back(ExplosionEvent{.owner = 2, .projectile_id = 60});
    events.bounces.push_back(bounceEvent(2, 70));
    events.buckler_blocks.push_back(BucklerBlockEvent{.source_owner = 2, .target_agent = 1});
    std::unordered_set<std::uint64_t> scheduled;
    std::vector<ObjectId> ids;
    for (SoundEvent const& e : authoritativeEventSounds(events, {}, k_now, k_epoch, &scheduled)) {
        ids.push_back(e.object_id);
    }
    EXPECT_EQ(ids, (std::vector<ObjectId>{50, std::nullopt, 60, 70, std::nullopt}));
}

TEST(SoundObjectIdTest, AShockwaveShotsOneCueNamesItsFirstRound) {
    std::unordered_set<std::uint64_t> scheduled;
    WorldStepEvents events;
    std::vector<FireEvent> own;
    std::vector<NetGameEvent> net;
    for (std::uint64_t id = 100; id < 107; ++id) {
        own.push_back(ownFire(id, WeaponType::k_boom_blaster, 10));
        events.fires.push_back(own.back());
        net.push_back(netEvent(NetEventKind::k_fire, 10, 2, WeaponType::k_boom_blaster));
        net.back().projectile_id = id;
    }
    OwnBlastLeads leads;
    LedExplosions led;
    for (std::vector<SoundEvent> const& out :
         {authoritativeEventSounds(events, {}, k_now, k_epoch, &scheduled),
          ownStepCues(own, {}, false, {}, k_play_at, k_epoch, &leads).sounds,
          liveNetEventSounds(net, 1, {}, k_now, k_epoch, &led)}) {
        ASSERT_EQ(out.size(), 1U);
        EXPECT_EQ(out[0].object_id, ObjectId{100});
    }
}

TEST(SoundObjectIdTest, OwnStepCuesNameTheirRoundsTheBlockedHitNone) {
    OwnBlastLeads leads;
    std::vector<ObjectId> ids;
    for (SoundEvent const& e :
         ownStepCues({ownFire(50, WeaponType::k_pistol, 10)}, {ownBlast(60, 1), ownBlast(61, 4)},
                     true, {}, k_play_at, k_epoch, &leads)
             .sounds) {
        ids.push_back(e.object_id);
    }
    EXPECT_EQ(ids, (std::vector<ObjectId>{50, 60, 61, std::nullopt}));
}

TEST(SoundObjectIdTest, DeliveredFiresAndBlastsNameTheirRoundsASwingNone) {
    std::vector<NetGameEvent> const events{netEvent(NetEventKind::k_fire, 100, 2),
                                           netEvent(NetEventKind::k_explosion, 103, 3),
                                           netEvent(NetEventKind::k_melee_swing, 104, 2)};
    LedExplosions led;
    std::vector<SoundEvent> const out = liveNetEventSounds(events, 1, {}, k_now, k_epoch, &led);
    ASSERT_EQ(out.size(), 3U);
    for (SoundEvent const& e : out) {
        if (e.kind == SoundKind::k_melee_swing) {
            EXPECT_EQ(e.object_id, std::nullopt);
            continue;
        }
        EXPECT_EQ(e.object_id, ObjectId{events[e.kind == SoundKind::k_fire ? 0 : 1].projectile_id});
    }
}

TEST(SoundObjectIdTest, ABounceNamesItsRound) {
    std::vector<BounceEvent> const bounces{bounceEvent(3, 11), bounceEvent(4, 12)};
    std::vector<SoundEvent> const out =
        bounceSoundEvents(bounces, SoundOrigin::k_remote, k_now, k_epoch);
    ASSERT_EQ(out.size(), 2U);
    EXPECT_EQ(out[0].object_id, ObjectId{11});
    EXPECT_EQ(out[1].object_id, ObjectId{12});
}

TEST(SoundObjectIdTest, RecordedFiresBlastsAndBouncesNameTheirRoundsOtherCuesNone) {
    std::vector<NetGameEvent> const events{
        netEvent(NetEventKind::k_fire, 1, 7), netEvent(NetEventKind::k_explosion, 2, 8),
        netEvent(NetEventKind::k_bounce, 3, 8, WeaponType::k_grenade_bouncy_shock),
        netEvent(NetEventKind::k_melee_swing, 4, 8)};
    std::vector<replay::TimedMessage> const messages{
        gameEventsAt(1 * k_s, events), matchEventAt(1 * k_s, MatchEventKind::k_flag_captured)};
    std::vector<ObjectId> ids;
    for (SoundEvent const& e :
         playbackSoundEvents(messages, 0 * ns, 2 * k_s * ns, 7, {}, {}, {}, TapeState{}, k_now)) {
        ids.push_back(e.object_id);
    }
    EXPECT_EQ(ids, (std::vector<ObjectId>{events[0].projectile_id, events[1].projectile_id,
                                          events[2].projectile_id, std::nullopt, std::nullopt}));
}

TEST(SoundObjectIdTest, FeedbackAndKillCuesNameNoRound) {
    EXPECT_EQ(hitSoundEvent(SoundKind::k_hit_local, k_now, k_epoch).object_id, std::nullopt);
    EXPECT_EQ(hurtSoundEvent(DamageTakenData{}, k_now, k_epoch).object_id, std::nullopt);
    std::vector<SoundEvent> const kill = killSoundEvents(
        MatchEventData{.kind = MatchEventKind::k_kill, .subject_agent = 2, .other_agent = 1}, 1, {},
        k_now, k_epoch);
    ASSERT_EQ(kill.size(), 2U);
    for (SoundEvent const& e : kill) EXPECT_EQ(e.object_id, std::nullopt);
}

}  // namespace
}  // namespace unbound
