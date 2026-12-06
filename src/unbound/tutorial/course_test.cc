/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/tutorial/course.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/rubber_patch.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/rubber_patch.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/rubber_patch.hpp"

// tutorial/course.hpp's own contract: the phase table's data (loadouts, slot selection,
// checklist groups, the boss loadout) plus physics checks driven against the real baked
// maps/ubd_tutorial.ubdmap and its course zones: step/stepWorld directly, scripted inputs,
// no director involved.
namespace unbound::tutorial {
namespace {

// A default-constructed agent with the Light suit's own energy/armor maxima and a full arm pouch
// -- what a spawn factory gives a fresh body (PlayerState itself defaults all three to 0).
PlayerState freshAgent() {
    PlayerState state;
    state.live.vitals.energy = suit::describe(state.spawn.suit_type).energy;
    state.live.vitals.armor = suit::describe(state.spawn.suit_type).armor;
    state.live.arm.items_ready = suit::describe(state.spawn.suit_type).grenades;
    return state;
}

// The tick a direct step() call below produces; these calls do not depend on the world clock.
constexpr TickPoint k_step_now = tickFromNanos(k_physics_tick_ns);

// -- taskGroup/taskGroupStart: the checklist groups -------------------------------------------

TEST(TaskGroupTest, GroupsAreNonDecreasingAcrossTheEnum) {
    for (std::uint8_t i = 1; i < k_phase_count; ++i) {
        EXPECT_LE(taskGroup(static_cast<Phase>(i - 1)), taskGroup(static_cast<Phase>(i))) << +i;
    }
}

TEST(TaskGroupTest, KDoneSharesTheLastPhasesGroup) {
    EXPECT_EQ(taskGroup(Phase::k_done), taskGroup(static_cast<Phase>(k_phase_count - 2)));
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

// -- weaponsForPhase / spawnSlotForPhase, plus validateLoadout ---------------------------------

TEST(WeaponsForPhaseTest, MeleeOnlyBeforeFireValidatesAndSelectsSlotZero) {
    for (std::uint8_t i = 0; i < static_cast<std::uint8_t>(Phase::k_fire); ++i) {
        Phase const p = static_cast<Phase>(i);
        std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = weaponsForPhase(p);
        EXPECT_EQ(weapons[0], weapon::WeaponType::k_sword) << +i;
        for (std::size_t s = 1; s < weapons.size(); ++s) {
            EXPECT_EQ(weapons[s], weapon::WeaponType::k_none) << +i << " slot " << s;
        }
        EXPECT_TRUE(validateLoadout(Loadout{suit::SuitType::k_light, weapons})) << +i;
        EXPECT_EQ(spawnSlotForPhase(p), 0) << +i;
    }
}

TEST(WeaponsForPhaseTest, RevolverFromFireThroughShieldedSelectsSidearmSlot) {
    for (Phase const p : {Phase::k_fire, Phase::k_shoot_box, Phase::k_shielded}) {
        std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = weaponsForPhase(p);
        EXPECT_EQ(weapons[0], weapon::WeaponType::k_sword) << static_cast<int>(p);
        EXPECT_EQ(weapons[1], weapon::WeaponType::k_revolver) << static_cast<int>(p);
        EXPECT_EQ(weapons[2], weapon::WeaponType::k_none) << static_cast<int>(p);
        EXPECT_TRUE(validateLoadout(Loadout{suit::SuitType::k_light, weapons}))
            << static_cast<int>(p);
        EXPECT_EQ(spawnSlotForPhase(p), 1) << static_cast<int>(p);
    }
}

TEST(WeaponsForPhaseTest, SlotOneGoesFromNoneToTheRevolverAcrossMeleeToFire) {
    EXPECT_EQ(weaponsForPhase(Phase::k_melee)[1], weapon::WeaponType::k_none);
    EXPECT_EQ(weaponsForPhase(Phase::k_fire)[1], weapon::WeaponType::k_revolver);
    EXPECT_EQ(spawnSlotForPhase(Phase::k_melee), 0);
    EXPECT_EQ(spawnSlotForPhase(Phase::k_fire), 1);
}

TEST(WeaponsForPhaseTest, RevolverAndDiscLauncherFromDiscOnNeverABallLauncher) {
    for (std::uint8_t i = static_cast<std::uint8_t>(Phase::k_disc); i < k_phase_count; ++i) {
        std::array<weapon::WeaponType, k_inventory_slot_count> const weapons =
            weaponsForPhase(static_cast<Phase>(i));
        EXPECT_EQ(weapons[1], weapon::WeaponType::k_revolver) << +i;
        EXPECT_EQ(weapons[2], weapon::WeaponType::k_disc_launcher_s) << +i;
        EXPECT_TRUE(validateLoadout(Loadout{suit::SuitType::k_light, weapons})) << +i;
    }
    for (std::uint8_t i = 0; i < k_phase_count; ++i) {
        for (weapon::WeaponType const w : weaponsForPhase(static_cast<Phase>(i))) {
            EXPECT_NE(w, weapon::WeaponType::k_ball_launcher) << +i;
        }
    }
    EXPECT_EQ(spawnSlotForPhase(Phase::k_disc), 2);
    EXPECT_EQ(spawnSlotForPhase(Phase::k_grenades), 1);
    EXPECT_EQ(spawnSlotForPhase(Phase::k_view_first), 1);
    EXPECT_EQ(spawnSlotForPhase(Phase::k_done), 2);
}

// -- meleeVisibleForPhase / armVisibleForPhase ---------------------------------------------------

TEST(MeleeVisibleForPhaseTest, FalseBeforeMeleeTrueFromMeleeOn) {
    for (std::uint8_t i = 0; i < k_phase_count; ++i) {
        EXPECT_EQ(meleeVisibleForPhase(static_cast<Phase>(i)),
                  i >= static_cast<std::uint8_t>(Phase::k_melee))
            << +i;
    }
}

TEST(ArmVisibleForPhaseTest, FalseBeforeGrenadesTrueFromGrenadesOn) {
    for (std::uint8_t i = 0; i < k_phase_count; ++i) {
        EXPECT_EQ(armVisibleForPhase(static_cast<Phase>(i)),
                  i >= static_cast<std::uint8_t>(Phase::k_grenades))
            << +i;
    }
}

TEST(BossLoadoutTest, IsAValidHeavyLoadout) {
    Loadout const boss = bossLoadout();
    EXPECT_EQ(boss.suit, suit::SuitType::k_heavy);
    EXPECT_TRUE(validateLoadout(boss));
}

// The behind-the-player branch alternates sticky kinetic grenades with the shotgun -- the boss's
// arm grenade is sticky/kinetic, not the default bouncy/explosive.
TEST(BossLoadoutTest, ArmGrenadeIsStickyKinetic) {
    Loadout const boss = bossLoadout();
    EXPECT_EQ(weapon::behavior(armWeapon(boss)), weapon::ImpactBehavior::k_sticky);
    EXPECT_EQ(weapon::payload(armWeapon(boss)), weapon::PayloadType::k_impulse);
}

TEST(BossNameTest, IsBoss2d) { EXPECT_EQ(k_boss_name, "BOSS_2D"); }

// k_tutor_agent_id's own doc: "above the boss (100) and any bot id".
TEST(AgentIdTest, TutorAgentIdIsAboveTheBossAgentId) {
    EXPECT_GT(k_tutor_agent_id, k_boss_agent_id);
    EXPECT_GT(k_boss_agent_id, 0u);
}

TEST(PhaseCountTest, CountsEveryPhaseThroughKDone) {
    EXPECT_EQ(k_phase_count, static_cast<std::size_t>(Phase::k_done) + 1);
}

// k_balcony sits right after k_view_first, k_map right after k_leg_e, then k_pipe, k_armory,
// k_booths, k_bots, k_loadout and k_done.
TEST(PhaseOrderTest, KBalconyThenTheLegsThenTheMapThenTheArmoryThenTheFinaleThenKDone) {
    EXPECT_EQ(static_cast<std::uint8_t>(Phase::k_balcony),
              static_cast<std::uint8_t>(Phase::k_view_first) + 1);
    EXPECT_EQ(static_cast<std::uint8_t>(Phase::k_map),
              static_cast<std::uint8_t>(Phase::k_leg_e) + 1);
    EXPECT_EQ(static_cast<std::uint8_t>(Phase::k_pipe),
              static_cast<std::uint8_t>(Phase::k_map) + 1);
    EXPECT_EQ(static_cast<std::uint8_t>(Phase::k_armory),
              static_cast<std::uint8_t>(Phase::k_pipe) + 1);
    EXPECT_EQ(static_cast<std::uint8_t>(Phase::k_booths),
              static_cast<std::uint8_t>(Phase::k_armory) + 1);
    EXPECT_EQ(static_cast<std::uint8_t>(Phase::k_bots),
              static_cast<std::uint8_t>(Phase::k_booths) + 1);
    EXPECT_EQ(static_cast<std::uint8_t>(Phase::k_loadout),
              static_cast<std::uint8_t>(Phase::k_bots) + 1);
    EXPECT_EQ(static_cast<std::uint8_t>(Phase::k_tunnel),
              static_cast<std::uint8_t>(Phase::k_loadout) + 1);
    EXPECT_EQ(static_cast<std::uint8_t>(Phase::k_volcano),
              static_cast<std::uint8_t>(Phase::k_tunnel) + 1);
    EXPECT_EQ(static_cast<std::uint8_t>(Phase::k_grab),
              static_cast<std::uint8_t>(Phase::k_volcano) + 1);
    EXPECT_EQ(static_cast<std::uint8_t>(Phase::k_capture),
              static_cast<std::uint8_t>(Phase::k_grab) + 1);
    EXPECT_EQ(static_cast<std::uint8_t>(Phase::k_done),
              static_cast<std::uint8_t>(Phase::k_capture) + 1);
}

// -- taskGroupStart: the first phase of a group ---------------------------------------------------

TEST(TaskGroupTest, TaskGroupStartIsTheEarliestPhaseOfTheSameGroup) {
    for (std::uint8_t i = 0; i < k_phase_count; ++i) {
        Phase const p = static_cast<Phase>(i);
        Phase const start = taskGroupStart(p);
        auto const s = static_cast<std::uint8_t>(start);
        EXPECT_LE(s, i) << +i;
        EXPECT_EQ(taskGroup(start), taskGroup(p)) << +i;
        if (s > 0) {
            EXPECT_NE(taskGroup(static_cast<Phase>(s - 1)), taskGroup(p)) << +i;
        }
    }
}

// -- targetZoneName / blockerZoneName / blockerSet: names and group shapes
// -------------------------

TEST(CourseZoneNamesTest, ExactlyTheMovementArenaLegPipeAndTunnelPhasesHaveATargetZone) {
    std::vector<Phase> const expected = {Phase::k_move_left, Phase::k_move_right, Phase::k_step,
                                         Phase::k_bowl_exit, Phase::k_building,   Phase::k_gap,
                                         Phase::k_arena,     Phase::k_balcony,    Phase::k_roof,
                                         Phase::k_leg_a,     Phase::k_leg_b,      Phase::k_leg_c,
                                         Phase::k_leg_d,     Phase::k_leg_e,      Phase::k_pipe,
                                         Phase::k_armory,    Phase::k_tunnel,     Phase::k_volcano};
    std::vector<Phase> with_zone;
    for (std::uint8_t i = 0; i < k_phase_count; ++i) {
        if (targetZoneName(static_cast<Phase>(i)).has_value()) {
            with_zone.push_back(static_cast<Phase>(i));
        }
    }
    EXPECT_EQ(with_zone, expected);
}

TEST(CourseZoneNamesTest, EveryCourseNameIsUniqueAndNonEmpty) {
    std::vector<std::string_view> names;
    for (std::uint8_t i = 0; i < k_phase_count; ++i) {
        if (auto const name = targetZoneName(static_cast<Phase>(i))) names.push_back(*name);
    }
    for (std::size_t g = 0; g < k_blocker_group_count; ++g) names.push_back(blockerZoneName(g));
    names.push_back(k_start_zone_name);
    names.push_back(k_boss_zone_name);
    names.push_back(k_valley_zone_name);
    names.push_back(k_bowl_zone_name);
    for (std::string_view const name : names) EXPECT_FALSE(name.empty());
    std::vector<std::string_view> sorted = names;
    std::sort(sorted.begin(), sorted.end());
    EXPECT_EQ(std::adjacent_find(sorted.begin(), sorted.end()), sorted.end());
}

TEST(BlockerZoneNameTest, NamesEachGroupAsDocumented) {
    EXPECT_EQ(blockerZoneName(0), "entry_1");
    EXPECT_EQ(blockerZoneName(1), "entry_2");
    EXPECT_EQ(blockerZoneName(2), "entry_3");
    EXPECT_EQ(blockerZoneName(3), "grenade_targets");
    EXPECT_EQ(blockerZoneName(4), "entry_4");
}

// -- tutorialModeRules / teams ----------------------------------------------------------------

TEST(TutorialModeRulesTest, IsRoamWithTwoTeamsAndOtherwiseRoamsRules) {
    ModeRules const rules = tutorialModeRules();
    EXPECT_EQ(rules.kind, ModeKind::k_roam);
    EXPECT_EQ(rules.team_count, 2);
    ModeRules roam_with_two = rulesFor(ModeKind::k_roam);
    roam_with_two.team_count = 2;
    EXPECT_EQ(rules, roam_with_two);
}

TEST(TutorialTeamsTest, EgoAndBossPlayForDistinctTeamsInsideTheTutorialsTeamCount) {
    EXPECT_NE(k_core_team, k_deep_team);
    for (std::uint8_t const team : {k_core_team, k_deep_team}) {
        EXPECT_GE(team, 1);
        EXPECT_LE(team, tutorialModeRules().team_count);
    }
}

// -- meleeReachesBlock: reach, arc and the overlap case ----------------------------------------

constexpr double k_block_half_mm = 100.0;

double meleeRangeMm() { return meleeOf(weapon::WeaponType::k_sword).range.numerical_value_in(mm); }

// The capsule centre of a light suit whose feet are at the origin.
double capsuleCentreZMm() {
    return suitCapsule(suit::SuitType::k_light).heightMm().numerical_value_in(mm) / 2.0;
}

MeleeSwingEvent swingFacing(double yaw_rad, double pitch_rad) {
    MeleeSwingEvent swing;
    swing.owner = 1;
    swing.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    swing.yaw = yawToQuantum(yaw_rad);
    swing.pitch = pitchToQuantum(pitch_rad);
    return swing;
}

// A small cube block whose nearest face point to the capsule centre lies `gap_mm` away along the
// unit direction (dx, dy, dz) (the cube is centred one half extent further along it).
DeployableState blockAlong(double dx, double dy, double dz, double gap_mm) {
    double const c = gap_mm + k_block_half_mm;
    DeployableState block;
    block.live.center = Vec3Point<ExactLength>{
        exactLengthFromMm(std::llround(dx * c)), exactLengthFromMm(std::llround(dy * c)),
        exactLengthFromMm(std::llround(capsuleCentreZMm() + dz * c))};
    ExactLength const h = exactLengthFromMm(std::llround(k_block_half_mm));
    block.spawn.half_extents = Vec3<ExactLength>{h, h, h};
    block.spawn.yaw = 0;
    return block;
}

bool reaches(MeleeSwingEvent const& swing, DeployableState const& block) {
    return meleeReachesBlock(swing, suit::SuitType::k_light, weapon::WeaponType::k_sword, block);
}

TEST(MeleeReachesBlockTest, ABlockStraightAheadWithinRangeIsReached) {
    EXPECT_TRUE(reaches(swingFacing(0.0, 0.0), blockAlong(1, 0, 0, meleeRangeMm() / 2.0)));
}

TEST(MeleeReachesBlockTest, TheSameBlockHalfAMetreBeyondRangeIsNotReached) {
    EXPECT_FALSE(reaches(swingFacing(0.0, 0.0), blockAlong(1, 0, 0, meleeRangeMm() + 500.0)));
}

TEST(MeleeReachesBlockTest, ABlockBehindTheSwingIsNotReached) {
    EXPECT_FALSE(
        reaches(swingFacing(std::numbers::pi, 0.0), blockAlong(1, 0, 0, meleeRangeMm() / 2.0)));
}

TEST(MeleeReachesBlockTest, ABlockBesideTheSwingOutsideItsArcIsNotReached) {
    ASSERT_GT(meleeOf(weapon::WeaponType::k_sword).half_angle_cos, 0.0)
        << "test premise: the arc is narrower than a half circle";
    EXPECT_FALSE(reaches(swingFacing(0.0, 0.0), blockAlong(0, 1, 0, meleeRangeMm() / 2.0)));
}

TEST(MeleeReachesBlockTest, PitchingDownTowardABlockBelowReachesIt) {
    double const pitch = -std::numbers::pi / 6.0;
    EXPECT_TRUE(reaches(swingFacing(0.0, pitch),
                        blockAlong(std::cos(pitch), 0, std::sin(pitch), meleeRangeMm() / 2.0)));
}

TEST(MeleeReachesBlockTest, ABlockOverlappingTheCapsuleCentreIsReachedFacingAnyWay) {
    DeployableState block = blockAlong(1, 0, 0, 0.0);
    block.live.center =
        Vec3Point<ExactLength>{0 * mm, 0 * mm, exactLengthFromMm(std::llround(capsuleCentreZMm()))};
    EXPECT_TRUE(reaches(swingFacing(0.0, 0.0), block));
    EXPECT_TRUE(reaches(swingFacing(std::numbers::pi, 0.0), block));
}

std::size_t countKind(std::span<BlockKind const> set, BlockKind kind) {
    return static_cast<std::size_t>(std::count(set.begin(), set.end(), kind));
}

TEST(BlockerSetTest, GroupsZeroOneAndFourAreOnePlainBlock) {
    for (std::size_t const g : {0U, 1U, 4U}) {
        std::span<BlockKind const> const set = blockerSet(g);
        EXPECT_EQ(set.size(), 1u) << g;
        EXPECT_EQ(countKind(set, BlockKind::k_plain), set.size()) << g;
    }
}

TEST(BlockerSetTest, GroupTwoIsOneShieldedBlock) {
    std::span<BlockKind const> const set = blockerSet(2);
    EXPECT_EQ(set.size(), 1u);
    EXPECT_EQ(countKind(set, BlockKind::k_shielded), 1u);
}

TEST(BlockerSetTest, GroupThreeIsPlainThenShielded) {
    std::span<BlockKind const> const set = blockerSet(3);
    ASSERT_EQ(set.size(), 2u);
    EXPECT_EQ(set[0], BlockKind::k_plain);
    EXPECT_EQ(set[1], BlockKind::k_shielded);
}

// -- blockerDeployables: blocks laid out inside a box and span
// ---------------------------------------

double mmOf(ExactLength v) { return static_cast<double>(toMillimeters(v)); }

struct BlockExtent {
    double min_x, max_x, min_y, max_y, min_z, max_z, centre_x;
};

BlockExtent extentOf(DeployableState const& d) {
    return BlockExtent{mmOf(d.live.center.x) - mmOf(d.spawn.half_extents.x),
                       mmOf(d.live.center.x) + mmOf(d.spawn.half_extents.x),
                       mmOf(d.live.center.y) - mmOf(d.spawn.half_extents.y),
                       mmOf(d.live.center.y) + mmOf(d.spawn.half_extents.y),
                       mmOf(d.live.center.z) - mmOf(d.spawn.half_extents.z),
                       mmOf(d.live.center.z) + mmOf(d.spawn.half_extents.z),
                       mmOf(d.live.center.x)};
}

// Three block widths per block: room between them, whole-millimetre centres.
RegionAabbMm wideBox(std::size_t group) {
    double const width =
        static_cast<double>(blockerSet(group).size()) * 6.0 * k_block_half_thickness_mm;
    return RegionAabbMm{.min_x_mm = 40'000.0,
                        .max_x_mm = 40'000.0 + width,
                        .min_y_mm = -1500.0,
                        .max_y_mm = 2500.0};
}

constexpr ZSpanMm k_block_span{.min_mm = 500.0, .max_mm = 3500.0};

TEST(BlockerDeployablesTest, OneBlockPerBlockerSetEntryInsideTheBoxAndSpan) {
    for (std::size_t g = 0; g < k_blocker_group_count; ++g) {
        RegionAabbMm const box = wideBox(g);
        std::vector<DeployableState> const blocks = blockerDeployables(g, box, k_block_span);
        ASSERT_EQ(blocks.size(), blockerSet(g).size()) << g;
        for (DeployableState const& d : blocks) {
            BlockExtent const e = extentOf(d);
            EXPECT_GE(e.min_x, box.min_x_mm) << g;
            EXPECT_LE(e.max_x, box.max_x_mm) << g;
            EXPECT_GE(e.min_y, box.min_y_mm) << g;
            EXPECT_LE(e.max_y, box.max_y_mm) << g;
            EXPECT_GE(e.min_z, k_block_span.min_mm) << g;
            EXPECT_LE(e.max_z, k_block_span.max_mm) << g;
        }
    }
}

TEST(BlockerDeployablesTest, BlocksRunWestToEastEvenlySpacedWithoutOverlap) {
    for (std::size_t g = 0; g < k_blocker_group_count; ++g) {
        std::vector<DeployableState> const blocks = blockerDeployables(g, wideBox(g), k_block_span);
        for (std::size_t i = 1; i < blocks.size(); ++i) {
            BlockExtent const prev = extentOf(blocks[i - 1]);
            BlockExtent const cur = extentOf(blocks[i]);
            EXPECT_LE(prev.max_x, cur.min_x) << g << " block " << i;
            if (i >= 2) {
                BlockExtent const before = extentOf(blocks[i - 2]);
                EXPECT_EQ(cur.centre_x - prev.centre_x, prev.centre_x - before.centre_x)
                    << g << " block " << i;
            }
        }
    }
}

TEST(BlockerDeployablesTest, KindsFollowBlockerSetOrderWithTheirDocumentedHealth) {
    for (std::size_t g = 0; g < k_blocker_group_count; ++g) {
        std::span<BlockKind const> const set = blockerSet(g);
        std::vector<DeployableState> const blocks = blockerDeployables(g, wideBox(g), k_block_span);
        ASSERT_EQ(blocks.size(), set.size());
        for (std::size_t i = 0; i < set.size(); ++i) {
            DeployableState const& d = blocks[i];
            if (set[i] == BlockKind::k_plain) {
                EXPECT_EQ(d.live.shield, 0) << g << " block " << i;
                EXPECT_EQ(d.spawn.shield_max, 0) << g << " block " << i;
                EXPECT_EQ(d.live.hitpoints, d.spawn.hitpoints_max) << g << " block " << i;
            } else {
                EXPECT_EQ(d.live.hitpoints, k_shielded_block_hitpoints) << g << " block " << i;
                EXPECT_EQ(d.spawn.hitpoints_max, k_shielded_block_hitpoints) << g << " block " << i;
                EXPECT_EQ(d.live.shield, k_shielded_block_shield) << g << " block " << i;
                EXPECT_EQ(d.spawn.shield_max, k_shielded_block_shield) << g << " block " << i;
            }
        }
    }
}

TEST(BlockerDeployablesTest, EveryBlockIsOnTeamZeroWithNoOwner) {
    for (std::size_t g = 0; g < k_blocker_group_count; ++g) {
        for (DeployableState const& d : blockerDeployables(g, wideBox(g), k_block_span)) {
            EXPECT_EQ(d.spawn.team_id, 0) << g;
            EXPECT_EQ(d.spawn.owner, 0u) << g;
        }
    }
}

TEST(BlockerDeployablesTest, TheMinimalLegalWidthPacksTouchingBlocks) {
    for (std::size_t g = 0; g < k_blocker_group_count; ++g) {
        double const width =
            static_cast<double>(blockerSet(g).size()) * 2.0 * k_block_half_thickness_mm;
        RegionAabbMm const box{
            .min_x_mm = -3000.0, .max_x_mm = -3000.0 + width, .min_y_mm = 0.0, .max_y_mm = 2000.0};
        std::vector<DeployableState> const blocks = blockerDeployables(g, box, k_block_span);
        ASSERT_EQ(blocks.size(), blockerSet(g).size()) << g;
        EXPECT_EQ(extentOf(blocks.front()).min_x, box.min_x_mm) << g;
        EXPECT_EQ(extentOf(blocks.back()).max_x, box.max_x_mm) << g;
        for (std::size_t i = 1; i < blocks.size(); ++i) {
            EXPECT_EQ(extentOf(blocks[i - 1]).max_x, extentOf(blocks[i]).min_x) << g << " " << i;
        }
    }
}

// -- Acceptance-criteria physics checks (a)-(d), on the real baked map -----------------------
// The deployables come from the map's own blocker zones (blockerDeployables), the stations from
// its course zones.

GameMap const& tutorialMap() {
    static GameMap const k_map = loadMap("maps/ubd_tutorial.ubdmap");
    return k_map;
}

CourseMap const& tutorialCourse() {
    static CourseMap const k_course = resolveCourseMap(tutorialMap());
    return k_course;
}

// -- resolveCourseMap: problems on doctored copies of the baked map
// ---------------------------------

std::size_t zoneIndexNamed(GameMap const& map, std::string_view name) {
    for (std::size_t i = 0; i < map.zones.size(); ++i) {
        if (map.zones[i].name == name) return i;
    }
    ADD_FAILURE() << "baked tutorial map has no zone named " << name;
    return 0;
}

std::string quoted(std::string_view name) { return "\"" + std::string(name) + "\""; }

TEST(ResolveCourseMapTest, TheBakedMapHasNoProblems) {
    EXPECT_TRUE(tutorialCourse().problems.empty())
        << (tutorialCourse().problems.empty() ? "" : tutorialCourse().problems[0]);
}

TEST(ResolveCourseMapTest, AMissingRequiredZoneReportsExactlyThatName) {
    GameMap map = tutorialMap();
    map.zones[zoneIndexNamed(map, "gap")].name = "renamed_away";
    EXPECT_EQ(resolveCourseMap(map).problems,
              std::vector<std::string>{"course zone " + quoted("gap") + " missing"});
}

TEST(ResolveCourseMapTest, AMissingGrenadeTargetsZoneIsReportedFirstInPassOne) {
    GameMap map = tutorialMap();
    map.zones[zoneIndexNamed(map, "grenade_targets")].name = "renamed_away";
    std::vector<std::string> const problems = resolveCourseMap(map).problems;
    ASSERT_FALSE(problems.empty());
    EXPECT_EQ(problems.front(), "course zone " + quoted("grenade_targets") + " missing");
}

TEST(ResolveCourseMapTest, ACaptureKindZoneIsReported) {
    GameMap map = tutorialMap();
    map.zones[zoneIndexNamed(map, "step")].kind = MapZoneKind::k_capture;
    EXPECT_EQ(resolveCourseMap(map).problems,
              std::vector<std::string>{"zone " + quoted("step") + " is not a course zone"});
}

TEST(ResolveCourseMapTest, ATargetWithoutASpanIsReported) {
    GameMap map = tutorialMap();
    map.zones[zoneIndexNamed(map, "room_4")].z_span.reset();
    EXPECT_EQ(resolveCourseMap(map).problems,
              std::vector<std::string>{"course zone " + quoted("room_4") + " needs a z span"});
}

TEST(ResolveCourseMapTest, ABlockerZoneTooNarrowForItsBlocksIsReported) {
    GameMap map = tutorialMap();
    MapZone& zone = map.zones[zoneIndexNamed(map, blockerZoneName(0))];
    RegionAabbMm const box = planShapeAabbMm(zone.footprint, map.region_points);
    double const n = static_cast<double>(blockerSet(0).size());
    PlanShape narrow;
    narrow.shape = RegionShape::k_circle;
    narrow.center_x_mm = (box.min_x_mm + box.max_x_mm) / 2.0;
    narrow.center_y_mm = (box.min_y_mm + box.max_y_mm) / 2.0;
    narrow.radius_mm = n * k_block_half_thickness_mm - 10.0;  // diameter just under n blocks
    zone.footprint = narrow;
    EXPECT_EQ(resolveCourseMap(map).problems,
              std::vector<std::string>{"course zone " + quoted(blockerZoneName(0)) +
                                       " is too narrow for its " +
                                       std::to_string(blockerSet(0).size()) + " blocks"});
}

void unlinkSpawnZonesOf(GameMap* map, std::string_view zone_name) {
    auto const index = static_cast<std::int32_t>(zoneIndexNamed(*map, zone_name));
    for (SpawnZone& spawn : map->spawn_zones) {
        if (spawn.zone_index == index) spawn.zone_index = k_spawn_zone_unlinked;
    }
}

TEST(ResolveCourseMapTest, AMissingStartLinkIsReported) {
    GameMap map = tutorialMap();
    unlinkSpawnZonesOf(&map, k_start_zone_name);
    EXPECT_EQ(resolveCourseMap(map).problems,
              std::vector<std::string>{"no spawn zone linked to " + quoted(k_start_zone_name)});
}

TEST(ResolveCourseMapTest, AMissingBossLinkIsReported) {
    GameMap map = tutorialMap();
    unlinkSpawnZonesOf(&map, k_boss_zone_name);
    EXPECT_EQ(resolveCourseMap(map).problems,
              std::vector<std::string>{"no spawn zone linked to " + quoted(k_boss_zone_name)});
}

TEST(ResolveCourseMapTest, RespawnAfterIsTheFirstLinkedSpawnZoneInMapOrder) {
    auto const step = static_cast<std::size_t>(Phase::k_step);
    GameMap const& map = tutorialMap();
    SpawnZone extra;
    extra.footprint = map.zones[zoneIndexNamed(map, "step")].footprint;
    extra.zone_index = static_cast<std::int32_t>(zoneIndexNamed(map, "step"));

    GameMap appended = map;
    appended.spawn_zones.push_back(extra);
    CourseMap const after_append = resolveCourseMap(appended);
    ASSERT_TRUE(after_append.problems.empty());
    EXPECT_EQ(after_append.respawn_after[step], tutorialCourse().respawn_after[step]);

    GameMap prepended = map;
    prepended.spawn_zones.insert(prepended.spawn_zones.begin(), extra);
    CourseMap const after_prepend = resolveCourseMap(prepended);
    ASSERT_TRUE(after_prepend.problems.empty());
    EXPECT_EQ(after_prepend.respawn_after[step], std::optional<std::size_t>{0});
}

TEST(ResolveCourseMapTest, EveryTargetPhaseResolvesToTheZoneOfItsName) {
    CourseMap const& course = tutorialCourse();
    for (std::uint8_t i = 0; i < k_phase_count; ++i) {
        auto const name = targetZoneName(static_cast<Phase>(i));
        ASSERT_EQ(course.target_zone[i].has_value(), name.has_value()) << +i;
        if (name) EXPECT_EQ(tutorialMap().zones[*course.target_zone[i]].name, *name) << +i;
    }
}

// -- resolveCourseMap: the bowl zone ---------------------------------------------------------

TEST(ResolveCourseMapTest, TheBakedMapsBowlZoneIsNamedBowl) {
    EXPECT_EQ(tutorialMap().zones[tutorialCourse().bowl_zone].name, k_bowl_zone_name);
}

TEST(ResolveCourseMapTest, AMissingBowlZoneIsReported) {
    GameMap map = tutorialMap();
    map.zones[zoneIndexNamed(map, k_bowl_zone_name)].name = "renamed_away";
    EXPECT_EQ(resolveCourseMap(map).problems,
              std::vector<std::string>{"course zone " + quoted(k_bowl_zone_name) + " missing"});
}

TEST(ResolveCourseMapTest, ABowlWithoutASpanIsReported) {
    GameMap map = tutorialMap();
    map.zones[zoneIndexNamed(map, k_bowl_zone_name)].z_span.reset();
    EXPECT_EQ(
        resolveCourseMap(map).problems,
        std::vector<std::string>{"course zone " + quoted(k_bowl_zone_name) + " needs a z span"});
}

// -- resolveCourseMap: the finale zones -------------------------------------------------------

TEST(ResolveCourseMapTest, TheBakedMapsGlowZoneIsNamedCraterGlow) {
    EXPECT_EQ(tutorialMap().zones[tutorialCourse().glow_zone].name, k_crater_glow_zone_name);
}

TEST(ResolveCourseMapTest, AMissingCraterGlowZoneIsReported) {
    GameMap map = tutorialMap();
    map.zones[zoneIndexNamed(map, k_crater_glow_zone_name)].name = "renamed_away";
    EXPECT_EQ(
        resolveCourseMap(map).problems,
        std::vector<std::string>{"course zone " + quoted(k_crater_glow_zone_name) + " missing"});
}

TEST(ResolveCourseMapTest, ACraterGlowWithoutASpanIsReported) {
    GameMap map = tutorialMap();
    map.zones[zoneIndexNamed(map, k_crater_glow_zone_name)].z_span.reset();
    EXPECT_EQ(resolveCourseMap(map).problems,
              std::vector<std::string>{"course zone " + quoted(k_crater_glow_zone_name) +
                                       " needs a z span"});
}

TEST(ResolveCourseMapTest, TheBotRingIsReportedBeforeTheCraterGlow) {
    GameMap map = tutorialMap();
    map.zones[zoneIndexNamed(map, k_crater_glow_zone_name)].name = "renamed_away_1";
    map.zones[zoneIndexNamed(map, k_bot_ring_zone_name)].name = "renamed_away_2";
    EXPECT_EQ(
        resolveCourseMap(map).problems,
        (std::vector<std::string>{"course zone " + quoted(k_bot_ring_zone_name) + " missing",
                                  "course zone " + quoted(k_crater_glow_zone_name) + " missing"}));
}

TEST(ResolveCourseMapTest, MissingTunnelAndVolcanoTargetsAreReportedInPhaseOrder) {
    GameMap map = tutorialMap();
    map.zones[zoneIndexNamed(map, "volcano_bottom")].name = "renamed_away_1";
    map.zones[zoneIndexNamed(map, "tunnel_entrance")].name = "renamed_away_2";
    EXPECT_EQ(resolveCourseMap(map).problems,
              (std::vector<std::string>{"course zone " + quoted("tunnel_entrance") + " missing",
                                        "course zone " + quoted("volcano_bottom") + " missing"}));
}

TEST(ResolveCourseMapTest, ValleyIsReportedBeforeBowl) {
    GameMap map = tutorialMap();
    map.zones[zoneIndexNamed(map, k_bowl_zone_name)].name = "renamed_away_1";
    map.zones[zoneIndexNamed(map, k_valley_zone_name)].name = "renamed_away_2";
    EXPECT_EQ(resolveCourseMap(map).problems,
              (std::vector<std::string>{"course zone " + quoted(k_valley_zone_name) + " missing",
                                        "course zone " + quoted(k_bowl_zone_name) + " missing"}));
}

TEST(ResolveCourseMapTest, TheBakedMapsPipeHoleZoneIsNamedPipeHole) {
    EXPECT_EQ(tutorialMap().zones[tutorialCourse().pipe_hole_zone].name, k_pipe_hole_zone_name);
}

TEST(ResolveCourseMapTest, AMissingPipeHoleZoneIsReported) {
    GameMap map = tutorialMap();
    map.zones[zoneIndexNamed(map, k_pipe_hole_zone_name)].name = "renamed_away";
    EXPECT_EQ(
        resolveCourseMap(map).problems,
        std::vector<std::string>{"course zone " + quoted(k_pipe_hole_zone_name) + " missing"});
}

TEST(ResolveCourseMapTest, APipeHoleWithoutASpanIsReported) {
    GameMap map = tutorialMap();
    map.zones[zoneIndexNamed(map, k_pipe_hole_zone_name)].z_span.reset();
    EXPECT_EQ(resolveCourseMap(map).problems,
              std::vector<std::string>{"course zone " + quoted(k_pipe_hole_zone_name) +
                                       " needs a z span"});
}

TEST(ResolveCourseMapTest, ThePipeHoleIsTheLastRequiredName) {
    GameMap map = tutorialMap();
    map.zones[zoneIndexNamed(map, k_pipe_hole_zone_name)].name = "renamed_away_1";
    map.zones[zoneIndexNamed(map, k_deep_stand_zone_name)].name = "renamed_away_2";
    EXPECT_EQ(
        resolveCourseMap(map).problems,
        (std::vector<std::string>{"course zone " + quoted(k_deep_stand_zone_name) + " missing",
                                  "course zone " + quoted(k_pipe_hole_zone_name) + " missing"}));
}

// -- resolveCourseMap: the lit signs -----------------------------------------------------------

TEST(ResolveCourseMapTest, AMapWithoutTheLetterCReportsThatSignMissing) {
    GameMap map = tutorialMap();
    for (MapSign& sign : map.signs) {
        if (sign.content.source == SignSource::k_text && sign.content.text == "C") {
            sign.content.text = "renamed away";
        }
    }
    CourseMap const course = resolveCourseMap(map);
    EXPECT_EQ(course.problems, std::vector<std::string>{"sign " + quoted("C") + " missing"});
    EXPECT_FALSE(course.lit_sign[static_cast<std::size_t>(Phase::k_leg_c)].has_value());
}

TEST(ResolveCourseMapTest, ASignTextSharedByTwoRowsIsReportedOnce) {
    GameMap map = tutorialMap();
    std::string_view const shared = step(Phase::k_pipe).sign;
    ASSERT_EQ(step(Phase::k_armory).sign, shared) << "test premise: two rows share a sign";
    for (MapSign& sign : map.signs) {
        if (sign.content.source == SignSource::k_text && sign.content.text == shared) {
            sign.content.text = "renamed away";
        }
    }
    EXPECT_EQ(resolveCourseMap(map).problems,
              std::vector<std::string>{"sign " + quoted(shared) + " missing"});
}

TEST(ResolveCourseMapTest, LitSignIndexesTheFirstTextSignOfTheRowsText) {
    CourseMap const& course = tutorialCourse();
    for (std::uint8_t i = 0; i < k_phase_count; ++i) {
        std::string_view const text = step(static_cast<Phase>(i)).sign;
        if (text.empty()) {
            EXPECT_FALSE(course.lit_sign[i].has_value()) << +i;
            continue;
        }
        ASSERT_TRUE(course.lit_sign[i].has_value()) << +i;
        for (std::size_t s = 0; s <= *course.lit_sign[i]; ++s) {
            MapSign const& sign = tutorialMap().signs[s];
            bool const matches =
                sign.content.source == SignSource::k_text && sign.content.text == text;
            EXPECT_EQ(matches, s == *course.lit_sign[i]) << +i << " sign " << s;
        }
    }
    MapSign const& c =
        tutorialMap().signs[*course.lit_sign[static_cast<std::size_t>(Phase::k_leg_c)]];
    EXPECT_EQ(c.content.source, SignSource::k_text);
    EXPECT_EQ(c.content.text, "C");
}

// -- techniqueUsed: one rule per technique, on hand-built states ------------------------------

constexpr std::uint64_t k_ego_id = 0;
constexpr std::uint64_t k_other_id = 7;

PlayerState techniqueEgo() {
    PlayerState ego = freshAgent();
    ego.spawn.agent_id = k_ego_id;
    return ego;
}

bool usedWith(CompletionRule rule, PlayerState const& ego,
              std::span<DamageEvent const> damage = {}) {
    return techniqueUsed(rule, std::nullopt, ego, damage, {}, k_step_now);
}

TEST(TechniqueUsedTest, WallRideIsTheEgosSkiLock) {
    PlayerState ego = techniqueEgo();
    ego.live.body.ski_locked = true;
    EXPECT_TRUE(usedWith(CompletionRule::k_in_zone_after_wall_ride, ego));
    ego.live.body.ski_locked = false;
    EXPECT_FALSE(usedWith(CompletionRule::k_in_zone_after_wall_ride, ego));
}

DamageEvent blastEvent(std::uint64_t owner, std::uint64_t target, DamageSource source) {
    DamageEvent e;
    e.source_owner = owner;
    e.target_agent = target;
    e.amount = 1;
    e.source = source;
    return e;
}

TEST(TechniqueUsedTest, ASelfExplosionIsABlastJump) {
    std::array<DamageEvent, 1> const damage = {
        blastEvent(k_ego_id, k_ego_id, DamageSource::k_explosion)};
    EXPECT_TRUE(usedWith(CompletionRule::k_in_zone_after_blast_jump, techniqueEgo(), damage));
}

TEST(TechniqueUsedTest, OtherBlastsAndOtherSelfSourcesAreNoBlastJump) {
    std::vector<DamageEvent> const not_blast_jumps = {
        blastEvent(k_other_id, k_ego_id, DamageSource::k_explosion),
        blastEvent(k_ego_id, k_other_id, DamageSource::k_explosion),
        blastEvent(k_ego_id, k_ego_id, DamageSource::k_projectile),
        blastEvent(k_ego_id, k_ego_id, DamageSource::k_environment)};
    for (DamageEvent const& e : not_blast_jumps) {
        std::array<DamageEvent, 1> const damage = {e};
        EXPECT_FALSE(usedWith(CompletionRule::k_in_zone_after_blast_jump, techniqueEgo(), damage))
            << e.source_owner << "->" << e.target_agent << " source " << static_cast<int>(e.source);
    }
    EXPECT_FALSE(usedWith(CompletionRule::k_in_zone_after_blast_jump, techniqueEgo()));
}

// A rubber patch spawned one tick before k_step_now: active (rubberPatchActive).
RubberPatch activePatch() {
    RubberPatch patch;
    patch.center = Vec3Point<ExactLength>{exactLengthFromMm(10000), exactLengthFromMm(20000),
                                          exactLengthFromMm(1000)};
    patch.source_weapon = weapon::WeaponType::k_grenade_impact_rubber;
    patch.spawn_tick = tickFromNanos(0);
    return patch;
}

// Feet `dx_mm` east of the patch centre, vertical speed `vz_mm_s`.
PlayerState egoBesidePatch(RubberPatch const& patch, std::int64_t dx_mm, std::int64_t vz_mm_s) {
    PlayerState ego = techniqueEgo();
    ego.live.body.position = patch.center;
    ego.live.body.position.x = patch.center.x + exactLengthFromMm(dx_mm);
    ego.live.body.velocity = Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), vz_mm_s * (mm / s)};
    return ego;
}

// -(k_rubber_min_bounce_speed + 1 m/s), mm/s.
std::int64_t fallingFastMmS() {
    return -std::llround((k_rubber_min_bounce_speed + 1.0 * m / s).numerical_value_in(mm / s));
}

bool bounced(std::optional<PlayerState> const& prev, PlayerState const& ego,
             std::span<RubberPatch const> patches, TickPoint now = k_step_now) {
    return techniqueUsed(CompletionRule::k_in_zone_after_rubber_bounce, prev, ego, {}, patches,
                         now);
}

TEST(TechniqueUsedTest, AFastFallTurnedIntoARiseOnAnActivePatchIsARubberBounce) {
    std::array<RubberPatch, 1> const patches = {activePatch()};
    PlayerState const prev = egoBesidePatch(patches[0], 0, fallingFastMmS());
    EXPECT_TRUE(bounced(prev, egoBesidePatch(patches[0], 0, 1000), patches));
}

TEST(TechniqueUsedTest, NoPreviousStateIsNoRubberBounce) {
    std::array<RubberPatch, 1> const patches = {activePatch()};
    EXPECT_FALSE(bounced(std::nullopt, egoBesidePatch(patches[0], 0, 1000), patches));
}

TEST(TechniqueUsedTest, AFallSlowerThanTheMinimumBounceSpeedIsNoRubberBounce) {
    std::array<RubberPatch, 1> const patches = {activePatch()};
    std::int64_t const slow =
        -std::llround(k_rubber_min_bounce_speed.numerical_value_in(mm / s)) + 1;
    EXPECT_FALSE(
        bounced(egoBesidePatch(patches[0], 0, slow), egoBesidePatch(patches[0], 0, 1000), patches));
}

TEST(TechniqueUsedTest, AnEgoNotRisingIsNoRubberBounce) {
    std::array<RubberPatch, 1> const patches = {activePatch()};
    PlayerState const prev = egoBesidePatch(patches[0], 0, fallingFastMmS());
    EXPECT_FALSE(bounced(prev, egoBesidePatch(patches[0], 0, 0), patches));
    EXPECT_FALSE(bounced(prev, egoBesidePatch(patches[0], 0, -1000), patches));
}

TEST(TechniqueUsedTest, TheTouchBandEndsAtTheRadiusPlusTheMargin) {
    std::array<RubberPatch, 1> const patches = {activePatch()};
    double const band_mm =
        rubberPatchRadius(patches[0]).numerical_value_in(mm) + k_rubber_touch_margin_mm;
    auto const inside = static_cast<std::int64_t>(std::floor(band_mm));
    PlayerState const prev = egoBesidePatch(patches[0], inside, fallingFastMmS());
    EXPECT_TRUE(bounced(prev, egoBesidePatch(patches[0], inside, 1000), patches));
    EXPECT_FALSE(bounced(prev, egoBesidePatch(patches[0], inside + 1, 1000), patches));
}

TEST(TechniqueUsedTest, AnInactivePatchOrNoPatchIsNoRubberBounce) {
    RubberPatch const patch = activePatch();
    PlayerState const prev = egoBesidePatch(patch, 0, fallingFastMmS());
    PlayerState const ego = egoBesidePatch(patch, 0, 1000);
    std::array<RubberPatch, 1> const patches = {patch};
    EXPECT_FALSE(bounced(prev, ego, patches, patch.spawn_tick)) << "spawned this tick";
    EXPECT_FALSE(bounced(prev, ego, patches, patch.spawn_tick + k_rubber_patch_lifetime_ns))
        << "past its lifetime";
    EXPECT_FALSE(bounced(prev, ego, {}));
}

TEST(TechniqueUsedTest, AGrappleCountsOnlyWhileAttached) {
    PlayerState ego = techniqueEgo();
    for (GrapplePhase const phase : {GrapplePhase::k_idle, GrapplePhase::k_flying,
                                     GrapplePhase::k_attached, GrapplePhase::k_retracting}) {
        ego.live.grapple.phase = phase;
        EXPECT_EQ(usedWith(CompletionRule::k_in_zone_after_grapple, ego),
                  phase == GrapplePhase::k_attached)
            << static_cast<int>(phase);
    }
}

// The ego with `overcharge_ms` of overcharge left.
PlayerState egoWithOvercharge(std::int64_t overcharge_ms) {
    PlayerState ego = techniqueEgo();
    ego.live.vitals.overcharge_remaining_ns = overcharge_ms * 1'000'000 * ns;
    return ego;
}

bool dashed(std::optional<PlayerState> const& prev, PlayerState const& ego,
            std::span<DamageEvent const> damage = {}) {
    return techniqueUsed(CompletionRule::k_in_zone_after_dash, prev, ego, damage, {}, k_step_now);
}

TEST(TechniqueUsedTest, ARiseInOverchargeWithoutDamageOnTheEgoIsADash) {
    EXPECT_TRUE(dashed(egoWithOvercharge(0), egoWithOvercharge(500)));
    EXPECT_TRUE(dashed(egoWithOvercharge(100), egoWithOvercharge(500)));
}

TEST(TechniqueUsedTest, NoPreviousStateIsNoDash) {
    EXPECT_FALSE(dashed(std::nullopt, egoWithOvercharge(500)));
}

TEST(TechniqueUsedTest, OverchargeEqualOrLowerIsNoDash) {
    EXPECT_FALSE(dashed(egoWithOvercharge(500), egoWithOvercharge(500)));
    EXPECT_FALSE(dashed(egoWithOvercharge(0), egoWithOvercharge(0)));
    EXPECT_FALSE(dashed(egoWithOvercharge(500), egoWithOvercharge(400)));
}

TEST(TechniqueUsedTest, ARiseWithDamageOnTheEgoIsNoDash) {
    std::array<DamageEvent, 1> const damage = {
        blastEvent(k_other_id, k_ego_id, DamageSource::k_projectile)};
    EXPECT_FALSE(dashed(egoWithOvercharge(0), egoWithOvercharge(500), damage));
}

TEST(TechniqueUsedTest, ARiseWithDamageOnlyOnAnotherAgentIsADash) {
    std::array<DamageEvent, 1> const damage = {
        blastEvent(k_ego_id, k_other_id, DamageSource::k_projectile)};
    EXPECT_TRUE(dashed(egoWithOvercharge(0), egoWithOvercharge(500), damage));
}

TEST(TechniqueUsedTest, ANonTechniqueRuleIsNeverUsedWhateverTheInputs) {
    std::array<RubberPatch, 1> const patches = {activePatch()};
    PlayerState const prev = egoBesidePatch(patches[0], 0, fallingFastMmS());
    PlayerState ego = egoBesidePatch(patches[0], 0, 1000);
    ego.live.body.ski_locked = true;
    ego.live.grapple.phase = GrapplePhase::k_attached;
    std::array<DamageEvent, 1> const damage = {
        blastEvent(k_ego_id, k_ego_id, DamageSource::k_explosion)};
    EXPECT_FALSE(techniqueUsed(CompletionRule::k_in_zone, prev, ego, damage, patches, k_step_now));
}

// -- nextTechniqueLatch: every input combination ---------------------------------------------

TEST(NextTechniqueLatchTest, UseWinsThenGroundOutsideClearsElseItHolds) {
    for (bool const latch : {false, true}) {
        for (bool const used : {false, true}) {
            for (bool const ground_outside : {false, true}) {
                bool const expected = used || (!ground_outside && latch);
                EXPECT_EQ(nextTechniqueLatch(latch, used, ground_outside), expected)
                    << latch << used << ground_outside;
            }
        }
    }
}

MapZone const& targetZone(Phase phase) {
    return tutorialMap().zones[*tutorialCourse().target_zone[static_cast<std::size_t>(phase)]];
}

std::vector<DeployableState> blockerGroup(std::size_t group) {
    MapZone const& zone = tutorialMap().zones[tutorialCourse().blocker_zone[group]];
    return blockerDeployables(group, planShapeAabbMm(zone.footprint, tutorialMap().region_points),
                              *zone.z_span);
}

double nearFaceMm(std::vector<DeployableState> const& blocks) {
    double near_mm = 1e300;
    for (DeployableState const& d : blocks) {
        near_mm = std::min(near_mm, static_cast<double>(toMillimeters(d.live.center.x)) -
                                        static_cast<double>(toMillimeters(d.spawn.half_extents.x)));
    }
    return near_mm;
}

double gapZoneWestEdgeMm() {
    return planShapeAabbMm(targetZone(Phase::k_gap).footprint, tutorialMap().region_points)
        .min_x_mm;
}

PlayerState makeEgo(double x_mm, double z_mm) {
    PlayerState state = freshAgent();
    state.spawn.suit_type = suit::SuitType::k_light;
    state.live.body.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)), 0 * mm,
                                                      exactLengthFromMm(std::llround(z_mm))};
    state.live.body.prev_position = state.live.body.position;
    state.live.vitals.energy = suit::describe(suit::SuitType::k_light).energy;
    return state;
}

