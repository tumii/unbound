/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// resolveAgentCollisions' push against the world (physics_world.hpp): two agents on one spot part
// sideways, a blocked agent's partner yields for both, and neither ends in a solid, a region wall,
// the ground or the ceiling. Then stepWorld with pairs and crowds pressed against the world.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/agent_fixtures.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/structure_frame.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::array<suit::SuitType, 3> k_every_suit = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
// Whole-millimetre feet on both sides of a push.
constexpr Length k_rounding = 2.0 * mm;

struct Pair {
    suit::SuitType a;
    suit::SuitType b;
};

std::vector<Pair> everySuitPair() {
    std::vector<Pair> pairs;
    for (suit::SuitType const a : k_every_suit) {
        for (suit::SuitType const b : k_every_suit) pairs.push_back({a, b});
    }
    return pairs;
}

std::string nameOf(Pair const& p) {
    return std::string(suit::name(p.a)) + " and " + std::string(suit::name(p.b));
}

double radiusOf(suit::SuitType s) { return suitCapsule(s).radiusMm().numerical_value_in(mm); }
double heightOf(suit::SuitType s) { return suitCapsule(s).heightMm().numerical_value_in(mm); }
Length radiiSum(Pair const& p) { return (radiusOf(p.a) + radiusOf(p.b)) * mm; }

PlayerState agentAt(suit::SuitType type, std::uint64_t id, double x, double y, double z) {
    PlayerState p = freshAgent();
    p.spawn.agent_id = id;
    p.spawn.suit_type = type;
    p.live.vitals.armor = suit::describe(type).armor;
    p.live.vitals.energy = suit::describe(type).energy;
    p.live.body.position = {exactLengthFromMm(std::llround(x)), exactLengthFromMm(std::llround(y)),
                            exactLengthFromMm(std::llround(z))};
    p.live.body.prev_position = p.live.body.position;
    return p;
}

Vec3<Length> feetOf(PlayerState const& p) {
    return {p.live.body.position.x, p.live.body.position.y, p.live.body.position.z};
}
Vec3<double> feetMm(PlayerState const& p) {
    Vec3<Length> const f = feetOf(p);
    return {f.x.numerical_value_in(mm), f.y.numerical_value_in(mm), f.z.numerical_value_in(mm)};
}

Length levelDistance(PlayerState const& a, PlayerState const& b) {
    Vec3<double> const d = feetMm(a) - feetMm(b);
    return std::hypot(d.x, d.y) * mm;
}

// How deep the agent's capsule is in the solid, 0 when clear.
Length depthIn(StructurePrimitive const& solid, PlayerState const& p) {
    Capsule const body = suitCapsule(p.spawn.suit_type);
    Vec3<Length> const feet = feetOf(p);
    Vec3<double> normal{};
    Length penetration = 0.0 * mm;
    bool const hit =
        capsuleStructureOverlap({feet.x, feet.y, feet.z + body.radiusMm()},
                                {feet.x, feet.y, feet.z + body.heightMm() - body.radiusMm()},
                                body.radiusMm(), solid, &normal, &penetration, nullptr);
    if (!hit) return 0.0 * mm;
    return penetration;
}

Length deepestIn(std::vector<StructurePrimitive> const& solids, PlayerState const& p) {
    Length deepest = 0.0 * mm;
    for (StructurePrimitive const& s : solids) deepest = std::max(deepest, depthIn(s, p));
    return deepest;
}

// Feet above the ground layer (negative: below it).
Length heightOverGround(GameMap const& map, PlayerState const& p) {
    Vec3<Length> const feet = feetOf(p);
    return feet.z - layerSurfaceAt(map, 0, feet.x, feet.y).height_mm;
}

std::vector<DamageEvent> collide(std::vector<PlayerState>* agents, GameMap const& map,
                                 MovementConstraint const& constraint = freeHeading(),
                                 std::vector<StructurePrimitive> const& extras = {}) {
    std::vector<DamageEvent> damage;
    resolveAgentCollisions(agents, *agents, tickFromNanos(0), map, constraint,
                           SolidSet{map, extras}, &damage, false);
    return damage;
}

