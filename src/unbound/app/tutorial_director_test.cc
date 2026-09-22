#include "src/unbound/app/tutorial_director.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/app/key_picker.hpp"
#include "src/unbound/app/player_config.hpp"
#include "src/unbound/app/session.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/game_config_fields.hpp"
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

// The loadouts domain's suit/weapon-slot EnumFields start with EMPTY choices (config stays free
// of a `physics` dependency -- see game_config_fields.hpp's setEnumFieldChoices). The smoke test
// below round-trips a full GameConfig (installPlayerConfig -> loadGameConfigFromDomains), which
// touches every domain including k_loadouts, so this test binary needs SOME choices installed to
// parse the seeded loadout defaults back with no warnings -- mirrors config/game_config_test.cc's
// own setup.
bool const k_g_loadout_test_choices_installed = [] {
    std::vector<std::string_view> const suit_choices = {"light", "medium", "heavy"};
    std::vector<std::string_view> const weapon_choices = {
        "none", "pistol", "shotgun", "chaingun_s", "disc_launcher_s", "disc_launcher_m", "mortar"};
    std::vector<std::string_view> const melee_choices = {"melee", "shock_lance"};
    for (int i = 1; i <= 9; ++i) {
        std::string const n = std::to_string(i);
        setEnumFieldChoices("loadout_" + n + "_suit", suit_choices);
        setEnumFieldChoices("loadout_" + n + "_melee", melee_choices);
        setEnumFieldChoices("loadout_" + n + "_weapon_1", weapon_choices);
        setEnumFieldChoices("loadout_" + n + "_weapon_2", weapon_choices);
        setEnumFieldChoices("loadout_" + n + "_weapon_3", weapon_choices);
        setEnumFieldChoices("loadout_" + n + "_weapon_4", weapon_choices);
        setEnumFieldChoices("loadout_" + n + "_arm_weapon", weapon_choices);
    }
    return true;
}();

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
// (under structures)"), so this reads tutorial_course.hpp's own sectionSpawn rather than the map
// -- every call site here is at a k_fire..k_lessons x, all of which share that one floor.
PlayerState groundedEgoOnTheFloorAt(double x_mm, tutorial::Phase phase) {
    return groundedEgoAtZ(x_mm, tutorial::sectionSpawn(phase).z_mm, phase);
}

// spawnSurfaceHeight -- terrain or the top of a covering structure, whichever is higher -- for
// the few teleports that genuinely want a roof (k_building) or open ground with no roof overhead.
PlayerState groundedEgoOnTheHighestSurfaceAt(double x_mm, tutorial::Phase phase) {
    double const surface_mm =
        spawnSurfaceHeight(tutorialMap(), x_mm * mm, 0.0 * mm).numerical_value_in(mm);
    return groundedEgoAtZ(x_mm, surface_mm, phase);
}

// A body well clear of any surface at `x_mm` (5 m above the highest one), not grounded -- for
// PLAN-tutorial-key-setup's full-slice position triggers, which must complete from an airborne
// crossing exactly as they do from a grounded one. One real GameServer::tick() (10 ms of fall)
// still leaves it clear of the ground, so afterTick observes a freshly-computed grounded == false.
PlayerState airborneEgoAt(double x_mm, tutorial::Phase phase) {
    double const surface_mm =
        spawnSurfaceHeight(tutorialMap(), x_mm * mm, 0.0 * mm).numerical_value_in(mm);
    PlayerState s = groundedEgoAtZ(x_mm, surface_mm + 5000.0, phase);
    s.grounded = false;
    return s;
}

// A body standing exactly at a parcours station's own checkpoint centre (PLAN-tutorial-3d-
// parcours) -- checkpointContains is inclusive, so this alone satisfies every station except
// k_p_dash/k_p_grind/k_p_speed, which additionally need their own latch/speed set on the body.
// \pre `checkpointForPhase(phase)` has a value (every k_p_* phase does).
PlayerState parcoursEgoAtCheckpoint(tutorial::Phase phase) {
    tutorial::CourseCheckpoint const checkpoint = *tutorial::checkpointForPhase(phase);
    PlayerState s = groundedEgoAtZ(checkpoint.center.x_mm, checkpoint.center.z_mm, phase);
    s.position.y = exactLengthFromMm(std::llround(checkpoint.center.y_mm));
    s.prev_position = s.position;
    return s;
}

// Drives the director/server one tick, in the documented order: beforeTick, apply the ego's
// input, server.tick(), afterTick.
struct Harness {
    GameMap map = tutorialMap();
    GameServer server{map, Slice{}, 64};
    TutorialDirector director{/*respawn_delay_s=*/0.0, &map};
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

// Advances a freshly-constructed Harness through k_name..k_bowl_exit via the same teleport/real-
// physics mix the full-course test below uses (real movement for k_move, a real jump edge for
// k_jump, real ski physics for k_ski, teleports elsewhere), stopping the instant the director
// reaches k_building -- so a caller can then land on the roof at an x of its own choosing.
void advanceToBuildingPhase(Harness& h) {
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

    h.server.resetAgent(k_ego_agent_id, groundedEgoOnTheHighestSurfaceAt(
                                            *tutorial::phaseAdvanceXMm(tutorial::Phase::k_step),
                                            h.director.phase()));
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_ski);

    h.server.resetAgent(k_ego_agent_id, groundedEgoOnTheHighestSurfaceAt(
                                            *tutorial::phaseAdvanceXMm(tutorial::Phase::k_step),
                                            h.director.phase()));
    for (int t = 0; t < 1500 && h.director.phase() == tutorial::Phase::k_ski; ++t) {
        PlayerInputState in;
        in.move_right = true;
        in.ski_held = true;
        h.tick(in);
    }
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_bowl_exit)
        << "test setup: never accumulated 100 skiing ticks";

    h.server.resetAgent(
        k_ego_agent_id,
        groundedEgoOnTheHighestSurfaceAt(*tutorial::phaseAdvanceXMm(tutorial::Phase::k_bowl_exit),
                                         h.director.phase()));
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_building);
}

// advanceToBuildingPhase, then lands on the house's mid-plane (phaseAdvanceXMm(k_building)) and
// confirms k_gap -- so a caller can then probe k_gap's own completion rule from a clean,
// freshly-entered state without re-deriving this whole sequence.
void advanceToGapPhase(Harness& h) {
    advanceToBuildingPhase(h);
    h.server.resetAgent(k_ego_agent_id, groundedEgoOnTheHighestSurfaceAt(
                                            *tutorial::phaseAdvanceXMm(tutorial::Phase::k_building),
                                            h.director.phase()));
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_gap) << "test setup: never reached k_gap";
}

