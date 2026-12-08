/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// weapon::countsMidair, isAirborne and isMidairHit (physics/midair.hpp), the
// struck_agent marking of resolveProjectileCollisions (projectile.hpp) and the DamageEvent /
// DeathEvent midair flags through stepWorld (events.hpp). Relations only: no blast radius, speed or
// hitpoint literal is pinned; geometry is chosen relative to the suit and weapon rows.
#include "src/unbound/physics/midair.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/fuse.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/rules.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::ProjectileType;
using weapon::WeaponType;

// --- weapon::countsMidair ---

TEST(CountsMidairTest, EqualsTheBodyRowForEveryWeapon) {
    for (std::uint8_t i = 0; i < static_cast<std::uint8_t>(WeaponType::k_count); ++i) {
        auto const w = static_cast<WeaponType>(i);
        EXPECT_EQ(weapon::countsMidair(w), weapon::describe(weapon::projectile(w)).midair)
            << "weapon " << int{i};
    }
}

TEST(CountsMidairTest, FollowsTheBodyClasses) {
    for (std::uint8_t i = 0; i < static_cast<std::uint8_t>(WeaponType::k_count); ++i) {
        auto const w = static_cast<WeaponType>(i);
        switch (weapon::projectile(w)) {
            case ProjectileType::k_bullet_light:
            case ProjectileType::k_bullet_heavy:
            case ProjectileType::k_rail_slug:
            case ProjectileType::k_none:
            case ProjectileType::k_grapple_hook:
            case ProjectileType::k_flag:
            case ProjectileType::k_shockwave:
                EXPECT_FALSE(weapon::countsMidair(w)) << "weapon " << int{i};
                break;
            case ProjectileType::k_ball:
            case ProjectileType::k_disc:
            case ProjectileType::k_bolt:
            case ProjectileType::k_grenade:
            case ProjectileType::k_launcher_grenade:
            case ProjectileType::k_mine:
            case ProjectileType::k_mortar_shell:
                EXPECT_TRUE(weapon::countsMidair(w)) << "weapon " << int{i};
                break;
            default:
                ADD_FAILURE() << "body not named by countsMidair's doc, weapon " << int{i};
        }
    }
}

TEST(CountsMidairTest, NamedWeaponsAndTheNoneBoundary) {
    EXPECT_FALSE(weapon::countsMidair(WeaponType::k_none));
    EXPECT_FALSE(weapon::countsMidair(WeaponType::k_chaingun_m));
    EXPECT_FALSE(weapon::countsMidair(WeaponType::k_railgun));
    EXPECT_FALSE(weapon::countsMidair(WeaponType::k_sword));
    EXPECT_FALSE(weapon::countsMidair(WeaponType::k_grapple));
    EXPECT_FALSE(weapon::countsMidair(WeaponType::k_flag_throw));
    EXPECT_TRUE(weapon::countsMidair(WeaponType::k_disc_launcher_m));
    EXPECT_TRUE(weapon::countsMidair(WeaponType::k_imploder_s));
    EXPECT_TRUE(weapon::countsMidair(WeaponType::k_mortar));
    EXPECT_TRUE(weapon::countsMidair(WeaponType::k_mine_explosive));
}

// --- isAirborne ---

TEST(IsAirborneTest, NoFlagSetIsAirborne) { EXPECT_TRUE(isAirborne(AgentBody{})); }

TEST(IsAirborneTest, EachSupportFlagAloneAndAllTogetherAreNotAirborne) {
    AgentBody grounded;
    grounded.grounded = true;
    AgentBody skiing;
    skiing.skiing = true;
    AgentBody locked;
    locked.ski_locked = true;
    AgentBody all;
    all.grounded = all.skiing = all.ski_locked = true;
    EXPECT_FALSE(isAirborne(grounded));
    EXPECT_FALSE(isAirborne(skiing));
    EXPECT_FALSE(isAirborne(locked));
    EXPECT_FALSE(isAirborne(all));
}

TEST(IsAirborneTest, JettingAndVelocityAloneDoNotMatter) {
    AgentBody jetting;
    jetting.jetting = true;
    AgentBody moving;
    moving.velocity = Vec3<ExactSpeed>{1000 * mm / s, -2000 * mm / s, 3000 * mm / s};
    EXPECT_TRUE(isAirborne(jetting));
    EXPECT_TRUE(isAirborne(moving));
}

// --- isMidairHit ---

PlayerState airborneTarget() {
    PlayerState t;
    t.spawn.agent_id = 2;
    t.spawn.team_id = 0;
    return t;
}

constexpr WeaponType k_disc = WeaponType::k_disc_launcher_m;

TEST(IsMidairHitTest, PassingCaseAndDelivery) {
    PlayerState const t = airborneTarget();
    EXPECT_TRUE(isMidairHit(HitDelivery::k_direct, k_disc, 1, 0, t));
    EXPECT_TRUE(isMidairHit(HitDelivery::k_own_contact_blast, k_disc, 1, 0, t));
    EXPECT_FALSE(isMidairHit(HitDelivery::k_other, k_disc, 1, 0, t));
}

TEST(IsMidairHitTest, BulletAndRailWeaponsNeverCount) {
    PlayerState const t = airborneTarget();
    EXPECT_FALSE(isMidairHit(HitDelivery::k_direct, WeaponType::k_chaingun_m, 1, 0, t));
    EXPECT_FALSE(isMidairHit(HitDelivery::k_direct, WeaponType::k_railgun, 1, 0, t));
}

TEST(IsMidairHitTest, SelfHitIsNotAMidair) {
    PlayerState const t = airborneTarget();
    EXPECT_FALSE(isMidairHit(HitDelivery::k_direct, k_disc, t.spawn.agent_id, 0, t));
}

TEST(IsMidairHitTest, TeamMatesNeverAndEveryOtherPairingCounts) {
    PlayerState t = airborneTarget();
    t.spawn.team_id = 1;
    EXPECT_FALSE(isMidairHit(HitDelivery::k_direct, k_disc, 1, 1, t));
    t.spawn.team_id = 2;
    EXPECT_TRUE(isMidairHit(HitDelivery::k_direct, k_disc, 1, 1, t));
    t.spawn.team_id = 1;
    EXPECT_TRUE(isMidairHit(HitDelivery::k_direct, k_disc, 1, 0, t));
    t.spawn.team_id = 0;
    EXPECT_TRUE(isMidairHit(HitDelivery::k_direct, k_disc, 1, 1, t));
}