StructurePrimitive boxBetween(double x0, double x1, double y0, double y1, double z0, double z1) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = (x0 + x1) / 2.0;
    s.center_y_mm = (y0 + y1) / 2.0;
    s.center_z_mm = (z0 + z1) / 2.0;
    s.half_x_mm = (x1 - x0) / 2.0;
    s.half_y_mm = (y1 - y0) / 2.0;
    s.half_z_mm = (z1 - z0) / 2.0;
    return s;
}

GameMap floorWith(std::vector<StructurePrimitive> solids) {
    GameMap map = flatFloor();
    map.structures = std::move(solids);
    return map;
}

// --- two agents on one spot ---------------------------------------------------------------------

TEST(AgentPushTest, TwoAgentsOnOneSpotEndSideBySideOnTheFloorForEverySuitPair) {
    GameMap const map = flatFloor();
    for (Pair const& p : everySuitPair()) {
        SCOPED_TRACE(nameOf(p));
        std::vector<PlayerState> agents = {agentAt(p.a, 1, 500, -700, 0),
                                           agentAt(p.b, 2, 500, -700, 0)};
        std::vector<PlayerState> again = agents;
        collide(&agents, map);
        EXPECT_QUANTITY_NEAR(levelDistance(agents[0], agents[1]), radiiSum(p), k_rounding);
        // The first goes along +x, the second against it.
        EXPECT_GT(agents[0].live.body.position.x, agents[1].live.body.position.x);
        collide(&again, map);
        for (std::size_t i = 0; i < 2; ++i) {
            EXPECT_QUANTITY_EQ(agents[i].live.body.position.y, -700 * mm);
            EXPECT_QUANTITY_EQ(agents[i].live.body.position.z, 0 * mm);
            EXPECT_QUANTITY_EQ(agents[i].live.body.position.x, again[i].live.body.position.x);
        }
    }
}

TEST(AgentPushTest, OnOneSpotOfAClampedSessionTheyPartAlongTheSlice) {
    GameMap const map = flatFloor();
    for (double const angle : {0.0, 0.6, 2.2}) {
        Slice const slice{Vec3d{300.0, 400.0, 0.0}, Vec3d{std::cos(angle), std::sin(angle), 0.0}};
        for (Pair const& p : everySuitPair()) {
            SCOPED_TRACE(nameOf(p) + " at " + std::to_string(angle));
            std::vector<PlayerState> agents = {agentAt(p.a, 1, 300, 400, 0),
                                               agentAt(p.b, 2, 300, 400, 0)};
            collide(&agents, map, clampedTo(slice));
            EXPECT_QUANTITY_NEAR(levelDistance(agents[0], agents[1]), radiiSum(p), k_rounding);
            Vec3<double> const apart = feetMm(agents[0]) - feetMm(agents[1]);
            EXPECT_GT(apart.x * slice.direction.x + apart.y * slice.direction.y, 0.0);
            for (PlayerState const& agent : agents) {
                Vec3<double> const f = feetMm(agent);
                double const off = (f.x - slice.origin.x) * slice.direction.y -
                                   (f.y - slice.origin.y) * slice.direction.x;
                EXPECT_NEAR(off, 0.0, 1.0);
                EXPECT_QUANTITY_EQ(agent.live.body.position.z, 0 * mm);
            }
        }
    }
}

TEST(AgentPushTest, OneAboveTheOtherWithMeetingAxesPartLevelToo) {
    GameMap const map = flatFloor();
    for (Pair const& p : everySuitPair()) {
        SCOPED_TRACE(nameOf(p));
        std::vector<PlayerState> agents = {agentAt(p.a, 1, 0, 0, 0), agentAt(p.b, 2, 0, 0, 300)};
        collide(&agents, map);
        EXPECT_QUANTITY_NEAR(levelDistance(agents[0], agents[1]), radiiSum(p), k_rounding);
        EXPECT_QUANTITY_EQ(agents[0].live.body.position.z, 0 * mm);
        EXPECT_QUANTITY_EQ(agents[1].live.body.position.z, 300 * mm);
    }
}

