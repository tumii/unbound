/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/match_stats.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/rules/grab_timing.hpp"
#include "src/unbound/rules/role_points.hpp"
#include "src/unbound/rules/speed_class.hpp"
#include "src/unbound/rules/spotting.hpp"
#include "src/unbound/rules/stats.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/player_role.hpp"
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
    std::map<std::uint64_t, PlayerRole> roles;  // passed while roles_on
    bool roles_on = false;
    std::vector<Spot> spots;                                         // passed to the next step only
    std::vector<FlagDenial> denials;                                 // passed to the next step only
    std::map<std::uint64_t, TickPoint> const* grab_calls = nullptr;  // passed to every step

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
        std::vector<Spot> const step_spots = std::move(spots);
        spots.clear();
        std::vector<FlagDenial> const step_denials = std::move(denials);
        denials.clear();
        foldMatchStatsStep(tracker, {world, after, events, match, roles_on ? &roles : nullptr,
                                     step_spots, step_denials, grab_calls});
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
          WeaponType::k_impaler_m, WeaponType::k_imploder_m, WeaponType::k_grenade_launcher_m,
          WeaponType::k_mortar, WeaponType::k_railgun, WeaponType::k_grenade_bouncy_explosive,
          WeaponType::k_grenade_sticky_shock}) {
        EXPECT_TRUE(countsForAccuracy(w)) << static_cast<int>(w);
    }
}

