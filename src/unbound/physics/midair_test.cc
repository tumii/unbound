// PLAN-add-midair: weapon::countsMidair, isAirborne and isMidairHit (physics/midair.hpp), the
// struck_agent marking of resolveProjectileCollisions (projectile.hpp) and the DamageEvent /
// DeathEvent midair flags through stepWorld (events.hpp). Relations only: no blast radius, speed or
// hitpoint literal is pinned; geometry is chosen relative to the suit and weapon rows.
#include "src/unbound/physics/midair.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/agent_input.hpp"
#include "src/unbound/physics/events.hpp"
#include "src/unbound/physics/movement_constraint.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapons.hpp"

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
            case ProjectileType::k_rail_slug:
            case ProjectileType::k_none:
            case ProjectileType::k_grapple_hook:
            case ProjectileType::k_flag:
                EXPECT_FALSE(weapon::countsMidair(w)) << "weapon " << int{i};
                break;
            case ProjectileType::k_ball:
            case ProjectileType::k_disc:
            case ProjectileType::k_bolt:
            case ProjectileType::k_grenade:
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
    EXPECT_FALSE(weapon::countsMidair(WeaponType::k_melee));
    EXPECT_FALSE(weapon::countsMidair(WeaponType::k_grapple));
    EXPECT_FALSE(weapon::countsMidair(WeaponType::k_flag_throw));
    EXPECT_TRUE(weapon::countsMidair(WeaponType::k_disc_launcher_m));
    EXPECT_TRUE(weapon::countsMidair(WeaponType::k_impaler_ex_s));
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

TEST(IsAirborneTest, JettingVelocityAndStructureSupportedAloneDoNotMatter) {
    AgentBody jetting;
    jetting.jetting = true;
    AgentBody moving;
    moving.velocity = Vec3<ExactSpeed>{1000 * mm / s, -2000 * mm / s, 3000 * mm / s};
    AgentBody supported;
    supported.structure_supported = true;
    EXPECT_TRUE(isAirborne(jetting));
    EXPECT_TRUE(isAirborne(moving));
    EXPECT_TRUE(isAirborne(supported));
}

// --- isMidairHit ---

PlayerState airborneTarget() {
    PlayerState t;
    t.agent_id = 2;
    t.team_id = 0;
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
    EXPECT_FALSE(isMidairHit(HitDelivery::k_direct, k_disc, t.agent_id, 0, t));
}

TEST(IsMidairHitTest, TeamMatesNeverAndEveryOtherPairingCounts) {
    PlayerState t = airborneTarget();
    t.team_id = 1;
    EXPECT_FALSE(isMidairHit(HitDelivery::k_direct, k_disc, 1, 1, t));
    t.team_id = 2;
    EXPECT_TRUE(isMidairHit(HitDelivery::k_direct, k_disc, 1, 1, t));
    t.team_id = 1;
    EXPECT_TRUE(isMidairHit(HitDelivery::k_direct, k_disc, 1, 0, t));
    t.team_id = 0;
    EXPECT_TRUE(isMidairHit(HitDelivery::k_direct, k_disc, 1, 1, t));
}

TEST(IsMidairHitTest, GroundedTargetIsNotAMidair) {
    PlayerState t = airborneTarget();
    t.body.grounded = true;
    EXPECT_FALSE(isMidairHit(HitDelivery::k_direct, k_disc, 1, 0, t));
}

TEST(IsMidairHitTest, GrappleSpawnHoldAndSuitPlayNoPart) {
    PlayerState grappled = airborneTarget();
    grappled.grapple.target = GrappleTargetKind::k_world;
    PlayerState held = airborneTarget();
    held.vitals.spawn_hold_remaining_ns = 1'000'000 * ns;
    PlayerState heavy = airborneTarget();
    heavy.suit_type = suit::SuitType::k_heavy;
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
    p.agent_id = id;
    p.suit_type = suit;
    p.vitals.energy = suit::describe(suit).energy;
    p.vitals.shield = 0;
    p.vitals.armor = 1'000'000;
    p.body.position = pointAt(x_mm, y_mm, z_mm);
    p.body.prev_position = p.body.position;
    p.body.grounded = grounded;
    return p;
}