TEST(AgentPushTest, ACrashOnOneSpotExchangesLevelSpeedAndHurtsBoth) {
    GameMap const map = flatFloor();
    ExactSpeed const fast = 100'000 * mm / s;
    ExactSpeed const falling = -3'000 * mm / s;
    std::vector<PlayerState> agents = {agentAt(suit::SuitType::k_light, 1, 0, 0, 0),
                                       agentAt(suit::SuitType::k_light, 2, 0, 0, 0)};
    // The first is pushed toward +x, so these close along the push.
    agents[0].live.body.velocity = {-fast, 0 * mm / s, falling};
    agents[1].live.body.velocity = {fast, 0 * mm / s, 0 * mm / s};
    std::vector<DamageEvent> const damage = collide(&agents, map);
    EXPECT_GE(agents[0].live.body.velocity.x, agents[1].live.body.velocity.x);
    EXPECT_QUANTITY_NEAR(agents[0].live.body.velocity.x + agents[1].live.body.velocity.x,
                         0 * mm / s, 2 * mm / s);
    EXPECT_QUANTITY_EQ(agents[0].live.body.velocity.z, falling);
    EXPECT_QUANTITY_EQ(agents[1].live.body.velocity.z, 0 * mm / s);
    ASSERT_EQ(damage.size(), 2U);
    EXPECT_EQ(damage[0].amount, damage[1].amount);
    for (DamageEvent const& e : damage) EXPECT_EQ(e.source, DamageSource::k_collision);
}

TEST(AgentPushTest, AFastPairIsPartedWhereItMetNotWhereItEnded) {
    // Both cross 1 m within the tick and end on swapped sides, apart.
    GameMap const map = flatFloor();
    ExactSpeed const fast = 100'000 * mm / s;
    std::vector<PlayerState> const start = {agentAt(suit::SuitType::k_light, 1, -500, 0, 0),
                                            agentAt(suit::SuitType::k_light, 2, 500, 0, 0)};
    std::vector<PlayerState> agents = {agentAt(suit::SuitType::k_light, 1, 500, 0, 0),
                                       agentAt(suit::SuitType::k_light, 2, -500, 0, 0)};
    agents[0].live.body.velocity.x = fast;
    agents[1].live.body.velocity.x = -fast;
    std::vector<DamageEvent> damage;
    resolveAgentCollisions(&agents, start, tickFromNanos(0), map, freeHeading(), {}, &damage,
                           false);
    Pair const lights{suit::SuitType::k_light, suit::SuitType::k_light};
    EXPECT_LT(agents[0].live.body.position.x, agents[1].live.body.position.x);
    EXPECT_QUANTITY_NEAR(levelDistance(agents[0], agents[1]), radiiSum(lights), k_rounding);
    for (PlayerState const& agent : agents) {
        EXPECT_QUANTITY_EQ(agent.live.body.position.z, 0 * mm);
    }
}

// --- one on the other's head --------------------------------------------------------------------

TEST(AgentPushTest, AnAgentOnAnothersHeadGoesUpByTheWholePenetration) {
    GameMap const map = flatFloor();
    constexpr double k_overlap = 100.0;
    for (Pair const& p : everySuitPair()) {
        double const upper_z = heightOf(p.a) - k_overlap;
        for (bool const lower_first : {true, false}) {
            SCOPED_TRACE(nameOf(p) + (lower_first ? ", lower first" : ", upper first"));
            PlayerState const lower = agentAt(p.a, 1, 0, 0, 0);
            PlayerState const upper = agentAt(p.b, 2, 0, 0, upper_z);
            std::vector<PlayerState> agents = {lower_first ? lower : upper,
                                               lower_first ? upper : lower};
            collide(&agents, map);
            PlayerState const& low = agents[lower_first ? 0 : 1];
            PlayerState const& high = agents[lower_first ? 1 : 0];
            EXPECT_QUANTITY_EQ(low.live.body.position.z, 0 * mm);
            EXPECT_QUANTITY_NEAR(feetOf(high).z, (upper_z + k_overlap) * mm, k_rounding);
            EXPECT_QUANTITY_EQ(levelDistance(low, high), 0.0 * mm);
        }
    }
}

