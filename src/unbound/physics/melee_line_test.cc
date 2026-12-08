/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// meleeLineClear on hand-built maps, its use by resolveMeleeHits and resolveSpeedLanceHits, and a
// stepWorld smoke of a sword swing across a wall. The line's origin is rebuilt from the header's
// rule (speedLanceAxis's butt pulled onto the attacker's capsule) so every structure is placed
// relative to the line, never at a coordinate the implementation happens to produce.
#include "src/unbound/physics/melee_line.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <vector>

#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/speed_lance.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/kinematics/speed_lance.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

constexpr auto k_melee_slot = static_cast<std::size_t>(InventorySlot::k_melee);
constexpr std::array<suit::SuitType, 3> k_suits_all = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
std::uint16_t const k_yaw_plus_x = yawToQuantum(0.0);

Vec3<double> toMm(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

Vec3<double> feetMm(PlayerState const& p) {
    return {static_cast<double>(p.live.body.position.x.numerical_value_in(mm)),
            static_cast<double>(p.live.body.position.y.numerical_value_in(mm)),
            static_cast<double>(p.live.body.position.z.numerical_value_in(mm))};
}

double lengthOf(Vec3<double> const& v) { return std::sqrt(dot(v, v)); }

double radiusMm(PlayerState const& p) {
    return suitCapsule(p.spawn.suit_type).radius_mm.numerical_value_in(mm);
}

// The nearest point of `p`'s vertical core segment to `x`.
Vec3<double> nearestCorePoint(PlayerState const& p, Vec3<double> const& x) {
    Capsule const c = suitCapsule(p.spawn.suit_type);
    double const r = c.radius_mm.numerical_value_in(mm);
    double const seg = c.segment_length_mm.numerical_value_in(mm);
    Vec3<double> const f = feetMm(p);
    return {f.x, f.y, std::clamp(x.z, f.z + r, f.z + r + seg)};
}

// The line's origin as melee_line.hpp states it.
Vec3<double> meleeOrigin(PlayerState const& a) {
    Vec3<double> o = toMm(speedLanceAxis(a).butt);
    Vec3<double> const c = nearestCorePoint(a, o);
    double const limit = radiusMm(a) - 1.0;
    double const d = lengthOf(o - c);
    if (d > limit) o = c + (o - c) * (limit / d);
    return o;
}

PlayerState agentAt(std::uint64_t id, suit::SuitType s, double x_mm, double y_mm,
                    std::uint8_t team) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = s;
    p.spawn.team_id = team;
    p.live.vitals.energy = suit::describe(s).energy;
    p.live.vitals.armor = 100'000;
    p.live.vitals.shield = 100;
    p.live.body.grounded = true;
    p.live.body.position =
        Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                               exactLengthFromMm(std::llround(y_mm)), exactLengthFromMm(0)};
    p.live.body.prev_position = p.live.body.position;
    p.live.look.view_yaw = k_yaw_plus_x;
    p.live.melee.swing_yaw = k_yaw_plus_x;
    return p;
}

PlayerState attackerOf(suit::SuitType s, double x_mm = 0.0) {
    PlayerState p = agentAt(1, s, x_mm, 0.0, 1);
    p.spawn.loadout.weapons[k_melee_slot] = WeaponType::k_sword;
    return p;
}

PlayerState targetOf(suit::SuitType s, double x_mm, double y_mm = 0.0) {
    return agentAt(2, s, x_mm, y_mm, 2);
}

StructurePrimitive box(double cx, double cy, double half_x, double half_y, double height = 3000.0,
                       double yaw_rad = 0.0) {
    StructurePrimitive b;
    b.kind = StructureKind::k_box;
    b.center_x_mm = cx;
    b.center_y_mm = cy;
    b.center_z_mm = height / 2.0;
    b.half_x_mm = half_x;
    b.half_y_mm = half_y;
    b.half_z_mm = height / 2.0;
    b.yaw_rad = yaw_rad;
    return b;
}

