#include "src/unbound/physics/tutorial_course.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/volume_sample.hpp"

// physics/tutorial_course.hpp's own contract: the phase table's data (spawn points, loadouts,
// slot selection, the boss loadout, the placed deployables) plus the acceptance criteria's
// physics checks (a)-(d), driven against the real baked maps/tutorial.fpsmap the way the plan's
// test contract asks: step<LightSuit>/stepWorld directly, scripted inputs, no director involved.
namespace unbound::tutorial {
namespace {

// -- sectionSpawn: the plan's \detail collapses the 2D phases into 6 classes --------------------

TEST(SectionSpawnTest, NameMoveJumpStepShareTheStartOfCourse) {
    for (Phase const p : {Phase::k_name, Phase::k_move, Phase::k_jump, Phase::k_step}) {
        EXPECT_DOUBLE_EQ(sectionSpawn(p).x_mm, -190000.0) << static_cast<int>(p);
        EXPECT_FALSE(sectionSpawnUsesMapSurface(p)) << static_cast<int>(p);
    }
}

TEST(SectionSpawnTest, SkiAndBowlExitShareTheSlopeTop) {
    for (Phase const p : {Phase::k_ski, Phase::k_bowl_exit}) {
        EXPECT_DOUBLE_EQ(sectionSpawn(p).x_mm, -150000.0) << static_cast<int>(p);
    }
}

TEST(SectionSpawnTest, BuildingIsItsOwnSection) {
    EXPECT_DOUBLE_EQ(sectionSpawn(Phase::k_building).x_mm, -70000.0);
}

TEST(SectionSpawnTest, GapIsItsOwnSection) {
    EXPECT_DOUBLE_EQ(sectionSpawn(Phase::k_gap).x_mm, -40000.0);
}

TEST(SectionSpawnTest, FireThroughLessonsShareTheFarShore) {
    for (Phase const p : {Phase::k_fire, Phase::k_blocks, Phase::k_room, Phase::k_shielded,
                          Phase::k_disc, Phase::k_grenades, Phase::k_lessons}) {
        EXPECT_DOUBLE_EQ(sectionSpawn(p).x_mm, 70000.0) << static_cast<int>(p);
    }
}

TEST(SectionSpawnTest, BossThroughKeysShareTheArena) {
    for (Phase const p : {Phase::k_boss, Phase::k_view_3d, Phase::k_view_third, Phase::k_view_first,
                          Phase::k_keys}) {
        EXPECT_DOUBLE_EQ(sectionSpawn(p).x_mm, 174000.0) << static_cast<int>(p);
        EXPECT_FALSE(sectionSpawnUsesMapSurface(p)) << static_cast<int>(p);
    }
}

// Every parcours station uses the map's own surface (PLAN-tutorial-3d-parcours), and shares its
// own point with the PREVIOUS station's checkpoint; k_done shares k_p_exit's own point.
TEST(SectionSpawnTest, EveryParcoursStationAndKDoneUseTheMapSurface) {
    for (Phase const p :
         {Phase::k_p_leave, Phase::k_p_ski, Phase::k_p_dash, Phase::k_p_grind, Phase::k_p_pipe,
          Phase::k_p_speed, Phase::k_p_height, Phase::k_p_exit, Phase::k_done}) {
        EXPECT_TRUE(sectionSpawnUsesMapSurface(p)) << static_cast<int>(p);
    }
    EXPECT_DOUBLE_EQ(sectionSpawn(Phase::k_p_leave).x_mm, 250000.0);
    EXPECT_DOUBLE_EQ(sectionSpawn(Phase::k_p_leave).y_mm, 50000.0);
    EXPECT_DOUBLE_EQ(sectionSpawn(Phase::k_p_exit).x_mm, sectionSpawn(Phase::k_done).x_mm);
    EXPECT_DOUBLE_EQ(sectionSpawn(Phase::k_p_exit).y_mm, sectionSpawn(Phase::k_done).y_mm);
}

// -- zoneStartPhase/zoneEndPhase/zoneIndex: the section-spawn groups finding 2's checklist scopes
// to -------------------------------------------------------------------------------------------

TEST(ZonePhaseTest, ZoneIndexNonDecreasingAcrossTheEnum) {
    for (std::uint8_t i = 1; i < k_phase_count; ++i) {
        EXPECT_GE(zoneIndex(static_cast<Phase>(i)), zoneIndex(static_cast<Phase>(i - 1))) << +i;
    }
}

TEST(ZonePhaseTest, StartAndEndAgreeOnTheStartOfCourseZone) {
    for (Phase const p : {Phase::k_name, Phase::k_move, Phase::k_jump, Phase::k_step}) {
        EXPECT_EQ(zoneStartPhase(p), Phase::k_name) << static_cast<int>(p);
        EXPECT_EQ(zoneEndPhase(p), Phase::k_step) << static_cast<int>(p);
    }
}

TEST(ZonePhaseTest, SingletonZonesStartAndEndOnThemselves) {
    EXPECT_EQ(zoneStartPhase(Phase::k_building), Phase::k_building);
    EXPECT_EQ(zoneEndPhase(Phase::k_building), Phase::k_building);
    EXPECT_EQ(zoneStartPhase(Phase::k_gap), Phase::k_gap);
    EXPECT_EQ(zoneEndPhase(Phase::k_gap), Phase::k_gap);
}

TEST(ZonePhaseTest, FireThroughLessonsFormOneZone) {
    for (Phase const p : {Phase::k_fire, Phase::k_blocks, Phase::k_room, Phase::k_shielded,
                          Phase::k_disc, Phase::k_grenades, Phase::k_lessons}) {
        EXPECT_EQ(zoneStartPhase(p), Phase::k_fire) << static_cast<int>(p);
        EXPECT_EQ(zoneEndPhase(p), Phase::k_lessons) << static_cast<int>(p);
    }
}

TEST(ZonePhaseTest, BossThroughKeysFormOneZoneNotIncludingTheParcours) {
    for (Phase const p : {Phase::k_boss, Phase::k_view_3d, Phase::k_view_third, Phase::k_view_first,
                          Phase::k_keys}) {
        EXPECT_EQ(zoneStartPhase(p), Phase::k_boss) << static_cast<int>(p);
        EXPECT_EQ(zoneEndPhase(p), Phase::k_keys) << static_cast<int>(p);
    }
}

// PLAN-tutorial-3d-parcours: k_done shares k_p_exit's own zone (the course's own last one), each
// parcours station otherwise a singleton zone of its own.
TEST(ZonePhaseTest, KDoneSharesKPExitsZoneEveryOtherParcoursStationIsASingleton) {
    for (Phase const p : {Phase::k_p_leave, Phase::k_p_ski, Phase::k_p_dash, Phase::k_p_grind,
                          Phase::k_p_pipe, Phase::k_p_speed, Phase::k_p_height}) {
        EXPECT_EQ(zoneStartPhase(p), p) << static_cast<int>(p);
        EXPECT_EQ(zoneEndPhase(p), p) << static_cast<int>(p);
    }
    EXPECT_EQ(zoneStartPhase(Phase::k_p_exit), Phase::k_p_exit);
    EXPECT_EQ(zoneEndPhase(Phase::k_p_exit), Phase::k_done);
    EXPECT_EQ(zoneStartPhase(Phase::k_done), Phase::k_p_exit);
    EXPECT_EQ(zoneEndPhase(Phase::k_done), Phase::k_done);
}

// -- energyBarVisibleForPhase / healthBarsVisibleForPhase: threshold booleans -------------------

TEST(EnergyBarVisibleForPhaseTest, FalseBeforeBuildingTrueFromBuildingOn) {
    EXPECT_FALSE(energyBarVisibleForPhase(Phase::k_bowl_exit));
    EXPECT_TRUE(energyBarVisibleForPhase(Phase::k_building));
    EXPECT_TRUE(energyBarVisibleForPhase(Phase::k_done));
}

TEST(HealthBarsVisibleForPhaseTest, FalseBeforeFireTrueFromFireOn) {
    EXPECT_FALSE(healthBarsVisibleForPhase(Phase::k_gap));
    EXPECT_TRUE(healthBarsVisibleForPhase(Phase::k_fire));
    EXPECT_TRUE(healthBarsVisibleForPhase(Phase::k_done));
}

// -- weaponsForPhase / spawnSlotForPhase: same 6 classes, plus validateLoadout ----------------

TEST(WeaponsForPhaseTest, MeleeOnlyBeforeFireValidatesAndSelectsSlotZero) {
    for (Phase const p : {Phase::k_name, Phase::k_move, Phase::k_jump, Phase::k_step, Phase::k_ski,
                          Phase::k_bowl_exit, Phase::k_building, Phase::k_gap}) {
        std::array<WeaponType, k_inventory_slot_count> const weapons = weaponsForPhase(p);
        EXPECT_EQ(weapons[0], WeaponType::k_melee) << static_cast<int>(p);
        for (std::size_t i = 1; i < weapons.size(); ++i) {
            EXPECT_EQ(weapons[i], WeaponType::k_none) << static_cast<int>(p) << " slot " << i;
        }
        EXPECT_TRUE(validateLoadout(Loadout{SuitType::k_light, weapons})) << static_cast<int>(p);
        EXPECT_EQ(spawnSlotForPhase(p), 0) << static_cast<int>(p);
    }
}

TEST(WeaponsForPhaseTest, BallLauncherGrantedFireThroughRoomSelectsSidearmSlot) {
    for (Phase const p : {Phase::k_fire, Phase::k_blocks, Phase::k_room}) {
        std::array<WeaponType, k_inventory_slot_count> const weapons = weaponsForPhase(p);
        EXPECT_EQ(weapons[0], WeaponType::k_melee) << static_cast<int>(p);
        EXPECT_EQ(weapons[1], WeaponType::k_ball_launcher) << static_cast<int>(p);
        EXPECT_EQ(weapons[2], WeaponType::k_none) << static_cast<int>(p);
        EXPECT_EQ(weapons[3], WeaponType::k_none) << static_cast<int>(p);
        EXPECT_EQ(weapons[4], WeaponType::k_none) << static_cast<int>(p);
        EXPECT_TRUE(validateLoadout(Loadout{SuitType::k_light, weapons})) << static_cast<int>(p);
        EXPECT_EQ(spawnSlotForPhase(p), 1) << static_cast<int>(p);
    }
}

TEST(WeaponsForPhaseTest, PistolOnlyGrantedAtShieldedSelectsSidearmSlot) {
    std::array<WeaponType, k_inventory_slot_count> const weapons =
        weaponsForPhase(Phase::k_shielded);
    EXPECT_EQ(weapons[0], WeaponType::k_melee);
    EXPECT_EQ(weapons[1], WeaponType::k_pistol);
    EXPECT_EQ(weapons[2], WeaponType::k_none);
    EXPECT_EQ(weapons[3], WeaponType::k_none);
    EXPECT_EQ(weapons[4], WeaponType::k_none);
    EXPECT_TRUE(validateLoadout(Loadout{SuitType::k_light, weapons}));
    EXPECT_EQ(spawnSlotForPhase(Phase::k_shielded), 1);
}

// Finding 4: pistol + disc launcher S from k_disc on, never a chaingun anywhere in the course.
TEST(WeaponsForPhaseTest, PistolAndDiscLauncherGrantedDiscThroughDoneNeverAChaingun) {
    for (Phase const p :
         {Phase::k_disc, Phase::k_grenades, Phase::k_lessons, Phase::k_boss, Phase::k_view_3d,
          Phase::k_view_third, Phase::k_view_first, Phase::k_keys, Phase::k_done}) {
        std::array<WeaponType, k_inventory_slot_count> const weapons = weaponsForPhase(p);
        EXPECT_EQ(weapons[0], WeaponType::k_melee) << static_cast<int>(p);
        EXPECT_EQ(weapons[1], WeaponType::k_pistol) << static_cast<int>(p);
        EXPECT_EQ(weapons[2], WeaponType::k_disc_launcher_s) << static_cast<int>(p);
        EXPECT_EQ(weapons[3], WeaponType::k_none) << static_cast<int>(p);
        EXPECT_EQ(weapons[4], WeaponType::k_none) << static_cast<int>(p);
        for (WeaponType const w : weapons) EXPECT_NE(w, WeaponType::k_chaingun_s);
        EXPECT_TRUE(validateLoadout(Loadout{SuitType::k_light, weapons})) << static_cast<int>(p);
    }
    EXPECT_EQ(spawnSlotForPhase(Phase::k_disc), 2);
    EXPECT_EQ(spawnSlotForPhase(Phase::k_grenades), 1);
    EXPECT_EQ(spawnSlotForPhase(Phase::k_keys), 1);
    EXPECT_EQ(spawnSlotForPhase(Phase::k_done), 1);
}

// Acceptance criterion: weaponsForPhase(k_keys) equals weaponsForPhase(k_view_first) exactly (the
// PLAN-tutorial-key-setup design table's own "same as k_view_first" row for k_keys).
TEST(WeaponsForPhaseTest, KKeysEqualsKViewFirst) {
    EXPECT_EQ(weaponsForPhase(Phase::k_keys), weaponsForPhase(Phase::k_view_first));
}

// -- meleeVisibleForPhase: hidden for every 2D phase, shown once the course hands off to 3D --

TEST(MeleeVisibleForPhaseTest, FalseForEvery2DPhaseThroughBoss) {
    for (Phase const p : {Phase::k_name, Phase::k_move, Phase::k_jump, Phase::k_step, Phase::k_ski,
                          Phase::k_bowl_exit, Phase::k_building, Phase::k_gap, Phase::k_fire,
                          Phase::k_blocks, Phase::k_room, Phase::k_shielded, Phase::k_disc,
                          Phase::k_grenades, Phase::k_lessons, Phase::k_boss}) {
        EXPECT_FALSE(meleeVisibleForPhase(p)) << static_cast<int>(p);
    }
}

TEST(MeleeVisibleForPhaseTest, TrueFromView3dOnceTheCourseHandsOffTo3D) {
    for (Phase const p : {Phase::k_view_3d, Phase::k_view_third, Phase::k_view_first, Phase::k_keys,
                          Phase::k_done}) {
        EXPECT_TRUE(meleeVisibleForPhase(p)) << static_cast<int>(p);
    }
}

// -- armVisibleForPhase: hidden until k_grenades teaches the bouncy explosive grenades ---------

TEST(ArmVisibleForPhaseTest, FalseBeforeGrenadesTrueFromGrenadesOn) {
    for (Phase const p : {Phase::k_name, Phase::k_move, Phase::k_jump, Phase::k_step, Phase::k_ski,
                          Phase::k_bowl_exit, Phase::k_building, Phase::k_gap, Phase::k_fire,
                          Phase::k_blocks, Phase::k_room, Phase::k_shielded, Phase::k_disc}) {
        EXPECT_FALSE(armVisibleForPhase(p)) << static_cast<int>(p);
    }
    for (Phase const p : {Phase::k_grenades, Phase::k_lessons, Phase::k_boss, Phase::k_view_3d,
                          Phase::k_view_third, Phase::k_view_first, Phase::k_keys, Phase::k_done}) {
        EXPECT_TRUE(armVisibleForPhase(p)) << static_cast<int>(p);
    }
}

TEST(BossLoadoutTest, IsAValidHeavyLoadout) {
    Loadout const boss = bossLoadout();
    EXPECT_EQ(boss.suit, SuitType::k_heavy);
    EXPECT_TRUE(validateLoadout(boss));
}

// Finding 6: the behind-the-player branch alternates sticky kinetic grenades with the shotgun --
// the boss's arm grenade is sticky/kinetic, not the default bouncy/explosive.
TEST(BossLoadoutTest, ArmGrenadeIsStickyKinetic) {
    Loadout const boss = bossLoadout();
    EXPECT_EQ(boss.grenade.chassis, GrenadeChassis::k_sticky);
    EXPECT_EQ(boss.grenade.payload, GrenadePayload::k_kinetic);
}

TEST(BossNameTest, IsBoss2d) { EXPECT_EQ(k_boss_name, "BOSS_2D"); }

// k_tutor_agent_id's own doc: "above the boss (100) and any bot id" -- the boss id itself is
// documented as "above any bot id spawnBots mints (1..N)", so this is the one relation both
// docstrings actually commit to without knowing spawnBots' own N.
TEST(AgentIdTest, TutorAgentIdIsAboveTheBossAgentId) {
    EXPECT_GT(k_tutor_agent_id, k_boss_agent_id);
    EXPECT_GT(k_boss_agent_id, 0u);
}

// phaseAdvanceXMm(k_room)'s own doc: between the ball-launcher blocks' own near face (91000) and
// the shielded blocks' own near face (97000).
TEST(PhaseAdvanceXMmTest, KRoomLiesBetweenTheBallLauncherBlocksAndTheShieldedBlocks) {
    ASSERT_TRUE(phaseAdvanceXMm(Phase::k_room).has_value());
    EXPECT_GT(*phaseAdvanceXMm(Phase::k_room), 91000.0);
    EXPECT_LT(*phaseAdvanceXMm(Phase::k_room), 97000.0);
}

// k_phase_count == 29 pins the enum's own size (PLAN-tutorial-3d-parcours's acceptance criteria:
// 21 pre-existing phases + the eight parcours stations).
TEST(PhaseCountTest, Is29) { EXPECT_EQ(k_phase_count, 29u); }

// k_keys sits right after k_view_first, and the eight parcours stations sit between k_keys and
// k_done, in order (PLAN-tutorial-3d-parcours's own placement).
TEST(PhaseOrderTest, KKeysThenTheEightParcoursStationsThenKDone) {
    EXPECT_EQ(static_cast<std::uint8_t>(Phase::k_keys),
              static_cast<std::uint8_t>(Phase::k_view_first) + 1);
    std::array<Phase, 10> const in_order = {
        Phase::k_keys,   Phase::k_p_leave, Phase::k_p_ski,    Phase::k_p_dash, Phase::k_p_grind,
        Phase::k_p_pipe, Phase::k_p_speed, Phase::k_p_height, Phase::k_p_exit, Phase::k_done};
    for (std::size_t i = 1; i < in_order.size(); ++i) {
        EXPECT_EQ(static_cast<std::uint8_t>(in_order[i]),
                  static_cast<std::uint8_t>(in_order[i - 1]) + 1)
            << i;
    }
}

TEST(PhaseAdvanceXMmTest, HasAValueForExactlyTheSixPositionTriggerPhasesNulloptForEveryOther) {
    std::array<Phase, 6> const with_value = {Phase::k_step, Phase::k_bowl_exit, Phase::k_building,
                                             Phase::k_gap,  Phase::k_room,      Phase::k_lessons};
    for (Phase const p : with_value) {
        EXPECT_TRUE(phaseAdvanceXMm(p).has_value()) << static_cast<int>(p);
    }
    for (std::uint8_t i = 0; i < k_phase_count; ++i) {
        Phase const p = static_cast<Phase>(i);
        bool const expects_value =
            std::find(with_value.begin(), with_value.end(), p) != with_value.end();
        EXPECT_EQ(phaseAdvanceXMm(p).has_value(), expects_value) << "phase " << static_cast<int>(p);
    }
}

// The six position triggers are the course's own landmarks in play order: the course runs west
// to east, so each successive trigger this table names must lie strictly east of the previous
// one. A relation, not a pinned literal -- the tuning numbers themselves are not tested here (see
// the plan's own test contract).
TEST(PhaseAdvanceXMmTest, TheSixValuesIncreaseMonotonicallyInPhaseOrder) {
    std::array<Phase, 6> const in_order = {Phase::k_step, Phase::k_bowl_exit, Phase::k_building,
                                           Phase::k_gap,  Phase::k_room,      Phase::k_lessons};
    for (std::size_t i = 1; i < in_order.size(); ++i) {
        EXPECT_LT(*phaseAdvanceXMm(in_order[i - 1]), *phaseAdvanceXMm(in_order[i]))
            << static_cast<int>(in_order[i - 1]) << " -> " << static_cast<int>(in_order[i]);
    }
}

// -- courseDeployables: count/order/ids-zero/values -------------------------------------------

TEST(CourseDeployablesTest, FiveInPlacementOrderWithIdZeroAndTheTablesValues) {
    std::array<DeployableState, 5> const d = courseDeployables();
    std::array<double, 5> const expected_x_mm = {82000.0, 86000.0, 90000.0, 98000.0, 120000.0};
    for (std::size_t i = 0; i < d.size(); ++i) {
        EXPECT_EQ(d[i].id, 0u) << i;
        EXPECT_EQ(d[i].yaw, 0u) << i;
        EXPECT_NEAR(static_cast<double>(toMillimeters(d[i].center.x)), expected_x_mm[i], 1.0) << i;
        EXPECT_NEAR(static_cast<double>(toMillimeters(d[i].center.y)), 0.0, 1.0) << i;
        EXPECT_NEAR(static_cast<double>(toMillimeters(d[i].center.z)), 8000.0, 1.0) << i;
        EXPECT_NEAR(static_cast<double>(toMillimeters(d[i].half_extents.x)), 1000.0, 1.0) << i;
        EXPECT_NEAR(static_cast<double>(toMillimeters(d[i].half_extents.y)), 40000.0, 1.0) << i;
        EXPECT_NEAR(static_cast<double>(toMillimeters(d[i].half_extents.z)), 1000.0, 1.0) << i;
    }
    for (std::size_t i = 0; i < 3; ++i) {
        EXPECT_EQ(d[i].hitpoints, 1) << i;
        EXPECT_EQ(d[i].hitpoints_max, 1) << i;
        EXPECT_EQ(d[i].shield, 0) << i;
        EXPECT_EQ(d[i].shield_max, 0) << i;
    }
    for (std::size_t i = 3; i < 5; ++i) {
        EXPECT_EQ(d[i].hitpoints, 60) << i;
        EXPECT_EQ(d[i].hitpoints_max, 60) << i;
        EXPECT_EQ(d[i].shield, 500) << i;
        EXPECT_EQ(d[i].shield_max, 500) << i;
    }
}

// -- checkpointForPhase / checkpointContains: PLAN-tutorial-3d-parcours' own checkpoint contract,
// exercised as pure data/geometry (no map, no stepWorld) --------------------------------------

TEST(CheckpointForPhaseTest, HasAValueForExactlyTheEightParcoursStationsNulloptForEveryOther) {
    std::array<Phase, 8> const with_value = {Phase::k_p_leave,  Phase::k_p_ski,  Phase::k_p_dash,
                                             Phase::k_p_grind,  Phase::k_p_pipe, Phase::k_p_speed,
                                             Phase::k_p_height, Phase::k_p_exit};
    for (Phase const p : with_value) {
        EXPECT_TRUE(checkpointForPhase(p).has_value()) << static_cast<int>(p);
    }
    for (std::uint8_t i = 0; i < k_phase_count; ++i) {
        Phase const p = static_cast<Phase>(i);
        bool const expects_value =
            std::find(with_value.begin(), with_value.end(), p) != with_value.end();
        EXPECT_EQ(checkpointForPhase(p).has_value(), expects_value)
            << "phase " << static_cast<int>(p);
    }
}

TEST(CheckpointForPhaseTest, OnlyKPSpeedCarriesTheNonZeroMinSpeed) {
    for (Phase const p : {Phase::k_p_leave, Phase::k_p_ski, Phase::k_p_dash, Phase::k_p_grind,
                          Phase::k_p_pipe, Phase::k_p_height, Phase::k_p_exit}) {
        CourseCheckpoint const box = *checkpointForPhase(p);
        EXPECT_DOUBLE_EQ(box.min_speed_mm_s, 0.0) << static_cast<int>(p);
    }
    CourseCheckpoint const speed_box = *checkpointForPhase(Phase::k_p_speed);
    EXPECT_DOUBLE_EQ(speed_box.min_speed_mm_s, k_speed_gate_min_mm_s);
}

TEST(CheckpointContainsTest, InclusiveAtCentreEveryFaceCentreAndACorner) {
    CourseCheckpoint box;
    box.center = {1000.0, 2000.0, 3000.0};
    box.half_extents = {100.0, 200.0, 300.0};

    EXPECT_TRUE(checkpointContains(box, box.center));
    EXPECT_TRUE(checkpointContains(
        box, {box.center.x_mm + box.half_extents.x_mm, box.center.y_mm, box.center.z_mm}));
    EXPECT_TRUE(checkpointContains(
        box, {box.center.x_mm - box.half_extents.x_mm, box.center.y_mm, box.center.z_mm}));
    EXPECT_TRUE(checkpointContains(
        box, {box.center.x_mm, box.center.y_mm + box.half_extents.y_mm, box.center.z_mm}));
    EXPECT_TRUE(checkpointContains(
        box, {box.center.x_mm, box.center.y_mm - box.half_extents.y_mm, box.center.z_mm}));
    EXPECT_TRUE(checkpointContains(
        box, {box.center.x_mm, box.center.y_mm, box.center.z_mm + box.half_extents.z_mm}));
    EXPECT_TRUE(checkpointContains(
        box, {box.center.x_mm, box.center.y_mm, box.center.z_mm - box.half_extents.z_mm}));
    EXPECT_TRUE(checkpointContains(
        box, {box.center.x_mm + box.half_extents.x_mm, box.center.y_mm + box.half_extents.y_mm,
              box.center.z_mm + box.half_extents.z_mm}));
}

TEST(CheckpointContainsTest, OneMillimetreOutsideEachFaceIsOutside) {
    CourseCheckpoint box;
    box.center = {1000.0, 2000.0, 3000.0};
    box.half_extents = {100.0, 200.0, 300.0};

    EXPECT_FALSE(checkpointContains(
        box, {box.center.x_mm + box.half_extents.x_mm + 1.0, box.center.y_mm, box.center.z_mm}));
    EXPECT_FALSE(checkpointContains(
        box, {box.center.x_mm - box.half_extents.x_mm - 1.0, box.center.y_mm, box.center.z_mm}));
    EXPECT_FALSE(checkpointContains(
        box, {box.center.x_mm, box.center.y_mm + box.half_extents.y_mm + 1.0, box.center.z_mm}));
    EXPECT_FALSE(checkpointContains(
        box, {box.center.x_mm, box.center.y_mm - box.half_extents.y_mm - 1.0, box.center.z_mm}));
    EXPECT_FALSE(checkpointContains(
        box, {box.center.x_mm, box.center.y_mm, box.center.z_mm + box.half_extents.z_mm + 1.0}));
    EXPECT_FALSE(checkpointContains(
        box, {box.center.x_mm, box.center.y_mm, box.center.z_mm - box.half_extents.z_mm - 1.0}));
}

TEST(CheckpointContainsTest, ZeroHalfExtentBoxContainsOnlyItsOwnCentre) {
    CourseCheckpoint box;
    box.center = {5000.0, -2000.0, 8000.0};
    box.half_extents = {0.0, 0.0, 0.0};

    EXPECT_TRUE(checkpointContains(box, box.center));
    EXPECT_FALSE(
        checkpointContains(box, {box.center.x_mm + 1.0, box.center.y_mm, box.center.z_mm}));
    EXPECT_FALSE(
        checkpointContains(box, {box.center.x_mm, box.center.y_mm + 1.0, box.center.z_mm}));
    EXPECT_FALSE(
        checkpointContains(box, {box.center.x_mm, box.center.y_mm, box.center.z_mm + 1.0}));
}

// -- Acceptance-criteria physics checks (a)-(d), on the real baked map -----------------------
// The plan's own test contract: "the sim tests build agents with testing/net_test_util.hpp's
// factories, WorldState::deployables from courseDeployables() with ids 1..5, and step with
// stepWorld on the loaded map; inputs are scripted per tick."

GameMap const& tutorialMap() {
    static GameMap const k_map = loadMap("maps/tutorial.fpsmap");
    return k_map;
}

PlayerState makeEgo(double x_mm, double z_mm) {
    PlayerState state;
    state.suit_type = SuitType::k_light;
    state.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)), 0 * mm,
                                            exactLengthFromMm(std::llround(z_mm))};
    state.prev_position = state.position;
    state.energy = LightSuit::energyMax();
    return state;
}