TEST(CountsForAccuracyTest, NonDamagingPlacedAndRoundlessWeaponsDoNotCount) {
    for (WeaponType const w :
         {WeaponType::k_sword, WeaponType::k_grenade_impact_rubber,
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

TEST(FoldMatchStatsStepTest, KillingAVictimThatHeldAFlagWithinTheCarrierWindowIsACarrierKill) {
    Sim sim;
    sim.grab(2, 0);
    sim.drop(2, 0);  // dropped to a teammate a step ago: still a carrier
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

// --- Passes (step 4d) ----------------------------------------------------------------

// Agents 5 and 6 are on team 0. Flag 1 is team 2's.
struct PassSim : Sim {
    PassSim() {
        match.teams[5] = 0;
        match.teams[6] = 0;
        agent(5);
        agent(6);
    }
    void flagStep(FlagEventKind kind, std::uint64_t who, std::size_t flag, FlagEventOrigin origin,
                  std::uint32_t launches) {
        WorldStepEvents events;
        FlagEvent e;
        e.kind = kind;
        e.agent = who;
        e.flag_team = world.flags[flag].spawn.team_id;
        e.agent_team = match.teams[who];
        e.origin = origin;
        events.flags = {e};
        step(events, [&](WorldState& after) { after.flags[flag].live.launches = launches; });
    }
    TickPoint throwFlag(std::uint64_t who, std::size_t flag, std::uint32_t launches) {
        flagStep(FlagEventKind::k_thrown, who, flag, FlagEventOrigin::k_none, launches);
        return world.tick;
    }
    void airCatch(std::uint64_t who, std::size_t flag, std::uint32_t launches) {
        flagStep(FlagEventKind::k_grabbed, who, flag, FlagEventOrigin::k_air, launches);
    }
    void idle(int steps) {
        for (int i = 0; i < steps; ++i) step({});
    }
};

std::int64_t hangNs(TickPoint thrown, TickPoint caught) {
    return toNanos(caught) - toNanos(thrown);
}

TEST(FoldMatchStatsPassTest, ATeammatesAirCatchOfTheSameFlightIsThePassersLongestPass) {
    PassSim sim;
    TickPoint const thrown = sim.throwFlag(1, 1, 4);
    sim.idle(3);
    sim.airCatch(3, 1, 4);
    StatHighlight const p = sim.row(1).longest_pass;
    ASSERT_TRUE(p.set);
    EXPECT_EQ(p.value, hangNs(thrown, sim.world.tick));
    EXPECT_GT(p.value, 0);
    EXPECT_EQ(p.other_agent, 3u);
    EXPECT_EQ(p.tick, sim.world.tick);
    EXPECT_FALSE(sim.row(3).longest_pass.set);
}

TEST(FoldMatchStatsPassTest, AThrowAndCatchInOneStepIsAPassOfZeroHang) {
    PassSim sim;
    WorldStepEvents events;
    FlagEvent t;
    t.kind = FlagEventKind::k_thrown;
    t.agent = 1;
    t.flag_team = 2;
    FlagEvent c;
    c.kind = FlagEventKind::k_grabbed;
    c.agent = 3;
    c.flag_team = 2;
    c.origin = FlagEventOrigin::k_air;
    events.flags = {t, c};
    sim.step(events, [](WorldState& after) { after.flags[1].live.launches = 1; });
    StatHighlight const p = sim.row(1).longest_pass;
    ASSERT_TRUE(p.set);
    EXPECT_EQ(p.value, 0);
    EXPECT_EQ(p.other_agent, 3u);
    EXPECT_EQ(p.tick, sim.world.tick);
}

TEST(FoldMatchStatsPassTest, CatchingTheOwnThrowIsASelfPassOnATeam) {
    PassSim sim;
    TickPoint const thrown = sim.throwFlag(1, 1, 1);
    sim.idle(2);
    sim.airCatch(1, 1, 1);
    StatHighlight const p = sim.row(1).longest_pass;
    ASSERT_TRUE(p.set);
    EXPECT_EQ(p.value, hangNs(thrown, sim.world.tick));
    EXPECT_EQ(p.other_agent, 1u);
}

TEST(FoldMatchStatsPassTest, CatchingTheOwnThrowIsASelfPassOnTeamZero) {
    PassSim sim;
    TickPoint const thrown = sim.throwFlag(5, 1, 1);
    sim.idle(2);
    sim.airCatch(5, 1, 1);
    StatHighlight const p = sim.row(5).longest_pass;
    ASSERT_TRUE(p.set);
    EXPECT_EQ(p.value, hangNs(thrown, sim.world.tick));
    EXPECT_EQ(p.other_agent, 5u);
}

TEST(FoldMatchStatsPassTest, ASelfPassCountsAfterTheThrowerDiedAndRespawned) {
    PassSim sim;
    sim.throwFlag(1, 1, 1);
    sim.kill(2, 1);
    sim.respawn(1);
    sim.airCatch(1, 1, 1);
    EXPECT_TRUE(sim.row(1).longest_pass.set);
    EXPECT_EQ(sim.row(1).longest_pass.other_agent, 1u);
}

TEST(FoldMatchStatsPassTest, ATeammatesAirCatchOfTheirOwnTeamsFlagCounts) {
    // The rule reads only the thrower's and catcher's teams, not the flag's.
    PassSim sim;
    sim.throwFlag(1, 0, 1);
    sim.airCatch(3, 0, 1);
    EXPECT_TRUE(sim.row(1).longest_pass.set);
    EXPECT_EQ(sim.row(1).longest_pass.other_agent, 3u);
}

TEST(FoldMatchStatsPassTest, AnEnemyAirCatchIsNoPass) {
    PassSim sim;
    sim.throwFlag(1, 1, 1);
    sim.airCatch(2, 1, 1);
    EXPECT_FALSE(sim.row(1).longest_pass.set);
    EXPECT_FALSE(sim.row(2).longest_pass.set);
}

TEST(FoldMatchStatsPassTest, AnotherTeamZeroAgentsAirCatchIsNoPass) {
    PassSim sim;
    sim.throwFlag(5, 1, 1);
    sim.airCatch(6, 1, 1);
    EXPECT_FALSE(sim.row(5).longest_pass.set);
}

TEST(FoldMatchStatsPassTest, AGroundPickupIsNoPass) {
    PassSim sim;
    sim.throwFlag(1, 1, 1);
    sim.flagStep(FlagEventKind::k_grabbed, 3, 1, FlagEventOrigin::k_ground, 1);
    EXPECT_FALSE(sim.row(1).longest_pass.set);
}

TEST(FoldMatchStatsPassTest, ACatchOfALaterFlightIsNoPass) {
    PassSim sim;
    sim.throwFlag(1, 1, 1);
    sim.airCatch(3, 1, 2);
    EXPECT_FALSE(sim.row(1).longest_pass.set);
}

TEST(FoldMatchStatsPassTest, ADropBetweenThrowAndCatchClearsTheThrow) {
    PassSim sim;
    sim.throwFlag(1, 1, 1);
    sim.flagStep(FlagEventKind::k_dropped, 3, 1, FlagEventOrigin::k_none, 1);
    sim.airCatch(3, 1, 1);
    EXPECT_FALSE(sim.row(1).longest_pass.set);
}

TEST(FoldMatchStatsPassTest, AReturnBetweenThrowAndCatchClearsTheThrow) {
    PassSim sim;
    sim.throwFlag(1, 1, 1);
    sim.flagStep(FlagEventKind::k_returned, 2, 1, FlagEventOrigin::k_air, 1);
    sim.airCatch(3, 1, 1);
    EXPECT_FALSE(sim.row(1).longest_pass.set);
}

TEST(FoldMatchStatsPassTest, ACaptureBetweenThrowAndCatchClearsTheThrow) {
    PassSim sim;
    sim.throwFlag(1, 1, 1);
    sim.flagStep(FlagEventKind::k_captured, 3, 1, FlagEventOrigin::k_none, 1);
    sim.airCatch(3, 1, 1);
    EXPECT_FALSE(sim.row(1).longest_pass.set);
}

TEST(FoldMatchStatsPassTest, ANonPassGrabStillClearsTheThrow) {
    PassSim sim;
    sim.throwFlag(1, 1, 1);
    sim.airCatch(2, 1, 1);  // enemy: no pass, but a k_grabbed of the flag
    sim.airCatch(3, 1, 1);
    EXPECT_FALSE(sim.row(1).longest_pass.set);
}

TEST(FoldMatchStatsPassTest, AnEventOfAnotherFlagLeavesTheThrowStanding) {
    PassSim sim;
    sim.throwFlag(1, 1, 1);
    sim.flagStep(FlagEventKind::k_dropped, 2, 0, FlagEventOrigin::k_none, 0);
    sim.airCatch(3, 1, 1);
    EXPECT_TRUE(sim.row(1).longest_pass.set);
}

TEST(FoldMatchStatsPassTest, AShorterLaterPassKeepsTheLongerOne) {
    PassSim sim;
    TickPoint const thrown = sim.throwFlag(1, 1, 1);
    sim.idle(4);
    sim.airCatch(3, 1, 1);
    StatHighlight const longer = sim.row(1).longest_pass;
    ASSERT_EQ(longer.value, hangNs(thrown, sim.world.tick));
    sim.throwFlag(1, 1, 2);
    sim.airCatch(3, 1, 2);
    EXPECT_EQ(sim.row(1).longest_pass, longer);
}

TEST(FoldMatchStatsPassTest, ALongerLaterPassReplacesTheShorterOne) {
    PassSim sim;
    sim.throwFlag(1, 1, 1);
    sim.airCatch(3, 1, 1);
    StatHighlight const shorter = sim.row(1).longest_pass;
    ASSERT_TRUE(shorter.set);
    TickPoint const thrown = sim.throwFlag(1, 1, 2);
    sim.idle(4);
    sim.airCatch(1, 1, 2);
    StatHighlight const p = sim.row(1).longest_pass;
    EXPECT_GT(p.value, shorter.value);
    EXPECT_EQ(p.value, hangNs(thrown, sim.world.tick));
    EXPECT_EQ(p.other_agent, 1u);
    EXPECT_EQ(p.tick, sim.world.tick);
}

TEST(FoldMatchStatsPassTest, BothTablesRecordThePass) {
    PassSim sim;
    sim.throwFlag(1, 1, 1);
    sim.idle(1);
    sim.airCatch(3, 1, 1);
    ASSERT_TRUE(sim.tracker.match.rows.at(1).longest_pass.set);
    EXPECT_EQ(sim.tracker.map.rows.at(1).longest_pass, sim.tracker.match.rows.at(1).longest_pass);
}

TEST(FoldMatchStatsPassTest, ClearingLivesAndWindowsForgetsTheThrow) {
    PassSim sim;
    sim.throwFlag(1, 1, 1);
    clearStatsLivesAndWindows(sim.tracker.memory);
    sim.airCatch(3, 1, 1);
    EXPECT_FALSE(sim.row(1).longest_pass.set);
}

// --- foldMatchStatsStep rule 4e: denials ------------------------------------------------

FlagDenial denialBy(FlagDenialKind kind, std::uint64_t actor, std::uint64_t denied,
                    std::int64_t margin_ns) {
    FlagDenial d;
    d.kind = kind;
    d.actor = actor;
    d.denied = denied;
    d.flag_index = 1;
    d.flag_team = 2;
    d.margin = margin_ns * ns;
    return d;
}

void stepWithDenials(Sim& sim, std::vector<FlagDenial> denials) {
    sim.denials = std::move(denials);
    sim.step({});
}

TEST(FoldMatchStatsDenialTest, ADenialSetsTheActorsClosestFlagDenialInBothTables) {
    Sim sim;
    stepWithDenials(sim, {denialBy(FlagDenialKind::k_denial, 1, 2, 50'000'000)});
    for (MatchStatsTable const* table : {&sim.tracker.match, &sim.tracker.map}) {
        ASSERT_TRUE(table->rows.contains(1));
        StatHighlight const& h = table->rows.at(1).closest_flag_denial;
        EXPECT_TRUE(h.set);
        EXPECT_EQ(h.value, 50'000'000);
        EXPECT_EQ(h.tick, sim.world.tick);
        EXPECT_EQ(h.other_agent, 2u);
        EXPECT_FALSE(table->rows.at(1).closest_clutch_return.set);
    }
    EXPECT_FALSE(sim.row(2).closest_flag_denial.set);
}

TEST(FoldMatchStatsDenialTest, ALargerMarginKeepsASmallerReplacesAndAnEqualKeepsTheFirstTick) {
    Sim sim;
    stepWithDenials(sim, {denialBy(FlagDenialKind::k_denial, 1, 2, 100'000'000)});
    TickPoint const first = sim.world.tick;
    stepWithDenials(sim, {denialBy(FlagDenialKind::k_denial, 1, 4, 200'000'000)});
    EXPECT_EQ(sim.row(1).closest_flag_denial.value, 100'000'000);
    EXPECT_EQ(sim.row(1).closest_flag_denial.other_agent, 2u);
    stepWithDenials(sim, {denialBy(FlagDenialKind::k_denial, 1, 4, 100'000'000)});
    EXPECT_EQ(sim.row(1).closest_flag_denial.tick, first);
    EXPECT_EQ(sim.row(1).closest_flag_denial.other_agent, 2u);
    stepWithDenials(sim, {denialBy(FlagDenialKind::k_denial, 1, 4, 0)});
    EXPECT_EQ(sim.row(1).closest_flag_denial.value, 0);
    EXPECT_EQ(sim.row(1).closest_flag_denial.tick, sim.world.tick);
    EXPECT_EQ(sim.row(1).closest_flag_denial.other_agent, 4u);
}

TEST(FoldMatchStatsDenialTest, SeveralDenialsInOneStepFoldInOrder) {
    Sim sim;
    stepWithDenials(sim, {denialBy(FlagDenialKind::k_denial, 1, 2, 100'000'000),
                          denialBy(FlagDenialKind::k_denial, 1, 4, 100'000'000),
                          denialBy(FlagDenialKind::k_denial, 3, 2, 10'000'000)});
    EXPECT_EQ(sim.row(1).closest_flag_denial.other_agent, 2u);
    EXPECT_EQ(sim.row(3).closest_flag_denial.value, 10'000'000);
}

TEST(FoldMatchStatsDenialTest, AClutchReturnSetsClosestClutchReturnOnly) {
    Sim sim;
    stepWithDenials(sim, {denialBy(FlagDenialKind::k_clutch_return, 1, 2, 0)});
    MatchStatsRow const row = sim.row(1);
    EXPECT_TRUE(row.closest_clutch_return.set);
    EXPECT_EQ(row.closest_clutch_return.value, 0);
    EXPECT_EQ(row.closest_clutch_return.tick, sim.world.tick);
    EXPECT_EQ(row.closest_clutch_return.other_agent, 2u);
    EXPECT_FALSE(row.closest_flag_denial.set);
    EXPECT_EQ(sim.tracker.match.rows, sim.tracker.map.rows);
}

TEST(FoldMatchStatsDenialTest, ItAppliesWithRolesOnAndOff) {
    for (bool const roles_on : {false, true}) {
        Sim sim;
        sim.roles_on = roles_on;
        stepWithDenials(sim, {denialBy(FlagDenialKind::k_denial, 2, 1, 50'000'000)});
        EXPECT_TRUE(sim.row(2).closest_flag_denial.set) << roles_on;
    }
}

TEST(FoldMatchStatsDenialTest, AStepWithoutDenialsChangesNoDenialHighlight) {
    Sim sim;
    stepWithDenials(sim, {denialBy(FlagDenialKind::k_denial, 1, 2, 50'000'000)});
    MatchStatsRow const before = sim.row(1);
    sim.step({});
    EXPECT_EQ(sim.row(1).closest_flag_denial, before.closest_flag_denial);
    EXPECT_FALSE(sim.row(1).closest_clutch_return.set);
    for (std::uint64_t id : {2u, 3u, 4u}) {
        EXPECT_FALSE(sim.row(id).closest_flag_denial.set) << id;
        EXPECT_FALSE(sim.row(id).closest_clutch_return.set) << id;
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

TEST(FoldMatchStatsRowTest, BothDenialHighlightsKeepTheSmaller) {
    MatchStatsRow into;
    into.closest_flag_denial = highlight(50);
    into.closest_clutch_return = highlight(10);
    MatchStatsRow from;
    from.closest_flag_denial = highlight(0);
    from.closest_clutch_return = highlight(20);
    foldMatchStatsRow(into, from);
    EXPECT_EQ(into.closest_flag_denial.value, 0);
    EXPECT_EQ(into.closest_clutch_return.value, 10);
}

TEST(FoldMatchStatsRowTest, AnUnsetDenialHighlightNeverWins) {
    MatchStatsRow set_row;
    set_row.closest_flag_denial = highlight(30);
    set_row.closest_clutch_return = highlight(40);
    MatchStatsRow into = set_row;
    foldMatchStatsRow(into, MatchStatsRow{});
    EXPECT_EQ(into.closest_flag_denial, set_row.closest_flag_denial);
    EXPECT_EQ(into.closest_clutch_return, set_row.closest_clutch_return);
    MatchStatsRow empty;
    foldMatchStatsRow(empty, set_row);
    EXPECT_EQ(empty.closest_flag_denial, set_row.closest_flag_denial);
    EXPECT_EQ(empty.closest_clutch_return, set_row.closest_clutch_return);
}

TEST(FoldMatchStatsRowTest, AnEqualDenialHighlightKeepsInto) {
    MatchStatsRow into;
    into.closest_flag_denial = highlight(30, 100);
    into.closest_clutch_return = highlight(30, 100);
    MatchStatsRow from;
    from.closest_flag_denial = highlight(30, 200);
    from.closest_clutch_return = highlight(30, 200);
    foldMatchStatsRow(into, from);
    EXPECT_EQ(into.closest_flag_denial.tick, tickFromNanos(100));
    EXPECT_EQ(into.closest_clutch_return.tick, tickFromNanos(100));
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

TEST(FoldMatchStatsRowTest, LongestPassFoldsUnsetIntoSetSetIntoUnsetAndKeepsTheLarger) {
    MatchStatsRow set_row;
    set_row.longest_pass = highlight(30);
    MatchStatsRow into = set_row;
    foldMatchStatsRow(into, MatchStatsRow{});
    EXPECT_EQ(into.longest_pass, set_row.longest_pass);
    MatchStatsRow empty;
    foldMatchStatsRow(empty, set_row);
    EXPECT_EQ(empty.longest_pass, set_row.longest_pass);
    MatchStatsRow larger;
    larger.longest_pass = highlight(50);
    foldMatchStatsRow(into, larger);
    EXPECT_EQ(into.longest_pass.value, 50);
    foldMatchStatsRow(into, set_row);
    EXPECT_EQ(into.longest_pass.value, 50);
}

TEST(MatchStatsResetTest, ClearingWindowsEmptiesEveryRememberedThrow) {
    StatsMemory memory;
    memory.flag_throws = {FlagThrow{1, tickFromNanos(5), 1}, std::nullopt};
    clearStatsLivesAndWindows(memory);
    for (auto const& t : memory.flag_throws) EXPECT_FALSE(t.has_value());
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

TEST(BuildSummaryRowsTest, RoleIsCopiedFromTheIdentityAndAMissingIdReadsFlex) {
    MatchStatsTable table;
    table.base[1];
    table.base[2];
    std::map<std::uint64_t, RowIdentity> const ids{{1, {"one", 1, true, PlayerRole::k_on_flag}}};
    std::vector<SummaryRow> const rows = buildSummaryRows(table, 10, ids);
    ASSERT_EQ(rows.size(), 2u);
    for (SummaryRow const& row : rows) {
        EXPECT_EQ(row.role, row.agent_id == 1 ? PlayerRole::k_on_flag : PlayerRole::k_flex)
            << "agent " << row.agent_id;
    }
}

TEST(CountsForAccuracyTest, TheImpalerXssCount) {
    EXPECT_TRUE(countsForAccuracy(weapon::WeaponType::k_impaler_xs));
    EXPECT_TRUE(countsForAccuracy(weapon::WeaponType::k_imploder_xs));
}

// --- Role and base points (steps 0b, 2g, 3b, 4a+, 4b+, 5c, 6) ----------------------------
// Expected points come from k_role_actions / k_base_actions through rolePointsMilli, never as
// literals.

using R = PlayerRole;

// A Sim with roles set (an empty record: everyone k_flex until a test assigns a role).
struct RoleSim : Sim {
    RoleSim() { roles_on = true; }
    std::int64_t points(std::uint64_t id) const {
        std::int64_t const m = row(id).extra_points_milli;
        auto const it = tracker.map.rows.find(id);
        EXPECT_EQ(it == tracker.map.rows.end() ? 0 : it->second.extra_points_milli, m)
            << "both tables credit the same for agent " << id;
        return m;
    }
    FlagEvent grabEvent(std::uint64_t agent, std::size_t flag) {
        FlagEvent e;
        e.kind = FlagEventKind::k_grabbed;
        e.agent = agent;
        e.flag_team = world.flags[flag].spawn.team_id;
        e.agent_team = match.teams[agent];
        return e;
    }
    void killAt(TickPoint tick, std::uint64_t killer, std::uint64_t victim) {
        WorldStepEvents events;
        events.deaths = {death(killer, victim)};
        stepTo(tick, events, [victim](WorldState& after) {
            std::erase_if(after.agents,
                          [victim](PlayerState const& p) { return p.spawn.agent_id == victim; });
        });
    }
    // A stand grab of `flag` by `agent` at `tick`, with `deaths` in the same step.
    void grabAt(TickPoint tick, std::uint64_t agent, std::size_t flag,
                std::vector<DeathEvent> deaths = {}) {
        WorldStepEvents events;
        events.flags = {grabEvent(agent, flag)};
        events.deaths = deaths;
        stepTo(tick, events, [&](WorldState& after) {
            after.flags[flag].live.phase = FlagPhase::k_carried;
            after.flags[flag].live.holder = agent;
            for (DeathEvent const& d : deaths) {
                std::erase_if(after.agents,
                              [&](PlayerState const& p) { return p.spawn.agent_id == d.victim; });
            }
        });
    }
};

std::int64_t pointsOf(RoleAction action, R holder, std::int64_t units = 1) {
    return rolePointsMilli(action, units, holder);
}

std::int64_t baseOf(BaseAction action) { return k_base_actions[static_cast<std::size_t>(action)]; }

// Damage (2g)

TEST(FoldMatchStatsRolePointsTest, DamageNearTheEnemyFlagPaysOffenseInFullFlexAThirdDefenseNone) {
    for (R const role : {R::k_offense, R::k_flex, R::k_defense}) {
        RoleSim sim;
        sim.roles[1] = role;
        sim.agent(2).live.body.position = at(k_enemy_flag_x, 1);  // beside its own flag
        sim.damage({hit(1, 2, 37)});
        EXPECT_EQ(sim.points(1), pointsOf(RoleAction::k_damage_near_enemy_flag, role, 37))
            << static_cast<int>(role);
    }
    EXPECT_GT(pointsOf(RoleAction::k_damage_near_enemy_flag, R::k_flex, 37), 0);
    EXPECT_EQ(pointsOf(RoleAction::k_damage_near_enemy_flag, R::k_defense, 37), 0);
}

TEST(FoldMatchStatsRolePointsTest, DamageNearTheOwnFlagPaysOnFlagInFullAndDefenseSixtyPercent) {
    for (R const role : {R::k_on_flag, R::k_defense}) {
        RoleSim sim;
        sim.roles[1] = role;
        sim.agent(4).live.body.position = at(0, 1);  // beside team 1's flag
        sim.damage({hit(1, 4, 37)});
        EXPECT_EQ(sim.points(1), pointsOf(RoleAction::k_damage_near_own_flag, role, 37))
            << static_cast<int>(role);
    }
    EXPECT_GT(pointsOf(RoleAction::k_damage_near_own_flag, R::k_defense, 37), 0);
}

TEST(FoldMatchStatsRolePointsTest, DamageFarFromBothFlagsOrOnATeammatePaysNothing) {
    RoleSim sim;
    sim.roles[1] = R::k_offense;
    sim.agent(3).live.body.position = at(k_enemy_flag_x, 1);
    sim.damage({hit(1, 2, 37), hit(1, 3, 37)});
    EXPECT_EQ(sim.points(1), 0);
}

TEST(FoldMatchStatsRolePointsTest, WithoutRolesDamageNearAFlagPaysNothing) {
    Sim sim;
    sim.agent(2).live.body.position = at(k_enemy_flag_x, 1);
    sim.damage({hit(1, 2, 37)});
    EXPECT_EQ(sim.row(1).extra_points_milli, 0);
    EXPECT_EQ(sim.row(1).damage_on_defense, 37) << "the counting rules still apply";
}

// Spots (3b)

TEST(FoldMatchStatsRolePointsTest, ASpotOfACapperPaysTheCapperSpotAndAnyOtherTheOtherSpot) {
    RoleSim sim;
    sim.roles[2] = R::k_capper;
    sim.roles[4] = R::k_offense;
    sim.spots = {Spot{1, 2}};
    sim.step({});
    EXPECT_EQ(sim.points(1), baseOf(BaseAction::k_spot_capper));
    sim.spots = {Spot{3, 4}};
    sim.step({});
    EXPECT_EQ(sim.points(3), baseOf(BaseAction::k_spot_other));
}

TEST(FoldMatchStatsRolePointsTest, ASpotOfATargetWithoutARecordIsAnOtherSpot) {
    RoleSim sim;
    sim.spots = {Spot{1, 2}};
    sim.step({});
    EXPECT_EQ(sim.points(1), baseOf(BaseAction::k_spot_other));
}

TEST(FoldMatchStatsRolePointsTest, SpotsPayTheOtherSpotWithoutRoles) {
    Sim sim;
    sim.roles[2] = R::k_capper;
    sim.spots = {Spot{1, 2}};
    sim.step({});
    EXPECT_EQ(sim.tracker.match.rows.at(1).extra_points_milli, baseOf(BaseAction::k_spot_other));
    EXPECT_EQ(sim.tracker.map.rows.at(1).extra_points_milli, baseOf(BaseAction::k_spot_other));
}

// Stand grabs (4a+)

TEST(FoldMatchStatsRolePointsTest, AStandGrabPaysTheCapperTheRowTimesTheSpeedMultiplier) {
    std::int64_t previous = 0;
    for (std::int64_t const v : {0, 10'000, 30'000, 60'000, 90'000}) {
        RoleSim sim;
        sim.roles[1] = R::k_capper;
        sim.grab(1, 1, speed(v, 0));
        std::int64_t const want =
            pointsOf(RoleAction::k_stand_grab, R::k_capper, grabSpeedMultiplier(speedClassOf(v)));
        EXPECT_EQ(sim.points(1), want) << v;
        EXPECT_GE(sim.points(1), previous) << "a faster grab never pays less: " << v;
        previous = sim.points(1);
    }
    EXPECT_EQ(previous, 4 * pointsOf(RoleAction::k_stand_grab, R::k_capper))
        << "the ludicrous grab pays four times the still grab";
}

TEST(FoldMatchStatsRolePointsTest, AStandGrabByOffensePaysSixtyPercent) {
    RoleSim sim;
    sim.roles[1] = R::k_offense;
    sim.grab(1, 1, speed(30'000, 0));
    EXPECT_EQ(sim.points(1), pointsOf(RoleAction::k_stand_grab, R::k_offense,
                                      grabSpeedMultiplier(SpeedClass::k_fast)));
}

TEST(FoldMatchStatsRolePointsTest, AGrabOfALooseFlagIsNoStandGrabAndPaysNothing) {
    RoleSim sim;
    sim.roles[1] = R::k_capper;
    sim.world.flags[1].live.phase = FlagPhase::k_dropped;
    sim.grab(1, 1, speed(30'000, 0));
    EXPECT_EQ(sim.points(1), 0);
}

// Stand grab timing (4a+ with grab_calls)

// Agent 1's stand grab of team 2's flag at speed `v` (mm/s), playing `role`, with `caller`'s
// announced grab time `offset` before the grab tick when `offset` is set (no map otherwise).
std::int64_t timedStandGrab(R role, std::int64_t v, std::optional<NanosecondI64> offset,
                            std::uint64_t caller = 1) {
    RoleSim sim;
    sim.roles[1] = role;
    std::map<std::uint64_t, TickPoint> calls;
    if (offset) {
        calls[caller] = sim.world.tick + k_step_ns * ns - *offset;
        sim.grab_calls = &calls;
    }
    sim.grab(1, 1, speed(v, 0));
    return sim.points(1);
}

TEST(FoldMatchStatsGrabTimingTest, AStillCapperGrabOnTheCalledTimeTriplesTheCredit) {
    std::int64_t const plain = timedStandGrab(R::k_capper, 0, std::nullopt);
    ASSERT_GT(plain, 0);
    EXPECT_EQ(timedStandGrab(R::k_capper, 0, NanosecondI64{}), 3 * plain);
}

TEST(FoldMatchStatsGrabTimingTest, EachWindowPaysItsPercentOfTheUntimedCredit) {
    std::int64_t const plain = timedStandGrab(R::k_capper, 0, std::nullopt);
    for (NanosecondI64 const offset :
         {k_grab_timing_double_window, -k_grab_timing_double_window, k_grab_timing_half_window,
          -k_grab_timing_half_window, k_grab_timing_half_window + 1 * ns,
          -k_grab_timing_half_window - 1 * ns}) {
        EXPECT_EQ(timedStandGrab(R::k_capper, 0, offset) * 100, plain * grabTimingPercent(offset))
            << offset;
    }
    EXPECT_EQ(timedStandGrab(R::k_capper, 0, k_grab_timing_double_window), 2 * plain);
    EXPECT_EQ(timedStandGrab(R::k_capper, 0, -k_grab_timing_half_window) * 2, 3 * plain);
    EXPECT_EQ(timedStandGrab(R::k_capper, 0, k_grab_timing_half_window + 1 * ns), plain)
        << "beyond the half window the call adds nothing";
}

TEST(FoldMatchStatsGrabTimingTest, TheTimingFactorStacksOnTheSpeedMultiplier) {
    std::int64_t const fast = timedStandGrab(R::k_capper, 30'000, std::nullopt);
    ASSERT_EQ(fast, pointsOf(RoleAction::k_stand_grab, R::k_capper,
                             grabSpeedMultiplier(SpeedClass::k_fast)))
        << "setup: 30 m/s is a fast grab";
    EXPECT_EQ(timedStandGrab(R::k_capper, 30'000, NanosecondI64{}), 3 * fast);
}

TEST(FoldMatchStatsGrabTimingTest, OffenseAndFlexHoldersGetTheFactorOnTheirShare) {
    for (R const role : {R::k_offense, R::k_flex}) {
        std::int64_t const share = pointsOf(RoleAction::k_stand_grab, role);
        ASSERT_GT(share, 0) << static_cast<int>(role);
        EXPECT_EQ(timedStandGrab(role, 0, std::nullopt), share) << static_cast<int>(role);
        EXPECT_EQ(timedStandGrab(role, 0, NanosecondI64{}), 3 * share) << static_cast<int>(role);
    }
    std::int64_t const flex_ludicrous = timedStandGrab(R::k_flex, 90'000, std::nullopt);
    EXPECT_EQ(timedStandGrab(R::k_flex, 90'000, k_grab_timing_half_window) * 2, 3 * flex_ludicrous)
        << "1.5x stays exact on a flex share";
}

TEST(FoldMatchStatsGrabTimingTest, AnotherAgentsCallOrAnEmptyMapChangesNothing) {
    std::int64_t const plain = timedStandGrab(R::k_capper, 0, std::nullopt);
    EXPECT_EQ(timedStandGrab(R::k_capper, 0, NanosecondI64{}, 3), plain);
    RoleSim sim;
    sim.roles[1] = R::k_capper;
    std::map<std::uint64_t, TickPoint> const empty;
    sim.grab_calls = &empty;
    sim.grab(1, 1);
    EXPECT_EQ(sim.points(1), plain);
}

TEST(FoldMatchStatsGrabTimingTest, AGrabOfALooseFlagWithACallPaysNothing) {
    RoleSim sim;
    sim.roles[1] = R::k_capper;
    sim.world.flags[1].live.phase = FlagPhase::k_dropped;
    std::map<std::uint64_t, TickPoint> const calls{{1, sim.world.tick + k_step_ns * ns}};
    sim.grab_calls = &calls;
    sim.grab(1, 1);
    EXPECT_EQ(sim.points(1), 0);
}

TEST(FoldMatchStatsGrabTimingTest, WithoutRolesACalledStandGrabPaysNothing) {
    Sim sim;
    sim.roles[1] = R::k_capper;
    std::map<std::uint64_t, TickPoint> const calls{{1, sim.world.tick + k_step_ns * ns}};
    sim.grab_calls = &calls;
    sim.grab(1, 1);
    EXPECT_EQ(sim.row(1).grabs, 1) << "setup: a stand grab";
    EXPECT_EQ(sim.row(1).extra_points_milli, 0);
    EXPECT_EQ(sim.tracker.map.rows.at(1).extra_points_milli, 0);
}

TEST(FoldMatchStatsGrabTimingTest, KillAroundGrabCreditsIgnoreTheCall) {
    std::int64_t without = 0;
    for (bool const called : {false, true}) {
        RoleSim sim;
        sim.roles[3] = R::k_offense;
        sim.roles[4] = R::k_defense;
        sim.kill(3, 2);
        sim.kill(4, 3);
        TickPoint const grab_tick = sim.world.tick + k_step_ns * ns;
        std::map<std::uint64_t, TickPoint> const calls{
            {1, grab_tick}, {3, grab_tick}, {4, grab_tick}};
        if (called) sim.grab_calls = &calls;
        sim.grabAt(grab_tick, 1, 1);
        std::int64_t const kills = sim.points(3) + sim.points(4);
        if (!called) {
            ASSERT_GT(kills, 0) << "setup: both kills are around the grab";
            without = kills;
        } else {
            EXPECT_EQ(kills, without);
        }
    }
}

// Kills before a stand grab (4a+ over recent_kills)

TEST(FoldMatchStatsRolePointsTest, AKillAtMostAGrabWindowBeforeAnOwnTeamStandGrabIsCredited) {
    for (std::int64_t const extra : {std::int64_t{0}, k_step_ns}) {
        RoleSim sim;
        sim.roles[3] = R::k_offense;
        sim.kill(3, 2);
        TickPoint const killed = sim.world.tick;
        ASSERT_EQ(sim.points(3), 0) << "setup: the kill alone pays nothing";
        sim.grabAt(killed + k_grab_window + extra * ns, 1, 1);
        EXPECT_EQ(sim.points(3),
                  extra == 0 ? pointsOf(RoleAction::k_kill_around_own_grab, R::k_offense) : 0)
            << extra;
    }
}

TEST(FoldMatchStatsRolePointsTest, AKillByTheGrabbedTeamBeforeTheGrabPaysDefense) {
    for (std::int64_t const extra : {std::int64_t{0}, k_step_ns}) {
        RoleSim sim;
        sim.roles[4] = R::k_defense;
        sim.kill(4, 3);
        TickPoint const killed = sim.world.tick;
        sim.grabAt(killed + k_grab_window + extra * ns, 1, 1);  // team 1 grabs team 2's flag
        EXPECT_EQ(sim.points(4),
                  extra == 0 ? pointsOf(RoleAction::k_kill_around_enemy_grab, R::k_defense) : 0)
            << extra;
    }
}

TEST(FoldMatchStatsRolePointsTest, AKillIsCreditedOnceAcrossTwoStandGrabs) {
    RoleSim sim;
    sim.roles[3] = R::k_offense;
    sim.kill(3, 2);
    sim.grab(1, 1);
    sim.capture(1, 1);
    sim.grab(1, 1);
    EXPECT_EQ(sim.row(1).grabs, 2) << "setup: two stand grabs";
    EXPECT_EQ(sim.points(3), pointsOf(RoleAction::k_kill_around_own_grab, R::k_offense));
}

TEST(FoldMatchStatsRolePointsTest, AKillBeforeAGrabPaysByTheKillersRoleAtKillTime) {
    RoleSim sim;
    sim.roles[3] = R::k_offense;
    sim.kill(3, 2);
    sim.roles[3] = R::k_defense;  // defense earns nothing of the offense row
    sim.grab(1, 1);
    ASSERT_GT(pointsOf(RoleAction::k_kill_around_own_grab, R::k_offense), 0);
    EXPECT_EQ(sim.points(3), pointsOf(RoleAction::k_kill_around_own_grab, R::k_offense));
}

// Kills after a stand grab (5c)

TEST(FoldMatchStatsRolePointsTest, AKillAtMostAGrabWindowAfterAStandGrabIsCreditedBothSides) {
    for (std::int64_t const extra : {std::int64_t{0}, k_step_ns}) {
        RoleSim sim;
        sim.roles[3] = R::k_offense;
        sim.roles[4] = R::k_defense;
        sim.grab(1, 1);
        TickPoint const grabbed = sim.world.tick;
        WorldStepEvents events;
        events.deaths = {death(3, 2), death(4, 3)};
        sim.stepTo(grabbed + k_grab_window + extra * ns, events, [](WorldState&) {});
        bool const in = extra == 0;
        EXPECT_EQ(sim.points(3),
                  in ? pointsOf(RoleAction::k_kill_around_own_grab, R::k_offense) : 0)
            << extra;
        // 4's victim 3 is an offense holder, which pays 4 the enemy-offense row either way.
        EXPECT_EQ(sim.points(4),
                  (in ? pointsOf(RoleAction::k_kill_around_enemy_grab, R::k_defense) : 0) +
                      pointsOf(RoleAction::k_kill_enemy_offense, R::k_defense))
            << extra;
    }
}

TEST(FoldMatchStatsRolePointsTest, AKillOnTheGrabsOwnTickIsCreditedOnceEvenAfterALaterGrab) {
    RoleSim sim;
    sim.roles[3] = R::k_offense;
    sim.grabAt(sim.world.tick + k_step_ns * ns, 1, 1, {death(3, 2)});
    std::int64_t const once = pointsOf(RoleAction::k_kill_around_own_grab, R::k_offense);
    EXPECT_EQ(sim.points(3), once);
    sim.capture(1, 1);
    sim.grab(1, 1);
    EXPECT_EQ(sim.points(3), once) << "the record was credited on the kill's own tick";
}

// Capture assists (4b+)

TEST(FoldMatchStatsRolePointsTest, ACaptureAssistPaysTheBaseToAllAndTheCapperRowByRole) {
    for (R const role : {R::k_capper, R::k_offense, R::k_defense, R::k_flex}) {
        RoleSim sim;
        sim.roles[3] = role;
        sim.grab(3, 1);
        sim.drop(3, 1);
        sim.grab(1, 1);
        std::int64_t const before = sim.points(3);
        sim.capture(1, 1);
        ASSERT_EQ(sim.row(3).capture_assists, 1) << "setup";
        EXPECT_EQ(sim.points(3) - before, baseOf(BaseAction::k_capture_assist) +
                                              pointsOf(RoleAction::k_capture_assist, role))
            << static_cast<int>(role);
    }
    EXPECT_EQ(pointsOf(RoleAction::k_capture_assist, R::k_defense), 0);
}

TEST(FoldMatchStatsRolePointsTest, TheCapturerItselfGetsNoAssistPoints) {
    RoleSim sim;
    sim.roles[1] = R::k_capper;
    sim.world.flags[1].live.phase = FlagPhase::k_dropped;
    sim.grab(1, 1);
    sim.capture(1, 1);
    EXPECT_EQ(sim.points(1), 0);
}

// Carrier kills and assists (0b, 5c)

// Agent 1 picks up team 2's loose flag (no stand grab, so no grab windows), agent 4 damages it.
RoleSim carrierSim() {
    RoleSim sim;
    sim.world.flags[1].live.phase = FlagPhase::k_dropped;
    sim.grab(1, 1);
    sim.damage({hit(4, 1, 10)});
    return sim;
}

TEST(FoldMatchStatsRolePointsTest, KillingACarrierPaysTheKillerAndTheAssisterTheirBase) {
    RoleSim sim = carrierSim();
    sim.kill(2, 1);
    EXPECT_EQ(sim.points(2), baseOf(BaseAction::k_carrier_kill));
    EXPECT_EQ(sim.points(4), baseOf(BaseAction::k_carrier_assist));
}

TEST(FoldMatchStatsRolePointsTest, AVictimThatDroppedTheFlagACarrierWindowAgoStillCounts) {
    for (std::int64_t const extra : {std::int64_t{0}, k_step_ns}) {
        RoleSim sim = carrierSim();
        sim.drop(1, 1);
        TickPoint const dropped = sim.world.tick;
        sim.killAt(dropped + k_carrier_window + extra * ns, 2, 1);
        bool const in = extra == 0;
        EXPECT_EQ(sim.points(2), in ? baseOf(BaseAction::k_carrier_kill) : 0) << extra;
        EXPECT_EQ(sim.points(4), in ? baseOf(BaseAction::k_carrier_assist) : 0) << extra;
    }
}

TEST(FoldMatchStatsRolePointsTest, ATeammateKillingTheCarrierEarnsNothing) {
    RoleSim sim = carrierSim();
    sim.kill(3, 1);
    EXPECT_EQ(sim.points(3), 0);
}

TEST(FoldMatchStatsRolePointsTest, ACarrierKilledAgainAfterRespawningIsNoCarrier) {
    RoleSim sim = carrierSim();
    sim.kill(2, 1);
    std::int64_t const first_kill = sim.points(2);
    ASSERT_EQ(sim.row(2).carrier_kills, 1) << "setup";
    sim.world.flags[1].live.phase = FlagPhase::k_dropped;  // the death dropped the flag
    sim.world.flags[1].live.holder = 0;
    sim.respawn(1);
    sim.damage({hit(4, 1, 10)});
    sim.kill(2, 1);
    EXPECT_EQ(sim.points(2), first_kill) << "the death ended the carry";
    EXPECT_EQ(sim.row(2).carrier_kills, 1);
    EXPECT_EQ(sim.row(4).carrier_assists, 1);
}

TEST(FoldMatchStatsRolePointsTest, ACapturerKilledRightAfterItsCaptureIsNoCarrier) {
    RoleSim sim = carrierSim();
    sim.capture(1, 1);
    std::int64_t const before = sim.points(2);
    sim.kill(2, 1);
    EXPECT_EQ(sim.points(2), before);
    EXPECT_EQ(sim.row(2).carrier_kills, 0);
    EXPECT_EQ(sim.row(4).carrier_assists, 0);
    EXPECT_EQ(sim.points(4), 0);
}

TEST(FoldMatchStatsRolePointsTest, CarrierCountsAndCarrierPointsAgreeOnEveryKill) {
    for (std::int64_t const extra : {std::int64_t{0}, k_step_ns}) {
        RoleSim sim = carrierSim();
        sim.drop(1, 1);
        sim.killAt(sim.world.tick + k_carrier_window + extra * ns, 2, 1);
        bool const carrier_points = sim.points(2) == baseOf(BaseAction::k_carrier_kill);
        EXPECT_EQ(sim.row(2).carrier_kills == 1, carrier_points) << extra;
        EXPECT_EQ(sim.row(4).carrier_assists == 1,
                  sim.points(4) == baseOf(BaseAction::k_carrier_assist))
            << extra;
    }
}

TEST(FoldMatchStatsRolePointsTest, DamageBeforeTheGrabPaysNoCarrierAssist) {
    RoleSim sim;
    sim.world.flags[1].live.phase = FlagPhase::k_dropped;
    sim.damage({hit(4, 1, 10)});
    sim.grab(1, 1);
    sim.kill(2, 1);
    EXPECT_EQ(sim.points(2), baseOf(BaseAction::k_carrier_kill));
    EXPECT_EQ(sim.points(4), 0);
}

// Kills by victim role (5c)

TEST(FoldMatchStatsRolePointsTest, KillingARoleHolderPaysTheRowsOwnerOrItsShare) {
    struct Case {
        R victim;
        R killer;
        RoleAction action;
    };
    for (Case const c : {Case{R::k_defense, R::k_offense, RoleAction::k_kill_enemy_defense},
                         Case{R::k_defense, R::k_defense, RoleAction::k_kill_enemy_defense},
                         Case{R::k_defense, R::k_capper, RoleAction::k_kill_enemy_defense},
                         Case{R::k_offense, R::k_defense, RoleAction::k_kill_enemy_offense},
                         Case{R::k_offense, R::k_offense, RoleAction::k_kill_enemy_offense},
                         Case{R::k_offense, R::k_on_flag, RoleAction::k_kill_enemy_offense},
                         Case{R::k_capper, R::k_defense, RoleAction::k_kill_enemy_capper},
                         Case{R::k_capper, R::k_offense, RoleAction::k_kill_enemy_capper},
                         Case{R::k_capper, R::k_flex, RoleAction::k_kill_enemy_capper}}) {
        RoleSim sim;
        sim.roles[2] = c.victim;
        sim.roles[1] = c.killer;
        sim.kill(1, 2);
        EXPECT_EQ(sim.points(1), pointsOf(c.action, c.killer))
            << "victim " << static_cast<int>(c.victim) << " killer " << static_cast<int>(c.killer);
    }
}

TEST(FoldMatchStatsRolePointsTest, KillingAFlexOrOnFlagEnemyPaysNoRoleKill) {
    for (R const victim : {R::k_flex, R::k_on_flag}) {
        RoleSim sim;
        sim.roles[2] = victim;
        sim.roles[1] = R::k_defense;
        sim.kill(1, 2);
        EXPECT_EQ(sim.points(1), 0) << static_cast<int>(victim);
    }
}

TEST(FoldMatchStatsRolePointsTest, AnAssistOnACapperKillPaysTheAssisterByItsRole) {
    for (R const assister : {R::k_defense, R::k_on_flag, R::k_offense, R::k_flex}) {
        RoleSim sim;
        sim.roles[2] = R::k_capper;
        sim.roles[3] = assister;
        sim.damage({hit(3, 2, 10)});
        sim.kill(1, 2);
        EXPECT_EQ(sim.points(3), pointsOf(RoleAction::k_assist_enemy_capper, assister))
            << static_cast<int>(assister);
    }
}

TEST(FoldMatchStatsRolePointsTest, TheKillerIsNoAssisterOfItsOwnCapperKill) {
    RoleSim sim;
    sim.roles[2] = R::k_capper;
    sim.roles[1] = R::k_defense;
    sim.damage({hit(1, 2, 10)});
    sim.kill(1, 2);
    EXPECT_EQ(sim.points(1), pointsOf(RoleAction::k_kill_enemy_capper, R::k_defense));
}

// Kills near flags (5c)

TEST(FoldMatchStatsRolePointsTest, AKillNearTheEnemyFlagPaysOffenseInFullAndFlexAThird) {
    for (R const role : {R::k_offense, R::k_flex}) {
        RoleSim sim;
        sim.roles[1] = role;
        sim.agent(2).live.body.position = at(k_enemy_flag_x, 1);
        sim.kill(1, 2);
        EXPECT_EQ(sim.points(1), pointsOf(RoleAction::k_kill_near_enemy_flag, role))
            << static_cast<int>(role);
    }
}

TEST(FoldMatchStatsRolePointsTest, AKillNearTheOwnFlagPaysOnFlagInFullAndFlexAThird) {
    for (R const role : {R::k_on_flag, R::k_flex}) {
        RoleSim sim;
        sim.roles[1] = role;
        sim.agent(2).live.body.position = at(0, 1);
        sim.kill(1, 2);
        EXPECT_EQ(sim.points(1), pointsOf(RoleAction::k_kill_near_own_flag, role))
            << static_cast<int>(role);
    }
}

TEST(FoldMatchStatsRolePointsTest, WithoutRolesAKillOfACapperPaysNothing) {
    Sim sim;
    sim.roles[2] = R::k_capper;
    sim.roles[1] = R::k_defense;
    sim.kill(1, 2);
    EXPECT_EQ(sim.row(1).extra_points_milli, 0);
}

TEST(FoldMatchStatsRolePointsTest, WithoutRolesAKillNearAFlagPaysNothingInEitherTable) {
    for (std::int64_t const x : {k_enemy_flag_x, std::int64_t{0}}) {
        Sim sim;
        sim.agent(2).live.body.position = at(x, 1);
        sim.kill(1, 2);
        EXPECT_EQ(sim.tracker.match.rows[1].extra_points_milli, 0) << x;
        EXPECT_EQ(sim.tracker.map.rows[1].extra_points_milli, 0) << x;
    }
}

// Memory (0b, 5c, 6) and the row fold

TEST(FoldMatchStatsRolePointsTest, AKillIsRememberedWithTheKillersRoleUntilItsGrabWindowEnds) {
    for (bool const with_roles : {true, false}) {
        Sim sim;
        sim.roles_on = with_roles;
        sim.roles[3] = R::k_offense;
        sim.kill(3, 2);
        TickPoint const killed = sim.world.tick;
        ASSERT_EQ(sim.tracker.memory.recent_kills.size(), 1u) << with_roles;
        KillRecord const k = sim.tracker.memory.recent_kills.front();
        EXPECT_EQ(k.killer, 3u);
        EXPECT_EQ(k.killer_team, 1);
        EXPECT_EQ(k.tick, killed);
        if (with_roles) EXPECT_EQ(k.killer_role, R::k_offense);
        sim.stepTo(killed + k_grab_window, {}, [](WorldState&) {});
        EXPECT_EQ(sim.tracker.memory.recent_kills.size(), 1u) << "kept at the window";
        sim.step({});
        EXPECT_TRUE(sim.tracker.memory.recent_kills.empty()) << "pruned past the window";
    }
}

TEST(FoldMatchStatsRolePointsTest, ACarryIsRememberedUntilItsCarrierWindowEnds) {
    for (bool const with_roles : {true, false}) {
        Sim sim;
        sim.roles_on = with_roles;
        sim.grab(1, 1);
        sim.drop(1, 1);
        TickPoint const dropped = sim.world.tick;
        ASSERT_TRUE(sim.tracker.memory.last_carry.contains(1)) << with_roles;
        EXPECT_EQ(sim.tracker.memory.last_carry.at(1), dropped)
            << "the drop's step read the flag carried before it";
        sim.stepTo(dropped + k_carrier_window, {}, [](WorldState&) {});
        EXPECT_TRUE(sim.tracker.memory.last_carry.contains(1)) << "kept at the window";
        sim.step({});
        EXPECT_FALSE(sim.tracker.memory.last_carry.contains(1)) << "pruned past the window";
    }
}

TEST(FoldMatchStatsRolePointsTest, HoldingTheOwnTeamsFlagIsNoCarry) {
    Sim sim;
    sim.flagEvent(FlagEventKind::k_grabbed, 1, 0, FlagPhase::k_carried, 1);
    EXPECT_FALSE(sim.tracker.memory.last_carry.contains(1));
}

// --- Zone flags ------------------------------------------------------------------------------

constexpr std::int64_t k_merc_flag_x = 3'000'000;
constexpr std::int64_t k_zone_flag_x = 5'000'000;

FlagState teamZeroFlag(std::int64_t x, std::int32_t zone_index) {
    FlagState f;
    f.spawn.team_id = 0;
    f.spawn.stand = at(x, 0);
    f.spawn.zone_index = zone_index;
    f.live.position = at(x, 0);
    return f;
}
FlagState mercFlag() { return teamZeroFlag(k_merc_flag_x, k_flag_no_zone); }
FlagState zoneFlag() { return teamZeroFlag(k_zone_flag_x, 0); }

// One flag event and the state it leaves its flag in.
struct FlagMove {
    std::size_t flag = 0;
    FlagEventKind kind = FlagEventKind::k_grabbed;
    std::uint64_t agent = 0;
    FlagEventOrigin origin = FlagEventOrigin::k_none;
    FlagPhase phase = FlagPhase::k_home;
    std::uint32_t launches = 0;
};

FlagMove standGrab(std::size_t flag, std::uint64_t agent) {
    return {flag, FlagEventKind::k_grabbed, agent, FlagEventOrigin::k_stand, FlagPhase::k_carried,
            0};
}
FlagMove throwOf(std::size_t flag, std::uint64_t agent) {
    return {flag, FlagEventKind::k_thrown, agent, FlagEventOrigin::k_none, FlagPhase::k_flying, 1};
}
FlagMove catchOf(std::size_t flag, std::uint64_t agent) {
    return {flag, FlagEventKind::k_grabbed, agent, FlagEventOrigin::k_air, FlagPhase::k_carried, 1};
}
FlagMove captureOf(std::size_t flag, std::uint64_t agent) {
    return {flag, FlagEventKind::k_captured, agent, FlagEventOrigin::k_none, FlagPhase::k_home, 1};
}

// One step with `moves`, in order.
void stepMoves(Sim& sim, std::vector<FlagMove> const& moves) {
    WorldStepEvents events;
    for (FlagMove const& m : moves) {
        FlagEvent e;
        e.kind = m.kind;
        e.agent = m.agent;
        e.flag_team = sim.world.flags[m.flag].spawn.team_id;
        e.agent_team = sim.match.teams[m.agent];
        e.origin = m.origin;
        e.zone_index = sim.world.flags[m.flag].spawn.zone_index;
        events.flags.push_back(e);
    }
    sim.step(events, [&](WorldState& after) {
        for (FlagMove const& m : moves) {
            FlagLive& live = after.flags[m.flag].live;
            live.phase = m.phase;
            live.holder = m.phase == FlagPhase::k_carried ? m.agent : 0;
            live.launches = m.launches;
        }
    });
}

// A RoleSim with the zone flag as flag 2.
struct ZoneSim : RoleSim {
    static constexpr std::size_t k_team_flag = 1;
    static constexpr std::size_t k_zone_flag = 2;
    ZoneSim() { world.flags.push_back(zoneFlag()); }
};

TEST(FoldMatchStatsZoneFlagTest, AGrabPassAndCaptureOfAZoneFlagLeaveRowsAndCarriesUntouched) {
    for (std::size_t const flag : {ZoneSim::k_zone_flag, ZoneSim::k_team_flag}) {
        bool const zone = flag == ZoneSim::k_zone_flag;
        SCOPED_TRACE(zone);
        ZoneSim sim;
        for (FlagMove const& m :
             {standGrab(flag, 1), throwOf(flag, 1), catchOf(flag, 3), captureOf(flag, 3)}) {
            stepMoves(sim, {m});
            EXPECT_EQ(sim.tracker.memory.last_carry.empty(), zone) << static_cast<int>(m.kind);
        }
        if (zone) {
            EXPECT_TRUE(sim.tracker.match.rows.empty());
            EXPECT_TRUE(sim.tracker.map.rows.empty());
        } else {
            EXPECT_EQ(sim.row(1).grabs, 1);
            EXPECT_TRUE(sim.row(1).longest_pass.set);
            EXPECT_EQ(sim.row(1).capture_assists, 1);
            EXPECT_TRUE(sim.row(3).quickest_conversion.set);
            EXPECT_GT(sim.points(1), 0);
        }
        EXPECT_EQ(sim.tracker.match.base[3].captures, zone ? 0 : 1);
    }
}

TEST(FoldMatchStatsZoneFlagTest, AKillAfterAZoneFlagsStandGrabIsNoKillAroundAGrab) {
    for (std::size_t const flag : {ZoneSim::k_zone_flag, ZoneSim::k_team_flag}) {
        bool const zone = flag == ZoneSim::k_zone_flag;
        SCOPED_TRACE(zone);
        ZoneSim sim;
        stepMoves(sim, {standGrab(flag, 1)});
        sim.kill(3, 4);
        EXPECT_EQ(sim.row(3).kills_after_own_grab, zone ? 0 : 1);
        EXPECT_EQ(sim.points(3) > 0, !zone);
    }
}

TEST(FoldMatchStatsZoneFlagTest, DamageAndAKillBesideAZoneFlagAreNearNoFlagWhoeverOwnsIt) {
    for (std::uint8_t const owner : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}}) {
        SCOPED_TRACE(int{owner});
        ZoneSim sim;
        sim.world.flags[ZoneSim::k_zone_flag].live.owner_team = owner;
        sim.agent(2).live.body.position = at(k_zone_flag_x, 1);
        sim.damage({hit(1, 2, 10)});
        sim.kill(1, 2);
        EXPECT_EQ(sim.row(1).damage_on_defense, 0);
        EXPECT_EQ(sim.row(1).damage_on_offense, 0);
        EXPECT_EQ(sim.row(1).kills_near_enemy_flag, 0);
        EXPECT_EQ(sim.row(1).kills_near_own_flag, 0);
        EXPECT_EQ(sim.points(1), 0);
    }
    ZoneSim team;
    team.agent(2).live.body.position = at(k_enemy_flag_x, 1);
    team.damage({hit(1, 2, 10)});
    team.kill(1, 2);
    EXPECT_EQ(team.row(1).damage_on_defense, 10);
    EXPECT_EQ(team.row(1).kills_near_enemy_flag, 1);
    EXPECT_GT(team.points(1), 0);
}

TEST(FoldMatchStatsZoneFlagTest, KillingAZoneFlagsCarrierIsNoCarrierKillOrAssist) {
    for (std::size_t const flag : {ZoneSim::k_zone_flag, ZoneSim::k_team_flag}) {
        bool const zone = flag == ZoneSim::k_zone_flag;
        SCOPED_TRACE(zone);
        ZoneSim sim;
        stepMoves(sim, {standGrab(flag, 1)});
        sim.damage({hit(4, 1, 10)});
        sim.kill(2, 1);
        EXPECT_EQ(sim.row(4).assists, 1) << "an assist either way";
        EXPECT_EQ(sim.row(2).carrier_kills, zone ? 0 : 1);
        EXPECT_EQ(sim.row(4).carrier_assists, zone ? 0 : 1);
        EXPECT_EQ(sim.points(2) > 0, !zone);
        EXPECT_EQ(sim.points(4) > 0, !zone);
    }
}

// The MERC flag's run from its stand to a capture and the death of one of its carriers beside its
// stand, with the zone flag run by the other team in the same steps (`zone`) or without one.
ZoneSim mercRun(std::size_t merc, std::optional<std::size_t> zone) {
    ZoneSim sim;
    sim.world.flags.resize(2);
    sim.world.flags.insert(sim.world.flags.end(), zone ? 2 : 1, mercFlag());
    if (zone) sim.world.flags[*zone] = zoneFlag();
    auto const both = [&](std::vector<FlagMove> moves, std::vector<FlagMove> const& zone_moves) {
        if (zone) {
            moves.insert(*zone < merc ? moves.begin() : moves.end(), zone_moves.begin(),
                         zone_moves.end());
        }
        stepMoves(sim, moves);
    };
    std::size_t const z = zone.value_or(0);
    both({standGrab(merc, 1)}, {standGrab(z, 2)});
    both({throwOf(merc, 1)}, {throwOf(z, 2)});
    both({}, {catchOf(z, 4)});
    both({catchOf(merc, 3)}, {captureOf(z, 4)});
    both({captureOf(merc, 3)}, {standGrab(z, 2)});
    sim.agent(1).live.body.position = at(k_merc_flag_x, 1);
    sim.kill(4, 1);
    return sim;
}

TEST(FoldMatchStatsZoneFlagTest, TheMercFlagsStatsAreTheSameWithAZoneFlagOnEitherSideOfIt) {
    ZoneSim const alone = mercRun(2, std::nullopt);
    ASSERT_EQ(alone.row(1).grabs, 1);
    ASSERT_TRUE(alone.row(1).longest_pass.set);
    ASSERT_EQ(alone.row(1).capture_assists, 1);
    ASSERT_EQ(alone.row(4).carrier_kills, 1);
    ASSERT_EQ(alone.row(4).kills_near_enemy_flag, 1);
    for (bool const zone_first : {true, false}) {
        SCOPED_TRACE(zone_first);
        ZoneSim const beside = zone_first ? mercRun(3, 2) : mercRun(2, 3);
        EXPECT_TRUE(beside.tracker.match.rows == alone.tracker.match.rows);
        EXPECT_TRUE(beside.tracker.map.rows == alone.tracker.map.rows);
        EXPECT_TRUE(beside.tracker.match.base == alone.tracker.match.base);
    }
}

TEST(MatchStatsResetTest, ClearingWindowsEmptiesRecentKillsAndLastCarry) {
    StatsMemory memory;
    memory.recent_kills.push_back(KillRecord{tickFromNanos(5), 3, 1, R::k_offense});
    memory.last_carry[1] = tickFromNanos(5);
    clearStatsLivesAndWindows(memory);
    EXPECT_TRUE(memory.recent_kills.empty());
    EXPECT_TRUE(memory.last_carry.empty());
}

TEST(FoldMatchStatsRowTest, ExtraPointsAdd) {
    MatchStatsRow into;
    into.extra_points_milli = 1'500;
    MatchStatsRow from;
    from.extra_points_milli = 2'250;
    foldMatchStatsRow(into, from);
    EXPECT_EQ(into.extra_points_milli, 3'750);
}

}  // namespace
}  // namespace unbound
