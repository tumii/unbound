/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// GameClient with RemoteRoundSource::k_feed: remote agents' rounds enter the prediction only
// through addRemoteRounds, survive every snapshot apply from the predicted history, end through
// endRound, and never kill in the prediction (the kill guard); PredictedTick::fed_round_contacts.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/client/game_client.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

constexpr std::uint64_t k_ego = 0;
constexpr std::uint64_t k_a = 1;  // the remote shooter
constexpr std::uint64_t k_b = 2;  // a standing remote
constexpr std::uint64_t k_disc_id = (k_a << 32) | 1;
constexpr int k_join = 10;
constexpr int k_ticks = 60;

// The ego at x = 0, A 8 m to +x, B 8 m to -x, all standing on the floor.
WorldState threeAgents() {
    WorldState w;
    for (auto const& [id, x] :
         {std::pair{k_ego, 0.0}, std::pair{k_a, 8000.0}, std::pair{k_b, -8000.0}}) {
        PlayerState a = makeAgent(x, 0.0, id);
        a.live.body.grounded = true;
        w.agents.push_back(a);
    }
    return w;
}

PlayerState const* agentOf(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

PlayerState& agentRef(WorldState& w, std::uint64_t id) {
    for (PlayerState& a : w.agents) {
        if (a.spawn.agent_id == id) return a;
    }
    ADD_FAILURE() << "no agent " << id;
    return w.agents.front();
}

std::size_t roundCount(WorldState const& w, std::uint64_t id) {
    return static_cast<std::size_t>(
        std::count_if(w.projectiles.begin(), w.projectiles.end(),
                      [id](ProjectileState const& p) { return p.spawn.id == id; }));
}

bool hasRound(WorldState const& w, std::uint64_t id) { return roundCount(w, id) > 0; }

std::vector<std::uint64_t> roundIds(WorldState const& w) {
    std::vector<std::uint64_t> ids;
    for (ProjectileState const& p : w.projectiles) ids.push_back(p.spawn.id);
    return ids;
}

ProjectileState roundAt(std::uint64_t owner, std::uint64_t id, weapon::WeaponType w,
                        Vec3Point<ExactLength> position, Vec3<ExactSpeed> velocity,
                        TickPoint tick) {
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.owner = owner;
    p.spawn.weapon = w;
    p.spawn.spawn_timestamp = tick;
    p.spawn.origin = position;
    p.live.position = position;
    p.live.prev_position = position;
    p.live.velocity = velocity;
    return p;
}

// A disc of `owner` falling onto the floor 700 mm to the +x side of `target`'s feet.
ProjectileState discAtFeet(PlayerState const& target, std::uint64_t owner, std::uint64_t id,
                           TickPoint tick) {
    Vec3Point<ExactLength> const at{target.live.body.position.x + 700 * mm,
                                    target.live.body.position.y, 400 * mm};
    return roundAt(owner, id, weapon::WeaponType::k_disc_launcher_m, at,
                   Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -6000 * mm / s}, tick);
}

