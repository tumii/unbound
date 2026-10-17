#include "src/unbound/physics/tutorial_course.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"

// physics/tutorial_course.hpp's own contract: the phase table's data (loadouts, slot selection,
// checklist groups, the boss loadout) plus physics checks driven against the real baked
// maps/tutorial.fpsmap and its course zones: step/stepWorld directly, scripted inputs,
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

TEST(TaskGroupTest, KDoneSharesKPExitsGroup) {
    EXPECT_EQ(taskGroup(Phase::k_done), taskGroup(Phase::k_p_exit));
    EXPECT_EQ(taskGroupStart(Phase::k_done), Phase::k_p_exit);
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
        EXPECT_EQ(weapons[0], weapon::WeaponType::k_melee) << +i;
        for (std::size_t s = 1; s < weapons.size(); ++s) {
            EXPECT_EQ(weapons[s], weapon::WeaponType::k_none) << +i << " slot " << s;
        }
        EXPECT_TRUE(validateLoadout(Loadout{suit::SuitType::k_light, weapons})) << +i;
        EXPECT_EQ(spawnSlotForPhase(p), 0) << +i;
    }
}

TEST(WeaponsForPhaseTest, PistolFromFireThroughShieldedSelectsSidearmSlot) {
    for (Phase const p : {Phase::k_fire, Phase::k_blocks, Phase::k_shielded}) {
        std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = weaponsForPhase(p);
        EXPECT_EQ(weapons[0], weapon::WeaponType::k_melee) << static_cast<int>(p);
        EXPECT_EQ(weapons[1], weapon::WeaponType::k_pistol) << static_cast<int>(p);
        EXPECT_EQ(weapons[2], weapon::WeaponType::k_none) << static_cast<int>(p);
        EXPECT_TRUE(validateLoadout(Loadout{suit::SuitType::k_light, weapons}))
            << static_cast<int>(p);
        EXPECT_EQ(spawnSlotForPhase(p), 1) << static_cast<int>(p);
    }
}