double xMm(PlayerState const& s) {
    return static_cast<double>(toMillimeters(s.live.body.position.x));
}
double zMm(PlayerState const& s) {
    return static_cast<double>(toMillimeters(s.live.body.position.z));
}

PlayerState stepEgo(PlayerState const& s, PlayerInputState const& input) {
    return step(s, input, k_step_now, tutorialMap()).state;
}

// (a) A ski-only run from the house roof, 2 m before the house's own east edge (x -32 m,
// z 24.1 m) reaches the strip's last rise (x >= 16 m), at least once lands grounded down in the
// valley (x >= 18 m, z < 6 m), and never reaches the gap zone's west edge -- the k_gap task's
// own completion zone on the East building's west balcony (a run may ski on east along the
// canyon floor below it) -- because skiing alone cannot clear the valley. (The run keeps bouncing
// rather than coming to rest, so this checks the invariant over the whole run rather than the state
// at one arbitrary cutoff tick.)
TEST(TutorialCourseSimTest, SkiOnlyFromTheRoofNeverReachesTheGapZone) {
    double const gap_west_mm = gapZoneWestEdgeMm();
    double const gap_bottom_mm = targetZone(Phase::k_gap).z_span.value_or(ZSpanMm{}).min_mm;
    PlayerState state = makeEgo(-32000.0, 24100.0);
    bool reached_lip = false;
    bool landed_in_valley = false;
    for (int t = 0; t < 2000; ++t) {
        PlayerInputState input;
        input.controls.move_right = true;
        input.controls.ski_held = true;
        state = stepEgo(state, input);
        if (xMm(state) >= 16000.0) reached_lip = true;
        if (state.live.body.grounded && xMm(state) >= 18000.0 && zMm(state) < 6000.0) {
            landed_in_valley = true;
        }
        ASSERT_TRUE(xMm(state) < gap_west_mm || zMm(state) < gap_bottom_mm)
            << "ski-only run reached the gap zone at tick " << t << ", x=" << xMm(state);
    }
    EXPECT_TRUE(reached_lip) << "never reached the strip's last rise (x >= 16 m)";
    EXPECT_TRUE(landed_in_valley) << "never grounded down in the valley";
}