// A round of `w` fired at `target`'s capsule centre from 1.5 m on its -x side, along +x.
ProjectileState roundInto(PlayerState const& target, std::uint64_t owner, std::uint64_t id,
                          weapon::WeaponType w, TickPoint tick) {
    ExactLength const centre = exactLengthFromMm(
        std::llround(suitCapsule(target.spawn.suit_type).heightMm().numerical_value_in(mm) / 2.0));
    Vec3Point<ExactLength> const at{target.live.body.position.x - 1500 * mm,
                                    target.live.body.position.y,
                                    target.live.body.position.z + centre};
    return roundAt(owner, id, w, at, Vec3<ExactSpeed>{40'000 * mm / s, 0 * mm / s, 0 * mm / s},
                   tick);
}

// A disc flying high and slowly along -x far from every agent.
ProjectileState farDisc(std::uint64_t owner, std::uint64_t id, TickPoint tick) {
    return roundAt(owner, id, weapon::WeaponType::k_disc_launcher_m,
                   Vec3Point<ExactLength>{-30'000 * mm, 0 * mm, 6'000 * mm},
                   Vec3<ExactSpeed>{-5'000 * mm / s, 0 * mm / s, 0 * mm / s}, tick);
}

GameClient feedClient(WorldState const& initial, std::size_t capacity = 512) {
    GameClient c(makeFlatMap(), k_ego, initial, capacity);
    c.setRemoteRoundSource(RemoteRoundSource::k_feed);
    return c;
}

void addOne(GameClient& c, ProjectileState const& p) {
    std::vector<ProjectileState> const one{p};
    c.addRemoteRounds(one);
}

void expectSameWorld(WorldState const& got, WorldState const& want, char const* what) {
    EXPECT_EQ(worldSignature(got), worldSignature(want)) << what;
    EXPECT_EQ(roundIds(got), roundIds(want)) << what;
}

WorldState lean(WorldState w) {
    w.projectiles.clear();
    w.explosions.clear();
    return w;
}

// ---- isRemoteAgentRound -------------------------------------------------------------------------

TEST(RemoteAgentRound, AnAgentMintedRoundOfAnotherOwnerIsRemote) {
    TickPoint const t = tickFromNanos(0);
    ProjectileState const remote = farDisc(k_a, k_disc_id, t);
    EXPECT_TRUE(isRemoteAgentRound(remote, k_ego));
    EXPECT_FALSE(isRemoteAgentRound(farDisc(k_ego, k_disc_id, t), k_ego)) << "own";
    EXPECT_FALSE(isRemoteAgentRound(remote, k_a)) << "own from A's view";
    EXPECT_FALSE(
        isRemoteAgentRound(farDisc(k_a, game::k_deployable_projectile_id_flag | 5, t), k_ego));
    EXPECT_FALSE(isRemoteAgentRound(farDisc(k_a, k_flag_projectile_id_flag | 5, t), k_ego));
    ProjectileState slug = remote;
    slug.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_rail_slug);
    EXPECT_TRUE(isRemoteAgentRound(slug, k_ego)) << "the body is not tested";
}

// ---- setRemoteRoundSource -----------------------------------------------------------------------

TEST(RemoteRoundSourceTest, SnapshotsIsTheDefault) {
    GameClient c(makeFlatMap(), k_ego, threeAgents(), 64);
    EXPECT_EQ(c.remoteRoundSource(), RemoteRoundSource::k_snapshots);
    c.setRemoteRoundSource(RemoteRoundSource::k_feed);
    EXPECT_EQ(c.remoteRoundSource(), RemoteRoundSource::k_feed);
}

WorldState withEveryKindOfRound() {
    WorldState w = threeAgents();
    TickPoint const t = w.tick;
    w.projectiles.push_back(farDisc(k_a, k_disc_id, t));
    w.projectiles.push_back(farDisc(k_ego, 7, t));
    w.projectiles.push_back(farDisc(k_a, game::k_deployable_projectile_id_flag | 8, t));
    w.projectiles.push_back(farDisc(k_a, k_flag_projectile_id_flag | 9, t));
    w.projectiles.push_back(farDisc(k_b, (k_b << 32) | 1, t));
    return w;
}

TEST(RemoteRoundSourceTest, FeedRemovesRemoteAgentRoundsAndKeepsOwnTurretAndFlagRounds) {
    GameClient c(makeFlatMap(), k_ego, withEveryKindOfRound(), 64);
    c.setRemoteRoundSource(RemoteRoundSource::k_feed);
    EXPECT_FALSE(hasRound(c.state(), k_disc_id));
    EXPECT_FALSE(hasRound(c.state(), (k_b << 32) | 1));
    EXPECT_TRUE(hasRound(c.state(), 7));
    EXPECT_TRUE(hasRound(c.state(), game::k_deployable_projectile_id_flag | 8));
    EXPECT_TRUE(hasRound(c.state(), k_flag_projectile_id_flag | 9));
}

TEST(RemoteRoundSourceTest, ARepeatCallAndTheWayBackToSnapshotsLeaveStateUnchanged) {
    GameClient c(makeFlatMap(), k_ego, withEveryKindOfRound(), 64);
    c.setRemoteRoundSource(RemoteRoundSource::k_feed);
    addOne(c, farDisc(k_a, k_disc_id + 1, c.tick()));
    WorldState const fed = c.state();
    c.setRemoteRoundSource(RemoteRoundSource::k_feed);
    expectSameWorld(c.state(), fed, "repeat k_feed");
    c.setRemoteRoundSource(RemoteRoundSource::k_snapshots);
    expectSameWorld(c.state(), fed, "back to k_snapshots");
    EXPECT_TRUE(hasRound(c.state(), k_disc_id + 1));

    GameClient plain(makeFlatMap(), k_ego, withEveryKindOfRound(), 64);
    WorldState const before = plain.state();
    plain.setRemoteRoundSource(RemoteRoundSource::k_snapshots);
    expectSameWorld(plain.state(), before, "repeat k_snapshots");
}

// ---- addRemoteRounds ----------------------------------------------------------------------------

TEST(AddRemoteRounds, AnAddedRoundIsInStateAndSteppedByTheNextPredict) {
    GameClient c = feedClient(threeAgents());
    ProjectileState const disc = farDisc(k_a, k_disc_id, c.tick());
    addOne(c, disc);
    ASSERT_EQ(roundCount(c.state(), k_disc_id), 1U);

    // The same round in the starting world of a client that never joins.
    WorldState with = threeAgents();
    with.projectiles.push_back(disc);
    GameClient twin(makeFlatMap(), k_ego, with, 512);
    for (int i = 0; i < 5; ++i) {
        (void)c.predict(PlayerInputState{});
        (void)twin.predict(PlayerInputState{});
        expectSameWorld(c.state(), twin.state(), "stepped as a held round");
    }
    EXPECT_NE(c.state().projectiles.back().live.position.x, disc.live.position.x);
}

void expectIgnored(GameClient& c, ProjectileState const& p, char const* what) {
    WorldState const before = c.state();
    addOne(c, p);
    expectSameWorld(c.state(), before, what);
}

TEST(AddRemoteRounds, EveryExcludedRoundIsIgnored) {
    GameClient c = feedClient(threeAgents());
    for (int i = 0; i < 3; ++i) (void)c.predict(PlayerInputState{});
    TickPoint const now = c.tick();
    expectIgnored(c, farDisc(k_ego, 7, now), "own round");
    expectIgnored(c, farDisc(k_a, game::k_deployable_projectile_id_flag | 8, now), "turret");
    expectIgnored(c, farDisc(k_a, k_flag_projectile_id_flag | 9, now), "flag");
    ProjectileState slug = farDisc(k_a, k_disc_id + 2, now);
    slug.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_rail_slug);
    expectIgnored(c, slug, "beam");
    ProjectileState mine = farDisc(k_a, k_disc_id + 3, now);
    mine.spawn.weapon = weapon::WeaponType::k_mine_explosive;
    expectIgnored(c, mine, "hover mine in flight");
    mine.live.motion = ProjectileMotion::k_hover;
    expectIgnored(c, mine, "settled hover mine");
    expectIgnored(c, farDisc(k_a, k_disc_id + 4, tickFromNanos(toNanos(now) + k_test_tick_ns)),
                  "fired after state().tick");

    addOne(c, farDisc(k_a, k_disc_id, now));
    ASSERT_EQ(roundCount(c.state(), k_disc_id), 1U);
    expectIgnored(c, farDisc(k_a, k_disc_id, now), "id already held");

    ProjectileState const ended = farDisc(k_a, k_disc_id + 5, now);
    c.endRound(ended.spawn.id, now);
    expectIgnored(c, ended, "id with an endRound entry");
}

TEST(AddRemoteRounds, OneCallWithTheSameIdTwiceAddsItOnce) {
    GameClient c = feedClient(threeAgents());
    std::vector<ProjectileState> const twice{farDisc(k_a, k_disc_id, c.tick()),
                                             farDisc(k_a, k_disc_id, c.tick())};
    c.addRemoteRounds(twice);
    EXPECT_EQ(roundCount(c.state(), k_disc_id), 1U);
}

TEST(AddRemoteRounds, WithSnapshotsItChangesNothing) {
    GameClient c(makeFlatMap(), k_ego, threeAgents(), 64);
    expectIgnored(c, farDisc(k_a, k_disc_id, c.tick()), "k_snapshots");
}

// ---- applySnapshot with k_feed: the predicted history is the remote rounds' source ------------

// The uninterrupted prediction: a disc of A joined at k_join bursting at the ego's feet; worlds[t]
// is state() at tick index t.
struct FeedRun {
    GameClient client;
    std::vector<WorldState> worlds;
    int burst = -1;  // the first tick index whose state lacks the disc
};

FeedRun runFeed(int ticks = k_ticks) {
    FeedRun run{feedClient(threeAgents()), {}};
    for (int t = 0; t <= ticks; ++t) {
        if (t == k_join) {
            addOne(run.client, discAtFeet(*agentOf(run.client.state(), k_ego), k_a, k_disc_id,
                                          run.client.tick()));
        }
        run.worlds.push_back(run.client.state());
        if (t > k_join && run.burst < 0 && !hasRound(run.client.state(), k_disc_id)) {
            run.burst = t;
        }
        if (t < ticks) (void)run.client.predict(PlayerInputState{});
    }
    return run;
}

enum class Apply { k_lean, k_full, k_incomplete };

void applyAt(GameClient& c, WorldState const& at_s, Apply kind) {
    switch (kind) {
        case Apply::k_lean:
            c.applySnapshot(lean(at_s), false);
            break;
        case Apply::k_full:
            c.applySnapshot(at_s, true);
            break;
        case Apply::k_incomplete: {
            WorldState w = lean(at_s);
            std::erase_if(w.agents, [](PlayerState const& a) { return a.spawn.agent_id == k_b; });
            c.applySnapshot(w, false, k_every_action_received, false);
            break;
        }
    }
}

TEST(FeedApply, TheJoinedDiscPushesTheEgoAtItsBurst) {
    FeedRun const run = runFeed();
    ASSERT_GT(run.burst, k_join) << "test setup: the disc bursts";
    GameClient plain = feedClient(threeAgents());
    for (int t = 0; t < run.burst; ++t) (void)plain.predict(PlayerInputState{});
    PlayerState const* pushed = agentOf(run.worlds[static_cast<std::size_t>(run.burst)], k_ego);
    PlayerState const* still = agentOf(plain.state(), k_ego);
    ASSERT_NE(pushed, nullptr);
    ASSERT_NE(still, nullptr);
    EXPECT_NE(worldSignature(run.worlds[static_cast<std::size_t>(run.burst)]),
              worldSignature(plain.state()));
    EXPECT_TRUE(pushed->live.body.velocity.x != still->live.body.velocity.x ||
                pushed->live.body.velocity.z != still->live.body.velocity.z)
        << "the blast moves the ego";
}

TEST(FeedApply, EveryApplyOfThePredictedWorldBeforeAtOrAfterTheJoinChangesNothing) {
    FeedRun const probe = runFeed();
    ASSERT_GT(probe.burst, k_join + 3) << "test setup";
    for (int const s : {k_join - 3, k_join, k_join + 2, probe.burst + 2}) {
        for (Apply const kind : {Apply::k_lean, Apply::k_full, Apply::k_incomplete}) {
            FeedRun run = runFeed();
            WorldState const before = run.client.state();
            applyAt(run.client, run.worlds[static_cast<std::size_t>(s)], kind);
            SCOPED_TRACE(::testing::Message()
                         << "S index " << s << " kind " << static_cast<int>(kind));
            expectSameWorld(run.client.state(), before, "apply");
            EXPECT_QUANTITY_EQ(agentOf(run.client.state(), k_ego)->live.body.velocity.x,
                               agentOf(before, k_ego)->live.body.velocity.x);
            // Predicting on stays with the uninterrupted twin.
            FeedRun twin = runFeed();
            for (int i = 0; i < 5; ++i) {
                (void)run.client.predict(PlayerInputState{});
                (void)twin.client.predict(PlayerInputState{});
            }
            expectSameWorld(run.client.state(), twin.client.state(), "after the apply");
        }
    }
}

TEST(FeedApply, AFullSnapshotsRemoteRoundsAreIgnored) {
    int const s = k_join + 2;
    for (bool const extra : {false, true}) {
        FeedRun run = runFeed();
        WorldState snap = run.worlds[static_cast<std::size_t>(s)];
        ASSERT_TRUE(hasRound(snap, k_disc_id)) << "test setup";
        if (extra) {
            snap.projectiles.push_back(farDisc(k_b, (k_b << 32) | 9, snap.tick));
        } else {
            // A remote round that differs from the prediction's.
            for (ProjectileState& p : snap.projectiles) {
                if (p.spawn.id == k_disc_id) p.live.position.x += 3'000 * mm;
            }
        }
        WorldState const before = run.client.state();
        run.client.applySnapshot(snap, true);
        expectSameWorld(run.client.state(), before, extra ? "extra round" : "moved round");
        EXPECT_FALSE(hasRound(run.client.state(), (k_b << 32) | 9));
    }
}

TEST(FeedApply, WithSnapshotsAFullSnapshotsRemoteRoundIsAdopted) {
    GameClient c(makeFlatMap(), k_ego, threeAgents(), 512);
    std::vector<WorldState> worlds;
    for (int t = 0; t <= 20; ++t) {
        worlds.push_back(c.state());
        if (t < 20) (void)c.predict(PlayerInputState{});
    }
    WorldState snap = worlds[10];
    snap.projectiles.push_back(farDisc(k_b, (k_b << 32) | 9, snap.tick));
    c.applySnapshot(snap, true);
    EXPECT_TRUE(hasRound(c.state(), (k_b << 32) | 9));
}

TEST(FeedApply, AFullSnapshotsOwnRoundsAreTakenAndTheRemoteRoundKept) {
    int const s = k_join + 2;
    FeedRun run = runFeed();
    WorldState snap = run.worlds[static_cast<std::size_t>(s)];
    snap.projectiles.push_back(farDisc(k_ego, 77, snap.tick));
    run.client.applySnapshot(snap, true);
    EXPECT_TRUE(hasRound(run.client.state(), 77)) << "own round from the snapshot";
    FeedRun const twin = runFeed();
    EXPECT_EQ(roundCount(run.client.state(), k_disc_id),
              roundCount(twin.client.state(), k_disc_id));
    for (std::uint64_t const id : roundIds(run.client.state())) {
        EXPECT_EQ(roundCount(run.client.state(), id), 1U) << id;
    }
}

TEST(FeedApply, AHistoryMissKeepsTheRemoteRoundsHeldBeforeTheCall) {
    // A slow disc that lives through the run, joined late, a history of 8 ticks.
    for (bool const full : {false, true}) {
        GameClient c = feedClient(threeAgents(), 8);
        std::vector<WorldState> worlds;
        for (int t = 0; t <= 30; ++t) {
            if (t == 20) addOne(c, farDisc(k_a, k_disc_id, c.tick()));
            worlds.push_back(c.state());
            if (t < 30) (void)c.predict(PlayerInputState{});
        }
        ASSERT_TRUE(hasRound(c.state(), k_disc_id));
        WorldState const before = c.state();
        c.applySnapshot(full ? worlds[5] : lean(worlds[5]), full);
        ASSERT_EQ(roundCount(c.state(), k_disc_id), 1U) << (full ? "full" : "lean");
        for (ProjectileState const& p : c.state().projectiles) {
            if (p.spawn.id != k_disc_id) continue;
            for (ProjectileState const& q : before.projectiles) {
                if (q.spawn.id == k_disc_id) {
                    EXPECT_QUANTITY_EQ(p.live.position.x, q.live.position.x);
                }
            }
        }
    }
}

// ---- endRound -----------------------------------------------------------------------------------

TEST(FeedEndRound, AnEndedJoinedRoundStaysGoneThroughLaterApplies) {
    for (Apply const kind : {Apply::k_lean, Apply::k_full}) {
        for (int const s : {k_join - 2, k_join + 2}) {
            GameClient c = feedClient(threeAgents());
            std::vector<WorldState> worlds;
            for (int t = 0; t <= 40; ++t) {
                if (t == k_join) addOne(c, farDisc(k_a, k_disc_id, c.tick()));
                worlds.push_back(c.state());
                if (t < 40) (void)c.predict(PlayerInputState{});
            }
            ASSERT_TRUE(hasRound(c.state(), k_disc_id)) << "test setup: still flying";
            int const e = k_join + 5;
            c.endRound(k_disc_id, worlds[static_cast<std::size_t>(e)].tick);
            SCOPED_TRACE(::testing::Message()
                         << "S index " << s << " kind " << static_cast<int>(kind));
            EXPECT_FALSE(hasRound(c.state(), k_disc_id)) << "at once";
            applyAt(c, worlds[static_cast<std::size_t>(s)], kind);
            EXPECT_FALSE(hasRound(c.state(), k_disc_id)) << "no re-add from its join";
            for (int i = 0; i < 5; ++i) {
                (void)c.predict(PlayerInputState{});
                EXPECT_FALSE(hasRound(c.state(), k_disc_id));
            }
            addOne(c, farDisc(k_a, k_disc_id, c.tick()));
            EXPECT_FALSE(hasRound(c.state(), k_disc_id)) << "offered again";
        }
    }
}

// ---- the kill guard -----------------------------------------------------------------------------

WorldState withFragile(std::uint64_t id) {
    WorldState w = threeAgents();
    agentRef(w, id).live.vitals.armor = 1;
    agentRef(w, id).live.vitals.shield = 0;
    return w;
}

struct BurstRun {
    WorldState after;
    bool round_left = false;
    std::vector<FedRoundContact> contacts;
};

// Predicts until every given round left state(), at most 60 ticks.
BurstRun burst(GameClient& c, std::vector<std::uint64_t> const& ids) {
    BurstRun run;
    for (int i = 0; i < 60; ++i) {
        PredictedTick const p = c.predict(PlayerInputState{});
        run.contacts.insert(run.contacts.end(), p.fed_round_contacts.begin(),
                            p.fed_round_contacts.end());
        bool any = false;
        for (std::uint64_t const id : ids) any = any || hasRound(c.state(), id);
        if (!any) break;
    }
    run.after = c.state();
    for (std::uint64_t const id : ids) run.round_left = run.round_left || hasRound(run.after, id);
    return run;
}

TEST(KillGuard, ARemoteDiscNeverKillsTheRemoteOrTheEgoItBurstsAt) {
    for (std::uint64_t const target : {k_b, k_ego}) {
        WorldState const initial = withFragile(target);
        // Without the guard the disc kills.
        WorldState snap = initial;
        snap.projectiles.push_back(
            discAtFeet(*agentOf(initial, target), k_a, k_disc_id, initial.tick));
        GameClient plain(makeFlatMap(), k_ego, snap, 512);
        (void)burst(plain, {k_disc_id});
        ASSERT_EQ(agentOf(plain.state(), target), nullptr)
            << "test setup: with k_snapshots the disc kills " << target;

        GameClient c = feedClient(initial);
        addOne(c, discAtFeet(*agentOf(initial, target), k_a, k_disc_id, c.tick()));
        BurstRun const run = burst(c, {k_disc_id});
        EXPECT_NE(agentOf(run.after, target), nullptr) << target;
        EXPECT_FALSE(run.round_left) << target;
    }
}

TEST(KillGuard, AnotherRemoteDiscInTheSameStepActsAsWithoutTheLethalOne) {
    WorldState const initial = withFragile(k_b);
    ProjectileState const lethal = discAtFeet(*agentOf(initial, k_b), k_a, k_disc_id, initial.tick);
    ProjectileState const other =
        discAtFeet(*agentOf(initial, k_ego), k_a, k_disc_id + 1, initial.tick);
    GameClient guarded = feedClient(initial);
    guarded.addRemoteRounds(std::vector<ProjectileState>{lethal, other});
    GameClient without = feedClient(initial);
    addOne(without, other);
    for (int i = 0; i < 30; ++i) {
        (void)guarded.predict(PlayerInputState{});
        (void)without.predict(PlayerInputState{});
        WorldState g = guarded.state();
        std::erase_if(g.projectiles,
                      [](ProjectileState const& p) { return p.spawn.id == k_disc_id; });
        EXPECT_EQ(worldSignature(g), worldSignature(without.state())) << i;
    }
    EXPECT_FALSE(hasRound(guarded.state(), k_disc_id + 1)) << "test setup: the other burst";
}

TEST(KillGuard, TwoLethalRemoteDiscsInOneStepLeaveTheTargetAndAreBothGone) {
    WorldState const initial = withFragile(k_b);
    PlayerState const& b = *agentOf(initial, k_b);
    ProjectileState second = discAtFeet(b, k_a, k_disc_id + 1, initial.tick);
    second.live.position.x -= 1'400 * mm;  // the -x side of its feet
    second.live.prev_position = second.live.position;
    GameClient c = feedClient(initial);
    c.addRemoteRounds(
        std::vector<ProjectileState>{discAtFeet(b, k_a, k_disc_id, c.tick()), second});
    BurstRun const run = burst(c, {k_disc_id, k_disc_id + 1});
    EXPECT_NE(agentOf(run.after, k_b), nullptr);
    EXPECT_FALSE(run.round_left);
}

TEST(KillGuard, AnOwnDiscStillKills) {
    WorldState initial = withFragile(k_b);
    initial.projectiles.push_back(discAtFeet(*agentOf(initial, k_b), k_ego, 7, initial.tick));
    GameClient c = feedClient(initial);
    (void)burst(c, {7});
    EXPECT_EQ(agentOf(c.state(), k_b), nullptr);
}

TEST(KillGuard, AReplayThroughTheLethalBurstLeavesTheTarget) {
    WorldState const initial = withFragile(k_b);
    for (int const s : {k_join - 2, k_join + 1}) {
        GameClient c = feedClient(initial);
        std::vector<WorldState> worlds;
        for (int t = 0; t <= 40; ++t) {
            if (t == k_join) {
                addOne(c, discAtFeet(*agentOf(c.state(), k_b), k_a, k_disc_id, c.tick()));
            }
            worlds.push_back(c.state());
            if (t < 40) (void)c.predict(PlayerInputState{});
        }
        ASSERT_FALSE(hasRound(c.state(), k_disc_id)) << "test setup: it burst";
        ASSERT_NE(agentOf(c.state(), k_b), nullptr);
        c.applySnapshot(lean(worlds[static_cast<std::size_t>(s)]), false);
        EXPECT_NE(agentOf(c.state(), k_b), nullptr) << "S index " << s;
        EXPECT_FALSE(hasRound(c.state(), k_disc_id));
    }
}

// ---- PredictedTick::fed_round_contacts ----------------------------------------------------------

TEST(FedRoundContacts, ARemoteDiscStrikingARemoteIsOneEntry) {
    WorldState const initial = threeAgents();
    GameClient c = feedClient(initial);
    addOne(c, roundInto(*agentOf(initial, k_b), k_a, k_disc_id,
                        weapon::WeaponType::k_disc_launcher_m, c.tick()));
    std::vector<FedRoundContact> all;
    std::optional<TickPoint> produced;
    for (int i = 0; i < 30; ++i) {
        PredictedTick const p = c.predict(PlayerInputState{});
        for (FedRoundContact const& f : p.fed_round_contacts) {
            all.push_back(f);
            produced = p.controls.tick;
            for (ProjectileState const& r : c.state().projectiles) {
                if (r.spawn.id != f.projectile_id) continue;
                EXPECT_QUANTITY_EQ(f.position.x, r.live.position.x);
                EXPECT_QUANTITY_EQ(f.position.z, r.live.position.z);
            }
        }
    }
    ASSERT_EQ(all.size(), 1U);
    EXPECT_EQ(all[0].projectile_id, k_disc_id);
    EXPECT_EQ(all[0].agent_id, k_b);
    EXPECT_EQ(all[0].tick, *produced);
}

TEST(FedRoundContacts, AStickyRemoteRoundAttachingIsOneEntryOnTheAttachStepOnly) {
    WorldState const initial = threeAgents();
    GameClient c = feedClient(initial);
    addOne(c, roundInto(*agentOf(initial, k_b), k_a, k_disc_id,
                        weapon::WeaponType::k_grenade_sticky_explosive, c.tick()));
    int entries = 0;
    for (int i = 0; i < 30; ++i) {
        PredictedTick const p = c.predict(PlayerInputState{});
        for (FedRoundContact const& f : p.fed_round_contacts) {
            ++entries;
            EXPECT_EQ(f.projectile_id, k_disc_id);
            EXPECT_EQ(f.agent_id, k_b);
            EXPECT_EQ(f.tick, p.controls.tick);
            bool attached = false;
            for (ProjectileState const& r : c.state().projectiles) {
                attached = attached || (r.spawn.id == k_disc_id &&
                                        r.live.motion == ProjectileMotion::k_attached);
            }
            EXPECT_TRUE(attached) << "reported on the step that attaches it";
        }
    }
    EXPECT_EQ(entries, 1);
}

TEST(FedRoundContacts, AGuardedLethalDiscIsOneEntry) {
    WorldState const initial = withFragile(k_b);
    GameClient c = feedClient(initial);
    addOne(c, roundInto(*agentOf(initial, k_b), k_a, k_disc_id,
                        weapon::WeaponType::k_disc_launcher_m, c.tick()));
    BurstRun const run = burst(c, {k_disc_id});
    ASSERT_NE(agentOf(run.after, k_b), nullptr);
    ASSERT_EQ(run.contacts.size(), 1U);
    EXPECT_EQ(run.contacts[0].projectile_id, k_disc_id);
    EXPECT_EQ(run.contacts[0].agent_id, k_b);
}

int contactsOver(GameClient& c, int steps) {
    int n = 0;
    for (int i = 0; i < steps; ++i) {
        n += static_cast<int>(c.predict(PlayerInputState{}).fed_round_contacts.size());
    }
    return n;
}

TEST(FedRoundContacts, ABounceAnOwnRoundAndSnapshotsGiveNoEntry) {
    WorldState const initial = threeAgents();
    {
        GameClient c = feedClient(initial);
        ProjectileState grenade = farDisc(k_a, k_disc_id, c.tick());
        grenade.spawn.weapon = weapon::WeaponType::k_grenade_bouncy_explosive;
        grenade.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -6000 * mm / s};
        addOne(c, grenade);
        EXPECT_EQ(contactsOver(c, 300), 0) << "bounce";
    }
    {
        WorldState w = initial;
        w.projectiles.push_back(roundInto(*agentOf(initial, k_b), k_ego, 7,
                                          weapon::WeaponType::k_disc_launcher_m, w.tick));
        GameClient c = feedClient(w);
        EXPECT_EQ(contactsOver(c, 30), 0) << "own round";
    }
    {
        WorldState w = initial;
        w.projectiles.push_back(roundInto(*agentOf(initial, k_b), k_a, k_disc_id,
                                          weapon::WeaponType::k_disc_launcher_m, w.tick));
        GameClient c(makeFlatMap(), k_ego, w, 512);
        EXPECT_EQ(contactsOver(c, 30), 0) << "k_snapshots";
        EXPECT_FALSE(hasRound(c.state(), k_disc_id)) << "test setup: it struck";
    }
}