double chestMm(suit::SuitType suit) { return toMillimetersF64(suit::describe(suit).height) / 2.0; }

// A round of `w` owned by the shooter, swept this tick from 3 m in front of `target`'s chest into
// it.
ProjectileState roundSweepingInto(PlayerState const& target, WeaponType w) {
    double const z = toMillimetersF64(target.body.position.z) + chestMm(target.suit_type);
    double const x = toMillimetersF64(target.body.position.x);
    double const y = toMillimetersF64(target.body.position.y);
    ProjectileState p;
    p.id = 99;
    p.owner = k_shooter;
    p.weapon = w;
    p.spawn_timestamp = tickFromNanos(0);
    p.prev_position = pointAt(x - 3000.0, y, z);
    p.position = pointAt(x, y, z);
    p.velocity = Vec3<ExactSpeed>{launchSpeed(w), 0 * mm / s, 0 * mm / s};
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
        EXPECT_EQ(r.rounds[0].struck_agent, std::optional<std::uint64_t>{k_target});
        EXPECT_TRUE(r.damage[0].midair) << "direct hit on an airborne foe";
    }
}

TEST(StruckAgentTest, DirectHitOnAGroundedAgentIsNotMidairButStillStruck) {
    PlayerState t = flyingTarget();
    t.body.grounded = true;
    ContactResult const r = resolveAgainst(t, roundSweepingInto(t, k_disc));
    ASSERT_EQ(r.damage.size(), 1U);
    EXPECT_FALSE(r.damage[0].midair);
    EXPECT_EQ(r.rounds[0].struck_agent, std::optional<std::uint64_t>{k_target});
}

TEST(StruckAgentTest, ChaingunDirectHitOnAnAirborneAgentIsNotMidair) {
    ContactResult const r =
        resolveAgainst(flyingTarget(), roundSweepingInto(flyingTarget(), WeaponType::k_chaingun_m));
    ASSERT_EQ(r.damage.size(), 1U);
    EXPECT_FALSE(r.damage[0].midair);
}

