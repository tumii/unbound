/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// flagLineClear on hand-built maps, the line rule inside resolveFlagTouches (capture, grab,
// return), and a stepWorld smoke of a grab through a stand deck. Every structure is placed
// relative to the agent's core and the pole as flag_line.hpp defines them, never at a coordinate
// the implementation happens to produce.
#include "src/unbound/physics/flag_line.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "src/unbound/physics/flag_step.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/world.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits_all = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

Vec3Point<ExactLength> pointAt(double x_mm, double y_mm, double z_mm) {
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                  exactLengthFromMm(std::llround(y_mm)),
                                  exactLengthFromMm(std::llround(z_mm))};
}

PlayerState agentAt(std::uint64_t id, suit::SuitType s, double x_mm, double y_mm, double z_mm,
                    std::uint8_t team = 2) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = s;
    p.spawn.team_id = team;
    p.live.vitals.energy = suit::describe(s).energy;
    p.live.vitals.armor = suit::describe(s).armor;
    p.live.arm.item = ArmItem::k_grenade;
    p.live.body.grounded = true;
    p.live.body.position = pointAt(x_mm, y_mm, z_mm);
    p.live.body.prev_position = p.live.body.position;
    return p;
}

// The top of the agent's core segment above its feet: r + s of suitCapsule.
double coreTopAboveFeetMm(suit::SuitType s) {
    Capsule const c = suitCapsule(s);
    return (c.radius_mm + c.segment_length_mm).numerical_value_in(mm);
}

double coreBottomAboveFeetMm(suit::SuitType s) {
    return suitCapsule(s).radius_mm.numerical_value_in(mm);
}

double poleTopAboveBaseMm() { return k_flag_pole_height_mm.numerical_value_in(mm); }

// A box spanning z in [z_bottom, z_top].
StructurePrimitive box(double cx, double cy, double half_x, double half_y, double z_bottom,
                       double z_top) {
    StructurePrimitive b;
    b.kind = StructureKind::k_box;
    b.center_x_mm = cx;
    b.center_y_mm = cy;
    b.center_z_mm = (z_bottom + z_top) / 2.0;
    b.half_x_mm = half_x;
    b.half_y_mm = half_y;
    b.half_z_mm = (z_top - z_bottom) / 2.0;
    return b;
}

GameMap floorWith(std::vector<StructurePrimitive> const& boxes) {
    GameMap map = flatFloor();
    for (StructurePrimitive const& b : boxes) map.structures.push_back(b);
    return map;
}

// --- flagLineClear ------------------------------------------------------------------------------

TEST(FlagLineClearTest, OpenFloorIsClearAtEveryDistanceInsideTheTouchRadiusForEverySuit) {
    GameMap const map = flatFloor();
    double const radius = k_flag_grab_radius_mm.numerical_value_in(mm);
    for (suit::SuitType const s : k_suits_all) {
        for (double const dist : {0.0, 0.25 * radius, 0.5 * radius, radius - 50.0, radius}) {
            PlayerState const a = agentAt(1, s, dist, 0.0, 0.0);
            EXPECT_TRUE(flagLineClear(map, a, pointAt(0.0, 0.0, 0.0)))
                << suit::name(s) << " at " << dist << " mm";
            PlayerState const diag = agentAt(1, s, dist * 0.6, -dist * 0.8, 0.0);
            EXPECT_TRUE(flagLineClear(map, diag, pointAt(0.0, 0.0, 0.0)))
                << suit::name(s) << " diagonal at " << dist << " mm";
        }
    }
}

// The flag rests on a step's top; the agent stands on the floor beside the step with its core
// top between the step's top and the pole's lifted bottom, so the line runs above the step.
TEST(FlagLineClearTest, AFlagRestingOnASolidTopDoesNotReadThatTopAsCover) {
    for (suit::SuitType const s : k_suits_all) {
        double const step_top = coreTopAboveFeetMm(s) - 0.5 * k_flag_line_base_lift_mm;
        GameMap const map = floorWith({box(0.0, 0.0, 400.0, 400.0, 0.0, step_top)});
        PlayerState const a = agentAt(1, s, 1000.0, 0.0, 0.0);
        EXPECT_TRUE(flagLineClear(map, a, pointAt(0.0, 0.0, step_top))) << suit::name(s);
    }
    // And the flag's own floor never blocks an agent standing next to it.
    for (suit::SuitType const s : k_suits_all) {
        EXPECT_TRUE(
            flagLineClear(flatFloor(), agentAt(1, s, 700.0, 0.0, 0.0), pointAt(0.0, 0.0, 0.0)))
            << suit::name(s);
    }
}

