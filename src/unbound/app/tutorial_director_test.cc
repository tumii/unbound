#include "src/unbound/app/tutorial_director.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <optional>

#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/tutorial_course.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/world/map_data.hpp"

// TutorialDirector driven against the real baked maps/tutorial.fpsmap through the same
// beforeTick/server.tick()/afterTick sequence app/session.hpp's runPhysicsThread uses -- per the
// plan's own test-contract guidance, the ego is teleported (GameServer::resetAgent) between
// ticks wherever real movement would be slow, except the jump rule (a real jump_pressed input on
// a grounded ego) and the ski/gap rules (real ski/jet physics, the same scripts
// physics/tutorial_course_test.cc validates), and every fire is a real shot that must actually
// travel and land.
namespace unbound::app {
namespace {

// Mirrors app/session.cpp's own (file-local) k_spawn_height_above_ground_mm -- makeSpawnState/
// makeSpawnStateOnSurface's fixed flying-start offset, not otherwise exported for a test to read.
constexpr double k_spawn_height_above_ground_mm = 10000.0;

GameMap const& tutorialMap() {
    static GameMap const k_map = loadMap("maps/tutorial.fpsmap");
    return k_map;
}

double xMm(PlayerState const& s) { return static_cast<double>(toMillimeters(s.position.x)); }
double zMm(PlayerState const& s) { return static_cast<double>(toMillimeters(s.position.z)); }

PlayerState groundedEgoAtZ(double x_mm, double z_mm, tutorial::Phase phase) {
    PlayerState s;
    s.agent_id = k_ego_agent_id;
    s.suit_type = SuitType::k_light;
    s.team_id = 0;
    s.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)), 0 * mm,
                                        exactLengthFromMm(std::llround(z_mm))};
    s.prev_position = s.position;
    s.grounded = true;
    s.weapons = tutorial::weaponsForPhase(phase);
    s.current_slot = tutorial::spawnSlotForPhase(phase);
    return s;
}

// The shore/corridor/arena floor -- what "standing on the ground" at `x_mm` means even where a
// roof (the corridor's or the arena's) happens to pass over that point; spawnSurfaceHeight would
// report the roof's top there instead (its own documented "highest surface wins" contract),
// which is right for a spawn but wrong for "put the ego on the floor under this roof". The
// terrain layer itself stays buried under shore_platform (the design's own "x >= 50 stays -36
// (under structures)"), so this reads tutorial_course.hpp's own sectionSpawnZmm rather than the
// map -- every call site here is at a k_fire..k_lessons x, all of which share that one floor.
PlayerState groundedEgoOnTheFloorAt(double x_mm, tutorial::Phase phase) {
    return groundedEgoAtZ(x_mm, tutorial::sectionSpawnZmm(phase), phase);
}

// spawnSurfaceHeight -- terrain or the top of a covering structure, whichever is higher -- for
// the few teleports that genuinely want a roof (k_building) or open ground with no roof overhead.
PlayerState groundedEgoOnTheHighestSurfaceAt(double x_mm, tutorial::Phase phase) {
    double const surface_mm =
        spawnSurfaceHeight(tutorialMap(), x_mm * mm, 0.0 * mm).numerical_value_in(mm);
    return groundedEgoAtZ(x_mm, surface_mm, phase);
}

// Drives the director/server one tick, in the documented order: beforeTick, apply the ego's
// input, server.tick(), afterTick.
struct Harness {
    GameMap map = tutorialMap();
    GameServer server{map, Slice{}, 64};
    TutorialDirector director{&map, /*respawn_delay_s=*/0.0};
    TutorialAppState app_state;

    void tick(PlayerInputState const& ego_input = {}) {
        director.beforeTick(server, app_state);
        server.setInput(k_ego_agent_id, ego_input);
        server.tick();
        director.afterTick(server, server.events());
    }

    // Answers the name prompt on the very next tick (name_answered latches, so this is
    // idempotent to call more than once).
    void answerName(std::string const& name = "Ben") {
        app_state.name_answered = true;
        app_state.player_name = name;
    }

