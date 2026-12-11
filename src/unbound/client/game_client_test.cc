/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/client/game_client.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/kinematics/flag.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// The client predicts locally and reconciles against server snapshots. Two
// properties: (1) after reconciling to a *current* snapshot it is
// authoritative-identical to the server (its mispredicted view of a
// server-driven bot is corrected), exercising both serialized channels; and
// (2) reconciling to a *lagging* snapshot rolls back to it and replays the
// client's logged inputs forward -- exactly the rollback the netcode needs.
namespace unbound {
namespace {

/// \brief `input` stamped with the tick `client.predict(input)` produced -- what the caller sends
///   on the input wire.
PlayerInputState predictStamped(GameClient& client, PlayerInputState input) {
    input.controls.tick = client.predict(input).controls.tick;
    return input;
}

// Fixtures (flat map, agents, input patterns, worldSignature) come from
// testing/net_test_util.hpp, shared across the netcode suites.
constexpr std::int64_t k_tick_ns = k_test_tick_ns;

// ---- PredictedTick::local_hit and ::bounces ----------------

// Light rounds of `owner` fired at `target` from 1.5 m to its -x side, at three heights over its
// body position so at least one meets its hit volume.
std::vector<ProjectileState> roundsAt(PlayerState const& target, std::uint64_t owner,
                                      std::uint64_t first_id) {
    std::vector<ProjectileState> out;
    for (std::int64_t const dz : {0, 600, 1200}) {
        ProjectileState p;
        p.spawn.id = first_id++;
        p.spawn.owner = owner;
        p.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
        p.spawn.spawn_timestamp = tickFromNanos(0);
        p.live.position = Vec3Point<ExactLength>{target.live.body.position.x - 1500 * mm,
                                                 target.live.body.position.y,
                                                 target.live.body.position.z + dz * mm};
        p.live.prev_position = p.live.position;
        p.live.velocity = Vec3<ExactSpeed>{100'000 * mm / s, 0 * mm / s, 0 * mm / s};
        out.push_back(p);
    }
    return out;
}

// A bouncy grenade of `owner` dropped from 1.5 m onto the flat floor, far from every agent.
ProjectileState droppedGrenade(std::uint64_t owner, std::uint64_t id, double x_mm) {
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.owner = owner;
    p.spawn.weapon = weapon::WeaponType::k_grenade_bouncy_explosive;
    p.spawn.spawn_timestamp = tickFromNanos(0);
    p.live.position =
        Vec3Point<ExactLength>{static_cast<std::int64_t>(x_mm) * mm, 40'000 * mm, 1500 * mm};
    p.live.prev_position = p.live.position;
    p.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -6000 * mm / s};
    return p;
}

WorldState twoAgents() {
    WorldState initial;
    initial.agents.push_back(makeAgent(0.0, 0.0));
    initial.agents.push_back(makeAgent(6000.0, 0.0, /*id=*/1));
    return initial;
}

TEST(GameClientSoundTest, OwnHitOnARemoteIsReportedOnTheStepThatPredictsIt) {
    WorldState initial = twoAgents();
    for (ProjectileState const& p : roundsAt(initial.agents[1], 0, 100)) {
        initial.projectiles.push_back(p);
    }
    std::int32_t const remote_vitals =
        initial.agents[1].live.vitals.armor + initial.agents[1].live.vitals.shield;
    GameClient client(makeFlatMap(), 0, initial, 512);
    std::vector<WorldState> before;
    int hits = 0;
    int hit_step = -1;
    for (int t = 0; t < 20; ++t) {
        before.push_back(client.state());
        if (client.predict(PlayerInputState{}).local_hit) {
            ++hits;
            hit_step = t;
        }
    }
    ASSERT_EQ(hits, 1);
    EXPECT_LT(
        client.state().agents[1].live.vitals.armor + client.state().agents[1].live.vitals.shield,
        remote_vitals);

    client.applySnapshot(before[static_cast<std::size_t>(hit_step)]);
    for (int t = 0; t < 5; ++t) EXPECT_FALSE(client.predict(PlayerInputState{}).local_hit);
}

TEST(GameClientSoundTest, ARemotesHitOnTheLocalAgentIsNotALocalHit) {
    WorldState initial = twoAgents();
    for (ProjectileState const& p : roundsAt(initial.agents[0], 1, 100)) {
        initial.projectiles.push_back(p);
    }
    std::int32_t const ego_vitals =
        initial.agents[0].live.vitals.armor + initial.agents[0].live.vitals.shield;
    GameClient client(makeFlatMap(), 0, initial, 512);
    for (int t = 0; t < 20; ++t) EXPECT_FALSE(client.predict(PlayerInputState{}).local_hit) << t;
    EXPECT_LT(
        client.state().agents[0].live.vitals.armor + client.state().agents[0].live.vitals.shield,
        ego_vitals);
}

TEST(GameClientSoundTest, OwnGrenadeBounceIsReportedOnceAndNotAfterAReconcile) {
    WorldState initial = twoAgents();
    initial.projectiles.push_back(droppedGrenade(0, 200, -40'000.0));
    initial.projectiles.push_back(droppedGrenade(1, 201, 40'000.0));
    GameClient client(makeFlatMap(), 0, initial, 512);
    std::vector<WorldState> before;
    int reported = 0;
    int bounce_step = -1;
    for (int t = 0; t < 40; ++t) {
        before.push_back(client.state());
        PredictedTick const predicted = client.predict(PlayerInputState{});
        for (BounceEvent const& b : predicted.bounces) {
            EXPECT_EQ(b.owner, 0U);
            EXPECT_EQ(b.projectile_id, 200U);
            EXPECT_EQ(b.tick, predicted.controls.tick);
            ++reported;
            bounce_step = t;
        }
    }
    ASSERT_EQ(reported, 1);

    client.applySnapshot(before[static_cast<std::size_t>(bounce_step)]);
    for (int t = 0; t < 5; ++t) {
        for (BounceEvent const& b : client.predict(PlayerInputState{}).bounces) {
            EXPECT_NE(b.projectile_id, 200U) << "re-reported after reconcile";
            EXPECT_EQ(b.owner, 0U);
        }
    }
}

// ---- PredictedTick::explosions, ::fires and ::local_blocked_hit ----------------

constexpr int k_blast_steps = static_cast<int>(3'000'000'000LL / k_tick_ns);  // 3 s

// An exploding round of `owner` with weapon `w` at (x, y, z_mm) moving at `velocity` (mm/s).
ProjectileState roundOf(std::uint64_t owner, std::uint64_t id, weapon::WeaponType w, double x_mm,
                        double y_mm, double z_mm, Vec3<ExactSpeed> velocity) {
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.owner = owner;
    p.spawn.weapon = w;
    p.spawn.spawn_timestamp = tickFromNanos(0);
    p.live.position = Vec3Point<ExactLength>{static_cast<std::int64_t>(x_mm) * mm,
                                             static_cast<std::int64_t>(y_mm) * mm,
                                             static_cast<std::int64_t>(z_mm) * mm};
    p.live.prev_position = p.live.position;
    p.live.velocity = velocity;
    return p;
}

Vec3<ExactSpeed> const k_falling{0 * mm / s, 0 * mm / s, -6000 * mm / s};

// A disc of `owner` falling onto the flat floor 40 m from both `twoAgents` agents.
ProjectileState fallingDisc(std::uint64_t owner, std::uint64_t id) {
    return roundOf(owner, id, weapon::WeaponType::k_disc_launcher_m, -40'000.0, 40'000.0, 1500.0,
                   k_falling);
}

struct BlastRun {
    int reports = 0;       // predict() calls whose `explosions` is non-empty
    int report_step = -1;  // the last such call
    int blast_step = -1;   // the first step whose state() gained an Explosion
    std::vector<ExplosionEvent> reported;
    std::vector<PlayerControls> controls;
    std::vector<WorldState> before;
};

BlastRun runBlasts(GameClient& client, int steps) {
    BlastRun run;
    for (int t = 0; t < steps; ++t) {
        run.before.push_back(client.state());
        std::size_t const had = client.state().explosions.size();
        PredictedTick const predicted = client.predict(PlayerInputState{});
        run.controls.push_back(predicted.controls);
        if (run.blast_step < 0 && client.state().explosions.size() > had) run.blast_step = t;
        if (!predicted.explosions.empty()) {
            ++run.reports;
            run.report_step = t;
            for (ExplosionEvent const& e : predicted.explosions) {
                EXPECT_EQ(e.tick, predicted.controls.tick);
                run.reported.push_back(e);
            }
        }
    }
    return run;
}

TEST(GameClientBlastTest, AnOwnDiscOnTheFloorFarFromEveryAgentIsReportedOnce) {
    WorldState initial = twoAgents();
    initial.projectiles.push_back(fallingDisc(0, 300));
    GameClient client(makeFlatMap(), 0, initial, 512);
    BlastRun const run = runBlasts(client, k_blast_steps);
    ASSERT_GE(run.blast_step, 0) << "test setup: the disc blows up";
    ASSERT_EQ(run.reports, 1);
    ASSERT_EQ(run.reported.size(), 1U);
    EXPECT_EQ(run.reported[0].owner, 0U);
    EXPECT_EQ(run.reported[0].projectile_id, 300U);
    EXPECT_EQ(run.report_step, run.blast_step);
}

TEST(GameClientBlastTest, AnOwnBouncyGrenadeThatBlowsUpClearOfEveryAgentIsReportedOnItsStep) {
    WorldState initial = twoAgents();
    initial.projectiles.push_back(droppedGrenade(0, 200, -40'000.0));
    GameClient client(makeFlatMap(), 0, initial, 512);
    BlastRun const run = runBlasts(client, k_blast_steps);
    ASSERT_GE(run.blast_step, 0) << "test setup: the grenade blows up";
    ASSERT_EQ(run.reports, 1);
    ASSERT_EQ(run.reported.size(), 1U);
    EXPECT_EQ(run.reported[0].owner, 0U);
    EXPECT_EQ(run.reported[0].projectile_id, 200U);
    EXPECT_EQ(run.report_step, run.blast_step);
}

void expectBlastNotReported(WorldState const& initial, char const* what) {
    GameClient client(makeFlatMap(), 0, initial, 512);
    BlastRun const run = runBlasts(client, k_blast_steps);
    EXPECT_GE(run.blast_step, 0) << what << ": test setup, the round blows up";
    EXPECT_EQ(run.reports, 0) << what;
}

TEST(GameClientBlastTest, ARemotesBlastsAreNotReported) {
    WorldState disc = twoAgents();
    disc.projectiles.push_back(fallingDisc(1, 300));
    expectBlastNotReported(disc, "remote disc");
    WorldState grenade = twoAgents();
    grenade.projectiles.push_back(droppedGrenade(1, 200, -40'000.0));
    expectBlastNotReported(grenade, "remote grenade");
}

TEST(GameClientBlastTest, AnOwnDiscIntoTheRemotesCapsuleIsNotReported) {
    WorldState initial = twoAgents();
    PlayerState const& remote = initial.agents[1];
    double const dz = suitCapsule(remote.spawn.suit_type).heightMm().numerical_value_in(mm) / 2.0;
    {
        initial.projectiles.push_back(
            roundOf(0, 300, weapon::WeaponType::k_disc_launcher_m,
                    static_cast<double>(toMillimeters(remote.live.body.position.x)) - 1500.0,
                    static_cast<double>(toMillimeters(remote.live.body.position.y)),
                    static_cast<double>(toMillimeters(remote.live.body.position.z)) + dz,
                    Vec3<ExactSpeed>{100'000 * mm / s, 0 * mm / s, 0 * mm / s}));
    }
    expectBlastNotReported(initial, "disc into the remote");
}

TEST(GameClientBlastTest, AnOwnBouncyGrenadeLandingBesideAnAgentIsNotReported) {
    for (std::size_t const who : {std::size_t{1}, std::size_t{0}}) {
        WorldState initial = twoAgents();
        PlayerState const& agent = initial.agents[who];
        initial.projectiles.push_back(roundOf(
            0, 200, weapon::WeaponType::k_grenade_bouncy_explosive,
            static_cast<double>(toMillimeters(agent.live.body.position.x)) + 800.0,
            static_cast<double>(toMillimeters(agent.live.body.position.y)), 1500.0, k_falling));
        expectBlastNotReported(initial, who == 1 ? "beside the remote" : "beside the local agent");
    }
}

TEST(GameClientBlastTest, AfterASnapshotReAdoptsTheRoundAnyLaterReportIsOneStepWithItsId) {
    WorldState initial = twoAgents();
    initial.projectiles.push_back(fallingDisc(0, 300));
    GameClient client(makeFlatMap(), 0, initial, 512);
    BlastRun const run = runBlasts(client, k_blast_steps);
    ASSERT_EQ(run.reports, 1) << "test setup";

    client.applySnapshot(run.before[static_cast<std::size_t>(run.report_step)]);
    int reporting_steps = 0;
    for (int t = 0; t < 20; ++t) {
        PredictedTick const predicted = client.predict(PlayerInputState{});
        if (predicted.explosions.empty()) continue;
        ++reporting_steps;
        for (ExplosionEvent const& e : predicted.explosions) EXPECT_EQ(e.projectile_id, 300U);
    }
    EXPECT_LE(reporting_steps, 1);
}

// --- fires and blocked hits: armed heavies on the floor ---

constexpr auto k_melee_slot = static_cast<std::size_t>(InventorySlot::k_melee);
constexpr auto k_side_slot = static_cast<std::size_t>(InventorySlot::k_weapon_1);
std::uint16_t const k_face_plus_x = yawToQuantum(0.0);
std::uint16_t const k_face_minus_x = yawToQuantum(std::numbers::pi);

PlayerState armedHeavy(std::uint64_t id, weapon::WeaponType melee, weapon::WeaponType side,
                       std::uint8_t team, std::int64_t x_mm) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = suit::SuitType::k_heavy;
    p.spawn.team_id = team;
    p.spawn.loadout.weapons[k_melee_slot] = melee;
    p.spawn.loadout.weapons[k_side_slot] = side;
    p.live.slots.magazine_rounds[k_side_slot] = magazineRounds(side);
    p.live.slots.current = static_cast<std::uint8_t>(k_side_slot);
    p.live.vitals.energy = suit::describe(p.spawn.suit_type).energy;
    p.live.vitals.armor = suit::describe(p.spawn.suit_type).armor;
    p.live.body.grounded = true;
    p.live.body.position.x = exactLengthFromMm(x_mm);
    p.live.body.prev_position = p.live.body.position;
    return p;
}

PlayerInputState firing(std::uint16_t yaw, bool fire) {
    PlayerInputState in;
    in.controls.view_yaw = yaw;
    in.intents.fire_pressed = fire;
    in.controls.fire_held = fire;
    return in;
}

TEST(GameClientShotTest, AnOwnShotIsInFiresOfItsStepOnly) {
    WorldState initial;
    initial.agents = {
        armedHeavy(0, weapon::WeaponType::k_sword, weapon::WeaponType::k_pistol, 1, 0),
        armedHeavy(1, weapon::WeaponType::k_sword, weapon::WeaponType::k_pistol, 2, 2'500)};
    GameClient client(makeFlatMap(), 0, initial, 512);
    constexpr int k_fire_step = 3;
    int fire_steps = 0;
    for (int t = 0; t < 30; ++t) {
        PredictedTick const predicted = client.predict(firing(k_face_plus_x, t == k_fire_step));
        if (t != k_fire_step) {
            EXPECT_TRUE(predicted.fires.empty()) << t;
            continue;
        }
        ++fire_steps;
        ASSERT_FALSE(predicted.fires.empty()) << "the shot's step reports it";
        for (std::size_t i = 0; i < predicted.fires.size(); ++i) {
            EXPECT_EQ(predicted.fires[i].owner, 0U);
            EXPECT_EQ(predicted.fires[i].tick, predicted.controls.tick);
            for (std::size_t j = 0; j < i; ++j) {
                EXPECT_NE(predicted.fires[i].projectile_id, predicted.fires[j].projectile_id)
                    << "one FireEvent per round";
            }
        }
    }
    EXPECT_EQ(fire_steps, 1);
}

// A world of `shooter` (local, id 1, at +2.5 m facing -x) and `wielder` (id 0, at 0) whose buckler
// is raised facing the shooter (or facing away), stepped until the buckler is up.
WorldState bucklerWorld(bool wielder_faces_shooter) {
    GameMap const map = makeFlatMap();
    WorldState w;
    w.agents = {armedHeavy(0, weapon::WeaponType::k_buckler, weapon::WeaponType::k_pistol, 1, 0),
                armedHeavy(1, weapon::WeaponType::k_sword, weapon::WeaponType::k_pistol, 2, 2'500)};
    constexpr int k_raise = 5;
    for (int i = 0; i < k_raise + 31; ++i) {
        WorldInput input;
        for (PlayerState const& p : w.agents) {
            PlayerInputState in;
            in.controls.tick = w.tick + k_tick_ns * ns;
            if (p.spawn.agent_id == 0) {
                in.controls.view_yaw = wielder_faces_shooter ? k_face_plus_x : k_face_minus_x;
                in.intents.melee_pressed = i == k_raise;
                in.controls.melee_held = i >= k_raise;
            } else {
                in.controls.view_yaw = k_face_minus_x;
            }
            input.agent_inputs.push_back(AgentInput(in));
        }
        w = stepWorld(w, input, map);
    }
    return w;
}

struct HitRun {
    int blocked_steps = 0;
    int hit_steps = 0;
    bool both = false;
};

HitRun shootAtWielder(bool wielder_faces_shooter) {
    GameClient client(makeFlatMap(), 1, bucklerWorld(wielder_faces_shooter), 512);
    HitRun run;
    for (int t = 0; t < 60; ++t) {
        PredictedTick const predicted = client.predict(firing(k_face_minus_x, t == 0));
        run.blocked_steps += predicted.local_blocked_hit ? 1 : 0;
        run.hit_steps += predicted.local_hit ? 1 : 0;
        run.both = run.both || (predicted.local_blocked_hit && predicted.local_hit);
    }
    return run;
}

TEST(GameClientShotTest, AnOwnRoundIntoARaisedBucklerIsABlockedHitNotAHit) {
    HitRun const run = shootAtWielder(/*wielder_faces_shooter=*/true);
    EXPECT_EQ(run.blocked_steps, 1);
    EXPECT_EQ(run.hit_steps, 0);
    EXPECT_FALSE(run.both);
}

TEST(GameClientShotTest, AnOwnRoundThatLandsIsAHitNotABlockedHit) {
    HitRun const run = shootAtWielder(/*wielder_faces_shooter=*/false);
    EXPECT_EQ(run.hit_steps, 1);
    EXPECT_EQ(run.blocked_steps, 0);
    EXPECT_FALSE(run.both);
}

// ---- PredictedTick::melee_swings and lastSnapshot ----------------

TEST(GameClientSoundTest, OwnSwingIsReportedOnceOnItsTickAndNotAfterAReconcile) {
    GameClient client(makeFlatMap(), 0, twoAgents(), 512);
    std::vector<WorldState> before;
    int reported = 0;
    int swing_step = -1;
    for (int t = 0; t < 10; ++t) {
        before.push_back(client.state());
        PlayerInputState input;
        input.intents.melee_pressed = t == 2;
        PredictedTick const predicted = client.predict(input);
        for (MeleeSwingEvent const& swing : predicted.melee_swings) {
            EXPECT_EQ(swing.owner, 0U);
            EXPECT_EQ(swing.tick, predicted.controls.tick);
            ++reported;
            swing_step = t;
        }
    }
    ASSERT_EQ(reported, 1);
    EXPECT_EQ(swing_step, 2);

    client.applySnapshot(before[static_cast<std::size_t>(swing_step)]);
    for (int t = 0; t < 5; ++t) {
        EXPECT_TRUE(client.predict(PlayerInputState{}).melee_swings.empty()) << t;
    }
}

TEST(GameClientSoundTest, ARemoteAgentsSwingIsNeverReported) {
    WorldState initial = twoAgents();
    GameClient client(makeFlatMap(), 1, initial, 512);
    for (int t = 0; t < 10; ++t) {
        PredictedTick const predicted = client.predict(PlayerInputState{});
        for (MeleeSwingEvent const& swing : predicted.melee_swings) EXPECT_EQ(swing.owner, 1U);
        EXPECT_TRUE(predicted.melee_swings.empty()) << t;
    }
}

void expectSameAgents(WorldState const& got, WorldState const& want) {
    ASSERT_EQ(got.agents.size(), want.agents.size());
    for (std::size_t i = 0; i < want.agents.size(); ++i) {
        EXPECT_EQ(got.agents[i].spawn.agent_id, want.agents[i].spawn.agent_id);
        EXPECT_QUANTITY_EQ(got.agents[i].live.body.position.x, want.agents[i].live.body.position.x);
        EXPECT_QUANTITY_EQ(got.agents[i].live.body.position.y, want.agents[i].live.body.position.y);
        EXPECT_QUANTITY_EQ(got.agents[i].live.body.position.z, want.agents[i].live.body.position.z);
        EXPECT_QUANTITY_EQ(got.agents[i].live.body.velocity.z, want.agents[i].live.body.velocity.z);
        EXPECT_EQ(got.agents[i].live.vitals.armor, want.agents[i].live.vitals.armor);
    }
}

TEST(GameClientTest, LastSnapshotIsNullBeforeTheFirstThenTheWorldAsPassed) {
    GameClient client(makeFlatMap(), 0, twoAgents(), 512);
    EXPECT_EQ(client.lastSnapshot(), nullptr);
    for (int t = 0; t < 3; ++t) (void)client.predict(PlayerInputState{});

    WorldState snapshot = twoAgents();
    snapshot.agents[1].live.body.position.x += 700 * mm;
    snapshot.agents[1].live.vitals.armor -= 3;
    client.applySnapshot(snapshot, /*full=*/true);
    ASSERT_NE(client.lastSnapshot(), nullptr);
    expectSameAgents(*client.lastSnapshot(), snapshot);

    for (int t = 0; t < 3; ++t) (void)client.predict(PlayerInputState{});
    WorldState lean = twoAgents();
    lean.agents[0].live.body.position.y -= 400 * mm;
    client.applySnapshot(lean, /*full=*/false);
    ASSERT_NE(client.lastSnapshot(), nullptr);
    expectSameAgents(*client.lastSnapshot(), lean);
}

TEST(GameClientTest, ReconcileToCurrentSnapshotStaysConsistentWithServer) {
    GameServer server(makeFlatMap(), Slice{}, 512);
    std::uint64_t const ego = server.addAgent(makeAgent(0.0, 5000.0));
    std::uint64_t const bot = server.addAgent(makeAgent(6000.0, 5000.0));
    GameClient client(makeFlatMap(), ego, server.state(), 512);

    int const ticks = 150;
    int const snapshot_cadence = 10;
    for (int t = 1; t <= ticks; ++t) {
        // predict() stamps the input with the tick it produces; the stamped
        // input is what crosses the wire.
        PlayerInputState const stamped = predictStamped(client, egoInput(t));
        // Input channel over the wire: client serializes its input, server decodes.
        server.setInput(ego, deserializePlayerInput(serializePlayerInput(stamped)));
        server.setInput(bot, botInput(t));
        server.tick();

        if (t % snapshot_cadence == 0) {
            // Snapshot channel over the wire: server serializes, client decodes.
            client.applySnapshot(deserializeWorldState(server.snapshot()));
            EXPECT_EQ(worldSignature(client.state()), worldSignature(server.state()))
                << "client not authoritative-equal to server after reconcile at tick " << t;
        }
    }
}

TEST(GameClientTest, ReconcileWithLaggingSnapshotRollsBackAndReplays) {
    GameMap const map = makeFlatMap();
    GameServer server(map, Slice{}, 512);
    std::uint64_t const ego = server.addAgent(makeAgent(0.0, 5000.0));
    std::uint64_t const bot = server.addAgent(makeAgent(6000.0, 5000.0));
    GameClient client(map, ego, server.state(), 512);

    int const now = 120;           // client predicts this far ahead
    int const snapshot_tick = 80;  // server has only processed this far

    std::vector<PredictedTick> predicted_ticks;
    for (int t = 1; t <= now; ++t) predicted_ticks.push_back(client.predict(egoInput(t)));
    WorldState const predicted = client.state();

    for (int t = 1; t <= snapshot_tick; ++t) {
        server.setInput(ego, egoInput(t));
        server.setInput(bot, botInput(t));
        server.tick();
    }
    WorldState const snapshot = server.state();

    // Independent expectation: from the authoritative snapshot, replay the client's own
    // predicted controls and actions (the ego applies what it performed, every other agent gets
    // the controls its own state carries and no actions) forward to now.
    WorldState expected = snapshot;
    for (int t = snapshot_tick + 1; t <= now; ++t) {
        PredictedTick const& tick = predicted_ticks[static_cast<std::size_t>(t - 1)];
        AgentLook const& look = expected.agents[1].live.look;
        PlayerControls const carried = withHeld(PlayerControls{.tick = tick.controls.tick,
                                                               .laser_held = look.laser_on,
                                                               .view_yaw = look.view_yaw,
                                                               .view_pitch = look.view_pitch},
                                                look.held);
        WorldInput wi;
        wi.agent_inputs = {AgentInput{tick.controls, tick.actions},
                           AgentInput{carried, std::vector<AgentAction>{}}};
        expected = stepWorld(expected, wi, map);
    }

    client.applySnapshot(snapshot);

    EXPECT_EQ(worldSignature(client.state()), worldSignature(expected));
    EXPECT_EQ(toNanos(client.tick()), static_cast<std::int64_t>(now) * k_tick_ns);
    // Reconciliation actually corrected the mispredicted bot (and whatever the
    // ego's shots did to it), so the state changed from the raw prediction.
    EXPECT_NE(worldSignature(client.state()), worldSignature(predicted));
}

// The sticky constraint override: SessionRules::constraint is deliberately not
// serialized, so a deserialized snapshot always reads clamped; the override
// must survive every applySnapshot so an unclamped (free-heading) session's
// prediction never silently re-clamps.
TEST(GameClientTest, ConstraintOverrideSurvivesSnapshots) {
    GameServer server(makeFlatMap(), Slice{}, 512);
    std::uint64_t const ego = server.addAgent(makeAgent(0.0, 5000.0));
    server.setAuthored(ego);
    GameClient client(makeFlatMap(), ego, server.state(), 512);

    server.setConstraint(freeHeading());
    client.setConstraintOverride(freeHeading());
    EXPECT_FALSE(client.state().rules.constraint.clamped());  // applied immediately

    for (int t = 1; t <= 20; ++t) {
        PredictedTick const predicted = client.predict(egoInput(t));
        server.queueControls(ego, predicted.controls);
        if (!predicted.actions.empty()) server.queueActions(ego, predicted.actions);
        server.tick();
    }
    // Without the override, this reconcile would re-clamp (documented
    // landmine); with it, the movement mode survives the round trip.
    client.applySnapshot(deserializeWorldState(server.snapshot()));
    EXPECT_FALSE(client.state().rules.constraint.clamped());
    EXPECT_EQ(worldSignature(client.state()), worldSignature(server.state()));

    // A clamped override carrying a plane re-points the world slice (the
    // clamped plane's source of truth) exactly like GameServer::setConstraint
    // -- the app's third -> side re-clamp through the ego's position.
    Slice const reclamp{Vec3d{1000.0, 2000.0, 0.0}, Vec3d{0.0, 1.0, 0.0}};
    server.setConstraint(clampedTo(reclamp));
    client.setConstraintOverride(clampedTo(reclamp));
    EXPECT_TRUE(client.state().rules.constraint.clamped());
    EXPECT_EQ(client.state().rules.slice.direction.x, reclamp.direction.x);
    EXPECT_EQ(client.state().rules.slice.direction.y, reclamp.direction.y);
}

// The un-overridden default documents the landmine itself: a snapshot round
// trip silently resets an unclamped world to clamped.
TEST(GameClientTest, WithoutOverrideSnapshotsReclampByDefault) {
    GameServer server(makeFlatMap(), Slice{}, 512);
    std::uint64_t const ego = server.addAgent(makeAgent(0.0, 5000.0));
    GameClient client(makeFlatMap(), ego, server.state(), 512);
    server.setConstraint(freeHeading());
    EXPECT_FALSE(server.state().rules.constraint.clamped());

    server.tick();
    client.applySnapshot(deserializeWorldState(server.snapshot()));
    EXPECT_TRUE(client.state().rules.constraint.clamped());
}

// Two-tier snapshots: a LEAN (agents-only) snapshot updates agents but must
// NOT erase the client's own predicted projectiles ("reapply own shots"); a
// FULL snapshot adopts projectiles as server truth (the correction substrate).
TEST(GameClientTest, LeanSnapshotPreservesOwnPredictedProjectiles) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents.push_back(makeAgent(0.0, 5000.0));  // ego, id 0
    ProjectileState shot;
    shot.spawn.id = 42;
    shot.spawn.owner = 0;
    shot.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    shot.spawn.spawn_timestamp = tickFromNanos(0);
    shot.live.position = Vec3Point<ExactLength>{1000 * mm, 5000 * mm, 1000 * mm};
    shot.live.prev_position = shot.live.position;
    initial.projectiles.push_back(shot);

    GameClient client(map, /*local_agent_id=*/0, initial, 512);
    ASSERT_EQ(client.state().projectiles.size(), 1u);

    SnapshotSections sections{};
    WorldState const lean = deserializeWorldState(
        serializeWorldState(client.state(), SnapshotSections::k_agents_only), &sections);
    ASSERT_EQ(sections, SnapshotSections::k_agents_only);
    ASSERT_TRUE(lean.projectiles.empty());  // the wire carried no projectile bodies
    client.applySnapshot(lean, /*full=*/false);
    ASSERT_EQ(client.state().projectiles.size(), 1u) << "lean apply erased the own shot";
    EXPECT_EQ(client.state().projectiles.front().spawn.id, 42u);

    // A full snapshot adopts server truth -- here an authoritative world with no
    // projectiles -- so the predicted shot is correctly dropped.
    WorldState empty_authoritative = client.state();
    empty_authoritative.projectiles.clear();
    client.applySnapshot(empty_authoritative, /*full=*/true);
    EXPECT_TRUE(client.state().projectiles.empty()) << "full apply should adopt server truth";
}

// A LAGGING lean snapshot (tick behind the client) makes applySnapshot replay
// N logged inputs via stepWorld; the preserved own projectile must be
// restored AFTER that replay, or it gets fast-forwarded a second time.
TEST(GameClientTest, LeanSnapshotDoesNotDoubleAdvanceOwnPredictedProjectiles) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents.push_back(makeAgent(0.0, 5000.0));  // ego, id 0
    ProjectileState shot;
    shot.spawn.id = 42;
    shot.spawn.owner = 0;
    shot.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    shot.spawn.spawn_timestamp = tickFromNanos(0);
    shot.live.position = Vec3Point<ExactLength>{1000 * mm, 5000 * mm, 1000 * mm};
    shot.live.prev_position = shot.live.position;
    shot.live.velocity = Vec3<ExactSpeed>{50000 * mm / s, 0 * mm / s, 0 * mm / s};
    initial.projectiles.push_back(shot);

    // The lagging lean snapshot: agents-only, stamped at tick 0 -- built from
    // `initial` before any prediction, so it is behind the client's replay log.
    WorldState const lagging_lean =
        deserializeWorldState(serializeWorldState(initial, SnapshotSections::k_agents_only));
    ASSERT_TRUE(lagging_lean.projectiles.empty());

    GameClient client(map, /*local_agent_id=*/0, initial, 512);
    int const lead_ticks = 8;
    for (int t = 1; t <= lead_ticks; ++t) {
        (void)client.predict(PlayerInputState{});  // non-firing: no new projectiles spawned
    }
    ASSERT_EQ(client.state().projectiles.size(), 1u);
    Vec3Point<ExactLength> const expected = client.state().projectiles.front().live.position;
    // Positive control: the round actually moved under its own velocity.
    ASSERT_NE(expected.x.numerical_value_in(mm), shot.live.position.x.numerical_value_in(mm));

    client.applySnapshot(lagging_lean, /*full=*/false);
    ASSERT_EQ(client.state().projectiles.size(), 1u);
    EXPECT_EQ(client.state().projectiles.front().spawn.id, 42u);
    EXPECT_EQ(client.state().projectiles.front().live.position.x.numerical_value_in(mm),
              expected.x.numerical_value_in(mm))
        << "preserved own round was fast-forwarded a second time by the replay";
    EXPECT_EQ(client.state().projectiles.front().live.position.z.numerical_value_in(mm),
              expected.z.numerical_value_in(mm))
        << "preserved own round was fast-forwarded a second time by the replay";
}

// Two-tier snapshots: the host's lean snapshot carries agents and deployables
// (k_agents_only | k_deployables), and both a lean and a full apply adopt the
// snapshot's deployables as server truth (a joiner
// sees the host's placements without waiting for a full snapshot).
TEST(GameClientTest, LeanAndFullSnapshotsBothAdoptTheServersDeployables) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents.push_back(makeAgent(0.0, 5000.0));  // ego, id 0
    DeployableState d;
    d.spawn.id = 9;
    d.live.center = Vec3Point<ExactLength>{1000 * mm, 0 * mm, 0 * mm};
    d.spawn.half_extents = Vec3<ExactLength>{300 * mm, 300 * mm, 300 * mm};
    d.live.hitpoints = 50;
    d.spawn.hitpoints_max = 50;

    GameClient client(map, /*local_agent_id=*/0, initial, 512);
    ASSERT_TRUE(client.state().deployables.empty());

    WorldState with_deployable = client.state();
    with_deployable.deployables = {d};
    SnapshotSections sections{};
    WorldState const lean = deserializeWorldState(
        serializeWorldState(with_deployable,
                            SnapshotSections::k_agents_only | SnapshotSections::k_deployables),
        &sections);
    ASSERT_EQ(sections, SnapshotSections::k_agents_only | SnapshotSections::k_deployables);
    client.applySnapshot(lean, /*full=*/false);
    ASSERT_EQ(client.state().deployables.size(), 1u) << "lean apply did not adopt the deployable";
    EXPECT_EQ(client.state().deployables.front().spawn.id, 9u);

    // A full snapshot adopts server truth -- here an authoritative world with
    // no deployables at all (it was destroyed) -- so the stale entry drops.
    WorldState empty_authoritative = client.state();
    empty_authoritative.deployables.clear();
    client.applySnapshot(empty_authoritative, /*full=*/true);
    EXPECT_TRUE(client.state().deployables.empty()) << "full apply should adopt server truth";
}

// A lean snapshot whose deployables differ from the client's (one
// added, one removed, a turret's aim changed) replaces them, while the own predicted projectile
// still survives the lean apply.
TEST(GameClientTest, LeanSnapshotReplacesDifferingDeployablesAndKeepsOwnPredictedProjectiles) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents.push_back(makeAgent(0.0, 5000.0));  // ego, id 0
    auto const deployable = [](std::uint64_t id, std::int64_t x_mm) {
        DeployableState d;
        d.spawn.id = id;
        d.spawn.kind = DeployableKind::k_protector_turret;
        d.live.center = Vec3Point<ExactLength>{x_mm * mm, 0 * mm, 300 * mm};
        d.spawn.half_extents = Vec3<ExactLength>{300 * mm, 300 * mm, 300 * mm};
        d.live.hitpoints = 50;
        d.spawn.hitpoints_max = 50;
        return d;
    };
    initial.deployables = {deployable(9, 1000), deployable(10, 3000)};
    ProjectileState shot;
    shot.spawn.id = 42;
    shot.spawn.owner = 0;
    shot.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    shot.spawn.spawn_timestamp = tickFromNanos(0);
    shot.live.position = Vec3Point<ExactLength>{1000 * mm, 5000 * mm, 1000 * mm};
    shot.live.prev_position = shot.live.position;
    initial.projectiles.push_back(shot);

    GameClient client(map, /*local_agent_id=*/0, initial, 512);
    ASSERT_EQ(client.state().deployables.size(), 2u);

    WorldState server = client.state();
    DeployableState turned = deployable(9, 1000);
    turned.live.aim_yaw = 12345;
    server.deployables = {turned, deployable(11, -2000)};
    WorldState const lean = deserializeWorldState(serializeWorldState(
        server, SnapshotSections::k_agents_only | SnapshotSections::k_deployables));
    client.applySnapshot(lean, /*full=*/false);

    std::vector<DeployableState> const& after = client.state().deployables;
    ASSERT_EQ(after.size(), 2u);
    bool saw_turned = false;
    bool saw_added = false;
    for (DeployableState const& d : after) {
        EXPECT_NE(d.spawn.id, 10u) << "the removed deployable survived the lean apply";
        if (d.spawn.id == 9u) {
            saw_turned = true;
            EXPECT_EQ(d.live.aim_yaw, 12345) << "the server's turret aim was not adopted";
        }
        saw_added |= d.spawn.id == 11u;
    }
    EXPECT_TRUE(saw_turned);
    EXPECT_TRUE(saw_added);
    ASSERT_EQ(client.state().projectiles.size(), 1u) << "lean apply erased the own shot";
    EXPECT_EQ(client.state().projectiles.front().spawn.id, 42u);
}

// Smoke test: the headline scenario, end to end through the
// same GameServer/GameClient entry points the app uses -- a dash while carrying overcharges the
// carrier, which drops the flag that same tick, and the client's own local prediction agrees with
// the server's authoritative result. (The KeyMapper's dash_while_carrying gate that decides
// whether dash_pressed ever reaches this point is exercised separately, input/keymap_test.cc's
// KeyMapperDashWhileCarryingTest -- this test picks up one layer below it, at the shared
// stepWorld entry point GameClient::predict/GameServer::tick both call.)
TEST(GameClientTest,
     DashWhileCarryingDropsTheFlagAndTheClientPredictsTheSameOverchargeAsTheServer) {
    GameMap map = makeFlatMap();
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 0.0, 0.0, 0.0});
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2, 20000.0, 0.0, 0.0});

    GameServer server(map, Slice{}, 64);
    ModeRules rules;
    rules.kind = ModeKind::k_ctf;
    rules.team_count = 2;
    rules.warmup_s = 600;  // the flag play stays in warmup: going live sends flags home
    server.setModeRules(rules);

    std::uint64_t const carrier = server.addAgent(makeAgent(0.0, 0.0));  // on team 1's own stand
    ASSERT_TRUE(server.assignTeam(carrier, 2));  // an enemy of team 1's flag

    server.tick();  // grabs team 1's flag
    std::optional<std::size_t> const held_index = flagIndexHeldBy(server.state().flags, carrier);
    ASSERT_TRUE(held_index.has_value()) << "test setup: the carrier must actually grab a flag";
    ASSERT_EQ(server.state().agents[0].live.arm.item, ArmItem::k_flag);

    // Lifted off the ground first: a drop landing exactly at ground level would settle to
    // k_dropped within this same tick (advanceFlags' own "landing sticks" rule), which would
    // muddy this test's own "flying" check with a second, unrelated flag rule.
    PlayerState airborne = server.state().agents[0];
    airborne.live.body.position.z = 5000 * mm;
    server.resetAgent(carrier, airborne);

    GameClient client(map, carrier, server.state(), 64);

    PlayerInputState dash_input;
    dash_input.controls.jet_held = true;
    dash_input.intents.dash_pressed = true;
    dash_input.controls.move_right = true;

    // Input channel over the wire, exactly like the reconciliation tests above.
    PlayerInputState const stamped = predictStamped(client, dash_input);
    server.setInput(carrier, deserializePlayerInput(serializePlayerInput(stamped)));
    server.tick();

    ASSERT_EQ(server.state().flags.size(), 2u);
    FlagState const& server_flag = server.state().flags[*held_index];
    EXPECT_EQ(server_flag.live.phase, FlagPhase::k_flying)
        << "the dash's own overcharge must drop the carried flag this same tick";
    EXPECT_EQ(server_flag.live.holder, 0u);
    bool dropped = false;
    for (FlagEvent const& event : server.events().flags) {
        if (event.kind == FlagEventKind::k_dropped && event.agent == carrier) dropped = true;
    }
    EXPECT_TRUE(dropped);

    ASSERT_EQ(server.state().agents.size(), 1u);
    ASSERT_EQ(server.state().agents[0].spawn.suit_type, suit::SuitType::k_light) << "test setup";
    EXPECT_EQ(server.state().agents[0].live.vitals.overcharge_remaining_ns,
              dashOverchargeNs(suit::SuitType::k_light));

    ASSERT_EQ(client.state().agents.size(), 1u);
    ASSERT_EQ(client.state().flags.size(), 2u);
    EXPECT_EQ(client.state().agents[0].live.vitals.overcharge_remaining_ns,
              server.state().agents[0].live.vitals.overcharge_remaining_ns)
        << "the client must independently predict the same overcharge as the server";
    EXPECT_EQ(client.state().flags[*held_index].live.phase, FlagPhase::k_flying)
        << "the client must independently predict the same flag drop as the server";
}

// ---- presentation(): what a joined client derives from snapshot-to-snapshot changes ----------

constexpr std::uint64_t k_remote = 1;

PlayerState& agentIn(WorldState& world, std::uint64_t id) {
    for (PlayerState& a : world.agents) {
        if (a.spawn.agent_id == id) return a;
    }
    throw std::runtime_error("no such agent");
}

/// Predicts one neutral tick and returns the client's world at it, to edit into a snapshot of
/// that tick (so applySnapshot replays nothing).
WorldState nextSnapshotBase(GameClient& client) {
    (void)client.predict(PlayerInputState{});
    return client.state();
}

/// A client of `twoAgents()` that has applied one unchanged snapshot (the baseline the next
/// snapshot is compared against); `previous` receives it.
GameClient baselinedClient(WorldState* previous) {
    GameClient client(makeFlatMap(), 0, twoAgents(), 512);
    WorldState const first = nextSnapshotBase(client);
    client.applySnapshot(first);
    *previous = first;
    return client;
}

AgentPresentation shown(GameClient const& client, std::uint64_t id) {
    return presentationOf(client.presentation(), id);
}

TEST(GameClientPresentationTest, TheLocalAgentsOverchargeRiseIsNotADash) {
    WorldState previous;
    GameClient client = baselinedClient(&previous);
    WorldState snap = nextSnapshotBase(client);
    agentIn(snap, 0).live.vitals.overcharge_remaining_ns =
        agentIn(previous, 0).live.vitals.overcharge_remaining_ns + 500'000'000 * ns;
    client.applySnapshot(snap);
    EXPECT_FALSE(shown(client, 0).last_dash_at.has_value());
}

TEST(GameClientPresentationTest, AnOverchargeRiseWithAHitIsNotADash) {
    WorldState previous;
    GameClient client = baselinedClient(&previous);
    WorldState snap = nextSnapshotBase(client);
    PlayerState& remote = agentIn(snap, k_remote);
    remote.live.vitals.overcharge_remaining_ns =
        agentIn(previous, k_remote).live.vitals.overcharge_remaining_ns + 500'000'000 * ns;
    remote.live.vitals.last_damage = snap.tick;
    client.applySnapshot(snap);
    EXPECT_FALSE(shown(client, k_remote).last_dash_at.has_value());
}

TEST(GameClientPresentationTest, AHitThatLeavesTheShieldIsNotABlock) {
    WorldState previous;
    GameClient client = baselinedClient(&previous);
    WorldState snap = nextSnapshotBase(client);
    PlayerState& remote = agentIn(snap, k_remote);
    remote.live.vitals.shield = agentIn(previous, k_remote).live.vitals.shield;
    remote.live.vitals.last_damage = snap.tick;
    client.applySnapshot(snap);
    EXPECT_FALSE(shown(client, k_remote).last_shield_block.has_value());
}

TEST(GameClientPresentationTest, AnUnpredictedHitsYawIsTheHorizontalVelocityLoss) {
    WorldState previous;
    GameClient client(makeFlatMap(), 0, twoAgents(), 512);
    previous = nextSnapshotBase(client);
    agentIn(previous, k_remote).live.body.velocity =
        Vec3<ExactSpeed>{0 * mm / s, 4000 * mm / s, 0 * mm / s};
    client.applySnapshot(previous);
    WorldState snap = nextSnapshotBase(client);
    PlayerState& remote = agentIn(snap, k_remote);
    remote.live.body.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, 0 * mm / s};
    remote.live.vitals.last_damage = snap.tick;
    client.applySnapshot(snap);
    std::optional<std::uint16_t> const want = damageYawToward(Vec3<double>{0.0, 4000.0, 0.0});
    ASSERT_TRUE(want.has_value());
    EXPECT_EQ(shown(client, k_remote).last_damage_yaw, *want);
}

TEST(GameClientPresentationTest, TheFirstSnapshotDerivesNothing) {
    GameClient client(makeFlatMap(), 0, twoAgents(), 512);
    WorldState snap = nextSnapshotBase(client);
    PlayerState& remote = agentIn(snap, k_remote);
    remote.live.vitals.overcharge_remaining_ns = 500'000'000 * ns;
    remote.live.vitals.shield -= 100;
    remote.live.vitals.last_damage = snap.tick;
    client.applySnapshot(snap);
    AgentPresentation const p = shown(client, k_remote);
    EXPECT_FALSE(p.last_dash_at.has_value());
    EXPECT_FALSE(p.last_shield_block.has_value());
}

TEST(GameClientPresentationTest, ANewAgentDerivesNothingFromItsFirstSnapshot) {
    WorldState previous;
    GameClient client = baselinedClient(&previous);
    WorldState snap = nextSnapshotBase(client);
    PlayerState newcomer = makeAgent(-6000.0, 0.0, /*id=*/2);
    newcomer.live.vitals.overcharge_remaining_ns = 500'000'000 * ns;
    newcomer.live.vitals.shield -= 100;
    newcomer.live.vitals.last_damage = snap.tick;
    snap.agents.push_back(newcomer);
    client.applySnapshot(snap);
    ASSERT_EQ(client.presentation().agents.count(2), 1u);
    AgentPresentation const p = shown(client, 2);
    EXPECT_FALSE(p.last_dash_at.has_value());
    EXPECT_FALSE(p.last_shield_block.has_value());
}

TEST(GameClientPresentationTest, APredictedHitKeepsItsStepsYawOverTheVelocityLoss) {
    WorldState initial = twoAgents();
    for (ProjectileState const& p : roundsAt(initial.agents[1], 0, 100)) {
        initial.projectiles.push_back(p);
    }
    GameClient client(makeFlatMap(), 0, initial, 512);
    WorldState baseline = nextSnapshotBase(client);
    ASSERT_FALSE(agentIn(baseline, k_remote).live.vitals.last_damage)
        << "test setup: the hit comes after the baseline";
    client.applySnapshot(baseline);
    std::optional<std::uint16_t> predicted;
    WorldState snap;
    for (int t = 0; t < 20 && !predicted; ++t) {
        snap = nextSnapshotBase(client);
        if (agentIn(snap, k_remote).live.vitals.last_damage.has_value()) {
            predicted = shown(client, k_remote).last_damage_yaw;
        }
    }
    ASSERT_TRUE(predicted.has_value()) << "test setup: a predicted step hits the remote";
    // The snapshot confirms that hit, with a velocity loss pointing +y -- not where the rounds
    // came from (-x).
    PlayerState& remote = agentIn(snap, k_remote);
    remote.live.body.velocity = agentIn(baseline, k_remote).live.body.velocity;
    remote.live.body.velocity.y -= 4000 * mm / s;
    std::optional<std::uint16_t> const estimate = damageYawToward(Vec3<double>{0.0, 4000.0, 0.0});
    ASSERT_TRUE(estimate.has_value());
    ASSERT_NE(*estimate, *predicted) << "test setup: the two yaws differ";
    client.applySnapshot(snap);
    EXPECT_EQ(shown(client, k_remote).last_damage_yaw, *predicted);
}

// A shield block the client's own prediction sampled keeps its predicted stamp when the snapshot
// revealing that hit arrives later (lagging, so present is past the hit).
TEST(GameClientPresentationTest, APredictedShieldBlockKeepsItsStampWhenTheSnapshotRevealsIt) {
    WorldState initial = twoAgents();
    initial.agents[1].live.vitals.shield = 100;
    for (ProjectileState const& p : roundsAt(initial.agents[1], 0, 100)) {
        initial.projectiles.push_back(p);
    }
    GameClient client(makeFlatMap(), 0, initial, 512);
    WorldState baseline = nextSnapshotBase(client);
    ASSERT_FALSE(agentIn(baseline, k_remote).live.vitals.last_damage)
        << "test setup: the hit comes after the baseline";
    client.applySnapshot(baseline);
    std::optional<TickPoint> predicted;
    WorldState snap;
    for (int t = 0; t < 20 && !predicted; ++t) {
        snap = nextSnapshotBase(client);
        if (agentIn(snap, k_remote).live.vitals.last_damage.has_value()) {
            predicted = shown(client, k_remote).last_shield_block;
        }
    }
    ASSERT_TRUE(predicted.has_value()) << "test setup: a predicted step blocks with the shield";
    ASSERT_LT(agentIn(snap, k_remote).live.vitals.shield, 100) << "test setup";
    for (int t = 0; t < 4; ++t) (void)client.predict(PlayerInputState{});
    TickPoint const present = client.tick();
    ASSERT_NE(toNanos(present), toNanos(*predicted)) << "test setup: the snapshot lags";
    client.applySnapshot(snap);
    EXPECT_EQ(shown(client, k_remote).last_shield_block, predicted);
}

// An incomplete snapshot tick past the predicted hit that does not carry the remote leaves that
// remote's predicted shield block on record, so the complete snapshot revealing the hit later
// keeps the predicted stamp.
TEST(GameClientPresentationTest, AnIncompleteSnapshotWithoutTheRemoteKeepsItsPredictedBlock) {
    WorldState initial = twoAgents();
    initial.agents[1].live.vitals.shield = 100;
    for (ProjectileState const& p : roundsAt(initial.agents[1], 0, 100)) {
        initial.projectiles.push_back(p);
    }
    GameClient client(makeFlatMap(), 0, initial, 512);
    WorldState baseline = nextSnapshotBase(client);
    ASSERT_FALSE(agentIn(baseline, k_remote).live.vitals.last_damage)
        << "test setup: the hit comes after the baseline";
    client.applySnapshot(baseline);
    std::optional<TickPoint> predicted;
    WorldState snap;
    for (int t = 0; t < 20 && !predicted; ++t) {
        snap = nextSnapshotBase(client);
        if (agentIn(snap, k_remote).live.vitals.last_damage.has_value()) {
            predicted = shown(client, k_remote).last_shield_block;
        }
    }
    ASSERT_TRUE(predicted.has_value()) << "test setup: a predicted step blocks with the shield";
    ASSERT_LT(agentIn(snap, k_remote).live.vitals.shield, 100) << "test setup";
    WorldState partial = snap;
    std::erase_if(partial.agents,
                  [](PlayerState const& agent) { return agent.spawn.agent_id == k_remote; });
    for (int t = 0; t < 4; ++t) (void)client.predict(PlayerInputState{});
    client.applySnapshot(partial, /*full=*/false, k_every_action_received, /*complete=*/false);
    WorldState revealing = nextSnapshotBase(client);
    ASSERT_EQ(agentIn(revealing, k_remote).live.vitals.last_damage, predicted)
        << "test setup: the revealing snapshot carries the predicted hit";
    ASSERT_NE(toNanos(client.tick()), toNanos(*predicted)) << "test setup: the snapshot lags";
    client.applySnapshot(revealing);
    EXPECT_EQ(shown(client, k_remote).last_shield_block, predicted);
}

// ---- shared agent helpers ---------------------------------------------------------------------

constexpr std::uint64_t k_local = 0;

PlayerState const* findAgent(WorldState const& world, std::uint64_t id) {
    for (PlayerState const& a : world.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

/// Gives `agent` a non-default look (quarter-turn yaw, pitch, aim target, warm laser, latch, a
/// mark on the local agent) and a jetting body with grid unit direction `dir`.
void giveLookAndJet(PlayerState& agent, Vec3<double> dir) {
    agent.live.look.view_yaw = yawToQuantum(std::numbers::pi / 2.0);
    agent.live.look.view_pitch = 3000;
    agent.live.look.aim_target = Vec3Point<ExactLength>{4000 * mm, 1500 * mm, 900 * mm};
    agent.live.look.laser_on = true;
    agent.live.look.laser_warmup_ns = k_laser_warmup_ns;
    agent.live.look.guided = false;
    agent.live.look.laser_mark = k_local;
    agent.live.body.jetting = true;
    agent.live.body.jet_thrust_dir = dir;
}

/// A different look: other yaw and pitch, no aim target, laser off and cold, no mark; not jetting
/// and no direction.
void giveOtherLookNoJet(PlayerState& agent) {
    agent.live.look.view_yaw = yawToQuantum(std::numbers::pi);
    agent.live.look.view_pitch = -2000;
    agent.live.look.aim_target.reset();
    agent.live.look.laser_on = false;
    agent.live.look.laser_warmup_ns = 0 * ns;
    agent.live.look.guided = true;
    agent.live.look.laser_mark.reset();
    agent.live.body.jetting = false;
    agent.live.body.jet_thrust_dir = Vec3<double>{};
}

Vec3<double> const k_carried_dir{0.6, 0.0, 0.8};  // on the grid, unit, not straight up

/// `got` has `src`'s whole look, jet bit and jet direction, field by field.
void expectCarries(WorldState const& world, std::uint64_t id, PlayerState const& src) {
    PlayerState const* got = findAgent(world, id);
    ASSERT_NE(got, nullptr) << id;
    AgentLook const& a = got->live.look;
    AgentLook const& b = src.live.look;
    EXPECT_EQ(a.view_yaw, b.view_yaw);
    EXPECT_EQ(a.view_pitch, b.view_pitch);
    ASSERT_EQ(a.aim_target.has_value(), b.aim_target.has_value());
    if (a.aim_target) {
        EXPECT_QUANTITY_EQ(a.aim_target->x, b.aim_target->x);
        EXPECT_QUANTITY_EQ(a.aim_target->y, b.aim_target->y);
        EXPECT_QUANTITY_EQ(a.aim_target->z, b.aim_target->z);
    }
    EXPECT_EQ(a.laser_on, b.laser_on);
    EXPECT_EQ(a.guided, b.guided);
    EXPECT_QUANTITY_EQ(a.laser_warmup_ns, b.laser_warmup_ns);
    EXPECT_EQ(a.laser_mark, b.laser_mark);
    EXPECT_EQ(got->live.body.jetting, src.live.body.jetting);
    EXPECT_EQ(got->live.body.jet_thrust_dir.x, src.live.body.jet_thrust_dir.x);
    EXPECT_EQ(got->live.body.jet_thrust_dir.y, src.live.body.jet_thrust_dir.y);
    EXPECT_EQ(got->live.body.jet_thrust_dir.z, src.live.body.jet_thrust_dir.z);
}

// ---- applySnapshot(..., complete = false): a snapshot tick decoded from some of its parts ------

constexpr std::uint64_t k_part_local = 1;
constexpr std::uint64_t k_part_near = 2;
constexpr std::uint64_t k_part_far = 3;

/// Local agent 1, remote 2 six metres away, remote 3 sixty metres from both (no contact couples it
/// to them).
WorldState threeAgents() {
    WorldState w;
    w.agents.push_back(makeAgent(0.0, 0.0, k_part_local));
    w.agents.push_back(makeAgent(6000.0, 0.0, k_part_near));
    w.agents.push_back(makeAgent(60'000.0, 0.0, k_part_far));
    return w;
}

/// egoInput without firing, so the local agent never hits a remote in prediction or replay.
PlayerInputState movingInput(int t) {
    PlayerInputState in = egoInput(t);
    in.controls.fire_held = false;
    return in;
}

/// Everything the wire carries of `agent`: a one-agent world serialized in full.
std::vector<std::byte> agentWire(PlayerState const& agent) {
    WorldState w;
    w.agents.push_back(agent);
    return serializeWorldState(w);
}

/// `id` is in `world` and equals `want` field for field (wire fields, look, jet).
void expectAgentEquals(WorldState const& world, std::uint64_t id, PlayerState const& want) {
    PlayerState const* got = findAgent(world, id);
    ASSERT_NE(got, nullptr) << id;
    EXPECT_TRUE(agentWire(*got) == agentWire(want)) << id;
    expectCarries(world, id, want);
}

void dropAgent(WorldState& world, std::uint64_t id) {
    std::erase_if(world.agents, [id](PlayerState const& a) { return a.spawn.agent_id == id; });
}

constexpr int k_predicted_ticks = 10;
constexpr int k_snapshot_ticks = 6;

/// A client of threeAgents() predicted k_predicted_ticks with movingInput, and the authoritative
/// world of tick k_snapshot_ticks: stepWorld of the same start with the client's logged local
/// controls and actions and default input for the remotes, remote 2 then nudged so the snapshot
/// corrects it.
struct PartialSetup {
    GameClient client{makeFlatMap(), k_part_local, threeAgents(), 512};
    WorldState authoritative;

    PartialSetup() {
        GameMap const map = makeFlatMap();
        std::vector<PredictedTick> ticks;
        for (int t = 1; t <= k_predicted_ticks; ++t) {
            ticks.push_back(client.predict(movingInput(t)));
        }
        authoritative = threeAgents();
        for (int t = 1; t <= k_snapshot_ticks; ++t) {
            PredictedTick const& tick = ticks[static_cast<std::size_t>(t - 1)];
            WorldInput wi;
            wi.agent_inputs = {AgentInput{tick.controls, tick.actions},
                               AgentInput{PlayerControls{}, std::vector<AgentAction>{}},
                               AgentInput{PlayerControls{}, std::vector<AgentAction>{}}};
            authoritative = stepWorld(authoritative, wi, map);
        }
        PlayerState& near = agentIn(authoritative, k_part_near);
        near.live.body.position.y += 700 * mm;
        near.live.body.velocity.x += 900 * mm / s;
        near.live.vitals.armor -= 5;
    }
};

TEST(GameClientPartialSnapshotTest, AnUncoveredRemoteStaysAsBeforeAndCoveredAgentsReconcile) {
    PartialSetup partial;
    PartialSetup complete;
    WorldState auth = partial.authoritative;
    dropAgent(auth, k_part_far);
    PlayerState const far_before = *findAgent(partial.client.state(), k_part_far);
    AgentPresentation const far_shown = shown(partial.client, k_part_far);

    partial.client.applySnapshot(auth, /*full=*/false, k_every_action_received,
                                 /*complete=*/false);
    complete.client.applySnapshot(auth, /*full=*/false);

    WorldState const& got = partial.client.state();
    ASSERT_EQ(got.agents.size(), 3u);
    expectAgentEquals(got, k_part_far, far_before);
    for (std::uint64_t const id : {k_part_local, k_part_near}) {
        SCOPED_TRACE(id);
        expectAgentEquals(got, id, *findAgent(complete.client.state(), id));
    }
    AgentPresentation const far_after = shown(partial.client, k_part_far);
    EXPECT_EQ(far_after.last_dash_at, far_shown.last_dash_at);
    EXPECT_EQ(far_after.last_shield_block, far_shown.last_shield_block);
}

TEST(GameClientPartialSnapshotTest, AnUncoveredLocalAgentStaysAsBeforeAndARemoteReconciles) {
    PartialSetup partial;
    PartialSetup complete;
    WorldState auth = partial.authoritative;
    dropAgent(auth, k_part_local);
    PlayerState const local_before = *findAgent(partial.client.state(), k_part_local);
    PlayerState const near_before = *findAgent(partial.client.state(), k_part_near);

    partial.client.applySnapshot(auth, /*full=*/false, k_every_action_received,
                                 /*complete=*/false);
    complete.client.applySnapshot(auth, /*full=*/false);

    expectAgentEquals(partial.client.state(), k_part_local, local_before);
    PlayerState const* near = findAgent(partial.client.state(), k_part_near);
    ASSERT_NE(near, nullptr);
    EXPECT_FALSE(agentWire(*near) == agentWire(near_before)) << "remote 2 was not corrected";
    expectAgentEquals(partial.client.state(), k_part_near,
                      *findAgent(complete.client.state(), k_part_near));
}

TEST(GameClientPartialSnapshotTest, WithNoTickToReplayUncoveredAgentsStayAsBefore) {
    GameClient client(makeFlatMap(), k_part_local, threeAgents(), 512);
    for (int t = 1; t <= 4; ++t) (void)client.predict(movingInput(t));
    WorldState auth = client.state();
    ASSERT_EQ(toNanos(auth.tick), toNanos(client.tick()));
    dropAgent(auth, k_part_far);
    dropAgent(auth, k_part_local);
    agentIn(auth, k_part_near).live.vitals.armor -= 5;
    PlayerState const local_before = *findAgent(client.state(), k_part_local);
    PlayerState const far_before = *findAgent(client.state(), k_part_far);

    client.applySnapshot(auth, /*full=*/true, k_every_action_received, /*complete=*/false);

    ASSERT_EQ(client.state().agents.size(), 3u);
    expectAgentEquals(client.state(), k_part_local, local_before);
    expectAgentEquals(client.state(), k_part_far, far_before);
    ASSERT_NE(findAgent(client.state(), k_part_near), nullptr);
    EXPECT_EQ(findAgent(client.state(), k_part_near)->live.vitals.armor,
              agentIn(auth, k_part_near).live.vitals.armor);
}

TEST(GameClientPartialSnapshotTest, AnIncompleteFullSnapshotKeepsThePredictedRounds) {
    for (bool const complete : {false, true}) {
        SCOPED_TRACE(complete ? "complete" : "incomplete");
        WorldState initial = threeAgents();
        initial.projectiles.push_back(droppedGrenade(k_part_local, 200, -40'000.0));
        GameClient client(makeFlatMap(), k_part_local, initial, 512);
        WorldState auth = nextSnapshotBase(client);
        WorldState const before = client.state();
        ASSERT_EQ(before.projectiles.size(), 1u);
        dropAgent(auth, k_part_far);
        auth.projectiles = {droppedGrenade(k_part_near, 300, 40'000.0)};
        auth.explosions.clear();

        client.applySnapshot(auth, /*full=*/true, k_every_action_received, complete);

        WorldState const& want = complete ? auth : before;
        ASSERT_EQ(client.state().projectiles.size(), want.projectiles.size());
        for (std::size_t i = 0; i < want.projectiles.size(); ++i) {
            ProjectileState const& g = client.state().projectiles[i];
            ProjectileState const& w = want.projectiles[i];
            EXPECT_EQ(g.spawn.id, w.spawn.id);
            EXPECT_QUANTITY_EQ(g.live.position.x, w.live.position.x);
            EXPECT_QUANTITY_EQ(g.live.position.z, w.live.position.z);
        }
        EXPECT_EQ(client.state().explosions.size(), want.explosions.size());
    }
}

TEST(GameClientPartialSnapshotTest, LastSnapshotKeepsUncoveredAgentsOfThePreviousOne) {
    GameClient client(makeFlatMap(), k_part_local, threeAgents(), 512);
    WorldState first = nextSnapshotBase(client);
    agentIn(first, k_part_far).live.vitals.armor -= 7;
    client.applySnapshot(first);

    WorldState second = nextSnapshotBase(client);
    dropAgent(second, k_part_far);
    agentIn(second, k_part_near).live.vitals.armor -= 3;
    client.applySnapshot(second, /*full=*/true, k_every_action_received, /*complete=*/false);

    ASSERT_NE(client.lastSnapshot(), nullptr);
    WorldState merged = second;
    merged.agents.push_back(agentIn(first, k_part_far));
    expectSameAgents(*client.lastSnapshot(), merged);
    EXPECT_EQ(toNanos(client.lastSnapshot()->tick), toNanos(second.tick));

    WorldState third = nextSnapshotBase(client);
    dropAgent(third, k_part_far);
    client.applySnapshot(third);
    ASSERT_NE(client.lastSnapshot(), nullptr);
    EXPECT_FALSE(hasAgent(*client.lastSnapshot(), k_part_far));
    EXPECT_FALSE(hasAgent(client.state(), k_part_far));
}

TEST(GameClientPartialSnapshotTest, AnUncoveredRemoteKeepsItsCarriedLookAcrossAPredict) {
    WorldState initial = threeAgents();
    giveLookAndJet(agentIn(initial, k_part_far), k_carried_dir);
    GameClient client(makeFlatMap(), k_part_local, initial, 512);
    WorldState auth = nextSnapshotBase(client);
    PlayerState const far_before = *findAgent(client.state(), k_part_far);
    dropAgent(auth, k_part_far);
    giveOtherLookNoJet(agentIn(auth, k_part_near));

    client.applySnapshot(auth, /*full=*/true, k_every_action_received, /*complete=*/false);
    (void)client.predict(PlayerInputState{});

    expectCarries(client.state(), k_part_far, far_before);
}

/// `initial` stepped `snapshot_ticks` times with the logged local controls and actions of `ticks`
/// for agent 0 of `initial` and default input for every other agent -- the server's world.
WorldState stepLogged(WorldState world, std::vector<PredictedTick> const& ticks,
                      int snapshot_ticks) {
    GameMap const map = makeFlatMap();
    for (int t = 1; t <= snapshot_ticks; ++t) {
        PredictedTick const& tick = ticks[static_cast<std::size_t>(t - 1)];
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput{tick.controls, tick.actions});
        while (wi.agent_inputs.size() < world.agents.size()) {
            wi.agent_inputs.push_back(AgentInput{PlayerControls{}, std::vector<AgentAction>{}});
        }
        world = stepWorld(world, wi, map);
    }
    return world;
}

void expectSamePresentation(AgentPresentation const& got, AgentPresentation const& want) {
    EXPECT_EQ(got.last_dash_at, want.last_dash_at);
    EXPECT_EQ(got.last_shield_block, want.last_shield_block);
    EXPECT_EQ(got.last_damage_yaw, want.last_damage_yaw);
    EXPECT_EQ(got.previous_slot, want.previous_slot);
    EXPECT_EQ(got.spin_rising, want.spin_rising);
    EXPECT_EQ(got.ski_preparing, want.ski_preparing);
    EXPECT_EQ(got.ski_lock_assisting, want.ski_lock_assisting);
    EXPECT_EQ(got.structure_supported, want.structure_supported);
    EXPECT_EQ(got.ski_axis.x, want.ski_axis.x);
    EXPECT_EQ(got.ski_axis.y, want.ski_axis.y);
    EXPECT_EQ(got.ski_axis.z, want.ski_axis.z);
}

TEST(GameClientPartialSnapshotTest, AnUncoveredRemoteKeepsItsPresentationEntry) {
    for (int const replayed : {0, 3}) {
        SCOPED_TRACE(replayed);
        GameClient client(makeFlatMap(), k_part_local, threeAgents(), 512);
        WorldState const baseline = nextSnapshotBase(client);
        client.applySnapshot(baseline);
        WorldState dash = nextSnapshotBase(client);
        agentIn(dash, k_part_far).live.vitals.overcharge_remaining_ns =
            findAgent(baseline, k_part_far)->live.vitals.overcharge_remaining_ns + 500'000'000 * ns;
        client.applySnapshot(dash);
        ASSERT_EQ(shown(client, k_part_far).last_dash_at, dash.tick) << "test setup";

        WorldState auth = nextSnapshotBase(client);
        for (int t = 0; t < replayed; ++t) (void)client.predict(PlayerInputState{});
        dropAgent(auth, k_part_far);
        ASSERT_EQ(client.presentation().agents.count(k_part_far), 1u);
        AgentPresentation const before = shown(client, k_part_far);

        client.applySnapshot(auth, /*full=*/true, k_every_action_received, /*complete=*/false);

        ASSERT_EQ(client.presentation().agents.count(k_part_far), 1u);
        expectSamePresentation(shown(client, k_part_far), before);
    }
}

// Remote 3 is shieldless with 1 armor; the snapshot (which lacks it) carries rounds of remote 2
// fired at it, so the replay kills it -- a complete twin snapshot holding remote 3 shows the kill.
// A lean apply at tick 0 (before every predicted tick) first empties the client's predicted
// history, so the incomplete apply is a history miss and remote 3 is an uncovered agent kept from
// before the call.
TEST(GameClientPartialSnapshotTest, AnUncoveredRemoteKilledInTheReplayIsPutBackLast) {
    WorldState initial = threeAgents();
    PlayerState& fragile = agentIn(initial, k_part_far);
    fragile.live.vitals.shield = 0;
    fragile.live.vitals.armor = 1;
    GameClient client(makeFlatMap(), k_part_local, initial, 512);
    GameClient twin(makeFlatMap(), k_part_local, initial, 512);
    WorldState auth = nextSnapshotBase(client);
    (void)twin.predict(PlayerInputState{});
    for (int t = 0; t < 6; ++t) {
        (void)client.predict(PlayerInputState{});
        (void)twin.predict(PlayerInputState{});
    }
    client.applySnapshot(initial, /*full=*/false);
    PlayerState const far_before = *findAgent(client.state(), k_part_far);
    std::size_t const count_before = client.state().agents.size();
    for (ProjectileState const& p : roundsAt(far_before, k_part_near, 500)) {
        auth.projectiles.push_back(p);
    }

    WorldState with_far = auth;
    agentIn(with_far, k_part_far) = far_before;
    twin.applySnapshot(with_far, /*full=*/true);
    ASSERT_EQ(findAgent(twin.state(), k_part_far), nullptr)
        << "test setup: the snapshot's rounds kill remote 3 in the replay";

    dropAgent(auth, k_part_far);
    client.applySnapshot(auth, /*full=*/true, k_every_action_received, /*complete=*/false);

    ASSERT_EQ(client.state().agents.size(), count_before);
    EXPECT_EQ(client.state().agents.back().spawn.agent_id, k_part_far);
    expectAgentEquals(client.state(), k_part_far, far_before);
}

// An uncovered local agent that fires through the replayed ticks ends exactly as before the call
// (it joins the replay from the predicted history at the snapshot tick), and the covered remote
// stays.
TEST(GameClientPartialSnapshotTest, AnUncoveredShootingLocalAgentEndsAsBeforeTheCall) {
    constexpr int k_ticks = 30;
    WorldState const initial = threeAgents();
    GameClient client(makeFlatMap(), k_part_local, initial, 512);
    std::vector<PredictedTick> ticks;
    for (int t = 1; t <= k_ticks; ++t) ticks.push_back(client.predict(egoInput(t)));
    WorldState auth = stepLogged(initial, ticks, 1);
    dropAgent(auth, k_part_local);
    PlayerState const* before = findAgent(client.state(), k_part_local);
    ASSERT_NE(before, nullptr);
    PlayerState const local_before = *before;

    client.applySnapshot(auth, /*full=*/false, k_every_action_received, /*complete=*/false);

    expectAgentEquals(client.state(), k_part_local, local_before);
    EXPECT_NE(findAgent(client.state(), k_part_near), nullptr);
}

// The logs are pruned by the incomplete snapshot's tick as for a complete one: a later complete
// snapshot reconciles both clients to the same world.
TEST(GameClientPartialSnapshotTest, AnIncompleteSnapshotPrunesTheLogsAsACompleteOne) {
    constexpr int k_ticks = 12;
    WorldState const initial = threeAgents();
    GameClient partial(makeFlatMap(), k_part_local, initial, 512);
    GameClient complete(makeFlatMap(), k_part_local, initial, 512);
    std::vector<PredictedTick> ticks;
    for (int t = 1; t <= k_ticks; ++t) {
        ticks.push_back(partial.predict(movingInput(t)));
        (void)complete.predict(movingInput(t));
    }
    WorldState first = stepLogged(initial, ticks, 4);
    dropAgent(first, k_part_far);
    partial.applySnapshot(first, /*full=*/false, k_every_action_received, /*complete=*/false);
    complete.applySnapshot(first, /*full=*/false);

    WorldState const second = stepLogged(initial, ticks, 8);
    partial.applySnapshot(second);
    complete.applySnapshot(second);
    EXPECT_EQ(worldSignature(partial.state()), worldSignature(complete.state()));
    EXPECT_EQ(toNanos(partial.tick()), toNanos(complete.tick()));
}

}  // namespace
}  // namespace unbound