// (b) Ski down from the house roof, hold jet from x >= 6 m on: grounded on the East building's
// west balcony or beyond (x in [58 m, 168 m), z >= 6 m) within 15 s (1500 ticks).
TEST(TutorialCourseSimTest, SkiPlusJetFromTheStripClearsTheValleyWithinFifteenSeconds) {
    PlayerState state = makeEgo(-32000.0, 24100.0);
    bool landed_far_side = false;
    for (int t = 0; t < 1500 && !landed_far_side; ++t) {
        PlayerInputState input;
        input.controls.move_right = true;
        input.controls.ski_held = true;
        if (xMm(state) >= 6000.0) {
            input.controls.jet_held = true;
            input.controls.thrust_z = 1;
        }
        state = stepEgo(state, input);
        if (state.live.body.grounded && xMm(state) >= 58000.0 && xMm(state) < 168000.0 &&
            zMm(state) >= 6000.0) {
            landed_far_side = true;
        }
    }
    EXPECT_TRUE(landed_far_side) << "never landed grounded on the building side within 15 s; ended "
                                 << "at x=" << xMm(state) << " z=" << zMm(state)
                                 << " grounded=" << state.live.body.grounded;
}

// (d) With every course block in the world, walking right along the west balcony from x 60 m never
// passes the first blocker group's near face; with the first group removed, the same walk never
// passes the second group's near face.
std::vector<DeployableState> deployablesWithIds(std::vector<DeployableState> chosen) {
    std::uint64_t next_id = 1;
    for (DeployableState& d : chosen) d.spawn.id = next_id++;
    return chosen;
}