double xMm(PlayerState const& s) { return static_cast<double>(toMillimeters(s.position.x)); }
double zMm(PlayerState const& s) { return static_cast<double>(toMillimeters(s.position.z)); }

PlayerState stepEgo(PlayerState const& s, PlayerInputState const& input) {
    return step<LightSuit>(s, input, tutorialMap(), LightSuit{});
}

// Free-heading variant of stepEgo, for the parcours' own invariants (e)/(f) below: the beacon sits
// off the y = 0 course line, and step()'s default MovementConstraint clamps to that slice (would
// otherwise silently pin y back to 0 every tick, exactly the 2D-course mode PLAN-tutorial-3d-
// parcours's own stations move away from).
PlayerState stepEgoFreeHeading(PlayerState const& s, PlayerInputState const& input) {
    return step<LightSuit>(s, input, tutorialMap(), LightSuit{}, freeHeading());
}

// Full 3D variant of makeEgo, for the parcours' own invariants (e)/(f) below (the beacon sits off
// the y = 0 course line).
PlayerState makeEgo3d(double x_mm, double y_mm, double z_mm) {
    PlayerState state;
    state.suit_type = SuitType::k_light;
    state.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                            exactLengthFromMm(std::llround(y_mm)),
                                            exactLengthFromMm(std::llround(z_mm))};
    state.prev_position = state.position;
    state.energy = LightSuit::energyMax();
    return state;
}