// The flag sits on a deck above the agent's head (core wholly below the pole).
TEST(FlagLineClearTest, ASlabBetweenAnAgentBelowAndTheFlagBlocksAndMovedAsideIsClear) {
    for (suit::SuitType const s : k_suits_all) {
        double const deck_bottom = coreTopAboveFeetMm(s) + 200.0;
        double const deck_top = deck_bottom + 1000.0;
        ASSERT_LT(coreTopAboveFeetMm(s), deck_top + k_flag_line_base_lift_mm)
            << "test setup: the core lies wholly below the pole";
        PlayerState const a = agentAt(1, s, 0.0, 0.0, 0.0);
        Vec3Point<ExactLength> const base = pointAt(500.0, 0.0, deck_top);
        EXPECT_FALSE(flagLineClear(
            floorWith({box(500.0, 0.0, 1000.0, 1000.0, deck_bottom, deck_top)}), a, base))
            << suit::name(s);
        EXPECT_TRUE(flagLineClear(
            floorWith({box(6000.0, 0.0, 1000.0, 1000.0, deck_bottom, deck_top)}), a, base))
            << suit::name(s);
    }
}

TEST(FlagLineClearTest, AWallAcrossALevelLineBlocksAndTheSameWallBesideItIsClear) {
    double const pole_top = poleTopAboveBaseMm();
    for (suit::SuitType const s : k_suits_all) {
        PlayerState const a = agentAt(1, s, -1000.0, 0.0, 0.0);
        Vec3Point<ExactLength> const base = pointAt(1000.0, 0.0, 0.0);
        EXPECT_FALSE(
            flagLineClear(floorWith({box(0.0, 0.0, 75.0, 2000.0, 0.0, pole_top)}), a, base))
            << suit::name(s);
        EXPECT_TRUE(
            flagLineClear(floorWith({box(0.0, 3000.0, 75.0, 500.0, 0.0, pole_top)}), a, base))
            << suit::name(s);
    }
}

TEST(FlagLineClearTest, AnAgentWhollyAboveThePoleIsClearInOpenAirAndBlockedByASlabBetween) {
    double const pole_top = poleTopAboveBaseMm();
    for (suit::SuitType const s : k_suits_all) {
        double const feet_z = pole_top + 500.0;
        ASSERT_GT(feet_z + coreBottomAboveFeetMm(s), pole_top) << "test setup: core above pole";
        PlayerState const a = agentAt(1, s, 0.0, 0.0, feet_z);
        Vec3Point<ExactLength> const base = pointAt(1000.0, 0.0, 0.0);
        EXPECT_TRUE(flagLineClear(flatFloor(), a, base)) << suit::name(s);
        GameMap const slab =
            floorWith({box(500.0, 0.0, 2500.0, 2500.0, pole_top + 100.0, pole_top + 400.0)});
        EXPECT_FALSE(flagLineClear(slab, a, base)) << suit::name(s);
    }
}

// On the pole's axis with overlapping heights the two line ends coincide (d < 1 mm): clear, even
// with a solid all around.
TEST(FlagLineClearTest, AnAgentOnThePoleAxisAtOverlappingHeightsIsClear) {
    for (suit::SuitType const s : k_suits_all) {
        PlayerState const a = agentAt(1, s, 300.0, -200.0, 0.0);
        Vec3Point<ExactLength> const base = pointAt(300.0, -200.0, 0.0);
        EXPECT_TRUE(flagLineClear(flatFloor(), a, base)) << suit::name(s);
        GameMap const enclosed =
            floorWith({box(300.0, -200.0, 2000.0, 2000.0, 0.0, poleTopAboveBaseMm() + 1000.0)});
        EXPECT_TRUE(flagLineClear(enclosed, a, base)) << suit::name(s);
    }
}

// A floor flat at z = 0 except for a plateau ridge across x in [1000, 1500] mm at `crest_mm`, on
// a 500 mm grid (16 m x 16 m, centred on the origin).
GameMap ridgeMap(double crest_mm) {
    constexpr std::uint32_t k_n = 33;
    constexpr double k_cell = 500.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [crest_mm](double x_mm, double) {
            return x_mm >= 999.0 && x_mm <= 1501.0 ? crest_mm : 0.0;
        }));
    buildRegionIndex(&map);
    return map;
}