TEST(IsMidairHitTest, GroundedTargetIsNotAMidair) {
    PlayerState t = airborneTarget();
    t.live.body.grounded = true;
    EXPECT_FALSE(isMidairHit(HitDelivery::k_direct, k_disc, 1, 0, t));
}

TEST(IsMidairHitTest, GrappleSpawnHoldAndSuitPlayNoPart) {
    PlayerState grappled = airborneTarget();
    grappled.live.grapple.phase = GrapplePhase::k_attached;
    grappled.live.grapple.target = GrappleTargetKind::k_world;
    PlayerState held = airborneTarget();
    held.live.vitals.spawn_hold_remaining_ns = 1'000'000 * ns;
    PlayerState heavy = airborneTarget();
    heavy.spawn.suit_type = suit::SuitType::k_heavy;
    EXPECT_TRUE(isMidairHit(HitDelivery::k_direct, k_disc, 1, 0, grappled));
    EXPECT_TRUE(isMidairHit(HitDelivery::k_direct, k_disc, 1, 0, held));
    EXPECT_TRUE(isMidairHit(HitDelivery::k_direct, k_disc, 1, 0, heavy));
}

// --- resolveProjectileCollisions: struck_agent and the direct event's midair ---

constexpr std::uint64_t k_shooter = 1;
constexpr std::uint64_t k_target = 2;
constexpr std::uint64_t k_bystander = 3;

Vec3Point<ExactLength> pointAt(double x_mm, double y_mm, double z_mm) {
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                  exactLengthFromMm(std::llround(y_mm)),
                                  exactLengthFromMm(std::llround(z_mm))};
}

ExactSpeed launchSpeed(WeaponType w) {
    return static_cast<std::int64_t>(
               std::llround(weapon::describe(w).launch_speed.numerical_value_in(mm / s))) *
           mm / s;
}

PlayerState agentAt(std::uint64_t id, suit::SuitType suit, double x_mm, double y_mm, double z_mm,
                    bool grounded) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = suit;
    p.live.vitals.energy = suit::describe(suit).energy;
    p.live.vitals.shield = 0;
    p.live.vitals.armor = 1'000'000;
    p.live.body.position = pointAt(x_mm, y_mm, z_mm);
    p.live.body.prev_position = p.live.body.position;
    p.live.body.grounded = grounded;
    return p;
}

double chestMm(suit::SuitType suit) { return toMillimetersF64(suit::describe(suit).height) / 2.0; }

// A round of `w` owned by the shooter, swept this tick from 3 m in front of `target`'s chest into
// it.
ProjectileState roundSweepingInto(PlayerState const& target, WeaponType w) {
    double const z =
        toMillimetersF64(target.live.body.position.z) + chestMm(target.spawn.suit_type);
    double const x = toMillimetersF64(target.live.body.position.x);
    double const y = toMillimetersF64(target.live.body.position.y);
    ProjectileState p;
    p.spawn.id = 99;
    p.spawn.owner = k_shooter;
    p.spawn.weapon = w;
    p.spawn.spawn_timestamp = tickFromNanos(0);
    p.live.prev_position = pointAt(x - 3000.0, y, z);
    p.live.position = pointAt(x, y, z);
    p.live.velocity = Vec3<ExactSpeed>{launchSpeed(w), 0 * mm / s, 0 * mm / s};
    return p;
}

struct ContactResult {
    std::vector<ProjectileState> rounds;
    std::vector<DamageEvent> damage;
};