TEST(AgentPushTest, UnderACeilingTheUpperAgentStopsAtItAndTheLowerStaysOnTheFloor) {
    GameMap const map = verticalSideCavern();  // floor 0, ceiling 4000
    double const ceiling =
        layerSurfaceAt(map, 1, 0.0 * mm, 0.0 * mm).height_mm.numerical_value_in(mm);
    // The lower one's head and the upper one's feet overlap by 250 mm; 50 mm are free above.
    suit::SuitType const low = suit::SuitType::k_heavy;
    suit::SuitType const high = suit::SuitType::k_medium;
    ASSERT_GT(heightOf(low) + heightOf(high), ceiling);
    std::vector<PlayerState> agents = {agentAt(low, 1, 0, 0, 0),
                                       agentAt(high, 2, 0, 0, ceiling - heightOf(high) - 50.0)};
    Length const before = feetOf(agents[1]).z;
    collide(&agents, map);
    EXPECT_QUANTITY_EQ(agents[0].live.body.position.z, 0 * mm);
    EXPECT_GT(feetOf(agents[1]).z, before);
    EXPECT_LE(feetOf(agents[1]).z + heightOf(high) * mm, ceiling * mm + 1.0 * mm);
}

// --- beside walls -------------------------------------------------------------------------------

// `against` touches the wall face at x = `face_x` from -x, `other` overlaps it by 200 mm from -x.
std::vector<PlayerState> pressedPair(Pair const& p, double face_x, bool against_first) {
    double const x = face_x - radiusOf(p.a);
    PlayerState const against = agentAt(p.a, 1, x, 0, 0);
    PlayerState const other = agentAt(p.b, 2, x - radiiSum(p).numerical_value_in(mm) + 200.0, 0, 0);
    if (against_first) return {against, other};
    return {other, against};
}

void expectOnlyTheOtherYields(GameMap const& map, std::vector<StructurePrimitive> const& extras,
                              double face_x) {
    for (Pair const& p : everySuitPair()) {
        for (bool const against_first : {true, false}) {
            SCOPED_TRACE(nameOf(p) + (against_first ? ", wall side first" : ", wall side second"));
            std::vector<PlayerState> agents = pressedPair(p, face_x, against_first);
            std::vector<PlayerState> const before = agents;
            collide(&agents, map, freeHeading(), extras);
            std::size_t const against = against_first ? 0 : 1;
            std::size_t const other = 1 - against;
            EXPECT_LE(feetOf(agents[against]).x + radiusOf(p.a) * mm, face_x * mm + 1.0 * mm);
            EXPECT_QUANTITY_NEAR(feetOf(before[other]).x - feetOf(agents[other]).x, 200.0 * mm,
                                 k_rounding);
            EXPECT_QUANTITY_NEAR(levelDistance(agents[0], agents[1]), radiiSum(p), k_rounding);
            for (PlayerState const& agent : agents) {
                EXPECT_QUANTITY_EQ(agent.live.body.position.z, 0 * mm);
            }
        }
    }
}

TEST(AgentPushTest, AnAgentAtAStructureWallStaysOutAndThePartnerYieldsForBoth) {
    expectOnlyTheOtherYields(flatFloorWithWall(), {}, k_fixture_wall_face_x_mm);
}

TEST(AgentPushTest, AnAgentAtADeployableStaysOutAndThePartnerYieldsForBoth) {
    DeployableState box;
    box.spawn.id = 1;
    box.spawn.half_extents = {500 * mm, 2000 * mm, 1500 * mm};
    box.live.center = {3000 * mm, 0 * mm, 1500 * mm};
    expectOnlyTheOtherYields(flatFloor(), deployableSolids({box}), 2500.0);
}

TEST(AgentPushTest, AnAgentAtARegionWallStaysOutAndThePartnerYieldsForBoth) {
    GameMap const map = verticalSideCavern();
    Region const& wall = map.regions.front();
    expectOnlyTheOtherYields(map, {}, wall.ax_mm - wall.half_width_mm);
}