TEST(TutorialCourseSimTest, WalkingRightStopsAtTheFirstBlock) {
    std::vector<DeployableState> course;
    for (std::size_t g = 0; g < k_blocker_group_count; ++g) {
        std::vector<DeployableState> const group = blockerGroup(g);
        course.insert(course.end(), group.begin(), group.end());
    }
    double const near_face_mm = nearFaceMm(blockerGroup(0));
    WorldState world;
    world.agents = {makeEgo(60000.0, 7000.0)};
    world.deployables = deployablesWithIds(course);

    for (int t = 0; t < 500; ++t) {
        WorldInput input;
        PlayerInputState ego_input;
        ego_input.controls.move_right = true;
        input.agent_inputs = {ego_input};
        world = stepWorld(world, input, tutorialMap());
        ASSERT_FALSE(world.agents.empty()) << "ego died/despawned unexpectedly at tick " << t;
        EXPECT_LE(xMm(world.agents[0]), near_face_mm)
            << "walked past the first block's near face at tick " << t;
    }
}

TEST(TutorialCourseSimTest, WithoutTheFirstGroupWalkingRightStopsAtTheSecondBlock) {
    std::vector<DeployableState> const only_second = blockerGroup(1);
    double const near_face_mm = nearFaceMm(only_second);
    WorldState world;
    world.agents = {makeEgo(60000.0, 7000.0)};
    world.deployables = deployablesWithIds(only_second);

    for (int t = 0; t < 500; ++t) {
        WorldInput input;
        PlayerInputState ego_input;
        ego_input.controls.move_right = true;
        input.agent_inputs = {ego_input};
        world = stepWorld(world, input, tutorialMap());
        ASSERT_FALSE(world.agents.empty()) << "ego died/despawned unexpectedly at tick " << t;
        EXPECT_LE(xMm(world.agents[0]), near_face_mm)
            << "walked past the second block's near face at tick " << t;
    }
}

