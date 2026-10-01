#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <vector>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/events.hpp"
#include "src/unbound/physics/impact_damage.hpp"
#include "src/unbound/physics/movement_constraint.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/game/damage.hpp"

// PLAN-physical-damage's step()/stepWorld surface-impact contract (acceptance 1, 2, 4, 5, 11),
// driven through stepWorld on the testing/map_fixtures.hpp builders. Relations only: no hitpoint
// amount is pinned, and the k_impact_* speeds appear only as the plan's acceptance multiples.
namespace unbound {
namespace {

// The tick a direct step() call below produces; these calls do not depend on the world clock.
constexpr TickPoint k_step_now = tickFromNanos(k_physics_tick_ns);

using namespace mp_units::si::unit_symbols;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::uint64_t k_id = 5;

Vec3Point<ExactLength> pointAt(double x_mm, double y_mm, double z_mm) {
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                  exactLengthFromMm(std::llround(y_mm)),
                                  exactLengthFromMm(std::llround(z_mm))};
}

Vec3<ExactSpeed> velocityMs(double x, double y, double z) {
    auto mms = [](double v) {
        return static_cast<std::int64_t>(std::llround(v * 1000.0)) * mm / s;
    };
    return Vec3<ExactSpeed>{mms(x), mms(y), mms(z)};
}

PlayerState bodyAt(suit::SuitType suit, double x_mm, double y_mm, double z_mm, Vec3<ExactSpeed> v) {
    PlayerState p;
    p.agent_id = k_id;
    p.suit_type = suit;
    p.vitals.armor = suit::describe(suit).armor;
    p.body.position = pointAt(x_mm, y_mm, z_mm);
    p.body.prev_position = p.body.position;
    p.body.velocity = v;
    return p;
}

// flatFloor plus a tall box whose -x face stands at x = 5500 mm, spanning the map in y.
GameMap floorWithWall() {
    GameMap map = flatFloor();
    StructurePrimitive wall;
    wall.kind = StructureKind::k_box;
    wall.center_x_mm = 6500.0;
    wall.center_y_mm = 0.0;
    wall.center_z_mm = 3000.0;
    wall.half_x_mm = 1000.0;
    wall.half_y_mm = 9000.0;
    wall.half_z_mm = 3000.0;
    map.structures.push_back(wall);
    return map;
}
constexpr double k_wall_face_x_mm = 5500.0;

// A plane descending along +x (height = -x/2), its baked normal the plane's own.
constexpr double k_slope = -0.5;
GameMap slopeDownX() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(map_fixtures_detail::buildTiltedLayer(
        k_n, k_n, k_cell, k_slope, 0.0, [](double x, double) { return k_slope * x; }));
    buildRegionIndex(&map);
    return map;
}

PlayerState const* findAgent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.agent_id == id) return &a;
    }
    return nullptr;
}

struct ImpactRun {
    WorldState world;
    std::vector<DamageEvent> damage;
    std::vector<DeathEvent> deaths;
    int death_tick = -1;
    int first_event_tick = -1;
    std::int32_t demand_on_first_event_tick = 0;
};

template <typename InputFn>
ImpactRun runTicks(WorldState world, GameMap const& map, int ticks, InputFn input_for) {
    ImpactRun run;
    for (int t = 0; t < ticks; ++t) {
        WorldInput input;
        for (std::size_t i = 0; i < world.agents.size(); ++i) {
            input.agent_inputs.push_back(input_for(t));
        }
        WorldStepEvents events;
        WorldState const before = world;
        world = stepWorld(world, input, map, nullptr, &events);
        for (DamageEvent const& e : events.damage) {
            if (run.first_event_tick < 0 && e.target_agent == k_id) {
                run.first_event_tick = t;
                if (PlayerState const* a = findAgent(before, k_id)) {
                    MovementConstraint const constraint =
                        before.constraint.clamped() ? clampedTo(before.slice) : freeHeading();
                    run.demand_on_first_event_tick =
                        step(*a, input_for(t), before.tick + k_physics_tick_ns * ns, map,
                             constraint)
                            .output.impact_hitpoints;
                }
            }
            run.damage.push_back(e);
        }
        for (DeathEvent const& d : events.deaths) {
            if (run.death_tick < 0 && d.victim == k_id) run.death_tick = t;
            run.deaths.push_back(d);
        }
        if (findAgent(world, k_id) == nullptr) break;
    }
    run.world = world;
    return run;
}