// A wall whose near face, turned by `yaw` and leaning by `pitch` from facing -x, passes `distance`
// from the point `height` over the origin.
StructurePrimitive wallBeside(double yaw, double pitch, double distance, double height) {
    constexpr double k_half_thickness = 2000.0;
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.yaw_rad = yaw;
    s.pitch_rad = pitch;
    s.half_x_mm = k_half_thickness;
    s.half_y_mm = 3000.0;
    s.half_z_mm = 6000.0;
    Vec3<double> const centre = structureAxes(s).x * (distance + k_half_thickness);
    s.center_x_mm = centre.x;
    s.center_y_mm = centre.y;
    s.center_z_mm = centre.z + height;
    return s;
}

TEST(AgentPushTest, APartnerOfAnAgentShovedBackByAWallMovesNoFartherThanThePenetration) {
    constexpr double k_sunk = 150.0;     // of the first body in the wall
    constexpr double k_overlap = 200.0;  // of the pair
    struct Case {
        char const* name;
        std::vector<std::pair<double, double>> turns;  // yaw and pitch per wall
    };
    std::vector<Case> const cases = {{"upright wall", {{0.0, 0.0}}},
                                     {"wall leaning over him", {{0.0, -0.15}}},
                                     {"wall leaning away", {{0.0, 0.15}}},
                                     {"two walls in a wedge", {{0.5, 0.0}, {-0.5, 0.0}}}};
    for (Case const& c : cases) {
        for (Pair const& p : everySuitPair()) {
            std::vector<StructurePrimitive> walls;
            for (auto const& [yaw, pitch] : c.turns) {
                walls.push_back(
                    wallBeside(yaw, pitch, radiusOf(p.a) - k_sunk, heightOf(p.a) / 2.0));
            }
            GameMap const map = floorWith(walls);
            PlayerState const sunk = agentAt(p.a, 1, 0, 0, 0);
            PlayerState const free_one =
                agentAt(p.b, 2, k_overlap - radiiSum(p).numerical_value_in(mm), 0, 0);
            ASSERT_GE(deepestIn(walls, sunk), k_sunk * mm - k_rounding) << c.name;
            ASSERT_LE(deepestIn(walls, free_one), 0.0 * mm) << c.name;
            for (bool const sunk_first : {true, false}) {
                SCOPED_TRACE(std::string(c.name) + ", " + nameOf(p) +
                             (sunk_first ? ", sunk one first" : ", sunk one second"));
                std::vector<PlayerState> agents = {sunk_first ? sunk : free_one,
                                                   sunk_first ? free_one : sunk};
                collide(&agents, map);
                PlayerState const& shoved = agents[sunk_first ? 0 : 1];
                PlayerState const& partner = agents[sunk_first ? 1 : 0];
                // Setup: the wall moves the sunk one against the push, toward the partner.
                ASSERT_LT(feetOf(shoved).x, -0.5 * k_sunk * mm);
                EXPECT_QUANTITY_NEAR(feetOf(free_one).x - feetOf(partner).x, k_overlap * mm,
                                     k_rounding);
                EXPECT_QUANTITY_EQ(partner.live.body.position.y, 0 * mm);
                EXPECT_QUANTITY_EQ(partner.live.body.position.z, 0 * mm);
            }
        }
    }
}