    [[nodiscard]] std::optional<PlayerState> ego() const {
        for (PlayerState const& a : server.state().agents) {
            if (a.agent_id == k_ego_agent_id) return a;
        }
        return std::nullopt;
    }
};

// Advances a freshly-constructed Harness through k_name..k_building via the same teleport/real-
// physics mix the full-course test below uses (real movement for k_move, a real jump edge for
// k_jump, real ski physics for k_ski, teleports elsewhere), stopping the instant the director
// reaches k_gap -- so a caller can then probe k_gap's own completion rule from a clean,
// freshly-entered state without re-deriving this whole sequence.
void advanceToGapPhase(Harness& h) {
    h.tick();
    h.answerName("Ben");
    h.tick();  // k_move

    for (int t = 0; t < 400 && h.director.phase() == tutorial::Phase::k_move; ++t) {
        PlayerInputState in;
        in.move_left = true;
        h.tick(in);
    }
    for (int t = 0; t < 400 && h.director.phase() == tutorial::Phase::k_move; ++t) {
        PlayerInputState in;
        in.move_right = true;
        h.tick(in);
    }
    ASSERT_NE(h.director.phase(), tutorial::Phase::k_move) << "test setup: never saw both bounds";

    {
        PlayerState const grounded =
            groundedEgoOnTheHighestSurfaceAt(xMm(*h.ego()), h.director.phase());
        h.server.resetAgent(k_ego_agent_id, grounded);
        PlayerInputState in;
        in.jump_pressed = true;
        h.tick(in);
    }
    for (int t = 0; t < 50 && h.director.phase() == tutorial::Phase::k_jump; ++t) h.tick();
    ASSERT_NE(h.director.phase(), tutorial::Phase::k_jump) << "test setup: jump never registered";

    h.server.resetAgent(k_ego_agent_id, groundedEgoOnTheHighestSurfaceAt(tutorial::k_slope_x_mm,
                                                                         h.director.phase()));
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_ski);

    h.server.resetAgent(k_ego_agent_id, groundedEgoOnTheHighestSurfaceAt(tutorial::k_slope_x_mm,
                                                                         h.director.phase()));
    for (int t = 0; t < 1500 && h.director.phase() == tutorial::Phase::k_ski; ++t) {
        PlayerInputState in;
        in.move_right = true;
        in.ski_held = true;
        h.tick(in);
    }
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_bowl_exit)
        << "test setup: never accumulated 100 skiing ticks";

    h.server.resetAgent(k_ego_agent_id, groundedEgoOnTheHighestSurfaceAt(tutorial::k_bowl_exit_x_mm,
                                                                         h.director.phase()));
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_building);

    h.server.resetAgent(
        k_ego_agent_id,
        groundedEgoOnTheHighestSurfaceAt(
            (tutorial::k_roof_x_min_mm + tutorial::k_roof_x_max_mm) / 2.0, h.director.phase()));
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_gap) << "test setup: never reached k_gap";
}

// -- First beforeTick: tutor spectator, ego + five deployables at the k_name section -----------

TEST(TutorialDirectorTest, FirstBeforeTickAssignsTheTutorToSpectatorWithNoBody) {
    Harness h;
    h.tick();
    EXPECT_EQ(h.server.teamOf(tutorial::k_tutor_agent_id), k_spectator_team);
    for (PlayerState const& a : h.server.state().agents) {
        EXPECT_NE(a.agent_id, tutorial::k_tutor_agent_id);
    }
}

TEST(TutorialDirectorTest, FirstBeforeTickSpawnsTheEgoAtTheNameSectionOnTeamZero) {
    Harness h;
    h.tick();
    std::optional<PlayerState> const ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    EXPECT_NEAR(xMm(*ego), tutorial::sectionSpawnXmm(tutorial::Phase::k_name), 1.0);
    EXPECT_EQ(ego->team_id, 0);
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_name);
}