TEST(StruckAgentTest, TeamMateWithFriendlyFireIsNotMidair) {
    PlayerState t = flyingTarget();
    t.team_id = 1;
    std::vector<PlayerState> agents = {
        agentAt(k_shooter, suit::SuitType::k_medium, -20'000.0, 0.0, 0.0, true), t};
    agents[0].team_id = 1;
    std::vector<ProjectileState> rounds = {roundSweepingInto(t, k_disc)};
    rounds[0].owner_team = 1;
    std::vector<DamageEvent> damage;
    resolveProjectileCollisions(&agents, tickFromNanos(10'000'000), &rounds, &damage,
                                /*friendly_fire=*/true);
    ASSERT_EQ(damage.size(), 1U);
    EXPECT_GT(damage[0].amount, 0);
    EXPECT_FALSE(damage[0].midair);
}

TEST(StruckAgentTest, StickyAttachLeavesItEmpty) {
    WeaponType const w = WeaponType::k_grenade_sticky_explosive;
    ContactResult const r = resolveAgainst(flyingTarget(), roundSweepingInto(flyingTarget(), w));
    ASSERT_EQ(r.rounds.size(), 1U);
    ASSERT_EQ(r.rounds[0].motion, ProjectileMotion::k_attached) << "setup: the round must attach";
    EXPECT_FALSE(r.rounds[0].struck_agent.has_value());
}

TEST(StruckAgentTest, BouncingRoundLeavesItEmpty) {
    WeaponType const w = WeaponType::k_ball_launcher;
    ASSERT_EQ(weapon::behavior(w), weapon::ImpactBehavior::k_bouncy);
    ContactResult const r = resolveAgainst(flyingTarget(), roundSweepingInto(flyingTarget(), w));
    ASSERT_EQ(r.rounds.size(), 1U);
    EXPECT_FALSE(r.rounds[0].should_despawn) << "setup: the round must bounce";
    EXPECT_FALSE(r.rounds[0].struck_agent.has_value());
}

TEST(StruckAgentTest, NoContactClearsAStaleValue) {
    PlayerState const t = flyingTarget();
    ProjectileState far = roundSweepingInto(t, k_disc);
    far.prev_position = pointAt(-6000.0, 4000.0, 1000.0);
    far.position = pointAt(-5000.0, 4000.0, 1000.0);
    far.struck_agent = 42;
    ContactResult const r = resolveAgainst(t, far);
    ASSERT_EQ(r.rounds.size(), 1U);
    EXPECT_TRUE(r.damage.empty());
    EXPECT_FALSE(r.rounds[0].struck_agent.has_value());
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
    w.constraint = freeHeading();
    w.agents = {agentAt(k_shooter, suit::SuitType::k_medium, -7000.0, 0.0, 0.0, true), target};
    w.projectiles = {round};
    w.projectiles[0].spawn_timestamp = w.tick - 20 * k_physics_tick_ns * ns;
    return w;
}

// A disc a short way in front of `target`'s chest, flying +x into it.
ProjectileState discToward(PlayerState const& target, WeaponType w) {
    ProjectileState p = roundSweepingInto(target, w);
    p.position = pointAt(toMillimetersF64(target.body.position.x) - 800.0,
                         toMillimetersF64(target.body.position.y),
                         toMillimetersF64(target.body.position.z) + chestMm(target.suit_type));
    p.prev_position = p.position;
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
    t.grapple.target = GrappleTargetKind::k_world;
    t.grapple.anchor = pointAt(0.0, 0.0, 0.0);
    t.grapple.rest_length_mm = 10'000;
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
    p.position = pointAt(beside, 0.0, 300.0);
    p.prev_position = p.position;
    p.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -launchSpeed(k_disc)};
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
        scene.projectiles[0].spawn_timestamp = scene.tick;  // fresh: a short-lived round lives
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
    t.vitals.armor = 1;
    Outcome const r = runUntilBlast(sceneWith(t, discToward(t, k_disc)), map);
    ASSERT_EQ(r.events.deaths.size(), 1U);
    EXPECT_EQ(r.events.deaths[0].victim, k_target);
    EXPECT_EQ(r.events.deaths[0].killer, k_shooter);
    EXPECT_TRUE(r.events.deaths[0].midair);
}

TEST(MidairEventTest, KillOfAGroundedTargetIsNotAMidairDeath) {
    GameMap const map = flatFloor();
    PlayerState t = agentAt(k_target, suit::SuitType::k_light, 0.0, 0.0, 0.0, true);
    t.vitals.armor = 1;
    Outcome const r = runUntilBlast(sceneWith(t, discToward(t, k_disc)), map);
    ASSERT_EQ(r.events.deaths.size(), 1U);
    EXPECT_FALSE(r.events.deaths[0].midair);
}

TEST(MidairEventTest, EventsOutDoesNotChangeTheStep) {
    GameMap const map = flatFloor();
    PlayerState const t = agentAt(k_target, suit::SuitType::k_light, 0.0, 0.0, 4000.0, false);
    WorldState const w0 = sceneWith(t, discToward(t, k_disc));
    WorldStepEvents e;
    WorldState const with = stepOnce(w0, map, &e);
    WorldState const without = stepOnce(w0, map, nullptr);
    ASSERT_EQ(with.agents.size(), without.agents.size());
    for (std::size_t i = 0; i < with.agents.size(); ++i) {
        EXPECT_EQ(with.agents[i].vitals.armor, without.agents[i].vitals.armor);
        EXPECT_EQ(toMillimeters(with.agents[i].body.position.z - without.agents[i].body.position.z),
                  0);
        EXPECT_EQ(with.agents[i].body.grounded, without.agents[i].body.grounded);
    }
    EXPECT_EQ(with.projectiles.size(), without.projectiles.size());
}

}  // namespace
}  // namespace unbound