ContactResult resolveAgainst(PlayerState const& target, ProjectileState round,
                             TickPoint now = tickFromNanos(10'000'000)) {
    std::vector<PlayerState> agents = {
        agentAt(k_shooter, suit::SuitType::k_medium, -20'000.0, 0.0, 0.0, true), target};
    ContactResult r;
    r.rounds = {round};
    resolveProjectileCollisions(&agents, now, &r.rounds, &r.damage);
    return r;
}

PlayerState flyingTarget() {
    return agentAt(k_target, suit::SuitType::k_light, 0.0, 0.0, 5000.0, false);
}

TEST(StruckAgentTest, ImpactRoundHittingAnAgentNamesIt) {
    for (WeaponType w : {WeaponType::k_disc_launcher_m, WeaponType::k_impaler_m}) {
        ContactResult const r =
            resolveAgainst(flyingTarget(), roundSweepingInto(flyingTarget(), w));
        ASSERT_EQ(r.rounds.size(), 1U);
        ASSERT_EQ(r.damage.size(), 1U) << "weapon " << int(w);
        EXPECT_EQ(r.rounds[0].scratch.struck_agent, std::optional<std::uint64_t>{k_target});
        EXPECT_TRUE(r.damage[0].midair) << "direct hit on an airborne foe";
    }
}

TEST(StruckAgentTest, DirectHitOnAGroundedAgentIsNotMidairButStillStruck) {
    PlayerState t = flyingTarget();
    t.live.body.grounded = true;
    ContactResult const r = resolveAgainst(t, roundSweepingInto(t, k_disc));
    ASSERT_EQ(r.damage.size(), 1U);
    EXPECT_FALSE(r.damage[0].midair);
    EXPECT_EQ(r.rounds[0].scratch.struck_agent, std::optional<std::uint64_t>{k_target});
}

TEST(StruckAgentTest, ChaingunDirectHitOnAnAirborneAgentIsNotMidair) {
    ContactResult const r =
        resolveAgainst(flyingTarget(), roundSweepingInto(flyingTarget(), WeaponType::k_chaingun_m));
    ASSERT_EQ(r.damage.size(), 1U);
    EXPECT_FALSE(r.damage[0].midair);
}

TEST(StruckAgentTest, TeamMateWithFriendlyFireIsNotMidair) {
    PlayerState t = flyingTarget();
    t.spawn.team_id = 1;
    std::vector<PlayerState> agents = {
        agentAt(k_shooter, suit::SuitType::k_medium, -20'000.0, 0.0, 0.0, true), t};
    agents[0].spawn.team_id = 1;
    std::vector<ProjectileState> rounds = {roundSweepingInto(t, k_disc)};
    rounds[0].spawn.owner_team = 1;
    std::vector<DamageEvent> damage;
    bool const friendly_fire = true;
    resolveProjectileCollisions(&agents, tickFromNanos(10'000'000), &rounds, &damage,
                                friendly_fire);
    ASSERT_EQ(damage.size(), 1U);
    EXPECT_GT(damage[0].amount, 0);
    EXPECT_FALSE(damage[0].midair);
}

// The midair mark reads the round's stored owner_team: an enemy hit stays a midair after the
// firer joined the target's team or left the field.
TEST(StruckAgentTest, MidairMarkKeepsTheRoundsTeamAfterTheFirerSwitchesOrLeaves) {
    PlayerState t = flyingTarget();
    t.spawn.team_id = 2;
    PlayerState switched = agentAt(k_shooter, suit::SuitType::k_medium, -20'000.0, 0.0, 0.0, true);
    switched.spawn.team_id = 2;  // fired as team 1, now the target's teammate
    for (bool const firer_present : {true, false}) {
        std::vector<PlayerState> agents = {t};
        if (firer_present) agents.push_back(switched);
        std::vector<ProjectileState> rounds = {roundSweepingInto(t, k_disc)};
        rounds[0].spawn.owner_team = 1;
        std::vector<DamageEvent> damage;
        resolveProjectileCollisions(&agents, tickFromNanos(10'000'000), &rounds, &damage,
                                    /*friendly_fire=*/false);
        ASSERT_EQ(damage.size(), 1U) << "firer present " << firer_present;
        EXPECT_GT(damage[0].amount, 0) << "firer present " << firer_present;
        EXPECT_TRUE(damage[0].midair) << "firer present " << firer_present;
    }
}

TEST(StruckAgentTest, StickyAttachLeavesItEmpty) {
    WeaponType const w = WeaponType::k_grenade_sticky_explosive;
    ContactResult const r = resolveAgainst(flyingTarget(), roundSweepingInto(flyingTarget(), w));
    ASSERT_EQ(r.rounds.size(), 1U);
    ASSERT_EQ(r.rounds[0].live.motion, ProjectileMotion::k_attached)
        << "setup: the round must attach";
    EXPECT_FALSE(r.rounds[0].scratch.struck_agent.has_value());
}

TEST(StruckAgentTest, BouncingRoundLeavesItEmpty) {
    WeaponType const w = WeaponType::k_ball_launcher;
    ASSERT_EQ(weapon::behavior(w), weapon::ImpactBehavior::k_bouncy);
    ContactResult const r = resolveAgainst(flyingTarget(), roundSweepingInto(flyingTarget(), w));
    ASSERT_EQ(r.rounds.size(), 1U);
    EXPECT_FALSE(r.rounds[0].live.should_despawn) << "setup: the round must bounce";
    EXPECT_FALSE(r.rounds[0].scratch.struck_agent.has_value());
}

TEST(StruckAgentTest, NoContactClearsAStaleValue) {
    PlayerState const t = flyingTarget();
    ProjectileState far = roundSweepingInto(t, k_disc);
    far.live.prev_position = pointAt(-6000.0, 4000.0, 1000.0);
    far.live.position = pointAt(-5000.0, 4000.0, 1000.0);
    far.scratch.struck_agent = 42;
    ContactResult const r = resolveAgainst(t, far);
    ASSERT_EQ(r.rounds.size(), 1U);
    EXPECT_TRUE(r.damage.empty());
    EXPECT_FALSE(r.rounds[0].scratch.struck_agent.has_value());
}

// --- DamageEvent::midair and DeathEvent::midair through stepWorld ---

WorldState stepOnce(WorldState const& w, GameMap const& map, WorldStepEvents* events) {
    WorldInput input;
    for (std::size_t i = 0; i < w.agents.size(); ++i) {
        PlayerInputState in;
        in.controls.tick = w.tick + k_physics_tick_ns * ns;
        input.agent_inputs.push_back(AgentInput(in));
    }
    return stepWorld(w, input, map, nullptr, events);
}

// Steps until a round explodes (or a bounded number of ticks), collecting every event.
struct Outcome {
    WorldState after;
    WorldStepEvents events;
};

Outcome runUntilBlast(WorldState w, GameMap const& map) {
    Outcome r;
    for (int t = 0; t < 20; ++t) {
        WorldStepEvents e;
        w = stepOnce(w, map, &e);
        r.events.damage.insert(r.events.damage.end(), e.damage.begin(), e.damage.end());
        r.events.deaths.insert(r.events.deaths.end(), e.deaths.begin(), e.deaths.end());
        if (!e.explosions.empty()) break;
    }
    r.after = w;
    return r;
}

WorldState sceneWith(PlayerState const& target, ProjectileState const& round) {
    WorldState w;
    w.rules.constraint = freeHeading();
    w.agents = {agentAt(k_shooter, suit::SuitType::k_medium, -7000.0, 0.0, 0.0, true), target};
    w.projectiles = {round};
    w.projectiles[0].spawn.spawn_timestamp = w.tick - 20 * k_physics_tick_ns * ns;
    return w;
}

// A disc a short way in front of `target`'s chest, flying +x into it.
ProjectileState discToward(PlayerState const& target, WeaponType w) {
    ProjectileState p = roundSweepingInto(target, w);
    p.live.position =
        pointAt(toMillimetersF64(target.live.body.position.x) - 800.0,
                toMillimetersF64(target.live.body.position.y),
                toMillimetersF64(target.live.body.position.z) + chestMm(target.spawn.suit_type));
    p.live.prev_position = p.live.position;
    return p;
}

std::vector<DamageEvent> eventsOn(Outcome const& r, std::uint64_t target, DamageSource source) {
    std::vector<DamageEvent> out;
    for (DamageEvent const& d : r.events.damage) {
        if (d.target_agent == target && d.source == source && d.amount > 0) out.push_back(d);
    }
    return out;
}

TEST(MidairEventTest, DirectDiscAndItsContactBlastOnAnAirborneTargetAreMidairForEverySuitAndSize) {
    GameMap const map = flatFloor();
    for (suit::SuitType s :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        for (WeaponType w : {WeaponType::k_disc_launcher_s, WeaponType::k_disc_launcher_m,
                             WeaponType::k_disc_launcher_l}) {
            PlayerState const t = agentAt(k_target, s, 0.0, 0.0, 4000.0, false);
            PlayerState const by =
                agentAt(k_bystander, suit::SuitType::k_medium, 0.0,
                        toMillimetersF64(suit::describe(s).radius) + 1200.0, 4000.0, false);
            WorldState scene = sceneWith(t, discToward(t, w));
            scene.agents.push_back(by);
            Outcome const r = runUntilBlast(scene, map);
            std::vector<DamageEvent> const direct =
                eventsOn(r, k_target, DamageSource::k_projectile);
            std::vector<DamageEvent> const blast = eventsOn(r, k_target, DamageSource::k_explosion);
            ASSERT_EQ(direct.size(), 1U) << "suit " << int(s) << " weapon " << int(w);
            EXPECT_TRUE(direct[0].midair) << "suit " << int(s) << " weapon " << int(w);
            ASSERT_FALSE(blast.empty())
                << "setup: the contact blast must hurt, suit " << int(s) << " weapon " << int(w);
            for (DamageEvent const& d : blast) {
                EXPECT_TRUE(d.midair)
                    << "own contact blast, suit " << int(s) << " weapon " << int(w);
            }
            std::vector<DamageEvent> const side =
                eventsOn(r, k_bystander, DamageSource::k_explosion);
            ASSERT_FALSE(side.empty()) << "setup: the bystander must be in range";
            for (DamageEvent const& d : side) EXPECT_FALSE(d.midair) << "bystander";
        }
    }
}

TEST(DamageProjectileIdTest, ADirectHitAndItsOwnBlastNameTheRoundForTargetAndBystander) {
    GameMap const map = flatFloor();
    PlayerState const t = agentAt(k_target, suit::SuitType::k_medium, 0.0, 0.0, 4000.0, false);
    PlayerState const by = agentAt(
        k_bystander, suit::SuitType::k_medium, 0.0,
        toMillimetersF64(suit::describe(suit::SuitType::k_medium).radius) + 1200.0, 4000.0, false);
    ProjectileState round = discToward(t, k_disc);
    round.spawn.id = (std::uint64_t{k_shooter} << 32) | 5;
    WorldState scene = sceneWith(t, round);
    scene.agents.push_back(by);
    Outcome const r = runUntilBlast(scene, map);
    std::vector<DamageEvent> const direct = eventsOn(r, k_target, DamageSource::k_projectile);
    std::vector<DamageEvent> const blast = eventsOn(r, k_target, DamageSource::k_explosion);
    std::vector<DamageEvent> const side = eventsOn(r, k_bystander, DamageSource::k_explosion);
    ASSERT_FALSE(direct.empty());
    ASSERT_FALSE(blast.empty());
    ASSERT_FALSE(side.empty());
    for (auto const* events : {&direct, &blast, &side}) {
        for (DamageEvent const& d : *events) EXPECT_EQ(d.projectile_id, round.spawn.id);
    }
}

TEST(DamageProjectileIdTest, ASurfaceBlastNamesTheExplodingRound) {
    GameMap const map = flatFloor();
    PlayerState const t = agentAt(k_target, suit::SuitType::k_light, 0.0, 0.0, 800.0, false);
    double const beside = toMillimetersF64(suit::describe(suit::SuitType::k_light).radius) + 600.0;
    ProjectileState p = roundSweepingInto(t, k_disc);
    p.spawn.id = (std::uint64_t{k_shooter} << 32) | 9;
    p.live.position = pointAt(beside, 0.0, 300.0);
    p.live.prev_position = p.live.position;
    p.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -launchSpeed(k_disc)};
    Outcome const r = runUntilBlast(sceneWith(t, p), map);
    std::vector<DamageEvent> const blast = eventsOn(r, k_target, DamageSource::k_explosion);
    ASSERT_FALSE(blast.empty());
    for (DamageEvent const& d : blast) EXPECT_EQ(d.projectile_id, p.spawn.id);
}

TEST(MidairEventTest, GroundedTargetGetsNoMidair) {
    GameMap const map = flatFloor();
    PlayerState const t = agentAt(k_target, suit::SuitType::k_light, 0.0, 0.0, 0.0, true);
    Outcome const r = runUntilBlast(sceneWith(t, discToward(t, k_disc)), map);
    ASSERT_FALSE(eventsOn(r, k_target, DamageSource::k_projectile).empty());
    for (DamageEvent const& d : r.events.damage) EXPECT_FALSE(d.midair);
}

TEST(MidairEventTest, GrappleTetheredAirborneTargetIsStillMidair) {
    GameMap const map = flatFloor();
    PlayerState t = agentAt(k_target, suit::SuitType::k_light, 0.0, 0.0, 4000.0, false);
    t.live.grapple.phase = GrapplePhase::k_attached;
    t.live.grapple.target = GrappleTargetKind::k_world;
    t.live.grapple.anchor = pointAt(0.0, 0.0, 0.0);
    t.live.grapple.attach_length_mm = 10'000;
    Outcome const r = runUntilBlast(sceneWith(t, discToward(t, k_disc)), map);
    std::vector<DamageEvent> const direct = eventsOn(r, k_target, DamageSource::k_projectile);
    ASSERT_EQ(direct.size(), 1U);
    EXPECT_TRUE(direct[0].midair);
}

TEST(MidairEventTest, GroundSplashUnderAnAirborneTargetIsNotMidair) {
    GameMap const map = flatFloor();
    PlayerState const t = agentAt(k_target, suit::SuitType::k_light, 0.0, 0.0, 800.0, false);
    double const beside = toMillimetersF64(suit::describe(suit::SuitType::k_light).radius) + 600.0;
    ProjectileState p = roundSweepingInto(t, k_disc);
    p.live.position = pointAt(beside, 0.0, 300.0);
    p.live.prev_position = p.live.position;
    p.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -launchSpeed(k_disc)};
    Outcome const r = runUntilBlast(sceneWith(t, p), map);
    ASSERT_TRUE(eventsOn(r, k_target, DamageSource::k_projectile).empty());
    std::vector<DamageEvent> const blast = eventsOn(r, k_target, DamageSource::k_explosion);
    ASSERT_FALSE(blast.empty()) << "setup: the splash must reach the target";
    for (DamageEvent const& d : blast) EXPECT_FALSE(d.midair);
}

TEST(MidairEventTest, ChaingunAndRailgunOnAnAirborneTargetAreNotMidair) {
    GameMap const map = flatFloor();
    for (WeaponType w : {WeaponType::k_chaingun_m, WeaponType::k_railgun}) {
        PlayerState const t = agentAt(k_target, suit::SuitType::k_light, 0.0, 0.0, 4000.0, false);
        WorldState scene = sceneWith(t, discToward(t, w));
        scene.projectiles[0].spawn.spawn_timestamp = scene.tick;
        Outcome const r = runUntilBlast(scene, map);
        bool hit = false;
        for (DamageEvent const& d : r.events.damage) {
            if (d.target_agent == k_target && d.amount > 0) hit = true;
            EXPECT_FALSE(d.midair) << "weapon " << int(w);
        }
        EXPECT_TRUE(hit) << "setup: weapon " << int(w) << " must land";
    }
}

TEST(MidairEventTest, KillByAMidairDirectHitIsAMidairDeath) {
    GameMap const map = flatFloor();
    PlayerState t = agentAt(k_target, suit::SuitType::k_light, 0.0, 0.0, 4000.0, false);
    t.live.vitals.armor = 1;
    Outcome const r = runUntilBlast(sceneWith(t, discToward(t, k_disc)), map);
    ASSERT_EQ(r.events.deaths.size(), 1U);
    EXPECT_EQ(r.events.deaths[0].victim, k_target);
    EXPECT_EQ(r.events.deaths[0].killer, k_shooter);
    EXPECT_TRUE(r.events.deaths[0].midair);
}

TEST(MidairEventTest, KillOfAGroundedTargetIsNotAMidairDeath) {
    GameMap const map = flatFloor();
    PlayerState t = agentAt(k_target, suit::SuitType::k_light, 0.0, 0.0, 0.0, true);
    t.live.vitals.armor = 1;
    Outcome const r = runUntilBlast(sceneWith(t, discToward(t, k_disc)), map);
    ASSERT_EQ(r.events.deaths.size(), 1U);
    EXPECT_FALSE(r.events.deaths[0].midair);
}

// ISSUE 26-09-23-01 Midair and physical-damage test gaps
TEST(MidairEventTest, EventsOutDoesNotChangeTheStep) {
    GameMap const map = flatFloor();
    PlayerState const t = agentAt(k_target, suit::SuitType::k_light, 0.0, 0.0, 4000.0, false);
    WorldState const w0 = sceneWith(t, discToward(t, k_disc));
    WorldStepEvents e;
    WorldState const with = stepOnce(w0, map, &e);
    WorldState const without = stepOnce(w0, map, nullptr);
    ASSERT_EQ(with.agents.size(), without.agents.size());
    for (std::size_t i = 0; i < with.agents.size(); ++i) {
        EXPECT_EQ(with.agents[i].live.vitals.armor, without.agents[i].live.vitals.armor);
        EXPECT_EQ(toMillimeters(with.agents[i].live.body.position.z -
                                without.agents[i].live.body.position.z),
                  0);
        EXPECT_EQ(with.agents[i].live.body.grounded, without.agents[i].live.body.grounded);
    }
    EXPECT_EQ(with.projectiles.size(), without.projectiles.size());
}

// --- Round 2: owner_team, struck_agent's empty classes, juggling, supports, deaths ---

TEST(StruckAgentTest, AbsentOwnersStoredTeamMateIsNotMidair) {
    PlayerState t = flyingTarget();
    t.spawn.team_id = 1;
    std::vector<PlayerState> agents = {t};
    ProjectileState round = roundSweepingInto(t, k_disc);
    round.spawn.owner = 5;
    round.spawn.owner_team = 1;
    std::vector<ProjectileState> rounds = {round};
    std::vector<DamageEvent> damage;
    bool const friendly_fire = true;
    resolveProjectileCollisions(&agents, tickFromNanos(10'000'000), &rounds, &damage,
                                friendly_fire);
    ASSERT_EQ(damage.size(), 1U);
    EXPECT_GT(damage[0].amount, 0);
    EXPECT_FALSE(damage[0].midair);
}

constexpr WeaponType k_bouncy = WeaponType::k_grenade_launcher_m;

weapon::Fuse const& fuseOf(WeaponType w) { return *extension<weapon::Fuse>(w); }

// A bouncy grenade past its bounce window, at rest beside `target`'s chest inside its proximity
// radius.
ProjectileState armedGrenadeBeside(PlayerState const& target, TickPoint now) {
    double const r = toMillimetersF64(suit::describe(target.spawn.suit_type).radius);
    double const prox = fuseOf(k_bouncy).proximity_radius.numerical_value_in(mm);
    ProjectileState p;
    p.spawn.id = 51;
    p.spawn.owner = k_shooter;
    p.spawn.weapon = k_bouncy;
    p.spawn.spawn_timestamp = now - fuseOf(k_bouncy).bounce_window - 2 * k_physics_tick_ns * ns;
    p.live.position =
        pointAt(toMillimetersF64(target.live.body.position.x),
                toMillimetersF64(target.live.body.position.y) + r + prox / 2.0,
                toMillimetersF64(target.live.body.position.z) + chestMm(target.spawn.suit_type));
    p.live.prev_position = p.live.position;
    return p;
}

TEST(StruckAgentTest, ProximityDetonationLeavesItEmptyEvenWhenStale) {
    TickPoint const now = tickFromNanos(10'000'000'000);
    PlayerState const t = flyingTarget();
    ProjectileState g = armedGrenadeBeside(t, now);
    g.scratch.struck_agent = k_target;
    ContactResult const r = resolveAgainst(t, g, now);
    ASSERT_EQ(r.rounds.size(), 1U);
    ASSERT_TRUE(r.rounds[0].live.should_despawn) << "setup: the grenade must detonate by proximity";
    EXPECT_FALSE(r.rounds[0].scratch.struck_agent.has_value());
}

TEST(StruckAgentTest, RoundAlreadyEndedOnTerrainAwayFromAgentsLeavesItEmptyEvenWhenStale) {
    PlayerState const t = flyingTarget();
    ProjectileState p = roundSweepingInto(t, k_disc);
    p.live.prev_position = pointAt(-6000.0, 4000.0, 300.0);
    p.live.position = pointAt(-6000.0, 4000.0, 0.0);
    p.live.should_despawn = true;
    p.scratch.struck_agent = 42;
    ContactResult const r = resolveAgainst(t, p);
    ASSERT_EQ(r.rounds.size(), 1U);
    EXPECT_TRUE(r.damage.empty());
    EXPECT_FALSE(r.rounds[0].scratch.struck_agent.has_value());
}

// Two discs of different owners flying into each other at `y_mm`, `z_mm`.
std::vector<ProjectileState> discPair(double y_mm, double z_mm, TickPoint spawn) {
    ProjectileState a;
    a.spawn.id = 61;
    a.spawn.owner = k_shooter;
    a.spawn.weapon = k_disc;
    a.spawn.spawn_timestamp = spawn;
    a.live.prev_position = pointAt(-300.0, y_mm, z_mm);
    a.live.position = pointAt(-50.0, y_mm, z_mm);
    a.live.velocity = Vec3<ExactSpeed>{launchSpeed(k_disc), 0 * mm / s, 0 * mm / s};
    ProjectileState b = a;
    b.spawn.id = 62;
    b.spawn.owner = 9;
    b.live.prev_position = pointAt(300.0, y_mm, z_mm);
    b.live.position = pointAt(50.0, y_mm, z_mm);
    b.live.velocity = Vec3<ExactSpeed>{-launchSpeed(k_disc), 0 * mm / s, 0 * mm / s};
    return {a, b};
}

TEST(StruckAgentTest, RoundRoundContactLeavesItEmptyEvenWhenStale) {
    std::vector<PlayerState> agents = {flyingTarget()};
    std::vector<ProjectileState> rounds = discPair(6000.0, 1000.0, tickFromNanos(0));
    rounds[0].scratch.struck_agent = 42;
    rounds[1].scratch.struck_agent = 43;
    std::vector<DamageEvent> damage;
    resolveProjectileCollisions(&agents, tickFromNanos(10'000'000), &rounds, &damage);
    ASSERT_EQ(rounds.size(), 2U);
    ASSERT_TRUE(rounds[0].live.should_despawn || rounds[1].live.should_despawn)
        << "setup: the discs must meet";
    EXPECT_FALSE(rounds[0].scratch.struck_agent.has_value());
    EXPECT_FALSE(rounds[1].scratch.struck_agent.has_value());
}

// Every tick the target (agents[1]) holds these controls; everyone else holds nothing.
struct TargetControls {
    bool ski_held = false;
    bool attach_held = false;
};

Outcome runScene(WorldState w, GameMap const& map, TargetControls held = {}, int ticks = 20) {
    Outcome r;
    for (int t = 0; t < ticks; ++t) {
        WorldInput input;
        for (std::size_t i = 0; i < w.agents.size(); ++i) {
            PlayerInputState in;
            in.controls.tick = w.tick + k_physics_tick_ns * ns;
            if (i == 1) {
                in.controls.ski_held = held.ski_held;
                in.controls.attach_held = held.attach_held;
            }
            input.agent_inputs.push_back(AgentInput(in));
        }
        WorldStepEvents e;
        w = stepWorld(w, input, map, nullptr, &e);
        r.events.damage.insert(r.events.damage.end(), e.damage.begin(), e.damage.end());
        r.events.deaths.insert(r.events.deaths.end(), e.deaths.begin(), e.deaths.end());
        if (!e.explosions.empty()) break;
    }
    r.after = w;
    return r;
}

PlayerState const* findAgent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

std::string label(suit::SuitType su, WeaponType w) {
    return "suit " + std::to_string(int(su)) + " weapon " + std::to_string(int(w));
}

// The juggling rule: only a blast reached the airborne target, and none of it is midair.
void expectAirborneBlastWithoutMidair(Outcome const& r, std::string const& what) {
    EXPECT_TRUE(eventsOn(r, k_target, DamageSource::k_projectile).empty())
        << "setup: no direct hit, " << what;
    ASSERT_FALSE(eventsOn(r, k_target, DamageSource::k_explosion).empty())
        << "setup: the blast must reach the target, " << what;
    PlayerState const* t = findAgent(r.after, k_target);
    ASSERT_NE(t, nullptr) << what;
    ASSERT_TRUE(isAirborne(t->live.body)) << "setup: the target must be airborne, " << what;
    for (DamageEvent const& d : r.events.damage) {
        if (d.target_agent == k_target) EXPECT_FALSE(d.midair) << what;
    }
}

constexpr std::array k_suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                             suit::SuitType::k_heavy};
constexpr std::array k_discs{WeaponType::k_disc_launcher_s, WeaponType::k_disc_launcher_m,
                             WeaponType::k_disc_launcher_l};

TEST(JugglingTest, SurfaceSplashUnderAnAirborneTargetForEverySuitAndSize) {
    GameMap const map = flatFloor();
    for (suit::SuitType su : k_suits) {
        for (WeaponType w : k_discs) {
            PlayerState const t = agentAt(k_target, su, 0.0, 0.0, 800.0, false);
            ProjectileState p = roundSweepingInto(t, w);
            p.live.position =
                pointAt(toMillimetersF64(suit::describe(su).radius) + 600.0, 0.0, 300.0);
            p.live.prev_position = p.live.position;
            p.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -launchSpeed(w)};
            expectAirborneBlastWithoutMidair(runScene(sceneWith(t, p), map), label(su, w));
        }
    }
}

TEST(JugglingTest, DeployableContactBesideAnAirborneTargetForEverySuitAndSize) {
    GameMap const map = flatFloor();
    for (suit::SuitType su : k_suits) {
        for (WeaponType w : k_discs) {
            PlayerState const t = agentAt(k_target, su, 0.0, 0.0, 2000.0, false);
            double const box_y = toMillimetersF64(suit::describe(su).radius) + 400.0;
            double const chest = 2000.0 + chestMm(su);
            DeployableState box;
            box.spawn.id = 1;
            box.spawn.kind = DeployableKind::k_box;
            box.live.center = pointAt(0.0, box_y, chest);
            box.spawn.half_extents = Vec3<ExactLength>{300 * mm, 300 * mm, 300 * mm};
            box.live.hitpoints = box.spawn.hitpoints_max = 1'000'000;
            ProjectileState p = roundSweepingInto(t, w);
            p.live.position = pointAt(-900.0, box_y, chest);
            p.live.prev_position = p.live.position;
            WorldState scene = sceneWith(t, p);
            scene.deployables = {box};
            expectAirborneBlastWithoutMidair(runScene(scene, map), label(su, w));
        }
    }
}

TEST(JugglingTest, MapStructureContactBesideAnAirborneTargetForEverySuitAndSize) {
    GameMap const map = flatFloorWithWall();
    for (suit::SuitType su : k_suits) {
        for (WeaponType w : k_discs) {
            double const radius = toMillimetersF64(suit::describe(su).radius);
            PlayerState const t = agentAt(k_target, su, k_fixture_wall_face_x_mm - radius - 300.0,
                                          0.0, 2000.0, false);
            double const beside_y = radius + 400.0;
            ProjectileState p = roundSweepingInto(t, w);
            p.live.position =
                pointAt(k_fixture_wall_face_x_mm - 1500.0, beside_y, 2000.0 + chestMm(su));
            p.live.prev_position = p.live.position;
            expectAirborneBlastWithoutMidair(runScene(sceneWith(t, p), map), label(su, w));
        }
    }
}

TEST(JugglingTest, HardFuseBlastBesideAnAirborneTargetForEverySuit) {
    GameMap const map = flatFloor();
    WeaponType const w = WeaponType::k_thumper;
    ASSERT_GT(fuseOf(w).hard_fuse, 0 * ns);
    ASSERT_TRUE(weapon::countsMidair(w));
    for (suit::SuitType su : k_suits) {
        PlayerState const t = agentAt(k_target, su, 0.0, 0.0, 3000.0, false);
        ProjectileState p = roundSweepingInto(t, w);
        p.live.position =
            pointAt(0.0, toMillimetersF64(suit::describe(su).radius) + 500.0, 3000.0 + chestMm(su));
        p.live.prev_position = p.live.position;
        p.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, 0 * mm / s};
        WorldState scene = sceneWith(t, p);
        scene.projectiles[0].spawn.spawn_timestamp = scene.tick - fuseOf(w).hard_fuse;
        expectAirborneBlastWithoutMidair(runScene(scene, map), label(su, w));
    }
}

TEST(JugglingTest, BouncyGrenadeProximityBlastOnAnAirborneTargetForEverySuit) {
    GameMap const map = flatFloor();
    for (suit::SuitType su : k_suits) {
        PlayerState const t = agentAt(k_target, su, 0.0, 0.0, 3000.0, false);
        WorldState scene = sceneWith(t, ProjectileState{});
        scene.projectiles = {armedGrenadeBeside(t, scene.tick)};
        expectAirborneBlastWithoutMidair(runScene(scene, map), label(su, k_bouncy));
    }
}

TEST(JugglingTest, RoundRoundBlastBesideAnAirborneTargetForEverySuit) {
    GameMap const map = flatFloor();
    for (suit::SuitType su : k_suits) {
        PlayerState const t = agentAt(k_target, su, 0.0, 0.0, 3000.0, false);
        WorldState scene = sceneWith(t, ProjectileState{});
        scene.projectiles =
            discPair(toMillimetersF64(suit::describe(su).radius) + 600.0, 3000.0 + chestMm(su),
                     scene.tick - 20 * k_physics_tick_ns * ns);
        expectAirborneBlastWithoutMidair(runScene(scene, map), label(su, k_disc));
    }
}

TEST(JugglingTest, MineBlastOnAnAirborneTargetForEverySuit) {
    GameMap const map = flatFloor();
    for (suit::SuitType su : k_suits) {
        PlayerState const t = agentAt(k_target, su, 0.0, 0.0, 3000.0, false);
        DeployableState mine;
        mine.spawn.id = 1;
        mine.spawn.owner = k_shooter;
        mine.spawn.kind = DeployableKind::k_mine;
        mine.live.center =
            pointAt(0.0, toMillimetersF64(suit::describe(su).radius) + 100.0, 3000.0 + chestMm(su));
        mine.spawn.half_extents = Vec3<ExactLength>{100 * mm, 100 * mm, 100 * mm};
        mine.live.mine_armed = true;
        WorldState scene = sceneWith(t, ProjectileState{});
        scene.projectiles.clear();
        scene.deployables = {mine};
        expectAirborneBlastWithoutMidair(runScene(scene, map), "suit " + std::to_string(int(su)));
    }
}

TEST(MidairEventTest, SkiingTargetGetsNoMidair) {
    GameMap const map = flatFloor();
    PlayerState const t = agentAt(k_target, suit::SuitType::k_light, 0.0, 0.0, 300.0, false);
    Outcome const r = runScene(sceneWith(t, discToward(t, k_disc)), map, {.ski_held = true});
    PlayerState const* after = findAgent(r.after, k_target);
    ASSERT_NE(after, nullptr);
    ASSERT_TRUE(after->live.body.skiing) << "setup: the target must ski";
    ASSERT_FALSE(eventsOn(r, k_target, DamageSource::k_projectile).empty());
    for (DamageEvent const& d : r.events.damage) EXPECT_FALSE(d.midair);
}

TEST(MidairEventTest, WallLockedTargetGetsNoMidair) {
    GameMap const map = verticalSideCavern();
    double const r = toMillimetersF64(suit::describe(suit::SuitType::k_light).radius);
    PlayerState t =
        agentAt(k_target, suit::SuitType::k_light, 7800.0 - r - 20.0, 0.0, 1500.0, false);
    t.live.body.ski_locked = true;
    WorldState scene = sceneWith(t, discToward(t, k_disc));
    std::vector<ProjectileState> const disc = scene.projectiles;
    scene.projectiles.clear();
    Outcome const settle = runScene(scene, map, {.ski_held = true, .attach_held = true}, 5);
    PlayerState const* locked = findAgent(settle.after, k_target);
    ASSERT_NE(locked, nullptr);
    ASSERT_TRUE(locked->live.body.ski_locked) << "setup: the target must lock to the wall";
    WorldState next = settle.after;
    next.projectiles = {discToward(*locked, k_disc)};
    next.projectiles[0].spawn.spawn_timestamp = next.tick - 20 * k_physics_tick_ns * ns;
    Outcome const hit = runScene(next, map, {.ski_held = true, .attach_held = true});
    PlayerState const* after = findAgent(hit.after, k_target);
    ASSERT_NE(after, nullptr);
    ASSERT_TRUE(after->live.body.ski_locked) << "setup: still locked at the hit";
    ASSERT_FALSE(eventsOn(hit, k_target, DamageSource::k_projectile).empty());
    for (DamageEvent const& d : hit.events.damage) EXPECT_FALSE(d.midair);
}

TEST(MidairEventTest, TargetLaunchedByASplashThenHitDirectlyIsMidair) {
    GameMap const map = flatFloor();
    PlayerState const t = agentAt(k_target, suit::SuitType::k_light, 0.0, 0.0, 0.0, true);
    ProjectileState p = roundSweepingInto(t, k_disc);
    p.live.position =
        pointAt(toMillimetersF64(suit::describe(t.spawn.suit_type).radius) + 400.0, 0.0, 300.0);
    p.live.prev_position = p.live.position;
    p.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -launchSpeed(k_disc)};
    WorldState w = runScene(sceneWith(t, p), map).after;
    PlayerState const* lifted = findAgent(w, k_target);
    for (int i = 0; i < 20 && lifted != nullptr && !isAirborne(lifted->live.body); ++i) {
        w = stepOnce(w, map, nullptr);
        lifted = findAgent(w, k_target);
    }
    ASSERT_NE(lifted, nullptr);
    ASSERT_TRUE(isAirborne(lifted->live.body)) << "setup: the splash must lift the target";
    ProjectileState d = discToward(*lifted, k_disc);
    d.live.position =
        pointAt(toMillimetersF64(lifted->live.body.position.x) - 400.0,
                toMillimetersF64(lifted->live.body.position.y),
                toMillimetersF64(lifted->live.body.position.z) + chestMm(lifted->spawn.suit_type));
    d.live.prev_position = d.live.position;
    d.spawn.spawn_timestamp = w.tick - 20 * k_physics_tick_ns * ns;
    w.projectiles = {d};
    Outcome const r = runScene(w, map, {}, 3);
    std::vector<DamageEvent> const direct = eventsOn(r, k_target, DamageSource::k_projectile);
    ASSERT_EQ(direct.size(), 1U) << "setup: the disc must hit the lifted target";
    EXPECT_TRUE(direct[0].midair);
}