ImpactRun runIdle(WorldState world, GameMap const& map, int ticks) {
    return runTicks(std::move(world), map, ticks, [](int) { return PlayerInputState{}; });
}

WorldState worldWith(PlayerState body) {
    WorldState w;
    w.agents = {body};
    return w;
}

double fractionLost(suit::SuitType suit, ImpactRun const& run) {
    PlayerState const* a = findAgent(run.world, k_id);
    std::int32_t const armor = a != nullptr ? a->vitals.armor : 0;
    return static_cast<double>(suit::describe(suit).armor - armor) / suit::describe(suit).armor;
}

// Every surface-impact event on the body is a self-sourced k_environment report with no
// impactor mass, and their amounts sum to the armor it lost.
void expectEnvironmentEventsMatch(suit::SuitType suit, ImpactRun const& run) {
    std::int32_t total = 0;
    for (DamageEvent const& e : run.damage) {
        if (e.target_agent != k_id) continue;
        EXPECT_EQ(e.source, DamageSource::k_environment);
        EXPECT_EQ(e.source_owner, k_id);
        EXPECT_GT(e.amount, 0);
        total += e.amount;
    }
    PlayerState const* a = findAgent(run.world, k_id);
    std::int32_t const armor = a != nullptr ? a->vitals.armor : 0;
    EXPECT_EQ(total, suit::describe(suit).armor - armor);
}

double safeMs() { return k_impact_safe_speed.numerical_value_in(m / s); }

double fatalDropMs(suit::SuitType suit) {
    suit::SuitDescription const& row = suit::describe(suit);
    double const lethal_dv =
        safeMs() + static_cast<double>(row.armor) /
                       (row.mass.numerical_value_in(kg) * k_hitpoints_per_newton_second);
    return 1.3 * lethal_dv;
}

// --- Acceptance 1 ---

TEST(SurfaceImpactTest, SlowStraightDropCostsNoArmorOrShield) {
    for (suit::SuitType suit : k_suits) {
        PlayerState const body = bodyAt(suit, 0, 0, 100, velocityMs(0, 0, -0.9 * safeMs()));
        ImpactRun const run = runIdle(worldWith(body), flatFloor(), 40);
        PlayerState const* a = findAgent(run.world, k_id);
        ASSERT_NE(a, nullptr);
        EXPECT_EQ(a->vitals.armor, body.vitals.armor);
        EXPECT_EQ(a->vitals.shield, body.vitals.shield);
        EXPECT_TRUE(run.damage.empty());
    }
}

TEST(SurfaceImpactTest, FastStraightDropKillsThatTickAsAnEnvironmentSelfKill) {
    for (suit::SuitType suit : k_suits) {
        PlayerState const body = bodyAt(suit, 0, 0, 300, velocityMs(0, 0, -fatalDropMs(suit)));
        ImpactRun const run = runIdle(worldWith(body), flatFloor(), 5);
        EXPECT_EQ(run.death_tick, 0);
        EXPECT_EQ(findAgent(run.world, k_id), nullptr);
        ASSERT_EQ(run.deaths.size(), 1U);
        EXPECT_EQ(run.deaths[0].victim, k_id);
        EXPECT_EQ(run.deaths[0].killer, k_id);
        EXPECT_EQ(run.deaths[0].cause, DamageSource::k_environment);
        expectEnvironmentEventsMatch(suit, run);
        ASSERT_FALSE(run.damage.empty());
    }
}

// --- Acceptance 2 and 3 ---