TEST(TutorialDirectorTest, FirstBeforeTickPlacesFiveDeployablesInCourseDeployablesOrder) {
    Harness h;
    h.tick();
    std::span<std::uint64_t const> const ids = h.director.deployableIds();
    ASSERT_EQ(ids.size(), 5u);
    std::array<double, 5> const expected_x = {74000.0, 78000.0, 82000.0, 92000.0, 96000.0};
    for (std::size_t i = 0; i < ids.size(); ++i) {
        DeployableState const* found = nullptr;
        for (DeployableState const& d : h.server.state().deployables) {
            if (d.id == ids[i]) found = &d;
        }
        ASSERT_NE(found, nullptr) << "id " << ids[i];
        EXPECT_NEAR(static_cast<double>(toMillimeters(found->center.x)), expected_x[i], 1.0) << i;
    }
    // Ids are server-minted and distinct.
    EXPECT_NE(ids[0], ids[1]);
    EXPECT_NE(ids[3], ids[4]);
}

// -- view(): the initial k_name view -------------------------------------------------------

TEST(TutorialDirectorTest, InitialViewHasOneTaskActiveAwaitingNameEveryGateFalse) {
    Harness h;
    h.tick();
    ui::TutorialView const& view = h.director.view();
    EXPECT_TRUE(view.active);
    ASSERT_EQ(view.tasks.size(), 1u);
    EXPECT_TRUE(view.tasks[0].active);
    EXPECT_FALSE(view.tasks[0].done);
    EXPECT_TRUE(view.awaiting_name);
    EXPECT_FALSE(view.show_energy_bar);
    EXPECT_FALSE(view.show_health_bars);
    EXPECT_FALSE(view.completed);
    EXPECT_FALSE(view.gates.move);
    EXPECT_FALSE(view.gates.jump);
    EXPECT_FALSE(view.gates.ski);
    EXPECT_FALSE(view.gates.jet);
    EXPECT_FALSE(view.gates.fire);
    EXPECT_FALSE(view.gates.weapon_slot_1);
    EXPECT_FALSE(view.gates.weapon_select);
    EXPECT_FALSE(view.gates.view_toggle);
}

// tutorial_course.hpp's armVisibleForPhase is false for every phase (no phase ever grants a
// throwable) -- the director's view() must reflect that from the very first afterTick, so the
// shell's weapons widget hides the arm/grenade row even though PlayerState::arm_item defaults to
// a live grenade regardless of phase.
TEST(TutorialDirectorTest, InitialViewHidesTheArmRow) {
    Harness h;
    h.tick();
    EXPECT_TRUE(h.director.view().hide_arm);
}

// -- The name prompt: never advances without an answer, greets by name once answered -----------

TEST(TutorialDirectorTest, PhaseNeverLeavesKNameWithoutAnAnsweredName) {
    Harness h;
    for (int t = 0; t < 50; ++t) {
        PlayerInputState in;
        in.move_left = (t % 2 == 0);
        in.move_right = (t % 2 == 1);
        h.tick(in);
    }
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_name);
}

TEST(TutorialDirectorTest, FirstTutorLineIsTheNameQuestionWithChatSubstitutedAndDrainsOnce) {
    Harness h;
    h.app_state.key_names.chat = "Y";
    h.tick();
    std::vector<std::string> const lines = h.director.takeTutorLines();
    ASSERT_EQ(lines.size(), 1u);
    EXPECT_NE(lines[0].find('Y'), std::string::npos);
    EXPECT_EQ(lines[0].find('{'), std::string::npos);
    EXPECT_TRUE(h.director.takeTutorLines().empty());
}

TEST(TutorialDirectorTest, AnsweringTheNameAdvancesToKMoveAndQueuesTheGreetingThenKMoveMessage) {
    Harness h;
    h.tick();
    (void)h.director.takeTutorLines();  // drop the k_name question
    h.answerName("Ben");
    h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_move);
    ASSERT_EQ(h.director.view().tasks.size(), 2u);
    EXPECT_TRUE(h.director.view().tasks[0].done);
    EXPECT_TRUE(h.director.view().tasks[1].active);
    std::vector<std::string> const lines = h.director.takeTutorLines();
    ASSERT_EQ(lines.size(), 2u);
    EXPECT_NE(lines[0].find("Ben"), std::string::npos);
    EXPECT_EQ(lines[1].find('{'), std::string::npos);
}