TEST(MidairEventTest, SelfHitAfterTheOwnerGraceIsNotMidair) {
    GameMap const map = flatFloor();
    PlayerState const t = agentAt(k_target, suit::SuitType::k_light, 0.0, 0.0, 4000.0, false);
    WorldState scene = sceneWith(t, discToward(t, k_disc));
    scene.projectiles[0].spawn.owner = k_target;
    scene.projectiles[0].spawn.spawn_timestamp =
        scene.tick - k_owner_collision_grace - 2 * k_physics_tick_ns * ns;
    Outcome const r = runScene(scene, map);
    bool hurt = false;
    for (DamageEvent const& d : r.events.damage) {
        if (d.target_agent != k_target) continue;
        hurt = hurt || d.amount > 0;
        EXPECT_FALSE(d.midair);
    }
    EXPECT_TRUE(hurt) << "setup: the own disc must hit after the grace";
}

// Sum of `source` damage on the target, and the number of such events, in one run.
std::int32_t total(Outcome const& r, DamageSource source) {
    std::int32_t sum = 0;
    for (DamageEvent const& d : eventsOn(r, k_target, source)) sum += d.amount;
    return sum;
}

TEST(MidairDeathTest, MidairDirectHitFinishedByItsOwnContactBlastIsAMidairDeath) {
    GameMap const map = flatFloor();
    PlayerState t = agentAt(k_target, suit::SuitType::k_light, 0.0, 0.0, 4000.0, false);
    Outcome const probe = runScene(sceneWith(t, discToward(t, k_disc)), map);
    std::int32_t const direct = total(probe, DamageSource::k_projectile);
    ASSERT_GT(direct, 0);
    ASSERT_GT(total(probe, DamageSource::k_explosion), 0) << "setup: the contact blast must hurt";
    t.live.vitals.armor = direct + 1;
    Outcome const r = runScene(sceneWith(t, discToward(t, k_disc)), map);
    ASSERT_EQ(r.events.deaths.size(), 1U);
    EXPECT_EQ(r.events.deaths[0].cause, DamageSource::k_explosion);
    EXPECT_TRUE(r.events.deaths[0].midair);
}