TEST(AgentPushTest, AWallChangesNoVelocityAndNoDamageOfThePair) {
    GameMap const with_wall = flatFloorWithWall();
    GameMap const open = flatFloor();
    for (Pair const& p : everySuitPair()) {
        for (std::int64_t const speed : {0, 1'000, 100'000}) {
            SCOPED_TRACE(nameOf(p) + " at " + std::to_string(speed));
            std::vector<PlayerState> at_wall = pressedPair(p, k_fixture_wall_face_x_mm, true);
            at_wall[0].live.body.velocity.x = -speed * mm / s;
            at_wall[1].live.body.velocity.x = speed * mm / s;
            std::vector<PlayerState> in_open = at_wall;
            std::vector<DamageEvent> const a = collide(&at_wall, with_wall);
            std::vector<DamageEvent> const b = collide(&in_open, open);
            ASSERT_EQ(a.size(), b.size());
            for (std::size_t i = 0; i < a.size(); ++i) EXPECT_EQ(a[i].amount, b[i].amount);
            for (std::size_t i = 0; i < 2; ++i) {
                PlayerState const& w = at_wall[i];
                PlayerState const& o = in_open[i];
                EXPECT_QUANTITY_EQ(w.live.body.velocity.x, o.live.body.velocity.x);
                EXPECT_QUANTITY_EQ(w.live.body.velocity.y, o.live.body.velocity.y);
                EXPECT_QUANTITY_EQ(w.live.body.velocity.z, o.live.body.velocity.z);
                EXPECT_EQ(w.live.vitals.armor, o.live.vitals.armor);
            }
        }
    }
}

TEST(AgentPushTest, BetweenTwoWallsWithTooLittleRoomNobodyEntersOneInAHundredCalls) {
    for (Pair const& p : everySuitPair()) {
        double const room = radiiSum(p).numerical_value_in(mm) * 2.0 - 200.0;
        std::vector<StructurePrimitive> const walls = {
            boxBetween(-1000.0, 0.0, -4000.0, 4000.0, 0.0, 5000.0),
            boxBetween(room, room + 1000.0, -4000.0, 4000.0, 0.0, 5000.0)};
        GameMap const map = floorWith(walls);
        // Each at its own wall, and both on one spot at the first wall.
        for (double const b_x : {room - radiusOf(p.b), radiusOf(p.a)}) {
            if (b_x < radiusOf(p.b)) continue;
            std::vector<PlayerState> agents = {agentAt(p.a, 1, radiusOf(p.a), 0, 0),
                                               agentAt(p.b, 2, b_x, 0, 0)};
            for (int call = 0; call < 100; ++call) {
                collide(&agents, map);
                for (PlayerState const& agent : agents) {
                    SCOPED_TRACE(nameOf(p) + ", call " + std::to_string(call));
                    ASSERT_LE(deepestIn(walls, agent), k_rounding);
                    ASSERT_GT(feetOf(agent).x, 0.0 * mm);
                    ASSERT_LT(feetOf(agent).x, room * mm);
                    ASSERT_LT(mp_units::abs(feetOf(agent).y), 1000.0 * mm);
                    ASSERT_GE(feetOf(agent).z, 0.0 * mm);
                    ASSERT_LT(feetOf(agent).z, 1000.0 * mm);
                }
            }
        }
    }
}

TEST(AgentPushTest, NoAxisCrossesAWallOfAnyThickness) {
    std::mt19937_64 rng(11);
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    for (double const thickness : {50.0, 100.0, 200.0, 400.0, 800.0}) {
        std::vector<StructurePrimitive> const walls = {
            boxBetween(0.0, thickness, -6000.0, 6000.0, 0.0, 4000.0)};
        GameMap const map = floorWith(walls);
        for (Pair const& p : everySuitPair()) {
            for (int i = 0; i < 20; ++i) {
                std::vector<PlayerState> agents;
                for (suit::SuitType const type : {p.a, p.b}) {
                    agents.push_back(agentAt(type, agents.size() + 1,
                                             std::floor(-radiusOf(type) - 400.0 * unit(rng)),
                                             800.0 * unit(rng), 0));
                }
                for (int call = 0; call < 10; ++call) {
                    collide(&agents, map);
                    for (PlayerState const& agent : agents) {
                        SCOPED_TRACE(nameOf(p) + ", wall of " + std::to_string(thickness));
                        ASSERT_LT(feetOf(agent).x, 0.0 * mm);
                        ASSERT_LE(deepestIn(walls, agent), k_rounding);
                    }
                }
            }
        }
    }
}

// --- slopes -------------------------------------------------------------------------------------