// -- Death mid-course respawns at the section spawn after respawn_delay_s * 100 ticks ----------

TEST(TutorialDirectorTest, DeathRespawnsAtTheSectionSpawnAfterTheConfiguredDelay) {
    GameMap const& map = tutorialMap();
    GameServer server(map, Slice{}, 64);
    TutorialDirector director(&map, /*respawn_delay_s=*/0.5);
    TutorialAppState app_state;
    app_state.name_answered = true;
    auto const tick = [&](PlayerInputState const& in = {}) {
        director.beforeTick(server, app_state);
        server.setInput(k_ego_agent_id, in);
        server.tick();
        director.afterTick(server, server.events());
    };
    auto const ego = [&]() -> std::optional<PlayerState> {
        for (PlayerState const& a : server.state().agents) {
            if (a.agent_id == k_ego_agent_id) return a;
        }
        return std::nullopt;
    };

    tick();  // spawns the ego, name already answered -> phase advances straight to k_move
    ASSERT_EQ(director.phase(), tutorial::Phase::k_move);
    ASSERT_TRUE(ego().has_value());
    ASSERT_TRUE(server.killAgent(k_ego_agent_id));
    tick();  // this tick's stepWorld kills it (armor drained)
    ASSERT_FALSE(ego().has_value()) << "test setup: the ego must actually be dead here";

    int ticks_until_respawn = 0;
    while (!ego().has_value() && ticks_until_respawn < 200) {
        tick();
        ++ticks_until_respawn;
    }
    ASSERT_TRUE(ego().has_value()) << "never respawned";
    EXPECT_EQ(ticks_until_respawn, 50) << "respawn_delay_s * 100 == 50 ticks";
    EXPECT_NEAR(xMm(*ego()), tutorial::sectionSpawnXmm(tutorial::Phase::k_move), 1.0);
}

// -- Section respawn z: makeSpawnStateOnSurface, keyed off sectionSpawnZmm(phase) --------------

TEST(TutorialDirectorTest, DeathRespawnsAtSectionSpawnZmmForTheCurrentPhase) {
    GameMap const& map = tutorialMap();
    GameServer server(map, Slice{}, 64);
    TutorialDirector director(&map, /*respawn_delay_s=*/0.0);
    TutorialAppState app_state;
    app_state.name_answered = true;
    auto const tick = [&](PlayerInputState const& in = {}) {
        director.beforeTick(server, app_state);
        server.setInput(k_ego_agent_id, in);
        server.tick();
        director.afterTick(server, server.events());
    };
    auto const ego = [&]() -> std::optional<PlayerState> {
        for (PlayerState const& a : server.state().agents) {
            if (a.agent_id == k_ego_agent_id) return a;
        }
        return std::nullopt;
    };
    tick();
    ASSERT_EQ(director.phase(), tutorial::Phase::k_move);
    ASSERT_TRUE(server.killAgent(k_ego_agent_id));
    tick();
    ASSERT_FALSE(ego().has_value());
    tick();
    ASSERT_TRUE(ego().has_value());
    EXPECT_NEAR(zMm(*ego()),
                tutorial::sectionSpawnZmm(director.phase()) + k_spawn_height_above_ground_mm, 5.0);
}

// Death mid-k_gap respawns on the building roof (24000 mm), never the valley floor or the ledge
// below it -- the section spawn k_gap's own row in physics/tutorial_course.hpp's table names.
TEST(TutorialDirectorTest, DeathDuringKGapRespawnsAtTheBuildingRoofsSectionHeight) {
    Harness h;
    advanceToGapPhase(h);
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_gap);
    ASSERT_TRUE(h.server.killAgent(k_ego_agent_id));
    h.tick();
    ASSERT_FALSE(h.ego().has_value()) << "test setup: the ego must actually be dead here";
    h.tick();
    ASSERT_TRUE(h.ego().has_value()) << "never respawned";
    EXPECT_NEAR(zMm(*h.ego()), 24000.0 + k_spawn_height_above_ground_mm, 5.0);
}