// -- Finding 6 add-on: bossLoadout()'s grenade spec actually reaches a thrown projectile --------
// (tutorial/boss.hpp's bossInput only decides WHEN to throw -- world_step.cpp's arm-launch
// path is what reads AgentSpawn::arm_weapon, so this is the integration check that the sticky/
// kinetic throwable bossLoadout() carries survives spawn (rules/spawn_state.cpp's
// state.spawn.arm_weapon = armWeapon(loadout)) through to the spawned ProjectileState.)
TEST(TutorialCourseSimTest, BossLoadoutGrenadeSpawnsAStickyKineticThrownProjectile) {
    WorldState world;
    PlayerState boss = makeEgo(0.0, 20000.0);
    boss.spawn.arm_weapon = armWeapon(bossLoadout());
    world.agents = {boss};

    bool found = false;
    for (int t = 0; t < 60 && !found; ++t) {
        WorldInput input;
        PlayerInputState in;
        in.intents.throw_held = (t == 0);
        input.agent_inputs = {in};
        world = stepWorld(world, input, tutorialMap());
        for (ProjectileState const& p : world.projectiles) {
            if (projectileBody(p) == weapon::ProjectileType::k_grenade) {
                EXPECT_EQ(projectileBehavior(p), weapon::ImpactBehavior::k_sticky);
                EXPECT_EQ(projectilePayload(p), weapon::PayloadType::k_impulse);
                found = true;
            }
        }
    }
    EXPECT_TRUE(found) << "the boss's grenade spec never produced a thrown projectile";
}

// -- pickableZoneOwners: which course anchors the map screen may pick ----------------------------

bool hasLinkedSpawnZone(GameMap const& map, std::size_t zone) {
    return std::ranges::any_of(map.spawn_zones, [zone](SpawnZone const& s) {
        return s.zone_index == static_cast<std::int32_t>(zone);
    });
}

// zones: 0 course, owner 0, two linked spawn zones (0, 1); 1 course, owner 2, unlinked; 2 capture,
// owner 3, linked by spawn zone 2; 3 course, owner 1, linked by spawn zone 3. Spawn zone 4 is
// unlinked.
GameMap pickableFixtureMap() {
    GameMap map;
    auto zone = [&map](MapZoneKind kind, std::uint8_t owner, std::string name) {
        MapZone z;
        z.kind = kind;
        z.owner_team = owner;
        z.name = std::move(name);
        map.zones.push_back(z);
    };
    zone(MapZoneKind::k_course, 0, "linked_twice");
    zone(MapZoneKind::k_course, 2, "unlinked");
    zone(MapZoneKind::k_capture, 3, "capture");
    zone(MapZoneKind::k_course, 1, "linked_once");
    for (std::int32_t const link : {0, 0, 2, 3, k_spawn_zone_unlinked}) {
        SpawnZone s;
        s.zone_index = link;
        map.spawn_zones.push_back(s);
    }
    return map;
}

TEST(PickableZoneOwnersTest, AnEmptySetClosesLinkedCourseZonesOnly) {
    GameMap const map = pickableFixtureMap();
    EXPECT_EQ(pickableZoneOwners(map, {}),
              (std::vector<std::uint8_t>{k_zone_closed, 2, 3, k_zone_closed}));
}

TEST(PickableZoneOwnersTest, OneOfTwoSpawnZonesLinkedToAZoneOpensIt) {
    GameMap const map = pickableFixtureMap();
    for (std::size_t const picked : {std::size_t{0}, std::size_t{1}}) {
        std::array<std::size_t, 1> const set{picked};
        EXPECT_EQ(pickableZoneOwners(map, set), (std::vector<std::uint8_t>{0, 2, 3, k_zone_closed}))
            << picked;
    }
    std::array<std::size_t, 1> const once{3};
    EXPECT_EQ(pickableZoneOwners(map, once), (std::vector<std::uint8_t>{k_zone_closed, 2, 3, 1}));
}

TEST(PickableZoneOwnersTest, OutOfRangeAndUnlinkedIndicesAreIgnored) {
    GameMap const map = pickableFixtureMap();
    std::array<std::size_t, 3> const set{4, 99, 2};
    EXPECT_EQ(pickableZoneOwners(map, set), pickableZoneOwners(map, {}));
}