GameMap floorWith(std::vector<StructurePrimitive> const& boxes) {
    GameMap map = flatFloor();
    for (StructurePrimitive const& b : boxes) map.structures.push_back(b);
    return map;
}

void expectSameVelocity(Vec3<ExactSpeed> const& got, Vec3<ExactSpeed> const& want) {
    EXPECT_QUANTITY_EQ(got.x, want.x);
    EXPECT_QUANTITY_EQ(got.y, want.y);
    EXPECT_QUANTITY_EQ(got.z, want.z);
}

// --- meleeLineClear ----------------------------------------------------------------------------

TEST(MeleeLineClearTest, OpenGroundTargetInFrontIsClearForEverySuitPair) {
    GameMap const map = flatFloor();
    for (suit::SuitType const sa : k_suits_all) {
        for (suit::SuitType const st : k_suits_all) {
            EXPECT_TRUE(meleeLineClear(map, attackerOf(sa), targetOf(st, 2000.0)))
                << suit::name(sa) << " -> " << suit::name(st);
        }
    }
}

TEST(MeleeLineClearTest, AWallBetweenBlocksForEverySuitPair) {
    GameMap const map = floorWith({box(0.0, 0.0, 75.0, 2000.0)});
    for (suit::SuitType const sa : k_suits_all) {
        for (suit::SuitType const st : k_suits_all) {
            EXPECT_FALSE(meleeLineClear(map, attackerOf(sa, -1000.0), targetOf(st, 1000.0)))
                << suit::name(sa) << " -> " << suit::name(st);
        }
    }
}

TEST(MeleeLineClearTest, TheSameWallBesideTheLineIsClearForEverySuitPair) {
    GameMap const map = floorWith({box(0.0, 3500.0, 75.0, 2000.0)});
    for (suit::SuitType const sa : k_suits_all) {
        for (suit::SuitType const st : k_suits_all) {
            EXPECT_TRUE(meleeLineClear(map, attackerOf(sa, -1000.0), targetOf(st, 1000.0)))
                << suit::name(sa) << " -> " << suit::name(st);
        }
    }
}

TEST(MeleeLineClearTest, AThirtyMillimetreWallAcrossTheLineBlocks) {
    GameMap const map = floorWith({box(0.0, 0.0, 15.0, 2000.0)});
    EXPECT_FALSE(meleeLineClear(map, attackerOf(suit::SuitType::k_light, -1000.0),
                                targetOf(suit::SuitType::k_light, 1000.0)));
}

// A box turned 45 degrees with one vertical edge pointing at a line along +x: the edge `depth`
// past the line (positive: the line passes inside the corner; negative: outside, clear of it).
struct CornerCase {
    GameMap map;
    PlayerState attacker;
    PlayerState target;
};

CornerCase cornerAcrossTheLine(double depth_mm) {
    PlayerState const a = attackerOf(suit::SuitType::k_light);
    Vec3<double> const o = meleeOrigin(a);
    PlayerState const t = targetOf(suit::SuitType::k_light, o.x + 2000.0, o.y);
    double const end_x = o.x + 2000.0 - radiusMm(t);
    double const mid_x = (o.x + end_x) / 2.0;
    constexpr double k_half = 400.0;
    double const centre_y = o.y - depth_mm + k_half * std::numbers::sqrt2;
    return {floorWith({box(mid_x, centre_y, k_half, k_half, 3000.0, std::numbers::pi / 4.0)}), a,
            t};
}

TEST(MeleeLineClearTest, ALinePassingInsideAWallCornerIsBlocked) {
    CornerCase const c = cornerAcrossTheLine(100.0);
    Vec3<double> const o = meleeOrigin(c.attacker);
    ASSERT_DOUBLE_EQ(nearestCorePoint(c.target, o).z, o.z) << "test setup: a level line";
    EXPECT_FALSE(meleeLineClear(c.map, c.attacker, c.target));
}

