/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/local_respawn.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/rules/spawn_gate.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/match.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// local_respawn.hpp: the local ego's in-place respawn on a running GameServer -- a flat map with
// one spawn zone per team, tdm-like lives rules, the ego on team 1 and a bot on team 2.
namespace unbound::app {
namespace {

constexpr std::uint64_t k_bot = 1;
constexpr std::uint64_t k_mate = 2;
constexpr double k_team1_x_mm = -5000.0;
constexpr double k_team2_x_mm = 5000.0;

GameMap zonedFloor() {
    GameMap map = flatFloor();
    for (auto [team, x] :
         {std::pair{std::uint8_t{1}, k_team1_x_mm}, std::pair{std::uint8_t{2}, k_team2_x_mm}}) {
        SpawnZone zone;
        zone.footprint.shape = RegionShape::k_circle;
        zone.footprint.center_x_mm = x;
        zone.footprint.center_y_mm = 0.0;
        zone.footprint.radius_mm = 1000.0;
        zone.team_id = team;
        map.spawn_zones.push_back(zone);
    }
    return map;
}

Loadout loadoutOf(suit::SuitType suit) {
    Loadout l;
    l.suit = suit;
    return l;
}

PlayerState bodyAt(GameMap const& map, std::uint64_t id, double x_mm,
                   suit::SuitType suit = suit::SuitType::k_medium) {
    PlayerState p = makeSpawnState(map, x_mm, 0.0, loadoutOf(suit), 0 * ns);
    p.spawn.agent_id = id;
    return p;
}

PlayerState const* bodyOf(GameServer const& server, std::uint64_t id) {
    for (PlayerState const& p : server.state().agents) {
        if (p.spawn.agent_id == id) return &p;
    }
    return nullptr;
}

ModeRules tdmLikeRules(std::uint32_t lives) {
    ModeRules r = rulesFor(ModeKind::k_tdm);
    r.score_limit = lives;
    r.time_limit_s = 0;
    r.warmup_s = 0;
    r.suit_cap_thirds = {3, 3, 3};
    r.suit_cap_thirds[static_cast<std::size_t>(suit::SuitType::k_heavy)] = 0;
    return r;
}

// The ego (team 1) and a bot (team 2), optionally a teammate (team 1), gone live.
struct Fixture {
    GameServer server;
    explicit Fixture(std::uint32_t lives = 3, bool with_mate = false)
        : server(zonedFloor(), composeWorld(with_mate), 512) {
        server.setModeRules(tdmLikeRules(lives));
        EXPECT_TRUE(server.assignTeam(k_ego_agent_id, 1));
        EXPECT_TRUE(server.assignTeam(k_bot, 2));
        if (with_mate) EXPECT_TRUE(server.assignTeam(k_mate, 1));
        for (int t = 0; t < 2000 && server.match().phase != MatchPhase::k_live; ++t) {
            if (server.match().phase == MatchPhase::k_warmup) (void)server.forceReady();
            server.tick();
        }
        EXPECT_EQ(server.match().phase, MatchPhase::k_live);
    }
    static WorldState composeWorld(bool with_mate) {
        GameMap const map = zonedFloor();
        WorldState w;
        w.agents = {bodyAt(map, k_ego_agent_id, k_team1_x_mm), bodyAt(map, k_bot, k_team2_x_mm)};
        if (with_mate) w.agents.push_back(bodyAt(map, k_mate, k_team1_x_mm + 600.0));
        return w;
    }
    // Kills `id` (a suicide) and ticks until its body is gone.
    void kill(std::uint64_t id) {
        ASSERT_TRUE(server.killAgent(id));
        for (int t = 0; t < 50 && bodyOf(server, id) != nullptr; ++t) server.tick();
        ASSERT_EQ(bodyOf(server, id), nullptr);
    }
};

RespawnRequest requestAt(GameMap const& map, double x_mm, double y_mm,
                         suit::SuitType suit = suit::SuitType::k_medium,
                         bool hold_until_release = false) {
    RespawnRequest r;
    r.request_id = 1;
    r.loadout = loadoutOf(suit);
    r.initial_state = makeSpawnState(map, x_mm, y_mm, r.loadout, 0 * ns);
    r.hold_until_release = hold_until_release;
    return r;
}

void expectPlanarAt(PlayerState const& p, double x_mm, double y_mm) {
    EXPECT_QUANTITY_EQ(static_cast<std::int64_t>(x_mm) * mm, p.live.body.position.x);
    EXPECT_QUANTITY_EQ(static_cast<std::int64_t>(y_mm) * mm, p.live.body.position.y);
}

void expectSameBody(PlayerState const& before, PlayerState const& after) {
    EXPECT_EQ(after.spawn.team_id, before.spawn.team_id);
    EXPECT_EQ(after.spawn.suit_type, before.spawn.suit_type);
    EXPECT_QUANTITY_EQ(before.live.body.position.x, after.live.body.position.x);
    EXPECT_QUANTITY_EQ(before.live.body.position.y, after.live.body.position.y);
    EXPECT_QUANTITY_EQ(before.live.body.position.z, after.live.body.position.z);
    EXPECT_EQ(after.live.vitals.armor, before.live.vitals.armor);
    EXPECT_EQ(after.live.vitals.shield, before.live.vitals.shield);
}

constexpr NanosecondI64 k_hold = 0 * ns;

TEST(RespawnLocalEgoTest, AnAcceptedRespawnInLiveGivesABodyAndLeavesMatchAndBotAlone) {
    Fixture f;
    f.kill(k_ego_agent_id);
    MatchState const match_before = f.server.match();
    ASSERT_NE(bodyOf(f.server, k_bot), nullptr);
    PlayerState const bot_before = *bodyOf(f.server, k_bot);
    std::optional<SpawnRefusal> const refusal =
        respawnLocalEgo(f.server, requestAt(f.server.map(), k_team1_x_mm, 0.0),
                        MovementConstraint{std::nullopt}, k_hold);
    EXPECT_FALSE(refusal.has_value());
    EXPECT_NE(bodyOf(f.server, k_ego_agent_id), nullptr);
    EXPECT_EQ(f.server.match(), match_before);
    ASSERT_NE(bodyOf(f.server, k_bot), nullptr);
    expectSameBody(bot_before, *bodyOf(f.server, k_bot));
}

TEST(RespawnLocalEgoTest, AColumnOutsideTheTeamsZoneSpawnsAtSelectSpawnsPointFromTheLoadout) {
    Fixture f;
    f.kill(k_ego_agent_id);
    // initial_state is a light body; the loadout is medium.
    RespawnRequest req = requestAt(f.server.map(), 0.0, 0.0, suit::SuitType::k_light, true);
    req.loadout = loadoutOf(suit::SuitType::k_medium);
    MovementConstraint const constraint{std::nullopt};
    SpawnPoint const point = selectSpawn(f.server.map(), 1, f.server.zoneOwners(), 0.0, 0.0,
                                         std::span<SpawnPoint const>{}, 0.0, constraint.plane);
    ASSERT_FALSE(point.x_mm == 0.0 && point.y_mm == 0.0) << "the request must need relocating";
    // The session hold differs from the request's initial_state hold, so the branch shows.
    NanosecondI64 const session_hold = 700'000'000 * ns;
    ASSERT_NE(session_hold, req.initial_state.live.vitals.spawn_hold_remaining_ns);
    EXPECT_FALSE(respawnLocalEgo(f.server, req, constraint, session_hold).has_value());
    PlayerState const* ego = bodyOf(f.server, k_ego_agent_id);
    ASSERT_NE(ego, nullptr);
    expectPlanarAt(*ego, point.x_mm, point.y_mm);
    EXPECT_EQ(ego->spawn.suit_type, suit::SuitType::k_medium);
    EXPECT_TRUE(ego->spawn.hold_until_release);
    EXPECT_QUANTITY_EQ(session_hold, ego->live.vitals.spawn_hold_remaining_ns)
        << "a relocated body carries the session hold";
}

TEST(RespawnLocalEgoTest, AValidColumnSpawnsAtTheRequestedPosition) {
    Fixture f;
    f.kill(k_ego_agent_id);
    double const x = k_team1_x_mm + 300.0;
    double const y = 200.0;
    MovementConstraint const constraint{std::nullopt};
    ASSERT_TRUE(spawnPickAllowed(f.server.map(), 1, f.server.zoneOwners(), x, y,
                                 std::span<SpawnPoint const>{}, 0.0));
    RespawnRequest req = requestAt(f.server.map(), x, y);
    // The request's own hold differs from the session hold, so the branch shows.
    NanosecondI64 const request_hold = 300'000'000 * ns;
    req.initial_state.live.vitals.spawn_hold_remaining_ns = request_hold;
    ASSERT_NE(request_hold, k_hold);
    EXPECT_FALSE(respawnLocalEgo(f.server, req, constraint, k_hold).has_value());
    PlayerState const* ego = bodyOf(f.server, k_ego_agent_id);
    ASSERT_NE(ego, nullptr);
    expectPlanarAt(*ego, x, y);
    EXPECT_FALSE(ego->spawn.hold_until_release);
    EXPECT_QUANTITY_EQ(request_hold, ego->live.vitals.spawn_hold_remaining_ns)
        << "a body at the pick carries the request's initial_state hold";
}

TEST(RespawnLocalEgoTest, ALivingEgoIsMovedInPlaceAndNeverRefusedForLives) {
    Fixture f(1, true);
    f.kill(k_mate);
    ASSERT_EQ(f.server.match().team_scores[1], 0) << "team 1 is out of lives";
    ASSERT_EQ(f.server.match().phase, MatchPhase::k_live);
    ASSERT_NE(bodyOf(f.server, k_ego_agent_id), nullptr);
    double const x = k_team1_x_mm - 400.0;
    EXPECT_FALSE(respawnLocalEgo(f.server, requestAt(f.server.map(), x, 0.0),
                                 MovementConstraint{std::nullopt}, k_hold)
                     .has_value());
    PlayerState const* ego = bodyOf(f.server, k_ego_agent_id);
    ASSERT_NE(ego, nullptr);
    expectPlanarAt(*ego, x, 0.0);
}

TEST(RespawnLocalEgoTest, ABodilessEgoOfATeamOutOfLivesIsRefusedAndNothingChanges) {
    // The living teammate keeps team 1 in the match while its lives read 0.
    Fixture f(1, true);
    f.kill(k_ego_agent_id);
    ASSERT_EQ(f.server.match().team_scores[1], 0);
    ASSERT_EQ(f.server.match().phase, MatchPhase::k_live);
    bool const clamped_before = f.server.state().rules.constraint.clamped();
    std::optional<SpawnRefusal> const refusal =
        respawnLocalEgo(f.server, requestAt(f.server.map(), k_team1_x_mm, 0.0),
                        MovementConstraint{std::nullopt}, k_hold);
    ASSERT_TRUE(refusal.has_value());
    EXPECT_EQ(refusal->kind, SpawnRefusalKind::k_no_lives);
    EXPECT_EQ(refusal->team_id, 1);
    EXPECT_EQ(bodyOf(f.server, k_ego_agent_id), nullptr);
    ASSERT_TRUE(clamped_before) << "the test needs a constraint the argument would change";
    EXPECT_TRUE(f.server.state().rules.constraint.clamped());
}

TEST(RespawnLocalEgoTest, ASuitOverTheTeamsCapIsRefused) {
    Fixture f;
    f.kill(k_ego_agent_id);
    std::optional<SpawnRefusal> const refusal = respawnLocalEgo(
        f.server, requestAt(f.server.map(), k_team1_x_mm, 0.0, suit::SuitType::k_heavy),
        MovementConstraint{std::nullopt}, k_hold);
    ASSERT_TRUE(refusal.has_value());
    EXPECT_EQ(refusal->kind, SpawnRefusalKind::k_suit_full);
    EXPECT_EQ(bodyOf(f.server, k_ego_agent_id), nullptr);
}

TEST(RespawnLocalEgoTest, AnAcceptedRespawnInstallsTheConstraint) {
    Fixture f;
    f.kill(k_ego_agent_id);
    Slice plane;
    plane.origin = Vec3d{0.0, 0.0, 0.0};
    plane.direction = Vec3d{1.0, 0.0, 0.0};
    ASSERT_FALSE(respawnLocalEgo(f.server, requestAt(f.server.map(), k_team1_x_mm, 0.0),
                                 MovementConstraint{std::nullopt}, k_hold)
                     .has_value());
    EXPECT_FALSE(f.server.state().rules.constraint.clamped());
    f.kill(k_ego_agent_id);
    ASSERT_FALSE(respawnLocalEgo(f.server, requestAt(f.server.map(), k_team1_x_mm, 0.0),
                                 clampedTo(plane), k_hold)
                     .has_value());
    ASSERT_TRUE(f.server.state().rules.constraint.clamped());
    Slice const& got = f.server.state().rules.constraint.slice();
    EXPECT_EQ(got.origin.x, plane.origin.x);
    EXPECT_EQ(got.origin.y, plane.origin.y);
    EXPECT_EQ(got.direction.x, plane.direction.x);
    EXPECT_EQ(got.direction.y, plane.direction.y);
}

// The local play scenario end to end: after a death in live the respawn keeps the match going.
TEST(RespawnLocalEgoSmokeTest, ARespawnAfterADeathInLiveKeepsTheMatchRunning) {
    Fixture f(3);
    MatchState const at_live = f.server.match();
    f.kill(k_ego_agent_id);
    ASSERT_NE(bodyOf(f.server, k_bot), nullptr);
    PlayerState const bot_before = *bodyOf(f.server, k_bot);
    EXPECT_FALSE(respawnLocalEgo(f.server, requestAt(f.server.map(), k_team1_x_mm, 0.0),
                                 MovementConstraint{std::nullopt}, k_hold)
                     .has_value());
    EXPECT_EQ(f.server.match().phase, MatchPhase::k_live);
    EXPECT_EQ(f.server.match().phase_start_tick, at_live.phase_start_tick);
    EXPECT_EQ(f.server.match().team_scores[1], at_live.team_scores[1] - 1);
    ASSERT_NE(bodyOf(f.server, k_bot), nullptr);
    expectSameBody(bot_before, *bodyOf(f.server, k_bot));
    EXPECT_NE(bodyOf(f.server, k_ego_agent_id), nullptr);
}

// --- localSpawnLoss -------------------------------------------------------------------------

constexpr double k_flag_spot_x_mm = 0.0;

// zonedFloor with a flag zone in the middle; tdm seeds no flags, so setZoneOwners lasts.
GameMap flagZoneFloor() {
    GameMap map = zonedFloor();
    MapZone zone;
    zone.kind = MapZoneKind::k_flag;
    zone.name = "side";
    zone.footprint.shape = RegionShape::k_circle;
    zone.footprint.center_x_mm = k_flag_spot_x_mm;
    zone.footprint.radius_mm = 1000.0;
    SpawnZone linked;
    linked.footprint = zone.footprint;
    linked.zone_index = 0;
    map.zones = {zone};
    map.spawn_zones.push_back(linked);
    return map;
}

// The ego on team 1, without a body, on flagZoneFloor in an endless warmup.
struct LossFixture {
    GameServer server{flagZoneFloor(), WorldState{}, 512};