GameMap slopeMap(double slope_x, double slope_y) {
    constexpr std::uint32_t k_n = 17;
    constexpr double k_cell = 1000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(map_fixtures_detail::buildTiltedLayer(
        k_n, k_n, k_cell, slope_x, slope_y,
        [=](double x, double y) { return slope_x * x + slope_y * y; }));
    buildRegionIndex(&map);
    return map;
}

TEST(AgentPushTest, OnASlopeNeitherAgentEndsBelowTheGround) {
    for (auto const& [sx, sy] : {std::pair{0.2, 0.0}, {-0.6, 0.0}, {1.0, 0.0}, {0.5, -0.5}}) {
        GameMap const map = slopeMap(sx, sy);
        for (Pair const& p : everySuitPair()) {
            for (auto const& [dx, dy] : {std::pair{0.0, 0.0},
                                         {300.0, 0.0},
                                         {-300.0, 0.0},
                                         {0.0, 300.0},
                                         {200.0, -200.0}}) {
                SCOPED_TRACE(nameOf(p) + ", slope " + std::to_string(sx) + ", " +
                             std::to_string(sy) + ", offset " + std::to_string(dx) + ", " +
                             std::to_string(dy));
                std::vector<PlayerState> agents = {
                    agentAt(p.a, 1, 0, 0, 0),
                    agentAt(p.b, 2, dx, dy, std::ceil(sx * dx + sy * dy))};
                collide(&agents, map);
                for (PlayerState const& agent : agents) {
                    EXPECT_GE(heightOverGround(map, agent), -k_rounding);
                }
                EXPECT_GT(levelDistance(agents[0], agents[1]), std::hypot(dx, dy) * mm);
            }
        }
    }
}

// --- stepWorld ----------------------------------------------------------------------------------

struct Scene {
    std::string name;
    GameMap map;
    Vec3<double> target;  // where everybody presses
    double spread;        // agents start within this level distance of the target, per axis
    double start_z;
};

StructurePrimitive troughPipe() {
    StructurePrimitive s;
    s.kind = StructureKind::k_arc;
    s.radius_mm = 3000.0;
    s.thickness_mm = 300.0;
    s.center_z_mm = 3400.0;
    s.sweep_start_rad = -std::numbers::pi / 2.0;
    s.sweep_rad = std::numbers::pi;
    s.length_mm = 12000.0;
    return s;
}

GameMap lowCeiling() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    for (double const h : {0.0, 2300.0}) {
        map.layers.push_back(
            map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [h](double, double) { return h; }));
    }
    buildRegionIndex(&map);
    return map;
}

std::vector<Scene> pressScenes() {
    StructurePrimitive const west = boxBetween(-1000.0, 0.0, -5000.0, 5000.0, 0.0, 6000.0);
    StructurePrimitive const south = boxBetween(-1000.0, 5000.0, -1000.0, 0.0, 0.0, 6000.0);
    StructurePrimitive const east = boxBetween(1800.0, 2800.0, -5000.0, 5000.0, 0.0, 6000.0);
    StructurePrimitive const platform = boxBetween(-3000.0, 3000.0, -3000.0, 3000.0, 0.0, 2000.0);
    return {{"corner", floorWith({west, south}), {0.0, 0.0, 0.0}, 2500.0, 0.0},
            {"slot", floorWith({west, east}), {900.0, 0.0, 0.0}, 1500.0, 0.0},
            {"low ceiling", lowCeiling(), {0.0, 0.0, 0.0}, 1500.0, 0.0},
            {"platform edge", floorWith({platform}), {2900.0, 0.0, 0.0}, 1200.0, 2000.0},
            {"pipe", floorWith({troughPipe()}), {0.0, 0.0, 0.0}, 600.0, 900.0}};
}

// `count` agents of mixed suits near the scene's target, clear of its solids; they may overlap.
std::vector<PlayerState> crowd(Scene const& scene, std::size_t count, std::mt19937_64& rng) {
    std::uniform_real_distribution<double> unit(-1.0, 1.0);
    std::vector<PlayerState> agents;
    while (agents.size() < count) {
        suit::SuitType const type = k_every_suit[rng() % k_every_suit.size()];
        PlayerState const p =
            agentAt(type, agents.size() + 1, scene.target.x + scene.spread * unit(rng),
                    scene.target.y + scene.spread * unit(rng), scene.start_z);
        if (deepestIn(scene.map.structures, p) > 1.0 * mm) continue;
        agents.push_back(p);
    }
    return agents;
}