// Fast-forwards a fresh Harness all the way from k_name to k_p_leave (PLAN-tutorial-3d-parcours'
// own first parcours station): teleports for every pure-position phase (mirroring
// advanceToGapPhase/advanceToBuildingPhase), real combat against the course's own deployables for
// k_fire..k_grenades (the same patterns AdvancesEveryPhaseToCompletionAndEndsWithGatesAllTrueOn-
// BossDeath below uses), a direct kill for the boss and a bare `keys_configured = true` rather
// than the full key_picker/player_config round trip (that integration is PLAN-tutorial-key-
// setup's own test surface, already covered end-to-end by the smoke test below) -- so new
// parcours-only tests can reach the parcours cheaply without re-deriving this whole sequence.
// Also exercises `gates.side_view`'s own contract for the three view phases and k_keys (true
// throughout, false the instant k_p_leave starts) since every caller passes through them anyway.
void advanceToBossPhase(Harness& h) {
    advanceToGapPhase(h);
    h.server.resetAgent(
        k_ego_agent_id,
        groundedEgoOnTheHighestSurfaceAt(
            *tutorial::phaseAdvanceXMm(tutorial::Phase::k_gap) + 1000.0, h.director.phase()));
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_fire);
    h.tick();  // the ball launcher grant lands on the next beforeTick

    for (double const block_x : tutorial::k_block_x_mm) {
        h.server.resetAgent(k_ego_agent_id,
                            groundedEgoOnTheFloorAt(block_x - 1500.0, h.director.phase()));
        bool destroyed = false;
        for (int t = 0; t < 500 && !destroyed; ++t) {
            PlayerState const ego = *h.ego();
            PlayerInputState in;
            in.desired_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
            in.fire_pressed = (t % 110 == 0);
            in.fire_held = (t % 110 == 0);
            in.aim_target = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(block_x)), 0 * mm,
                                                   ego.position.z};
            h.tick(in);
            destroyed = true;
            for (DeployableState const& d : h.server.state().deployables) {
                if (std::abs(static_cast<double>(toMillimeters(d.center.x)) - block_x) < 1.0) {
                    destroyed = false;
                }
            }
        }
        ASSERT_TRUE(destroyed) << "test setup: block at x=" << block_x << " was never destroyed";
    }
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_room);

    h.server.resetAgent(k_ego_agent_id,
                        groundedEgoOnTheFloorAt(*tutorial::phaseAdvanceXMm(tutorial::Phase::k_room),
                                                h.director.phase()));
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_shielded);
    h.tick();  // the pistol grant

    h.server.resetAgent(
        k_ego_agent_id,
        groundedEgoOnTheFloorAt(tutorial::k_shielded_block_x_mm[0] - 1100.0, h.director.phase()));
    for (int t = 0; t < 200 && h.director.phase() == tutorial::Phase::k_shielded; ++t) {
        PlayerInputState in;
        in.desired_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
        in.fire_pressed = (t % 20 == 0);
        in.aim_target = Vec3Point<ExactLength>{
            exactLengthFromMm(std::llround(tutorial::k_shielded_block_x_mm[0])), 0 * mm,
            exactLengthFromMm(8000)};
        h.tick(in);
    }
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_disc)
        << "test setup: the pistol shot never landed a hit";
    h.tick();  // the disc launcher grant

    for (int t = 0; t < 400 && h.director.phase() == tutorial::Phase::k_disc; ++t) {
        PlayerInputState in;
        in.desired_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        in.fire_pressed = (t % 70 == 0);
        in.aim_target = Vec3Point<ExactLength>{
            exactLengthFromMm(std::llround(tutorial::k_shielded_block_x_mm[0])), 0 * mm,
            exactLengthFromMm(8000)};
        h.tick(in);
    }
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_grenades)
        << "test setup: the first shielded block was never destroyed";

    h.server.resetAgent(
        k_ego_agent_id,
        groundedEgoOnTheFloorAt(tutorial::k_shielded_block_x_mm[1] - 1100.0, h.director.phase()));
    for (int t = 0; t < 400 && h.director.phase() == tutorial::Phase::k_grenades; ++t) {
        PlayerInputState in;
        in.desired_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        in.fire_pressed = (t % 70 == 0);
        in.aim_target = Vec3Point<ExactLength>{
            exactLengthFromMm(std::llround(tutorial::k_shielded_block_x_mm[1])), 0 * mm,
            exactLengthFromMm(8000)};
        h.tick(in);
    }
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_lessons)
        << "test setup: the second shielded block was never destroyed";

    h.server.resetAgent(
        k_ego_agent_id,
        groundedEgoOnTheFloorAt(*tutorial::phaseAdvanceXMm(tutorial::Phase::k_lessons) + 1000.0,
                                h.director.phase()));
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_boss);
    h.tick();  // spawns the boss
}

// advanceToBossPhase, then kills the boss, walks the view phases and answers k_keys.
void advanceToPLeavePhase(Harness& h) {
    advanceToBossPhase(h);
    if (::testing::Test::HasFatalFailure()) return;

    ASSERT_TRUE(h.server.killAgent(tutorial::k_boss_agent_id));
    for (int t = 0; t < 10 && h.director.phase() == tutorial::Phase::k_boss; ++t) h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_view_3d)
        << "test setup: boss death never registered";

    h.app_state.view = TutorialViewKind::k_side_3d;
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_view_third);
    EXPECT_TRUE(h.director.view().gates.side_view)
        << "side_view stays open through the view phases";
    h.app_state.view = TutorialViewKind::k_third;
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_view_first);
    EXPECT_TRUE(h.director.view().gates.side_view);
    h.app_state.view = TutorialViewKind::k_first;
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_keys);
    EXPECT_TRUE(h.director.view().gates.side_view) << "side_view stays open through k_keys";

    h.app_state.keys_configured = true;
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_p_leave)
        << "test setup: k_keys never advanced";
    EXPECT_FALSE(h.director.view().gates.side_view)
        << "side_view closes the instant the parcours starts";
}

// -- Zone-scoped checklist + proceed hint (PLAN-tutorial-playtest-findings finding 2) -----------

// Crossing phaseAdvanceXMm(k_gap) (68000) completes k_gap (a single-phase zone) but must NOT
// switch the checklist to k_fire's zone yet if the landing is still more than
// k_zone_arrival_radius_mm from the fire zone's own sectionSpawn (70000, 0) -- a full-slice
// trigger like k_gap's own can be crossed from an overshoot far past it (PLAN-tutorial-3d-
// parcours: "a phase can never be missed by passing over or beside its landmark"), and the view
// keeps showing k_gap's own zone, done, with the proceed hint, until the ego actually comes
// within the arrival radius.
TEST(TutorialDirectorTest, ZoneStaysOnTheFinishedZoneUntilEgoArrivesAtTheNextZonesSpawn) {
    Harness h;
    advanceToGapPhase(h);
    double const k_gap_overshoot_past_the_arrival_radius_mm =
        tutorial::sectionSpawn(tutorial::Phase::k_fire).x_mm + tutorial::k_zone_arrival_radius_mm +
        5000.0;
    ASSERT_GE(k_gap_overshoot_past_the_arrival_radius_mm,
              *tutorial::phaseAdvanceXMm(tutorial::Phase::k_gap));
    h.server.resetAgent(k_ego_agent_id,
                        groundedEgoOnTheHighestSurfaceAt(k_gap_overshoot_past_the_arrival_radius_mm,
                                                         h.director.phase()));
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_fire) << "test setup: never left k_gap";

    ui::TutorialView const& lagging = h.director.view();
    ASSERT_EQ(lagging.tasks.size(), 1u) << "k_gap is a singleton zone";
    EXPECT_TRUE(lagging.tasks[0].done);
    EXPECT_FALSE(lagging.tasks[0].active);
    EXPECT_EQ(lagging.hint, "You may proceed to the next task (move right).");

    // Still outside the arrival radius: another tick must not switch it early.
    h.tick();
    EXPECT_EQ(h.director.view().tasks.size(), 1u);
    EXPECT_EQ(h.director.view().hint, "You may proceed to the next task (move right).");

    h.server.resetAgent(k_ego_agent_id, groundedEgoOnTheFloorAt(
                                            tutorial::sectionSpawn(tutorial::Phase::k_fire).x_mm,
                                            h.director.phase()));
    h.tick();
    ui::TutorialView const& switched = h.director.view();
    ASSERT_EQ(switched.tasks.size(), 1u) << "k_fire is the first task of its own zone";
    EXPECT_TRUE(switched.tasks[0].active);
    EXPECT_FALSE(switched.tasks[0].done);
    EXPECT_NE(switched.hint, "You may proceed to the next task (move right).");
}

// -- The boss's in-front branch fires its shotgun through the real sim ---------------------------