CoursePoint pointOf(PlayerState const& s) {
    return {static_cast<double>(toMillimeters(s.position.x)),
            static_cast<double>(toMillimeters(s.position.y)),
            static_cast<double>(toMillimeters(s.position.z))};
}

// (a) A ski-only run from the house roof, 2 m before the house's own east edge (x -32 m,
// z 24.1 m) reaches the kicker's lip (x >= 16 m), and at least once lands grounded below the
// shore/ledge height (x >= 18 m, z < 6 m -- the open valley floor, more than 50 m deep, is what
// actually catches an unpowered launch), and never reaches x >= 68 000 --
// phaseAdvanceXMm(k_gap), the k_gap task's own completion trigger -- because skiing alone cannot
// clear the (now 50 m) gap: the shore bank's own west face (x = 66 000) is what now stops an
// unpowered launch, rather than it settling on open valley floor further east. (The run keeps
// bouncing rather than coming to rest, so this checks the invariant over the whole run rather
// than the state at one arbitrary cutoff tick.)
TEST(TutorialCourseSimTest, SkiOnlyFromTheRampNeverReachesPhaseAdvanceXMmOfKGap) {
    PlayerState state = makeEgo(-32000.0, 24100.0);
    bool reached_lip = false;
    bool landed_in_valley = false;
    for (int t = 0; t < 2000; ++t) {
        PlayerInputState input;
        input.move_right = true;
        input.ski_held = true;
        state = stepEgo(state, input);
        if (xMm(state) >= 16000.0) reached_lip = true;
        if (state.grounded && xMm(state) >= 18000.0 && zMm(state) < 6000.0) {
            landed_in_valley = true;
        }
        ASSERT_LT(xMm(state), 68000.0)
            << "ski-only run reached phaseAdvanceXMm(k_gap) (x >= 68000) at tick " << t
            << ", x=" << xMm(state);
    }
    EXPECT_TRUE(reached_lip) << "never reached the kicker's lip (x >= 16 m)";
    EXPECT_TRUE(landed_in_valley) << "never grounded below the shore/ledge height in the valley";
}