TEST(MeleeLineClearTest, ALinePassingFiftyMillimetresOutsideAWallCornerIsClear) {
    CornerCase const c = cornerAcrossTheLine(-50.0);
    Vec3<double> const o = meleeOrigin(c.attacker);
    ASSERT_DOUBLE_EQ(nearestCorePoint(c.target, o).z, o.z) << "test setup: a level line";
    EXPECT_TRUE(meleeLineClear(c.map, c.attacker, c.target));
}

TEST(MeleeLineClearTest, AnAttackerPressedAgainstAWallOnItsLeftStillReachesATargetInTheOpen) {
    for (suit::SuitType const s : k_suits_all) {
        PlayerState const a = attackerOf(s);
        double const left = toMm(speedLanceAxis(a).butt).y >= 0.0 ? 1.0 : -1.0;
        double const face_y = left * radiusMm(a);  // the capsule touches the wall
        GameMap const map = floorWith({box(0.0, face_y + left * 500.0, 2000.0, 500.0)});
        EXPECT_TRUE(meleeLineClear(map, a, targetOf(s, 2000.0))) << suit::name(s);
    }
}

// A look whose lance butt lies outside the attacker's capsule: the first such pitch on a sweep.
std::optional<PlayerState> attackerWithButtOutside(suit::SuitType s) {
    for (int k = -12; k <= 12; ++k) {
        PlayerState a = attackerOf(s);
        a.live.look.view_pitch = pitchToQuantum(k * 0.125);
        Vec3<double> const butt = toMm(speedLanceAxis(a).butt);
        if (lengthOf(butt - nearestCorePoint(a, butt)) > radiusMm(a) + 20.0) return a;
    }
    return std::nullopt;
}

TEST(MeleeLineClearTest, AButtPastAWallTheCapsuleTouchesIsPulledBackOntoTheCapsule) {
    std::optional<PlayerState> const found = attackerWithButtOutside(suit::SuitType::k_light);
    ASSERT_TRUE(found.has_value()) << "test setup: some look puts the butt outside the capsule";
    PlayerState const& a = *found;
    Vec3<double> const butt = toMm(speedLanceAxis(a).butt);
    Vec3<double> const feet = feetMm(a);
    Vec3<double> out{butt.x - feet.x, butt.y - feet.y, 0.0};
    out = out * (1.0 / lengthOf(out));
    // A wall whose face touches the capsule across the butt's side; the raw butt lies inside it.
    constexpr double k_half_thick = 500.0;
    Vec3<double> const centre = feet + out * (radiusMm(a) + k_half_thick);
    GameMap const map = floorWith(
        {box(centre.x, centre.y, k_half_thick, 2000.0, 4000.0, std::atan2(out.y, out.x))});
    // The target stands in the open on the far side, away from the wall.
    Vec3<double> const away = feet - out * 2000.0;
    EXPECT_TRUE(meleeLineClear(map, a, targetOf(suit::SuitType::k_light, away.x, away.y)));
}

TEST(MeleeLineClearTest, AnOriginInsideTheTargetIsClearEvenWithAWallNearby) {
    for (suit::SuitType const s : k_suits_all) {
        PlayerState const a = attackerOf(s);
        Vec3<double> const o = meleeOrigin(a);
        PlayerState const t = targetOf(s, o.x, o.y);
        ASSERT_LE(lengthOf(o - nearestCorePoint(t, o)), radiusMm(t)) << "test setup";
        EXPECT_TRUE(meleeLineClear(flatFloor(), a, t)) << suit::name(s);
        GameMap const walled = floorWith({box(o.x + 600.0, 0.0, 50.0, 2000.0)});
        EXPECT_TRUE(meleeLineClear(walled, a, t)) << suit::name(s);
    }
}