// The player stands in front of the boss (smaller x, same y) -- the in-front volley runs slots
// {4, 3, 2, 1}, the shotgun last. Over three full boss cycles, some tick must carry a whole
// shotgun volley: weaponSpec(k_shotgun).pellets FireEvents from the boss, all k_chaingun_round.
TEST(TutorialDirectorTest, BossFiresAShotgunVolleyAtAnEgoInFront) {
    Harness h;
    advanceToBossPhase(h);
    if (HasFatalFailure()) return;

    std::optional<double> boss_x_mm;
    for (PlayerState const& a : h.server.state().agents) {
        if (a.agent_id == tutorial::k_boss_agent_id) boss_x_mm = xMm(a);
    }
    ASSERT_TRUE(boss_x_mm.has_value()) << "test setup: the boss never spawned";

    std::size_t const pellets = weaponSpec(WeaponType::k_shotgun).pellets;
    std::int32_t const cycle_ticks = k_boss_launch_ticks + 1000;
    bool volley_seen = false;
    for (std::int32_t t = 0; t < 3 * cycle_ticks && !volley_seen; ++t) {
        std::optional<PlayerState> const ego = h.ego();
        if (ego.has_value() && xMm(*ego) >= *boss_x_mm) {
            ADD_FAILURE() << "the ego drifted behind the boss";
            break;
        }
        h.tick();
        std::size_t boss_rounds = 0;
        for (FireEvent const& f : h.server.events().fires) {
            if (f.owner == tutorial::k_boss_agent_id &&
                f.kind == ProjectileKind::k_chaingun_round) {
                ++boss_rounds;
            }
        }
        if (boss_rounds == pellets) volley_seen = true;
    }
    EXPECT_TRUE(volley_seen) << "the boss never fired a shotgun volley at an ego in front of it";
}

// -- bossName(): the roster name the director hands to whoever builds the boss's PlayerTag ------

TEST(TutorialDirectorTest, BossNameReturnsTheCoursesBossName) {
    Harness h;
    EXPECT_EQ(h.director.bossName(), tutorial::k_boss_name);
}

// -- Before the first beforeTick: deployableIds() empty, phase() k_name, view() the default -----
// (TutorialDirector::view()'s own doc: "as of the last afterTick (or the initial k_name view
// before any tick)"; deployableIds()'s own doc: "empty before the first beforeTick".)

TEST(TutorialDirectorTest, BeforeAnyTickDeployableIdsAreEmptyAndPhaseIsKName) {
    Harness h;
    EXPECT_TRUE(h.director.deployableIds().empty());
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_name);
}

// The constructor already runs the k_name view (a fresh Harness never ticks here) -- the
// "or the initial k_name view before any tick" half of view()'s own doc, not just the "as of the
// last afterTick" half the other tests exercise.
TEST(TutorialDirectorTest, BeforeAnyTickViewIsAlreadyTheInitialKNameView) {
    Harness h;
    ui::TutorialView const& view = h.director.view();
    EXPECT_TRUE(view.active);
    ASSERT_EQ(view.tasks.size(), 1u);
    EXPECT_TRUE(view.tasks[0].active);
    EXPECT_FALSE(view.tasks[0].done);
    EXPECT_TRUE(view.awaiting_name);
    EXPECT_FALSE(view.completed);
    EXPECT_TRUE(view.hide_melee);
    EXPECT_TRUE(view.hide_arm);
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
    EXPECT_NEAR(xMm(*ego), tutorial::sectionSpawn(tutorial::Phase::k_name).x_mm, 1.0);
    EXPECT_EQ(ego->team_id, 0);
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_name);
}

// -- takeFreshEgoSlot: arms runPhysicsThread's ego_slot_override for the spawns the director
// writes directly (session.cpp's RespawnRequest path never sees these) ---------------------------

TEST(TutorialDirectorTest, FirstBeforeTickArmsFreshEgoSlotToTheSpawnedCurrentSlot) {
    Harness h;
    h.tick();
    std::optional<PlayerState> const ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    std::optional<std::uint8_t> const fresh_slot = h.director.takeFreshEgoSlot();
    ASSERT_TRUE(fresh_slot.has_value());
    EXPECT_EQ(*fresh_slot, ego->current_slot);
    EXPECT_FALSE(h.director.takeFreshEgoSlot().has_value()) << "must drain, not repeat";
}

TEST(TutorialDirectorTest, ATickThatDoesNotRespawnTheEgoLeavesFreshEgoSlotUnset) {
    Harness h;
    h.tick();
    ASSERT_TRUE(h.director.takeFreshEgoSlot().has_value());  // drain the initial spawn
    h.answerName("Ben");
    h.tick();  // an ordinary tick: no spawn/respawn
    EXPECT_FALSE(h.director.takeFreshEgoSlot().has_value());
}

TEST(TutorialDirectorTest, FirstBeforeTickPlacesFiveDeployablesInCourseDeployablesOrder) {
    Harness h;
    h.tick();
    std::span<std::uint64_t const> const ids = h.director.deployableIds();
    ASSERT_EQ(ids.size(), 5u);
    std::array<double, 5> const expected_x = {82000.0, 86000.0, 90000.0, 98000.0, 120000.0};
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
    EXPECT_FALSE(view.gates.throw_grenade);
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

// tutorial_course.hpp's meleeVisibleForPhase is false for every 2D phase (k_name is one of
// them) -- the director's view() must reflect that from the very first afterTick too.
TEST(TutorialDirectorTest, InitialViewHidesTheMeleeRow) {
    Harness h;
    h.tick();
    EXPECT_TRUE(h.director.view().hide_melee);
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

// beforeTick's own doc: a startup race can leave app_state.key_names empty on the director's
// first (few) beforeTick calls (main has not yet published a real TutorialAppState) -- the
// k_name message must wait for the first call whose key_names.chat is non-empty rather than
// substitute "(unbound)" once, and must then queue exactly once.
TEST(TutorialDirectorTest, NameMessageWaitsForNonEmptyKeyNamesThenQueuesOnce) {
    Harness h;
    h.tick();
    EXPECT_TRUE(h.director.takeTutorLines().empty())
        << "must not queue with key_names still at their default (empty) value";

    h.tick();
    EXPECT_TRUE(h.director.takeTutorLines().empty()) << "must keep waiting while still empty";

    h.app_state.key_names.chat = "Y";
    h.tick();
    std::vector<std::string> const lines = h.director.takeTutorLines();
    ASSERT_EQ(lines.size(), 1u) << "queues exactly once now that key_names is non-empty";
    EXPECT_NE(lines[0].find('Y'), std::string::npos);
    EXPECT_EQ(lines[0].find('{'), std::string::npos);

    h.tick();
    EXPECT_TRUE(h.director.takeTutorLines().empty()) << "must not queue it again on a later tick";
}

TEST(TutorialDirectorTest, AnsweringTheNameAdvancesToKMoveAndQueuesTheGreetingThenKMoveMessage) {
    Harness h;
    h.app_state.key_names.chat = "C";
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
    TutorialDirector director(/*respawn_delay_s=*/0.5, &map);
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
    EXPECT_NEAR(xMm(*ego()), tutorial::sectionSpawn(tutorial::Phase::k_move).x_mm, 1.0);
}

// -- Section respawn z: makeSpawnStateOnSurface, keyed off sectionSpawnZmm(phase) --------------

TEST(TutorialDirectorTest, DeathRespawnsAtSectionSpawnZmmForTheCurrentPhase) {
    GameMap const& map = tutorialMap();
    GameServer server(map, Slice{}, 64);
    TutorialDirector director(/*respawn_delay_s=*/0.0, &map);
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
                tutorial::sectionSpawn(director.phase()).z_mm + k_spawn_height_above_ground_mm,
                5.0);
}

TEST(TutorialDirectorTest, DeathRespawnArmsFreshEgoSlotAgainAtTheNewPhasesDefaultSlot) {
    GameMap const& map = tutorialMap();
    GameServer server(map, Slice{}, 64);
    TutorialDirector director(/*respawn_delay_s=*/0.0, &map);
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
    ASSERT_TRUE(director.takeFreshEgoSlot().has_value());  // drain the initial spawn
    ASSERT_TRUE(server.killAgent(k_ego_agent_id));
    tick();  // this tick's stepWorld kills it (armor drained)
    ASSERT_FALSE(ego().has_value()) << "test setup: the ego must actually be dead here";
    EXPECT_FALSE(director.takeFreshEgoSlot().has_value()) << "dying is not a fresh spawn";

    tick();  // respawn_delay_s == 0: this tick's beforeTick respawns the ego
    ASSERT_TRUE(ego().has_value()) << "test setup: never respawned";
    std::optional<std::uint8_t> const fresh_slot = director.takeFreshEgoSlot();
    ASSERT_TRUE(fresh_slot.has_value())
        << "the post-death respawn must arm the same fresh-slot signal the initial spawn does";
    EXPECT_EQ(*fresh_slot, ego()->current_slot);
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

// -- k_gap completion: a FULL SLICE at phaseAdvanceXMm(k_gap) (68000), bounded only in x --------

// Short of the trigger -- the valley floor, or airborne 1 mm short of it -- must NOT complete
// k_gap; reaching or passing it, even airborne (never landing), does (PLAN-tutorial-key-setup:
// the roof/gap triggers used to require `grounded`, which a jetting player could fly straight
// past).
TEST(TutorialDirectorTest, GapCompletesAtPhaseAdvanceXMmEvenAirborneNotBeforeIt) {
    Harness h;
    advanceToGapPhase(h);
    double const advance_x_mm = *tutorial::phaseAdvanceXMm(tutorial::Phase::k_gap);

    h.server.resetAgent(k_ego_agent_id,
                        groundedEgoOnTheHighestSurfaceAt(30000.0, h.director.phase()));
    h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_gap)
        << "the valley floor (x 30000) must not complete k_gap";

    h.server.resetAgent(k_ego_agent_id, airborneEgoAt(advance_x_mm - 1.0, h.director.phase()));
    h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_gap)
        << "1 mm short of phaseAdvanceXMm(k_gap), airborne, must not complete k_gap";

    h.server.resetAgent(k_ego_agent_id, airborneEgoAt(advance_x_mm, h.director.phase()));
    h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_fire)
        << "phaseAdvanceXMm(k_gap), airborne and never grounded, must complete k_gap";
}