// (b) Ski down the ramp, take the kicker, hold jet from x >= 6 m on: grounded on the ledge or the
// shore (x in [58 m, 168 m), z >= 6 m) within 15 s (1500 ticks).
TEST(TutorialCourseSimTest, SkiPlusJetFromTheKickerClearsTheGapWithinFifteenSeconds) {
    PlayerState state = makeEgo(-32000.0, 24100.0);
    bool landed_far_side = false;
    for (int t = 0; t < 1500 && !landed_far_side; ++t) {
        PlayerInputState input;
        input.move_right = true;
        input.ski_held = true;
        if (xMm(state) >= 6000.0) {
            input.jet_held = true;
            input.thrust_z = 1;
        }
        state = stepEgo(state, input);
        if (state.grounded && xMm(state) >= 58000.0 && xMm(state) < 168000.0 &&
            zMm(state) >= 6000.0) {
            landed_far_side = true;
        }
    }
    EXPECT_TRUE(landed_far_side) << "never landed grounded on the ledge/shore within 15 s; ended "
                                 << "at x=" << xMm(state) << " z=" << zMm(state)
                                 << " grounded=" << state.grounded;
}

// (c) Jetting continuously straight up from the valley floor (x 30 m, on the real terrain
// surface there) never gets anywhere near the ledge's 3 m underside: the ground-effect-boosted
// straight-up peak (jetGroundEffectGain, physics/jet_ground_effect.hpp, gives up to 2x thrust
// within 3 m of a surface) rises well under this ceiling with room to spare -- the shore bank
// alone (more than 50 m from the valley floor to the ledge) is what stops the straight-up jet.
TEST(TutorialCourseSimTest, JettingFromTheValleyFloorNeverClearsTheLedgesUnderside) {
    double const start_z_mm =
        layerSurfaceAt(tutorialMap(), 0, 30000.0 * mm, 0.0 * mm).height_mm.numerical_value_in(mm) +
        100.0;
    PlayerState state = makeEgo(30000.0, start_z_mm);
    double max_z_mm = zMm(state);
    for (int t = 0; t < 400; ++t) {
        PlayerInputState input;
        input.jet_held = true;
        input.thrust_z = 1;
        state = stepEgo(state, input);
        max_z_mm = std::max(max_z_mm, zMm(state));
    }
    EXPECT_LT(max_z_mm, 2000.0)
        << "jetting continuously from the valley floor came within reach of the ledge's "
        << "3 m underside (max z=" << max_z_mm << " mm)";
}