TEST(WeaponsForPhaseTest, PistolAndDiscLauncherFromDiscOnNeverABallLauncher) {
    for (std::uint8_t i = static_cast<std::uint8_t>(Phase::k_disc); i < k_phase_count; ++i) {
        std::array<weapon::WeaponType, k_inventory_slot_count> const weapons =
            weaponsForPhase(static_cast<Phase>(i));
        EXPECT_EQ(weapons[1], weapon::WeaponType::k_pistol) << +i;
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
    EXPECT_EQ(spawnSlotForPhase(Phase::k_done), 1);
}

TEST(WeaponsForPhaseTest, KKeysEqualsKViewFirst) {
    EXPECT_EQ(weaponsForPhase(Phase::k_keys), weaponsForPhase(Phase::k_view_first));
}

// -- meleeVisibleForPhase / armVisibleForPhase ---------------------------------------------------

TEST(MeleeVisibleForPhaseTest, FalseBeforeView3dTrueFromView3dOn) {
    for (std::uint8_t i = 0; i < k_phase_count; ++i) {
        EXPECT_EQ(meleeVisibleForPhase(static_cast<Phase>(i)),
                  i >= static_cast<std::uint8_t>(Phase::k_view_3d))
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

// k_keys sits right after k_view_first, and the eight parcours stations sit between k_keys and
// k_done, in order.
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

TEST(CourseZoneNamesTest, ExactlyTheMovementArenaAndParcoursPhasesHaveATargetZone) {
    std::vector<Phase> const expected = {Phase::k_move_left, Phase::k_move_right, Phase::k_step,
                                         Phase::k_bowl_exit, Phase::k_building,   Phase::k_gap,
                                         Phase::k_arena,     Phase::k_p_leave,    Phase::k_p_ski,
                                         Phase::k_p_dash,    Phase::k_p_grind,    Phase::k_p_pipe,
                                         Phase::k_p_speed,   Phase::k_p_height,   Phase::k_p_exit};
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
    for (std::string_view const name : names) EXPECT_FALSE(name.empty());
    std::vector<std::string_view> sorted = names;
    std::sort(sorted.begin(), sorted.end());
    EXPECT_EQ(std::adjacent_find(sorted.begin(), sorted.end()), sorted.end());
}

std::size_t countKind(std::span<BlockKind const> set, BlockKind kind) {
    return static_cast<std::size_t>(std::count(set.begin(), set.end(), kind));
}

TEST(BlockerSetTest, GroupZeroIsThreePlainBlocks) {
    std::span<BlockKind const> const set = blockerSet(0);
    EXPECT_EQ(set.size(), 3u);
    EXPECT_EQ(countKind(set, BlockKind::k_plain), set.size());
}

TEST(BlockerSetTest, GroupOneHasExactlyOneShieldedBlock) {
    EXPECT_EQ(countKind(blockerSet(1), BlockKind::k_shielded), 1u);
}

TEST(BlockerSetTest, GroupTwoMixesBothKinds) {
    std::span<BlockKind const> const set = blockerSet(2);
    EXPECT_GE(countKind(set, BlockKind::k_plain), 1u);
    EXPECT_GE(countKind(set, BlockKind::k_shielded), 1u);
}

// -- blockerDeployables: blocks laid out inside a box and span
// ---------------------------------------

double mmOf(ExactLength v) { return static_cast<double>(toMillimeters(v)); }

struct BlockExtent {
    double min_x, max_x, min_y, max_y, min_z, max_z, centre_x;
};

BlockExtent extentOf(DeployableState const& d) {
    return BlockExtent{mmOf(d.spawn.center.x) - mmOf(d.spawn.half_extents.x),
                       mmOf(d.spawn.center.x) + mmOf(d.spawn.half_extents.x),
                       mmOf(d.spawn.center.y) - mmOf(d.spawn.half_extents.y),
                       mmOf(d.spawn.center.y) + mmOf(d.spawn.half_extents.y),
                       mmOf(d.spawn.center.z) - mmOf(d.spawn.half_extents.z),
                       mmOf(d.spawn.center.z) + mmOf(d.spawn.half_extents.z),
                       mmOf(d.spawn.center.x)};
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
    static GameMap const k_map = loadMap("maps/tutorial.fpsmap");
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

TEST(ResolveCourseMapTest, ACaptureKindZoneIsReported) {
    GameMap map = tutorialMap();
    map.zones[zoneIndexNamed(map, "step")].kind = MapZoneKind::k_capture;
    EXPECT_EQ(resolveCourseMap(map).problems,
              std::vector<std::string>{"zone " + quoted("step") + " is not a course zone"});
}

TEST(ResolveCourseMapTest, ATargetWithoutASpanIsReported) {
    GameMap map = tutorialMap();
    map.zones[zoneIndexNamed(map, "arena")].z_span.reset();
    EXPECT_EQ(resolveCourseMap(map).problems,
              std::vector<std::string>{"course zone " + quoted("arena") + " needs a z span"});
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
        near_mm = std::min(near_mm, static_cast<double>(toMillimeters(d.spawn.center.x)) -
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

// Free-heading variant of stepEgo, for the parcours' own invariants (e)/(f) below: the beacon sits
// off the y = 0 course line, and step()'s default MovementConstraint clamps to that slice (would
// otherwise silently pin y back to 0 every tick, exactly the 2D-course mode the 3D
// parcours's stations move away from).
PlayerState stepEgoFreeHeading(PlayerState const& s, PlayerInputState const& input) {
    return step(s, input, k_step_now, tutorialMap(), freeHeading()).state;
}

// Full 3D variant of makeEgo, for the parcours' own invariants (e)/(f) below (the beacon sits off
// the y = 0 course line).
PlayerState makeEgo3d(double x_mm, double y_mm, double z_mm) {
    PlayerState state = freshAgent();
    state.spawn.suit_type = suit::SuitType::k_light;
    state.live.body.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                                      exactLengthFromMm(std::llround(y_mm)),
                                                      exactLengthFromMm(std::llround(z_mm))};
    state.live.body.prev_position = state.live.body.position;
    state.live.vitals.energy = suit::describe(suit::SuitType::k_light).energy;
    return state;
}

bool insideZone(MapZone const& zone, PlayerState const& s) {
    return mapZoneContains(tutorialMap(), zone,
                           static_cast<double>(toMillimeters(s.live.body.position.x)),
                           static_cast<double>(toMillimeters(s.live.body.position.y)),
                           static_cast<double>(toMillimeters(s.live.body.position.z)));
}

// (a) A ski-only run from the house roof, 2 m before the house's own east edge (x -32 m,
// z 24.1 m) reaches the kicker's lip (x >= 16 m), and at least once lands grounded below the
// shore/ledge height (x >= 18 m, z < 6 m -- the open valley floor, more than 50 m deep, is what
// actually catches an unpowered launch), and never reaches the gap zone's west edge -- the k_gap
// task's own completion zone -- because skiing alone cannot
// clear the (now 50 m) gap: the shore bank's own west face (x = 66 000) is what now stops an
// unpowered launch, rather than it settling on open valley floor further east. (The run keeps
// bouncing rather than coming to rest, so this checks the invariant over the whole run rather
// than the state at one arbitrary cutoff tick.)
TEST(TutorialCourseSimTest, SkiOnlyFromTheRampNeverReachesTheGapZone) {
    double const gap_west_mm = gapZoneWestEdgeMm();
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
        ASSERT_LT(xMm(state), gap_west_mm)
            << "ski-only run reached the gap zone at tick " << t << ", x=" << xMm(state);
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
    EXPECT_TRUE(landed_far_side) << "never landed grounded on the ledge/shore within 15 s; ended "
                                 << "at x=" << xMm(state) << " z=" << zMm(state)
                                 << " grounded=" << state.live.body.grounded;
}

// (c) Jetting continuously straight up from the valley floor (x 30 m, on the real terrain
// surface there) never gets anywhere near the ledge's 3 m underside: the ground-effect-boosted
// straight-up peak (jetGroundEffectGain, kinematics/jet_ground_effect.hpp, gives up to 2x thrust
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
        input.controls.jet_held = true;
        input.controls.thrust_z = 1;
        state = stepEgo(state, input);
        max_z_mm = std::max(max_z_mm, zMm(state));
    }
    EXPECT_LT(max_z_mm, 2000.0)
        << "jetting continuously from the valley floor came within reach of the ledge's "
        << "3 m underside (max z=" << max_z_mm << " mm)";
}

// (d) With every course block in the world, walking right along the shore from x 60 m never
// passes the first blocker group's near face, and stays well under room 1's own ceiling (bottom
// z 9.2 m over x 78..106 m); with the first group removed, the same walk never passes the second
// group's near face.
std::vector<DeployableState> deployablesWithIds(std::vector<DeployableState> chosen) {
    std::uint64_t next_id = 1;
    for (DeployableState& d : chosen) d.spawn.id = next_id++;
    return chosen;
}

TEST(TutorialCourseSimTest, WalkingRightStopsAtTheFirstBlockAndStaysUnderTheCorridorRoof) {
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
        double const x_mm = xMm(world.agents[0]);
        EXPECT_LE(x_mm, near_face_mm) << "walked past the first block's near face at tick " << t;
        if (x_mm >= 78000.0 && x_mm <= 106000.0) {
            EXPECT_LE(zMm(world.agents[0]), 9200.0)
                << "rose above room 1's own ceiling at tick " << t;
        }
    }
}

TEST(TutorialCourseSimTest, WithoutTheFirstGroupWalkingRightStopsAtTheShieldedBlock) {
    std::vector<DeployableState> only_shielded = blockerGroup(1);
    double const near_face_mm = nearFaceMm(only_shielded);
    WorldState world;
    world.agents = {makeEgo(60000.0, 7000.0)};
    world.deployables = deployablesWithIds(only_shielded);

    for (int t = 0; t < 500; ++t) {
        WorldInput input;
        PlayerInputState ego_input;
        ego_input.controls.move_right = true;
        input.agent_inputs = {ego_input};
        world = stepWorld(world, input, tutorialMap());
        ASSERT_FALSE(world.agents.empty()) << "ego died/despawned unexpectedly at tick " << t;
        EXPECT_LE(xMm(world.agents[0]), near_face_mm)
            << "walked past the first shielded block's near face at tick " << t;
    }
}

// (e) A light suit standing at rest on the ground directly under the beacon and jetting straight
// up enters the p_height zone within 3 s (300 ticks) -- the ground-effect-boosted
// straight-up peak comfortably reaches
// the beacon's lower face (6 m up) with room to spare.
TEST(TutorialCourseSimTest,
     JettingStraightUpFromRestUnderTheBeaconEntersItsCheckpointWithinThreeSeconds) {
    MapZone const& beacon = targetZone(Phase::k_p_height);
    RegionPoint const anchor = planShapeAnchorMm(beacon.footprint, tutorialMap().region_points);
    double const ground_mm = layerSurfaceAt(tutorialMap(), 0, anchor.x_mm * mm, anchor.y_mm * mm)
                                 .height_mm.numerical_value_in(mm);
    PlayerState state = makeEgo3d(anchor.x_mm, anchor.y_mm, ground_mm + 100.0);
    bool entered = false;
    for (int t = 0; t < 300 && !entered; ++t) {
        PlayerInputState input;
        input.controls.jet_held = true;
        input.controls.thrust_z = 1;
        state = stepEgoFreeHeading(state, input);
        entered = insideZone(beacon, state);
    }
    EXPECT_TRUE(entered)
        << "jetting straight up from rest under the beacon never entered its checkpoint";
}

// (f) The same suit jumping (no jet) from the same spot never enters the beacon's checkpoint --
// the lower face is 6 m up, well past a light suit's ~1 m jump.
TEST(TutorialCourseSimTest, JumpingWithoutJetUnderTheBeaconNeverEntersItsCheckpoint) {
    MapZone const& beacon = targetZone(Phase::k_p_height);
    RegionPoint const anchor = planShapeAnchorMm(beacon.footprint, tutorialMap().region_points);
    double const ground_mm = layerSurfaceAt(tutorialMap(), 0, anchor.x_mm * mm, anchor.y_mm * mm)
                                 .height_mm.numerical_value_in(mm);
    PlayerState state = makeEgo3d(anchor.x_mm, anchor.y_mm, ground_mm + 50.0);
    state.live.body.grounded = true;
    for (int t = 0; t < 300; ++t) {
        PlayerInputState input;
        input.intents.jump_pressed = (t == 0);
        state = stepEgoFreeHeading(state, input);
        ASSERT_FALSE(insideZone(beacon, state))
            << "a jump alone entered the beacon's checkpoint at tick " << t;
    }
}

// -- Finding 6 add-on: bossLoadout()'s grenade spec actually reaches a thrown projectile --------
// (app/tutorial_boss.hpp's bossInput only decides WHEN to throw -- world_step.cpp's arm-launch
// path is what reads AgentSpawn::arm_weapon, so this is the integration check that the sticky/
// kinetic throwable bossLoadout() carries survives spawn (session.cpp's state.spawn.arm_weapon =
// armWeapon(loadout)) through to the spawned ProjectileState.)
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

}  // namespace
}  // namespace unbound::tutorial