TEST(PickableZoneOwnersTest, OnTheBakedMapAnEmptySetClosesEveryLinkedCourseZone) {
    GameMap const& map = tutorialMap();
    std::vector<std::uint8_t> const owners = pickableZoneOwners(map, {});
    ASSERT_EQ(owners.size(), map.zones.size());
    for (std::size_t z = 0; z < map.zones.size(); ++z) {
        bool const closes =
            map.zones[z].kind == MapZoneKind::k_course && hasLinkedSpawnZone(map, z);
        EXPECT_EQ(owners[z], closes ? k_zone_closed : map.zones[z].owner_team) << map.zones[z].name;
    }
}

TEST(PickableZoneOwnersTest, OnTheBakedMapPillarAsSpawnZoneOpensPillarAOnly) {
    GameMap const& map = tutorialMap();
    std::optional<std::size_t> const spawn =
        tutorialCourse().respawn_after[static_cast<std::size_t>(Phase::k_leg_a)];
    ASSERT_TRUE(spawn.has_value());
    std::array<std::size_t, 1> const set{*spawn};
    std::vector<std::uint8_t> const closed = pickableZoneOwners(map, {});
    std::vector<std::uint8_t> const owners = pickableZoneOwners(map, set);
    ASSERT_EQ(owners.size(), map.zones.size());
    std::size_t const pillar_a = zoneIndexNamed(map, "pillar_a");
    for (std::size_t z = 0; z < map.zones.size(); ++z) {
        if (z == pillar_a) {
            EXPECT_EQ(owners[z], map.zones[z].owner_team);
            EXPECT_NE(owners[z], k_zone_closed);
        } else {
            EXPECT_EQ(owners[z], closed[z]) << map.zones[z].name;
        }
    }
}

// Step::pickable: completing the row makes its target zone's linked spawn zone pickable, so every
// pickable row needs both on the baked map; the map step itself picks among them.
TEST(PickableRowsTest, EveryPickableRowHasATargetZoneWithALinkedSpawnZone) {
    std::size_t pickable_rows = 0;
    for (std::size_t i = 0; i < k_phase_count; ++i) {
        Phase const p = static_cast<Phase>(i);
        if (!step(p).pickable) continue;
        ++pickable_rows;
        std::optional<std::string_view> const name = targetZoneName(p);
        ASSERT_TRUE(name.has_value()) << i;
        EXPECT_TRUE(hasLinkedSpawnZone(tutorialMap(), zoneIndexNamed(tutorialMap(), *name))) << i;
        EXPECT_TRUE(tutorialCourse().respawn_after[i].has_value()) << i;
    }
    EXPECT_GT(pickable_rows, 0U);
}

// -- booths / boothZoneName / boothEquip / suitSwapWeapons ----------------------------------------

using Set = std::array<weapon::WeaponType, k_inventory_slot_count>;
using W = weapon::WeaponType;

constexpr auto slotIndex(InventorySlot s) { return static_cast<std::uint8_t>(s); }

// boothEquip's documented slot per weapon::category.
std::uint8_t boothSlotFor(W w) {
    switch (weapon::category(w)) {
        case weapon::WeaponCategoryType::k_side_arm:
            return slotIndex(InventorySlot::k_weapon_1);
        case weapon::WeaponCategoryType::k_small:
            return slotIndex(InventorySlot::k_weapon_2);
        case weapon::WeaponCategoryType::k_medium:
            return slotIndex(InventorySlot::k_weapon_3);
        case weapon::WeaponCategoryType::k_large:
            return slotIndex(InventorySlot::k_weapon_4);
        case weapon::WeaponCategoryType::k_melee:
            return slotIndex(InventorySlot::k_melee);
        default:
            return slotIndex(InventorySlot::k_arm);
    }
}

constexpr std::array<suit::SuitType, 3> k_suits_lmh = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

// Melee and a pistol in hand: valid on every suit.
constexpr Set k_base_set = {W::k_sword, W::k_pistol, W::k_none, W::k_none, W::k_none, W::k_none};
constexpr std::uint8_t k_base_slot = 1;

Booth weaponBooth(W w) { return Booth{.kind = BoothKind::k_weapon, .weapon = w}; }
Booth suitBooth(suit::SuitType s) { return Booth{.kind = BoothKind::k_suit, .suit = s}; }

TEST(BoothsTest, OnePerWeaponExceptNoneAndFlagInWeaponOrderThenArmoursThenSmallArmWeapons) {
    std::vector<std::pair<BoothKind, int>> expected;
    for (std::size_t i = 0; i < toUnderlying(W::k_count); ++i) {
        auto const w = static_cast<W>(i);
        if (w == W::k_none || w == W::k_flag_throw) continue;
        expected.emplace_back(BoothKind::k_weapon, static_cast<int>(i));
    }
    for (suit::SuitType const s : k_suits_lmh) {
        expected.emplace_back(BoothKind::k_suit, static_cast<int>(s));
    }
    for (std::size_t i = 0; i < toUnderlying(W::k_count); ++i) {
        auto const w = static_cast<W>(i);
        if (w == W::k_none || weapon::category(w) != weapon::WeaponCategoryType::k_small) continue;
        expected.emplace_back(BoothKind::k_arm_weapon, static_cast<int>(i));
    }
    std::vector<std::pair<BoothKind, int>> actual;
    for (Booth const& b : booths()) {
        actual.emplace_back(b.kind, b.kind != BoothKind::k_suit ? static_cast<int>(b.weapon)
                                                                : static_cast<int>(b.suit));
    }
    EXPECT_EQ(actual, expected);
}

TEST(BoothZoneNameTest, NamesThePistolAndTheMediumArmourAsDocumented) {
    EXPECT_EQ(boothZoneName(weaponBooth(W::k_pistol)), "booth_pistol");
    EXPECT_EQ(boothZoneName(suitBooth(suit::SuitType::k_medium)), "booth_suit_medium");
}

TEST(BoothZoneNameTest, EveryBoothFollowsThePrefixRuleAndNamesAreUnique) {
    std::vector<std::string> names;
    for (Booth const& b : booths()) {
        std::string const expected =
            b.kind == BoothKind::k_weapon       ? "booth_" + std::string(weapon::name(b.weapon))
            : b.kind == BoothKind::k_arm_weapon ? "booth_arm_" + std::string(weapon::name(b.weapon))
                                                : "booth_suit_" + std::string(suit::name(b.suit));
        EXPECT_EQ(boothZoneName(b), expected);
        names.push_back(boothZoneName(b));
    }
    std::sort(names.begin(), names.end());
    EXPECT_EQ(std::adjacent_find(names.begin(), names.end()), names.end());
}

TEST(BoothEquipTest, AWeaponInASuitThatCarriesItGoesToItsCategorySlotAndIsEquipped) {
    std::size_t applied = 0;
    for (Booth const& b : booths()) {
        if (b.kind != BoothKind::k_weapon) continue;
        std::uint8_t const slot = boothSlotFor(b.weapon);
        for (suit::SuitType const s : k_suits_lmh) {
            Set expected = k_base_set;
            expected[slot] = b.weapon;
            if (!validateLoadout(Loadout{s, expected})) continue;
            BoothResult const r = boothEquip(b, s, k_base_set, k_base_slot);
            ++applied;
            EXPECT_EQ(r.refusal, BoothRefusal::k_none) << boothZoneName(b) << " " << +slot;
            EXPECT_EQ(r.weapons, expected) << boothZoneName(b);
            EXPECT_EQ(r.current_slot, slot == slotIndex(InventorySlot::k_arm) ? k_base_slot : slot)
                << boothZoneName(b);
            EXPECT_TRUE(validateLoadout(Loadout{s, r.weapons})) << boothZoneName(b);
        }
    }
    EXPECT_GT(applied, 0U);
}

TEST(BoothEquipTest, EveryBoothWeaponIsTakenBySomeSuitAndValidatesThere) {
    for (Booth const& b : booths()) {
        if (b.kind != BoothKind::k_weapon) continue;
        bool taken = false;
        for (suit::SuitType const s : k_suits_lmh) {
            BoothResult const r = boothEquip(b, s, k_base_set, k_base_slot);
            if (r.refusal != BoothRefusal::k_none) continue;
            taken = true;
            EXPECT_TRUE(validateLoadout(Loadout{s, r.weapons})) << boothZoneName(b);
        }
        EXPECT_TRUE(taken) << boothZoneName(b) << " is refused by every suit";
    }
}

TEST(BoothEquipTest, AMediumWeaponOnLightNeedsMediumAndLeavesTheSetUnchanged) {
    BoothResult const r =
        boothEquip(weaponBooth(W::k_chaingun_m), suit::SuitType::k_light, k_base_set, k_base_slot);
    EXPECT_EQ(r.refusal, BoothRefusal::k_needs_medium);
    EXPECT_EQ(r.weapons, k_base_set);
    EXPECT_EQ(r.current_slot, k_base_slot);
}

TEST(BoothEquipTest, ALargeWeaponOnLightOrMediumNeedsHeavy) {
    for (suit::SuitType const s : {suit::SuitType::k_light, suit::SuitType::k_medium}) {
        BoothResult const r = boothEquip(weaponBooth(W::k_mortar), s, k_base_set, k_base_slot);
        EXPECT_EQ(r.refusal, BoothRefusal::k_needs_heavy) << static_cast<int>(s);
        EXPECT_EQ(r.weapons, k_base_set) << static_cast<int>(s);
        EXPECT_EQ(r.current_slot, k_base_slot) << static_cast<int>(s);
    }
}

TEST(BoothEquipTest, TheProtectorNeedsHeavyOnLightAndMediumAndGoesToTheArmOnHeavy) {
    for (suit::SuitType const s : {suit::SuitType::k_light, suit::SuitType::k_medium}) {
        BoothResult const r = boothEquip(weaponBooth(W::k_protector), s, k_base_set, k_base_slot);
        EXPECT_EQ(r.refusal, BoothRefusal::k_needs_heavy) << static_cast<int>(s);
        EXPECT_EQ(r.weapons, k_base_set) << static_cast<int>(s);
    }
    BoothResult const heavy =
        boothEquip(weaponBooth(W::k_protector), suit::SuitType::k_heavy, k_base_set, k_base_slot);
    EXPECT_EQ(heavy.refusal, BoothRefusal::k_none);
    EXPECT_EQ(heavy.weapons[slotIndex(InventorySlot::k_arm)], W::k_protector);
    EXPECT_EQ(heavy.current_slot, k_base_slot);
}

TEST(BoothEquipTest, TakingTheWeaponAlreadyInItsSlotIsAppliedWithTheSetUnchanged) {
    BoothResult const r =
        boothEquip(weaponBooth(W::k_pistol), suit::SuitType::k_light, k_base_set, 0);
    EXPECT_EQ(r.refusal, BoothRefusal::k_none);
    EXPECT_EQ(r.weapons, k_base_set);
    EXPECT_EQ(r.current_slot, slotIndex(InventorySlot::k_weapon_1));
}

TEST(BoothEquipTest, MeleeBoothsFillTheMeleeSlot) {
    std::size_t melee_booths = 0;
    for (Booth const& b : booths()) {
        if (b.kind != BoothKind::k_weapon ||
            weapon::category(b.weapon) != weapon::WeaponCategoryType::k_melee) {
            continue;
        }
        ++melee_booths;
        BoothResult const r = boothEquip(b, suit::SuitType::k_light, k_base_set, k_base_slot);
        EXPECT_EQ(r.refusal, BoothRefusal::k_none) << boothZoneName(b);
        EXPECT_EQ(r.weapons[slotIndex(InventorySlot::k_melee)], b.weapon) << boothZoneName(b);
        EXPECT_EQ(r.current_slot, slotIndex(InventorySlot::k_melee)) << boothZoneName(b);
    }
    EXPECT_GT(melee_booths, 0U);
}

Booth armBooth(W w) { return Booth{.kind = BoothKind::k_arm_weapon, .weapon = w}; }

TEST(BoothEquipTest, AnArmWeaponBoothPutsItsWeaponInTheArmOnEverySuitAndKeepsTheSlot) {
    std::size_t arm_booths = 0;
    for (Booth const& b : booths()) {
        if (b.kind != BoothKind::k_arm_weapon) continue;
        ++arm_booths;
        for (suit::SuitType const s : k_suits_lmh) {
            BoothResult const r = boothEquip(b, s, k_base_set, k_base_slot);
            EXPECT_EQ(r.refusal, BoothRefusal::k_none)
                << boothZoneName(b) << " " << +toUnderlying(s);
            Set expected = k_base_set;
            expected[slotIndex(InventorySlot::k_arm)] = b.weapon;
            EXPECT_EQ(r.weapons, expected) << boothZoneName(b);
            EXPECT_EQ(r.current_slot, k_base_slot) << boothZoneName(b);
        }
    }
    EXPECT_GT(arm_booths, 0U);
}