// (d) With the five course deployables in the world, walking right along the shore from x 60 m
// never passes the first (1-hp) block's near face at x 81 m, and stays well under room 1's own
// ceiling (bottom z 9.2 m over x 78..106 m, the room the block groups sit in); with the three
// 1-hp blocks removed, the same walk never passes the first shielded block's near face at x 97 m.
std::vector<DeployableState> deployablesWithIds(std::vector<DeployableState> chosen) {
    std::uint64_t next_id = 1;
    for (DeployableState& d : chosen) d.id = next_id++;
    return chosen;
}

TEST(TutorialCourseSimTest, WalkingRightStopsAtTheFirstBlockAndStaysUnderTheCorridorRoof) {
    std::array<DeployableState, 5> const course = courseDeployables();
    WorldState world;
    world.agents = {makeEgo(60000.0, 7000.0)};
    world.deployables = deployablesWithIds({course.begin(), course.end()});

    for (int t = 0; t < 500; ++t) {
        WorldInput input;
        PlayerInputState ego_input;
        ego_input.move_right = true;
        input.agent_inputs = {ego_input};
        world = stepWorld(world, input, tutorialMap());
        ASSERT_FALSE(world.agents.empty()) << "ego died/despawned unexpectedly at tick " << t;
        double const x_mm = xMm(world.agents[0]);
        EXPECT_LE(x_mm, 81000.0) << "walked past the first block's near face at tick " << t;
        if (x_mm >= 78000.0 && x_mm <= 106000.0) {
            EXPECT_LE(zMm(world.agents[0]), 9200.0)
                << "rose above room 1's own ceiling at tick " << t;
        }
    }
}