TEST(FlagLineClearTest, ATerrainRidgeBetweenAgentAndFlagBlocks) {
    for (suit::SuitType const s : k_suits_all) {
        PlayerState const a = agentAt(1, s, 0.0, 0.0, 0.0);
        Vec3Point<ExactLength> const base = pointAt(2500.0, 0.0, 0.0);
        EXPECT_TRUE(flagLineClear(ridgeMap(0.0), a, base)) << suit::name(s) << ": flat ground";
        EXPECT_FALSE(flagLineClear(ridgeMap(poleTopAboveBaseMm() + 500.0), a, base))
            << suit::name(s);
    }
}

// --- resolveFlagTouches -------------------------------------------------------------------------

// The flag sits on a 1 m deck whose top is `k_deck_top` above the floor; the agent stands on the
// floor under the deck, inside the touch cylinder (500 mm horizontally, dz = k_deck_top).
constexpr double k_deck_top = 2900.0;
constexpr double k_flag_x = 500.0;

GameMap deckMap() {
    return floorWith({box(k_flag_x, 0.0, 1000.0, 1000.0, k_deck_top - 1000.0, k_deck_top)});
}

Vec3Point<ExactLength> deckFlagPoint() { return pointAt(k_flag_x, 0.0, k_deck_top); }

FlagState flagOf(std::uint8_t team, FlagPhase phase) {
    FlagState f;
    f.spawn.team_id = team;
    f.spawn.stand = phase == FlagPhase::k_home ? deckFlagPoint() : pointAt(-6000.0, 6000.0, 0.0);
    f.live.position = deckFlagPoint();
    f.live.phase = phase;
    return f;
}

struct TouchOutcome {
    WorldState world;
    WorldStepEvents events;
};

TouchOutcome resolve(GameMap const& map, WorldState world) {
    TouchOutcome out{std::move(world), {}};
    resolveFlagTouches(map, &out.world, &out.events);
    return out;
}

void expectNothingHappened(TouchOutcome const& got, WorldState const& before, char const* what) {
    EXPECT_TRUE(got.events.flags.empty()) << what;
    EXPECT_TRUE(got.events.flag_presentation.empty()) << what;
    ASSERT_EQ(got.world.flags.size(), before.flags.size()) << what;
    for (std::size_t i = 0; i < before.flags.size(); ++i) {
        EXPECT_EQ(got.world.flags[i].live.phase, before.flags[i].live.phase) << what;
        EXPECT_EQ(got.world.flags[i].live.holder, before.flags[i].live.holder) << what;
        EXPECT_EQ(toMillimeters(got.world.flags[i].live.position.x),
                  toMillimeters(before.flags[i].live.position.x))
            << what;
        EXPECT_EQ(toMillimeters(got.world.flags[i].live.position.z),
                  toMillimeters(before.flags[i].live.position.z))
            << what;
    }
    ASSERT_EQ(got.world.agents.size(), before.agents.size()) << what;
    for (std::size_t i = 0; i < before.agents.size(); ++i)
        EXPECT_EQ(got.world.agents[i].live.arm.item, before.agents[i].live.arm.item) << what;
}

TEST(ResolveFlagTouchesLineTest, TheDeckSetupIsInsideTheTouchCylinderAndUnderTheDeck) {
    double const dz = k_deck_top;
    ASSERT_LE(dz, k_flag_grab_half_height_mm.numerical_value_in(mm));
    ASSERT_LE(k_flag_x, k_flag_grab_radius_mm.numerical_value_in(mm));
    ASSERT_LT(coreTopAboveFeetMm(suit::SuitType::k_light), k_deck_top - 1000.0);
}

void expectGrabBlockedThenAllowed(FlagPhase phase, FlagEventOrigin origin) {
    WorldState w;
    w.agents = {agentAt(1, suit::SuitType::k_light, 0.0, 0.0, 0.0, 2)};
    w.flags = {flagOf(1, phase)};

    TouchOutcome const blocked = resolve(deckMap(), w);
    expectNothingHappened(blocked, w, "grab under the deck");

    TouchOutcome const open = resolve(flatFloor(), w);
    EXPECT_EQ(open.world.flags[0].live.phase, FlagPhase::k_carried);
    EXPECT_EQ(open.world.flags[0].live.holder, 1u);
    EXPECT_EQ(open.world.agents[0].live.arm.item, ArmItem::k_flag);
    ASSERT_EQ(open.events.flags.size(), 1u);
    EXPECT_EQ(open.events.flags[0].kind, FlagEventKind::k_grabbed);
    EXPECT_EQ(open.events.flags[0].origin, origin);
}

