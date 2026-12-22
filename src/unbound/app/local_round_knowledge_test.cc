/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/local_round_knowledge.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "src/unbound/client/remote_explosion_feed.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/visibility/round_knowledge.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/knowledge.hpp"
#include "unbound/kinematics/round_knowledge.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/round_knowledge.hpp"

namespace unbound::app {
namespace {

// A bodiless watcher of team 1; the teammate stands at the origin, the enemy far outside every
// sphere. Positions are placed by the agent sphere's own sparse range, well inside or outside it.
constexpr KnowledgeSide k_side{1, 9};
constexpr std::uint64_t k_mate = 3;
constexpr std::uint64_t k_enemy = 4;
constexpr std::uint64_t k_disc = 10;
TickPoint const k_t0 = tickFromNanos(10'000'000'000);
constexpr NanosecondI64 k_step = std::int64_t{10'000'000} * ns;
double const k_r = k_agent_detection.sparse_range.numerical_value_in(mm);

Vec3Point<ExactLength> at(double x_mm, double y_mm = 0.0) {
    return Vec3Point<ExactLength>{std::llround(x_mm) * mm, std::llround(y_mm) * mm, 1000 * mm};
}
Vec3Point<ExactLength> const k_inside = at(k_r / 2.0);
Vec3Point<ExactLength> const k_outside = at(5.0 * k_r);

PlayerState agentAt(std::uint64_t id, std::uint8_t team, double x_mm) {
    PlayerState agent;
    agent.spawn.agent_id = id;
    agent.spawn.team_id = team;
    agent.spawn.suit_type = suit::SuitType::k_light;
    agent.live.vitals.armor = suit::describe(agent.spawn.suit_type).armor;
    agent.live.body.position = Vec3Point<ExactLength>{std::llround(x_mm) * mm, 0 * mm, 0 * mm};
    agent.live.body.prev_position = agent.live.body.position;
    return agent;
}

ProjectileState roundOf(std::uint64_t owner, std::uint8_t team, Vec3Point<ExactLength> position) {
    ProjectileState round;
    round.spawn.id = k_disc;
    round.spawn.owner = owner;
    round.spawn.owner_team = team;
    round.spawn.origin = position;
    round.live.position = position;
    round.live.prev_position = position;
    return round;
}

Explosion blastOf(std::uint64_t projectile_id, std::uint64_t owner, Vec3Point<ExactLength> position,
                  TickPoint tick) {
    Explosion e;
    e.position = position;
    e.source_weapon = weapon::WeaponType::k_disc_launcher_s;
    e.spawn_timestamp = tick;
    e.owner = owner;
    e.projectile_id = projectile_id;
    return e;
}

template <typename T>
std::shared_ptr<std::vector<T> const> published(std::vector<T> values) {
    return std::make_shared<std::vector<T> const>(std::move(values));
}

ObjectKnowledge const* entryIn(std::vector<ObjectKnowledge> const& entries, std::uint64_t id) {
    auto const it = std::ranges::find(entries, id, &ObjectKnowledge::id);
    return it == entries.end() ? nullptr : &*it;
}

// The published view, the side's agent knowledge (empty: the enemy has no quarters) and the state
// carried from call to call.
struct Scene {
    SessionView view;
    TeamKnowledge agents;
    LocalRoundKnowledge state;
    Scene() {
        view.world_tick = k_t0;
        placeMate(0.0);
        agents.side = k_side;
        agents.updated_at = k_t0;
    }
    void placeMate(double x_mm) {
        view.others =
            published<PlayerState>({agentAt(k_mate, 1, x_mm), agentAt(k_enemy, 2, 20.0 * k_r)});
    }
    void moveMateAway() { placeMate(-10.0 * k_r); }
    void rounds(std::vector<ProjectileState> r) { view.projectiles = published(std::move(r)); }
    void blasts(std::vector<Explosion> e) { view.explosions = published(std::move(e)); }
    RoundKnowledge const& step() {
        RoundKnowledge const* const result = updateLocalRoundKnowledge(&state, view, &agents);
        EXPECT_EQ(result, &state.knowledge);
        return state.knowledge;
    }
    RoundKnowledge const& stepLater() {
        view.world_tick = view.world_tick + k_step;
        return step();
    }
    [[nodiscard]] bool passed(std::uint64_t id) const {
        return std::ranges::find(state.passed_explosions, id, &PassedExplosion::projectile_id) !=
               state.passed_explosions.end();
    }
};

// --- the classes of a call ---

TEST(LocalRoundKnowledgeTest, WithoutASideTheResultIsNullAndTheStateIsUnchanged) {
    Scene scene;
    scene.view.world_epoch = 7;
    scene.rounds({roundOf(k_enemy, 2, k_inside)});
    scene.blasts({blastOf(20, k_enemy, k_inside, k_t0)});
    (void)scene.step();
    ASSERT_TRUE(scene.state.held);
    ASSERT_FALSE(scene.state.passed_explosions.empty());

    LocalRoundKnowledge const before = scene.state;
    EXPECT_EQ(updateLocalRoundKnowledge(&scene.state, scene.view, nullptr), nullptr);
    EXPECT_EQ(scene.state.knowledge, before.knowledge);
    EXPECT_EQ(scene.state.held, before.held);
    EXPECT_EQ(scene.state.world_epoch, before.world_epoch);
    EXPECT_EQ(scene.state.passed_explosions, before.passed_explosions);
}

TEST(LocalRoundKnowledgeTest, TheFirstCallHoldsTheSidesKnowledgeAsOfTheViewsTick) {
    Scene scene;
    scene.view.world_epoch = 7;
    scene.rounds({roundOf(k_enemy, 2, k_inside)});
    RoundKnowledge const& k = scene.step();
    EXPECT_EQ(k.side, k_side);
    EXPECT_EQ(k.updated_at, k_t0);
    EXPECT_TRUE(roundShown(k, scene.view.projectiles->front()));
    EXPECT_TRUE(scene.state.held);
    EXPECT_EQ(scene.state.world_epoch, 7U);
}

TEST(LocalRoundKnowledgeTest, ARepeatedCallOnTheSameViewChangesNothing) {
    Scene scene;
    scene.rounds({roundOf(k_enemy, 2, k_inside)});
    scene.blasts({blastOf(20, k_enemy, k_inside, k_t0)});
    RoundKnowledge const first = scene.step();
    EXPECT_EQ(scene.step(), first);
    EXPECT_TRUE(scene.passed(20));
}

TEST(LocalRoundKnowledgeTest, ARepeatedCallAtTheSameTickTakesInWhatIsNewInTheView) {
    Scene scene;
    (void)scene.step();
    scene.blasts({blastOf(20, k_enemy, k_inside, k_t0)});
    EXPECT_TRUE(explosionShown(scene.step(), 20));
}

TEST(LocalRoundKnowledgeTest, ALaterCallKeepsWhatWasKnownAndCarriesTheNewTick) {
    Scene scene;
    scene.rounds({roundOf(k_enemy, 2, k_inside)});
    (void)scene.step();
    scene.moveMateAway();
    RoundKnowledge const& k = scene.stepLater();
    EXPECT_EQ(k.updated_at, k_t0 + k_step);
    EXPECT_TRUE(roundShown(k, scene.view.projectiles->front()));
}

// --- starting over ---

// A round and a blast known at the first call, then a teammate too far off to sense either again:
// only what is remembered can still show them.
Scene knownThenOutOfReach() {
    Scene scene;
    scene.rounds({roundOf(k_enemy, 2, k_inside)});
    scene.blasts({blastOf(20, k_enemy, k_inside, k_t0)});
    RoundKnowledge const& k = scene.step();
    EXPECT_TRUE(roundShown(k, scene.view.projectiles->front()));
    EXPECT_TRUE(explosionShown(k, 20));
    scene.moveMateAway();
    return scene;
}

// The blast still in the view is judged afresh: it has an entry again, and is not known.
void expectStartedOver(Scene const& scene) {
    RoundKnowledge const& k = scene.state.knowledge;
    EXPECT_EQ(k.updated_at, scene.view.world_tick);
    EXPECT_FALSE(roundShown(k, scene.view.projectiles->front()));
    EXPECT_NE(entryIn(k.explosions, 20), nullptr);
    EXPECT_FALSE(explosionShown(k, 20));
    EXPECT_TRUE(scene.passed(20));
}

TEST(LocalRoundKnowledgeTest, WithoutAStartOverTheRememberedRoundAndBlastStayKnown) {
    Scene scene = knownThenOutOfReach();
    RoundKnowledge const& k = scene.stepLater();
    EXPECT_TRUE(roundShown(k, scene.view.projectiles->front()));
    EXPECT_TRUE(explosionShown(k, 20));
}

TEST(LocalRoundKnowledgeTest, AChangedWorldEpochStartsOver) {
    Scene scene = knownThenOutOfReach();
    scene.view.world_epoch += 1;
    (void)scene.stepLater();
    expectStartedOver(scene);
    EXPECT_EQ(scene.state.world_epoch, scene.view.world_epoch);
}

TEST(LocalRoundKnowledgeTest, AChangedWorldEpochDropsTheEntriesOfWhatIsNoLongerInTheView) {
    Scene scene = knownThenOutOfReach();
    scene.rounds({});
    scene.blasts({});
    ASSERT_NE(entryIn(scene.stepLater().rounds, k_disc), nullptr) << "kept within the epoch";
    scene.view.world_epoch += 1;
    RoundKnowledge const& k = scene.stepLater();
    EXPECT_TRUE(k.rounds.empty());
    EXPECT_TRUE(k.explosions.empty());
}

TEST(LocalRoundKnowledgeTest, ATickGoingBackKeepsWhatWasKnownAndCarriesTheEarlierTick) {
    Scene scene = knownThenOutOfReach();
    scene.view.world_tick = k_t0 - k_step;
    RoundKnowledge const& k = scene.step();
    EXPECT_EQ(k.updated_at, k_t0 - k_step);
    EXPECT_TRUE(roundShown(k, scene.view.projectiles->front()));
    EXPECT_TRUE(explosionShown(k, 20));
}

TEST(LocalRoundKnowledgeTest, AnotherSideStartsOver) {
    Scene scene = knownThenOutOfReach();
    scene.agents.side = KnowledgeSide{3, 9};  // a team with no agent, so no sphere
    (void)scene.stepLater();
    expectStartedOver(scene);
    EXPECT_EQ(scene.state.knowledge.side, scene.agents.side);
}

// --- a pause, a respawn and an earlier tick within one world ---

DeployableState mineAt(std::uint64_t id, Vec3Point<ExactLength> center) {
    DeployableState mine;
    mine.spawn.id = id;
    mine.spawn.kind = DeployableKind::k_mine;
    mine.spawn.owner = k_enemy;
    mine.spawn.team_id = 2;
    mine.live.center = center;
    return mine;
}

// Enemy mine 1 found at the first call and mine 2 never, then the teammate out of reach of both.
struct MineScene {
    Scene scene;
    DeployableState const found = mineAt(1, k_inside);
    DeployableState const unfound = mineAt(2, k_outside);
    MineScene() {
        scene.view.world_epoch = 7;
        place({found, unfound});
        EXPECT_TRUE(deployableShown(scene.step(), found));
        EXPECT_FALSE(deployableShown(scene.state.knowledge, unfound));
        scene.moveMateAway();
    }
    void place(std::vector<DeployableState> mines) {
        scene.view.deployables = published(std::move(mines));
    }
    // `calls` frames without a side, the world going on.
    void pause(int calls) {
        for (int call = 0; call < calls; ++call) {
            scene.view.world_tick = scene.view.world_tick + k_step;
            EXPECT_EQ(updateLocalRoundKnowledge(&scene.state, scene.view, nullptr), nullptr);
        }
    }
    void expectOnlyTheFoundOneIsShown() {
        RoundKnowledge const& k = scene.state.knowledge;
        EXPECT_EQ(k.updated_at, scene.view.world_tick);
        EXPECT_TRUE(deployableShown(k, found));
        EXPECT_FALSE(deployableShown(k, unfound));
    }
};

TEST(LocalRoundKnowledgeTest, AFoundMineIsStillKnownAfterAPauseAndAnUnfoundOneIsNot) {
    MineScene m;
    // Longer than an entry outlives its object: the mine is in the world all along.
    m.pause(1);
    m.scene.view.world_tick = m.scene.view.world_tick + 2 * visibility::k_round_knowledge_retention;
    m.pause(1);
    (void)m.scene.stepLater();
    m.expectOnlyTheFoundOneIsShown();
}

TEST(LocalRoundKnowledgeTest, AFoundMineIsStillKnownInANewRoundEpoch) {
    MineScene m;
    m.scene.view.round_epoch += 1;
    (void)m.scene.stepLater();
    m.expectOnlyTheFoundOneIsShown();
}

TEST(LocalRoundKnowledgeTest, AFoundMineIsStillKnownAtAnEarlierTickAndAfterIt) {
    MineScene m;
    m.scene.view.world_tick = k_t0 - 3 * k_step;
    (void)m.scene.step();
    m.expectOnlyTheFoundOneIsShown();
    (void)m.scene.stepLater();
    m.expectOnlyTheFoundOneIsShown();
}

TEST(LocalRoundKnowledgeTest, AFoundMineIsUnknownInANewWorldAlsoAfterAPause) {
    for (bool const paused : {false, true}) {
        MineScene m;
        if (paused) m.pause(3);
        m.scene.view.world_epoch += 1;
        EXPECT_FALSE(deployableShown(m.scene.stepLater(), m.found)) << paused;
    }
}

TEST(LocalRoundKnowledgeTest, AFoundMineIsUnknownToAnotherSideAfterAPause) {
    MineScene m;
    m.pause(3);
    m.scene.agents.side = KnowledgeSide{3, 9};
    EXPECT_FALSE(deployableShown(m.scene.stepLater(), m.found));
}

TEST(LocalRoundKnowledgeTest, AMineDestroyedInAPauseHasNoEntryOnceItsRetentionHasPassed) {
    MineScene m;
    m.place({m.unfound});
    m.pause(1);
    m.scene.view.world_tick = m.scene.view.world_tick + visibility::k_round_knowledge_retention;
    RoundKnowledge const& k = m.scene.stepLater();
    EXPECT_EQ(entryIn(k.deployables, m.found.spawn.id), nullptr);
    EXPECT_NE(entryIn(k.deployables, m.unfound.spawn.id), nullptr);
}

// --- rounds ---

TEST(LocalRoundKnowledgeTest, AnOwnTeamsRoundIsKnownWhereverItIs) {
    Scene scene;
    scene.rounds({roundOf(k_mate, 1, k_outside)});
    ObjectKnowledge const* entry = entryIn(scene.step().rounds, k_disc);
    ASSERT_NE(entry, nullptr);
    EXPECT_FALSE(entry->subject);
    EXPECT_TRUE(entry->known);
}

TEST(LocalRoundKnowledgeTest, AnEnemyRoundOfAKnownOwnerIsKnownFromAgentKnowledgeOlderThanTheView) {
    Scene scene;
    AgentKnowledge owner;
    owner.agent_id = k_enemy;
    owner.gathered = k_info_quarter_duration;
    scene.agents.agents = {owner};
    scene.agents.updated_at = k_t0 - k_step;
    scene.rounds({roundOf(k_enemy, 2, k_outside)});
    ObjectKnowledge const* entry = entryIn(scene.step().rounds, k_disc);
    ASSERT_NE(entry, nullptr);
    EXPECT_TRUE(entry->subject);
    EXPECT_TRUE(entry->known);
}

TEST(LocalRoundKnowledgeTest, AnEnemyRoundIsKnownOnceItEntersATeammatesSphereAndStaysKnown) {
    Scene scene;
    ProjectileState round = roundOf(k_enemy, 2, k_outside);
    scene.rounds({round});
    EXPECT_FALSE(roundShown(scene.step(), round));
    round.live.position = k_inside;
    scene.rounds({round});
    EXPECT_TRUE(roundShown(scene.stepLater(), round));
    round.live.position = at(k_r / 2.0, 5.0 * k_r);
    scene.rounds({round});
    EXPECT_TRUE(roundShown(scene.stepLater(), round)) << "outside again";
    EXPECT_TRUE(roundShown(scene.stepLater(), round));
}

TEST(LocalRoundKnowledgeTest, AnEnemyRoundThatNeverMeetsASphereIsNeverKnown) {
    Scene scene;
    ProjectileState round = roundOf(k_enemy, 2, k_outside);
    for (int k = 0; k < 20; ++k) {
        round.live.position = at(5.0 * k_r, 0.2 * k_r * k);
        scene.rounds({round});
        EXPECT_FALSE(roundShown(scene.stepLater(), round)) << "call " << k;
    }
}

// --- what of the view counts as the side's senses ---

TEST(LocalRoundKnowledgeTest, TheLocalBodySensesOnlyWhileThePlayerHasOne) {
    Scene scene;
    scene.moveMateAway();
    scene.view.local.state = agentAt(k_side.agent_id, 1, 0.0);
    ProjectileState const round = roundOf(k_enemy, 2, k_inside);
    scene.rounds({round});
    scene.view.local.has_body = false;
    EXPECT_FALSE(roundShown(scene.step(), round));
    scene.view.local.has_body = true;
    EXPECT_TRUE(roundShown(scene.stepLater(), round));
}

TEST(LocalRoundKnowledgeTest, AnEnemyRoundAtTheSidesFlagStandIsKnown) {
    Vec3Point<ExactLength> const stand = at(0.0, 100.0 * k_r);
    ProjectileState const round = roundOf(k_enemy, 2, stand);
    Scene without;
    without.rounds({round});
    EXPECT_FALSE(roundShown(without.step(), round));

    Scene with;
    FlagState flag;
    flag.spawn.team_id = 1;
    flag.spawn.stand = stand;
    with.view.flags = published<FlagState>({flag});
    with.rounds({round});
    EXPECT_TRUE(roundShown(with.step(), round));
}

TEST(LocalRoundKnowledgeTest, OfTwoEnemyMinesOnlyTheOneInsideASphereIsKnown) {
    DeployableState near;
    near.spawn.id = 1;
    near.spawn.kind = DeployableKind::k_mine;
    near.spawn.owner = k_enemy;
    near.spawn.team_id = 2;
    near.live.center = k_inside;
    DeployableState far = near;
    far.spawn.id = 2;
    far.live.center = k_outside;
    Scene scene;
    scene.view.deployables = published<DeployableState>({near, far});
    RoundKnowledge const& k = scene.step();
    EXPECT_TRUE(deployableShown(k, near));
    EXPECT_FALSE(deployableShown(k, far));
}

// --- explosions ---

TEST(LocalRoundKnowledgeTest, AnEnemyBlastInsideASphereIsKnownOnTheFirstCallThatHoldsIt) {
    Scene scene;
    (void)scene.step();
    TickPoint const blast_tick = k_t0 + k_step;
    scene.blasts({blastOf(20, k_enemy, k_inside, blast_tick)});
    RoundKnowledge const& k = scene.stepLater();
    EXPECT_TRUE(explosionShown(k, 20));
    ObjectKnowledge const* entry = entryIn(k.explosions, 20);
    ASSERT_NE(entry, nullptr);
    EXPECT_TRUE(entry->subject);
    EXPECT_EQ(entry->owner, k_enemy);
    EXPECT_EQ(entry->last_position.x, k_inside.x);
    EXPECT_EQ(entry->last_seen, blast_tick);
}

TEST(LocalRoundKnowledgeTest, ABlastOutsideEverySphereIsKnownWhenItsRoundWasKnownBefore) {
    Scene scene;
    scene.rounds({roundOf(k_enemy, 2, k_inside)});
    ASSERT_TRUE(roundShown(scene.step(), scene.view.projectiles->front()));
    scene.rounds({});
    scene.blasts({blastOf(k_disc, k_enemy, k_outside, k_t0 + k_step)});
    EXPECT_TRUE(explosionShown(scene.stepLater(), k_disc));
}

TEST(LocalRoundKnowledgeTest, ABlastOutsideEverySphereWithNothingKnownIsNotKnown) {
    Scene scene;
    scene.rounds({roundOf(k_enemy, 2, k_outside)});
    ASSERT_FALSE(roundShown(scene.step(), scene.view.projectiles->front()));
    scene.rounds({});
    scene.blasts({blastOf(k_disc, k_enemy, k_outside, k_t0 + k_step)});
    EXPECT_FALSE(explosionShown(scene.stepLater(), k_disc));
}

// A second judgement would read the teammate's new place, so the entry would change.
TEST(LocalRoundKnowledgeTest, AKnownBlastHeldOverThreeCallsKeepsItsFirstEntry) {
    Scene scene;
    scene.blasts({blastOf(20, k_enemy, k_inside, k_t0)});
    RoundKnowledge const& k = scene.step();
    ASSERT_NE(entryIn(k.explosions, 20), nullptr);
    ObjectKnowledge const first = *entryIn(k.explosions, 20);
    ASSERT_TRUE(first.known);
    scene.moveMateAway();
    for (int call = 2; call <= 3; ++call) {
        (void)scene.stepLater();
        EXPECT_TRUE(scene.passed(20));
        ASSERT_NE(entryIn(k.explosions, 20), nullptr) << "call " << call;
        EXPECT_EQ(*entryIn(k.explosions, 20), first) << "call " << call;
    }
}

TEST(LocalRoundKnowledgeTest, AnUnknownBlastStaysUnknownWhenATeammateReachesItLater) {
    Scene scene;
    scene.moveMateAway();
    scene.blasts({blastOf(20, k_enemy, k_inside, k_t0)});
    EXPECT_FALSE(explosionShown(scene.step(), 20));
    scene.placeMate(0.0);
    EXPECT_FALSE(explosionShown(scene.stepLater(), 20));
    EXPECT_FALSE(explosionShown(scene.stepLater(), 20));
}

TEST(LocalRoundKnowledgeTest, ANewBlastIsJudgedWhileAnOlderOneIsStillInTheView) {
    Scene scene;
    Explosion const older = blastOf(20, k_enemy, k_outside, k_t0);
    scene.blasts({older});
    (void)scene.step();
    scene.blasts({older, blastOf(15, k_enemy, k_inside, k_t0 + k_step)});
    RoundKnowledge const& k = scene.stepLater();
    EXPECT_FALSE(explosionShown(k, 20));
    EXPECT_TRUE(explosionShown(k, 15));
    EXPECT_TRUE(scene.passed(20));
    EXPECT_TRUE(scene.passed(15));
    scene.blasts({});
    (void)scene.stepLater();
    EXPECT_TRUE(scene.state.passed_explosions.empty()) << "the ids of the last view only";
}

// --- one id, two blasts ---

void expectEntryIsOf(RoundKnowledge const& k, Explosion const& blast, bool known) {
    ObjectKnowledge const* entry = entryIn(k.explosions, blast.projectile_id);
    ASSERT_NE(entry, nullptr);
    EXPECT_EQ(entry->last_position.x, blast.position.x);
    EXPECT_EQ(entry->last_position.y, blast.position.y);
    EXPECT_EQ(entry->last_position.z, blast.position.z);
    EXPECT_EQ(entry->last_seen, blast.spawn_timestamp);
    EXPECT_EQ(entry->known, known);
}

// A joiner's feed: the led blast, then the server's of the same round far from it, drawn beside it.
TEST(LocalRoundKnowledgeTest, TheServersBlastFarFromTheLedOneReplacesItsEntryForGood) {
    for (bool const led_inside : {false, true}) {
        SCOPED_TRACE(led_inside ? "led inside, server's outside" : "led outside, server's inside");
        Scene scene;
        RemoteExplosionFeed feed;
        Explosion const led = blastOf(20, k_enemy, led_inside ? k_inside : k_outside, k_t0);
        feed.lead(20, led);
        scene.blasts(feed.presented(scene.view.world_tick));
        expectEntryIsOf(scene.step(), led, led_inside);

        Explosion const corrected =
            blastOf(20, k_enemy, led_inside ? k_outside : k_inside, k_t0 + k_step);
        NetGameEvent event;
        event.kind = NetEventKind::k_explosion;
        event.tick = corrected.spawn_timestamp;
        event.owner = corrected.owner;
        event.projectile_id = corrected.projectile_id;
        event.weapon = corrected.source_weapon;
        event.position = corrected.position;
        feed.ingest({event});
        // Later calls hold both blasts too: neither is passed again, so the entry stays the last's.
        for (int call = 2; call <= 4; ++call) {
            SCOPED_TRACE(call);
            scene.blasts(feed.presented(scene.view.world_tick + k_step));
            ASSERT_EQ(scene.view.explosions->size(), 2U) << "test setup: both are drawn";
            expectEntryIsOf(scene.stepLater(), corrected, !led_inside);
        }
    }
}

TEST(LocalRoundKnowledgeTest, OfTwoNewBlastsWithOneIdTheLastInTheViewGivesTheEntryForGood) {
    for (bool const last_inside : {false, true}) {
        SCOPED_TRACE(last_inside ? "last inside" : "last outside");
        Scene scene;
        Explosion const first = blastOf(20, k_enemy, last_inside ? k_outside : k_inside, k_t0);
        Explosion const last = blastOf(20, k_enemy, last_inside ? k_inside : k_outside, k_t0);
        scene.blasts({first, last});
        expectEntryIsOf(scene.step(), last, last_inside);
        // The last one leaves the view first: the other was passed with it and is not judged now.
        scene.blasts({first});
        expectEntryIsOf(scene.stepLater(), last, last_inside);
    }
}

TEST(LocalRoundKnowledgeTest, ABlastWithARewrittenTimestampIsNotPassedAgain) {
    Scene scene;
    Explosion const blast = blastOf(20, k_enemy, k_inside, k_t0);
    scene.blasts({blast});
    expectEntryIsOf(scene.step(), blast, true);
    scene.moveMateAway();
    for (int call = 2; call <= 3; ++call) {
        Explosion restamped = blast;
        restamped.spawn_timestamp = scene.view.world_tick + k_step;
        scene.blasts({restamped});
        expectEntryIsOf(scene.stepLater(), blast, true);
    }
}

TEST(LocalRoundKnowledgeTest, ABlastMovedAlongAnyOneAxisIsAnotherBlast) {
    Vec3<ExactLength> const offsets[] = {
        {1 * mm, 0 * mm, 0 * mm}, {0 * mm, 1 * mm, 0 * mm}, {0 * mm, 0 * mm, 1 * mm}};
    for (Vec3<ExactLength> const& offset : offsets) {
        Scene scene;
        Explosion const first = blastOf(20, k_enemy, k_inside, k_t0);
        scene.blasts({first});
        (void)scene.step();
        Explosion moved = first;
        moved.position.x += offset.x;
        moved.position.y += offset.y;
        moved.position.z += offset.z;
        scene.blasts({first, moved});
        expectEntryIsOf(scene.stepLater(), moved, true);
    }
}

// --- id 0 is an ordinary id ---

TEST(LocalRoundKnowledgeTest, AnEnemyBlastOfOwner0AndRound0IsJudgedLikeAnyOther) {
    for (bool const inside : {true, false}) {
        SCOPED_TRACE(inside ? "inside" : "outside");
        Scene scene;
        scene.view.others =
            published<PlayerState>({agentAt(0, 2, 20.0 * k_r), agentAt(k_mate, 1, 0.0)});
        scene.blasts({blastOf(0, 0, inside ? k_inside : k_outside, k_t0)});
        RoundKnowledge const& k = scene.step();
        ObjectKnowledge const* entry = entryIn(k.explosions, 0);
        ASSERT_NE(entry, nullptr);
        EXPECT_EQ(entry->owner, 0U);
        EXPECT_EQ(entry->team_id, 2);
        EXPECT_TRUE(entry->subject);
        EXPECT_EQ(explosionShown(k, 0), inside);

        // Passed once, like any id: the teammate changing place does not judge it again.
        scene.view.others = published<PlayerState>(
            {agentAt(0, 2, 20.0 * k_r), agentAt(k_mate, 1, (inside ? -10.0 : 5.0) * k_r)});
        EXPECT_EQ(explosionShown(scene.stepLater(), 0), inside);
        EXPECT_TRUE(scene.passed(0));
    }
}

TEST(LocalRoundKnowledgeTest, TheLocalPlayersOwnBlastOfOwner0AndRound0IsKnownWhereverItIs) {
    Scene scene;
    scene.agents.side = KnowledgeSide{1, 0};
    scene.view.local.has_body = true;
    scene.view.local.state = agentAt(0, 1, 0.0);
    scene.blasts({blastOf(0, 0, k_outside, k_t0)});
    RoundKnowledge const& k = scene.step();
    ObjectKnowledge const* entry = entryIn(k.explosions, 0);
    ASSERT_NE(entry, nullptr);
    EXPECT_EQ(entry->owner, 0U);
    EXPECT_FALSE(entry->subject);
    EXPECT_TRUE(explosionShown(k, 0));
    EXPECT_TRUE(scene.passed(0));
}

}  // namespace
}  // namespace unbound::app