WorldInput everybodyWalksTo(WorldState const& world, Vec3<double> const& target) {
    WorldInput input;
    for (PlayerState const& p : world.agents) {
        Vec3<double> const to = target - feetMm(p);
        PlayerInputState in;
        in.controls.view_yaw = yawToQuantum(std::atan2(to.y, to.x));
        in.controls.move_forward = true;
        input.agent_inputs.emplace_back(AgentInput{in});
    }
    return input;
}

bool anyTwoTouch(std::vector<PlayerState> const& agents) {
    for (std::size_t i = 0; i < agents.size(); ++i) {
        for (std::size_t j = i + 1; j < agents.size(); ++j) {
            Pair const p{agents[i].spawn.suit_type, agents[j].spawn.suit_type};
            if (levelDistance(agents[i], agents[j]) <= radiiSum(p) + k_rounding) return true;
        }
    }
    return false;
}

TEST(AgentPushWorldTest, ACrowdPressedAgainstTheWorldNeverEndsATickInsideIt) {
    constexpr Length k_deepest = 20.0 * mm;
    std::mt19937_64 rng(12);
    for (Scene const& scene : pressScenes()) {
        int crowded_ticks = 0;
        for (std::size_t const count : {3U, 4U, 6U}) {
            for (int run = 0; run < 6; ++run) {
                WorldState world;
                world.rules.constraint = freeHeading();
                world.agents = crowd(scene, count, rng);
                for (int tick = 0; tick < 100; ++tick) {
                    world = stepWorld(world, everybodyWalksTo(world, scene.target), scene.map);
                    ASSERT_EQ(world.agents.size(), count);
                    crowded_ticks += anyTwoTouch(world.agents) ? 1 : 0;
                    for (PlayerState const& p : world.agents) {
                        SCOPED_TRACE(scene.name + ", " + std::to_string(count) + " agents, run " +
                                     std::to_string(run) + ", tick " + std::to_string(tick));
                        ASSERT_LE(deepestIn(scene.map.structures, p), k_deepest);
                        ASSERT_GE(heightOverGround(scene.map, p), -k_deepest);
                        if (scene.map.layers.size() > 1) {
                            Vec3<Length> const feet = feetOf(p);
                            ASSERT_LE(
                                feet.z + suitCapsule(p.spawn.suit_type).heightMm(),
                                layerSurfaceAt(scene.map, 1, feet.x, feet.y).height_mm + k_deepest);
                        }
                    }
                }
            }
        }
        // Setup: the agents really press on each other.
        EXPECT_GT(crowded_ticks, 100) << scene.name;
    }
}

TEST(AgentPushWorldTest, SmokeTwoAgentsOnOneSpotStandSideBySideAfterOneTick) {
    GameMap const map = flatFloor();
    for (MovementConstraint const& constraint : {freeHeading(), MovementConstraint{}}) {
        for (Pair const& p : everySuitPair()) {
            SCOPED_TRACE(nameOf(p) + (constraint.clamped() ? ", clamped" : ", free"));
            WorldState world;
            world.rules.constraint = constraint;
            world.agents = {agentAt(p.a, 1, 0, 0, 0), agentAt(p.b, 2, 0, 0, 0)};
            for (int tick = 0; tick < 20; ++tick) {
                world = stepWorld(world, WorldInput{}, map);
                ASSERT_EQ(world.agents.size(), 2U);
                EXPECT_QUANTITY_NEAR(levelDistance(world.agents[0], world.agents[1]), radiiSum(p),
                                     k_rounding);
                for (PlayerState const& agent : world.agents) {
                    EXPECT_GE(feetOf(agent).z, 0.0 * mm);
                    EXPECT_LE(feetOf(agent).z, k_rounding);
                }
            }
        }
    }
}

}  // namespace
}  // namespace unbound