// -- k_gap completion: grounded with x in [k_far_shore_x_mm, k_tunnel_wall_x_min_mm) -----------

// The valley floor and the corridor floor (past the tunnel wall) must NOT complete k_gap, even
// though both are ordinary grounded positions -- only the ledge/shore band does.
TEST(TutorialDirectorTest, GapDoesNotCompleteOnTheValleyFloorOrPastTheTunnelWallButDoesOnTheLedge) {
    Harness h;
    advanceToGapPhase(h);

    h.server.resetAgent(k_ego_agent_id,
                        groundedEgoOnTheHighestSurfaceAt(30000.0, h.director.phase()));
    h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_gap)
        << "the valley floor (x 30000) must not complete k_gap";

    // x 70000 sits under the corridor roof, so spawnSurfaceHeight there resolves to the ROOF's
    // top, not the corridor floor -- placed directly on the shore/corridor floor (14000 mm, the
    // same floor k_fire..k_lessons spawn on) instead, per this file's own groundedEgoOnTheFloorAt
    // rationale above.
    h.server.resetAgent(k_ego_agent_id, groundedEgoAtZ(70000.0, 14000.0, h.director.phase()));
    h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_gap)
        << "the corridor floor past the tunnel wall (x 70000) must not complete k_gap";

    h.server.resetAgent(k_ego_agent_id,
                        groundedEgoOnTheHighestSurfaceAt(48000.0, h.director.phase()));
    h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_fire)
        << "the ledge (x 48000) must complete k_gap";
}

TEST(TutorialDirectorTest, GapCompletesOnTheShoreToo) {
    Harness h;
    advanceToGapPhase(h);

    h.server.resetAgent(k_ego_agent_id,
                        groundedEgoOnTheHighestSurfaceAt(65000.0, h.director.phase()));
    h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_fire)
        << "the shore (x 65000) must complete k_gap";
}

// -- Phase progression: teleport where position/flags alone decide completion, real input for
// the jump rule and for ski/jet (the same scripts physics/tutorial_course_test.cc validates),
// real fire for every event-gated phase. Also the smoke test: the course is playable by the
// numbers, all the way through the boss and the three view phases to completion. --------------