TEST(SurfaceImpactTest, StraightDownCostsAtLeastAsMuchAsFortyFiveDegrees) {
    for (suit::SuitType suit : k_suits) {
        double const v = 30.0;
        double const c = v * std::numbers::sqrt2 / 2.0;
        ImpactRun const straight =
            runIdle(worldWith(bodyAt(suit, 0, 0, 100, velocityMs(0, 0, -v))), flatFloor(), 10);
        ImpactRun const angled =
            runIdle(worldWith(bodyAt(suit, -3000, 0, 100, velocityMs(c, 0, -c))), flatFloor(), 10);
        double const straight_lost = fractionLost(suit, straight);
        EXPECT_GT(straight_lost, 0.0);
        EXPECT_GE(straight_lost, fractionLost(suit, angled));
        for (ImpactRun const* run : {&straight, &angled}) {
            PlayerState const* a = findAgent(run->world, k_id);
            ASSERT_NE(a, nullptr);
            EXPECT_EQ(a->vitals.shield,
                      PlayerState{}.vitals.shield);  // acceptance 3: shield never reduced
            expectEnvironmentEventsMatch(suit, *run);
        }
    }
}

TEST(SurfaceImpactTest, ArrivingTangentToASlopeCostsNothing) {
    GameMap const map = slopeDownX();
    double const len = std::sqrt(1.0 + k_slope * k_slope);
    for (suit::SuitType suit : k_suits) {
        double const x0 = -4000.0;
        PlayerState const body =
            bodyAt(suit, x0, 0, k_slope * x0, velocityMs(30.0 / len, 0, 30.0 * k_slope / len));
        ImpactRun const run = runTicks(worldWith(body), map, 15, [](int) {
            PlayerInputState in;
            in.controls.ski_held = true;
            return in;
        });
        PlayerState const* a = findAgent(run.world, k_id);
        ASSERT_NE(a, nullptr);
        EXPECT_EQ(a->vitals.armor, body.vitals.armor);
        EXPECT_TRUE(run.damage.empty());
        // It really did travel down the slope at speed.
        EXPECT_GT(a->body.position.x, pointAt(x0 + 2000.0, 0, 0).x);
    }
}

// --- Acceptance 4 ---

PlayerInputState everydayMovement(int t) {
    PlayerInputState in;
    in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * 10'000'000);
    bool const right = (t / 150) % 2 == 0;
    in.controls.move_right = right;
    in.controls.move_left = !right;
    in.intents.jump_pressed =
        (t % 7) == 0;  // repeated jumps, pressed as often as the cooldown allows
    in.controls.ski_held = (t / 100) % 3 == 1;
    in.controls.attach_held = in.controls.ski_held;
    return in;
}

PlayerInputState intoTheWall(int t) {
    PlayerInputState in = everydayMovement(t);
    in.controls.move_right = true;
    in.controls.move_left = false;
    return in;
}

TEST(SurfaceImpactTest, TenSecondsOfEverydayMovementCostNoArmor) {
    for (suit::SuitType suit : k_suits) {
        PlayerState const body = bodyAt(suit, 0, 0, 0, velocityMs(0, 0, 0));
        ImpactRun const flat = runTicks(worldWith(body), flatFloor(), 1000, everydayMovement);
        ImpactRun const wall = runTicks(worldWith(body), floorWithWall(), 1000, intoTheWall);
        for (ImpactRun const* run : {&flat, &wall}) {
            PlayerState const* a = findAgent(run->world, k_id);
            ASSERT_NE(a, nullptr);
            EXPECT_EQ(a->vitals.armor, body.vitals.armor) << static_cast<int>(suit);
            EXPECT_EQ(a->vitals.shield, body.vitals.shield);
            EXPECT_TRUE(run->damage.empty());
        }
        // The wall run did reach the wall.
        PlayerState const* at_wall = findAgent(wall.world, k_id);
        EXPECT_GT(at_wall->body.position.x, pointAt(k_wall_face_x_mm - 2000.0, 0, 0).x);
    }
}

TEST(SurfaceImpactTest, SkiGrabAtTheGrabSpeedCapCostsNoArmor) {
    for (suit::SuitType suit : k_suits) {
        double const v = k_attach_grab_max_normal_speed.numerical_value_in(m / s);
        PlayerState const body = bodyAt(suit, k_wall_face_x_mm - 1500.0, 0, 0, velocityMs(v, 0, 0));
        ImpactRun const run = runTicks(worldWith(body), floorWithWall(), 100, [](int t) {
            PlayerInputState in;
            in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * 10'000'000);
            in.controls.ski_held = true;
            in.controls.attach_held = true;
            return in;
        });
        PlayerState const* a = findAgent(run.world, k_id);
        ASSERT_NE(a, nullptr);
        EXPECT_EQ(a->vitals.armor, body.vitals.armor);
        EXPECT_TRUE(run.damage.empty());
    }
}

