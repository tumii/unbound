#include "src/unbound/rules/match_stats.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/rules/stats.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/match.hpp"
#include "unbound/state/match_stats.hpp"
#include "unbound/state/world.hpp"

// foldMatchStatsStep over hand-built world steps, the row fold, the resets and the summary rows,
// from the header's rules. Agents 1 and 3 are team 1, 2 and 4 team 2; flag 0 is team 1's, flag 1
// team 2's; agents stand far from both flags unless a test moves them.
namespace unbound {
namespace {

using weapon::WeaponType;

constexpr std::int64_t k_step_ns = 10'000'000;
constexpr std::int64_t k_far_mm = 10'000'000;
constexpr std::int64_t k_enemy_flag_x = 1'000'000;

std::int64_t radiusMm() {
    return static_cast<std::int64_t>(k_near_flag_radius.numerical_value_in(mm));
}

Vec3Point<ExactLength> at(std::int64_t x, std::int64_t y, std::int64_t z = 0) {
    return {x * mm, y * mm, z * mm};
}

PlayerState agentAt(std::uint64_t id, Vec3Point<ExactLength> position) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.live.body.position = position;
    return p;
}

DamageEvent hit(std::uint64_t source, std::uint64_t target, std::int32_t amount,
                std::uint64_t projectile_id = 0) {
    DamageEvent e;
    e.source_owner = source;
    e.target_agent = target;
    e.amount = amount;
    e.projectile_id = projectile_id;
    return e;
}

DeathEvent death(std::uint64_t killer, std::uint64_t victim) {
    DeathEvent e;
    e.killer = killer;
    e.victim = victim;
    return e;
}

ProjectileState projectile(std::uint64_t id) {
    ProjectileState p;
    p.spawn.id = id;
    return p;
}

struct Sim {
    WorldState world;
    MatchState match;
    MatchStatsTracker tracker;