    LossFixture() {
        ModeRules rules = tdmLikeRules(3);
        rules.warmup_s = 600;
        server.setModeRules(rules);
        EXPECT_TRUE(server.assignTeam(k_ego_agent_id, 1));
    }
    void own(std::uint8_t team) { ASSERT_TRUE(server.setZoneOwners({team})); }
    // The ego's body at `x_mm`, in its hold or past it, as a tick leaves it.
    void body(double x_mm, bool held) {
        PlayerState p = makeSpawnState(server.map(), x_mm, 0.0, loadoutOf(suit::SuitType::k_light),
                                       (held ? std::int64_t{60'000'000'000} : 0) * ns);
        p.spawn.hold_until_release = held;
        ASSERT_TRUE(server.resetAgent(k_ego_agent_id, p));
        server.tick();
        ASSERT_NE(bodyOf(server, k_ego_agent_id), nullptr);
        ASSERT_EQ(bodyOf(server, k_ego_agent_id)->live.vitals.spawn_hold_remaining_ns > 0 * ns,
                  held);
    }
};

// Every body and remembered request while the flag zone belongs to an owner team 1 is not.
TEST(LocalSpawnLossTest, AHeldBodyInALostZoneWinsOverTheRequestAndALiveOneIsNeverLost) {
    struct BodyCase {
        char const* name;
        std::optional<double> x_mm;  // unset: no body
        bool held;
    };
    for (std::uint8_t const owner : {std::uint8_t{0}, std::uint8_t{2}}) {
        for (BodyCase const& body : {BodyCase{"no body", std::nullopt, false},
                                     BodyCase{"live in the lost zone", k_flag_spot_x_mm, false},
                                     BodyCase{"live at home", k_team1_x_mm, false},
                                     BodyCase{"held in the lost zone", k_flag_spot_x_mm, true},
                                     BodyCase{"held at home", k_team1_x_mm, true}}) {
            SCOPED_TRACE("owner " + std::to_string(owner) + ", " + body.name);
            LossFixture f;
            if (body.x_mm) ASSERT_NO_FATAL_FAILURE(f.body(*body.x_mm, body.held));
            ASSERT_NO_FATAL_FAILURE(f.own(owner));
            GameMap const& map = f.server.map();

            bool const body_lost = body.held && body.x_mm == k_flag_spot_x_mm;
            LocalSpawnLoss const without_request =
                body_lost ? LocalSpawnLoss::k_held_body : LocalSpawnLoss::k_none;
            EXPECT_EQ(localSpawnLoss(f.server, std::nullopt), without_request);
            EXPECT_EQ(localSpawnLoss(f.server, requestAt(map, k_team1_x_mm, 0.0)), without_request);
            EXPECT_EQ(localSpawnLoss(f.server, requestAt(map, k_flag_spot_x_mm, 0.0)),
                      body_lost ? LocalSpawnLoss::k_held_body : LocalSpawnLoss::k_request);
        }
    }
}

TEST(LocalSpawnLossTest, NothingIsLostInAZoneOfTheEgosTeam) {
    LossFixture f;
    ASSERT_NO_FATAL_FAILURE(f.body(k_flag_spot_x_mm, /*held=*/true));
    ASSERT_NO_FATAL_FAILURE(f.own(1));
    EXPECT_EQ(localSpawnLoss(f.server, requestAt(f.server.map(), k_flag_spot_x_mm, 0.0)),
              LocalSpawnLoss::k_none);
}

TEST(LocalSpawnLossTest, ASpectatorLosesNothing) {
    LossFixture f;
    f.server.assignSpectator(k_ego_agent_id);
    ASSERT_NO_FATAL_FAILURE(f.own(2));
    EXPECT_EQ(localSpawnLoss(f.server, requestAt(f.server.map(), k_flag_spot_x_mm, 0.0)),
              LocalSpawnLoss::k_none);
}

TEST(LocalSpawnLossTest, WithoutAFlagZoneNothingIsLostAnywhere) {
    Fixture f;
    for (double const x_mm : {k_team1_x_mm, k_team2_x_mm, 0.0}) {
        EXPECT_EQ(localSpawnLoss(f.server, requestAt(f.server.map(), x_mm, 0.0)),
                  LocalSpawnLoss::k_none)
            << x_mm;
    }
}

// A capture against the ego's team, from the judgement to the tick after the withdrawal.
TEST(LocalSpawnLossTest, AWithdrawnHeldBodyLeavesNoDeathAndNoFurtherLoss) {
    LossFixture f;
    ASSERT_NO_FATAL_FAILURE(f.body(k_flag_spot_x_mm, /*held=*/true));
    ASSERT_NO_FATAL_FAILURE(f.own(2));
    ASSERT_EQ(localSpawnLoss(f.server, std::nullopt), LocalSpawnLoss::k_held_body);
    ASSERT_NE(bodyOf(f.server, k_ego_agent_id), nullptr) << "judging changes nothing";

    EXPECT_TRUE(f.server.withdrawHeldBody(k_ego_agent_id));

    EXPECT_EQ(localSpawnLoss(f.server, std::nullopt), LocalSpawnLoss::k_none);
    f.server.tick();
    EXPECT_EQ(bodyOf(f.server, k_ego_agent_id), nullptr);
    EXPECT_TRUE(f.server.events().deaths.empty());
}

// The go's answer: the same request served again, the zone neutral by now.
TEST(LocalSpawnLossTest, AReServedRequestHoldsTheEgoInAZoneOfItsTeamAndOnlyTheRequestStaysLost) {
    LossFixture f;
    ASSERT_NO_FATAL_FAILURE(f.body(k_flag_spot_x_mm, /*held=*/true));
    ASSERT_NO_FATAL_FAILURE(f.own(0));
    RespawnRequest const request = requestAt(f.server.map(), k_flag_spot_x_mm, 0.0,
                                             suit::SuitType::k_light, /*hold_until_release=*/true);
    ASSERT_EQ(localSpawnLoss(f.server, request), LocalSpawnLoss::k_held_body);

    EXPECT_FALSE(
        respawnLocalEgo(f.server, request, MovementConstraint{std::nullopt}, 60'000'000'000 * ns)
            .has_value());

    PlayerState const* ego = bodyOf(f.server, k_ego_agent_id);
    ASSERT_NE(ego, nullptr);
    EXPECT_TRUE(ego->spawn.hold_until_release);
    EXPECT_GT(ego->live.vitals.spawn_hold_remaining_ns, 0 * ns);
    EXPECT_EQ(localSpawnLoss(f.server, std::nullopt), LocalSpawnLoss::k_none);
    EXPECT_EQ(localSpawnLoss(f.server, request), LocalSpawnLoss::k_request);
}

}  // namespace
}  // namespace unbound::app