// Acceptance criterion / test contract: "an ego crossing x = phaseAdvanceXMm(k_building) airborne
// and never grounded over the house completes k_building" -- the draft's own bug report (the old
// rule demanded `grounded` inside the house's footprint, which a jetting player flies straight
// past). z is well above the house's own roof (24 m) so the body is genuinely airborne over it,
// not resting on anything.
TEST(TutorialDirectorTest, BuildingCompletesAirborneNeverGroundedOverTheHouse) {
    Harness h;
    advanceToBuildingPhase(h);
    double const advance_x_mm = *tutorial::phaseAdvanceXMm(tutorial::Phase::k_building);

    PlayerState airborne = groundedEgoAtZ(advance_x_mm, 40000.0, h.director.phase());
    airborne.grounded = false;
    h.server.resetAgent(k_ego_agent_id, airborne);
    h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_gap)
        << "crossing phaseAdvanceXMm(k_building) airborne (never grounded) must complete "
        << "k_building";
}

TEST(TutorialDirectorTest, GapCompletesOnTheShoreToo) {
    Harness h;
    advanceToGapPhase(h);

    h.server.resetAgent(k_ego_agent_id,
                        groundedEgoOnTheHighestSurfaceAt(70000.0, h.director.phase()));
    h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_fire)
        << "the shore (x 70000) must complete k_gap";
}

// -- k_shielded's own completion is phase-aware (PLAN-improve-first-half-of-tutorial finding
// pass leftovers (a)): a DeployableDamageEvent landing on the first shielded block before the
// director's phase has actually reached k_shielded must not be remembered for later, or k_shielded
// would complete the instant it is entered instead of on an actual landed hit. Drives phase
// changes with synthetic events fed straight to afterTick (the same seam GameServer::tick()
// populates WorldStepEvents through) rather than real combat, since only the event's presence,
// never its physical origin, matters to the director. -----------------------------------------

TEST(TutorialDirectorTest, PistolHitOnShieldedBlockBeforeKShieldedDoesNotAutoCompleteIt) {
    Harness h;
    h.app_state.key_names.chat = "C";
    advanceToGapPhase(h);
    h.server.resetAgent(
        k_ego_agent_id,
        groundedEgoOnTheHighestSurfaceAt(
            *tutorial::phaseAdvanceXMm(tutorial::Phase::k_gap) + 1000.0, h.director.phase()));
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_fire);
    std::uint64_t const shielded_block_0_id = h.director.deployableIds()[3];

    auto const tick_with_events = [&](WorldStepEvents extra) {
        h.director.beforeTick(h.server, h.app_state);
        h.server.setInput(k_ego_agent_id, {});
        h.server.tick();
        WorldStepEvents events = h.server.events();
        events.fires.insert(events.fires.end(), extra.fires.begin(), extra.fires.end());
        events.deployable_damage.insert(events.deployable_damage.end(),
                                        extra.deployable_damage.begin(),
                                        extra.deployable_damage.end());
        events.deployable_destroyed.insert(events.deployable_destroyed.end(),
                                           extra.deployable_destroyed.begin(),
                                           extra.deployable_destroyed.end());
        h.director.afterTick(h.server, events);
    };

    // The stray hit: lands on the first shielded block while the phase is still k_fire, well
    // before k_shielded is even reached.
    {
        WorldStepEvents extra;
        extra.deployable_damage.push_back(DeployableDamageEvent{0, shielded_block_0_id, 1});
        tick_with_events(extra);
    }
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_fire)
        << "test setup: the stray hit must not itself change the current phase";

    // k_fire -> k_blocks: a synthetic FireEvent for the ego (owner defaults to k_ego_agent_id).
    tick_with_events(WorldStepEvents{.fires = {FireEvent{}}});
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_blocks);

    // k_blocks -> k_room: synthetic DeployableDestroyedEvent for each of the three 1 hp blocks.
    for (std::size_t i = 0; i < 3; ++i) {
        tick_with_events(WorldStepEvents{
            .deployable_destroyed = {DeployableDestroyedEvent{0, h.director.deployableIds()[i]}}});
    }
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_room);

    // k_room -> k_shielded: a pure position check.
    h.server.resetAgent(k_ego_agent_id,
                        groundedEgoOnTheFloorAt(*tutorial::phaseAdvanceXMm(tutorial::Phase::k_room),
                                                h.director.phase()));
    tick_with_events(WorldStepEvents{});
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_shielded)
        << "the stray hit earlier must not have completed k_shielded before it was even reached";

    // A landed hit WHILE k_shielded still completes it normally.
    {
        WorldStepEvents extra;
        extra.deployable_damage.push_back(DeployableDamageEvent{0, shielded_block_0_id, 1});
        tick_with_events(extra);
    }
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_disc)
        << "a hit landed during k_shielded itself must still complete it";
}

// -- Phase progression: teleport where position/flags alone decide completion, real input for
// the jump rule and for ski/jet (the same scripts physics/tutorial_course_test.cc validates),
// real fire for every event-gated phase. Also the smoke test: the course is playable by the
// numbers, all the way through the boss and the three view phases to completion. --------------

