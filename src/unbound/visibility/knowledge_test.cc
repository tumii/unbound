/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/visibility/knowledge.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <vector>

#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/knowledge.hpp"
#include "unbound/kinematics/knowledge.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/world.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound::visibility {
namespace {

constexpr KnowledgeSide k_side{1, 0};
constexpr NanosecondI64 k_period_step = k_knowledge_period;
constexpr int k_full_decay_steps =
    static_cast<int>(toNanos(k_info_gathered_max) / toNanos(k_knowledge_period)) + 2;
TickPoint const k_t0 = tickFromNanos(10'000'000'000);

// A light-suited live agent with its feet at (x, y, 0) looking level along `yaw_rad`.
PlayerState agentAt(std::uint64_t id, std::uint8_t team, double x_mm, double y_mm,
                    double yaw_rad = 0.0) {
    PlayerState agent;
    agent.spawn.agent_id = id;
    agent.spawn.team_id = team;
    agent.spawn.suit_type = suit::SuitType::k_light;
    agent.live.vitals.energy = suit::describe(agent.spawn.suit_type).energy;
    agent.live.vitals.armor = suit::describe(agent.spawn.suit_type).armor;
    agent.live.body.position =
        Vec3Point<ExactLength>{std::llround(x_mm) * mm, std::llround(y_mm) * mm, 0 * mm};
    agent.live.body.prev_position = agent.live.body.position;
    agent.live.body.grounded = true;
    agent.live.look.view_yaw = yawToQuantum(yaw_rad);
    agent.live.look.view_pitch = 0;
    return agent;
}

Vec3<double> toMm(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

// The ring midpoints of `sphere`: index q gives the distance where the sphere gives q quarters
// (0 beyond the sparse range).
MilliMeterF64 distanceGiving(DetectionSphere sphere, int quarters) {
    MilliMeterF64 const ring = (sphere.sparse_range - sphere.full_range) / k_detection_sparse_rings;
    if (quarters >= k_info_quarters) return sphere.full_range / 2.0;
    return sphere.full_range + ring * (static_cast<double>(k_info_quarters - quarters) - 0.5);
}

double mmOf(MilliMeterF64 d) { return d.numerical_value_in(mm); }

FlagState flagOf(std::uint8_t team, double x_mm, double y_mm) {
    FlagState flag;
    flag.spawn.team_id = team;
    flag.spawn.stand =
        Vec3Point<ExactLength>{std::llround(x_mm) * mm, std::llround(y_mm) * mm, 0 * mm};
    flag.live.position = flag.spawn.stand;
    return flag;
}

DeployableState markerTurret(std::uint64_t id, std::uint8_t team, std::uint64_t owner,
                             std::optional<std::uint64_t> marked) {
    DeployableState d;
    d.spawn.id = id;
    d.spawn.kind = DeployableKind::k_marker_turret;
    d.spawn.team_id = team;
    d.spawn.owner = owner;
    d.live.center = Vec3Point<ExactLength>{-50'000 * mm, 0 * mm, 500 * mm};
    d.spawn.hitpoints_max = 100;
    d.live.hitpoints = 100;
    d.live.marked_agent = marked;
    return d;
}

// A box structure standing on the floor, centred at (x, y), `half_x` by `half_y` in plan and
// `height` tall.
StructurePrimitive boxAt(double x_mm, double y_mm, double half_x_mm, double half_y_mm,
                         double height_mm) {
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.center_x_mm = x_mm;
    box.center_y_mm = y_mm;
    box.center_z_mm = height_mm / 2.0;
    box.half_x_mm = half_x_mm;
    box.half_y_mm = half_y_mm;
    box.half_z_mm = height_mm / 2.0;
    return box;
}

void markWithLaser(PlayerState* agent, std::uint64_t target) {
    agent->live.look.laser_mark = target;
}

AgentKnowledge const* entryOf(TeamKnowledge const& knowledge, std::uint64_t id) {
    auto const it = std::ranges::find(knowledge.agents, id, &AgentKnowledge::agent_id);
    return it == knowledge.agents.end() ? nullptr : &*it;
}

// --- sphereQuarters ---

TEST(SphereQuartersTest, TheSidesStandWithinItsFullRangeGivesFullInformation) {
    WorldState world;
    world.flags = {flagOf(1, 0, 0)};
    world.agents = {
        agentAt(5, 2, mmOf(distanceGiving(k_flag_stand_detection, k_info_quarters)), 0)};
    EXPECT_EQ(sphereQuarters(world, k_side, world.agents[0]), k_info_quarters);
}

TEST(SphereQuartersTest, AnotherTeamsStandGivesNothing) {
    WorldState world;
    world.flags = {flagOf(2, 0, 0)};
    world.agents = {
        agentAt(5, 2, mmOf(distanceGiving(k_flag_stand_detection, k_info_quarters)), 0)};
    EXPECT_EQ(sphereQuarters(world, k_side, world.agents[0]), 0);
}

TEST(SphereQuartersTest, TheStandFollowsTheRingsOutward) {
    for (int q = k_info_quarters; q >= 0; --q) {
        WorldState world;
        world.flags = {flagOf(1, 0, 0)};
        world.agents = {agentAt(5, 2, mmOf(distanceGiving(k_flag_stand_detection, q)), 0)};
        EXPECT_EQ(sphereQuarters(world, k_side, world.agents[0]), q) << q;
    }
}

TEST(SphereQuartersTest, TheStandCountsWhileItsFlagIsCarriedAway) {
    WorldState world;
    FlagState flag = flagOf(1, 0, 0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 9;
    flag.live.position = Vec3Point<ExactLength>{900'000 * mm, 0 * mm, 0 * mm};
    world.flags = {flag};
    world.agents = {
        agentAt(5, 2, mmOf(distanceGiving(k_flag_stand_detection, k_info_quarters)), 0)};
    EXPECT_EQ(sphereQuarters(world, k_side, world.agents[0]), k_info_quarters);
}

TEST(SphereQuartersTest, ALiveTeammatesSphereCountsADeadOnesDoesNot) {
    WorldState world;
    double const d = mmOf(distanceGiving(k_agent_detection, 2));
    world.agents = {agentAt(3, 1, 0, 0), agentAt(5, 2, d, 0)};
    EXPECT_EQ(sphereQuarters(world, k_side, world.agents[1]), 2);
    world.agents[0].live.vitals.armor = 0;
    EXPECT_EQ(sphereQuarters(world, k_side, world.agents[1]), 0);
}

TEST(SphereQuartersTest, AnEnemysSphereNeverCounts) {
    WorldState world;
    world.agents = {agentAt(4, 2, 0, 0), agentAt(5, 2, 1000, 0)};
    EXPECT_EQ(sphereQuarters(world, k_side, world.agents[1]), 0);
}

TEST(SphereQuartersTest, TakesTheMostOverEverySensor) {
    WorldState world;
    // The stand gives 2; a teammate gives 3 to the same target.
    double const from_stand = mmOf(distanceGiving(k_flag_stand_detection, 2));
    double const from_mate = mmOf(distanceGiving(k_agent_detection, 3));
    world.flags = {flagOf(1, 0, 0)};
    world.agents = {agentAt(3, 1, from_stand - from_mate, 0), agentAt(5, 2, from_stand, 0)};
    EXPECT_EQ(sphereQuarters(world, k_side, world.agents[1]), 3);
    // And the other way round: a farther teammate (1) under the stand's 2.
    world.agents[0] = agentAt(3, 1, from_stand - mmOf(distanceGiving(k_agent_detection, 1)), 0);
    EXPECT_EQ(sphereQuarters(world, k_side, world.agents[1]), 2);
}

TEST(SphereQuartersTest, ATeamlessSideHasNoStandSphereButItsOwnBodySenses) {
    KnowledgeSide const teamless{0, 3};
    WorldState world;
    world.flags = {flagOf(0, 0, 0)};
    world.agents = {
        agentAt(5, 0, mmOf(distanceGiving(k_flag_stand_detection, k_info_quarters)), 0)};
    EXPECT_EQ(sphereQuarters(world, teamless, world.agents[0]), 0);

    double const d = mmOf(distanceGiving(k_agent_detection, 3));
    world.agents = {agentAt(3, 0, 0, 0), agentAt(5, 0, d, 0)};
    EXPECT_EQ(sphereQuarters(world, teamless, world.agents[1]), 3);
}

// --- detectionSpheres ---

bool isStandSphere(PlacedSphere const& s) {
    return s.sphere.sparse_range == k_flag_stand_detection.sparse_range &&
           s.sphere.full_range == k_flag_stand_detection.full_range;
}

bool isAgentSphere(PlacedSphere const& s) {
    return s.sphere.sparse_range == k_agent_detection.sparse_range &&
           s.sphere.full_range == k_agent_detection.full_range;
}

Vec3<double> capsuleCentreOf(PlayerState const& agent) {
    Vec3<double> feet{static_cast<double>(agent.live.body.position.x.numerical_value_in(mm)),
                      static_cast<double>(agent.live.body.position.y.numerical_value_in(mm)),
                      static_cast<double>(agent.live.body.position.z.numerical_value_in(mm))};
    feet.z += suit::describe(agent.spawn.suit_type).height.numerical_value_in(mm) / 2.0;
    return feet;
}

void expectAt(PlacedSphere const& s, Vec3<double> const& at) {
    EXPECT_DOUBLE_EQ(s.centre_mm.x, at.x);
    EXPECT_DOUBLE_EQ(s.centre_mm.y, at.y);
    EXPECT_DOUBLE_EQ(s.centre_mm.z, at.z);
}

TEST(DetectionSpheresTest, ANumberedSidesOwnStandsComeFirstInFlagOrder) {
    WorldState world;
    world.flags = {flagOf(1, -30'000, 0), flagOf(2, 0, 0), flagOf(1, 30'000, 5'000)};
    world.agents = {agentAt(3, 1, 0, 50'000)};
    std::vector<PlacedSphere> const spheres = detectionSpheres(world, k_side);
    ASSERT_EQ(spheres.size(), 3u);
    EXPECT_TRUE(isStandSphere(spheres[0]));
    EXPECT_TRUE(isStandSphere(spheres[1]));
    expectAt(spheres[0], {-30'000.0, 0.0, 0.0});
    expectAt(spheres[1], {30'000.0, 5'000.0, 0.0});
    EXPECT_TRUE(isAgentSphere(spheres[2]));
}

TEST(DetectionSpheresTest, OneSpherePerLiveTeammateInAgentOrderNoneForDeadOrEnemies) {
    WorldState world;
    world.agents = {agentAt(8, 1, 1000, 0), agentAt(2, 2, 2000, 0), agentAt(5, 1, 3000, 0),
                    agentAt(6, 1, 4000, 0), agentAt(7, 0, 5000, 0)};
    world.agents[3].live.vitals.armor = 0;
    std::vector<PlacedSphere> const spheres = detectionSpheres(world, k_side);
    ASSERT_EQ(spheres.size(), 2u);
    EXPECT_TRUE(isAgentSphere(spheres[0]));
    EXPECT_TRUE(isAgentSphere(spheres[1]));
    expectAt(spheres[0], capsuleCentreOf(world.agents[0]));
    expectAt(spheres[1], capsuleCentreOf(world.agents[2]));
}

TEST(DetectionSpheresTest, ATeamlessSideHasNoStandAndOnlyItsOwnBodysSphere) {
    KnowledgeSide const teamless{0, 3};
    WorldState world;
    world.flags = {flagOf(0, 0, 0)};
    world.agents = {agentAt(4, 0, 1000, 0), agentAt(3, 0, 2000, 0), agentAt(5, 1, 3000, 0)};
    std::vector<PlacedSphere> const spheres = detectionSpheres(world, teamless);
    ASSERT_EQ(spheres.size(), 1u);
    EXPECT_TRUE(isAgentSphere(spheres[0]));
    expectAt(spheres[0], capsuleCentreOf(world.agents[1]));

    world.agents[1].live.vitals.armor = 0;
    EXPECT_TRUE(detectionSpheres(world, teamless).empty()) << "its body is dead";
}

TEST(DetectionSpheresTest, AnAgentSphereSitsAtTheCapsuleCentreForEverySuit) {
    for (suit::SuitType const type :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        WorldState world;
        world.agents = {agentAt(3, 1, 1000, -2000)};
        world.agents[0].spawn.suit_type = type;
        world.agents[0].live.body.position.z = Vec3Point<ExactLength>{0 * mm, 0 * mm, 700 * mm}.z;
        std::vector<PlacedSphere> const spheres = detectionSpheres(world, k_side);
        ASSERT_EQ(spheres.size(), 1u);
        double const half = suit::describe(type).height.numerical_value_in(mm) / 2.0;
        SCOPED_TRACE(static_cast<int>(type));
        expectAt(spheres[0], {1000.0, -2000.0, 700.0 + half});
    }
}

// --- zone flags: the stand senses for the zone's owner ---

constexpr FlagPhase k_all_phases[] = {FlagPhase::k_home, FlagPhase::k_carried, FlagPhase::k_flying,
                                      FlagPhase::k_dropped};

// A zone flag owned by `owner`, its stand at (x, y); away from the stand unless k_home.
FlagState zoneFlagOf(std::uint8_t owner, double x_mm, double y_mm,
                     FlagPhase phase = FlagPhase::k_home) {
    FlagState flag = flagOf(0, x_mm, y_mm);
    flag.spawn.zone_index = 0;
    flag.live.owner_team = owner;
    flag.live.phase = phase;
    if (phase != FlagPhase::k_home) flag.live.position.x += 900'000 * mm;
    return flag;
}

bool isZoneSphere(PlacedSphere const& s) {
    return s.sphere.sparse_range == k_zone_stand_detection.sparse_range &&
           s.sphere.full_range == k_zone_stand_detection.full_range;
}

TEST(DetectionSpheresTest, AZoneFlagGivesOnlyItsOwnersSideOneZoneSphereAtTheStandInEveryPhase) {
    for (FlagPhase const phase : k_all_phases) {
        for (std::uint8_t owner = 0; owner <= 2; ++owner) {
            WorldState world;
            world.flags = {zoneFlagOf(owner, 4'000, -7'000, phase)};
            for (KnowledgeSide const side :
                 {KnowledgeSide{1, 0}, KnowledgeSide{2, 0}, KnowledgeSide{0, 3}}) {
                SCOPED_TRACE(::testing::Message()
                             << "phase " << static_cast<int>(phase) << " owner " << int{owner}
                             << " side " << int{side.team_id});
                std::vector<PlacedSphere> const spheres = detectionSpheres(world, side);
                if (owner == 0 || side.team_id != owner) {
                    EXPECT_TRUE(spheres.empty());
                    continue;
                }
                ASSERT_EQ(spheres.size(), 1u);
                EXPECT_TRUE(isZoneSphere(spheres[0]));
                expectAt(spheres[0], {4'000.0, -7'000.0, 0.0});
            }
        }
    }
}

TEST(DetectionSpheresTest, ZoneAndTeamStandsKeepTheFlagOrderAndTheirOwnSpheres) {
    WorldState world;
    world.flags = {zoneFlagOf(1, 1'000, 0), flagOf(1, 2'000, 0), zoneFlagOf(2, 3'000, 0),
                   flagOf(0, 4'000, 0), zoneFlagOf(1, 5'000, 0)};
    world.agents = {agentAt(3, 1, 0, 50'000)};
    std::vector<PlacedSphere> const spheres = detectionSpheres(world, k_side);
    ASSERT_EQ(spheres.size(), 4u);
    EXPECT_TRUE(isZoneSphere(spheres[0]));
    expectAt(spheres[0], {1'000.0, 0.0, 0.0});
    EXPECT_TRUE(isStandSphere(spheres[1]));
    expectAt(spheres[1], {2'000.0, 0.0, 0.0});
    EXPECT_TRUE(isZoneSphere(spheres[2]));
    expectAt(spheres[2], {5'000.0, 0.0, 0.0});
    EXPECT_TRUE(isAgentSphere(spheres[3]));
}

TEST(DetectionSpheresTest, AnUnlinkedTeamZeroFlagGivesNoSphereToAnySide) {
    WorldState world;
    world.flags = {flagOf(0, 0, 0)};
    for (KnowledgeSide const side :
         {KnowledgeSide{1, 0}, KnowledgeSide{2, 0}, KnowledgeSide{0, 3}}) {
        EXPECT_TRUE(detectionSpheres(world, side).empty()) << int{side.team_id};
    }
}

// The quarters `side` has on an enemy whose capsule centre is `distance_mm` from the stand, level
// with it, of a zone flag owned by team 1.
int zoneQuartersAt(double distance_mm, KnowledgeSide side, FlagPhase phase = FlagPhase::k_home) {
    WorldState world;
    world.agents = {agentAt(5, side.team_id == 2 ? 1 : 2, distance_mm, 0)};
    FlagState flag = zoneFlagOf(1, 0, 0, phase);
    flag.spawn.stand.z = std::llround(capsuleCentreOf(world.agents[0]).z) * mm;
    world.flags = {flag};
    return sphereQuarters(world, side, world.agents[0]);
}

TEST(SphereQuartersTest, AnOwnedZoneStandSensesWithinItsOwnRangesInEveryPhase) {
    double const full = mmOf(k_zone_stand_detection.full_range);
    double const sparse = mmOf(k_zone_stand_detection.sparse_range);
    for (FlagPhase const phase : k_all_phases) {
        SCOPED_TRACE(static_cast<int>(phase));
        EXPECT_EQ(zoneQuartersAt(full - 1.0, k_side, phase), k_info_quarters);
        EXPECT_GE(zoneQuartersAt(sparse - 1.0, k_side, phase), 1);
        EXPECT_EQ(zoneQuartersAt(sparse + 1.0, k_side, phase), 0);
    }
}

TEST(SphereQuartersTest, AZoneStandSensesForNobodyButItsOwner) {
    double const near = mmOf(k_zone_stand_detection.full_range) / 2.0;
    ASSERT_EQ(zoneQuartersAt(near, k_side), k_info_quarters);
    EXPECT_EQ(zoneQuartersAt(near, KnowledgeSide{2, 0}), 0);
    EXPECT_EQ(zoneQuartersAt(near, KnowledgeSide{0, 3}), 0);

    WorldState unowned;
    unowned.flags = {zoneFlagOf(0, 0, 0)};
    unowned.agents = {agentAt(5, 2, near, 0)};
    EXPECT_EQ(sphereQuarters(unowned, k_side, unowned.agents[0]), 0);
}

// --- segmentMeetsDetection ---

double const k_r = k_agent_detection.sparse_range.numerical_value_in(mm);
std::vector<PlacedSphere> const k_one_sphere = {PlacedSphere{k_agent_detection, {0.0, 0.0, 0.0}}};

TEST(SegmentMeetsDetectionTest, APointExactlyAtTheSparseRangeMeetsOneMillimetreBeyondDoesNot) {
    Vec3<double> const at{k_r, 0.0, 0.0};
    Vec3<double> const beyond{k_r + 1.0, 0.0, 0.0};
    EXPECT_TRUE(segmentMeetsDetection(k_one_sphere, at, at));
    EXPECT_FALSE(segmentMeetsDetection(k_one_sphere, beyond, beyond));
}

TEST(SegmentMeetsDetectionTest, ASegmentCrossingTheSphereWithBothEndsOutsideMeets) {
    EXPECT_TRUE(segmentMeetsDetection(k_one_sphere, {-2.0 * k_r, k_r / 2.0, 0.0},
                                      {2.0 * k_r, k_r / 2.0, 0.0}));
}

TEST(SegmentMeetsDetectionTest, AParallelSegmentOneMillimetreOutsideDoesNotMeet) {
    EXPECT_FALSE(segmentMeetsDetection(k_one_sphere, {-2.0 * k_r, k_r + 1.0, 0.0},
                                       {2.0 * k_r, k_r + 1.0, 0.0}));
}

TEST(SegmentMeetsDetectionTest, AZeroLengthSegmentIsThePointTest) {
    Vec3<double> const inside{0.0, k_r / 2.0, 0.0};
    Vec3<double> const outside{0.0, 2.0 * k_r, 0.0};
    EXPECT_TRUE(segmentMeetsDetection(k_one_sphere, inside, inside));
    EXPECT_FALSE(segmentMeetsDetection(k_one_sphere, outside, outside));
}

TEST(SegmentMeetsDetectionTest, NoSpheresNeverMeet) {
    std::vector<PlacedSphere> const none;
    EXPECT_FALSE(segmentMeetsDetection(none, {0.0, 0.0, 0.0}, {0.0, 0.0, 0.0}));
    EXPECT_FALSE(segmentMeetsDetection(none, {-1e6, 0.0, 0.0}, {1e6, 0.0, 0.0}));
}

TEST(SegmentMeetsDetectionTest, AnyOfSeveralSpheresSuffices) {
    std::vector<PlacedSphere> const spheres = {
        PlacedSphere{k_agent_detection, {0.0, 0.0, 0.0}},
        PlacedSphere{k_agent_detection, {10.0 * k_r, 0.0, 0.0}}};
    Vec3<double> const near_second{10.0 * k_r, k_r / 2.0, 0.0};
    EXPECT_TRUE(segmentMeetsDetection(spheres, near_second, near_second));
}

// --- visionCandidate ---

TEST(VisionCandidateTest, APointAheadWithinRangeIsACandidate) {
    PlayerState const sensor = agentAt(1, 1, 0, 0);
    Vec3<double> const eye = toMm(eyePoint(sensor));
    EXPECT_TRUE(visionCandidate(sensor, eye + Vec3<double>{10'000.0, 0.0, 0.0}));
    EXPECT_TRUE(visionCandidate(sensor, eye + Vec3<double>{k_vision_range_mm, 0.0, 0.0}))
        << "the range is inclusive";
}

TEST(VisionCandidateTest, APointBehindIsNot) {
    PlayerState const sensor = agentAt(1, 1, 0, 0);
    Vec3<double> const eye = toMm(eyePoint(sensor));
    EXPECT_FALSE(visionCandidate(sensor, eye + Vec3<double>{-10'000.0, 0.0, 0.0}));
}

TEST(VisionCandidateTest, ThePointExactlyAtTheHalfAngleIsACandidateJustOutsideIsNot) {
    PlayerState const sensor = agentAt(1, 1, 0, 0);
    Vec3<double> const eye = toMm(eyePoint(sensor));
    double const d = 10'000.0;
    double const a = k_vision_half_angle_rad;
    EXPECT_TRUE(visionCandidate(sensor, eye + Vec3<double>{d * std::cos(a), d * std::sin(a), 0}));
    double const out = a + 0.01;
    EXPECT_FALSE(
        visionCandidate(sensor, eye + Vec3<double>{d * std::cos(out), d * std::sin(out), 0}));
}

TEST(VisionCandidateTest, APointBeyondTheRangeIsNot) {
    PlayerState const sensor = agentAt(1, 1, 0, 0);
    Vec3<double> const eye = toMm(eyePoint(sensor));
    EXPECT_FALSE(visionCandidate(sensor, eye + Vec3<double>{k_vision_range_mm + 1.0, 0.0, 0.0}));
}

TEST(VisionCandidateTest, ThePointAtTheEyeIsNot) {
    PlayerState const sensor = agentAt(1, 1, 0, 0);
    EXPECT_FALSE(visionCandidate(sensor, toMm(eyePoint(sensor))));
}

TEST(VisionCandidateTest, FollowsTheSensorsYaw) {
    PlayerState const sensor = agentAt(1, 1, 0, 0, std::numbers::pi / 2.0);
    Vec3<double> const eye = toMm(eyePoint(sensor));
    EXPECT_TRUE(visionCandidate(sensor, eye + Vec3<double>{0.0, 10'000.0, 0.0}));
    EXPECT_FALSE(visionCandidate(sensor, eye + Vec3<double>{10'000.0, 0.0, 0.0}));
}

// --- visionRayClear ---

TEST(VisionRayClearTest, ALevelRayAboveTheFloorIsClear) {
    GameMap const map = flatFloor();
    EXPECT_TRUE(visionRayClear(map, {-5000.0, 0.0, 1500.0}, {5000.0, 0.0, 1500.0}));
}

TEST(VisionRayClearTest, ABoxBetweenThePointsBlocks) {
    GameMap map = flatFloor();
    map.structures.push_back(boxAt(0.0, 0.0, 1000.0, 3000.0, 4000.0));
    EXPECT_FALSE(visionRayClear(map, {-5000.0, 0.0, 1500.0}, {5000.0, 0.0, 1500.0}));
    EXPECT_TRUE(visionRayClear(map, {-5000.0, 0.0, 6000.0}, {5000.0, 0.0, 6000.0}))
        << "over the box";
}

TEST(VisionRayClearTest, ASolidRegionBetweenThePointsBlocks) {
    GameMap const map = halfHeightDivider();
    EXPECT_FALSE(visionRayClear(map, {0.0, -5000.0, 1000.0}, {0.0, 5000.0, 1000.0}));
}

TEST(VisionRayClearTest, ASegmentDippingBelowTheFloorIsBlocked) {
    GameMap const map = flatFloor();
    EXPECT_FALSE(visionRayClear(map, {-5000.0, 0.0, 1000.0}, {5000.0, 0.0, -3000.0}));
}

// --- laserTrackedAgents ---

// The side's agent 0 (team 1) at the origin looking along +x, and agent 1 standing 5 m ahead.
struct LaserScene {
    GameMap map = flatFloor();
    WorldState world;
    explicit LaserScene(std::uint8_t target_team) {
        world.tick = k_t0;
        world.agents = {agentAt(0, 1, 0, 0), agentAt(1, target_team, 5000, 0)};
    }
};

TEST(LaserTrackedAgentsTest, ASideAgentsShownLaserOnAnEnemyTracksIt) {
    LaserScene scene(2);
    markWithLaser(&scene.world.agents[0], 1);
    EXPECT_EQ(laserTrackedAgents(scene.world, k_side), std::vector<std::uint64_t>{1});
}

TEST(LaserTrackedAgentsTest, TheSameRayOnATeammateTracksNothing) {
    LaserScene scene(1);
    markWithLaser(&scene.world.agents[0], 1);
    EXPECT_TRUE(laserTrackedAgents(scene.world, k_side).empty());
}

TEST(LaserTrackedAgentsTest, ADeadSensorsMarkTracksNothing) {
    LaserScene scene(2);
    markWithLaser(&scene.world.agents[0], 1);
    scene.world.agents[0].live.vitals.armor = 0;
    EXPECT_TRUE(laserTrackedAgents(scene.world, k_side).empty());
}

TEST(LaserTrackedAgentsTest, AnEnemysLaserOnTheSideTracksNothing) {
    LaserScene scene(2);
    markWithLaser(&scene.world.agents[1], 0);
    EXPECT_TRUE(laserTrackedAgents(scene.world, k_side).empty());
}

TEST(LaserTrackedAgentsTest, ASideMarkerTurretsMarkTracksItsAgent) {
    LaserScene scene(2);
    scene.world.deployables = {markerTurret(1, 1, 99, 1)};
    EXPECT_EQ(laserTrackedAgents(scene.world, k_side), std::vector<std::uint64_t>{1});
}

TEST(LaserTrackedAgentsTest, AnEnemyTurretsMarkTracksNothing) {
    LaserScene scene(2);
    scene.world.deployables = {markerTurret(1, 2, 99, 1)};
    EXPECT_TRUE(laserTrackedAgents(scene.world, k_side).empty());
}

TEST(LaserTrackedAgentsTest, ADestroyedTurretTracksNothing) {
    LaserScene scene(2);
    DeployableState dead = markerTurret(1, 1, 99, 1);
    dead.live.hitpoints = 0;
    scene.world.deployables = {dead};
    EXPECT_TRUE(laserTrackedAgents(scene.world, k_side).empty());
}

TEST(LaserTrackedAgentsTest, ATeamlessSideOwnsTheTurretsItPlaced) {
    LaserScene scene(0);
    KnowledgeSide const teamless{0, 0};
    scene.world.agents[0].spawn.team_id = 0;
    scene.world.deployables = {markerTurret(1, 0, 7, 1)};
    EXPECT_TRUE(laserTrackedAgents(scene.world, teamless).empty()) << "someone else's";
    scene.world.deployables = {markerTurret(1, 0, 0, 1)};
    EXPECT_EQ(laserTrackedAgents(scene.world, teamless), std::vector<std::uint64_t>{1});
}

TEST(LaserTrackedAgentsTest, AMarkOnADeadOrMissingAgentTracksNothing) {
    LaserScene scene(2);
    scene.world.deployables = {markerTurret(1, 1, 99, 42)};
    EXPECT_TRUE(laserTrackedAgents(scene.world, k_side).empty());
    scene.world.deployables = {markerTurret(1, 1, 99, 1)};
    scene.world.agents[1].live.vitals.armor = 0;
    EXPECT_TRUE(laserTrackedAgents(scene.world, k_side).empty());
}

TEST(LaserTrackedAgentsTest, AnAgentsMarkOnADeadOrMissingAgentTracksNothing) {
    LaserScene scene(2);
    markWithLaser(&scene.world.agents[0], 42);
    EXPECT_TRUE(laserTrackedAgents(scene.world, k_side).empty());
    markWithLaser(&scene.world.agents[0], 1);
    scene.world.agents[1].live.vitals.armor = 0;
    EXPECT_TRUE(laserTrackedAgents(scene.world, k_side).empty());
}

TEST(LaserTrackedAgentsTest, TheIdsComeSortedWithoutDuplicates) {
    LaserScene scene(2);
    scene.world.agents.push_back(agentAt(3, 2, 0, 40'000));
    markWithLaser(&scene.world.agents[0], 1);
    scene.world.deployables = {markerTurret(1, 1, 99, 3), markerTurret(2, 1, 99, 1),
                               markerTurret(3, 1, 99, 3)};
    EXPECT_EQ(laserTrackedAgents(scene.world, k_side), (std::vector<std::uint64_t>{1, 3}));
}

// --- stepKnowledge ---

// The side's sensor (agent 0, team 1) at the origin and one enemy (agent 1, team 2) 60 m along
// +x, far outside every sphere, on the flat floor.
double const k_far_mm =
    (k_agent_detection.sparse_range.numerical_value_in(mm) + k_vision_range_mm) / 4.0;

struct StepScene {
    GameMap map = flatFloor();
    WorldState world;
    TeamKnowledge knowledge;
    StepScene(double sensor_yaw_rad = 0.0) {
        world.tick = k_t0;
        world.agents = {agentAt(0, 1, 0, 0, sensor_yaw_rad), agentAt(1, 2, k_far_mm, 0)};
        knowledge.side = k_side;
        knowledge.updated_at = k_t0;
    }
    // Steps once `dt` later and returns the new knowledge.
    TeamKnowledge const& step(NanosecondI64 dt = k_period_step) {
        world.tick = world.tick + dt;
        knowledge = stepKnowledge(knowledge, world, map);
        return knowledge;
    }
    std::optional<AgentInfo> info(std::size_t i = 1) const {
        return infoFor(knowledge, world.agents[i]);
    }
    void startWith(AgentKnowledge entry) { knowledge.agents = {entry}; }
};

TEST(StepKnowledgeTest, AnEnemyInViewGainsOneQuarterPerQuarterDuration) {
    StepScene scene;
    scene.step(0 * ns);
    ASSERT_NE(entryOf(scene.knowledge, 1), nullptr);
    EXPECT_EQ(scene.info()->quarters, 0);
    int const steps_per_quarter = static_cast<int>(k_info_quarter_duration / k_period_step);
    ASSERT_GT(steps_per_quarter, 1);
    for (int q = 1; q <= k_info_quarters; ++q) {
        for (int s = 0; s < steps_per_quarter - 1; ++s) scene.step();
        EXPECT_EQ(scene.info()->quarters, q - 1) << "just short of quarter " << q;
        scene.step();
        EXPECT_EQ(scene.info()->quarters, q) << "quarter " << q;
    }
    EXPECT_TRUE(entryOf(scene.knowledge, 1)->seen);
    EXPECT_FALSE(scene.info()->tracked);
    scene.step();
    EXPECT_EQ(entryOf(scene.knowledge, 1)->gathered, k_info_gathered_max) << "capped";
}

TEST(StepKnowledgeTest, AnEnemyOutOfViewLosesOneQuarterPerQuarterDurationDownToNone) {
    StepScene scene(std::numbers::pi);
    scene.startWith({.agent_id = 1, .gathered = k_info_gathered_max});
    int const steps_per_quarter = static_cast<int>(k_info_quarter_duration / k_period_step);
    for (int q = k_info_quarters - 1; q >= 0; --q) {
        for (int s = 0; s < steps_per_quarter; ++s) scene.step();
        EXPECT_EQ(scene.info()->quarters, q);
        EXPECT_FALSE(entryOf(scene.knowledge, 1)->seen);
    }
    scene.step();
    EXPECT_EQ(entryOf(scene.knowledge, 1)->gathered, 0 * ns) << "never negative";
}

TEST(StepKnowledgeTest, AnEnemyBehindABoxNeverGains) {
    StepScene scene;
    scene.map.structures.push_back(boxAt(k_far_mm - 3000.0, 0.0, 500.0, 4000.0, 5000.0));
    scene.step(0 * ns);
    for (int s = 0; s < k_full_decay_steps; ++s) scene.step();
    EXPECT_EQ(entryOf(scene.knowledge, 1)->gathered, 0 * ns);
    EXPECT_FALSE(entryOf(scene.knowledge, 1)->seen);
}

TEST(StepKnowledgeTest, ASphereRingHoldsItsQuartersOutOfViewUntilTheEnemyLeavesIt) {
    StepScene scene(std::numbers::pi);
    int const ring_quarters = 2;
    double const in_ring = mmOf(distanceGiving(k_agent_detection, ring_quarters));
    scene.world.agents[1] = agentAt(1, 2, in_ring, 0);
    scene.startWith({.agent_id = 1, .gathered = k_info_gathered_max});
    for (int s = 0; s < k_full_decay_steps; ++s) {
        scene.step();
        ASSERT_GE(scene.info()->quarters, ring_quarters) << "step " << s;
    }
    EXPECT_EQ(scene.info()->quarters, ring_quarters) << "decayed down to the ring";

    scene.world.agents[1] = agentAt(1, 2, k_far_mm, 0);
    for (int s = 0; s < k_full_decay_steps; ++s) scene.step();
    EXPECT_EQ(scene.info()->quarters, 0) << "outside the sphere it decays on";
}

TEST(StepKnowledgeTest, ATrackedEnemyHasFullInformationUntilTheTrackRunsOutThenDecays) {
    StepScene scene(std::numbers::pi);
    scene.world.deployables = {markerTurret(7, 1, 0, 1)};
    scene.step(0 * ns);
    EXPECT_EQ(scene.info(), (AgentInfo{k_info_quarters, true}));
    TickPoint const last_mark = scene.world.tick;

    scene.world.deployables[0].live.marked_agent = std::nullopt;
    while (scene.world.tick + k_period_step < last_mark + k_laser_track_duration) {
        scene.step();
        ASSERT_EQ(scene.info(), (AgentInfo{k_info_quarters, true}))
            << "within the track after the mark left";
    }
    scene.step();
    ASSERT_GE(scene.world.tick, last_mark + k_laser_track_duration);
    EXPECT_FALSE(scene.info()->tracked);
    // From full, it then loses one step's time per step like any unseen enemy.
    NanosecondI64 expected = k_info_gathered_max - k_period_step;
    while (expected > 0 * ns) {
        ASSERT_EQ(entryOf(scene.knowledge, 1)->gathered, expected);
        EXPECT_EQ(scene.info()->quarters, quartersOfGathered(expected));
        scene.step();
        expected = expected - k_period_step;
    }
    EXPECT_EQ(scene.info(), (AgentInfo{0, false}));
}

TEST(StepKnowledgeTest, AnAgentLaserTracksThroughStepKnowledge) {
    StepScene scene;
    scene.world.agents[1] = agentAt(1, 2, 5000, 0);
    markWithLaser(&scene.world.agents[0], 1);
    scene.step(0 * ns);
    EXPECT_EQ(scene.info(), (AgentInfo{k_info_quarters, true}));
    EXPECT_EQ(entryOf(scene.knowledge, 1)->tracked_until,
              std::optional<TickPoint>{scene.world.tick + k_laser_track_duration});
}

TEST(StepKnowledgeTest, OneUpdateCreditsAtMostTheMaxStep) {
    StepScene seen;
    seen.startWith({.agent_id = 1, .gathered = 0 * ns, .seen = true});
    seen.step(k_knowledge_max_step * 4);
    EXPECT_EQ(entryOf(seen.knowledge, 1)->gathered, k_knowledge_max_step);

    StepScene unseen(std::numbers::pi);
    unseen.startWith({.agent_id = 1, .gathered = k_info_gathered_max});
    unseen.step(k_knowledge_max_step * 4);
    EXPECT_EQ(entryOf(unseen.knowledge, 1)->gathered, k_info_gathered_max - k_knowledge_max_step);
}

TEST(StepKnowledgeTest, AnAbsentOrDeadEnemyLosesItsEntryAndANewOneStartsFromNothing) {
    StepScene scene(std::numbers::pi);
    scene.startWith({.agent_id = 9, .gathered = k_info_gathered_max});
    scene.world.agents.push_back(agentAt(4, 2, k_far_mm, 10'000));
    scene.world.agents.back().live.vitals.armor = 0;
    scene.step();
    EXPECT_EQ(entryOf(scene.knowledge, 9), nullptr);
    EXPECT_EQ(entryOf(scene.knowledge, 4), nullptr) << "a dead enemy has no entry";
    AgentKnowledge const* fresh = entryOf(scene.knowledge, 1);
    ASSERT_NE(fresh, nullptr);
    EXPECT_EQ(fresh->gathered, 0 * ns);
    EXPECT_FALSE(fresh->tracked_until.has_value());
    EXPECT_FALSE(fresh->seen);
}

TEST(StepKnowledgeTest, OneEntryPerLiveSubjectInAscendingIdNoneForTeammates) {
    StepScene scene;
    scene.world.agents.push_back(agentAt(8, 2, k_far_mm, 30'000));
    scene.world.agents.push_back(agentAt(5, 1, -30'000, 0));
    scene.world.agents.push_back(agentAt(3, 0, k_far_mm, -30'000));
    scene.step();
    std::vector<std::uint64_t> ids;
    for (AgentKnowledge const& e : scene.knowledge.agents) ids.push_back(e.agent_id);
    EXPECT_EQ(ids, (std::vector<std::uint64_t>{1, 3, 8}));
    EXPECT_EQ(scene.knowledge.side, k_side);
    EXPECT_EQ(scene.knowledge.updated_at, scene.world.tick);
}

// Five side sensors at the origin facing +x and ten enemies 60 m out behind one long wall: each
// enemy casts its per-enemy cap of candidate rays, all blocked, more in all than the per-call
// budget.
struct BudgetScene : StepScene {
    BudgetScene() {
        world.agents.clear();
        for (std::uint64_t i = 0; i < 5; ++i) {
            world.agents.push_back(agentAt(100 + i, 1, 0, static_cast<double>(i) * 1000.0));
        }
        for (std::uint64_t i = 0; i < 10; ++i) {
            world.agents.push_back(
                agentAt(1 + i, 2, k_far_mm, -15'000.0 + static_cast<double>(i) * 3000.0));
            knowledge.agents.push_back({.agent_id = 1 + i, .gathered = 0 * ns, .seen = true});
        }
        map.structures.push_back(boxAt(k_far_mm - 5000.0, 0.0, 1000.0, 40'000.0, 8000.0));
    }
};

TEST(StepKnowledgeTest, TheRayBudgetLeavesSomeVerdictsStaleAndTheCursorCyclesThroughAll) {
    BudgetScene scene;
    ASSERT_GE(5 * 2, k_vision_rays_per_agent);
    ASSERT_GT(10 * k_vision_rays_per_agent, k_vision_ray_budget);
    scene.step();
    std::size_t const stale = static_cast<std::size_t>(std::ranges::count_if(
        scene.knowledge.agents, [](AgentKnowledge const& e) { return e.seen; }));
    EXPECT_GT(stale, 0u) << "some entry kept its previous verdict";
    EXPECT_LT(stale, scene.knowledge.agents.size()) << "some entry got a fresh verdict";
    std::uint64_t const first_cursor = scene.knowledge.vision_cursor;
    EXPECT_NE(first_cursor, 0u);

    bool cursor_moved = false;
    for (int s = 0; s < 4; ++s) {
        scene.step();
        cursor_moved = cursor_moved || scene.knowledge.vision_cursor != first_cursor;
    }
    EXPECT_TRUE(cursor_moved);
    for (AgentKnowledge const& e : scene.knowledge.agents) {
        EXPECT_FALSE(e.seen) << "entry " << e.agent_id << " never got a fresh verdict";
    }
}

TEST(StepKnowledgeTest, EqualInputsGiveEqualOutputs) {
    BudgetScene a;
    BudgetScene b;
    for (int s = 0; s < 5; ++s) {
        a.step();
        b.step();
        EXPECT_EQ(a.knowledge, b.knowledge) << "step " << s;
    }
}

TEST(StepKnowledgeTest, ADeadSensorGivesNoVision) {
    StepScene scene;
    scene.world.agents[0].live.vitals.armor = 0;
    scene.step(0 * ns);
    for (int s = 0; s < k_full_decay_steps; ++s) scene.step();
    EXPECT_FALSE(entryOf(scene.knowledge, 1)->seen);
    EXPECT_EQ(entryOf(scene.knowledge, 1)->gathered, 0 * ns);
}

TEST(StepKnowledgeTest, TheStepUsesThisCallsFreshVerdict) {
    StepScene in_view;
    in_view.startWith({.agent_id = 1, .gathered = 0 * ns, .seen = false});
    in_view.step();
    EXPECT_TRUE(entryOf(in_view.knowledge, 1)->seen);
    EXPECT_EQ(entryOf(in_view.knowledge, 1)->gathered, k_period_step);

    StepScene away(std::numbers::pi);
    away.startWith({.agent_id = 1, .gathered = k_info_gathered_max, .seen = true});
    away.step();
    EXPECT_FALSE(entryOf(away.knowledge, 1)->seen);
    EXPECT_EQ(entryOf(away.knowledge, 1)->gathered, k_info_gathered_max - k_period_step);
}

TEST(StepKnowledgeTest, VisionAddsOnTopOfARingsFloor) {
    StepScene scene;
    int const ring_quarters = 2;
    scene.world.agents[1] =
        agentAt(1, 2, mmOf(distanceGiving(k_agent_detection, ring_quarters)), 0);
    scene.startWith(
        {.agent_id = 1, .gathered = k_info_quarter_duration * ring_quarters, .seen = true});
    int const steps_per_quarter = static_cast<int>(k_info_quarter_duration / k_period_step);
    for (int s = 0; s < steps_per_quarter; ++s) scene.step();
    EXPECT_EQ(scene.info()->quarters, ring_quarters + 1);
}

TEST(StepKnowledgeTest, ATrackedEntryKeepsItsSeenUnchanged) {
    StepScene scene;
    scene.world.deployables = {markerTurret(7, 1, 0, 1)};
    scene.startWith({.agent_id = 1, .gathered = 0 * ns, .seen = false});
    scene.step();
    ASSERT_TRUE(scene.info()->tracked);
    EXPECT_FALSE(entryOf(scene.knowledge, 1)->seen) << "in the open and in view, yet unchanged";
}

TEST(StepKnowledgeTest, AnEntryWithAFullFloorKeepsItsSeenUnchanged) {
    StepScene scene;
    scene.world.agents[1] =
        agentAt(1, 2, mmOf(distanceGiving(k_agent_detection, k_info_quarters)), 0);
    scene.startWith({.agent_id = 1, .gathered = 0 * ns, .seen = false});
    scene.step();
    EXPECT_EQ(scene.info()->quarters, k_info_quarters);
    EXPECT_FALSE(entryOf(scene.knowledge, 1)->seen);

    StepScene behind(std::numbers::pi);
    behind.world.agents[1] =
        agentAt(1, 2, -mmOf(distanceGiving(k_agent_detection, k_info_quarters)), 0);
    behind.world.agents[0].live.look.view_yaw = yawToQuantum(0.0);
    behind.startWith({.agent_id = 1, .gathered = 0 * ns, .seen = true});
    behind.step();
    EXPECT_TRUE(entryOf(behind.knowledge, 1)->seen) << "behind the sensor, yet unchanged";
}

// More in-cone sensors on one walled enemy (1) than one call's budget could cast for it, and open
// enemies beside it.
struct CapScene : StepScene {
    int sensors = k_vision_ray_budget / 2 + 1;
    CapScene() {
        world.agents.clear();
        for (int i = 0; i < sensors; ++i) {
            world.agents.push_back(
                agentAt(100 + static_cast<std::uint64_t>(i), 1, 0, static_cast<double>(i) * 500.0));
        }
        world.agents.push_back(agentAt(1, 2, k_far_mm, 0));
        knowledge.agents.push_back({.agent_id = 1, .gathered = 0 * ns, .seen = true});
        for (std::uint64_t i = 0; i < 6; ++i) {
            double const y =
                (i % 2 == 0 ? 1.0 : -1.0) * (15'000.0 + static_cast<double>(i) * 2000.0);
            world.agents.push_back(agentAt(2 + i, 2, k_far_mm, y));
            knowledge.agents.push_back({.agent_id = 2 + i, .gathered = 0 * ns, .seen = false});
        }
        map.structures.push_back(boxAt(k_far_mm - 3000.0, 0.0, 500.0, 6000.0, 8000.0));
    }
};

TEST(StepKnowledgeTest, AWalledEnemyWithManyCandidatesGetsAFreshVerdictInOneCall) {
    CapScene scene;
    ASSERT_GT(scene.sensors * 2, k_vision_rays_per_agent);
    ASSERT_GT(scene.sensors * 2, k_vision_ray_budget);
    scene.step();
    EXPECT_FALSE(entryOf(scene.knowledge, 1)->seen);
}

TEST(StepKnowledgeTest, AWalledEnemyWithManyCandidatesDoesNotStallTheOthers) {
    CapScene scene;
    for (int s = 0; s < 3; ++s) scene.step();
    for (std::uint64_t id = 2; id < 8; ++id) {
        EXPECT_TRUE(entryOf(scene.knowledge, id)->seen) << id;
    }
    EXPECT_FALSE(entryOf(scene.knowledge, 1)->seen);
}

// --- stepKnowledge: a flag's carrier ---

// `flag` in the hands of `holder`.
FlagState carriedBy(FlagState flag, std::uint64_t holder) {
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = holder;
    return flag;
}

// A StepScene whose sensor looks away from the enemy, so nothing but a flag tells of it; the flags'
// stand is beyond its own sphere's reach. A teamless scene has both agents on team 0.
struct CarrierScene : StepScene {
    explicit CarrierScene(KnowledgeSide side = k_side) : StepScene(std::numbers::pi) {
        knowledge.side = side;
        if (side.team_id != 0) return;
        for (PlayerState& agent : world.agents) agent.spawn.team_id = 0;
    }
    static FlagState flag(std::uint8_t team) {
        return flagOf(team, -2.0 * mmOf(k_flag_stand_detection.sparse_range), 0);
    }
};

TEST(StepKnowledgeFlagCarrierTest, AnUnseenEnemyWithAnyTeamsFlagIsFullyKnownButNotTracked) {
    for (KnowledgeSide const side : {k_side, KnowledgeSide{0, 0}}) {
        for (std::uint8_t const flag_team : {std::uint8_t{1}, std::uint8_t{2}, std::uint8_t{0}}) {
            SCOPED_TRACE(testing::Message()
                         << "side " << int{side.team_id} << ", flag " << int{flag_team});
            CarrierScene scene(side);
            scene.world.flags = {CarrierScene::flag(flag_team)};
            ASSERT_EQ(sphereQuarters(scene.world, side, scene.world.agents[1]), 0) << "test setup";
            scene.step();
            ASSERT_EQ(scene.info(), (AgentInfo{0, false})) << "test setup: unknown without it";

            scene.world.flags = {carriedBy(CarrierScene::flag(flag_team), 1)};
            scene.step(0 * ns);
            ASSERT_NE(entryOf(scene.knowledge, 1), nullptr);
            EXPECT_EQ(entryOf(scene.knowledge, 1)->gathered, k_info_gathered_max);
            EXPECT_FALSE(entryOf(scene.knowledge, 1)->tracked_until.has_value());
            EXPECT_EQ(scene.info(), (AgentInfo{k_info_quarters, false}));
        }
    }
}

TEST(StepKnowledgeFlagCarrierTest, ACarrierStaysFullyKnownForAsLongAsItCarries) {
    CarrierScene scene;
    scene.world.flags = {carriedBy(CarrierScene::flag(1), 1)};
    for (int s = 0; s < k_full_decay_steps; ++s) {
        scene.step();
        ASSERT_EQ(scene.info(), (AgentInfo{k_info_quarters, false})) << "step " << s;
    }
}

TEST(StepKnowledgeFlagCarrierTest, TheHolderOfAFlagThatIsNotCarriedIsNotKnown) {
    for (FlagPhase const phase : {FlagPhase::k_home, FlagPhase::k_flying, FlagPhase::k_dropped}) {
        CarrierScene scene;
        FlagState flag = carriedBy(CarrierScene::flag(1), 1);
        flag.live.phase = phase;
        scene.world.flags = {flag};
        scene.step();
        EXPECT_EQ(scene.info(), (AgentInfo{0, false})) << static_cast<int>(phase);
    }
}

TEST(StepKnowledgeFlagCarrierTest, OnlyTheCarrierIsKnownNotTheEnemyBesideIt) {
    CarrierScene scene;
    scene.world.agents.push_back(agentAt(2, 2, k_far_mm, 2000));
    scene.world.flags = {CarrierScene::flag(2), carriedBy(CarrierScene::flag(1), 2)};
    scene.step();
    EXPECT_EQ(scene.info(1), (AgentInfo{0, false}));
    EXPECT_EQ(scene.info(2), (AgentInfo{k_info_quarters, false}));
}

TEST(StepKnowledgeFlagCarrierTest, AgentZeroIsAValidCarrier) {
    CarrierScene scene;
    scene.world.agents = {agentAt(3, 1, 0, 0, std::numbers::pi), agentAt(0, 2, k_far_mm, 0)};
    scene.world.flags = {CarrierScene::flag(1)};
    scene.step();
    ASSERT_EQ(scene.info(), (AgentInfo{0, false})) << "nobody carries it";
    scene.world.flags = {carriedBy(CarrierScene::flag(1), 0)};
    scene.step();
    EXPECT_EQ(scene.info(), (AgentInfo{k_info_quarters, false}));
}

TEST(StepKnowledgeFlagCarrierTest, ADeadEnemyNamedAsHolderHasNoEntry) {
    CarrierScene scene;
    scene.world.flags = {carriedBy(CarrierScene::flag(1), 1)};
    scene.world.agents[1].live.vitals.armor = 0;
    scene.step();
    EXPECT_EQ(entryOf(scene.knowledge, 1), nullptr);
}

TEST(StepKnowledgeFlagCarrierTest, ATeammateWithAFlagStillHasNoEntry) {
    CarrierScene scene;
    scene.world.agents.push_back(agentAt(5, 1, k_far_mm, 2000));
    scene.world.flags = {carriedBy(CarrierScene::flag(2), 5)};
    scene.step();
    EXPECT_EQ(entryOf(scene.knowledge, 5), nullptr);
    EXPECT_EQ(scene.info(2), std::nullopt);
}

TEST(StepKnowledgeFlagCarrierTest, OnceTheFlagIsDroppedOneQuarterDrainsPerQuarterDuration) {
    CarrierScene scene;
    scene.world.flags = {carriedBy(CarrierScene::flag(1), 1)};
    scene.step();
    ASSERT_EQ(scene.info(), (AgentInfo{k_info_quarters, false}));
    scene.world.flags[0].live.phase = FlagPhase::k_dropped;
    int const steps_per_quarter = static_cast<int>(k_info_quarter_duration / k_period_step);
    for (int q = k_info_quarters - 1; q >= 0; --q) {
        for (int s = 0; s < steps_per_quarter; ++s) scene.step();
        EXPECT_EQ(scene.info(), (AgentInfo{static_cast<std::uint8_t>(q), false}));
    }
}

TEST(StepKnowledgeFlagCarrierTest, ACarriersSeenVerdictIsLeftUnchanged) {
    for (bool const seen : {false, true}) {
        CarrierScene scene;
        scene.startWith({.agent_id = 1, .gathered = 0 * ns, .seen = seen});
        scene.world.flags = {carriedBy(CarrierScene::flag(1), 1)};
        // Facing the enemy exactly when the held verdict says unseen: a fresh one would differ.
        scene.world.agents[0].live.look.view_yaw = yawToQuantum(seen ? std::numbers::pi : 0.0);
        scene.step();
        EXPECT_EQ(entryOf(scene.knowledge, 1)->seen, seen);
    }
}

// --- KnowledgeTracker ---

TEST(KnowledgeTrackerTest, TheFirstUpdateStepsOnce) {
    StepScene scene;
    KnowledgeTracker tracker;
    EXPECT_EQ(tracker.steps(), 0u);
    TeamKnowledge const& k = tracker.update(scene.world, scene.map, k_side);
    EXPECT_EQ(tracker.steps(), 1u);
    EXPECT_EQ(k.side, k_side);
    EXPECT_EQ(k.updated_at, scene.world.tick);
    EXPECT_NE(entryOf(k, 1), nullptr);
}

TEST(KnowledgeTrackerTest, UpdatesWithinThePeriodDoNotStepReachingItDoes) {
    StepScene scene;
    KnowledgeTracker tracker;
    TeamKnowledge const first = tracker.update(scene.world, scene.map, k_side);
    scene.world.tick = scene.world.tick + (k_knowledge_period - std::int64_t{1} * ns);
    EXPECT_EQ(tracker.update(scene.world, scene.map, k_side), first);
    EXPECT_EQ(tracker.steps(), 1u);
    scene.world.tick = first.updated_at + k_knowledge_period;
    TeamKnowledge const& second = tracker.update(scene.world, scene.map, k_side);
    EXPECT_EQ(tracker.steps(), 2u);
    EXPECT_EQ(second.updated_at, scene.world.tick);
}

TEST(KnowledgeTrackerTest, ADifferentSideStartsOver) {
    StepScene scene;
    KnowledgeTracker tracker;
    (void)tracker.update(scene.world, scene.map, k_side);
    KnowledgeSide const other{2, 1};
    TeamKnowledge const& k = tracker.update(scene.world, scene.map, other);
    EXPECT_EQ(tracker.steps(), 2u);
    EXPECT_EQ(k.side, other);
    EXPECT_EQ(entryOf(k, 1), nullptr) << "agent 1 is on team 2";
    EXPECT_NE(entryOf(k, 0), nullptr);
}

TEST(KnowledgeTrackerTest, AnEarlierTickStartsOver) {
    StepScene scene;
    KnowledgeTracker tracker;
    for (int s = 0; s < 10; ++s) {
        (void)tracker.update(scene.world, scene.map, k_side);
        scene.world.tick = scene.world.tick + k_knowledge_period;
    }
    std::uint64_t const before = tracker.steps();
    ASSERT_GT(entryOf(tracker.update(scene.world, scene.map, k_side), 1)->gathered, 0 * ns);
    scene.world.tick = k_t0;
    TeamKnowledge const& k = tracker.update(scene.world, scene.map, k_side);
    EXPECT_EQ(tracker.steps(), before + 2);
    EXPECT_EQ(k.updated_at, k_t0);
    EXPECT_EQ(entryOf(k, 1)->gathered, 0 * ns) << "started over with dt 0";
}

TEST(KnowledgeTrackerTest, ResetStartsOverAndKeepsTheStepCount) {
    StepScene scene;
    KnowledgeTracker tracker;
    for (int s = 0; s < 10; ++s) {
        (void)tracker.update(scene.world, scene.map, k_side);
        scene.world.tick = scene.world.tick + k_knowledge_period;
    }
    std::uint64_t const before = tracker.steps();
    tracker.reset();
    EXPECT_EQ(tracker.steps(), before);
    TeamKnowledge const& k = tracker.update(scene.world, scene.map, k_side);
    EXPECT_EQ(tracker.steps(), before + 1);
    EXPECT_EQ(entryOf(k, 1)->gathered, 0 * ns) << "started over with dt 0";
}

// --- KnowledgeTracker::due and held ---

void expectDueAgreesWithUpdate(KnowledgeTracker* tracker, StepScene const& scene,
                               KnowledgeSide side) {
    bool const due = tracker->due(scene.world.tick, side);
    std::uint64_t const before = tracker->steps();
    (void)tracker->update(scene.world, scene.map, side);
    EXPECT_EQ(due, tracker->steps() == before + 1);
}

TEST(KnowledgeTrackerTest, DueAgreesWithUpdateInEveryCase) {
    StepScene scene;
    KnowledgeTracker tracker;
    SCOPED_TRACE("first use");
    EXPECT_TRUE(tracker.due(scene.world.tick, k_side));
    expectDueAgreesWithUpdate(&tracker, scene, k_side);

    TickPoint const start = scene.world.tick;
    scene.world.tick = start + (k_knowledge_period - std::int64_t{1} * ns);
    EXPECT_FALSE(tracker.due(scene.world.tick, k_side)) << "within the period";
    expectDueAgreesWithUpdate(&tracker, scene, k_side);

    scene.world.tick = start + k_knowledge_period;
    EXPECT_TRUE(tracker.due(scene.world.tick, k_side)) << "at the period";
    expectDueAgreesWithUpdate(&tracker, scene, k_side);

    KnowledgeSide const other{2, 1};
    EXPECT_TRUE(tracker.due(scene.world.tick, other)) << "a different side";
    expectDueAgreesWithUpdate(&tracker, scene, other);

    scene.world.tick = start;
    EXPECT_TRUE(tracker.due(scene.world.tick, other)) << "an earlier tick";
    expectDueAgreesWithUpdate(&tracker, scene, other);

    tracker.reset();
    EXPECT_TRUE(tracker.due(scene.world.tick, other)) << "after reset";
    expectDueAgreesWithUpdate(&tracker, scene, other);
}

TEST(KnowledgeTrackerTest, DueChangesNothing) {
    StepScene scene;
    KnowledgeTracker tracker;
    TeamKnowledge const first = tracker.update(scene.world, scene.map, k_side);
    (void)tracker.due(scene.world.tick + k_knowledge_period, KnowledgeSide{2, 1});
    (void)tracker.due(scene.world.tick + k_knowledge_period, k_side);
    EXPECT_EQ(tracker.steps(), 1u);
    ASSERT_NE(tracker.held(), nullptr);
    EXPECT_EQ(*tracker.held(), first);
}

TEST(KnowledgeTrackerTest, HeldIsWhatTheLastUpdateReturnedAndNothingBeforeOrAfterReset) {
    StepScene scene;
    KnowledgeTracker tracker;
    EXPECT_EQ(tracker.held(), nullptr);
    TeamKnowledge const& k = tracker.update(scene.world, scene.map, k_side);
    ASSERT_NE(tracker.held(), nullptr);
    EXPECT_EQ(*tracker.held(), k);
    tracker.reset();
    EXPECT_EQ(tracker.held(), nullptr);
}

// --- knowledgeDue: the pure due rule a tracker and the knowledge worker share. ---

TEST(KnowledgeDueTest, NothingHeldIsDue) { EXPECT_TRUE(knowledgeDue(nullptr, k_t0, k_side)); }

TEST(KnowledgeDueTest, AnotherSideIsDue) {
    TeamKnowledge const held{k_side, k_t0, {}, 0};
    EXPECT_TRUE(knowledgeDue(&held, k_t0, KnowledgeSide{2, 1}));
    EXPECT_TRUE(knowledgeDue(&held, k_t0, KnowledgeSide{0, 7}));
}

TEST(KnowledgeDueTest, ATickBeforeTheHeldUpdateIsDue) {
    TeamKnowledge const held{k_side, k_t0, {}, 0};
    EXPECT_TRUE(knowledgeDue(&held, k_t0 - std::int64_t{1} * ns, k_side));
}

TEST(KnowledgeDueTest, ExactlyOnePeriodLaterIsDueOneTickLessIsNot) {
    TeamKnowledge const held{k_side, k_t0, {}, 0};
    EXPECT_FALSE(knowledgeDue(&held, k_t0, k_side));
    EXPECT_FALSE(knowledgeDue(&held, k_t0 + (k_knowledge_period - std::int64_t{1} * ns), k_side));
    EXPECT_TRUE(knowledgeDue(&held, k_t0 + k_knowledge_period, k_side));
    EXPECT_TRUE(knowledgeDue(&held, k_t0 + k_knowledge_period * 3, k_side));
}

TEST(KnowledgeDueTest, AgreesWithTheTrackersDue) {
    StepScene scene;
    KnowledgeTracker tracker;
    EXPECT_EQ(tracker.due(scene.world.tick, k_side),
              knowledgeDue(tracker.held(), scene.world.tick, k_side));
    (void)tracker.update(scene.world, scene.map, k_side);
    for (NanosecondI64 dt :
         {NanosecondI64{0 * ns}, k_knowledge_period - std::int64_t{1} * ns, k_knowledge_period}) {
        TickPoint const tick = scene.world.tick + dt;
        for (KnowledgeSide side : {k_side, KnowledgeSide{2, 1}}) {
            EXPECT_EQ(tracker.due(tick, side), knowledgeDue(tracker.held(), tick, side));
        }
    }
}

}  // namespace
}  // namespace unbound::visibility