TEST(ResolveFlagTouchesLineTest, AGrabOfAHomeFlagThroughADeckIsRefusedAndAllowedWithoutIt) {
    expectGrabBlockedThenAllowed(FlagPhase::k_home, FlagEventOrigin::k_stand);
}

TEST(ResolveFlagTouchesLineTest, AGrabOfADroppedFlagThroughADeckIsRefusedAndAllowedWithoutIt) {
    expectGrabBlockedThenAllowed(FlagPhase::k_dropped, FlagEventOrigin::k_ground);
}

TEST(ResolveFlagTouchesLineTest, ACatchOfAFlyingFlagThroughADeckIsRefusedAndAllowedWithoutIt) {
    expectGrabBlockedThenAllowed(FlagPhase::k_flying, FlagEventOrigin::k_air);
}

TEST(ResolveFlagTouchesLineTest, AReturnThroughADeckIsRefusedAndAllowedWithoutIt) {
    for (auto const [phase, origin] : {std::pair{FlagPhase::k_dropped, FlagEventOrigin::k_ground},
                                       std::pair{FlagPhase::k_flying, FlagEventOrigin::k_air}}) {
        WorldState w;
        w.agents = {agentAt(7, suit::SuitType::k_light, 0.0, 0.0, 0.0, 1)};
        w.flags = {flagOf(1, phase)};

        TouchOutcome const blocked = resolve(deckMap(), w);
        expectNothingHappened(blocked, w, "return under the deck");

        TouchOutcome const open = resolve(flatFloor(), w);
        EXPECT_EQ(open.world.flags[0].live.phase, FlagPhase::k_home);
        ASSERT_EQ(open.events.flags.size(), 1u);
        EXPECT_EQ(open.events.flags[0].kind, FlagEventKind::k_returned);
        EXPECT_EQ(open.events.flags[0].agent, 7u);
        EXPECT_EQ(open.events.flags[0].origin, origin);
    }
}

TEST(ResolveFlagTouchesLineTest, ACaptureThroughADeckIsRefusedAndAllowedWithoutIt) {
    WorldState w;
    PlayerState carrier = agentAt(4, suit::SuitType::k_light, 0.0, 0.0, 0.0, 1);
    carrier.live.arm.item = ArmItem::k_flag;
    carrier.live.arm.items_ready = 1;
    w.agents = {carrier};
    FlagState enemy = flagOf(2, FlagPhase::k_carried);
    enemy.spawn.stand = pointAt(6000.0, 6000.0, 0.0);
    enemy.live.position = carrier.live.body.position;
    enemy.live.holder = 4;
    w.flags = {flagOf(1, FlagPhase::k_home), enemy};

    TouchOutcome const blocked = resolve(deckMap(), w);
    expectNothingHappened(blocked, w, "capture under the deck");

    TouchOutcome const open = resolve(flatFloor(), w);
    EXPECT_EQ(open.world.flags[1].live.phase, FlagPhase::k_home);
    EXPECT_NE(open.world.agents[0].live.arm.item, ArmItem::k_flag);
    ASSERT_EQ(open.events.flags.size(), 1u);
    EXPECT_EQ(open.events.flags[0].kind, FlagEventKind::k_captured);
    EXPECT_EQ(open.events.flags[0].agent, 4u);
}

// Acceptance: a flying flag behind a structure wall, inside the touch cylinder, is not caught.
TEST(ResolveFlagTouchesLineTest, AFlyingFlagBehindAWallInsideTheTouchCylinderIsNotCaught) {
    WorldState w;
    w.agents = {agentAt(1, suit::SuitType::k_light, -600.0, 0.0, 0.0, 2)};
    FlagState f;
    f.spawn.team_id = 1;
    f.spawn.stand = pointAt(-6000.0, 6000.0, 0.0);
    f.live.position = pointAt(600.0, 0.0, 0.0);
    f.live.phase = FlagPhase::k_flying;
    w.flags = {f};

    GameMap const walled =
        floorWith({box(0.0, 0.0, 50.0, 2000.0, 0.0, poleTopAboveBaseMm() + 1000.0)});
    expectNothingHappened(resolve(walled, w), w, "catch through a wall");
    EXPECT_EQ(resolve(flatFloor(), w).world.flags[0].live.phase, FlagPhase::k_carried)
        << "without the wall the same flag is caught";
}

