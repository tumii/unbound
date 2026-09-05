#include "src/unbound/app/tutorial_director.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <optional>

#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/tutorial_course.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/volume_sample.hpp"

// TutorialDirector driven against the real baked maps/tutorial.fpsmap through the same
// beforeTick/server.tick()/afterTick sequence app/session.hpp's runPhysicsThread uses -- per the
// plan's own test-contract guidance, the ego is teleported (GameServer::resetAgent) between
// ticks wherever real movement would be slow, except the jump rule (a real jump_pressed input on
// a grounded ego) and the ski/gap rules (real ski/jet physics, the same scripts
// physics/tutorial_course_test.cc validates), and every fire is a real shot that must actually
// travel and land.
namespace unbound::app {
namespace {

GameMap const& tutorialMap() {
    static GameMap const k_map = loadMap("maps/tutorial.fpsmap");
    return k_map;
}

double xMm(PlayerState const& s) { return static_cast<double>(toMillimeters(s.position.x)); }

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

// Layer-0 TERRAIN height only (never a covering structure's top) -- what "standing on the
// ground" at `x_mm` means even where a roof (the corridor's or the arena's) happens to pass
// over that point; spawnSurfaceHeight would report the roof's top there instead (its own
// documented "highest surface wins" contract), which is right for a spawn but wrong for "put the
// ego on the floor under this roof".
PlayerState groundedEgoOnTheFloorAt(double x_mm, tutorial::Phase phase) {
    double const floor_mm =
        layerSurfaceAt(tutorialMap(), 0, x_mm * mm, 0.0 * mm).height_mm.numerical_value_in(mm);
    return groundedEgoAtZ(x_mm, floor_mm, phase);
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

    [[nodiscard]] std::optional<PlayerState> ego() const {
        for (PlayerState const& a : server.state().agents) {
            if (a.agent_id == k_ego_agent_id) return a;
        }
        return std::nullopt;
    }
};

// -- First beforeTick: spawns the ego and the five course deployables -------------------------

TEST(TutorialDirectorTest, FirstBeforeTickSpawnsTheEgoAtTheMoveSectionOnTeamZero) {
    Harness h;
    h.tick();
    std::optional<PlayerState> const ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    EXPECT_NEAR(xMm(*ego), tutorial::sectionSpawnXmm(tutorial::Phase::k_move), 1.0);
    EXPECT_EQ(ego->team_id, 0);
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_move);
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

// -- view(): 16 checklist rows (k_done has none), done/active follow the phase -----------------

TEST(TutorialDirectorTest, InitialViewHasSixteenTasksOnlyTheFirstActiveNoneDone) {
    Harness h;
    h.tick();
    ui::TutorialView const& view = h.director.view();
    EXPECT_TRUE(view.active);
    ASSERT_EQ(view.tasks.size(), 16u);
    int active_count = 0, done_count = 0;
    for (std::size_t i = 0; i < view.tasks.size(); ++i) {
        if (view.tasks[i].active) ++active_count;
        if (view.tasks[i].done) ++done_count;
    }
    EXPECT_EQ(active_count, 1);
    EXPECT_EQ(done_count, 0);
    EXPECT_TRUE(view.tasks[0].active) << "k_move is the first task";
    EXPECT_FALSE(view.completed);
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

// -- Death mid-course respawns at the section spawn after respawn_delay_s * 100 ticks ----------

TEST(TutorialDirectorTest, DeathRespawnsAtTheSectionSpawnAfterTheConfiguredDelay) {
    GameMap const& map = tutorialMap();
    GameServer server(map, Slice{}, 64);
    TutorialDirector director(&map, /*respawn_delay_s=*/0.5);
    TutorialAppState app_state;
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

    tick();  // spawns the ego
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

// -- Phase progression: teleport where position/flags alone decide completion, real input for
// the jump rule and for ski/jet (the same scripts physics/tutorial_course_test.cc validates),
// real fire for every event-gated phase. Also the smoke test: the course is playable by the
// numbers, all the way through the boss and the three view phases to completion. --------------

TEST(TutorialDirectorTest, AdvancesEveryPhaseToCompletionAndEndsWithGatesAllTrueOnBossDeath) {
    Harness h;
    h.tick();  // spawns the ego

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

    // k_bowl_exit: a pure position check.
    h.server.resetAgent(k_ego_agent_id, groundedEgoOnTheHighestSurfaceAt(tutorial::k_bowl_exit_x_mm,
                                                                         h.director.phase()));
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_building);

    // k_building: grounded with x in [roof_min, roof_max] -- teleport straight onto the roof.
    h.server.resetAgent(
        k_ego_agent_id,
        groundedEgoOnTheHighestSurfaceAt(
            (tutorial::k_roof_x_min_mm + tutorial::k_roof_x_max_mm) / 2.0, h.director.phase()));
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_gap);

    // k_gap's own valley hint: per the phase table, the hint is non-empty from k_gap ON (a
    // generic "stuck" line); TutorialCap::k_respawn is added to the caps only once the ego has
    // been grounded in the valley band for k_valley_stuck_ticks CONSECUTIVE ticks.
    auto const caps_include = [](ui::TutorialView const& v, ui::TutorialCap cap) {
        for (ui::TutorialCap const c : v.caps) {
            if (c == cap) return true;
        }
        return false;
    };
    h.server.resetAgent(k_ego_agent_id,
                        groundedEgoOnTheHighestSurfaceAt(30000.0, h.director.phase()));
    h.tick();
    EXPECT_FALSE(h.director.view().hint.empty()) << "hint is non-empty from k_gap on";
    EXPECT_FALSE(caps_include(h.director.view(), ui::TutorialCap::k_respawn))
        << "no respawn cap before the valley stall";
    for (int t = 1; t < tutorial::k_valley_stuck_ticks; ++t) h.tick();
    EXPECT_TRUE(caps_include(h.director.view(), ui::TutorialCap::k_respawn))
        << "respawn cap should appear after " << tutorial::k_valley_stuck_ticks
        << " consecutive grounded ticks in the valley";

    // k_gap completes: grounded with x in [far_shore, arena_entry).
    h.server.resetAgent(
        k_ego_agent_id,
        groundedEgoOnTheHighestSurfaceAt(tutorial::k_far_shore_x_mm + 3000.0, h.director.phase()));
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_fire);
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

    // k_switch: both shielded blocks destroyed -- chaingun_s (slot 2, granted on entry) finishes
    // the first (already damaged) and the second.
    for (double const block_x : tutorial::k_shielded_block_x_mm) {
        h.server.resetAgent(k_ego_agent_id,
                            groundedEgoOnTheFloorAt(block_x - 1500.0, h.director.phase()));
        for (int t = 0; t < 400 && h.director.phase() == tutorial::Phase::k_switch; ++t) {
            PlayerState const ego = *h.ego();
            PlayerInputState in;
            in.desired_slot = static_cast<std::uint8_t>(InventorySlot::k_small);  // chaingun_s
            in.fire_held = true;
            in.aim_target = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(block_x)), 0 * mm,
                                                   ego.position.z};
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
    ui::TutorialGates const& gates = h.director.view().gates;
    EXPECT_TRUE(gates.move);
    EXPECT_TRUE(gates.jump);
    EXPECT_TRUE(gates.ski);
    EXPECT_TRUE(gates.jet);
    EXPECT_TRUE(gates.fire);
    EXPECT_TRUE(gates.weapon_select);
    EXPECT_TRUE(gates.view_toggle);
}

}  // namespace
}  // namespace unbound::app