TEST(TutorialDirectorTest, AdvancesEveryPhaseToCompletionAndEndsWithGatesAllTrueOnBossDeath) {
    Harness h;
    // The shell always has real key names published before the physics thread's very first
    // beforeTick in steady-state play; only a startup race leaves them empty for a tick or two
    // (see NameMessageWaitsForNonEmptyKeyNamesThenQueuesOnce below), which is not this test's
    // concern.
    h.app_state.key_names.chat = "C";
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
    h.server.resetAgent(k_ego_agent_id, groundedEgoOnTheHighestSurfaceAt(
                                            *tutorial::phaseAdvanceXMm(tutorial::Phase::k_step),
                                            h.director.phase()));
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_ski);

    // k_ski: skiing == true on 100 CUMULATIVE ticks -- real ski physics down the slope (the same
    // script physics/tutorial_course_test.cc's (a) uses), since `skiing` is recomputed fresh from
    // physics every tick and cannot be teleported.
    h.server.resetAgent(k_ego_agent_id, groundedEgoOnTheHighestSurfaceAt(
                                            *tutorial::phaseAdvanceXMm(tutorial::Phase::k_step),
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
    h.server.resetAgent(
        k_ego_agent_id,
        groundedEgoOnTheHighestSurfaceAt(*tutorial::phaseAdvanceXMm(tutorial::Phase::k_bowl_exit),
                                         h.director.phase()));
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_building);
    EXPECT_FALSE(h.director.view().show_health_bars) << "health bars still hidden";

    // k_building: grounded with x in [roof_min, roof_max] -- teleport straight onto the roof.
    h.server.resetAgent(k_ego_agent_id, groundedEgoOnTheHighestSurfaceAt(
                                            *tutorial::phaseAdvanceXMm(tutorial::Phase::k_building),
                                            h.director.phase()));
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
        groundedEgoOnTheHighestSurfaceAt(
            *tutorial::phaseAdvanceXMm(tutorial::Phase::k_gap) + 1000.0, h.director.phase()));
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
    EXPECT_EQ(h.ego()->current_slot, static_cast<std::uint8_t>(InventorySlot::k_weapon_1))
        << "the ball launcher grant must survive the tick's own stale input";
    // From here on a real client mirrors the now-observed current_slot on every idle tick (only an
    // explicit weapon-key edge would request a different one, and none of the tutorial's slot keys
    // are even reachable before k_switch) -- feeding that same mirrored slot back for a few more
    // ticks must not drift the grant away.
    for (int t = 0; t < 5; ++t) {
        PlayerInputState in;
        in.desired_slot = h.ego()->current_slot;
        h.tick(in);
        EXPECT_EQ(h.ego()->current_slot, static_cast<std::uint8_t>(InventorySlot::k_weapon_1))
            << "current_slot must stay on the sidearm while idle";
    }

    // k_fire: any FireEvent with owner == 0 -- one shot (from the granted sidearm, ball
    // launcher), aimed anywhere, completes it.
    {
        PlayerState const ego = *h.ego();
        PlayerInputState in;
        in.desired_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
        in.fire_pressed = true;
        in.aim_target = ego.position + Vec3<ExactLength>{10000 * mm, 0 * mm, 0 * mm};
        h.tick(in);
    }
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_blocks);
    // Note: the checklist itself still lags on k_gap's own (finished) zone here -- the ego's x
    // (still ~phaseAdvanceXMm(k_gap) + 1000, well short of the fire zone's own 58000) has not yet
    // crossed into the fire zone, even though the active phase already has. The very first
    // teleport in the loop below (to a block x, all > 70000) is what catches the display up.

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
            in.desired_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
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
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_room)
        << "never destroyed all three 1 hp blocks";
    EXPECT_EQ(h.director.view().tasks.size(), 3u)
        << "k_fire, k_blocks done, k_room active -- still the same zone";

    // k_room: a pure position check -- walk (teleport) into the room.
    h.server.resetAgent(k_ego_agent_id,
                        groundedEgoOnTheFloorAt(*tutorial::phaseAdvanceXMm(tutorial::Phase::k_room),
                                                h.director.phase()));
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_shielded)
        << "never crossed phaseAdvanceXMm(k_room)";

    // The pistol grant lands on the NEXT beforeTick, same one-tick-grant discipline as k_fire's
    // own ball-launcher grant above.
    h.tick();
    EXPECT_EQ(h.ego()->current_slot, static_cast<std::uint8_t>(InventorySlot::k_weapon_1))
        << "the pistol grant must survive the tick's own stale input";

    // k_shielded: a single landed hit on the first shielded block -- a few pistol shots (150 ms
    // cooldown, semi-auto) aimed at its own centre.
    h.server.resetAgent(
        k_ego_agent_id,
        groundedEgoOnTheFloorAt(tutorial::k_shielded_block_x_mm[0] - 1100.0, h.director.phase()));
    for (int t = 0; t < 200 && h.director.phase() == tutorial::Phase::k_shielded; ++t) {
        PlayerInputState in;
        in.desired_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
        in.fire_pressed = (t % 20 == 0);
        in.aim_target = Vec3Point<ExactLength>{
            exactLengthFromMm(std::llround(tutorial::k_shielded_block_x_mm[0])), 0 * mm,
            exactLengthFromMm(8000)};
        h.tick(in);
    }
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_disc) << "the pistol shot never landed a hit";
    EXPECT_TRUE(h.director.view().gates.weapon_select) << "weapon_select opens at k_disc";
    EXPECT_EQ(h.director.view().tasks.size(), 5u)
        << "fire, blocks, room, shielded done, disc active";

    // The disc launcher grant lands on the NEXT beforeTick; k_disc's own spawnSlotForPhase (2,
    // the small slot) is what the one-tick override applies here.
    h.tick();
    EXPECT_EQ(h.ego()->current_slot, static_cast<std::uint8_t>(InventorySlot::k_weapon_2))
        << "the disc launcher grant must survive the tick's own stale input";

    // k_disc: destroy the first (already-hit) shielded block with the disc launcher S (small
    // slot, 667 ms cooldown, semi-auto). Aimed at the block's own centre (its z-span is
    // 7..9 m) rather than the ego's own floor-level z, same rationale the old chaingun test
    // used: a level shot exactly at floor height can graze the shore plate's own top face over
    // the gap and self-collide with the environment before it ever reaches the block.
    for (int t = 0; t < 400 && h.director.phase() == tutorial::Phase::k_disc; ++t) {
        PlayerInputState in;
        in.desired_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        in.fire_pressed = (t % 70 == 0);
        in.aim_target = Vec3Point<ExactLength>{
            exactLengthFromMm(std::llround(tutorial::k_shielded_block_x_mm[0])), 0 * mm,
            exactLengthFromMm(8000)};
        h.tick(in);
    }
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_grenades)
        << "the first shielded block was never destroyed";
    EXPECT_FALSE(h.director.view().hide_arm) << "arm row shown from k_grenades on";
    EXPECT_TRUE(h.director.view().gates.throw_grenade) << "k_throw unlocked from k_grenades on";

    // k_grenades: destroy the second shielded block, same disc-launcher pattern, repositioned.
    h.server.resetAgent(
        k_ego_agent_id,
        groundedEgoOnTheFloorAt(tutorial::k_shielded_block_x_mm[1] - 1100.0, h.director.phase()));
    for (int t = 0; t < 400 && h.director.phase() == tutorial::Phase::k_grenades; ++t) {
        PlayerInputState in;
        in.desired_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        in.fire_pressed = (t % 70 == 0);
        in.aim_target = Vec3Point<ExactLength>{
            exactLengthFromMm(std::llround(tutorial::k_shielded_block_x_mm[1])), 0 * mm,
            exactLengthFromMm(8000)};
        h.tick(in);
    }
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_lessons)
        << "never destroyed both shielded blocks";
    EXPECT_FALSE(h.director.view().hide_arm) << "arm row shown from k_grenades on";
    EXPECT_EQ(h.director.view().tasks.size(), 7u)
        << "the whole fire..lessons zone done+active, none upcoming";

    // k_lessons: a pure position check.
    h.server.resetAgent(
        k_ego_agent_id,
        groundedEgoOnTheFloorAt(*tutorial::phaseAdvanceXMm(tutorial::Phase::k_lessons) + 1000.0,
                                h.director.phase()));
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_boss);

    // k_boss: the heavy is spawned on the NEXT beforeTick after k_lessons completes (this one) --
    // killing it (the same authoritative death path any lethal hit uses) completes the phase
    // regardless of how the damage was dealt.
    h.tick();
    EXPECT_TRUE(h.director.view().hide_melee) << "melee row still hidden during k_boss";

    // Death mid-k_boss respawns on the shore platform's own floor (7000 mm), NOT the arena roof
    // spawnSurfaceHeight would resolve to there (the arena sits under a roof) -- exactly the bug
    // sectionSpawnZmm/makeSpawnStateOnSurface exist to avoid.
    ASSERT_TRUE(h.server.killAgent(k_ego_agent_id));
    h.tick();
    ASSERT_FALSE(h.ego().has_value()) << "test setup: the ego must actually be dead here";
    h.tick();
    ASSERT_TRUE(h.ego().has_value()) << "never respawned";
    EXPECT_NEAR(zMm(*h.ego()), 7000.0 + k_spawn_height_above_ground_mm, 5.0)
        << "k_boss respawn must land on the shore floor, not the arena roof";

    ASSERT_TRUE(h.server.killAgent(tutorial::k_boss_agent_id));
    for (int t = 0; t < 10 && h.director.phase() == tutorial::Phase::k_boss; ++t) h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_view_3d) << "boss death never registered";
    EXPECT_FALSE(h.director.view().hide_melee) << "melee row shown from k_view_3d on";

    // The three view phases: driven purely by TutorialAppState, no physical action needed.
    h.app_state.view = TutorialViewKind::k_side_3d;
    h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_view_third);
    h.app_state.view = TutorialViewKind::k_third;
    h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_view_first);
    h.app_state.view = TutorialViewKind::k_first;
    h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_keys);
    EXPECT_TRUE(h.director.view().awaiting_keys) << "awaiting_keys true while k_keys is active";
    EXPECT_FALSE(h.director.view().completed);

    // Acceptance criterion: view().tasks for the arena zone (zoneStartPhase(k_keys) == k_boss)
    // lists every phase from k_boss up to and including the active phase (k_keys) in order, all
    // but the last done, the last one active -- the checklist has not yet widened to "everything
    // done" (that only happens once k_done is reached, checked further below).
    {
        ui::TutorialView const& keys_view = h.director.view();
        ASSERT_EQ(keys_view.tasks.size(), 5u)
            << "expected k_boss, k_view_3d, k_view_third, k_view_first, k_keys";
        for (std::size_t i = 0; i + 1 < keys_view.tasks.size(); ++i) {
            EXPECT_TRUE(keys_view.tasks[i].done) << i;
            EXPECT_FALSE(keys_view.tasks[i].active) << i;
        }
        EXPECT_TRUE(keys_view.tasks.back().active);
        EXPECT_FALSE(keys_view.tasks.back().done);
    }

    // k_keys stays put until the shell reports the walkthrough finished AND the config was
    // written -- a few idle ticks with keys_configured still false must not advance it.
    for (int t = 0; t < 100; ++t) h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_keys);

    // The plan's own smoke test: "the one test that proves the whole hand-off works end to end"
    // -- the real key_picker + player_config pipeline main.cpp's own wiring drives, not a
    // synthetic keys_configured=true. Twelve real feedKeyPickerEvent key-downs (SDL_SCANCODE_F13
    // .. F24: twelve distinct, unbound-by-default scancodes) answer the twelve essentials, then
    // keyPickerAnswerOfferRest(false) keeps the thirteen extras at their defaults, then
    // installPlayerConfig writes all six domains and loadGameConfigFromDomains reads them back.
    KeyPickerState key_picker;
    keyPickerBegin(&key_picker);
    GameConfig player_config;
    player_config.player_name = "Smoke Tester";
    keyPickerAnswerOffer(&key_picker, &player_config, /*choose_own=*/true);
    ASSERT_EQ(key_picker.stage, KeyPickerStage::k_essentials);

    std::array<SDL_Scancode, 12> const smoke_scancodes = {
        SDL_SCANCODE_F13, SDL_SCANCODE_F14, SDL_SCANCODE_F15, SDL_SCANCODE_F16,
        SDL_SCANCODE_F17, SDL_SCANCODE_F18, SDL_SCANCODE_F19, SDL_SCANCODE_F20,
        SDL_SCANCODE_F21, SDL_SCANCODE_F22, SDL_SCANCODE_F23, SDL_SCANCODE_F24,
    };
    for (SDL_Scancode const scancode : smoke_scancodes) {
        SDL_Event event{};
        event.type = SDL_EVENT_KEY_DOWN;
        event.key.type = SDL_EVENT_KEY_DOWN;
        event.key.scancode = scancode;
        ASSERT_TRUE(feedKeyPickerEvent(&key_picker, &player_config, event));
    }
    ASSERT_EQ(key_picker.stage, KeyPickerStage::k_offer_rest);
    keyPickerAnswerOfferRest(&key_picker, /*set_rest=*/false);
    ASSERT_EQ(key_picker.stage, KeyPickerStage::k_done);

    player_config.player_uid = unbound::generatePlayerUid();
    std::string const config_dir = [&] {
        char const* tmp = std::getenv("TEST_TMPDIR");
        std::string const dir =
            std::string(tmp != nullptr ? tmp : "/tmp") + "/tutorial_director_smoke_config";
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        return dir;
    }();
    ASSERT_TRUE(installPlayerConfig(config_dir, "smoketester", player_config));

    std::vector<std::string> reload_warnings;
    GameConfig const reloaded = loadGameConfigFromDomains(config_dir, &reload_warnings);
    EXPECT_TRUE(reload_warnings.empty())
        << (reload_warnings.empty() ? "" : reload_warnings.front());
    EXPECT_EQ(reloaded.player_uid, player_config.player_uid);
    EXPECT_EQ(reloaded.player_name, "Smoke Tester");
    // The twelve new primaries, essentials in ask order (bind_move_forward .. bind_melee).
    EXPECT_EQ(reloaded.bind_move_forward.primary, SDL_GetScancodeName(SDL_SCANCODE_F13));
    EXPECT_EQ(reloaded.bind_move_back.primary, SDL_GetScancodeName(SDL_SCANCODE_F14));
    EXPECT_EQ(reloaded.bind_move_left.primary, SDL_GetScancodeName(SDL_SCANCODE_F15));
    EXPECT_EQ(reloaded.bind_move_right.primary, SDL_GetScancodeName(SDL_SCANCODE_F16));
    EXPECT_EQ(reloaded.bind_up_jump.primary, SDL_GetScancodeName(SDL_SCANCODE_F17));
    EXPECT_EQ(reloaded.bind_ski_down.primary, SDL_GetScancodeName(SDL_SCANCODE_F18));
    EXPECT_EQ(reloaded.bind_jet.primary, SDL_GetScancodeName(SDL_SCANCODE_F19));
    EXPECT_EQ(reloaded.bind_fire.primary, SDL_GetScancodeName(SDL_SCANCODE_F20));
    EXPECT_EQ(reloaded.bind_weapon_slot_1.primary, SDL_GetScancodeName(SDL_SCANCODE_F21));
    EXPECT_EQ(reloaded.bind_weapon_slot_2.primary, SDL_GetScancodeName(SDL_SCANCODE_F22));
    EXPECT_EQ(reloaded.bind_throw.primary, SDL_GetScancodeName(SDL_SCANCODE_F23));
    EXPECT_EQ(reloaded.bind_melee.primary, SDL_GetScancodeName(SDL_SCANCODE_F24));

    // Mirrors main.cpp's own wiring: keys_configured flips once the walkthrough reached k_done
    // AND the config was written -- the director's k_keys completion rule reads exactly this.
    h.app_state.keys_configured = (key_picker.stage == KeyPickerStage::k_done);
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_p_leave) << "k_keys must advance to k_p_leave";
    EXPECT_FALSE(h.director.view().completed);
    EXPECT_FALSE(h.director.view().gates.side_view) << "side_view closes on the parcours";
    EXPECT_FALSE(h.director.view().gates.attach) << "attach is still closed before k_p_grind";
    ASSERT_TRUE(h.director.view().marker.has_value()) << "k_p_leave must publish a marker";

    // The eight parcours stations (PLAN-tutorial-3d-parcours), entered in turn by teleporting the
    // ego straight into each own checkpoint and driving the director without an intervening real
    // physics step (server.tick() would recompute structure_supported/dash_flash_ticks/velocity
    // from scratch and lose whatever this test set on the body) -- mirrors the file's own
    // tick_with_events pattern above, minus the synthetic events (none of these rules read one).
    auto const tick_without_physics = [&]() {
        h.director.beforeTick(h.server, h.app_state);
        h.director.afterTick(h.server, WorldStepEvents{});
    };

    h.server.resetAgent(k_ego_agent_id, parcoursEgoAtCheckpoint(tutorial::Phase::k_p_leave));
    tick_without_physics();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_p_ski);

    h.server.resetAgent(k_ego_agent_id, parcoursEgoAtCheckpoint(tutorial::Phase::k_p_ski));
    tick_without_physics();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_p_dash);

    {
        PlayerState body = parcoursEgoAtCheckpoint(tutorial::Phase::k_p_dash);
        h.server.resetAgent(k_ego_agent_id, body);
        tick_without_physics();
        ASSERT_EQ(h.director.phase(), tutorial::Phase::k_p_dash)
            << "containment alone (no dash) must not complete k_p_dash";
        body.dash_flash_ticks = 15;
        h.server.resetAgent(k_ego_agent_id, body);
        tick_without_physics();
        ASSERT_EQ(h.director.phase(), tutorial::Phase::k_p_grind);
    }

    {
        PlayerState body = parcoursEgoAtCheckpoint(tutorial::Phase::k_p_grind);
        h.server.resetAgent(k_ego_agent_id, body);
        tick_without_physics();
        ASSERT_EQ(h.director.phase(), tutorial::Phase::k_p_grind)
            << "containment alone (no wall ride) must not complete k_p_grind";
        EXPECT_TRUE(h.director.view().gates.attach) << "attach opens at k_p_grind";
        body.structure_supported = true;
        h.server.resetAgent(k_ego_agent_id, body);
        tick_without_physics();
        ASSERT_EQ(h.director.phase(), tutorial::Phase::k_p_pipe);
    }

    h.server.resetAgent(k_ego_agent_id, parcoursEgoAtCheckpoint(tutorial::Phase::k_p_pipe));
    tick_without_physics();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_p_speed);

    {
        PlayerState body = parcoursEgoAtCheckpoint(tutorial::Phase::k_p_speed);
        h.server.resetAgent(k_ego_agent_id, body);
        tick_without_physics();
        ASSERT_EQ(h.director.phase(), tutorial::Phase::k_p_speed)
            << "containment below the speed floor must not complete k_p_speed";
        body.velocity = Vec3<ExactSpeed>{25000 * mm / s, 0 * mm / s, 0 * mm / s};
        h.server.resetAgent(k_ego_agent_id, body);
        tick_without_physics();
        ASSERT_EQ(h.director.phase(), tutorial::Phase::k_p_height);
    }

    h.server.resetAgent(k_ego_agent_id, parcoursEgoAtCheckpoint(tutorial::Phase::k_p_height));
    tick_without_physics();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_p_exit);

    h.server.resetAgent(k_ego_agent_id, parcoursEgoAtCheckpoint(tutorial::Phase::k_p_exit));
    tick_without_physics();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_done);
    EXPECT_FALSE(h.director.view().awaiting_keys) << "awaiting_keys false once k_done";

    EXPECT_TRUE(h.director.view().completed);
    ASSERT_EQ(h.director.view().tasks.size(),
              static_cast<std::size_t>(tutorial::k_phase_count) - 1);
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
    EXPECT_TRUE(gates.throw_grenade);
    EXPECT_TRUE(gates.side_view);
    EXPECT_TRUE(gates.attach);

    // Smoke: one tutor line per phase entry (k_name..k_done, k_phase_count entries) plus the
    // k_move greeting -- already drained k_name's own question and k_move's own {greeting,
    // message} pair above (tutor_line_count), so what remains is every entry from k_jump on.
    tutor_line_count += h.director.takeTutorLines().size();
    EXPECT_EQ(tutor_line_count, static_cast<std::size_t>(tutorial::k_phase_count) + 1);
}