TEST(MidairDeathTest, MidairDirectHitThenAnotherRoundsLethalBlastIsNotAMidairDeath) {
    GameMap const map = flatFloor();
    WeaponType const bolt = WeaponType::k_impaler_m;
    PlayerState t = agentAt(k_target, suit::SuitType::k_light, 0.0, 0.0, 800.0, false);
    ProjectileState direct = discToward(t, bolt);
    ProjectileState splash = roundSweepingInto(t, k_disc);
    splash.spawn.id = 100;
    splash.live.position =
        pointAt(toMillimetersF64(suit::describe(t.spawn.suit_type).radius) + 600.0, 0.0, 300.0);
    splash.live.prev_position = splash.live.position;
    splash.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -launchSpeed(k_disc)};

    Outcome const bolt_probe = runScene(sceneWith(t, direct), map, {}, 1);
    std::vector<DamageEvent> const bolt_hits =
        eventsOn(bolt_probe, k_target, DamageSource::k_projectile);
    ASSERT_EQ(bolt_hits.size(), 1U) << "setup: the bolt must land on the first tick";
    ASSERT_TRUE(bolt_hits[0].midair);
    ASSERT_TRUE(eventsOn(bolt_probe, k_target, DamageSource::k_explosion).empty())
        << "setup: the bolt must not blast";
    Outcome const splash_probe = runScene(sceneWith(t, splash), map, {}, 1);
    std::int32_t const blast = total(splash_probe, DamageSource::k_explosion);
    ASSERT_GT(blast, 0) << "setup: the splash must reach the target on the first tick";

    t.live.vitals.armor = bolt_hits[0].amount + blast;
    WorldState scene = sceneWith(t, direct);
    scene.projectiles.push_back(splash);
    scene.projectiles[1].spawn.spawn_timestamp = scene.projectiles[0].spawn.spawn_timestamp;
    Outcome const r = runScene(scene, map, {}, 1);
    ASSERT_EQ(r.events.deaths.size(), 1U) << "setup: both land on one tick and kill together";
    EXPECT_EQ(r.events.deaths[0].cause, DamageSource::k_explosion);
    EXPECT_FALSE(r.events.deaths[0].midair);
}

TEST(MidairDeathTest, LethalGroundSplashOnAnAirborneTargetIsNotAMidairDeath) {
    GameMap const map = flatFloor();
    PlayerState t = agentAt(k_target, suit::SuitType::k_light, 0.0, 0.0, 800.0, false);
    t.live.vitals.armor = 1;
    ProjectileState p = roundSweepingInto(t, k_disc);
    p.live.position =
        pointAt(toMillimetersF64(suit::describe(t.spawn.suit_type).radius) + 600.0, 0.0, 300.0);
    p.live.prev_position = p.live.position;
    p.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -launchSpeed(k_disc)};
    Outcome const r = runScene(sceneWith(t, p), map);
    ASSERT_EQ(r.events.deaths.size(), 1U);
    EXPECT_EQ(r.events.deaths[0].cause, DamageSource::k_explosion);
    EXPECT_FALSE(r.events.deaths[0].midair);
}

}  // namespace
}  // namespace unbound