TEST(FedRoundContacts, AReplayedStepDoesNotReportAgain) {
    WorldState const initial = threeAgents();
    GameClient c = feedClient(initial);
    std::vector<WorldState> worlds{c.state()};
    addOne(c, roundInto(*agentOf(initial, k_b), k_a, k_disc_id,
                        weapon::WeaponType::k_disc_launcher_m, c.tick()));
    worlds[0] = c.state();
    int reported = 0;
    for (int i = 0; i < 20; ++i) {
        reported += static_cast<int>(c.predict(PlayerInputState{}).fed_round_contacts.size());
        worlds.push_back(c.state());
    }
    ASSERT_EQ(reported, 1) << "test setup";
    c.applySnapshot(lean(worlds[1]), false);
    EXPECT_EQ(contactsOver(c, 10), 0);
}

// A round of `w` flying along +x 300 mm over `target`'s head: inside a 500 mm proximity reach,
// clear of its capsule.
ProjectileState roundOverHead(PlayerState const& target, std::uint64_t owner, std::uint64_t id,
                              weapon::WeaponType w, TickPoint tick) {
    ExactLength const height = exactLengthFromMm(
        std::llround(suitCapsule(target.spawn.suit_type).heightMm().numerical_value_in(mm)));
    Vec3Point<ExactLength> const at{target.live.body.position.x - 1500 * mm,
                                    target.live.body.position.y,
                                    target.live.body.position.z + height + 300 * mm};
    return roundAt(owner, id, w, at, Vec3<ExactSpeed>{40'000 * mm / s, 0 * mm / s, 0 * mm / s},
                   tick);
}

TEST(FedRoundContacts, AProximityDetonationNextToARemoteIsOneNearEntry) {
    // Past its bounce window: launched 1.2 s before the join, drifting onto B's head.
    WorldState const initial = threeAgents();
    GameClient c = feedClient(initial);
    for (int i = 0; i < 150; ++i) (void)c.predict(PlayerInputState{});
    ProjectileState round = roundOverHead(*agentOf(c.state(), k_b), k_a, k_disc_id,
                                          weapon::WeaponType::k_grenade_launcher_m,
                                          tickFromNanos(toNanos(c.tick()) - 120 * k_test_tick_ns));
    round.live.position.x += 1'000 * mm;
    round.live.prev_position = round.live.position;
    round.live.velocity = Vec3<ExactSpeed>{2'000 * mm / s, 0 * mm / s, 0 * mm / s};
    addOne(c, round);
    BurstRun const run = burst(c, {k_disc_id});
    ASSERT_FALSE(run.round_left) << "test setup: it detonated";
    ASSERT_EQ(run.contacts.size(), 1U);
    EXPECT_EQ(run.contacts[0].projectile_id, k_disc_id);
    EXPECT_EQ(run.contacts[0].kind, FedRoundContactKind::k_near);
    EXPECT_EQ(run.contacts[0].agent_id, k_b);
}

TEST(FedRoundContacts, AStrikeIsStruckAndAnAttachIsAttached) {
    for (bool const sticky : {false, true}) {
        WorldState const initial = threeAgents();
        GameClient c = feedClient(initial);
        addOne(c, roundInto(*agentOf(initial, k_b), k_a, k_disc_id,
                            sticky ? weapon::WeaponType::k_grenade_sticky_explosive
                                   : weapon::WeaponType::k_disc_launcher_m,
                            c.tick()));
        int seen = 0;
        for (int i = 0; i < 30; ++i) {
            for (FedRoundContact const& f : c.predict(PlayerInputState{}).fed_round_contacts) {
                ++seen;
                EXPECT_EQ(f.kind,
                          sticky ? FedRoundContactKind::k_attached : FedRoundContactKind::k_struck);
            }
        }
        EXPECT_EQ(seen, 1) << sticky;
    }
}

TEST(KillGuard, AGuardedBlastKillIsReportedNearItsTarget) {
    WorldState const initial = withFragile(k_b);
    GameClient c = feedClient(initial);
    addOne(c, discAtFeet(*agentOf(initial, k_b), k_a, k_disc_id, c.tick()));
    BurstRun const run = burst(c, {k_disc_id});
    ASSERT_NE(agentOf(run.after, k_b), nullptr);
    ASSERT_EQ(run.contacts.size(), 1U);
    EXPECT_EQ(run.contacts[0].projectile_id, k_disc_id);
    EXPECT_EQ(run.contacts[0].kind, FedRoundContactKind::k_near);
    EXPECT_EQ(run.contacts[0].agent_id, k_b);
}

TEST(KillGuard, AGuardedBounceKillIsReportedNearItsTarget) {
    // A mortar round before its arm delay deals its direct hit and bounces off.
    WorldState const initial = withFragile(k_b);
    {
        WorldState w = initial;
        w.projectiles.push_back(roundInto(*agentOf(initial, k_b), k_a, k_disc_id,
                                          weapon::WeaponType::k_mortar, w.tick));
        GameClient plain(makeFlatMap(), k_ego, w, 512);
        for (int i = 0; i < 10; ++i) (void)plain.predict(PlayerInputState{});
        ASSERT_EQ(agentOf(plain.state(), k_b), nullptr) << "test setup: the bounce kills";
    }
    GameClient c = feedClient(initial);
    addOne(c, roundInto(*agentOf(initial, k_b), k_a, k_disc_id, weapon::WeaponType::k_mortar,
                        c.tick()));
    std::vector<FedRoundContact> all;
    for (int i = 0; i < 10; ++i) {
        PredictedTick const p = c.predict(PlayerInputState{});
        all.insert(all.end(), p.fed_round_contacts.begin(), p.fed_round_contacts.end());
    }
    EXPECT_NE(agentOf(c.state(), k_b), nullptr);
    EXPECT_FALSE(hasRound(c.state(), k_disc_id)) << "removed by the guard";
    ASSERT_EQ(all.size(), 1U);
    EXPECT_EQ(all[0].kind, FedRoundContactKind::k_near);
    EXPECT_EQ(all[0].agent_id, k_b);
}

// ---- the disc's push equals the server's -------------------------------------------------------

TEST(FeedApply, TheDiscsPushOnThePredictedEgoEqualsTheServers) {
    WorldState const initial = threeAgents();
    ProjectileState const disc = discAtFeet(*agentOf(initial, k_ego), k_a, k_disc_id, initial.tick);
    WorldState with = initial;
    with.projectiles.push_back(disc);
    GameServer server(makeFlatMap(), with, 512);
    GameClient c = feedClient(initial);
    addOne(c, disc);
    bool burst_seen = false;
    for (int i = 0; i < 40; ++i) {
        (void)c.predict(PlayerInputState{});
        server.tick();
        ASSERT_EQ(c.tick(), server.state().tick);
        PlayerState const* mine = agentOf(c.state(), k_ego);
        PlayerState const* truth = agentOf(server.state(), k_ego);
        ASSERT_NE(mine, nullptr);
        ASSERT_NE(truth, nullptr);
        EXPECT_QUANTITY_EQ(mine->live.body.position.x, truth->live.body.position.x) << i;
        EXPECT_QUANTITY_EQ(mine->live.body.position.z, truth->live.body.position.z) << i;
        EXPECT_QUANTITY_EQ(mine->live.body.velocity.x, truth->live.body.velocity.x) << i;
        EXPECT_QUANTITY_EQ(mine->live.body.velocity.z, truth->live.body.velocity.z) << i;
        burst_seen = burst_seen || !hasRound(server.state(), k_disc_id);
    }
    EXPECT_TRUE(burst_seen) << "test setup";
}

}  // namespace
}  // namespace unbound