TEST(TutorialDirectorTest, AdvancesEveryPhaseToCompletionAndEndsWithGatesAllTrueOnBossDeath) {
    Harness h;
    h.tick();  // spawns the ego, queues the k_name question
    h.answerName("Ben");
    h.tick();  // k_name completes -> k_move; queues the greeting + k_move's message
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_move);
    std::size_t tutor_line_count = h.director.takeTutorLines().size();

    // k_move: seen at both x bounds (any order); cheap enough to really walk.
    for (int t = 0; t < 400 && h.director.phase() == tutorial::Phase::k_move; ++t) {
        PlayerInputState in;
        in.move_left = true;
        h.tick(in);
    }
    for (int t = 0; t < 400 && h.director.phase() == tutorial::Phase::k_move; ++t) {
        PlayerInputState in;
        in.move_right = true;
        h.tick(in);
    }
    ASSERT_NE(h.director.phase(), tutorial::Phase::k_move) << "never saw both move bounds";

    // k_jump: a real jump_pressed edge on a grounded ego (the one rule the plan insists be real).
    {
        PlayerState grounded = groundedEgoOnTheHighestSurfaceAt(xMm(*h.ego()), h.director.phase());
        h.server.resetAgent(k_ego_agent_id, grounded);
        PlayerInputState in;
        in.jump_pressed = true;
        h.tick(in);
    }
    for (int t = 0; t < 50 && h.director.phase() == tutorial::Phase::k_jump; ++t) h.tick();
    ASSERT_NE(h.director.phase(), tutorial::Phase::k_jump) << "jump never registered";

    // k_step: a pure position check -- teleport past it.
    h.server.resetAgent(k_ego_agent_id, groundedEgoOnTheHighestSurfaceAt(tutorial::k_slope_x_mm,
                                                                         h.director.phase()));
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_ski);

    // k_ski: skiing == true on 100 CUMULATIVE ticks -- real ski physics down the slope (the same
    // script physics/tutorial_course_test.cc's (a) uses), since `skiing` is recomputed fresh from
    // physics every tick and cannot be teleported.
    h.server.resetAgent(k_ego_agent_id, groundedEgoOnTheHighestSurfaceAt(tutorial::k_slope_x_mm,
                                                                         h.director.phase()));
    for (int t = 0; t < 1500 && h.director.phase() == tutorial::Phase::k_ski; ++t) {
        PlayerInputState in;
        in.move_right = true;
        in.ski_held = true;
        h.tick(in);
    }
    ASSERT_NE(h.director.phase(), tutorial::Phase::k_ski) << "never accumulated 100 skiing ticks";
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_bowl_exit);
    EXPECT_FALSE(h.director.view().show_energy_bar) << "energy bar hidden before k_building";

    // k_bowl_exit: a pure position check.
    h.server.resetAgent(k_ego_agent_id, groundedEgoOnTheHighestSurfaceAt(tutorial::k_bowl_exit_x_mm,
                                                                         h.director.phase()));
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_building);
    EXPECT_FALSE(h.director.view().show_health_bars) << "health bars still hidden";

    // k_building: grounded with x in [roof_min, roof_max] -- teleport straight onto the roof.
    h.server.resetAgent(
        k_ego_agent_id,
        groundedEgoOnTheHighestSurfaceAt(
            (tutorial::k_roof_x_min_mm + tutorial::k_roof_x_max_mm) / 2.0, h.director.phase()));
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_gap);
    EXPECT_TRUE(h.director.view().show_energy_bar) << "energy bar shown from k_building on";
    EXPECT_FALSE(h.director.view().show_health_bars) << "health bars hidden before k_fire";

    // k_gap's own valley hint: per the phase table, the hint is non-empty from k_gap ON (a
    // generic "stuck" line).
    h.server.resetAgent(k_ego_agent_id,
                        groundedEgoOnTheHighestSurfaceAt(30000.0, h.director.phase()));
    h.tick();
    EXPECT_FALSE(h.director.view().hint.empty()) << "hint is non-empty from k_gap on";

    // k_gap completes: grounded with x in [far_shore, tunnel_wall_x_min).
    h.server.resetAgent(
        k_ego_agent_id,
        groundedEgoOnTheHighestSurfaceAt(tutorial::k_far_shore_x_mm + 3000.0, h.director.phase()));
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_fire);
    EXPECT_TRUE(h.director.view().show_health_bars) << "health bars shown from k_fire on";
    EXPECT_TRUE(h.director.view().gates.weapon_slot_1) << "slot-1 gate opens at k_fire";
    EXPECT_FALSE(h.director.view().gates.weapon_select) << "weapon_select still closed at k_fire";
    EXPECT_FALSE(h.director.view().hint.empty()) << "the hint persists from k_gap onward";

    // The k_fire grant itself is applied on the tick just entered's beforeTick, i.e. the NEXT
    // h.tick() call -- fed a bare (default) input, exactly the stale `desired_slot == 0` a real
    // client's keymap would still send (it mirrors the OLD current_slot and cannot know about the
    // grant until it observes this tick's result). Without the one-tick override in
    // GameServer::setAgentWeapons/tick(), stepWorld's ordinary switch rule reads that stale slot
    // as an explicit request back to melee and reverts the grant.
    h.tick();
    EXPECT_EQ(h.ego()->current_slot, static_cast<std::uint8_t>(InventorySlot::k_sidearm))
        << "the ball launcher grant must survive the tick's own stale input";
    // From here on a real client mirrors the now-observed current_slot on every idle tick (only an
    // explicit weapon-key edge would request a different one, and none of the tutorial's slot keys
    // are even reachable before k_switch) -- feeding that same mirrored slot back for a few more
    // ticks must not drift the grant away.
    for (int t = 0; t < 5; ++t) {
        PlayerInputState in;
        in.desired_slot = h.ego()->current_slot;
        h.tick(in);
        EXPECT_EQ(h.ego()->current_slot, static_cast<std::uint8_t>(InventorySlot::k_sidearm))
            << "current_slot must stay on the sidearm while idle";
    }

    // k_fire: any FireEvent with owner == 0 -- one shot (from the granted sidearm, ball
    // launcher), aimed anywhere, completes it.
    {
        PlayerState const ego = *h.ego();
        PlayerInputState in;
        in.desired_slot = static_cast<std::uint8_t>(InventorySlot::k_sidearm);
        in.fire_pressed = true;
        in.aim_target = ego.position + Vec3<ExactLength>{10000 * mm, 0 * mm, 0 * mm};
        h.tick(in);
    }
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_blocks);

    // k_blocks: destroy the three 1-hp blocks with the (granted) ball launcher, one at a time,
    // repositioning close before each shot (real projectile flight and impact).
    for (double const block_x : tutorial::k_block_x_mm) {
        h.server.resetAgent(k_ego_agent_id,
                            groundedEgoOnTheFloorAt(block_x - 1500.0, h.director.phase()));
        bool destroyed = false;
        // The ball launcher's own 1 s cooldown gates repeat shots -- re-press fire_pressed every
        // ~110 ticks (cooldown plus a small margin) rather than once, so a missed first shot
        // still gets follow-ups within the tick budget.
        for (int t = 0; t < 500 && !destroyed; ++t) {
            PlayerState const ego = *h.ego();
            PlayerInputState in;
            in.desired_slot = static_cast<std::uint8_t>(InventorySlot::k_sidearm);
            in.fire_pressed = (t % 110 == 0);
            in.fire_held = (t % 110 == 0);
            in.aim_target = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(block_x)), 0 * mm,
                                                   ego.position.z};
            h.tick(in);
            destroyed = true;
            for (DeployableState const& d : h.server.state().deployables) {
                if (std::abs(static_cast<double>(toMillimeters(d.center.x)) - block_x) < 1.0) {
                    destroyed = false;  // still present -- not yet destroyed, keep trying
                }
            }
        }
        ASSERT_TRUE(destroyed) << "block at x=" << block_x << " was never destroyed";
    }
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_shielded)
        << "never destroyed all three 1 hp blocks";

    // k_shielded: cumulative damage >= k_shielded_damage_to_advance on the shielded ids -- a
    // handful of ball-launcher hits on the first one.
    h.server.resetAgent(
        k_ego_agent_id,
        groundedEgoOnTheFloorAt(tutorial::k_shielded_block_x_mm[0] - 1500.0, h.director.phase()));
    for (int shot = 0; shot < 10 && h.director.phase() == tutorial::Phase::k_shielded; ++shot) {
        for (int t = 0; t < 120 && h.director.phase() == tutorial::Phase::k_shielded; ++t) {
            PlayerState const ego = *h.ego();
            PlayerInputState in;
            in.desired_slot = static_cast<std::uint8_t>(InventorySlot::k_sidearm);
            in.fire_pressed = (t == 0);
            in.fire_held = (t == 0);
            in.aim_target = Vec3Point<ExactLength>{
                exactLengthFromMm(std::llround(tutorial::k_shielded_block_x_mm[0])), 0 * mm,
                ego.position.z};
            h.tick(in);
        }
    }
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_switch)
        << "never dealt k_shielded_damage_to_advance cumulative damage";
    EXPECT_TRUE(h.director.view().gates.weapon_select) << "weapon_select opens at k_switch";

    // k_switch: both shielded blocks destroyed -- chaingun_s (slot 2, granted on entry) finishes
    // the first (already damaged) and the second. Aimed at the block's own centre (its z-span is
    // 14..16 m) rather than the ego's own floor-level z: chaingun_s's round is fast enough
    // (833 m/s) that a level shot exactly at floor height can graze the shore_platform's own top
    // face over the 1.5 m gap and self-collide with the environment before it ever reaches the
    // block.
    for (double const block_x : tutorial::k_shielded_block_x_mm) {
        h.server.resetAgent(k_ego_agent_id,
                            groundedEgoOnTheFloorAt(block_x - 1500.0, h.director.phase()));
        for (int t = 0; t < 400 && h.director.phase() == tutorial::Phase::k_switch; ++t) {
            PlayerInputState in;
            in.desired_slot = static_cast<std::uint8_t>(InventorySlot::k_small);  // chaingun_s
            in.fire_held = true;
            in.aim_target = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(block_x)), 0 * mm,
                                                   exactLengthFromMm(15000)};
            h.tick(in);
        }
    }
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_lessons)
        << "never destroyed both shielded blocks";

    // k_lessons: a pure position check.
    h.server.resetAgent(
        k_ego_agent_id,
        groundedEgoOnTheFloorAt(tutorial::k_arena_entry_x_mm + 1000.0, h.director.phase()));
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_boss);

    // k_boss: the heavy is spawned on the NEXT beforeTick after k_lessons completes (this one) --
    // killing it (the same authoritative death path any lethal hit uses) completes the phase
    // regardless of how the damage was dealt.
    h.tick();

    // Death mid-k_boss respawns on the shore platform's own floor (14000 mm), NOT the arena roof
    // spawnSurfaceHeight would resolve to there (the arena sits under a roof) -- exactly the bug
    // sectionSpawnZmm/makeSpawnStateOnSurface exist to avoid.
    ASSERT_TRUE(h.server.killAgent(k_ego_agent_id));
    h.tick();
    ASSERT_FALSE(h.ego().has_value()) << "test setup: the ego must actually be dead here";
    h.tick();
    ASSERT_TRUE(h.ego().has_value()) << "never respawned";
    EXPECT_NEAR(zMm(*h.ego()), 14000.0 + k_spawn_height_above_ground_mm, 5.0)
        << "k_boss respawn must land on the shore floor, not the arena roof";

    ASSERT_TRUE(h.server.killAgent(tutorial::k_boss_agent_id));
    for (int t = 0; t < 10 && h.director.phase() == tutorial::Phase::k_boss; ++t) h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_view_3d) << "boss death never registered";

    // The three view phases: driven purely by TutorialAppState, no physical action needed.
    h.app_state.view = TutorialViewKind::k_side_3d;
    h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_view_third);
    h.app_state.view = TutorialViewKind::k_third;
    h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_view_first);
    h.app_state.view = TutorialViewKind::k_first;
    h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_done);

    EXPECT_TRUE(h.director.view().completed);
    ASSERT_EQ(h.director.view().tasks.size(), 17u);
    for (ui::TutorialTask const& task : h.director.view().tasks) EXPECT_TRUE(task.done);
    ui::TutorialGates const& gates = h.director.view().gates;
    EXPECT_TRUE(gates.move);
    EXPECT_TRUE(gates.jump);
    EXPECT_TRUE(gates.ski);
    EXPECT_TRUE(gates.jet);
    EXPECT_TRUE(gates.fire);
    EXPECT_TRUE(gates.weapon_slot_1);
    EXPECT_TRUE(gates.weapon_select);
    EXPECT_TRUE(gates.view_toggle);

    // Smoke: one tutor line per phase entry (k_name..k_done, 18 entries) plus the k_move
    // greeting -- already drained k_name's own question and k_move's own {greeting, message}
    // pair above (tutor_line_count), so what remains is every entry from k_jump on.
    tutor_line_count += h.director.takeTutorLines().size();
    EXPECT_EQ(tutor_line_count, static_cast<std::size_t>(tutorial::k_phase_count) + 1);
}

}  // namespace
}  // namespace unbound::app