    Sim() {
        match.teams = {{1, 1}, {2, 2}, {3, 1}, {4, 2}};
        for (std::uint64_t id = 1; id <= 4; ++id) {
            world.agents.push_back(agentAt(id, at(0, k_far_mm + static_cast<std::int64_t>(id))));
        }
        FlagState own;
        own.spawn.team_id = 1;
        FlagState enemy;
        enemy.spawn.team_id = 2;
        enemy.spawn.stand = at(k_enemy_flag_x, 0);
        enemy.live.position = at(k_enemy_flag_x, 0);
        world.flags = {own, enemy};
        world.tick = tickFromNanos(1'000'000'000);
    }

    template <typename F>
    void stepTo(TickPoint tick, WorldStepEvents const& events, F&& change) {
        WorldState after = world;
        after.tick = tick;
        change(after);
        foldMatchStatsStep(tracker, {world, after, events, match});
        world = std::move(after);
    }
    template <typename F>
    void step(WorldStepEvents const& events, F&& change) {
        stepTo(world.tick + k_step_ns * ns, events, std::forward<F>(change));
    }
    void step(WorldStepEvents const& events) {
        step(events, [](WorldState&) {});
    }

    PlayerState& agent(std::uint64_t id) {
        for (PlayerState& p : world.agents) {
            if (p.spawn.agent_id == id) return p;
        }
        world.agents.push_back(agentAt(id, at(0, k_far_mm)));
        return world.agents.back();
    }

    MatchStatsRow row(std::uint64_t id) const {
        auto const it = tracker.match.rows.find(id);
        return it == tracker.match.rows.end() ? MatchStatsRow{} : it->second;
    }

    void fire(std::uint64_t owner, std::uint64_t id, WeaponType weapon,
              Vec3Point<ExactLength> muzzle = {}) {
        WorldStepEvents events;
        FireEvent f;
        f.owner = owner;
        f.projectile_id = id;
        f.weapon = weapon;
        f.position = muzzle;
        events.fires = {f};
        step(events, [id](WorldState& after) { after.projectiles.push_back(projectile(id)); });
    }

    void damage(std::vector<DamageEvent> hits) {
        WorldStepEvents events;
        events.damage = std::move(hits);
        step(events);
    }

    void kill(std::uint64_t killer, std::uint64_t victim, std::vector<DamageEvent> hits = {},
              bool midair = false) {
        WorldStepEvents events;
        events.damage = std::move(hits);
        DeathEvent d = death(killer, victim);
        d.midair = midair;
        events.deaths = {d};
        step(events, [victim](WorldState& after) {
            std::erase_if(after.agents,
                          [victim](PlayerState const& p) { return p.spawn.agent_id == victim; });
        });
    }

    void respawn(std::uint64_t id) {
        step({}, [id](WorldState& after) { after.agents.push_back(agentAt(id, at(0, k_far_mm))); });
    }

    void flagEvent(FlagEventKind kind, std::uint64_t agent, std::size_t flag, FlagPhase phase,
                   std::uint64_t holder, Vec3<ExactSpeed> velocity = {}) {
        WorldStepEvents events;
        FlagEvent e;
        e.kind = kind;
        e.agent = agent;
        e.flag_team = world.flags[flag].spawn.team_id;
        e.agent_team = match.teams[agent];
        events.flags = {e};
        step(events, [&](WorldState& after) {
            after.flags[flag].live.phase = phase;
            after.flags[flag].live.holder = holder;
            for (PlayerState& p : after.agents) {
                if (p.spawn.agent_id == agent) p.live.body.velocity = velocity;
            }
        });
    }
    void grab(std::uint64_t agent, std::size_t flag, Vec3<ExactSpeed> velocity = {}) {
        flagEvent(FlagEventKind::k_grabbed, agent, flag, FlagPhase::k_carried, agent, velocity);
    }
    void drop(std::uint64_t agent, std::size_t flag) {
        flagEvent(FlagEventKind::k_dropped, agent, flag, FlagPhase::k_dropped, 0);
    }
    void capture(std::uint64_t agent, std::size_t flag) {
        flagEvent(FlagEventKind::k_captured, agent, flag, FlagPhase::k_home, 0);
    }
    void returnFlag(std::uint64_t agent, std::size_t flag) {
        flagEvent(FlagEventKind::k_returned, agent, flag, FlagPhase::k_home, 0);
    }
};

Vec3<ExactSpeed> speed(std::int64_t vx, std::int64_t vy) {
    return {vx * mm / s, vy * mm / s, 0 * mm / s};
}

// --- countsForAccuracy ------------------------------------------------------

TEST(CountsForAccuracyTest, EveryDamagingPayloadClassCounts) {
    EXPECT_TRUE(countsForAccuracy(WeaponType::k_disc_launcher_m));         // explosive
    EXPECT_TRUE(countsForAccuracy(WeaponType::k_shuriken_launcher_m));     // kinetic
    EXPECT_TRUE(countsForAccuracy(WeaponType::k_grenade_impact_impulse));  // impulse
    EXPECT_TRUE(countsForAccuracy(WeaponType::k_grenade_impact_shock));    // shock
}

TEST(CountsForAccuracyTest, EveryRoundFiringGunCountsWhateverItsPayload) {
    for (WeaponType const w :
         {WeaponType::k_pistol, WeaponType::k_shotgun, WeaponType::k_ball_launcher,
          WeaponType::k_chaingun_s, WeaponType::k_chaingun_m, WeaponType::k_chaingun_l,
          WeaponType::k_impaler_m, WeaponType::k_impaler_ex_m, WeaponType::k_grenade_launcher_m,
          WeaponType::k_mortar, WeaponType::k_railgun, WeaponType::k_grenade_bouncy_explosive,
          WeaponType::k_grenade_sticky_shock}) {
        EXPECT_TRUE(countsForAccuracy(w)) << static_cast<int>(w);
    }
}

TEST(CountsForAccuracyTest, NonDamagingPlacedAndRoundlessWeaponsDoNotCount) {
    for (WeaponType const w :
         {WeaponType::k_melee, WeaponType::k_grenade_impact_rubber,
          WeaponType::k_grenade_sticky_rubber, WeaponType::k_boom_blaster, WeaponType::k_grapple,
          WeaponType::k_flag_throw, WeaponType::k_marker, WeaponType::k_protector,
          WeaponType::k_mine_explosive, WeaponType::k_ground_mine_shock}) {
        EXPECT_FALSE(countsForAccuracy(w)) << static_cast<int>(w);
    }
}

// --- Fires and accuracy -------------------------------------------------------

TEST(FoldMatchStatsStepTest, AFireCountsFiredOnlyForAnEligibleWeapon) {
    Sim sim;
    sim.fire(1, 11, WeaponType::k_disc_launcher_m);
    sim.fire(1, 12, WeaponType::k_grapple);
    auto const acc = sim.row(1).accuracy;
    ASSERT_TRUE(acc.contains(WeaponType::k_disc_launcher_m));
    EXPECT_EQ(acc.at(WeaponType::k_disc_launcher_m).fired, 1);
    EXPECT_FALSE(acc.contains(WeaponType::k_grapple));
}

TEST(FoldMatchStatsStepTest, TwoDamageEventsOfOneRoundAreOneHit) {
    Sim sim;
    sim.fire(1, 11, WeaponType::k_disc_launcher_m);
    sim.damage({hit(1, 2, 30, 11), hit(1, 4, 10, 11)});
    sim.damage({hit(1, 2, 5, 11)});
    auto const acc = sim.row(1).accuracy.at(WeaponType::k_disc_launcher_m);
    EXPECT_EQ(acc.fired, 1);
    EXPECT_EQ(acc.hit, 1);
}

TEST(FoldMatchStatsStepTest, ARoundHittingATeammateOrItsOwnerIsNoHit) {
    Sim sim;
    sim.fire(1, 11, WeaponType::k_disc_launcher_m);
    sim.damage({hit(1, 3, 30, 11), hit(1, 1, 10, 11)});
    EXPECT_EQ(sim.row(1).accuracy.at(WeaponType::k_disc_launcher_m).hit, 0);
}

TEST(FoldMatchStatsStepTest, EveryShotgunPelletIsARoundOfItsOwn) {
    Sim sim;
    WorldStepEvents events;
    for (std::uint64_t id : {21u, 22u, 23u}) {
        FireEvent f;
        f.owner = 1;
        f.projectile_id = id;
        f.weapon = WeaponType::k_shotgun;
        events.fires.push_back(f);
    }
    sim.step(events, [](WorldState& after) {
        for (std::uint64_t id : {21u, 22u, 23u}) after.projectiles.push_back(projectile(id));
    });
    sim.damage({hit(1, 2, 5, 21), hit(1, 2, 5, 22)});
    WeaponAccuracy const acc = sim.row(1).accuracy.at(WeaponType::k_shotgun);
    EXPECT_EQ(acc.fired, 3);
    EXPECT_EQ(acc.hit, 2);
}

TEST(FoldMatchStatsStepTest, ARoundThatLeftTheWorldIsForgotten) {
    Sim sim;
    sim.fire(1, 11, WeaponType::k_disc_launcher_m);
    sim.step({}, [](WorldState& after) { after.projectiles.clear(); });
    sim.damage({hit(1, 2, 30, 11)});
    EXPECT_EQ(sim.row(1).accuracy.at(WeaponType::k_disc_launcher_m).hit, 0);
}

// --- Assists ------------------------------------------------------------------

TEST(FoldMatchStatsStepTest, AnEnemyDamagerOtherThanTheKillerAssists) {
    Sim sim;
    sim.damage({hit(1, 2, 30)});
    sim.kill(3, 2);
    EXPECT_EQ(sim.row(1).assists, 1);
    EXPECT_EQ(sim.row(3).assists, 0);
}

TEST(FoldMatchStatsStepTest, DamageInAnEarlierLifeGivesNoAssist) {
    Sim sim;
    sim.damage({hit(1, 2, 30)});
    sim.kill(1, 2);
    sim.respawn(2);
    sim.kill(3, 2);
    EXPECT_EQ(sim.row(1).assists, 0);
}

TEST(FoldMatchStatsStepTest, ASelfKillCreditsEveryDamager) {
    Sim sim;
    sim.damage({hit(1, 2, 30), hit(3, 2, 10)});
    sim.kill(2, 2);
    EXPECT_EQ(sim.row(1).assists, 1);
    EXPECT_EQ(sim.row(3).assists, 1);
}

TEST(FoldMatchStatsStepTest, ATeammatesDamageNeverMakesAnAssist) {
    Sim sim;
    sim.damage({hit(4, 2, 30)});
    sim.kill(1, 2);
    EXPECT_EQ(sim.row(4).assists, 0);
}

// --- Carrier kills and assists ---------------------------------------------------

TEST(FoldMatchStatsStepTest, KillingAVictimThatCarriedAFlagThisLifeIsACarrierKill) {
    Sim sim;
    sim.grab(2, 0);
    sim.drop(2, 0);  // thrown or dropped to a teammate: still carried this life
    sim.grab(4, 0);
    sim.kill(1, 2);
    EXPECT_EQ(sim.row(1).carrier_kills, 1);
}

TEST(FoldMatchStatsStepTest, DamageWhileCarryingMakesACarrierAssist) {
    Sim sim;
    sim.grab(2, 0);
    sim.damage({hit(3, 2, 20)});
    sim.kill(1, 2);
    EXPECT_EQ(sim.row(3).carrier_assists, 1);
    EXPECT_EQ(sim.row(1).carrier_assists, 0);
}

TEST(FoldMatchStatsStepTest, DamageBeforeTheGrabMakesNoCarrierAssist) {
    Sim sim;
    sim.damage({hit(3, 2, 20)});
    sim.grab(2, 0);
    sim.kill(1, 2);
    EXPECT_EQ(sim.row(3).carrier_assists, 0);
    EXPECT_EQ(sim.row(3).assists, 1);
}

// --- Flags ----------------------------------------------------------------------

TEST(FoldMatchStatsStepTest, AStandGrabCountsAGrabAndItsSpeedInBothHighlights) {
    Sim sim;
    sim.grab(1, 1, speed(3000, 4000));
    MatchStatsRow const r = sim.row(1);
    EXPECT_EQ(r.grabs, 1);
    ASSERT_TRUE(r.fastest_grab.set);
    ASSERT_TRUE(r.slowest_grab.set);
    EXPECT_EQ(r.fastest_grab.value, 5000);
    EXPECT_EQ(r.slowest_grab.value, 5000);
    EXPECT_EQ(r.fastest_grab.tick, sim.world.tick);
}

TEST(FoldMatchStatsStepTest, FasterAndSlowerGrabsMoveTheirOwnHighlightOnly) {
    Sim sim;
    sim.grab(1, 1, speed(4000, 0));
    sim.capture(1, 1);
    sim.grab(1, 1, speed(8000, 0));
    sim.capture(1, 1);
    sim.grab(1, 1, speed(2000, 0));
    MatchStatsRow const r = sim.row(1);
    EXPECT_EQ(r.grabs, 3);
    EXPECT_EQ(r.fastest_grab.value, 8000);
    EXPECT_EQ(r.slowest_grab.value, 2000);
}

TEST(FoldMatchStatsStepTest, ARelayedCaptureConvertsForTheCapturerAndAssistsTheFirstCarrier) {
    Sim sim;
    sim.grab(1, 1);
    TickPoint const grabbed = sim.world.tick;
    sim.drop(1, 1);
    sim.grab(3, 1);
    sim.capture(3, 1);
    MatchStatsRow const capturer = sim.row(3);
    ASSERT_TRUE(capturer.quickest_conversion.set);
    EXPECT_EQ(capturer.quickest_conversion.value, toNanos(sim.world.tick) - toNanos(grabbed));
    EXPECT_EQ(capturer.longest_conversion, capturer.quickest_conversion);
    EXPECT_EQ(capturer.capture_assists, 0);
    EXPECT_EQ(sim.row(1).capture_assists, 1);
    EXPECT_FALSE(sim.row(1).quickest_conversion.set);
}

TEST(FoldMatchStatsStepTest, AGrabOfADroppedFlagAddsNoGrab) {
    Sim sim;
    sim.grab(1, 1);
    sim.drop(1, 1);
    sim.grab(3, 1);
    EXPECT_EQ(sim.row(3).grabs, 0);
    EXPECT_FALSE(sim.row(3).fastest_grab.set);
}

TEST(FoldMatchStatsStepTest, AReturnClearsTheRunSoALaterCaptureIsNoConversion) {
    Sim sim;
    sim.grab(1, 1);
    sim.drop(1, 1);
    sim.returnFlag(2, 1);
    // Lying in the field again without a stand grab in between.
    sim.step({}, [](WorldState& after) { after.flags[1].live.phase = FlagPhase::k_dropped; });
    sim.grab(3, 1);
    sim.capture(3, 1);
    EXPECT_FALSE(sim.row(3).quickest_conversion.set);
    EXPECT_EQ(sim.row(1).capture_assists, 0);
}

// --- Spotting -------------------------------------------------------------------

DeployableState marker(std::uint64_t id, std::uint64_t owner, std::uint64_t marked) {
    DeployableState d;
    d.spawn.id = id;
    d.spawn.owner = owner;
    d.spawn.kind = DeployableKind::k_marker_turret;
    d.live.marked_agent = marked;
    return d;
}

void markBy(Sim& sim, std::vector<DeployableState> markers) {
    sim.step({}, [&](WorldState& after) { after.deployables = markers; });
}

TEST(FoldMatchStatsStepTest, AMarkedEnemyGrabbingTheSpottersFlagCountsOnce) {
    Sim sim;
    markBy(sim, {marker(1, 2, 1), marker(2, 2, 1)});
    sim.grab(1, 1);
    EXPECT_EQ(sim.row(2).spotted_carriers, 1);
}

TEST(FoldMatchStatsStepTest, ASecondGrabInTheSameLifeIsNotSpottedAgain) {
    Sim sim;
    markBy(sim, {marker(1, 2, 1)});
    sim.grab(1, 1);
    sim.capture(1, 1);
    sim.grab(1, 1);
    EXPECT_EQ(sim.row(2).spotted_carriers, 1);
}

TEST(FoldMatchStatsStepTest, ANewLifeIsSpottedAgain) {
    Sim sim;
    markBy(sim, {marker(1, 2, 1)});
    sim.grab(1, 1);
    sim.capture(1, 1);
    markBy(sim, {});
    sim.kill(4, 1);
    sim.respawn(1);
    markBy(sim, {marker(1, 2, 1)});
    sim.grab(1, 1);
    EXPECT_EQ(sim.row(2).spotted_carriers, 2);
}

TEST(FoldMatchStatsStepTest, AMarkerOnAnAllyCreditsNothing) {
    Sim sim;
    markBy(sim, {marker(1, 3, 1)});
    sim.grab(1, 1);
    EXPECT_EQ(sim.row(3).spotted_carriers, 0);
}

void laserBy(Sim& sim, std::uint64_t spotter, std::optional<std::uint64_t> target) {
    sim.step({}, [&](WorldState& after) {
        for (PlayerState& p : after.agents) {
            if (p.spawn.agent_id == spotter) p.live.look.laser_mark = target;
        }
    });
}

TEST(FoldMatchStatsStepTest, ALaserMarkedEnemyGrabbingTheSpottersFlagCountsOnceInBothTables) {
    Sim sim;
    laserBy(sim, 2, 1);
    sim.grab(1, 1);
    EXPECT_EQ(sim.row(2).spotted_carriers, 1);
    EXPECT_EQ(sim.tracker.map.rows.at(2).spotted_carriers, 1);
}

TEST(FoldMatchStatsStepTest, ALaserMarkClearedBeforeTheGrabStillCreditsForTheLife) {
    Sim sim;
    laserBy(sim, 2, 1);
    laserBy(sim, 2, std::nullopt);
    sim.step({});
    sim.grab(1, 1);
    EXPECT_EQ(sim.row(2).spotted_carriers, 1);
}

TEST(FoldMatchStatsStepTest, ALaserMarkOnATeammateCreditsNothing) {
    Sim sim;
    laserBy(sim, 3, 1);
    sim.grab(1, 1);
    EXPECT_EQ(sim.row(3).spotted_carriers, 0);
}

TEST(FoldMatchStatsStepTest, ALaserMarkedEnemyGrabbingAThirdTeamsFlagCreditsNothing) {
    Sim sim;
    sim.match.teams[5] = 3;
    sim.agent(5);
    FlagState third;
    third.spawn.team_id = 3;
    third.live.position = at(-k_enemy_flag_x, 0);
    third.spawn.stand = third.live.position;
    sim.world.flags.push_back(third);
    laserBy(sim, 2, 1);  // team 2 marks team 1's agent, who grabs team 3's flag
    sim.grab(1, 2);
    EXPECT_EQ(sim.row(1).grabs, 1);
    EXPECT_EQ(sim.row(2).spotted_carriers, 0);
}

TEST(FoldMatchStatsStepTest, ATurretAndALaserMarkByOneAgentCreditOnce) {
    Sim sim;
    markBy(sim, {marker(1, 2, 1)});
    laserBy(sim, 2, 1);
    sim.grab(1, 1);
    EXPECT_EQ(sim.row(2).spotted_carriers, 1);
}

TEST(FoldMatchStatsStepTest, ASecondGrabInTheSameLaserMarkedLifeIsNotSpottedAgain) {
    Sim sim;
    laserBy(sim, 2, 1);
    sim.grab(1, 1);
    sim.capture(1, 1);
    sim.grab(1, 1);
    EXPECT_EQ(sim.row(2).spotted_carriers, 1);
}

TEST(FoldMatchStatsStepTest, ALaserMarkDoesNotOutliveTheMarkedLife) {
    Sim sim;
    laserBy(sim, 2, 1);
    laserBy(sim, 2, std::nullopt);
    sim.kill(4, 1);
    sim.respawn(1);
    sim.grab(1, 1);
    EXPECT_EQ(sim.row(1).grabs, 1);
    EXPECT_EQ(sim.row(2).spotted_carriers, 0);
}

// --- Role kills and damage ----------------------------------------------------------

TEST(FoldMatchStatsStepTest, AKillJustInsideTheRadiusOfAFlagCountsAndJustOutsideDoesNot) {
    std::int64_t const r = radiusMm();
    for (bool const inside : {true, false}) {
        std::int64_t const off = inside ? r - 1 : r + 1;
        Sim sim;
        sim.agent(2).live.body.position = at(k_enemy_flag_x + off, 0);  // near team 2's flag
        sim.agent(3).live.body.position = at(0, off);                   // near team 1's flag
        sim.kill(1, 2);
        sim.kill(4, 3);
        EXPECT_EQ(sim.row(1).kills_near_enemy_flag, inside ? 1 : 0) << inside;
        EXPECT_EQ(sim.row(1).kills_near_own_flag, 0);
        EXPECT_EQ(sim.row(4).kills_near_own_flag, 0);
        EXPECT_EQ(sim.row(4).kills_near_enemy_flag, inside ? 1 : 0) << inside;
    }
}

TEST(FoldMatchStatsStepTest, AKillNearTheKillersOwnFlagCountsAsDefense) {
    Sim sim;
    sim.agent(2).live.body.position = at(0, radiusMm() - 1);
    sim.kill(1, 2);
    EXPECT_EQ(sim.row(1).kills_near_own_flag, 1);
    EXPECT_EQ(sim.row(1).kills_near_enemy_flag, 0);
}

TEST(FoldMatchStatsStepTest, TheNearFlagTestFollowsACarriedFlag) {
    Sim sim;
    sim.grab(3, 1);
    sim.step({}, [](WorldState& after) { after.flags[1].live.position = at(0, k_far_mm + 2); });
    sim.kill(1, 2);  // victim 2 stands beside the carried team-2 flag
    EXPECT_EQ(sim.row(1).kills_near_enemy_flag, 1);
}

TEST(FoldMatchStatsStepTest, RoleDamageIsCreditedByWhereTheTargetStands) {
    Sim sim;
    sim.agent(2).live.body.position = at(k_enemy_flag_x, 1);
    sim.agent(4).live.body.position = at(0, 1);
    sim.damage({hit(1, 2, 30), hit(1, 4, 7)});
    EXPECT_EQ(sim.row(1).damage_on_defense, 30);
    EXPECT_EQ(sim.row(1).damage_on_offense, 7);
}

TEST(FoldMatchStatsStepTest, AKillExactlyAGrabWindowAfterAStandGrabCountsAndOneTickLaterNot) {
    for (std::int64_t const extra : {std::int64_t{0}, k_step_ns}) {
        Sim sim;
        sim.grab(1, 1);
        TickPoint const grabbed = sim.world.tick;
        WorldStepEvents events;
        events.deaths = {death(3, 2), death(4, 3)};
        sim.stepTo(grabbed + k_grab_window + extra * ns, events, [](WorldState&) {});
        EXPECT_EQ(sim.row(3).kills_after_own_grab, extra == 0 ? 1 : 0) << extra;
        EXPECT_EQ(sim.row(4).kills_after_enemy_grab, extra == 0 ? 1 : 0) << extra;
    }
}

TEST(FoldMatchStatsStepTest, DamageWithinTheWindowSumsAndAtTheWindowDoesNot) {
    for (std::int64_t const late : {-k_step_ns, std::int64_t{0}}) {
        Sim sim;
        sim.damage({hit(1, 2, 10)});
        TickPoint const first = sim.world.tick;
        WorldStepEvents events;
        events.damage = {hit(1, 2, 20)};
        sim.stepTo(first + k_damage_window + late * ns, events, [](WorldState&) {});
        StatHighlight const best = sim.row(1).best_damage_window;
        ASSERT_TRUE(best.set);
        EXPECT_EQ(best.value, late < 0 ? 30 : 20) << late;
        EXPECT_EQ(best.other_agent, 0u);
    }
}

// --- Midair -------------------------------------------------------------------

TEST(FoldMatchStatsStepTest, AMidairHitMeasuresFromTheMuzzleToTheImpact) {
    Sim sim;
    sim.fire(1, 11, WeaponType::k_disc_launcher_m, at(1000, 0));
    DamageEvent e = hit(1, 2, 30, 11);
    e.midair = true;
    e.position = at(4000, 4000);
    sim.damage({e});
    StatHighlight const h = sim.row(1).longest_midair_hit;
    ASSERT_TRUE(h.set);
    EXPECT_EQ(h.value, 5000);
    EXPECT_EQ(h.other_agent, 2u);
}

TEST(FoldMatchStatsStepTest, AMidairKillUsesTheAttributedLastDamageEventOfTheTick) {
    Sim sim;
    sim.fire(1, 11, WeaponType::k_disc_launcher_m, at(0, 0));
    DamageEvent direct = hit(1, 2, 30, 11);
    direct.position = at(6000, 8000);
    DamageEvent blast = hit(1, 2, 30, 11);
    blast.position = at(3000, 4000);
    sim.kill(1, 2, {direct, blast}, /*midair=*/true);
    StatHighlight const h = sim.row(1).longest_midair_kill;
    ASSERT_TRUE(h.set);
    EXPECT_EQ(h.value, 5000);
    EXPECT_EQ(h.other_agent, 2u);
}

// --- Both tables -------------------------------------------------------------------

TEST(FoldMatchStatsStepTest, BothTablesReceiveTheSameRowsAndTheBaseIsFoldStepStats) {
    Sim sim;
    StatsTable direct;
    sim.fire(1, 11, WeaponType::k_disc_launcher_m);
    sim.grab(1, 1, speed(5000, 0));
    WorldStepEvents events;
    events.damage = {hit(1, 2, 30, 11), hit(3, 4, 12)};
    events.deaths = {death(1, 2)};
    sim.step(events, [](WorldState& after) {
        std::erase_if(after.agents, [](PlayerState const& p) { return p.spawn.agent_id == 2; });
    });
    foldStepStats(direct, events, sim.world.agents);
    EXPECT_EQ(sim.tracker.match.rows, sim.tracker.map.rows);
    for (std::uint64_t id : {1u, 2u, 3u, 4u}) {
        PlayerStats const& got = sim.tracker.match.base.at(id);
        EXPECT_EQ(got.damage_dealt, direct[id].damage_dealt) << id;
        EXPECT_EQ(got.damage_taken, direct[id].damage_taken) << id;
        EXPECT_EQ(got.kills, direct[id].kills) << id;
        EXPECT_EQ(got.deaths, direct[id].deaths) << id;
        EXPECT_EQ(sim.tracker.map.base.at(id).kills, got.kills) << id;
    }
}

// --- foldMatchStatsRow ------------------------------------------------------------

StatHighlight highlight(std::int64_t value, std::int64_t tick_ns = 0) {
    return StatHighlight{value, tickFromNanos(tick_ns), 0, true};
}

TEST(FoldMatchStatsRowTest, CountsAndAccuracyAdd) {
    MatchStatsRow into;
    into.assists = 2;
    into.grabs = 1;
    into.accuracy[WeaponType::k_chaingun_m] = {10, 4};
    MatchStatsRow from;
    from.assists = 3;
    from.kills_after_enemy_grab = 1;
    from.accuracy[WeaponType::k_chaingun_m] = {5, 1};
    from.accuracy[WeaponType::k_disc_launcher_m] = {2, 2};
    foldMatchStatsRow(into, from);
    EXPECT_EQ(into.assists, 5);
    EXPECT_EQ(into.grabs, 1);
    EXPECT_EQ(into.kills_after_enemy_grab, 1);
    EXPECT_EQ(into.accuracy.at(WeaponType::k_chaingun_m), (WeaponAccuracy{15, 5}));
    EXPECT_EQ(into.accuracy.at(WeaponType::k_disc_launcher_m), (WeaponAccuracy{2, 2}));
}

TEST(FoldMatchStatsRowTest, LargerIsBetterHighlightsKeepTheLarger) {
    MatchStatsRow into;
    into.fastest_grab = highlight(10);
    into.longest_midair_kill = highlight(50);
    MatchStatsRow from;
    from.fastest_grab = highlight(20);
    from.longest_midair_kill = highlight(40);
    foldMatchStatsRow(into, from);
    EXPECT_EQ(into.fastest_grab.value, 20);
    EXPECT_EQ(into.longest_midair_kill.value, 50);
}

TEST(FoldMatchStatsRowTest, SmallerIsBetterHighlightsKeepTheSmaller) {
    MatchStatsRow into;
    into.slowest_grab = highlight(10);
    into.quickest_conversion = highlight(50);
    MatchStatsRow from;
    from.slowest_grab = highlight(20);
    from.quickest_conversion = highlight(40);
    foldMatchStatsRow(into, from);
    EXPECT_EQ(into.slowest_grab.value, 10);
    EXPECT_EQ(into.quickest_conversion.value, 40);
}

TEST(FoldMatchStatsRowTest, AnUnsetHighlightNeverWins) {
    MatchStatsRow into;
    into.quickest_conversion = highlight(50);
    MatchStatsRow from;
    from.best_damage_window = highlight(7);
    foldMatchStatsRow(into, from);
    EXPECT_EQ(into.quickest_conversion.value, 50);
    EXPECT_TRUE(into.best_damage_window.set);
    EXPECT_EQ(into.best_damage_window.value, 7);
}

TEST(FoldMatchStatsRowTest, AnEqualHighlightKeepsInto) {
    MatchStatsRow into;
    into.longest_conversion = highlight(30, 100);
    MatchStatsRow from;
    from.longest_conversion = highlight(30, 200);
    foldMatchStatsRow(into, from);
    EXPECT_EQ(into.longest_conversion.tick, tickFromNanos(100));
}

// --- Resets -------------------------------------------------------------------------

TEST(MatchStatsResetTest, ResettingATableEmptiesBaseAndRows) {
    MatchStatsTable table;
    table.base[1].kills = 2;
    table.rows[1].assists = 1;
    resetMatchStatsTable(table);
    EXPECT_TRUE(table.base.empty());
    EXPECT_TRUE(table.rows.empty());
}

TEST(MatchStatsResetTest, ClearingWindowsEmptiesLivesAndKeepsRoundsAndRuns) {
    StatsMemory memory;
    memory.rounds[11] = RoundOrigin{};
    memory.lives[1] = LifeRecord{};
    memory.flag_runs.resize(2);
    memory.last_grab_by_team[1] = tickFromNanos(5);
    memory.last_grab_of_team[2] = tickFromNanos(5);
    memory.damage_windows[1].push_back(DamageSample{tickFromNanos(5), 10});
    clearStatsLivesAndWindows(memory);
    EXPECT_TRUE(memory.damage_windows.empty() || memory.damage_windows.begin()->second.empty());
    for (auto const& t : memory.last_grab_by_team) EXPECT_FALSE(t.has_value());
    for (auto const& t : memory.last_grab_of_team) EXPECT_FALSE(t.has_value());
    EXPECT_EQ(memory.rounds.size(), 1u);
    EXPECT_TRUE(memory.lives.empty());
    EXPECT_EQ(memory.flag_runs.size(), 2u);
}

// --- buildSummaryRows --------------------------------------------------------------

TEST(BuildSummaryRowsTest, PresentRowsComeFirstThenByAgentId) {
    MatchStatsTable table;
    table.base[5].kills = 1;
    table.rows[2].assists = 1;
    table.base[9];
    std::map<std::uint64_t, RowIdentity> const ids{
        {2, {"two", 1, false}}, {5, {"five", 2, true}}, {9, {"nine", 1, true}}};
    std::vector<SummaryRow> const rows = buildSummaryRows(table, 10, ids);
    ASSERT_EQ(rows.size(), 3u);
    EXPECT_EQ(rows[0].agent_id, 5u);
    EXPECT_EQ(rows[1].agent_id, 9u);
    EXPECT_EQ(rows[2].agent_id, 2u);
    EXPECT_EQ(rows[0].name, "five");
    EXPECT_EQ(rows[0].team_id, 2);
    EXPECT_FALSE(rows[2].present);
}

TEST(BuildSummaryRowsTest, ABaseOnlyOrStatsOnlyIdReadsDefaultsForTheMissingHalf) {
    MatchStatsTable table;
    table.base[1].kills = 3;
    table.rows[2].assists = 4;
    std::vector<SummaryRow> const rows = buildSummaryRows(table, 10, {});
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_EQ(rows[0].base.kills, 3);
    EXPECT_EQ(rows[0].stats, MatchStatsRow{});
    EXPECT_EQ(rows[1].base.kills, 0);
    EXPECT_EQ(rows[1].stats.assists, 4);
    EXPECT_EQ(rows[1].name, RowIdentity{}.name);
    EXPECT_EQ(rows[1].present, RowIdentity{}.present);
}

TEST(BuildSummaryRowsTest, RowsPastTheCapAreDroppedFromTheEnd) {
    MatchStatsTable table;
    for (std::uint64_t id = 1; id <= 5; ++id) table.base[id];
    std::vector<SummaryRow> const rows = buildSummaryRows(table, 3, {});
    ASSERT_EQ(rows.size(), 3u);
    EXPECT_EQ(rows.back().agent_id, 3u);
}

TEST(CountsForAccuracyTest, TheWristCrossbowsCount) {
    EXPECT_TRUE(countsForAccuracy(weapon::WeaponType::k_wrist_crossbow));
    EXPECT_TRUE(countsForAccuracy(weapon::WeaponType::k_wrist_crossbow_ex));
}

}  // namespace
}  // namespace unbound