// --- Acceptance 5 ---

WorldState freeWorldWith(PlayerState body) {
    WorldState w = worldWith(body);
    w.constraint = freeHeading();
    return w;
}

PlayerInputState skiing(int t) {
    PlayerInputState in;
    in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * 10'000'000);
    in.controls.ski_held = true;
    return in;
}

TEST(SurfaceImpactTest, HeadOnSkiIntoAWallAtThirtyCostsPartOfTheArmor) {
    for (suit::SuitType suit : k_suits) {
        PlayerState const body =
            bodyAt(suit, k_wall_face_x_mm - 1500.0, 0, 0, velocityMs(30.0, 0, 0));
        ImpactRun const run = runTicks(freeWorldWith(body), floorWithWall(), 20, skiing);
        PlayerState const* a = findAgent(run.world, k_id);
        ASSERT_NE(a, nullptr);
        EXPECT_LT(a->vitals.armor, body.vitals.armor);
        EXPECT_GT(a->vitals.armor, 0);
        EXPECT_EQ(a->vitals.shield, body.vitals.shield);
        ASSERT_GE(run.first_event_tick, 0);
        EXPECT_GE(run.demand_on_first_event_tick, 1);
        expectEnvironmentEventsMatch(suit, run);
    }
}

TEST(SurfaceImpactTest, SkiIntoAWallAtTwentyDegreesCostsNothing) {
    double const a20 = 20.0 * std::numbers::pi / 180.0;
    for (suit::SuitType suit : k_suits) {
        PlayerState const body = bodyAt(suit, k_wall_face_x_mm - 1500.0, -6000.0, 0,
                                        velocityMs(30.0 * std::sin(a20), 30.0 * std::cos(a20), 0));
        ImpactRun const run = runTicks(freeWorldWith(body), floorWithWall(), 20, skiing);
        PlayerState const* a = findAgent(run.world, k_id);
        ASSERT_NE(a, nullptr);
        EXPECT_EQ(a->vitals.armor, body.vitals.armor);
        EXPECT_TRUE(run.damage.empty());
        // It did reach the wall rather than slide short of it.
        EXPECT_GT(a->body.position.x, pointAt(k_wall_face_x_mm - 1000.0, 0, 0).x);
    }
}

// --- Acceptance 11 ---

TEST(SurfaceImpactTest, SpawnHeldBodyTakesNoImpactDamage) {
    for (suit::SuitType suit : k_suits) {
        PlayerState body = bodyAt(suit, 0, 0, 300, velocityMs(0, 0, -fatalDropMs(suit)));
        body.vitals.spawn_hold_remaining_ns = 1'000'000'000 * ns;
        ImpactRun const run = runIdle(worldWith(body), flatFloor(), 5);
        PlayerState const* a = findAgent(run.world, k_id);
        ASSERT_NE(a, nullptr);
        EXPECT_EQ(a->vitals.armor, body.vitals.armor);
        EXPECT_EQ(step(body, PlayerInputState{}, k_step_now, flatFloor()).output.impact_hitpoints,
                  0);
        EXPECT_EQ(step(*a, PlayerInputState{}, k_step_now, flatFloor()).output.impact_hitpoints, 0);
        EXPECT_TRUE(run.damage.empty());
        EXPECT_TRUE(run.deaths.empty());
    }
}

// --- AgentStepOutput::impact_hitpoints ---

TEST(SurfaceImpactTest, NoImpactDemandOnATickInMidAir) {
    for (suit::SuitType suit : k_suits) {
        PlayerState const body = bodyAt(suit, 0, 0, 3000, velocityMs(20.0, 0, 0));
        EXPECT_EQ(step(body, PlayerInputState{}, k_step_now, flatFloor()).output.impact_hitpoints,
                  0);
    }
}

}  // namespace
}  // namespace unbound
