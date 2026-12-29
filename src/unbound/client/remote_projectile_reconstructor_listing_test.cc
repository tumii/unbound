/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// RemoteProjectileReconstructor::adoptListing: the server's list of the rounds in flight.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/unbound/client/remote_projectile_reconstructor.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using Ids = std::vector<std::uint64_t>;

constexpr std::uint64_t k_local_id = 0;
constexpr std::uint64_t k_remote_id = 1;
constexpr std::uint64_t k_round = 42;
/// The agent a sticky round rides on.
constexpr std::uint64_t k_carrier = 5;
/// The tick of most listings.
constexpr std::int64_t k_tick = 1'000;
constexpr std::int64_t k_window = k_action_late_window_ticks;
constexpr std::int64_t k_retention_ticks =
    toNanos(k_remote_unmatched_event_retention) / k_physics_tick_ns;

constexpr weapon::WeaponType k_disc = weapon::WeaponType::k_disc_launcher_m;
constexpr weapon::WeaponType k_sticky = weapon::WeaponType::k_imploder_s;
constexpr weapon::WeaponType k_bouncy = weapon::WeaponType::k_grenade_bouncy_explosive;

TickPoint tickAt(std::int64_t index) { return tickFromNanos(index * k_physics_tick_ns); }

/// \brief A round of the remote agent fired level at `tick`, 500 m up, in its state before its
///   first step.
ProjectileState levelRound(std::int64_t tick, weapon::WeaponType w, std::uint64_t id = k_round) {
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.owner = k_remote_id;
    p.spawn.weapon = w;
    p.spawn.spawn_timestamp = tickAt(tick);
    p.spawn.origin = Vec3Point<ExactLength>{0 * mm, 0 * mm, 500'000 * mm};
    p.live.position = p.spawn.origin;
    p.live.prev_position = p.spawn.origin;
    p.live.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    return p;
}

/// \brief The same fired from 2 m up at the flat ground.
ProjectileState groundRound(std::int64_t tick, weapon::WeaponType w) {
    ProjectileState p = levelRound(tick, w);
    p.spawn.origin = Vec3Point<ExactLength>{0 * mm, 0 * mm, 2'000 * mm};
    p.live.position = p.spawn.origin;
    p.live.prev_position = p.spawn.origin;
    p.live.velocity = Vec3<ExactSpeed>{5'000 * mm / s, 0 * mm / s, -20'000 * mm / s};
    return p;
}

ProjectileState attachedTo(ProjectileState p, std::uint64_t agent) {
    p.live.motion = ProjectileMotion::k_attached;
    p.live.attached_agent = agent;
    p.live.attach_offset = Vec3<ExactLength>{100 * mm, 0 * mm, 900 * mm};
    p.live.armed_remaining_ns = 300'000'000 * ns;
    return p;
}

NetGameEvent fireOf(ProjectileState const& p) {
    NetGameEvent e;
    e.kind = NetEventKind::k_fire;
    e.tick = p.spawn.spawn_timestamp;
    e.owner = p.spawn.owner;
    e.projectile_id = p.spawn.id;
    e.weapon = p.spawn.weapon;
    e.position = p.live.position;
    e.velocity = p.live.velocity;
    return e;
}

NetGameEvent eventOf(NetEventKind kind, std::int64_t tick) {
    NetGameEvent e;
    e.kind = kind;
    e.tick = tickAt(tick);
    e.owner = k_remote_id;
    e.projectile_id = k_round;
    return e;
}

NetGameEvent attachEvent(std::int64_t tick) {
    NetGameEvent e = eventOf(NetEventKind::k_attach, tick);
    e.attached_agent = k_carrier;
    e.attach_offset = Vec3<ExactLength>{100 * mm, 0 * mm, 900 * mm};
    return e;
}

/// \brief `p` at the end of tick `to`, stepped by the kernel from its first tick on.
ProjectileState flownTo(ProjectileState p, std::int64_t to, GameMap const& map) {
    for (std::int64_t t = toNanos(p.spawn.spawn_timestamp) / k_physics_tick_ns; t <= to; ++t) {
        p = stepProjectile(p, map, tickAt(t));
    }
    return p;
}

/// \brief A reconstructor on the flat map with two agents far from every free round.
struct Rig {
    GameMap map = makeFlatMap();
    MovementConstraint constraint = freeHeading();
    std::vector<PlayerState> agents{makeAgent(300'000.0, 0.0, k_carrier),
                                    makeAgent(400'000.0, 0.0, 6)};
    RemoteProjectileReconstructor rounds{k_local_id};

    void ingest(std::vector<NetGameEvent> const& events) { rounds.ingest(events, constraint); }
    void step(std::int64_t tick) { rounds.step(tickAt(tick), map, constraint, {}, agents); }
    Ids adopt(std::vector<ProjectileState> const& listed, std::int64_t tick) {
        return rounds.adoptListing(listed, tickAt(tick));
    }
    [[nodiscard]] std::size_t flying() const { return rounds.projectiles().size(); }
};

std::vector<std::byte> bytesOf(std::vector<ProjectileState> const& rounds) {
    WorldState w;
    w.projectiles = rounds;
    return serializeWorldState(w, SnapshotSections::k_projectiles);
}

void expectSameOutputs(Rig const& a, Rig const& b) {
    EXPECT_TRUE(bytesOf(a.rounds.projectiles()) == bytesOf(b.rounds.projectiles()));
    EXPECT_TRUE(bytesOf(a.rounds.presentedProjectiles()) ==
                bytesOf(b.rounds.presentedProjectiles()));
    EXPECT_TRUE(bytesOf(a.rounds.newRounds()) == bytesOf(b.rounds.newRounds()));
    EXPECT_EQ(a.rounds.clocks().size(), b.rounds.clocks().size());
    EXPECT_EQ(a.rounds.detonations().size(), b.rounds.detonations().size());
    ASSERT_EQ(a.rounds.unseenEnded().size(), b.rounds.unseenEnded().size());
    for (std::size_t i = 0; i < a.rounds.unseenEnded().size(); ++i) {
        EXPECT_EQ(a.rounds.unseenEnded()[i].id, b.rounds.unseenEnded()[i].id);
        EXPECT_EQ(a.rounds.unseenEnded()[i].end_tick, b.rounds.unseenEnded()[i].end_tick);
    }
}

void expectSameFrom(std::int64_t from, Rig& a, Rig& b) {
    for (std::int64_t t = from; t < from + 60; ++t) {
        SCOPED_TRACE(::testing::Message() << "tick " << t);
        a.step(t);
        b.step(t);
        expectSameOutputs(a, b);
    }
}

// --- a listed round that is not tracked ---

TEST(AdoptListingTest, AnUnknownRoundFliesOnAsIfItsFireHadComeInTime) {
    Rig in_time;
    in_time.ingest({fireOf(levelRound(k_tick - 100, k_disc))});
    for (std::int64_t t = k_tick - 100; t <= k_tick; ++t) in_time.step(t);
    ASSERT_EQ(in_time.flying(), 1U);

    Rig joined;
    EXPECT_TRUE(joined.adopt(in_time.rounds.projectiles(), k_tick).empty());
    for (std::int64_t t = k_tick; t < k_tick + 50; ++t) {
        SCOPED_TRACE(t);
        if (t > k_tick) in_time.step(t);
        joined.step(t);
        ASSERT_EQ(joined.flying(), 1U);
        EXPECT_TRUE(bytesOf(joined.rounds.projectiles()) == bytesOf(in_time.rounds.projectiles()));
        // Drawn at its true place, never from the muzzle.
        EXPECT_TRUE(bytesOf(joined.rounds.presentedProjectiles()) ==
                    bytesOf(joined.rounds.projectiles()));
        EXPECT_TRUE(joined.rounds.clocks().empty());
    }
}

TEST(AdoptListingTest, TheNextStepCatchesALateListUpWithoutAClock) {
    Rig rig;
    ProjectileState const fired = levelRound(k_tick - 3, k_disc);
    rig.adopt({flownTo(fired, k_tick, rig.map)}, k_tick);
    rig.step(k_tick + 12);
    ASSERT_EQ(rig.flying(), 1U);
    EXPECT_TRUE(bytesOf(rig.rounds.projectiles()) ==
                bytesOf({flownTo(fired, k_tick + 12, rig.map)}));
    EXPECT_TRUE(bytesOf(rig.rounds.presentedProjectiles()) == bytesOf(rig.rounds.projectiles()));
    EXPECT_TRUE(rig.rounds.clocks().empty());
}

/// \brief Lists `listed` at k_tick and compares every tick up to its end with the kernel's.
void expectContinuesAsTheKernel(ProjectileState const& listed) {
    Rig rig;
    rig.adopt({listed}, k_tick);
    ProjectileState truth = listed;
    for (std::int64_t t = k_tick + 1; t < k_tick + 1'000; ++t) {
        SCOPED_TRACE(::testing::Message() << "tick " << t);
        // The carrier walks.
        rig.agents[0].live.body.position.x += 20 * mm;
        truth = stepProjectile(truth, rig.map, tickAt(t));
        bool const over = truth.live.should_despawn || isProjectileExpired(truth, tickAt(t));
        if (!over) {
            std::vector<ProjectileState> carried{truth};
            carryAttachedProjectiles(rig.agents, &carried);
            truth = carried[0];
        }
        rig.step(t);
        ASSERT_EQ(rig.flying(), over ? 0U : 1U);
        if (over) return;
        ASSERT_TRUE(bytesOf(rig.rounds.projectiles()) == bytesOf({truth}));
    }
    ADD_FAILURE() << "test setup: the round never ended";
}

TEST(AdoptListingTest, ARoundListedAfterABounceContinuesFromTheListedState) {
    GameMap const map = makeFlatMap();
    ProjectileState p = groundRound(k_tick - 30, k_bouncy);
    bool bounced = false;
    for (std::int64_t t = k_tick - 30; t <= k_tick; ++t) {
        p = stepProjectile(p, map, tickAt(t));
        bounced = bounced || p.scratch.bounced_this_tick;
    }
    ASSERT_TRUE(bounced) << "test setup: no bounce before the list";
    ASSERT_FALSE(p.live.should_despawn);
    expectContinuesAsTheKernel(p);
}

TEST(AdoptListingTest, ARoundListedWithACountdownContinuesFromTheListedState) {
    ProjectileState stuck = flownTo(groundRound(k_tick - 30, k_sticky), k_tick, makeFlatMap());
    ASSERT_EQ(stuck.live.motion, ProjectileMotion::k_stuck) << "test setup";
    ASSERT_GT(stuck.live.armed_remaining_ns, 0 * ns) << "test setup";
    expectContinuesAsTheKernel(stuck);
    // Come loose, its countdown running on.
    ProjectileState loose = levelRound(k_tick - 30, k_sticky);
    loose.live.armed_remaining_ns = 300'000'000 * ns;
    expectContinuesAsTheKernel(loose);
}

TEST(AdoptListingTest, ARoundListedAttachedRidesItsAgentUntilItsCountdownEnds) {
    expectContinuesAsTheKernel(attachedTo(levelRound(k_tick - 30, k_sticky), k_carrier));
}

TEST(AdoptListingTest, AnAdoptedRoundKeepsItsListedTeam) {
    Rig rig;
    rig.agents.push_back(makeAgent(-300'000.0, 0.0, k_remote_id));
    rig.agents.back().spawn.team_id = 1;
    ProjectileState listed = levelRound(k_tick - 5, k_disc);
    listed.spawn.owner_team = 2;
    rig.adopt({listed}, k_tick);
    rig.step(k_tick + 1);
    ASSERT_EQ(rig.flying(), 1U);
    EXPECT_EQ(rig.rounds.projectiles()[0].spawn.owner_team, 2);
}

TEST(AdoptListingTest, AnAdoptedRoundIsHandedToThePredictionOnceAtItsTrueTick) {
    Rig rig;
    rig.adopt({flownTo(levelRound(k_tick - 30, k_disc), k_tick, rig.map)}, k_tick);
    rig.step(k_tick - 2);  // the client's world is behind the list
    EXPECT_TRUE(rig.rounds.newRounds().empty());
    rig.step(k_tick);
    ASSERT_EQ(rig.rounds.newRounds().size(), 1U);
    EXPECT_TRUE(bytesOf(rig.rounds.newRounds()) == bytesOf(rig.rounds.projectiles()));
    rig.step(k_tick + 1);
    EXPECT_TRUE(rig.rounds.newRounds().empty());
}

TEST(AdoptListingTest, OnlyRoundsRebuiltFromEventsAreAdopted) {
    ProjectileState own = levelRound(k_tick - 5, k_disc, 1);
    own.spawn.owner = k_local_id;
    ProjectileState const flag = levelRound(k_tick - 5, k_disc, flagProjectileId(0, 1));
    ProjectileState ended = levelRound(k_tick - 5, k_disc, 2);
    ended.live.should_despawn = true;
    std::uint64_t const turret_id = game::deployableProjectileId(5, 0);
    ProjectileState const turret = levelRound(k_tick - 5, k_disc, turret_id);
    Rig rig;
    EXPECT_TRUE(rig.adopt({own, flag, ended, turret}, k_tick).empty());
    rig.step(k_tick + 1);
    ASSERT_EQ(rig.flying(), 1U);
    EXPECT_EQ(rig.rounds.projectiles()[0].spawn.id, turret_id);
}

// --- a listed round that is tracked ---

TEST(AdoptListingTest, AKnownRoundIsUnchangedByAListThatHoldsIt) {
    for (bool const attached : {false, true}) {  // the second list says attached, of a disc
        SCOPED_TRACE(attached);
        Rig rig;
        Rig twin;
        for (Rig* r : {&rig, &twin}) {
            r->ingest({fireOf(levelRound(k_tick - 8, k_disc))});
            r->step(k_tick);
        }
        ProjectileState listed = levelRound(k_tick - 8, k_disc);
        listed.live.position.z += 7'000 * mm;
        if (attached) listed = attachedTo(listed, k_carrier);
        EXPECT_TRUE(rig.adopt({listed}, k_tick).empty());
        expectSameOutputs(rig, twin);
        expectSameFrom(k_tick + 1, rig, twin);
        EXPECT_EQ(rig.flying(), 1U);
    }
}

TEST(AdoptListingTest, AKnownStickyRoundTakesTheListedAttachment) {
    Rig rig;
    rig.ingest({fireOf(levelRound(k_tick - 8, k_sticky))});
    rig.step(k_tick);
    ASSERT_EQ(rig.flying(), 1U);
    ProjectileState const listed = attachedTo(rig.rounds.projectiles()[0], k_carrier);
    EXPECT_TRUE(rig.adopt({listed}, k_tick).empty());
    rig.step(k_tick + 1);
    ASSERT_EQ(rig.flying(), 1U);
    ProjectileLive const& live = rig.rounds.projectiles()[0].live;
    EXPECT_EQ(live.motion, ProjectileMotion::k_attached);
    EXPECT_EQ(live.attached_agent, k_carrier);
    EXPECT_EQ(live.armed_remaining_ns,
              stepProjectile(listed, rig.map, tickAt(k_tick + 1)).live.armed_remaining_ns);
    Vec3Point<ExactLength> const seat =
        rig.agents[0].live.body.position + listed.live.attach_offset;
    EXPECT_QUANTITY_EQ(live.position.x, seat.x);
    EXPECT_QUANTITY_EQ(live.position.z, seat.z);
}

TEST(AdoptListingTest, ARoundAttachedAlreadyKeepsItsAttachment) {
    Rig rig;
    Rig twin;
    for (Rig* r : {&rig, &twin}) {
        r->ingest({fireOf(levelRound(k_tick - 8, k_sticky)), attachEvent(k_tick - 4)});
        r->step(k_tick);
    }
    rig.adopt({attachedTo(levelRound(k_tick - 8, k_sticky), 6)}, k_tick);
    expectSameFrom(k_tick + 1, rig, twin);
}

// It waits, hidden, where it met the agent, for the server to say that it attached.
TEST(AdoptListingTest, AListThatSaysAttachedShowsAHiddenRoundAgain) {
    Rig rig;
    ProjectileState fired = levelRound(k_tick - 30, k_sticky);
    fired.live.position = Vec3Point<ExactLength>{295'000 * mm, 0 * mm, 1'000 * mm};
    rig.ingest({fireOf(fired)});
    for (std::int64_t t = k_tick - 30; t < k_tick; ++t) {
        rig.rounds.relist();  // no prediction judges its contact
        rig.step(t);
    }
    ASSERT_EQ(rig.flying(), 0U) << "test setup: not hidden on the agent";
    rig.adopt({attachedTo(fired, k_carrier)}, k_tick);
    rig.step(k_tick + 1);
    ASSERT_EQ(rig.flying(), 1U);
    EXPECT_EQ(rig.rounds.projectiles()[0].live.motion, ProjectileMotion::k_attached);
    EXPECT_EQ(rig.rounds.projectiles()[0].live.attached_agent, k_carrier);
}

// --- a tracked round the list lacks ---

TEST(AdoptListingTest, AMissingRoundEndsOnceNoServerCanStillMakeIt) {
    for (std::int64_t const age : {k_window - 1, k_window, k_window + 1}) {
        SCOPED_TRACE(::testing::Message() << "fired " << age << " ticks before the list");
        bool const over = age >= k_window;
        Rig rig;
        rig.ingest({fireOf(levelRound(k_tick - age, k_disc))});
        rig.step(k_tick);
        ASSERT_EQ(rig.flying(), 1U);
        EXPECT_EQ(rig.adopt({}, k_tick), over ? Ids{k_round} : Ids{});
        rig.step(k_tick + 1);
        EXPECT_EQ(rig.flying(), over ? 0U : 1U);
    }
}

TEST(AdoptListingTest, TheEndedIdsComeInTrackedOrder) {
    Rig rig;
    for (std::uint64_t const id : {9U, 3U, 7U, 5U}) {
        rig.ingest({fireOf(levelRound(k_tick - k_window, k_disc, id))});
    }
    rig.step(k_tick);
    ASSERT_EQ(rig.flying(), 4U);
    EXPECT_EQ(rig.adopt({levelRound(k_tick - k_window, k_disc, 7)}, k_tick), (Ids{9, 3, 5}));
}

TEST(AdoptListingTest, AMissingRoundEndsAsByADespawnOfTheListsTick) {
    for (bool const stepped : {false, true}) {
        SCOPED_TRACE(stepped ? "published" : "never published");
        Rig listed;
        Rig told;
        for (Rig* r : {&listed, &told}) {
            r->ingest({fireOf(levelRound(k_tick - k_window, k_disc))});
            if (stepped) r->step(k_tick - 1);
        }
        EXPECT_EQ(listed.adopt({}, k_tick), Ids{k_round});
        told.ingest({eventOf(NetEventKind::k_despawn, k_tick)});
        expectSameFrom(k_tick + 1, listed, told);
        EXPECT_EQ(listed.flying(), 0U);
    }
}

TEST(AdoptListingTest, ARoundThatEndedAlreadyKeepsItsEndAndIsNotReturned) {
    // Its end event was ingested before any step saw it.
    Rig ended;
    weapon::WeaponType const bullet = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    ended.ingest(
        {fireOf(levelRound(k_tick - 40, bullet)), eventOf(NetEventKind::k_despawn, k_tick - 30)});
    EXPECT_TRUE(ended.adopt({}, k_tick).empty());
    ended.step(k_tick + 1);
    ASSERT_EQ(ended.rounds.unseenEnded().size(), 1U);
    EXPECT_EQ(ended.rounds.unseenEnded()[0].end_tick, tickAt(k_tick - 30));

    // A beam that reached its end still shows for its linger.
    Rig beam;
    Rig twin;
    for (Rig* r : {&beam, &twin}) {
        r->ingest({fireOf(
            levelRound(k_tick - k_window, referenceWeapon(weapon::ProjectileType::k_rail_slug)))});
        r->step(k_tick);
        ASSERT_EQ(r->flying(), 1U) << "test setup: no linger";
    }
    EXPECT_TRUE(beam.adopt({}, k_tick).empty());
    expectSameFrom(k_tick + 1, beam, twin);
}

// --- events before and after the list ---

TEST(AdoptListingTest, ARoundKnownToBeOverIsNotAdded) {
    GameMap const map = makeFlatMap();
    ProjectileState const fired = levelRound(k_tick - 40, k_disc);
    for (NetEventKind const kind : {NetEventKind::k_despawn, NetEventKind::k_explosion}) {
        SCOPED_TRACE(static_cast<int>(kind));
        for (bool const tracked : {false, true}) {
            SCOPED_TRACE(tracked ? "tracked until its end" : "never tracked");
            Rig rig;
            if (tracked) {
                rig.ingest({fireOf(fired)});
                rig.step(k_tick - 5);
                ASSERT_EQ(rig.flying(), 1U);
            }
            rig.ingest({eventOf(kind, k_tick - 4)});
            rig.adopt({flownTo(fired, k_tick, map)}, k_tick);
            rig.step(k_tick + 1);
            EXPECT_EQ(rig.flying(), 0U);
        }
    }
}

TEST(AdoptListingTest, ARoundThatAStepEndedIsNotAdded) {
    Rig rig;
    rig.ingest({fireOf(groundRound(k_tick - 40, k_disc))});
    for (std::int64_t t = k_tick - 40; t < k_tick; ++t) rig.step(t);
    ASSERT_EQ(rig.flying(), 0U) << "test setup: still flying";
    rig.adopt({levelRound(k_tick - 40, k_disc)}, k_tick);
    rig.step(k_tick + 1);
    EXPECT_EQ(rig.flying(), 0U);
}

TEST(AdoptListingTest, ARoundThatAnEarlierListEndedIsNotAdded) {
    Rig rig;
    rig.ingest({fireOf(levelRound(k_tick - 40, k_disc))});
    rig.step(k_tick);
    ASSERT_EQ(rig.adopt({}, k_tick), Ids{k_round});
    rig.adopt({levelRound(k_tick - 40, k_disc)}, k_tick + 1);
    rig.step(k_tick + 2);
    EXPECT_EQ(rig.flying(), 0U);
}

TEST(AdoptListingTest, AnEndIsForgottenAtTheRetention) {
    for (bool const tracked : {false, true}) {
        for (bool const forgotten : {false, true}) {
            SCOPED_TRACE(::testing::Message() << tracked << forgotten);
            Rig rig;
            if (tracked) rig.ingest({fireOf(levelRound(k_tick - 5, k_disc))});
            rig.step(k_tick);
            rig.ingest({eventOf(NetEventKind::k_despawn, k_tick)});
            std::int64_t const later = k_tick + k_retention_ticks - (forgotten ? 0 : 1);
            rig.step(later);
            rig.adopt({levelRound(later - 5, k_disc)}, later);
            rig.step(later + 1);
            EXPECT_EQ(rig.flying(), forgotten ? 1U : 0U);
        }
    }
}

TEST(AdoptListingTest, AnEndAfterTheListRemovesTheRoundAtOnce) {
    for (NetEventKind const kind : {NetEventKind::k_despawn, NetEventKind::k_explosion}) {
        SCOPED_TRACE(static_cast<int>(kind));
        Rig rig;
        rig.adopt({levelRound(k_tick - 5, k_disc)}, k_tick);
        rig.ingest({eventOf(kind, k_tick + 1)});
        rig.step(k_tick + 2);
        EXPECT_EQ(rig.flying(), 0U);
        EXPECT_TRUE(rig.rounds.presentedProjectiles().empty());
        EXPECT_TRUE(rig.rounds.unseenEnded().empty()) << "it counts as published";
        EXPECT_TRUE(rig.rounds.detonations().empty());
    }
}

TEST(AdoptListingTest, AnEarlyAttachCountsOnlyWhenItIsYoungerThanTheList) {
    for (std::int64_t const after : {-1, 0, 1}) {
        SCOPED_TRACE(::testing::Message() << "attached " << after << " ticks after the list");
        Rig rig;
        rig.ingest({attachEvent(k_tick + after)});
        rig.adopt({levelRound(k_tick - 5, k_sticky)}, k_tick);
        rig.step(k_tick + 2);
        ASSERT_EQ(rig.flying(), 1U);
        EXPECT_EQ(rig.rounds.projectiles()[0].live.motion,
                  after > 0 ? ProjectileMotion::k_attached : ProjectileMotion::k_free);
    }
}

TEST(AdoptListingTest, AFireAfterTheListWithTheOldestTickTheServerTakesIsANewRound) {
    Rig rig;
    EXPECT_TRUE(rig.adopt({}, k_tick).empty());
    rig.ingest({fireOf(levelRound(k_tick - k_window + 1, k_disc))});
    rig.step(k_tick + 1);
    EXPECT_EQ(rig.flying(), 1U);
}

// --- the order of lists ---

TEST(AdoptListingTest, AnOlderListAfterANewerOneChangesNothing) {
    Rig rig;
    rig.adopt({levelRound(k_tick - 60, k_disc)}, k_tick);
    EXPECT_TRUE(rig.adopt({levelRound(k_tick - 60, k_disc, 43)}, k_tick - 1).empty());
    rig.step(k_tick + 1);
    ASSERT_EQ(rig.flying(), 1U);
    EXPECT_EQ(rig.rounds.projectiles()[0].spawn.id, k_round);
}

TEST(AdoptListingTest, ResetForgetsTheListsTickAndTheRoundsThatAreOver) {
    Rig rig;
    rig.ingest({fireOf(levelRound(k_tick - 60, k_disc))});
    rig.step(k_tick);
    ASSERT_EQ(rig.adopt({}, k_tick), Ids{k_round});
    rig.rounds.reset();
    rig.adopt({levelRound(k_tick - 60, k_disc)}, k_tick - 10);
    rig.step(k_tick - 9);
    EXPECT_EQ(rig.flying(), 1U);
}

}  // namespace
}  // namespace unbound