// A floor that is flat at z = 0 except for a plateau ridge across x in [1000, 1500] mm at
// `crest_mm`, on a 500 mm grid (16 m x 16 m, centred on the origin).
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

TEST(MeleeLineClearTest, ATerrainRidgeAboveTheLineBlocksAndOneBelowItDoesNot) {
    PlayerState const a = attackerOf(suit::SuitType::k_light);
    Vec3<double> const o = meleeOrigin(a);
    PlayerState const t = targetOf(suit::SuitType::k_light, o.x + 2500.0, o.y);
    ASSERT_DOUBLE_EQ(nearestCorePoint(t, o).z, o.z) << "test setup: a level line";
    ASSERT_LT(o.x, 500.0) << "test setup: the ridge lies between them";
    EXPECT_TRUE(meleeLineClear(ridgeMap(0.0), a, t)) << "the same line over flat ground";
    EXPECT_FALSE(meleeLineClear(ridgeMap(o.z + 200.0), a, t));
    EXPECT_TRUE(meleeLineClear(ridgeMap(o.z - 100.0), a, t));
}

// --- resolveMeleeHits / resolveSpeedLanceHits --------------------------------------------------

struct MeleeOutcome {
    PlayerState target;
    std::vector<DamageEvent> events;
};

MeleeOutcome swordSwing(GameMap const& map, WeaponType melee = WeaponType::k_sword) {
    std::vector<PlayerState> agents = {attackerOf(suit::SuitType::k_light),
                                       targetOf(suit::SuitType::k_light, 2000.0)};
    agents[0].spawn.loadout.weapons[k_melee_slot] = melee;
    std::vector<AgentStepOutput> outputs(agents.size());
    outputs[0].melee_committed = true;
    MeleeOutcome out;
    resolveMeleeHits(map, &agents, outputs, tickFromNanos(5), &out.events, false);
    out.target = agents[1];
    return out;
}

TEST(ResolveMeleeHitsLineTest, AWallBetweenStopsTheSwingAndWithoutItTheHitLands) {
    PlayerState const before = targetOf(suit::SuitType::k_light, 2000.0);
    MeleeOutcome const walled = swordSwing(floorWith({box(1000.0, 0.0, 50.0, 2000.0)}));
    EXPECT_TRUE(walled.events.empty());
    EXPECT_EQ(walled.target.live.vitals.armor, before.live.vitals.armor);
    expectSameVelocity(walled.target.live.body.velocity, before.live.body.velocity);

    MeleeOutcome const open = swordSwing(flatFloor());
    EXPECT_EQ(open.events.size(), 1U);
    EXPECT_LT(open.target.live.vitals.armor, before.live.vitals.armor);
    EXPECT_NE(open.target.live.body.velocity.x, before.live.body.velocity.x);
}

TEST(ResolveMeleeHitsLineTest, AShockBatonSwingStoppedByAWallGivesNoOvercharge) {
    ASSERT_TRUE(meleeIsShock(WeaponType::k_shock_baton)) << "test setup: a shock melee weapon";
    MeleeOutcome const open = swordSwing(flatFloor(), WeaponType::k_shock_baton);
    ASSERT_GT(open.target.live.vitals.overcharge_remaining_ns, 0 * ns)
        << "test setup: without the wall the shock hit overcharges";

    MeleeOutcome const walled =
        swordSwing(floorWith({box(1000.0, 0.0, 50.0, 2000.0)}), WeaponType::k_shock_baton);
    EXPECT_TRUE(walled.events.empty());
    EXPECT_EQ(walled.target.live.vitals.overcharge_remaining_ns, 0 * ns);
    EXPECT_EQ(walled.target.live.vitals.armor,
              targetOf(suit::SuitType::k_light, 2000.0).live.vitals.armor);
}

struct LanceOutcome {
    std::vector<PlayerState> agents;
    std::vector<DamageEvent> events;
};