TEST(TutorialCourseSimTest, WithoutTheThreeOneHpBlocksWalkingRightStopsAtTheFirstShieldedBlock) {
    std::array<DeployableState, 5> const course = courseDeployables();
    std::vector<DeployableState> only_shielded(course.begin() + 3, course.end());
    WorldState world;
    world.agents = {makeEgo(60000.0, 7000.0)};
    world.deployables = deployablesWithIds(only_shielded);

    for (int t = 0; t < 500; ++t) {
        WorldInput input;
        PlayerInputState ego_input;
        ego_input.move_right = true;
        input.agent_inputs = {ego_input};
        world = stepWorld(world, input, tutorialMap());
        ASSERT_FALSE(world.agents.empty()) << "ego died/despawned unexpectedly at tick " << t;
        EXPECT_LE(xMm(world.agents[0]), 97000.0)
            << "walked past the first shielded block's near face at tick " << t;
    }
}

// (e) A light suit standing at rest on the ground directly under the beacon and jetting straight
// up enters checkpointForPhase(k_p_height) within 3 s (300 ticks) -- the ground-effect-boosted
// straight-up peak (~18.6 m, PLAN-tutorial-3d-parcours's own Numbers table) comfortably reaches
// the beacon's lower face (6 m up) with room to spare.
TEST(TutorialCourseSimTest,
     JettingStraightUpFromRestUnderTheBeaconEntersItsCheckpointWithinThreeSeconds) {
    CourseCheckpoint const beacon = *checkpointForPhase(Phase::k_p_height);
    double const ground_mm =
        layerSurfaceAt(tutorialMap(), 0, beacon.center.x_mm * mm, beacon.center.y_mm * mm)
            .height_mm.numerical_value_in(mm);
    PlayerState state = makeEgo3d(beacon.center.x_mm, beacon.center.y_mm, ground_mm + 100.0);
    bool entered = false;
    for (int t = 0; t < 300 && !entered; ++t) {
        PlayerInputState input;
        input.jet_held = true;
        input.thrust_z = 1;
        state = stepEgoFreeHeading(state, input);
        entered = checkpointContains(beacon, pointOf(state));
    }
    EXPECT_TRUE(entered)
        << "jetting straight up from rest under the beacon never entered its checkpoint";
}