// -- PLAN-tutorial-3d-parcours' own station contract, beyond what the smoke test above already
// exercises: a stray latch from an earlier or later phase never satisfies a station that isn't
// the one it was set on, the speed gate's own boundary is exact, the display zone lags until the
// arrival radius, the marker publishes for every station, and death mid-parcours respawns at that
// station's own sectionSpawn on the map's own surface. -----------------------------------------

TEST(TutorialDirectorTest, ParcoursStationsEnforceTheirOwnLatchesGatesMarkerZoneAndRespawn) {
    Harness h;
    advanceToPLeavePhase(h);

    auto const tick_without_physics = [&] {
        h.director.beforeTick(h.server, h.app_state);
        h.director.afterTick(h.server, WorldStepEvents{});
    };
    auto const ego_at = [&](double x_mm, double y_mm, double z_mm, tutorial::Phase phase) {
        PlayerState s = groundedEgoAtZ(x_mm, z_mm, phase);
        s.position.y = exactLengthFromMm(std::llround(y_mm));
        s.prev_position = s.position;
        return s;
    };

    // -- Zone-arrival radius, tested right at k_keys -> k_p_leave: the ego is still wherever
    // k_keys left it (the arena, ~76 m from k_p_leave's own sectionSpawn) -- this is the one
    // transition in the whole parcours chain where completion does NOT already place the ego at
    // (or within a checkpoint's own half-extent of) the next zone's spawn, since every later
    // station's own checkpoint IS the following station's sectionSpawn by construction. ---------
    ASSERT_GT(h.director.view().tasks.size(), 1u)
        << "test setup: the checklist must still be lagging on k_boss..k_keys' own zone here";
    {
        tutorial::CoursePoint const leave_spawn =
            tutorial::sectionSpawn(tutorial::Phase::k_p_leave);
        double const leave_ground_mm =
            spawnSurfaceHeight(h.map, leave_spawn.x_mm * mm, leave_spawn.y_mm * mm)
                .numerical_value_in(mm);
        h.server.resetAgent(k_ego_agent_id,
                            ego_at(leave_spawn.x_mm + tutorial::k_zone_arrival_radius_mm + 1.0,
                                   leave_spawn.y_mm, leave_ground_mm, h.director.phase()));
        tick_without_physics();
        EXPECT_GT(h.director.view().tasks.size(), 1u)
            << "one mm past the arrival radius must not switch the zone yet";

        h.server.resetAgent(k_ego_agent_id,
                            ego_at(leave_spawn.x_mm + tutorial::k_zone_arrival_radius_mm - 1.0,
                                   leave_spawn.y_mm, leave_ground_mm, h.director.phase()));
        tick_without_physics();
        ASSERT_EQ(h.director.view().tasks.size(), 1u)
            << "one mm inside the arrival radius must switch to k_p_leave's own (singleton) zone";
        EXPECT_TRUE(h.director.view().tasks[0].active);
        EXPECT_FALSE(h.director.view().tasks[0].done);
    }

    // k_p_leave: marker published, side_view/attach still closed.
    ASSERT_TRUE(h.director.view().marker.has_value());
    EXPECT_FALSE(h.director.view().gates.side_view);
    EXPECT_FALSE(h.director.view().gates.attach);

    // Every later parcours transition spawns exactly AT the previous checkpoint (sectionSpawn's
    // own doc), so completing one station always leaves the ego already within the arrival
    // radius of the next -- the zone display keeps pace with phase() one station at a time from
    // here on, with no further lag to probe.
    h.server.resetAgent(k_ego_agent_id, parcoursEgoAtCheckpoint(tutorial::Phase::k_p_leave));
    tick_without_physics();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_p_ski)
        << "test setup: k_p_leave never completed";
    ASSERT_EQ(h.director.view().tasks.size(), 1u)
        << "k_p_ski's own zone must already show (its spawn is k_p_leave's own checkpoint)";
    ASSERT_TRUE(h.director.view().marker.has_value());

    // -- A dash performed during k_p_ski (an earlier phase) must not satisfy k_p_dash later -----
    {
        PlayerState body = *h.ego();
        body.dash_flash_ticks = 15;
        h.server.resetAgent(k_ego_agent_id, body);
        tick_without_physics();
        ASSERT_EQ(h.director.phase(), tutorial::Phase::k_p_ski)
            << "test setup: the stray dash must not itself complete k_p_ski";
    }
    h.server.resetAgent(k_ego_agent_id, parcoursEgoAtCheckpoint(tutorial::Phase::k_p_ski));
    tick_without_physics();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_p_dash);

    h.server.resetAgent(k_ego_agent_id, parcoursEgoAtCheckpoint(tutorial::Phase::k_p_dash));
    tick_without_physics();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_p_dash)
        << "the dash performed back during k_p_ski must not have satisfied k_p_dash";
    {
        PlayerState body = *h.ego();
        body.dash_flash_ticks = 15;
        h.server.resetAgent(k_ego_agent_id, body);
        tick_without_physics();
        ASSERT_EQ(h.director.phase(), tutorial::Phase::k_p_grind)
            << "test setup: a dash performed DURING k_p_dash must complete it";
        EXPECT_TRUE(h.director.view().gates.attach) << "attach opens at k_p_grind";
    }

    // k_p_grind: containment alone is not enough; needs structure_supported during this phase.
    h.server.resetAgent(k_ego_agent_id, parcoursEgoAtCheckpoint(tutorial::Phase::k_p_grind));
    tick_without_physics();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_p_grind);
    {
        PlayerState body = *h.ego();
        body.structure_supported = true;
        h.server.resetAgent(k_ego_agent_id, body);
        tick_without_physics();
        ASSERT_EQ(h.director.phase(), tutorial::Phase::k_p_pipe);
    }

    // A wall ride now (already in k_p_pipe from the completion above, but the ego is still
    // sitting at k_p_grind's own checkpoint -- NOT yet inside k_p_pipe's own) must not do
    // anything to the already-finished k_p_grind, and k_p_pipe's own rule is pure containment so
    // the flag alone does not auto-complete it either.
    {
        PlayerState body = *h.ego();
        body.structure_supported = true;
        h.server.resetAgent(k_ego_agent_id, body);
        tick_without_physics();
        EXPECT_EQ(h.director.phase(), tutorial::Phase::k_p_pipe)
            << "a wall ride during k_p_pipe does not satisfy k_p_grind (already done)";
    }
    ASSERT_TRUE(h.director.view().marker.has_value());

    h.server.resetAgent(k_ego_agent_id, parcoursEgoAtCheckpoint(tutorial::Phase::k_p_pipe));
    tick_without_physics();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_p_speed);

    // -- Speed gate boundary: 24 999 mm/s fails, k_speed_gate_min_mm_s (25 000) completes --------
    {
        PlayerState below = parcoursEgoAtCheckpoint(tutorial::Phase::k_p_speed);
        below.velocity = Vec3<ExactSpeed>{24999 * mm / s, 0 * mm / s, 0 * mm / s};
        h.server.resetAgent(k_ego_agent_id, below);
        tick_without_physics();
        ASSERT_EQ(h.director.phase(), tutorial::Phase::k_p_speed)
            << "24999 mm/s (one under the floor) must not complete k_p_speed";

        PlayerState at_floor = parcoursEgoAtCheckpoint(tutorial::Phase::k_p_speed);
        at_floor.velocity =
            Vec3<ExactSpeed>{static_cast<std::int64_t>(tutorial::k_speed_gate_min_mm_s) * mm / s,
                             0 * mm / s, 0 * mm / s};
        h.server.resetAgent(k_ego_agent_id, at_floor);
        tick_without_physics();
        ASSERT_EQ(h.director.phase(), tutorial::Phase::k_p_height)
            << "k_speed_gate_min_mm_s itself must complete k_p_speed";
    }

    // -- Death mid-parcours (at k_p_height) respawns at ITS OWN sectionSpawn, resolved through
    // the map's own surface (sectionSpawnUsesMapSurface), not a raw z_mm literal. --------------
    ASSERT_TRUE(h.server.killAgent(k_ego_agent_id));
    h.tick();
    ASSERT_FALSE(h.ego().has_value()) << "test setup: the ego must actually be dead here";
    h.tick();
    ASSERT_TRUE(h.ego().has_value()) << "never respawned";
    tutorial::CoursePoint const height_spawn = tutorial::sectionSpawn(tutorial::Phase::k_p_height);
    ASSERT_TRUE(tutorial::sectionSpawnUsesMapSurface(tutorial::Phase::k_p_height));
    double const expected_surface_mm =
        spawnSurfaceHeight(h.map, height_spawn.x_mm * mm, height_spawn.y_mm * mm)
            .numerical_value_in(mm);
    EXPECT_NEAR(xMm(*h.ego()), height_spawn.x_mm, 1.0);
    EXPECT_NEAR(zMm(*h.ego()), expected_surface_mm + k_spawn_height_above_ground_mm, 1000.0);
    ASSERT_TRUE(h.director.view().marker.has_value())
        << "the beacon's own marker must still publish";

    // k_p_height: containment alone (the beacon has no extra latch).
    h.server.resetAgent(k_ego_agent_id, parcoursEgoAtCheckpoint(tutorial::Phase::k_p_height));
    tick_without_physics();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_p_exit);
    EXPECT_FALSE(h.director.view().gates.side_view) << "side_view stays closed through k_p_exit";

    h.server.resetAgent(k_ego_agent_id, parcoursEgoAtCheckpoint(tutorial::Phase::k_p_exit));
    tick_without_physics();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_done);
    EXPECT_TRUE(h.director.view().completed);
    EXPECT_TRUE(h.director.view().gates.side_view) << "side_view reopens once completed";
    EXPECT_FALSE(h.director.view().marker.has_value()) << "k_done has no checkpoint of its own";
}

}  // namespace
}  // namespace unbound::app