TEST(BoothEquipTest, AnArmWeaponBoothReplacesAThrowableInTheArm) {
    Set start = k_base_set;
    start[slotIndex(InventorySlot::k_arm)] = W::k_grenade_impact_shock;
    BoothResult const r =
        boothEquip(armBooth(W::k_chaingun_s), suit::SuitType::k_light, start, k_base_slot);
    EXPECT_EQ(r.refusal, BoothRefusal::k_none);
    EXPECT_EQ(r.weapons[slotIndex(InventorySlot::k_arm)], W::k_chaingun_s);
    EXPECT_EQ(r.weapons[slotIndex(InventorySlot::k_weapon_2)],
              start[slotIndex(InventorySlot::k_weapon_2)]);
    EXPECT_EQ(r.current_slot, k_base_slot);
}

// Every weapon of `c`, in WeaponType order.
std::vector<W> weaponsOfCategory(weapon::WeaponCategoryType c) {
    std::vector<W> out;
    for (std::size_t i = 0; i < toUnderlying(W::k_count); ++i) {
        auto const w = static_cast<W>(i);
        if (w != W::k_none && weapon::category(w) == c) out.push_back(w);
    }
    return out;
}

std::size_t sideArmCount(Set const& set) {
    return static_cast<std::size_t>(std::count_if(set.begin(), set.end(), [](W w) {
        return w != W::k_none && weapon::category(w) == weapon::WeaponCategoryType::k_side_arm;
    }));
}

// A side-arm booth on a player holding `held` replaces position `slot` and equips it.
void expectSideArmBoothFills(suit::SuitType s, Set const& held, InventorySlot slot) {
    ASSERT_TRUE(validateLoadout(Loadout{s, held}));
    for (W const w : weaponsOfCategory(weapon::WeaponCategoryType::k_side_arm)) {
        Set expected = held;
        expected[slotIndex(slot)] = w;
        BoothResult const r = boothEquip(weaponBooth(w), s, held, 0);
        EXPECT_EQ(r.refusal, BoothRefusal::k_none) << weapon::name(w);
        EXPECT_EQ(r.weapons, expected) << weapon::name(w);
        EXPECT_EQ(r.current_slot, slotIndex(slot)) << weapon::name(w);
        EXPECT_TRUE(validateLoadout(Loadout{s, r.weapons})) << weapon::name(w);
        EXPECT_EQ(sideArmCount(r.weapons), 1U) << weapon::name(w);
    }
}

TEST(BoothEquipTest, ASideArmBoothReplacesASideArmInPositionOne) {
    constexpr Set k_held = {W::k_sword, W::k_pistol, W::k_chaingun_s,
                            W::k_none,  W::k_none,   W::k_none};
    for (suit::SuitType const s : k_suits_lmh) {
        expectSideArmBoothFills(s, k_held, InventorySlot::k_weapon_1);
    }
}

TEST(BoothEquipTest, ASideArmBoothReplacesASideArmInPositionTwoBehindASmallGun) {
    constexpr Set k_held = {W::k_sword, W::k_chaingun_s, W::k_pistol,
                            W::k_none,  W::k_none,       W::k_none};
    for (suit::SuitType const s : k_suits_lmh) {
        expectSideArmBoothFills(s, k_held, InventorySlot::k_weapon_2);
    }
}

TEST(BoothEquipTest, ASideArmBoothFindsTheSideArmInTheHigherPositions) {
    constexpr Set k_in_three = {W::k_sword,  W::k_chaingun_s, W::k_none,
                                W::k_pistol, W::k_none,       W::k_none};
    constexpr Set k_in_four = {W::k_sword, W::k_chaingun_s, W::k_none,
                               W::k_none,  W::k_pistol,     W::k_none};
    expectSideArmBoothFills(suit::SuitType::k_medium, k_in_three, InventorySlot::k_weapon_3);
    expectSideArmBoothFills(suit::SuitType::k_heavy, k_in_four, InventorySlot::k_weapon_4);
}

TEST(BoothEquipTest, ASideArmBoothWithNoSideArmHeldFillsPositionOne) {
    constexpr Set k_empty_one = {W::k_sword, W::k_none, W::k_chaingun_s,
                                 W::k_none,  W::k_none, W::k_none};
    constexpr Set k_small_in_one = {W::k_sword, W::k_chaingun_s, W::k_none,
                                    W::k_none,  W::k_none,       W::k_none};
    for (suit::SuitType const s : k_suits_lmh) {
        expectSideArmBoothFills(s, k_empty_one, InventorySlot::k_weapon_1);
        expectSideArmBoothFills(s, k_small_in_one, InventorySlot::k_weapon_1);
    }
}

// A small booth keeps its own position even when the side arm sits there: two small guns need the
// suit that carries them, and that suit loses the side arm.
TEST(BoothEquipTest, ASmallBoothOverASideArmInPositionTwoFollowsTheCapacityRule) {
    constexpr Set k_held = {W::k_sword, W::k_chaingun_s, W::k_pistol,
                            W::k_none,  W::k_none,       W::k_none};
    constexpr std::uint8_t k_slot = 1;
    BoothResult const light =
        boothEquip(weaponBooth(W::k_disc_launcher_s), suit::SuitType::k_light, k_held, k_slot);
    EXPECT_EQ(light.refusal, BoothRefusal::k_needs_medium);
    EXPECT_EQ(light.weapons, k_held);
    EXPECT_EQ(light.current_slot, k_slot);

    Set expected = k_held;
    expected[slotIndex(InventorySlot::k_weapon_2)] = W::k_disc_launcher_s;
    BoothResult const medium =
        boothEquip(weaponBooth(W::k_disc_launcher_s), suit::SuitType::k_medium, k_held, k_slot);
    EXPECT_EQ(medium.refusal, BoothRefusal::k_none);
    EXPECT_EQ(medium.weapons, expected);
    EXPECT_EQ(medium.current_slot, slotIndex(InventorySlot::k_weapon_2));
}

TEST(BoothEquipTest, MediumAndLargeBoothsKeepTheirPositionsWithASideArmInPositionTwo) {
    constexpr Set k_held = {W::k_sword, W::k_chaingun_s, W::k_pistol,
                            W::k_none,  W::k_none,       W::k_none};
    suit::SuitType const heavy = suit::SuitType::k_heavy;
    BoothResult const medium = boothEquip(weaponBooth(W::k_chaingun_m), heavy, k_held, 1);
    EXPECT_EQ(medium.refusal, BoothRefusal::k_none);
    EXPECT_EQ(medium.weapons[slotIndex(InventorySlot::k_weapon_3)], W::k_chaingun_m);
    EXPECT_EQ(medium.weapons[slotIndex(InventorySlot::k_weapon_2)], W::k_pistol);
    EXPECT_EQ(medium.current_slot, slotIndex(InventorySlot::k_weapon_3));

    BoothResult const large = boothEquip(weaponBooth(W::k_mortar), heavy, k_held, 1);
    EXPECT_EQ(large.refusal, BoothRefusal::k_none);
    EXPECT_EQ(large.weapons[slotIndex(InventorySlot::k_weapon_4)], W::k_mortar);
    EXPECT_EQ(large.weapons[slotIndex(InventorySlot::k_weapon_2)], W::k_pistol);
    EXPECT_EQ(large.current_slot, slotIndex(InventorySlot::k_weapon_4));
}

using PK = ui::TutorialPopupKind;

TEST(BoothPopupTest, ShockThrowablesAndTheShockBatonRaiseTheShockPopup) {
    for (W const w :
         {W::k_grenade_impact_shock, W::k_grenade_bouncy_shock, W::k_grenade_sticky_shock,
          W::k_mine_shock, W::k_ground_mine_shock, W::k_shock_baton}) {
        EXPECT_EQ(boothPopup(weaponBooth(w)), PK::k_shock_payload) << weapon::name(w);
    }
}

TEST(BoothPopupTest, ImpulseThrowablesRaiseTheImpulsePopup) {
    for (W const w : {W::k_grenade_impact_impulse, W::k_grenade_bouncy_impulse,
                      W::k_grenade_sticky_impulse, W::k_mine_impulse, W::k_ground_mine_impulse}) {
        EXPECT_EQ(boothPopup(weaponBooth(w)), PK::k_impulse_payload) << weapon::name(w);
    }
}

TEST(BoothPopupTest, ExplosiveAndRubberThrowablesRaiseNothing) {
    for (W const w :
         {W::k_grenade_impact_explosive, W::k_grenade_bouncy_rubber, W::k_grenade_sticky_explosive,
          W::k_mine_rubber, W::k_ground_mine_explosive, W::k_ground_mine_rubber}) {
        EXPECT_EQ(boothPopup(weaponBooth(w)), std::nullopt) << weapon::name(w);
    }
}

TEST(BoothPopupTest, TheProtectorAndTheMarkerRaiseTheirOwnPopups) {
    EXPECT_EQ(boothPopup(weaponBooth(W::k_protector)), PK::k_protector);
    EXPECT_EQ(boothPopup(weaponBooth(W::k_marker)), PK::k_marker);
}

TEST(BoothPopupTest, RailgunGrappleAndArmWeaponBoothsRaiseTheArmWeaponsPopup) {
    EXPECT_EQ(boothPopup(weaponBooth(W::k_railgun)), PK::k_arm_weapons);
    EXPECT_EQ(boothPopup(weaponBooth(W::k_grapple)), PK::k_arm_weapons);
    for (Booth const& b : booths()) {
        if (b.kind != BoothKind::k_arm_weapon) continue;
        EXPECT_EQ(boothPopup(b), PK::k_arm_weapons) << boothZoneName(b);
    }
}

TEST(BoothPopupTest, TheSameWeaponInItsSlotBoothRaisesNothing) {
    EXPECT_EQ(boothPopup(weaponBooth(W::k_chaingun_s)), std::nullopt);
}

TEST(BoothPopupTest, TheMeleeBladeAndEveryArmourRaiseNothing) {
    EXPECT_EQ(boothPopup(weaponBooth(W::k_sword)), std::nullopt);
    for (suit::SuitType const s : k_suits_lmh) {
        EXPECT_EQ(boothPopup(suitBooth(s)), std::nullopt) << +toUnderlying(s);
    }
}

TEST(BoothRaisesLaserPopupTest, ExactlyTheLargeWeaponBoothsRaiseTheTargetingLaser) {
    std::size_t large = 0;
    for (Booth const& b : booths()) {
        bool const expected = b.kind == BoothKind::k_weapon &&
                              weapon::category(b.weapon) == weapon::WeaponCategoryType::k_large;
        if (expected) ++large;
        EXPECT_EQ(boothRaisesLaserPopup(b), expected) << boothZoneName(b);
    }
    EXPECT_GT(large, 0U) << "test premise: the armory has a large-weapon booth";
    EXPECT_TRUE(boothRaisesLaserPopup(weaponBooth(W::k_boom_blaster)));
}

TEST(BoothRaisesLaserPopupTest, SuitAndArmWeaponBoothsNeverRaiseIt) {
    for (Booth const& b : booths()) {
        if (b.kind == BoothKind::k_weapon) continue;
        EXPECT_FALSE(boothRaisesLaserPopup(b)) << boothZoneName(b);
    }
}

// The documented rule, applied to every booth of the armory.
TEST(BoothPopupTest, EveryBoothFollowsTheDocumentedRule) {
    for (Booth const& b : booths()) {
        std::optional<PK> expected;
        if (b.kind != BoothKind::k_suit) {
            W const w = b.weapon;
            bool const throwable = weapon::isArmThrowable(w);
            bool const to_arm = b.kind == BoothKind::k_arm_weapon ||
                                weapon::category(w) == weapon::WeaponCategoryType::k_arm;
            ArmItem const item = armItemForWeapon(w);
            if (b.kind == BoothKind::k_weapon && w == W::k_boom_blaster) {
                expected = PK::k_boom_blaster;
            } else if (w == W::k_shock_baton ||
                       (throwable && weapon::payload(w) == weapon::PayloadType::k_shock)) {
                expected = PK::k_shock_payload;
            } else if (throwable && weapon::payload(w) == weapon::PayloadType::k_impulse) {
                expected = PK::k_impulse_payload;
            } else if (w == W::k_protector) {
                expected = PK::k_protector;
            } else if (w == W::k_marker) {
                expected = PK::k_marker;
            } else if (to_arm && (item == ArmItem::k_weapon || item == ArmItem::k_grapple)) {
                expected = PK::k_arm_weapons;
            }
        }
        EXPECT_EQ(boothPopup(b), expected) << boothZoneName(b);
    }
}