// (f) The same suit jumping (no jet) from the same spot never enters the beacon's checkpoint --
// the lower face is 6 m up, well past a light suit's ~1 m jump.
TEST(TutorialCourseSimTest, JumpingWithoutJetUnderTheBeaconNeverEntersItsCheckpoint) {
    CourseCheckpoint const beacon = *checkpointForPhase(Phase::k_p_height);
    double const ground_mm =
        layerSurfaceAt(tutorialMap(), 0, beacon.center.x_mm * mm, beacon.center.y_mm * mm)
            .height_mm.numerical_value_in(mm);
    PlayerState state = makeEgo3d(beacon.center.x_mm, beacon.center.y_mm, ground_mm + 50.0);
    state.grounded = true;
    for (int t = 0; t < 300; ++t) {
        PlayerInputState input;
        input.jump_pressed = (t == 0);
        state = stepEgoFreeHeading(state, input);
        ASSERT_FALSE(checkpointContains(beacon, pointOf(state)))
            << "a jump alone entered the beacon's checkpoint at tick " << t;
    }
}

// -- Finding 6 add-on: bossLoadout()'s grenade spec actually reaches a thrown projectile --------
// (app/tutorial_boss.hpp's bossInput only decides WHEN to throw -- world_step.cpp's arm-launch
// path is what reads PlayerState::grenade, so this is the integration check that the sticky/
// kinetic spec bossLoadout() carries survives spawn (session.cpp's state.grenade = loadout.grenade)
// through to the spawned ProjectileState.)
TEST(TutorialCourseSimTest, BossLoadoutGrenadeSpawnsAStickyKineticThrownProjectile) {
    WorldState world;
    PlayerState boss = makeEgo(0.0, 20000.0);
    boss.grenade = bossLoadout().grenade;
    world.agents = {boss};

    bool found = false;
    for (int t = 0; t < 60 && !found; ++t) {
        WorldInput input;
        PlayerInputState in;
        in.throw_held = (t == 0);
        input.agent_inputs = {in};
        world = stepWorld(world, input, tutorialMap());
        for (ProjectileState const& p : world.projectiles) {
            if (p.kind == ProjectileKind::k_grenade) {
                EXPECT_EQ(p.chassis, GrenadeChassis::k_sticky);
                EXPECT_EQ(p.payload, GrenadePayload::k_kinetic);
                found = true;
            }
        }
    }
    EXPECT_TRUE(found) << "the boss's grenade spec never produced a thrown projectile";
}

}  // namespace
}  // namespace unbound::tutorial