PlayerState lancer() {
    PlayerState p = attackerOf(suit::SuitType::k_light);
    p.spawn.loadout.weapons[k_melee_slot] = WeaponType::k_speed_lance;
    p.live.melee.deployed = true;
    return p;
}

Vec3<double> alongLance(PlayerState const& a, double u) {
    SpeedLanceAxis const axis = speedLanceAxis(a);
    return toMm(axis.butt) + (toMm(axis.tip) - toMm(axis.butt)) * u;
}

LanceOutcome lanceThrust(bool walled) {
    PlayerState const a = lancer();
    Vec3<double> const centre = alongLance(a, 0.9);
    double const half_height =
        suitCapsule(suit::SuitType::k_light).heightMm().numerical_value_in(mm) / 2.0;
    PlayerState t = targetOf(suit::SuitType::k_light, centre.x, centre.y);
    t.live.body.position.z = exactLengthFromMm(std::llround(centre.z - half_height));
    t.live.body.prev_position = t.live.body.position;
    Vec3<double> const wall = alongLance(a, 0.6);
    GameMap const map = walled ? floorWith({box(wall.x, wall.y, 50.0, 2000.0)}) : flatFloor();
    LanceOutcome out{{a, t}, {}};
    resolveSpeedLanceHits(map, &out.agents, tickFromNanos(1'000'000'000), &out.events, false);
    return out;
}

TEST(ResolveSpeedLanceHitsLineTest, AWallBetweenRefusesTheTargetAndTheLanceStaysOut) {
    LanceOutcome const open = lanceThrust(false);
    ASSERT_FALSE(open.agents[0].live.melee.deployed) << "without the wall the lance strikes";
    EXPECT_EQ(open.events.size(), 1U);

    LanceOutcome const walled = lanceThrust(true);
    LanceOutcome const reference = lanceThrust(false);
    EXPECT_TRUE(walled.agents[0].live.melee.deployed);
    EXPECT_TRUE(walled.events.empty());
    EXPECT_EQ(walled.agents[1].live.vitals.armor, 100'000);
    EXPECT_LT(reference.agents[1].live.vitals.armor, 100'000);
    expectSameVelocity(walled.agents[1].live.body.velocity, Vec3<ExactSpeed>{});
}

// --- smoke: stepWorld --------------------------------------------------------------------------

constexpr std::uint64_t k_a = 1;
constexpr std::uint64_t k_b = 2;
NanosecondI64 const k_tick = k_physics_tick_ns * ns;

PlayerState const* findAgent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& p : w.agents)
        if (p.spawn.agent_id == id) return &p;
    return nullptr;
}

// Steps `ticks` ticks with A swinging (melee press) on tick `swing` and B standing still; returns
// the armor B lost by A's damage events.
std::int32_t stepAndSwing(WorldState* w, GameMap const& map, int ticks, int swing) {
    std::int32_t removed = 0;
    for (int i = 0; i < ticks; ++i) {
        WorldInput input;
        for (PlayerState const& p : w->agents) {
            PlayerInputState in;
            in.controls.tick = w->tick + k_tick;
            in.controls.view_yaw =
                p.spawn.agent_id == k_a ? k_yaw_plus_x : yawToQuantum(std::numbers::pi);
            if (p.spawn.agent_id == k_a && i == swing) {
                in.intents.melee_pressed = true;
                in.controls.melee_held = true;
            }
            input.agent_inputs.push_back(AgentInput(in));
        }
        WorldStepEvents events;
        *w = stepWorld(*w, input, map, nullptr, &events);
        for (DamageEvent const& e : events.damage)
            if (e.target_agent == k_b && e.source_owner == k_a) removed += e.amount;
    }
    return removed;
}

// Steps with B walking (forward key, view turned toward each waypoint in turn) until it stands
// within `k_arrive_mm` of the last one, then lets it stop; A stands still facing +x. Returns
// whether B arrived within `max_ticks`.
bool walkBTo(WorldState* w, GameMap const& map, std::vector<Vec3<double>> const& waypoints,
             int max_ticks) {
    constexpr double k_arrive_mm = 150.0;
    constexpr int k_settle_ticks = 50;
    std::size_t next = 0;
    for (int i = 0; i < max_ticks && next < waypoints.size(); ++i) {
        PlayerState const* b = findAgent(*w, k_b);
        Vec3<double> const to = waypoints[next] - feetMm(*b);
        if (std::hypot(to.x, to.y) < k_arrive_mm) {
            ++next;
            continue;
        }
        WorldInput input;
        for (PlayerState const& p : w->agents) {
            PlayerInputState in;
            in.controls.tick = w->tick + k_tick;
            in.controls.view_yaw = k_yaw_plus_x;
            if (p.spawn.agent_id == k_b) {
                in.controls.view_yaw = yawToQuantum(std::atan2(to.y, to.x));
                in.controls.move_forward = true;
            }
            input.agent_inputs.push_back(AgentInput(in));
        }
        *w = stepWorld(*w, input, map);
    }
    if (next < waypoints.size()) return false;
    for (int i = 0; i < k_settle_ticks; ++i) {
        WorldInput input;
        for (PlayerState const& p : w->agents) {
            PlayerInputState in;
            in.controls.tick = w->tick + k_tick;
            in.controls.view_yaw =
                p.spawn.agent_id == k_a ? k_yaw_plus_x : yawToQuantum(std::numbers::pi);
            input.agent_inputs.push_back(AgentInput(in));
        }
        *w = stepWorld(*w, input, map);
    }
    return true;
}

// A and B on open ground in a free-heading world (so B can walk round a wall across the x axis).
WorldState swordDuel(double target_x_mm) {
    WorldState w;
    w.rules.constraint = freeHeading();
    PlayerState a = attackerOf(suit::SuitType::k_light);
    a.live.vitals.armor = suit::describe(a.spawn.suit_type).armor;
    PlayerState b = targetOf(suit::SuitType::k_light, target_x_mm);
    b.live.vitals.armor = suit::describe(b.spawn.suit_type).armor;
    w.agents = {a, b};
    return w;
}

TEST(MeleeLineSmokeTest, ASwordSwingAcrossAWallDealsNothingAndLandsOnceTheTargetIsRoundIt) {
    constexpr double k_wall_x = 1400.0;
    constexpr double k_behind_x = 2000.0;
    constexpr double k_in_front_x = 800.0;
    int const recover = static_cast<int>(meleeCooldown(WeaponType::k_sword) / k_tick) + 5;
    GameMap const walled = floorWith({box(k_wall_x, 0.0, 50.0, 2000.0)});

    WorldState reference = swordDuel(k_behind_x);
    ASSERT_GT(stepAndSwing(&reference, flatFloor(), recover, 2), 0)
        << "test setup: without the wall the swing lands";

    WorldState w = swordDuel(k_behind_x);
    EXPECT_EQ(stepAndSwing(&w, walled, recover, 2), 0);
    PlayerState const* b = findAgent(w, k_b);
    ASSERT_NE(b, nullptr);
    EXPECT_EQ(b->live.vitals.armor, suit::describe(b->spawn.suit_type).armor);

    // B walks round the wall's +y end onto A's side of it.
    double const round_y = 2000.0 + 3.0 * radiusMm(*b);
    ASSERT_TRUE(walkBTo(
        &w, walled,
        {{k_behind_x, round_y, 0.0}, {k_in_front_x, round_y, 0.0}, {k_in_front_x, 0.0, 0.0}}, 2000))
        << "test setup: B walks round the wall";
    b = findAgent(w, k_b);
    ASSERT_LT(feetMm(*b).x + radiusMm(*b), k_wall_x - 50.0) << "test setup: B is on A's side";
    EXPECT_GT(stepAndSwing(&w, walled, recover, 2), 0);
}

}  // namespace
}  // namespace unbound