TEST(ResolveFlagTouchesLineTest, AnEnemyStandingOnTheStandBetweenDoesNotBlockAGrab) {
    WorldState w;
    // The defender comes first in vector order and stands on its own home stand, on the line.
    PlayerState defender = agentAt(2, suit::SuitType::k_heavy, 500.0, 0.0, 0.0, 1);
    PlayerState grabber = agentAt(1, suit::SuitType::k_light, 1000.0, 0.0, 0.0, 2);
    w.agents = {defender, grabber};
    FlagState f;
    f.spawn.team_id = 1;
    f.spawn.stand = pointAt(0.0, 0.0, 0.0);
    f.live.position = f.spawn.stand;
    f.live.phase = FlagPhase::k_home;
    w.flags = {f};

    TouchOutcome const got = resolve(flatFloor(), w);
    EXPECT_EQ(got.world.flags[0].live.phase, FlagPhase::k_carried);
    EXPECT_EQ(got.world.flags[0].live.holder, 1u);
}

TEST(ResolveFlagTouchesLineTest, ADeployableOnTheLineDoesNotBlockAGrab) {
    WorldState w;
    w.agents = {agentAt(1, suit::SuitType::k_light, 1200.0, 0.0, 0.0, 2)};
    FlagState f;
    f.spawn.team_id = 1;
    f.spawn.stand = pointAt(0.0, 0.0, 0.0);
    f.live.position = f.spawn.stand;
    f.live.phase = FlagPhase::k_home;
    w.flags = {f};
    DeployableState d;
    d.spawn.id = 50;
    d.spawn.kind = DeployableKind::k_box;
    d.spawn.half_extents =
        Vec3<ExactLength>{exactLengthFromMm(300), exactLengthFromMm(1000), exactLengthFromMm(1500)};
    d.live.center = pointAt(600.0, 0.0, 1500.0);
    w.deployables = {d};

    TouchOutcome const got = resolve(flatFloor(), w);
    EXPECT_EQ(got.world.flags[0].live.phase, FlagPhase::k_carried);
    EXPECT_EQ(got.world.flags[0].live.holder, 1u);
}

// --- smoke: stepWorld ---------------------------------------------------------------------------

constexpr double k_stand_deck_top = 2900.0;

GameMap standDeckMap() {
    return floorWith({box(0.0, 0.0, 2000.0, 2000.0, k_stand_deck_top - 1000.0, k_stand_deck_top)});
}

WorldState standWorld(double agent_x_mm, double agent_z_mm) {
    WorldState w;
    FlagState f;
    f.spawn.team_id = 1;
    f.spawn.stand = pointAt(0.0, 0.0, k_stand_deck_top);
    f.live.position = f.spawn.stand;
    f.live.phase = FlagPhase::k_home;
    w.flags = {f};
    w.agents = {agentAt(1, suit::SuitType::k_light, agent_x_mm, 0.0, agent_z_mm, 2)};
    return w;
}

bool stepAndSeeGrab(WorldState* w, GameMap const& map, int ticks, int* first_tick) {
    WorldInput input;
    input.agent_inputs = {AgentInput(PlayerInputState{})};
    for (int t = 0; t < ticks; ++t) {
        WorldStepEvents events;
        *w = stepWorld(*w, input, map, nullptr, &events);
        for (FlagEvent const& e : events.flags) {
            if (e.kind == FlagEventKind::k_grabbed) {
                *first_tick = t;
                return true;
            }
        }
    }
    return false;
}

TEST(FlagLineSmokeTest, NoGrabThroughAStandDeckAndAGrabOnTheDeckBesideTheFlag) {
    GameMap const map = standDeckMap();
    ASSERT_LT(coreTopAboveFeetMm(suit::SuitType::k_light), k_stand_deck_top - 1000.0)
        << "test setup: the agent fits under the deck";

    WorldState under = standWorld(800.0, k_stand_deck_top - 2900.0);
    int tick = -1;
    EXPECT_FALSE(stepAndSeeGrab(&under, map, 10, &tick)) << "grabbed through the deck";
    ASSERT_EQ(under.flags.size(), 1u);
    EXPECT_EQ(under.flags[0].live.phase, FlagPhase::k_home);

    WorldState on_deck = standWorld(800.0, k_stand_deck_top);
    EXPECT_TRUE(stepAndSeeGrab(&on_deck, map, 1, &tick));
    EXPECT_EQ(tick, 0);
}

}  // namespace
}  // namespace unbound