// A heavy set every suit can keep a prefix of: pistol, light disc, medium chaingun, mortar.
constexpr Set k_heavy_set = {W::k_sword,      W::k_pistol, W::k_disc_launcher_s,
                             W::k_chaingun_m, W::k_mortar, W::k_grenade_bouncy_shock};

TEST(SuitSwapWeaponsTest, HeavyToMediumEmptiesPositionFourAndKeepsTheRest) {
    ASSERT_TRUE(validateLoadout(Loadout{suit::SuitType::k_heavy, k_heavy_set}));
    BoothResult const r = suitSwapWeapons(k_heavy_set, suit::SuitType::k_medium, 2);
    Set expected = k_heavy_set;
    expected[slotIndex(InventorySlot::k_weapon_4)] = W::k_none;
    EXPECT_EQ(r.refusal, BoothRefusal::k_none);
    EXPECT_EQ(r.weapons, expected);
    EXPECT_TRUE(validateLoadout(Loadout{suit::SuitType::k_medium, r.weapons}));
}

TEST(SuitSwapWeaponsTest, HeavyToLightEmptiesPositionsThreeAndFour) {
    BoothResult const r = suitSwapWeapons(k_heavy_set, suit::SuitType::k_light, 2);
    Set expected = k_heavy_set;
    expected[slotIndex(InventorySlot::k_weapon_3)] = W::k_none;
    expected[slotIndex(InventorySlot::k_weapon_4)] = W::k_none;
    EXPECT_EQ(r.weapons, expected);
    EXPECT_TRUE(validateLoadout(Loadout{suit::SuitType::k_light, r.weapons}));
}

TEST(SuitSwapWeaponsTest, HeavyWithTheProtectorToMediumEmptiesTheArm) {
    Set with_protector = k_heavy_set;
    with_protector[slotIndex(InventorySlot::k_arm)] = W::k_protector;
    ASSERT_TRUE(validateLoadout(Loadout{suit::SuitType::k_heavy, with_protector}));
    BoothResult const r = suitSwapWeapons(with_protector, suit::SuitType::k_medium, 1);
    EXPECT_EQ(r.weapons[slotIndex(InventorySlot::k_arm)], W::k_none);
    EXPECT_EQ(r.weapons[slotIndex(InventorySlot::k_weapon_3)], W::k_chaingun_m);
    EXPECT_TRUE(validateLoadout(Loadout{suit::SuitType::k_medium, r.weapons}));
}

TEST(SuitSwapWeaponsTest, ACurrentSlotThatWasEmptiedFallsBackToTheDefaultSpawnSlot) {
    BoothResult const r =
        suitSwapWeapons(k_heavy_set, suit::SuitType::k_light, slotIndex(InventorySlot::k_weapon_4));
    EXPECT_EQ(r.current_slot, defaultSpawnSlot(r.weapons));
    EXPECT_NE(r.weapons[r.current_slot], W::k_none);
}

TEST(SuitSwapWeaponsTest, TheArmSlotAsCurrentSlotFallsBackToTheDefaultSpawnSlot) {
    BoothResult const r =
        suitSwapWeapons(k_heavy_set, suit::SuitType::k_heavy, slotIndex(InventorySlot::k_arm));
    EXPECT_EQ(r.current_slot, defaultSpawnSlot(r.weapons));
}

TEST(SuitSwapWeaponsTest, ACurrentSlotStillOccupiedIsKept) {
    BoothResult const r = suitSwapWeapons(k_heavy_set, suit::SuitType::k_medium,
                                          slotIndex(InventorySlot::k_weapon_3));
    EXPECT_EQ(r.current_slot, slotIndex(InventorySlot::k_weapon_3));
}

TEST(SuitSwapWeaponsTest, LightToHeavyLeavesTheSetUnchanged) {
    BoothResult const r = suitSwapWeapons(k_base_set, suit::SuitType::k_heavy, k_base_slot);
    EXPECT_EQ(r.refusal, BoothRefusal::k_none);
    EXPECT_EQ(r.weapons, k_base_set);
    EXPECT_EQ(r.current_slot, k_base_slot);
    EXPECT_TRUE(validateLoadout(Loadout{suit::SuitType::k_heavy, r.weapons}));
}

TEST(SuitSwapWeaponsTest, EverySuitDefaultSwappedToEverySuitValidates) {
    for (suit::SuitType const from : k_suits_lmh) {
        Set const set = defaultLoadout(from).weapons;
        for (suit::SuitType const to : k_suits_lmh) {
            BoothResult const r = suitSwapWeapons(set, to, defaultSpawnSlot(set));
            EXPECT_TRUE(validateLoadout(Loadout{to, r.weapons}))
                << static_cast<int>(from) << "->" << static_cast<int>(to);
        }
    }
}

// -- resolveCourseMap: booth zones ------------------------------------------------------------

TEST(ResolveCourseMapTest, EveryBoothResolvesToTheZoneOfItsName) {
    CourseMap const& course = tutorialCourse();
    ASSERT_EQ(course.booth_zone.size(), booths().size());
    for (std::size_t b = 0; b < booths().size(); ++b) {
        EXPECT_EQ(tutorialMap().zones[course.booth_zone[b]].name, boothZoneName(booths()[b]));
    }
}

TEST(ResolveCourseMapTest, AMissingBoothZoneReportsThatBoothsMissingLine) {
    GameMap map = tutorialMap();
    std::string const name = boothZoneName(weaponBooth(W::k_pistol));
    map.zones[zoneIndexNamed(map, name)].name = "renamed_away";
    EXPECT_EQ(resolveCourseMap(map).problems,
              std::vector<std::string>{"course zone " + quoted(name) + " missing"});
}

TEST(ResolveCourseMapTest, ABoothZoneWithoutASpanIsReported) {
    GameMap map = tutorialMap();
    std::string const name = boothZoneName(suitBooth(suit::SuitType::k_heavy));
    map.zones[zoneIndexNamed(map, name)].z_span.reset();
    EXPECT_EQ(resolveCourseMap(map).problems,
              std::vector<std::string>{"course zone " + quoted(name) + " needs a z span"});
}

// -- resolveCourseMap: target bot zones ---------------------------------------------------------

TEST(ResolveCourseMapTest, EveryBotZoneResolvesToTheZoneOfItsName) {
    CourseMap const& course = tutorialCourse();
    EXPECT_EQ(tutorialMap().zones[course.bot_heavy].name, k_bot_heavy_zone_name);
    EXPECT_EQ(tutorialMap().zones[course.bot_medium_a].name, k_bot_medium_a_zone_name);
    EXPECT_EQ(tutorialMap().zones[course.bot_medium_b].name, k_bot_medium_b_zone_name);
    EXPECT_EQ(tutorialMap().zones[course.bot_ring].name, k_bot_ring_zone_name);
}

TEST(ResolveCourseMapTest, AMissingBotRingZoneReportsThatMissingLine) {
    GameMap map = tutorialMap();
    map.zones[zoneIndexNamed(map, k_bot_ring_zone_name)].name = "renamed_away";
    EXPECT_EQ(resolveCourseMap(map).problems,
              std::vector<std::string>{"course zone " + quoted(k_bot_ring_zone_name) + " missing"});
}

TEST(ResolveCourseMapTest, ABotZoneWithoutASpanIsReported) {
    GameMap map = tutorialMap();
    map.zones[zoneIndexNamed(map, k_bot_heavy_zone_name)].z_span.reset();
    EXPECT_EQ(resolveCourseMap(map).problems,
              std::vector<std::string>{"course zone " + quoted(k_bot_heavy_zone_name) +
                                       " needs a z span"});
}

TEST(ResolveCourseMapTest, MissingBotZonesAreReportedAfterTheBoothsInDocumentedOrder) {
    GameMap map = tutorialMap();
    std::string const booth = boothZoneName(weaponBooth(W::k_pistol));
    map.zones[zoneIndexNamed(map, booth)].name = "renamed_away_0";
    map.zones[zoneIndexNamed(map, k_bot_ring_zone_name)].name = "renamed_away_1";
    map.zones[zoneIndexNamed(map, k_bot_heavy_zone_name)].name = "renamed_away_2";
    EXPECT_EQ(
        resolveCourseMap(map).problems,
        (std::vector<std::string>{"course zone " + quoted(booth) + " missing",
                                  "course zone " + quoted(k_bot_heavy_zone_name) + " missing",
                                  "course zone " + quoted(k_bot_ring_zone_name) + " missing"}));
}

TEST(ResolveCourseMapTest, MissingStandZonesAreReportedAfterTheGlowCoreThenDeep) {
    GameMap map = tutorialMap();
    map.zones[zoneIndexNamed(map, k_deep_stand_zone_name)].name = "renamed_away_0";
    map.zones[zoneIndexNamed(map, k_core_stand_zone_name)].name = "renamed_away_1";
    map.zones[zoneIndexNamed(map, k_crater_glow_zone_name)].name = "renamed_away_2";
    EXPECT_EQ(
        resolveCourseMap(map).problems,
        (std::vector<std::string>{"course zone " + quoted(k_crater_glow_zone_name) + " missing",
                                  "course zone " + quoted(k_core_stand_zone_name) + " missing",
                                  "course zone " + quoted(k_deep_stand_zone_name) + " missing"}));
}

TEST(ResolveCourseMapTest, AStandZoneThatIsNotACourseZoneIsReported) {
    GameMap map = tutorialMap();
    map.zones[zoneIndexNamed(map, k_core_stand_zone_name)].kind = MapZoneKind::k_capture;
    EXPECT_EQ(resolveCourseMap(map).problems,
              std::vector<std::string>{"zone " + quoted(k_core_stand_zone_name) +
                                       " is not a course zone"});
}

TEST(ResolveCourseMapTest, FaceZoneIndexesTheZoneFaceZoneNameNames) {
    for (std::size_t i = 0; i < k_phase_count; ++i) {
        std::optional<std::string_view> const name = faceZoneName(static_cast<Phase>(i));
        std::optional<std::size_t> const index = tutorialCourse().face_zone[i];
        if (!name.has_value()) {
            EXPECT_FALSE(index.has_value()) << i;
            continue;
        }
        ASSERT_TRUE(index.has_value()) << i << " " << *name;
        EXPECT_EQ(tutorialMap().zones[*index].name, *name) << i;
    }
}

TEST(ResolveCourseMapTest, FaceZoneIsNulloptWhenItsZoneIsMissing) {
    GameMap map = tutorialMap();
    map.zones[zoneIndexNamed(map, k_deep_stand_zone_name)].name = "renamed_away";
    EXPECT_FALSE(resolveCourseMap(map).face_zone[static_cast<std::size_t>(Phase::k_capture)]);
}

TEST(BoothEquipTest, EachImpalerXsFillsTheSideArmPositionOnEverySuit) {
    int taken = 0;
    for (Booth const& booth : booths()) {
        if (booth.weapon != weapon::WeaponType::k_impaler_xs &&
            booth.weapon != weapon::WeaponType::k_imploder_xs) {
            continue;
        }
        ++taken;
        for (suit::SuitType const s :
             {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
            BoothResult const r = boothEquip(booth, s, defaultLoadout(s).weapons, 0);
            EXPECT_EQ(r.refusal, BoothRefusal::k_none);
            ASSERT_NE(r.current_slot, 0);
            EXPECT_EQ(r.weapons[r.current_slot], booth.weapon);
            int side_arms = 0;
            for (weapon::WeaponType const w : r.weapons) {
                if (w != weapon::WeaponType::k_none &&
                    weapon::describe(w).category == weapon::WeaponCategoryType::k_side_arm) {
                    ++side_arms;
                }
            }
            EXPECT_EQ(side_arms, 1);
        }
    }
    EXPECT_EQ(taken, 2);
}

}  // namespace
}  // namespace unbound::tutorial
